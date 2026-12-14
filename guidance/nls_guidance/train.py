"""Command line: dataset -> checkpoint.

    python -m nls_guidance.train DATA [DATA ...] --out DIR

The model learns to imitate the tours of the dataset. For every instance the
target is the tour as a 0/1 matrix T, with T[i, j] = 1 if the tour goes from
i to j. The loss is the mean of two cross-entropies on the logit matrix Z of
the model:

    rows     softmax over row i of Z against row i of T    (which node follows i)
    columns  softmax over column j of Z against column j   (which node precedes j)

The row term shapes the order of the scores within a row of the heatmap, the
column term the order within a column. Self-loops are excluded.

Defaults are the recipe of the pretrained models: AdamW (weight decay 1e-4 on
the weight matrices, none on biases and normalization parameters), learning
rate 3e-4 with a cosine schedule down to 1/20 of it, no early stopping, and
the network size of ``ModelConfig``.

Instances are grouped by size N. A batch holds instances of one size, and its
size shrinks with N^2 so that the memory per batch stays about constant.
"""

from __future__ import annotations

import argparse
import csv
import math
import random
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import List, Optional, Sequence, Tuple, Union

import numpy as np
import torch
from torch import Tensor
from torch.utils.data import DataLoader, Dataset

from .dataset import Bucket, DatasetError, load_dataset
from .model import GuidanceModel, ModelConfig, save_checkpoint

PathLike = Union[str, Path]

# Seed of the split into training and validation instances. It is a constant,
# so that runs with different --seed values are validated on the same
# instances.
SPLIT_SEED = 42
# A size with fewer instances than this is used for training only.
MIN_BUCKET_FOR_VALIDATION = 10
LARGEST_BATCH = 1024


@dataclass
class TrainConfig:
    """Options of a training run (the defaults of the command line)."""

    epochs: int = 200
    lr: float = 3e-4
    weight_decay: float = 1e-4
    batch_ref: int = 64
    batch_min: int = 4
    val_fraction: float = 0.1
    seed: int = 0
    device: Optional[str] = None
    model: ModelConfig = ModelConfig()


class TourDataset(Dataset):
    """Instances of one size as (edge, node, target) triples.

    edge    (N, N, C) float32
    node    (N, A) float32
    target  (N, N) float32; entry [i, j] is the share of the instance's tours
            that go from i to j (0 or 1 with one tour per instance). Rows and
            columns sum to 1.
    """

    def __init__(self, bucket: Bucket) -> None:
        self.bucket = bucket

    def __len__(self) -> int:
        return len(self.bucket)

    def __getitem__(self, index: int) -> Tuple[Tensor, Tensor, Tensor]:
        edge = torch.from_numpy(self.bucket.edge[index])
        node = torch.from_numpy(self.bucket.node[index])
        tours = torch.from_numpy(np.asarray(self.bucket.tours[index], dtype=np.int64))
        if tours.dim() == 1:
            tours = tours[None]
        size = tours.size(1)
        target = torch.zeros((size, size), dtype=torch.float32)
        tail = tours.reshape(-1)
        head = tours.roll(-1, dims=1).reshape(-1)
        target.index_put_((tail, head),
                          torch.full((tail.numel(),), 1.0 / len(tours)),
                          accumulate=True)
        return edge, node, target


def tour_loss(logits: Tensor, target: Tensor) -> Tensor:
    """Mean of the row and the column cross-entropy.

    logits  (B, N, N) output of the model.
    target  (B, N, N) rows and columns sum to 1 (see ``TourDataset``).
    """
    batch, n, _ = logits.shape
    diagonal = torch.eye(n, dtype=torch.bool, device=logits.device)
    # A large finite value instead of -inf: the target is 0 on the diagonal,
    # and 0 * -inf would be NaN.
    masked = logits.masked_fill(diagonal.unsqueeze(0), -1e9)
    rows = torch.nn.functional.cross_entropy(
        masked.reshape(batch * n, n), target.reshape(batch * n, n))
    columns = torch.nn.functional.cross_entropy(
        masked.transpose(1, 2).reshape(batch * n, n),
        target.transpose(1, 2).reshape(batch * n, n))
    return (rows + columns) / 2


def successor_recall(logits: Tensor, target: Tensor, k: int) -> float:
    """Share of nodes whose successor in the tour is among the k highest
    scores of their row. With k equal to the length of the solver's candidate
    lists this is the share of tour arcs the solver would be offered."""
    n = logits.size(2)
    diagonal = torch.eye(n, dtype=torch.bool, device=logits.device)
    masked = logits.masked_fill(diagonal.unsqueeze(0), float("-inf"))
    successor = target.argmax(dim=2)
    top = masked.topk(min(k, n - 1), dim=2).indices
    return (top == successor.unsqueeze(2)).any(dim=2).float().mean().item()


def batch_size_for(n: int, batch_ref: int, batch_min: int) -> int:
    """Batch size for instances of size n: ``batch_ref`` at n = 100, scaled by
    (100 / n)^2, at least ``batch_min`` and at most 1024."""
    return max(batch_min, min(LARGEST_BATCH, int(batch_ref * (100.0 / n) ** 2)))


def split_bucket(bucket: Bucket, val_fraction: float) -> Tuple[Bucket, Optional[Bucket]]:
    """Split the instances of one size into a training and a validation part.

    The instances are permuted with a fixed seed; the first
    ``ceil(val_fraction * B)`` of the permutation are the validation part. A
    bucket with fewer than 10 instances is used for training only.
    """
    count = len(bucket)
    if val_fraction <= 0 or count < MIN_BUCKET_FOR_VALIDATION:
        return bucket, None
    order = np.random.RandomState(SPLIT_SEED).permutation(count)
    n_val = math.ceil(val_fraction * count)

    def take(index: np.ndarray) -> Bucket:
        return Bucket(bucket.edge[index], bucket.node[index], bucket.tours[index])

    return take(order[n_val:]), take(order[:n_val])


def make_optimizer(model: GuidanceModel, lr: float, weight_decay: float
                   ) -> torch.optim.AdamW:
    """AdamW with weight decay on the weight matrices only."""
    matrices = [p for p in model.parameters() if p.ndim > 1]
    vectors = [p for p in model.parameters() if p.ndim <= 1]
    return torch.optim.AdamW(
        [{"params": matrices, "weight_decay": weight_decay},
         {"params": vectors, "weight_decay": 0.0}], lr=lr)


def train(data_dirs: Sequence[PathLike], out_dir: PathLike,
          config: TrainConfig = TrainConfig(), resume: bool = False) -> Path:
    """Train a model and return the path of its best checkpoint.

    Files written to ``out_dir``:

        best.pt   checkpoint of the epoch with the lowest validation loss (of
                  the last epoch if the dataset is too small for a validation
                  part); the file ``nls_guidance.export`` takes
        last.pt   the state after the last finished epoch, for ``resume``
        log.csv   one line per epoch

    The run seeds the global generators of PyTorch with ``config.seed``
    (initial weights, order of the batches, noise of the node input). With
    ``resume`` the run continues from ``last.pt`` with the generator states
    stored there.
    """
    out_dir = Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    device = torch.device(config.device
                          or ("cuda" if torch.cuda.is_available() else "cpu"))
    problem_class, buckets = load_dataset(data_dirs)

    train_loaders: List[DataLoader] = []
    val_loaders: List[DataLoader] = []
    for size, bucket in buckets.items():
        train_part, val_part = split_bucket(bucket, config.val_fraction)
        batch = batch_size_for(size, config.batch_ref, config.batch_min)
        train_loaders.append(DataLoader(
            TourDataset(train_part), batch_size=batch, shuffle=True,
            num_workers=0, pin_memory=device.type == "cuda"))
        if val_part is not None:
            val_loaders.append(DataLoader(
                TourDataset(val_part), batch_size=batch, shuffle=False,
                num_workers=0, pin_memory=device.type == "cuda"))
        print(f"size {size}: {len(train_part)} training, "
              f"{0 if val_part is None else len(val_part)} validation "
              f"instances, batch {batch}", flush=True)
    train_batches = sum(len(loader) for loader in train_loaders)
    val_batches = sum(len(loader) for loader in val_loaders)

    first = next(iter(buckets.values()))
    edge_channels, node_features = first.edge.shape[3], first.node.shape[2]
    model_config = ModelConfig(
        node_dim=config.model.node_dim, hidden_dim=config.model.hidden_dim,
        num_layers=config.model.num_layers, mlp_layers=config.model.mlp_layers,
        edge_channels=edge_channels)
    if node_features >= model_config.node_dim:
        raise DatasetError(
            f"{node_features} node features leave no room for noise in a node "
            f"input of {model_config.node_dim} entries")

    torch.manual_seed(config.seed)
    order_rng = random.Random(config.seed)
    model = GuidanceModel(model_config).to(device)
    optimizer = make_optimizer(model, config.lr, config.weight_decay)
    scheduler = torch.optim.lr_scheduler.CosineAnnealingLR(
        optimizer, T_max=config.epochs, eta_min=config.lr / 20)

    best_path, last_path, log_path = (out_dir / "best.pt", out_dir / "last.pt",
                                      out_dir / "log.csv")
    start_epoch, best_val = 0, float("inf")
    if resume:
        if not last_path.is_file():
            raise FileNotFoundError(f"{last_path}: nothing to resume from")
        state = torch.load(str(last_path), map_location=device, weights_only=True)
        model.load_state_dict(state["state_dict"])
        optimizer.load_state_dict(state["optimizer"])
        scheduler.load_state_dict(state["scheduler"])
        start_epoch, best_val = state["epoch"], state["best_val"]
        order_rng.setstate(_as_tuple(state["order_rng"]))
        torch.set_rng_state(state["cpu_rng"].cpu())
        if device.type == "cuda" and state["cuda_rng"] is not None:
            torch.cuda.set_rng_state(state["cuda_rng"].cpu(), device)
        print(f"resuming after epoch {start_epoch}", flush=True)
    else:
        with open(log_path, "w", newline="") as f:
            csv.writer(f).writerow(["epoch", "train_loss", "val_loss",
                                    "val_recall_at_8", "val_recall_at_2", "lr"])
    print(f"class {problem_class}, {sum(p.numel() for p in model.parameters())} "
          f"parameters, device {device}", flush=True)

    for epoch in range(start_epoch + 1, config.epochs + 1):
        model.train()
        loaders = list(train_loaders)
        order_rng.shuffle(loaders)      # order of the sizes within the epoch
        train_loss = 0.0
        for loader in loaders:
            for edge, node, target in loader:
                edge, node, target = edge.to(device), node.to(device), target.to(device)
                optimizer.zero_grad()
                loss = tour_loss(model(edge, node), target)
                loss.backward()
                optimizer.step()
                train_loss += loss.item()
        train_loss /= train_batches

        # Validation. The model normalizes with batch statistics and draws
        # noise here as well; eval() changes nothing in this network.
        model.eval()
        val_loss = recall8 = recall2 = 0.0
        with torch.no_grad():
            for loader in val_loaders:
                for edge, node, target in loader:
                    edge, node, target = edge.to(device), node.to(device), target.to(device)
                    logits = model(edge, node)
                    val_loss += tour_loss(logits, target).item()
                    recall8 += successor_recall(logits, target, 8)
                    recall2 += successor_recall(logits, target, 2)
        val_loss, recall8, recall2 = (v / max(val_batches, 1)
                                      for v in (val_loss, recall8, recall2))

        lr = optimizer.param_groups[0]["lr"]
        if val_batches:
            print(f"epoch {epoch}/{config.epochs}: train loss {train_loss:.6f}, "
                  f"validation loss {val_loss:.6f}, recall@8 {recall8:.4f}, "
                  f"recall@2 {recall2:.4f}, lr {lr:.3g}", flush=True)
        else:
            print(f"epoch {epoch}/{config.epochs}: train loss {train_loss:.6f}, "
                  f"lr {lr:.3g}", flush=True)
        with open(log_path, "a", newline="") as f:
            csv.writer(f).writerow(
                [epoch, repr(train_loss)]
                + ([repr(val_loss), repr(recall8), repr(recall2)] if val_batches
                   else ["", "", ""]) + [repr(lr)])

        if not val_batches or val_loss < best_val:
            best_val = val_loss if val_batches else best_val
            save_checkpoint(best_path, model, problem_class=problem_class,
                            node_features=node_features, epoch=epoch,
                            val_loss=val_loss if val_batches else None)
        scheduler.step()
        torch.save({
            "state_dict": model.state_dict(),
            "optimizer": optimizer.state_dict(),
            "scheduler": scheduler.state_dict(),
            "epoch": epoch,
            "best_val": best_val,
            "order_rng": order_rng.getstate(),
            "cpu_rng": torch.get_rng_state(),
            "cuda_rng": (torch.cuda.get_rng_state(device)
                         if device.type == "cuda" else None),
        }, str(last_path) + ".tmp")
        Path(str(last_path) + ".tmp").replace(last_path)

    print(f"done: {best_path}"
          + (f" (validation loss {best_val:.6f})" if val_batches else ""), flush=True)
    return best_path


def _as_tuple(value):
    """Lists back to tuples, recursively (the state of ``random.Random``)."""
    if isinstance(value, (list, tuple)):
        return tuple(_as_tuple(v) for v in value)
    return value


def main(argv: Optional[Sequence[str]] = None) -> int:
    defaults = TrainConfig()
    parser = argparse.ArgumentParser(
        prog="python -m nls_guidance.train",
        description="Train a guidance model on a dataset built with "
                    "nls_guidance.dataset.",
        epilog="Output: DIR/best.pt (the checkpoint for nls_guidance.export), "
               "DIR/last.pt (state for --resume) and DIR/log.csv. The problem "
               "class, the number of edge features and the number of node "
               "features are taken from the dataset. Memory: a training step "
               "on B instances of N nodes needs about 19 * B * N^2 * "
               "hidden-dim * num-layers bytes, which is 0.23 GB per instance "
               "of 100 nodes at the default size (15 GB for --batch-ref 64). "
               "Lower --batch-ref if the device runs out of memory.")
    parser.add_argument(
        "data", nargs="+", metavar="DATA",
        help="dataset folder(s) with .npz files of one problem class")
    parser.add_argument(
        "--out", metavar="DIR", required=True,
        help="folder for best.pt, last.pt and log.csv (created if missing)")
    parser.add_argument(
        "--epochs", type=int, default=defaults.epochs, metavar="E",
        help=f"number of passes over the training data, also the length of "
             f"the cosine schedule (default {defaults.epochs})")
    parser.add_argument(
        "--lr", type=float, default=defaults.lr, metavar="RATE",
        help=f"initial learning rate; the cosine schedule ends at 1/20 of it "
             f"(default {defaults.lr})")
    parser.add_argument(
        "--weight-decay", type=float, default=defaults.weight_decay, metavar="W",
        help=f"decoupled weight decay on the weight matrices "
             f"(default {defaults.weight_decay})")
    parser.add_argument(
        "--batch-ref", type=int, default=defaults.batch_ref, metavar="B",
        help=f"batch size for instances with 100 nodes; size N gets "
             f"batch-ref * (100 / N)^2 (default {defaults.batch_ref})")
    parser.add_argument(
        "--batch-min", type=int, default=defaults.batch_min, metavar="B",
        help=f"smallest batch size, for large N (default {defaults.batch_min})")
    parser.add_argument(
        "--val-fraction", type=float, default=defaults.val_fraction, metavar="F",
        help=f"share of the instances of each size held out for validation; "
             f"0 trains on everything (default {defaults.val_fraction})")
    parser.add_argument(
        "--hidden-dim", type=int, default=defaults.model.hidden_dim, metavar="H",
        help=f"width of the network (default {defaults.model.hidden_dim})")
    parser.add_argument(
        "--num-layers", type=int, default=defaults.model.num_layers, metavar="L",
        help=f"number of graph convolution layers "
             f"(default {defaults.model.num_layers})")
    parser.add_argument(
        "--node-dim", type=int, default=defaults.model.node_dim, metavar="D",
        help=f"length of the node input: node features plus noise "
             f"(default {defaults.model.node_dim})")
    parser.add_argument(
        "--seed", type=int, default=defaults.seed, metavar="S",
        help=f"seed of the initial weights, the batch order and the node "
             f"noise (default {defaults.seed})")
    parser.add_argument(
        "--device", choices=("cpu", "cuda"), default=None,
        help="default: cuda if a GPU is available, else cpu")
    parser.add_argument(
        "--resume", action="store_true",
        help="continue an interrupted run from DIR/last.pt; give the same "
             "options as before")
    args = parser.parse_args(argv)

    config = TrainConfig(
        epochs=args.epochs, lr=args.lr, weight_decay=args.weight_decay,
        batch_ref=args.batch_ref, batch_min=args.batch_min,
        val_fraction=args.val_fraction, seed=args.seed, device=args.device,
        model=ModelConfig(node_dim=args.node_dim, hidden_dim=args.hidden_dim,
                          num_layers=args.num_layers))
    try:
        if args.device == "cuda" and not torch.cuda.is_available():
            raise RuntimeError("--device cuda: no GPU is available")
        if args.batch_min < 1 or args.batch_ref < 1 or args.epochs < 1:
            raise ValueError("--epochs, --batch-ref and --batch-min must be "
                             "at least 1")
        if not 0 <= args.val_fraction < 1:
            raise ValueError("--val-fraction must be in [0, 1)")
        train(args.data, args.out, config, resume=args.resume)
    except (DatasetError, FileNotFoundError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())

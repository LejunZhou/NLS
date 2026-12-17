"""Command line: problem files -> heatmap files.

    python -m nls_guidance.export PROBLEM [PROBLEM ...] --out DIR

Each problem file is read, its class is inferred from its sections, the
pretrained model of that class (or the given checkpoint) is run once, and the
scores are written to ``DIR/<name>.heat``, the file the solver reads as
``HEATMAP_FILE``.

Two things besides the problem and the checkpoint shape the numbers in a
heatmap, and both are under the control of the caller:

    batch   the network normalizes with the statistics of the batch, so an
            instance gets different scores alone and in a batch;
    seed    the node input contains random noise.

The noise is drawn on the CPU even when the model runs on a GPU, so CPU and
GPU get the same input. Their arithmetic rounds differently, which can change
the last written digits of a score but leaves the order of the scores, and
with it the candidate lists of the solver, the same in almost every row.

Any choice gives a valid heatmap. Repeat the choice to get the same file again.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple, Union

import numpy as np
import torch

from .features import EDGE_FEATURES, NODE_FEATURES, ModelInputs, build_inputs
from .heatmap import scores_from_logits, write_heatmap
from .model import CheckpointError, CheckpointInfo, GuidanceModel, load_checkpoint
from .problem import (PROBLEM_CLASSES, Problem, ProblemFormatError,
                      UnsupportedProblemError, collect_problem_files,
                      read_problem)

PathLike = Union[str, Path]

HEATMAP_SUFFIX = ".heat"
CHECKPOINT_DIR = Path(__file__).resolve().parent.parent / "checkpoints"


def pretrained_checkpoint(problem_class: str) -> Path:
    """Path of the pretrained checkpoint of a problem class."""
    if problem_class not in PROBLEM_CLASSES:
        raise ValueError(f"unknown problem class '{problem_class}'")
    return CHECKPOINT_DIR / f"{problem_class}.pt"


def default_device() -> str:
    """``"cuda"`` if a GPU is available, else ``"cpu"``."""
    return "cuda" if torch.cuda.is_available() else "cpu"


def check_compatible(info: CheckpointInfo, problem_class: str) -> None:
    """Raise ``CheckpointError`` if a checkpoint cannot serve a problem class.

    The number of edge features is always checked. The problem class and the
    number of node features are checked when the checkpoint records them, as
    the pretrained files and the files written by ``nls_guidance.train`` do.
    """
    channels = len(EDGE_FEATURES[problem_class])
    features = len(NODE_FEATURES[problem_class])
    problem = None
    if info.config.edge_channels != channels:
        problem = (f"it takes {info.config.edge_channels} edge feature(s), the "
                   f"class has {channels}")
    elif info.problem_class is not None and info.problem_class != problem_class:
        problem = f"it was trained for class '{info.problem_class}'"
    elif info.node_features is not None and info.node_features != features:
        problem = (f"it takes {info.node_features} node feature(s), the class "
                   f"has {features}")
    if problem:
        raise CheckpointError(
            f"{info.path}: the checkpoint does not fit a problem of class "
            f"'{problem_class}': {problem}")


class HeatmapExporter:
    """Runs guidance models on problems, one forward pass per call.

    checkpoint  checkpoint file used for every problem; None selects the
                pretrained checkpoint of each problem's class.
    device      ``"cpu"`` or ``"cuda"``; None selects the GPU if there is one.
    seed        seed of the noise in the node input.
    reseed      False: the generator is seeded once, when the exporter is
                created; the passes then draw from one stream, so the result
                of a pass depends on the passes before it.
                True: the generator is seeded before every pass, with
                ``seed + k`` for pass k = 0, 1, 2, ...

    The noise comes from a CPU generator of the exporter's own, whatever the
    device: the global generators of PyTorch are neither used nor changed.
    """

    def __init__(self, checkpoint: Optional[PathLike] = None,
                 device: Optional[str] = None, seed: int = 0,
                 reseed: bool = False) -> None:
        self.checkpoint = None if checkpoint is None else Path(checkpoint)
        self.device = torch.device(device or default_device())
        self.seed = seed
        self.reseed = reseed
        self.passes = 0
        self._models: Dict[Path, Tuple[GuidanceModel, CheckpointInfo]] = {}
        self.generator = torch.Generator().manual_seed(seed)

    def model_for(self, problem_class: str) -> GuidanceModel:
        """The model used for a problem class (loaded on first use)."""
        path = self.checkpoint or pretrained_checkpoint(problem_class)
        if path not in self._models:
            self._models[path] = load_checkpoint(path, self.device)
        model, info = self._models[path]
        check_compatible(info, problem_class)
        return model

    @torch.no_grad()
    def scores(self, batch: Sequence[ModelInputs]) -> List[np.ndarray]:
        """One forward pass over instances of one class and one size.

        Returns one (N, N) float64 score matrix per instance, ready for
        ``write_heatmap``.
        """
        if not batch:
            return []
        problem_class, size = batch[0].problem_class, batch[0].num_nodes
        if any(x.problem_class != problem_class or x.num_nodes != size
               for x in batch):
            raise ValueError("a batch must hold instances of one problem class "
                             "and one size")
        model = self.model_for(problem_class)
        edge = torch.from_numpy(np.stack([x.edge for x in batch])).to(self.device)
        node = None
        if batch[0].node.shape[1] > 0:
            node = torch.from_numpy(np.stack([x.node for x in batch])).to(self.device)
        if self.reseed:
            self.generator.manual_seed(self.seed + self.passes)
        self.passes += 1
        logits = model(edge, node, self.generator)
        return list(scores_from_logits(logits).cpu().numpy())

    def __call__(self, problems: Sequence[Problem]) -> List[np.ndarray]:
        """``scores`` for problems instead of prepared inputs."""
        return self.scores([build_inputs(p) for p in problems])


def _inputs_of(problem_file: Path) -> ModelInputs:
    """Read a problem file and compute its model inputs; errors name the file."""
    try:
        return build_inputs(read_problem(problem_file))
    except UnsupportedProblemError as exc:
        raise UnsupportedProblemError(f"{problem_file}: {exc}") from None


def export_files(problem_files: Sequence[PathLike], exporter: HeatmapExporter,
                 out_dir: PathLike, batch_size: int = 1,
                 verbose: bool = True) -> List[Path]:
    """Write one heatmap file per problem file.

    The files are processed in the given order. Consecutive files of the same
    class and the same number of nodes share a forward pass, up to
    ``batch_size`` files per pass. The heatmap of ``<name>.<ext>`` is written
    to ``<out_dir>/<name>.heat``; an existing file of that name is replaced.
    Returns the paths of the heatmap files.
    """
    if batch_size < 1:
        raise ValueError("batch_size must be at least 1")
    files = [Path(f) for f in problem_files]
    targets = [Path(out_dir) / (f.stem + HEATMAP_SUFFIX) for f in files]
    if len(set(targets)) != len(targets):
        raise ValueError("two problem files have the same name and would be "
                         "written to the same heatmap file; export them to "
                         "separate folders")
    Path(out_dir).mkdir(parents=True, exist_ok=True)

    pending: List[Tuple[Path, Path, ModelInputs]] = []

    def flush() -> None:
        if not pending:
            return
        for (source, target, inputs), scores in zip(
                pending, exporter.scores([x for _, _, x in pending])):
            write_heatmap(target, scores)
            if verbose:
                print(f"{source} -> {target}  ({inputs.problem_class}, "
                      f"{inputs.num_nodes} nodes)", flush=True)
        pending.clear()

    for source, target in zip(files, targets):
        inputs = _inputs_of(source)
        if pending and (len(pending) == batch_size
                        or inputs.problem_class != pending[0][2].problem_class
                        or inputs.num_nodes != pending[0][2].num_nodes):
            flush()
        pending.append((source, target, inputs))
    flush()
    return targets


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        prog="python -m nls_guidance.export",
        description="Write the heatmap file of one or more problem files with "
                    "a guidance model.",
        epilog="The class of a problem is inferred from its sections: no "
               "constraints (atsp), DEMAND_SECTION and CAPACITY (acvrp), "
               "TIME_WINDOW_SECTION (atsptw), both (acvrptw), "
               "PICKUP_AND_DELIVERY_SECTION (pdtsp). A heatmap has one row and "
               "one column per node of the search: the nodes of the problem "
               "file followed by one depot copy per additional vehicle. The "
               "scores depend on the batch and the seed; any choice gives a "
               "valid heatmap. CPU and GPU get the same random input.")
    parser.add_argument(
        "problems", nargs="+", metavar="PROBLEM",
        help="a problem file, or a folder: all files in it that end in "
             ".atsp, .vrp or .tsp, in natural order of their names")
    parser.add_argument(
        "--out", metavar="DIR", required=True,
        help="folder for the heatmap files (created if missing). The heatmap "
             "of NAME.EXT is DIR/NAME.heat; an existing file is replaced")
    parser.add_argument(
        "--checkpoint", metavar="FILE", default=None,
        help="checkpoint to use for every problem. Default: the pretrained "
             "checkpoint of each problem's class, checkpoints/CLASS.pt")
    parser.add_argument(
        "--device", choices=("cpu", "cuda"), default=None,
        help="where to run the model. Default: cuda if a GPU is available, "
             "else cpu")
    parser.add_argument(
        "--batch-size", type=int, default=1, metavar="B",
        help="largest number of instances per forward pass (default 1). Only "
             "consecutive files of the same class and size share a pass")
    parser.add_argument(
        "--seed", type=int, default=0, metavar="S",
        help="seed of the random part of the node input (default 0)")
    parser.add_argument(
        "--reseed", action="store_true",
        help="seed the generator before every forward pass, with S + k for "
             "pass k = 0, 1, ... Default: seed it once with S at the start")
    parser.add_argument(
        "--quiet", action="store_true", help="do not print a line per file")
    args = parser.parse_args(argv)

    try:
        if args.device == "cuda" and not torch.cuda.is_available():
            raise RuntimeError("--device cuda: no GPU is available")
        files = collect_problem_files(args.problems)
        exporter = HeatmapExporter(args.checkpoint, args.device, args.seed,
                                   args.reseed)
        export_files(files, exporter, args.out, args.batch_size,
                     verbose=not args.quiet)
    except (ProblemFormatError, UnsupportedProblemError, CheckpointError,
            FileNotFoundError, ValueError, RuntimeError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())

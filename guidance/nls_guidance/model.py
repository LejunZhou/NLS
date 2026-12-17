"""The guidance network and its checkpoint files.

The network is a residual gated graph convolution on the complete directed
graph of a routing problem. It reads one feature vector per arc and one per
node and returns one logit per arc. A high logit marks an arc that is likely
to be part of a good tour.

Shapes used throughout this module:

    B  number of instances in the batch
    N  number of nodes of the search (problem nodes plus depot copies)
    C  number of arc features (edge channels)
    A  number of given node features
    H  hidden width

The names of the module attributes (``gcn``, ``nodes_coord_embedding``,
``edge_embed.mlp``, ``gcn_layers``, ``node_feat``, ``edge_feat``,
``bn_node.batch_norm``, ``bn_edge.batch_norm``, ``mlp_edges``, ``U``, ``V``)
are the parameter names inside the pretrained checkpoint files. Do not rename
them.
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Any, Dict, Optional, Tuple, Union

import torch
from torch import Tensor, nn

PathLike = Union[str, Path]


class CheckpointError(ValueError):
    """A checkpoint file cannot be used with this package."""


@dataclass(frozen=True)
class ModelConfig:
    """Size of the network.

    node_dim       length of the input vector of a node. The given node
                   features fill its last A entries, random noise the rest.
    hidden_dim     width H of every layer.
    num_layers     number of graph convolution layers.
    mlp_layers     number of linear layers of the output classifier.
    edge_channels  number C of arc features.
    """

    node_dim: int = 32
    hidden_dim: int = 128
    num_layers: int = 10
    mlp_layers: int = 3
    edge_channels: int = 1


class EdgeEmbedding(nn.Module):
    """Arc features (..., C) -> arc embedding (..., H)."""

    def __init__(self, hidden_dim: int, in_dim: int) -> None:
        super().__init__()
        self.mlp = nn.Sequential(
            nn.Linear(in_dim, hidden_dim),
            nn.ReLU(),
            nn.Linear(hidden_dim, hidden_dim),
        )

    def forward(self, e: Tensor) -> Tensor:
        return self.mlp(e)


class NodeFeatures(nn.Module):
    """Node update: x_i <- U x_i + sum_j gate_ij * (V x_j)."""

    def __init__(self, hidden_dim: int) -> None:
        super().__init__()
        self.U = nn.Linear(hidden_dim, hidden_dim, True)
        self.V = nn.Linear(hidden_dim, hidden_dim, True)

    def forward(self, x: Tensor, edge_gate: Tensor) -> Tensor:
        """x: (B, N, H); edge_gate: (B, N, N, H); returns (B, N, H)."""
        Ux = self.U(x)
        Vx = self.V(x).unsqueeze(1)                  # (B, 1, N, H)
        return Ux + torch.sum(edge_gate * Vx, dim=2)


class EdgeFeatures(nn.Module):
    """Arc update: e_ij <- U e_ij + V x_i + V x_j."""

    def __init__(self, hidden_dim: int) -> None:
        super().__init__()
        self.U = nn.Linear(hidden_dim, hidden_dim, True)
        self.V = nn.Linear(hidden_dim, hidden_dim, True)

    def forward(self, x: Tensor, e: Tensor) -> Tensor:
        """x: (B, N, H); e: (B, N, N, H); returns (B, N, N, H)."""
        Ue = self.U(e)
        Vx = self.V(x)
        # The order of the two additions is part of the float32 result.
        return Ue + Vx.unsqueeze(2) + Vx.unsqueeze(1)


class BatchNormNode(nn.Module):
    """Batch normalization of node embeddings (B, N, H) over B and N."""

    def __init__(self, hidden_dim: int) -> None:
        super().__init__()
        self.batch_norm = nn.BatchNorm1d(hidden_dim, track_running_stats=False)

    def forward(self, x: Tensor) -> Tensor:
        x = x.transpose(1, 2).contiguous()           # (B, H, N)
        return self.batch_norm(x).transpose(1, 2).contiguous()


class BatchNormEdge(nn.Module):
    """Batch normalization of arc embeddings (B, N, N, H) over B and both N."""

    def __init__(self, hidden_dim: int) -> None:
        super().__init__()
        self.batch_norm = nn.BatchNorm2d(hidden_dim, track_running_stats=False)

    def forward(self, e: Tensor) -> Tensor:
        e = e.transpose(1, 3).contiguous()           # (B, H, N, N)
        return self.batch_norm(e).transpose(1, 3).contiguous()


class GatedGCNLayer(nn.Module):
    """One residual gated graph convolution.

    The arc embedding is updated first. Its sigmoid gates the messages of the
    node update. Both updates are batch-normalized, passed through a ReLU and
    added to their input.

    The two normalizations keep no running statistics: they always use the
    statistics of the batch at hand, in training and in inference. The output
    for an instance therefore depends on the instances that share its batch.
    """

    def __init__(self, hidden_dim: int) -> None:
        super().__init__()
        self.node_feat = NodeFeatures(hidden_dim)
        self.edge_feat = EdgeFeatures(hidden_dim)
        self.bn_node = BatchNormNode(hidden_dim)
        self.bn_edge = BatchNormEdge(hidden_dim)

    def forward(self, x: Tensor, e: Tensor) -> Tuple[Tensor, Tensor]:
        """x: (B, N, H); e: (B, N, N, H); returns the updated pair."""
        e_tmp = self.bn_edge(self.edge_feat(x, e))
        x_tmp = self.bn_node(self.node_feat(x, torch.sigmoid(e_tmp)))
        return x + torch.relu(x_tmp), e + torch.relu(e_tmp)


class EdgeClassifier(nn.Module):
    """Arc embedding (..., H) -> one logit (..., 1)."""

    def __init__(self, hidden_dim: int, layers: int) -> None:
        super().__init__()
        self.U = nn.ModuleList(
            nn.Linear(hidden_dim, hidden_dim, True) for _ in range(layers - 1))
        self.V = nn.Linear(hidden_dim, 1, True)

    def forward(self, e: Tensor) -> Tensor:
        for layer in self.U:
            e = torch.relu(layer(e))
        return self.V(e)


class GatedGCN(nn.Module):
    """Embeddings, the stack of graph convolutions and the arc classifier."""

    def __init__(self, config: ModelConfig) -> None:
        super().__init__()
        hidden = config.hidden_dim
        self.nodes_coord_embedding = nn.Linear(config.node_dim, hidden, bias=False)
        self.edge_embed = EdgeEmbedding(hidden, config.edge_channels)
        # The two input embeddings start from a Xavier initialization. The
        # layers created below keep the default initialization of PyTorch.
        for linear in (self.nodes_coord_embedding,
                       self.edge_embed.mlp[0], self.edge_embed.mlp[2]):
            nn.init.xavier_uniform_(linear.weight)
            if linear.bias is not None:
                nn.init.zeros_(linear.bias)
        self.gcn_layers = nn.ModuleList(
            GatedGCNLayer(hidden) for _ in range(config.num_layers))
        self.mlp_edges = EdgeClassifier(hidden, config.mlp_layers)

    def forward(self, edge_features: Tensor, node_input: Tensor) -> Tensor:
        """edge_features: (B, N, N, C); node_input: (B, N, node_dim).

        Returns the logits (B, N, N); entry [b, i, j] belongs to arc i -> j.
        """
        x = self.nodes_coord_embedding(node_input)
        e = self.edge_embed(edge_features)
        for layer in self.gcn_layers:
            x, e = layer(x, e)
        return self.mlp_edges(e)[:, :, :, 0]


class GuidanceModel(nn.Module):
    """The guidance network together with its node input.

    The input vector of a node has ``node_dim`` entries. The last A entries
    are the node features of the problem class (none for a problem without
    constraints). The other entries are standard normal noise, drawn anew in
    every forward pass. The noise gives every node an identity; without it,
    nodes with equal features would be indistinguishable.

    By default the noise comes from the global generator of PyTorch on the
    device of the input (training does this). A ``torch.Generator`` passed
    to ``forward`` draws it instead, on the generator's device; the export
    passes a CPU generator, so that the noise is the same whether the model
    runs on the CPU or on a GPU.
    """

    def __init__(self, config: ModelConfig = ModelConfig()) -> None:
        super().__init__()
        self.config = config
        self.gcn = GatedGCN(config)

    def forward(self, edge_features: Tensor,
                node_features: Optional[Tensor] = None,
                generator: Optional[torch.Generator] = None) -> Tensor:
        """Compute one logit per arc.

        edge_features  (B, N, N, C) float32, or (B, N, N) when C = 1.
                       Entry [b, i, j] describes arc i -> j.
        node_features  (B, N, A) float32, or None when A = 0.
        generator      source of the noise, or None for the global
                       generator of the input's device.

        Returns (B, N, N) float32 logits. The diagonal has no meaning.
        """
        if edge_features.dim() == 3:
            edge_features = edge_features.unsqueeze(3)
        if edge_features.size(3) != self.config.edge_channels:
            raise ValueError(
                f"the model expects {self.config.edge_channels} arc feature(s) "
                f"per arc, the input has {edge_features.size(3)}")
        batch, n = edge_features.size(0), edge_features.size(1)
        given = 0 if node_features is None else node_features.size(2)
        if given > self.config.node_dim:
            raise ValueError(
                f"{given} node features do not fit into a node input of "
                f"{self.config.node_dim} entries")
        device = edge_features.device if generator is None else generator.device
        node_input = torch.randn((batch, n, self.config.node_dim - given),
                                 generator=generator, dtype=torch.float32,
                                 device=device).to(edge_features.device)
        if node_features is not None:
            node_input = torch.cat([node_input, node_features], dim=2)
        return self.gcn(edge_features, node_input)


def save_checkpoint(path: PathLike, model: GuidanceModel,
                    problem_class: Optional[str] = None,
                    node_features: Optional[int] = None,
                    **extra: Any) -> None:
    """Write a checkpoint file.

    The file is a dictionary saved with ``torch.save``:

        state_dict     the parameters of the model
        config         the size of the network (see ``ModelConfig``)
        problem_class  the class the model was trained for (optional)
        node_features  the number A of node features it was trained with
                       (optional)

    plus the entries of ``extra`` (numbers and strings only).
    """
    cfg = model.config
    payload: Dict[str, Any] = {
        "state_dict": model.state_dict(),
        "config": {
            "node_feature_dim": cfg.node_dim,
            "hidden_dim": cfg.hidden_dim,
            "num_layers": cfg.num_layers,
            "mlp_layers": cfg.mlp_layers,
            "edge_feature_dim": cfg.edge_channels,
        },
        "problem_class": problem_class,
        "node_features": node_features,
    }
    payload.update(extra)
    torch.save(payload, str(path))


@dataclass(frozen=True)
class CheckpointInfo:
    """What a checkpoint file says about its model.

    problem_class  class the model was trained for, None if not recorded.
    node_features  number A of node features it expects, None if not recorded.
    """

    path: Path
    config: ModelConfig
    problem_class: Optional[str]
    node_features: Optional[int]


def load_checkpoint(path: PathLike, device: Union[str, torch.device] = "cpu"
                    ) -> Tuple[GuidanceModel, CheckpointInfo]:
    """Read a checkpoint file and build its model in evaluation mode.

    The file must have the format that ``save_checkpoint`` writes, which is
    also the format of the pretrained files shipped with this package.
    """
    path = Path(path)
    if not path.is_file():
        raise CheckpointError(f"{path}: no such checkpoint file")
    try:
        loaded = torch.load(str(path), map_location=device, weights_only=True)
    except Exception as exc:
        reason = str(exc).split(". ")[0] or type(exc).__name__
        raise CheckpointError(
            f"{path}: not a checkpoint file that torch.load can read with "
            f"weights_only=True ({reason})") from exc
    if (not isinstance(loaded, dict) or "state_dict" not in loaded
            or "config" not in loaded):
        raise CheckpointError(
            f"{path}: expected a dictionary with the entries 'state_dict' and "
            f"'config'")
    raw = loaded["config"]
    try:
        config = ModelConfig(
            node_dim=int(raw["node_feature_dim"]),
            hidden_dim=int(raw["hidden_dim"]),
            num_layers=int(raw["num_layers"]),
            mlp_layers=int(raw.get("mlp_layers", 3)),
            edge_channels=int(raw.get("edge_feature_dim", 1)),
        )
    except KeyError as exc:
        raise CheckpointError(f"{path}: the entry 'config' lacks {exc}") from exc

    model = GuidanceModel(config).to(device)
    try:
        model.load_state_dict(loaded["state_dict"], strict=True)
    except RuntimeError as exc:
        raise CheckpointError(
            f"{path}: the parameters do not fit the network ({exc})") from exc
    model.eval()
    info = CheckpointInfo(path=path, config=config,
                          problem_class=loaded.get("problem_class"),
                          node_features=loaded.get("node_features"))
    return model, info

"""From the logits of the network to the heatmap file of the solver.

A heatmap file holds N rows of N numbers; the number in row i, column j is the
score of arc i -> j. The solver only compares scores: within a row to choose
the arcs that leave a node, and (for problems without constraints) within a
column to choose the arcs that enter a node. It expects non-negative numbers.

The scores written here are the logits themselves, shifted by one constant per
matrix so that the smallest off-diagonal score is 0.001. A shift by a constant
keeps the order within every row and within every column, which are the two
orders the training loss shapes. The diagonal is written as 0.
"""

from __future__ import annotations

from pathlib import Path
from typing import Union

import numpy as np
import torch
from torch import Tensor

PathLike = Union[str, Path]

_SMALLEST_SCORE = 1e-3


def scores_from_logits(logits: Tensor) -> Tensor:
    """Shift logits into heatmap scores.

    logits  (..., N, N) float32, one matrix per instance.

    Returns (..., N, N) float64: ``logits - min + 0.001`` with the minimum
    taken over the off-diagonal entries of each matrix, and 0 on the diagonal.
    The shift is done in float64 so that it cannot merge two distinct float32
    logits.
    """
    n = logits.size(-1)
    diagonal = torch.eye(n, dtype=torch.bool, device=logits.device)
    scores = logits.double()
    lowest = scores.masked_fill(diagonal, float("inf")).amin(dim=(-2, -1),
                                                             keepdim=True)
    return (scores - lowest + _SMALLEST_SCORE).masked_fill(diagonal, 0.0)


def write_heatmap(path: PathLike, scores: np.ndarray) -> None:
    """Write an (N, N) score matrix as text: one row per line, eight decimals."""
    scores = np.asarray(scores, dtype=np.float64)
    if scores.ndim != 2 or scores.shape[0] != scores.shape[1]:
        raise ValueError(f"expected a square matrix, got shape {scores.shape}")
    with open(path, "w", newline="\n") as f:
        for row in scores:
            f.write(" ".join(f"{x:.8f}" for x in row) + "\n")


def read_heatmap(path: PathLike) -> np.ndarray:
    """Read a heatmap file into an (N, N) float64 array."""
    values = np.array(Path(path).read_text().split(), dtype=np.float64)
    n = int(round(len(values) ** 0.5))
    if n * n != len(values):
        raise ValueError(f"{path}: {len(values)} numbers do not form a square "
                         f"matrix")
    return values.reshape(n, n)

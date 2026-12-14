"""From a problem to the input of the guidance network.

The network sees a problem as a complete directed graph on N nodes with

    edge features  (N, N, C) float32   one vector per arc i -> j
    node features  (N, A)    float32   one vector per node

N is the number of nodes of the search: the n nodes of the problem file and,
for a problem with m vehicles, m - 1 depot copies appended as nodes n to
N - 1. A depot copy has the costs of the depot; an arc between two depot nodes
costs 0. This is the layout of the solver, so row i of the resulting heatmap
is row i of the heatmap file.

Features by problem class:

    class    C  edge features                 A  node features
    atsp     1  cost                          0  -
    acvrp    1  cost                          2  is_depot, demand / capacity
    atsptw   1  cost                          3  is_depot, earliest / horizon,
                                                 latest / horizon
    acvrptw  1  cost                          4  is_depot, demand / capacity,
                                                 earliest / horizon,
                                                 latest / horizon
    pdtsp    2  cost, partner flag            3  is_depot, is_pickup,
                                                 is_delivery

    cost          arc cost divided by the largest arc cost of the instance,
                  so that it lies in [0, 1]; the diagonal is 0.
    partner flag  +1 on the arc from a pickup node to its delivery node, -1 on
                  the reverse arc, 0 elsewhere.
    is_depot      1 for the depot and its copies, 0 otherwise.
    demand        0 for the depot and its copies.
    horizon       the latest time of the depot. A depot copy has the window
                  (0, 1) in these units.

Service times are not an input of any model.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Dict, Tuple

import numpy as np

from .problem import PROBLEM_CLASSES, Problem, UnsupportedProblemError

NODE_FEATURES: Dict[str, Tuple[str, ...]] = {
    "atsp": (),
    "acvrp": ("is_depot", "demand/capacity"),
    "atsptw": ("is_depot", "earliest/horizon", "latest/horizon"),
    "acvrptw": ("is_depot", "demand/capacity", "earliest/horizon",
                "latest/horizon"),
    "pdtsp": ("is_depot", "is_pickup", "is_delivery"),
}
EDGE_FEATURES: Dict[str, Tuple[str, ...]] = {
    "atsp": ("cost",),
    "acvrp": ("cost",),
    "atsptw": ("cost",),
    "acvrptw": ("cost",),
    "pdtsp": ("cost", "partner_flag"),
}
assert set(NODE_FEATURES) == set(EDGE_FEATURES) == set(PROBLEM_CLASSES)

# The pickup-and-delivery model was trained on costs that had been divided by
# 10^6 (the unit of its instance generator) and rounded to float32 before the
# division by the largest cost. The network input is the same up to the last
# bit either way; the constant keeps that last bit.
_PDTSP_COST_UNIT = 1e6


@dataclass
class ModelInputs:
    """The input of the network for one instance.

    problem_class  one of ``PROBLEM_CLASSES``.
    edge           (N, N, C) float32 edge features.
    node           (N, A) float32 node features; A = 0 for class ``atsp``.
    """

    problem_class: str
    edge: np.ndarray
    node: np.ndarray

    @property
    def num_nodes(self) -> int:
        return int(self.edge.shape[0])


def normalize_costs(matrix: np.ndarray, precision: type = np.float32) -> np.ndarray:
    """Divide a cost matrix by its largest entry.

    matrix     (N, N) non-negative costs.
    precision  ``np.float32`` or ``np.float64``: the type in which the
               division is carried out.

    Returns (N, N) float32 with entries in [0, 1].

    The two precisions give results that differ in the last bit of a few
    entries. The time-window model was trained with the division in float64,
    the other models with float32; ``build_inputs`` keeps this, because that
    last bit decides whether a published heatmap is reproduced digit by digit.
    """
    m = np.asarray(matrix, dtype=precision)
    largest = float(m.max())
    if not largest > 0:
        raise ValueError("the cost matrix has no positive entry")
    return (m / precision(largest + 1e-8)).astype(np.float32)


def add_depot_copies(matrix: np.ndarray, vehicles: int) -> np.ndarray:
    """Append ``vehicles - 1`` copies of the depot (node 0) to a cost matrix.

    matrix  (n, n) costs. Returns (N, N) with N = n + vehicles - 1, same type:
    a copy has the row and the column of the depot, and an arc between two
    depot nodes costs 0.
    """
    n = matrix.shape[0]
    total = n + vehicles - 1
    out = np.zeros((total, total), dtype=matrix.dtype)
    out[:n, :n] = matrix
    out[n:, :n] = matrix[0, :]
    out[:n, n:] = matrix[:, [0]]
    out[0, n:] = 0
    out[n:, 0] = 0
    return out


def build_inputs(problem: Problem) -> ModelInputs:
    """Compute the edge and node features of a problem (see the module text)."""
    cls = problem.problem_class
    n, total, depot = problem.n, problem.num_nodes, problem.depot
    costs = np.array(problem.matrix)
    if costs.ndim != 2 or costs.shape[0] != costs.shape[1]:
        raise ValueError(f"{problem.name}: the cost matrix must be square")
    if np.any(costs < 0):
        raise UnsupportedProblemError(
            f"{problem.name}: the guidance models need non-negative arc costs")
    np.fill_diagonal(costs, 0)

    node = np.zeros((total, len(NODE_FEATURES[cls])), dtype=np.float32)
    if cls != "atsp":
        node[depot, 0] = 1.0
        node[n:, 0] = 1.0

    if cls == "atsp":
        edge = normalize_costs(costs.astype(np.float32))[..., None]

    elif cls == "acvrp":
        edge = normalize_costs(
            add_depot_copies(costs.astype(np.float32), problem.vehicles))[..., None]
        node[:n, 1] = _demand_share(problem)

    elif cls == "atsptw":
        edge = normalize_costs(costs, np.float64)[..., None]
        node[:n, 1:3] = _window_share(problem)

    elif cls == "acvrptw":
        edge = normalize_costs(
            add_depot_copies(costs.astype(np.float32), problem.vehicles))[..., None]
        node[:n, 1] = _demand_share(problem)
        node[:n, 2:4] = _window_share(problem)
        node[n:, 3] = 1.0

    else:  # pdtsp
        scaled = (costs.astype(np.float64) / _PDTSP_COST_UNIT).astype(np.float32)
        flag = np.zeros((n, n), dtype=np.float32)
        for pickup, delivery in problem.pairs:
            flag[pickup, delivery] = 1.0
            flag[delivery, pickup] = -1.0
            node[pickup, 1] = 1.0
            node[delivery, 2] = 1.0
        edge = np.stack([normalize_costs(scaled), flag], axis=-1)

    return ModelInputs(problem_class=cls, edge=edge, node=node)


def _demand_share(problem: Problem) -> np.ndarray:
    """(n,) float32 demand / capacity, 0 for the depot."""
    if np.any(problem.demands < 0):
        raise UnsupportedProblemError(
            f"{problem.name}: negative demands are not covered by a guidance "
            f"model")
    share = problem.demands.astype(np.float32) / np.float32(problem.capacity)
    share[problem.depot] = 0.0
    return share


def _window_share(problem: Problem) -> np.ndarray:
    """(n, 2) float32 earliest / horizon and latest / horizon."""
    windows = np.asarray(problem.time_windows, dtype=np.float64)
    horizon = float(windows[problem.depot, 1])
    if not horizon > 0:
        raise UnsupportedProblemError(
            f"{problem.name}: the latest time of the depot must be positive; "
            f"it is the unit of the time-window features")
    return (windows / horizon).astype(np.float32)

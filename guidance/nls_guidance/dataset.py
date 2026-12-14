"""Training data: the file format, and a builder from problem files and tours.

A dataset is a folder of ``.npz`` files. Each file holds instances of one
problem class and one size N (the number of nodes of the search), as the
network sees them:

    problem_class  string, one of atsp, acvrp, atsptw, acvrptw, pdtsp
    edge           float32 (B, N, N, C)  edge features (see ``features``)
    node           float32 (B, N, A)     node features; A = 0 for class atsp
    tours          int32 (B, N)          one good tour per instance, or
                   int32 (B, S, N)       S good tours per instance

A tour lists the nodes 0 to N - 1 in the order of the tour (a directed cycle:
the last node is followed by the first). With S tours per instance the
training target of an arc is the share of the S tours that contain it.

Command line (builds a dataset from problem files and the tour files of a
solver run):

    python -m nls_guidance.dataset PROBLEM [PROBLEM ...] --tours DIR --out DIR
"""

from __future__ import annotations

import argparse
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple, Union

import numpy as np

from .features import EDGE_FEATURES, NODE_FEATURES, build_inputs
from .problem import (PROBLEM_CLASSES, Problem, ProblemFormatError,
                      UnsupportedProblemError, collect_problem_files,
                      natural_key, read_problem, read_tour)

PathLike = Union[str, Path]


class DatasetError(ValueError):
    """A dataset file is malformed, or the files of a dataset do not agree."""


@dataclass
class Bucket:
    """All instances of one size N.

    edge   (B, N, N, C) float32
    node   (B, N, A) float32
    tours  (B, N) or (B, S, N) int32
    """

    edge: np.ndarray
    node: np.ndarray
    tours: np.ndarray

    def __len__(self) -> int:
        return int(self.edge.shape[0])


def save_dataset_file(path: PathLike, problem_class: str, edge: np.ndarray,
                      node: np.ndarray, tours: np.ndarray) -> None:
    """Write one dataset file after checking shapes and tours."""
    _check_arrays(str(path), problem_class, edge, node, tours)
    np.savez(str(path), problem_class=np.array(problem_class),
             edge=edge.astype(np.float32, copy=False),
             node=node.astype(np.float32, copy=False),
             tours=tours.astype(np.int32, copy=False))


def _check_arrays(where: str, problem_class: str, edge: np.ndarray,
                  node: np.ndarray, tours: np.ndarray) -> None:
    if problem_class not in PROBLEM_CLASSES:
        raise DatasetError(f"{where}: unknown problem class '{problem_class}'")
    channels = len(EDGE_FEATURES[problem_class])
    features = len(NODE_FEATURES[problem_class])
    if edge.ndim != 4 or edge.shape[1] != edge.shape[2] or edge.shape[3] != channels:
        raise DatasetError(
            f"{where}: 'edge' must have shape (B, N, N, {channels}) for class "
            f"'{problem_class}', found {edge.shape}")
    count, size = edge.shape[0], edge.shape[1]
    if node.shape != (count, size, features):
        raise DatasetError(
            f"{where}: 'node' must have shape ({count}, {size}, {features}) for "
            f"class '{problem_class}', found {node.shape}")
    if tours.ndim not in (2, 3) or tours.shape[0] != count or tours.shape[-1] != size:
        raise DatasetError(
            f"{where}: 'tours' must have shape ({count}, {size}) or "
            f"({count}, S, {size}), found {tours.shape}")
    if not np.array_equal(np.sort(tours, axis=-1),
                          np.broadcast_to(np.arange(size), tours.shape)):
        raise DatasetError(
            f"{where}: every tour must list the nodes 0 to {size - 1} exactly once")


def load_dataset(folders: Sequence[PathLike]) -> Tuple[str, Dict[int, Bucket]]:
    """Read all ``.npz`` files of one or more dataset folders.

    Returns the problem class and one ``Bucket`` per size N. Within a bucket
    the instances are in the order of the sorted file paths.
    """
    files = sorted(str(f) for folder in folders for f in Path(folder).glob("*.npz"))
    if not files:
        raise DatasetError(f"no .npz files in {', '.join(map(str, folders))}")
    problem_class: Optional[str] = None
    parts: Dict[int, List[Bucket]] = {}
    for name in files:
        with np.load(name) as data:
            missing = {"problem_class", "edge", "node", "tours"} - set(data.files)
            if missing:
                raise DatasetError(f"{name}: missing {', '.join(sorted(missing))}")
            cls = str(data["problem_class"])
            part = Bucket(data["edge"], data["node"], data["tours"])
        _check_arrays(name, cls, part.edge, part.node, part.tours)
        if problem_class not in (None, cls):
            raise DatasetError(
                f"{name}: class '{cls}', but other files of the dataset have "
                f"class '{problem_class}'")
        problem_class = cls
        parts.setdefault(part.edge.shape[1], []).append(part)

    buckets: Dict[int, Bucket] = {}
    for size, group in sorted(parts.items()):
        if len({p.tours.shape[1:] for p in group}) != 1:
            raise DatasetError(
                f"the files with N = {size} disagree on the number of tours "
                f"per instance")
        buckets[size] = Bucket(*(np.concatenate([getattr(p, field) for p in group])
                                 for field in ("edge", "node", "tours")))
    assert problem_class is not None
    return problem_class, buckets


def tour_in_model_order(tour: np.ndarray, problem: Problem) -> np.ndarray:
    """Turn a tour of the solver into a tour over the nodes of the network.

    tour  (N,) node numbers as in a tour file (starting at 1), N = n + m - 1.

    Returns (N,) int32 indices starting at 0. For one vehicle this is the same
    cycle. With m vehicles the depot (node 1) and its copies (nodes n + 1 to
    N) cut the tour into m routes. The copies are interchangeable, so the
    cycle is rebuilt in a fixed form: routes in the order of their smallest
    customer, unused vehicles last, separated by the copies in increasing
    order. Two tours with the same routes then give the same training target.
    """
    n, total = problem.n, problem.num_nodes
    if len(tour) != total:
        raise DatasetError(
            f"{problem.name}: the tour has {len(tour)} nodes, the problem has "
            f"{total} ({n} nodes and {total - n} depot copies)")
    tour = np.asarray(tour, dtype=np.int64) - 1
    if problem.vehicles == 1:
        return tour.astype(np.int32)
    start = int(np.flatnonzero(tour == 0)[0])
    routes: List[List[int]] = []
    for node in np.roll(tour, -start):
        if node == 0 or node >= n:
            routes.append([])
        else:
            routes[-1].append(int(node))
    routes.sort(key=lambda r: min(r) if r else total)
    cycle: List[int] = []
    for k, route in enumerate(routes):
        cycle.append(0 if k == 0 else n + k - 1)
        cycle.extend(route)
    return np.array(cycle, dtype=np.int32)


def tour_files_of(problem_file: Path, tour_dir: Path) -> List[Path]:
    """The tour files of ``NAME.EXT``: ``NAME.tour`` and ``NAME.*.tour``."""
    stem = problem_file.stem
    found = set(tour_dir.glob(f"{stem}.tour")) | set(tour_dir.glob(f"{stem}.*.tour"))
    return sorted(found, key=natural_key)


def build_dataset(problem_files: Sequence[PathLike], tour_dir: PathLike,
                  out_dir: PathLike, name: str = "data") -> List[Path]:
    """Build dataset files from problem files and their tour files.

    Every problem needs at least one tour file in ``tour_dir`` (see
    ``tour_files_of``); all problems must have the same number of tours and
    the same problem class. One file ``<out_dir>/<name>_n<N>.npz`` is written
    per size N. All instances are held in memory until they are written; build
    a very large dataset in several calls with different names.
    """
    tour_dir, out_dir = Path(tour_dir), Path(out_dir)
    problem_class: Optional[str] = None
    tours_each: Optional[int] = None
    rows: Dict[int, Tuple[List[np.ndarray], List[np.ndarray], List[np.ndarray]]] = {}
    for problem_file in map(Path, problem_files):
        problem = read_problem(problem_file)
        try:
            inputs = build_inputs(problem)
        except UnsupportedProblemError as exc:
            raise UnsupportedProblemError(f"{problem_file}: {exc}") from None
        if problem_class not in (None, inputs.problem_class):
            raise DatasetError(
                f"{problem_file}: class '{inputs.problem_class}', but earlier "
                f"problems have class '{problem_class}'; a dataset holds one class")
        problem_class = inputs.problem_class
        tour_files = tour_files_of(problem_file, tour_dir)
        if not tour_files:
            raise DatasetError(
                f"{problem_file}: no tour file {problem_file.stem}.tour or "
                f"{problem_file.stem}.*.tour in {tour_dir}")
        if tours_each not in (None, len(tour_files)):
            raise DatasetError(
                f"{problem_file}: {len(tour_files)} tour file(s), but earlier "
                f"problems have {tours_each}")
        tours_each = len(tour_files)
        tours = np.stack([tour_in_model_order(read_tour(t), problem)
                          for t in tour_files])
        edge, node, tour = rows.setdefault(inputs.num_nodes, ([], [], []))
        edge.append(inputs.edge)
        node.append(inputs.node)
        tour.append(tours[0] if tours_each == 1 else tours)
    if problem_class is None:
        raise DatasetError("no problem files given")

    out_dir.mkdir(parents=True, exist_ok=True)
    written: List[Path] = []
    for size, (edge, node, tour) in sorted(rows.items()):
        path = out_dir / f"{name}_n{size}.npz"
        save_dataset_file(path, problem_class, np.stack(edge), np.stack(node),
                          np.stack(tour))
        written.append(path)
    return written


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        prog="python -m nls_guidance.dataset",
        description="Build a training dataset from problem files and tour "
                    "files written by the solver.",
        epilog="The dataset stores, per instance, the edge and node features "
               "of the problem and its tour(s) as node indices from 0. For a "
               "problem with several vehicles the routes of a tour are put in "
               "a fixed order (by smallest customer), because depot copies "
               "are interchangeable. Tours are not checked for feasibility or "
               "quality: the model learns to imitate whatever it is given.")
    parser.add_argument(
        "problems", nargs="+", metavar="PROBLEM",
        help="a problem file, or a folder: all files in it that end in "
             ".atsp, .vrp or .tsp. All problems must be of one class")
    parser.add_argument(
        "--tours", metavar="DIR", required=True,
        help="folder with the tour files. The tours of NAME.EXT are "
             "DIR/NAME.tour and DIR/NAME.*.tour; every problem needs the same "
             "number of tours (one or more)")
    parser.add_argument(
        "--out", metavar="DIR", required=True,
        help="dataset folder (created if missing); one file "
             "NAME_n<N>.npz is written per instance size N")
    parser.add_argument(
        "--name", default="data",
        help="prefix of the dataset files (default: data). Use different "
             "names to add several sets to one dataset folder")
    args = parser.parse_args(argv)
    try:
        files = collect_problem_files(args.problems)
        written = build_dataset(files, args.tours, args.out, args.name)
    except (ProblemFormatError, UnsupportedProblemError, DatasetError,
            FileNotFoundError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    for path in written:
        with np.load(path) as data:
            print(f"{path}: {data['edge'].shape[0]} instances, "
                  f"edge {data['edge'].shape[1:]}, node {data['node'].shape[1:]}, "
                  f"tours {data['tours'].shape[1:]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

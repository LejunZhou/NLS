"""Reader for the problem files of the solver.

A problem file is a TSPLIB file with an explicit full cost matrix; its format
is described in ``docs/file-formats.md``. This module reads the entries that
define a routing problem (cost matrix, time windows, service times, capacity,
demands, vehicles, depot, pickup-and-delivery pairs) into a ``Problem``.

Node numbers in the file start at 1. All arrays of a ``Problem`` are indexed
from 0: node k of the file is index k - 1.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Dict, List, Optional, Sequence, Tuple, Union

import numpy as np

PathLike = Union[str, Path]

PROBLEM_CLASSES = ("atsp", "acvrp", "atsptw", "acvrptw", "pdtsp")
PROBLEM_SUFFIXES = (".atsp", ".vrp", ".tsp")


class ProblemFormatError(ValueError):
    """A problem file is malformed or uses an entry this reader does not know."""


class UnsupportedProblemError(ValueError):
    """The problem is well formed, but no guidance model covers its constraints."""


@dataclass
class Problem:
    """A routing problem on n nodes.

    name          name of the instance.
    matrix        (n, n) arc costs; ``matrix[i, j]`` is the cost of arc
                  i -> j. The diagonal is not used.
    vehicles      number m of vehicles.
    depot         index of the depot (0 unless a DEPOT_SECTION says otherwise).
    capacity      capacity of every vehicle, or None.
    demands       (n,) demand of every node, or None.
    time_windows  (n, 2) earliest and latest time of every node, or None.
    service_times (n,) service time of every node, or None. No guidance model
                  takes service times as an input; they are read for
                  completeness.
    pairs         (k, 2) index of the pickup node and of the delivery node of
                  every pickup-and-delivery pair, or None.
    """

    name: str
    matrix: np.ndarray
    vehicles: int = 1
    depot: int = 0
    capacity: Optional[int] = None
    demands: Optional[np.ndarray] = None
    time_windows: Optional[np.ndarray] = None
    service_times: Optional[np.ndarray] = None
    pairs: Optional[np.ndarray] = None

    @property
    def n(self) -> int:
        """Number of nodes of the problem file."""
        return int(self.matrix.shape[0])

    @property
    def num_nodes(self) -> int:
        """Number N of nodes of the search: n plus one depot copy for every
        vehicle after the first. Heatmaps and tours have this size."""
        return self.n + self.vehicles - 1

    @property
    def problem_class(self) -> str:
        """The class of the problem, one of ``PROBLEM_CLASSES``.

        atsp     no constraints
        acvrp    capacity (one or more vehicles)
        atsptw   time windows
        acvrptw  capacity and time windows
        pdtsp    pickup and delivery (one vehicle)
        """
        has_capacity = self.capacity is not None or self.demands is not None
        has_windows = self.time_windows is not None
        if self.pairs is not None:
            if has_capacity or has_windows or self.vehicles > 1:
                raise UnsupportedProblemError(
                    f"{self.name}: pickup and delivery combined with capacity, "
                    f"time windows or several vehicles is not covered by a "
                    f"guidance model")
            return "pdtsp"
        if has_capacity:
            if self.capacity is None or self.demands is None:
                raise UnsupportedProblemError(
                    f"{self.name}: a problem with capacity needs both CAPACITY "
                    f"and DEMAND_SECTION")
            return "acvrptw" if has_windows else "acvrp"
        if self.vehicles > 1:
            raise UnsupportedProblemError(
                f"{self.name}: several vehicles without CAPACITY and "
                f"DEMAND_SECTION are not covered by a guidance model")
        return "atsptw" if has_windows else "atsp"


_SPECIFICATION = ("NAME", "COMMENT", "TYPE", "DIMENSION", "EDGE_WEIGHT_TYPE",
                  "EDGE_WEIGHT_FORMAT", "CAPACITY", "VEHICLES", "SERVICE_TIME")
_TYPES = ("ATSP", "TSP", "TSPTW", "ACVRP")
_SECTIONS = ("EDGE_WEIGHT_SECTION", "TIME_WINDOW_SECTION",
             "SERVICE_TIME_SECTION", "DEMAND_SECTION", "DEPOT_SECTION",
             "PICKUP_AND_DELIVERY_SECTION")
_KEYWORD = re.compile(r"([A-Za-z_][A-Za-z_0-9]*)\s*[:=]?\s*(.*)$")
_NUMBER_START = re.compile(r"[-+.0-9]")


def read_problem(path: PathLike) -> Problem:
    """Read a problem file.

    Raises ``ProblemFormatError`` with the name of the file and a description
    of the defect if the file cannot be understood.
    """
    path = Path(path)
    try:
        lines = path.read_text().splitlines()
    except OSError as exc:
        raise ProblemFormatError(f"{path}: cannot read the file ({exc})") from exc

    def fail(message: str) -> ProblemFormatError:
        return ProblemFormatError(f"{path}: {message}")

    spec: Dict[str, str] = {}
    sections: Dict[str, List[str]] = {}
    pos = 0
    while pos < len(lines):
        line = lines[pos].strip()
        pos += 1
        if not line:
            continue
        match = _KEYWORD.match(line)
        if match is None:
            raise fail(f"line {pos}: expected a keyword, found '{line[:40]}'")
        key, value = match.group(1).upper(), match.group(2).strip()
        if key == "EOF":
            break
        if key in _SPECIFICATION:
            if sections and key in ("TYPE", "DIMENSION", "EDGE_WEIGHT_TYPE",
                                    "EDGE_WEIGHT_FORMAT", "VEHICLES"):
                raise fail(f"line {pos}: {key} must come before the first section")
            spec[key] = value
        elif key in _SECTIONS:
            if key in sections:
                raise fail(f"line {pos}: {key} occurs twice")
            tokens = value.split()
            while pos < len(lines):
                stripped = lines[pos].strip()
                if stripped and not _NUMBER_START.match(stripped):
                    break
                tokens.extend(stripped.split())
                pos += 1
            sections[key] = tokens
        else:
            raise fail(
                f"line {pos}: unknown keyword '{match.group(1)}'. Known entries: "
                f"{', '.join(_SPECIFICATION + _SECTIONS)}, EOF")

    def integer(key: str, minimum: int) -> int:
        try:
            number = int(spec[key])
        except ValueError:
            raise fail(f"{key} must be an integer, found '{spec[key]}'") from None
        if number < minimum:
            raise fail(f"{key} must be at least {minimum}, found {number}")
        return number

    if spec.get("TYPE", "ATSP").upper() not in _TYPES:
        raise fail(f"TYPE must be one of {', '.join(_TYPES)}, found "
                   f"'{spec['TYPE']}'")
    if "DIMENSION" not in spec:
        raise fail("the DIMENSION entry is missing")
    n = integer("DIMENSION", 3)
    if spec.get("EDGE_WEIGHT_TYPE", "EXPLICIT").upper() != "EXPLICIT":
        raise fail(f"EDGE_WEIGHT_TYPE must be EXPLICIT, found "
                   f"'{spec['EDGE_WEIGHT_TYPE']}'")
    if spec.get("EDGE_WEIGHT_FORMAT", "FULL_MATRIX").upper() != "FULL_MATRIX":
        raise fail(f"EDGE_WEIGHT_FORMAT must be FULL_MATRIX, found "
                   f"'{spec['EDGE_WEIGHT_FORMAT']}'")
    vehicles = integer("VEHICLES", 1) if "VEHICLES" in spec else 1
    capacity = integer("CAPACITY", 1) if "CAPACITY" in spec else None

    def numbers(key: str, count: int, what: str, whole: bool) -> np.ndarray:
        tokens = sections[key]
        if len(tokens) != count:
            raise fail(f"{key} must hold {what} ({count} numbers), found "
                       f"{len(tokens)}")
        try:
            values = np.array(tokens, dtype=np.float64)
        except ValueError:
            raise fail(f"{key} holds an entry that is not a number") from None
        if not whole:
            return values
        if not np.all(values == np.rint(values)):
            raise fail(f"{key} must hold integers only")
        return np.rint(values).astype(np.int64)

    def per_node(table: np.ndarray, key: str) -> np.ndarray:
        """Order the rows of a section by their node number (first column)."""
        ids = table[:, 0]
        if not np.array_equal(np.sort(ids), np.arange(1, n + 1)):
            raise fail(f"{key} must have exactly one line for each of the "
                       f"nodes 1 to {n}")
        return table[np.argsort(ids), 1:]

    if "EDGE_WEIGHT_SECTION" not in sections:
        raise fail("the EDGE_WEIGHT_SECTION is missing")
    matrix = numbers("EDGE_WEIGHT_SECTION", n * n,
                     f"{n} rows of {n} arc costs", whole=True).reshape(n, n)
    np.fill_diagonal(matrix, 0)

    depot = 0
    if "DEPOT_SECTION" in sections:
        ids = [t for t in sections["DEPOT_SECTION"] if t != "-1"]
        if len(ids) != 1 or not ids[0].isdigit() or not 1 <= int(ids[0]) <= n:
            raise fail("DEPOT_SECTION must name one depot between 1 and "
                       f"{n}, followed by -1")
        depot = int(ids[0]) - 1
    if vehicles > 1 and depot != 0:
        raise fail("with several vehicles the depot must be node 1")

    demands = None
    if "DEMAND_SECTION" in sections:
        table = numbers("DEMAND_SECTION", 2 * n, f"{n} lines 'node demand'",
                        whole=True).reshape(n, 2)
        demands = per_node(table, "DEMAND_SECTION")[:, 0]

    time_windows = None
    if "TIME_WINDOW_SECTION" in sections:
        table = numbers("TIME_WINDOW_SECTION", 3 * n,
                        f"{n} lines 'node earliest latest'",
                        whole=False).reshape(n, 3)
        time_windows = np.ascontiguousarray(
            per_node(table, "TIME_WINDOW_SECTION"))
        if np.any(time_windows < 0):
            raise fail("TIME_WINDOW_SECTION: times must not be negative")
        if np.any(time_windows[:, 0] > time_windows[:, 1]):
            raise fail("TIME_WINDOW_SECTION: earliest exceeds latest")

    service_times = None
    if "SERVICE_TIME_SECTION" in sections:
        count = n + vehicles - 1
        table = numbers("SERVICE_TIME_SECTION", 2 * count,
                        f"{count} lines 'node time'", whole=False).reshape(count, 2)
        order = np.argsort(table[:, 0])
        if not np.array_equal(table[order, 0], np.arange(1, count + 1)):
            raise fail(f"SERVICE_TIME_SECTION must have exactly one line for "
                       f"each of the nodes 1 to {count}")
        service_times = table[order, 1][:n].copy()
    if "SERVICE_TIME" in spec:
        try:
            common = float(spec["SERVICE_TIME"])
        except ValueError:
            raise fail(f"SERVICE_TIME must be a number, found "
                       f"'{spec['SERVICE_TIME']}'") from None
        if common != 0 or service_times is None:
            service_times = np.full(n, common, dtype=np.float64)
    if service_times is not None:
        service_times[depot] = 0.0

    pairs = None
    if "PICKUP_AND_DELIVERY_SECTION" in sections:
        table = numbers(
            "PICKUP_AND_DELIVERY_SECTION", 7 * n,
            f"{n} lines 'node demand earliest latest service pickup delivery'",
            whole=True).reshape(n, 7)
        table = per_node(table, "PICKUP_AND_DELIVERY_SECTION")
        if np.any(table[:, :4] != 0):
            raise fail("PICKUP_AND_DELIVERY_SECTION: the fields demand, "
                       "earliest, latest and service must be 0")
        pairs = _read_pairs(table[:, 4], table[:, 5], depot, fail)

    return Problem(name=spec.get("NAME", path.stem) or path.stem, matrix=matrix,
                   vehicles=vehicles, depot=depot, capacity=capacity,
                   demands=demands, time_windows=time_windows,
                   service_times=service_times, pairs=pairs)


def _read_pairs(pickup_of: np.ndarray, delivery_of: np.ndarray, depot: int,
                fail: Callable[[str], ProblemFormatError]) -> np.ndarray:
    """Turn the last two columns of a pickup-and-delivery section into pairs.

    pickup_of[i]   number of the pickup node of node i + 1, 0 if it has none.
    delivery_of[i] number of the delivery node of node i + 1, 0 if it has none.

    Returns (k, 2) indices (pickup, delivery).
    """
    n = len(pickup_of)
    pairs: List[Tuple[int, int]] = []
    for i in range(n):
        p, d = int(pickup_of[i]), int(delivery_of[i])
        if not (0 <= p <= n and 0 <= d <= n):
            raise fail(f"PICKUP_AND_DELIVERY_SECTION: node {i + 1} names a node "
                       f"outside 1 to {n}")
        if p and d:
            raise fail(f"PICKUP_AND_DELIVERY_SECTION: node {i + 1} is both a "
                       f"pickup and a delivery")
        if (p or d) and i == depot:
            raise fail("PICKUP_AND_DELIVERY_SECTION: the depot cannot belong "
                       "to a pair")
        if d:
            if int(pickup_of[d - 1]) != i + 1:
                raise fail(f"PICKUP_AND_DELIVERY_SECTION: node {i + 1} names "
                           f"delivery {d}, which does not name it back")
            pairs.append((i, d - 1))
        elif p and int(delivery_of[p - 1]) != i + 1:
            raise fail(f"PICKUP_AND_DELIVERY_SECTION: node {i + 1} names "
                       f"pickup {p}, which does not name it back")
    if not pairs:
        raise fail("PICKUP_AND_DELIVERY_SECTION defines no pair")
    return np.array(pairs, dtype=np.int64)


def read_tour(path: PathLike) -> np.ndarray:
    """Read the TOUR_SECTION of a tour file written by the solver.

    Returns the node numbers of the file (starting at 1) in tour order, as an
    int64 array. For a problem with m vehicles the tour has n + m - 1 nodes.
    """
    path = Path(path)
    try:
        lines = path.read_text().splitlines()
    except OSError as exc:
        raise ProblemFormatError(f"{path}: cannot read the file ({exc})") from exc
    start = next((k for k, line in enumerate(lines)
                  if line.strip().upper().startswith("TOUR_SECTION")), None)
    if start is None:
        raise ProblemFormatError(f"{path}: no TOUR_SECTION")
    nodes: List[int] = []
    for line in lines[start + 1:]:
        for token in line.split():
            if token == "-1" or token.upper() == "EOF":
                break
            if not token.isdigit():
                raise ProblemFormatError(
                    f"{path}: TOUR_SECTION holds '{token}', expected a node number")
            nodes.append(int(token))
        else:
            continue
        break
    tour = np.array(nodes, dtype=np.int64)
    if len(tour) == 0 or not np.array_equal(np.sort(tour),
                                             np.arange(1, len(tour) + 1)):
        raise ProblemFormatError(
            f"{path}: TOUR_SECTION must list every node from 1 to "
            f"{len(tour)} exactly once")
    return tour


def natural_key(path: PathLike) -> List[Union[int, str]]:
    """Sort key that orders file names by the numbers they contain
    (``2.atsp`` before ``10.atsp``)."""
    parts = re.split(r"(\d+)", Path(path).name.lower())
    return [int(p) if p.isdigit() else p for p in parts]


def collect_problem_files(paths: Sequence[PathLike]) -> List[Path]:
    """Expand the command-line arguments into a list of problem files.

    A file is taken as it is. A folder stands for the files in it that end in
    ``.atsp``, ``.vrp`` or ``.tsp``, in natural order of their names.
    """
    files: List[Path] = []
    for entry in map(Path, paths):
        if entry.is_dir():
            found = sorted((f for f in entry.iterdir()
                            if f.is_file() and f.suffix.lower() in PROBLEM_SUFFIXES),
                           key=natural_key)
            if not found:
                raise FileNotFoundError(
                    f"{entry}: no problem files ({', '.join(PROBLEM_SUFFIXES)})")
            files.extend(found)
        elif entry.is_file():
            files.append(entry)
        else:
            raise FileNotFoundError(f"{entry}: no such file or folder")
    return files

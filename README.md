# NLS

NLS is a local-search solver for asymmetric routing problems that works
directly on the directed graph of the problem, without the usual
transformation into a symmetric problem of twice the size. Its search
is guided by a heatmap, a score for every arc that is predicted by a
graph neural network, and it handles five problem classes: ATSP, ACVRP,
ATSPTW, ACVRPTW and PDTSP.

| Class | Problem | Constraints |
|---|---|---|
| ATSP | asymmetric traveling salesman problem | none |
| ACVRP | asymmetric capacitated vehicle routing problem | capacity, several vehicles |
| ATSPTW | ATSP with time windows | time windows, service times |
| ACVRPTW | ACVRP with time windows | capacity, several vehicles, time windows, service times |
| PDTSP | pickup-and-delivery traveling salesman problem | every pickup before its delivery |

Pickup and delivery can also be combined with a capacity, several
vehicles and time windows.

## Repository layout

```
README.md            this file
LICENSE              license of this project's own code (MIT)
NOTICE.md            where the code comes from, and under which licenses
LICENSE-LKH-AMZ.txt  license of the LKH-AMZ code
solver/              the solver (C)
  Makefile
  src/nls.c          entry point: reads the problem and chooses a search core
  src/dispatch.h     the rule for that choice
  src/atsp/          search core for problems without side constraints
  src/constrained/   search core for capacity, time windows, pickup and delivery
  src/base/          files shared by both cores (LKH-AMZ)
guidance/            the guidance package (Python): model, heatmap export, training,
                     pretrained checkpoints
examples/            one small instance per problem class, with expected results
tests/               regression suite, tour verifier, brute-force certifier
docs/                architecture.md (how the solver works), parameters.md and
                     file-formats.md (its interface), guidance.md, examples.md,
                     tests.md
```

## Quick start

Every step starts at the top of the repository. The commands are
written with `python`; where Python 3 is installed under the name
`python3`, as on most Linux systems, type `python3` instead.

### 1. Build the solver

Linux:

```
cd solver
make
```

Windows (MinGW):

```
cd solver
mingw32-make
```

The result is the executable `solver/nls` (`solver\nls.exe` on
Windows). The build needs gcc, GNU make and GNU binutils; add `-j4` for
a parallel build.

### 2. Run an example

Linux:

```
cd examples/atsp
../../solver/nls atsp.par
```

Windows:

```
cd examples\atsp
..\..\solver\nls.exe atsp.par
```

The run prints

```
NLS: TYPE=ATSP constraints=[] -> atsp core
atsp: Cost = 375_375, Runs = 1, Time = 0.01 sec.
```

and writes the tour to `atsp.tour`. The line that starts with `NLS:`
goes to standard error and the other one to standard output, so a
terminal may show them in either order. The line with `Cost =` is the
result, `Cost = <P>_<cost>`: the second number is the cost of the tour,
and the tour meets all constraints exactly when the two numbers are
equal. The solver takes one argument, a parameter file:

```
PROBLEM_FILE = atsp.atsp
HEATMAP_FILE = atsp.heat
MAX_TRIALS = 100
SEED = 1
TOUR_FILE = atsp.tour
```

File names in it are relative to the directory the solver is started
in. `examples/` has one such example for every problem class;
[docs/examples.md](docs/examples.md) explains the output and the tour
of each, and for several vehicles how the tour splits into routes.

### 3. Export a heatmap with the guidance package

The heatmaps of the examples follow a simple rule, so that the examples
run without a model. Heatmaps for real use are computed by a trained
graph network. The guidance package holds a pretrained model for each
problem class and writes the heatmap of a problem file. It needs
Python 3 with PyTorch and NumPy
(`pip install -r guidance/requirements.txt`); a GPU is optional.

```
cd guidance
python -m nls_guidance.export ../examples/acvrp/acvrp.vrp --out heatmaps
```

This writes `guidance/heatmaps/acvrp.heat`. To solve the example with
this heatmap, save the following lines as
`examples/acvrp/acvrp_learned.par`. They are the lines of `acvrp.par`
with another heatmap file and another tour file:

```
PROBLEM_FILE = acvrp.vrp
HEATMAP_FILE = ../../guidance/heatmaps/acvrp.heat
MAX_TRIALS = 100
SEED = 1
TOUR_FILE = acvrp_learned.tour
```

Then run the solver in the folder of the example (on Windows with
`..\..\solver\nls.exe`):

```
cd examples/acvrp
../../solver/nls acvrp_learned.par
```

The run ends with a result line like that of step 2; on this small
instance it finds the optimal cost again (`Cost = 564_564`). The
options of the export command, the training of new models
(`python -m nls_guidance.train`) and the instances that the pretrained
models were trained on are described in
[docs/guidance.md](docs/guidance.md).

### 4. Run the tests

From the top of the repository, on Linux and on Windows:

```
python tests/run_tests.py
```

The suite needs Python 3 and no packages. It solves tiny instances with
known optimum, checks every tour with an independent verifier, feeds
the solver malformed files, and runs the examples. It takes a few
seconds and ends with `ALL TESTS PASSED`. See
[docs/tests.md](docs/tests.md).

To check a tour of your own:

```
python tests/verify_tour.py problem-file tour-file
```

## How it works

The executable contains two search cores and an entry point. The entry
point (`src/nls.c`) scans the problem file: a file of type ATSP or TSP
without a constraint keyword goes to the ATSP core (`src/atsp`), every
other file to the constrained core (`src/constrained`). One line on
standard error names the choice. Both cores keep the tour as a directed
ring and use moves that exchange arcs without reversing any part of the
tour. The constrained core gives every tour a penalty (excess load,
deliveries ahead of their pickups, lateness) and compares tours by
penalty first and cost second; m vehicles are handled as one tour
through the nodes and m - 1 copies of the depot.

For every node the solver keeps the arcs with the highest heatmap
scores (8 by default) as candidates and generates its moves from these
lists: the heatmap decides where the search looks, the costs decide
which moves are accepted. A run makes `MAX_TRIALS` trials. Each trial
builds a start tour, improves it to a local optimum with Lin-Kernighan
style moves and keeps it if it is the best so far. Later trials restart
from a new tour built around the arcs of the best tour, or from the
best tour after a random perturbation.

[docs/architecture.md](docs/architecture.md) explains the search in
detail and names the functions and files that implement each part.

## Documentation

- [docs/architecture.md](docs/architecture.md): how the solver works:
  the idea, the life of a run, the two search cores file by file, the
  constants one might tune, and where to start when adding a constraint
  or a move.
- [docs/parameters.md](docs/parameters.md): how to run the solver, all
  keywords of the parameter file, the output, exit codes and limits.
- [docs/file-formats.md](docs/file-formats.md): the problem file for
  every problem class with complete small examples, the heatmap file,
  the tour file, the choice of the search core, and the optional input
  files.
- [docs/guidance.md](docs/guidance.md): the guidance package: heatmap
  export, training, the dataset format and the pretrained models.
- [docs/examples.md](docs/examples.md): the examples, one per problem
  class.
- [docs/tests.md](docs/tests.md): the test suite, the tour verifier and
  the certifier.

## Requirements

- Solver: gcc, GNU make and GNU binutils (`ld`, `objcopy`). On Windows:
  MinGW with `mingw32-make`. No libraries beyond the C standard
  library.
- Tests and examples: Python 3, standard library only.
- Guidance package: Python 3 with PyTorch and NumPy (see
  [docs/guidance.md](docs/guidance.md)). The solver itself does not
  need Python.

## Known limitations

- The solver is a heuristic. It gives no proof of optimality, and for a
  constrained problem the best tour it finds can still violate
  constraints; the run then ends normally (exit code 0), and only the
  result line shows it (`Cost = <P>_<cost>` with two different
  numbers).
- Problem files must give the costs as an explicit full matrix of
  integers (`EDGE_WEIGHT_TYPE : EXPLICIT`,
  `EDGE_WEIGHT_FORMAT : FULL_MATRIX`). Coordinates and other TSPLIB
  formats are not read.
- Every arc cost times `PRECISION` must fit in a 32-bit integer: with
  the default `PRECISION = 100` an arc cost must not exceed 21,474,836.
  A larger cost is rejected with a message; set `PRECISION = 1` for
  such data.
- Several vehicles need `TYPE : ACVRP` with a capacity, one depot
  (node 1) and identical vehicles. The number of vehicles is an upper
  limit and is not minimized.
- Time windows and service times should be integers; real values are
  truncated step by step. A latest time of exactly 1000000 means "no
  deadline".
- Fixed edges (`FIXED_EDGES_SECTION`) are not supported; a problem
  file that has them is rejected.
- One run per start of the program (`RUNS = 1`).
- Very small instances gain little from many trials. A kick changes at
  least 4 and at most n/2 arcs of the tour, so with fewer than 8 nodes
  the kick restart of the constrained core leaves the best tour as it
  is, and the result is the local optimum of the first trial. For such
  sizes `tests/certify.py` gives the optimum.
- The choice of the search core looks at keywords, not at values: a
  pure ATSP file that contains a line such as `VEHICLES : 1` is solved
  by the constrained core.
- The `TOUR_FILE` is opened only after the search. If it cannot be
  written, the result line is still printed and the run ends with an
  error message and exit code 1.
- A pretrained model reflects the instances it was trained on (problem
  class, size, cost structure); see
  [docs/guidance.md](docs/guidance.md).

The section *Limits* of [docs/parameters.md](docs/parameters.md) gives
the exact conditions and the error messages.

## License and acknowledgment

The solver builds on LKH-AMZ by Keld Helsgaun, which is distributed
under the MIT license ([LICENSE-LKH-AMZ.txt](LICENSE-LKH-AMZ.txt)). The
files in `solver/src/base` are, with two exceptions, LKH-AMZ files, most
of them unchanged, and the files of the two search cores started from
the LKH-AMZ files of the same names. The search cores re-implement ideas of LKH-3, also by
Keld Helsgaun, for directed tours: the trial loop, the Lin-Kernighan
descent with sequential 5-exchanges, the non-sequential moves, the tour
merging and the penalty functions for constrained problems. They
contain no code of LKH-3. [NOTICE.md](NOTICE.md) states the origin of
every part of the repository.

The project's own code is distributed under the MIT license
([LICENSE](LICENSE)).

## Citation

If you use this software in academic work, please cite the paper that
describes it.

```
[PLACEHOLDER -- the reference of the paper will be added here by the authors]
```

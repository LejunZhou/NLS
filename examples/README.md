# Examples

One small, self-contained instance per problem class. Each folder holds
a problem file, a heatmap file, a parameter file and a README that
shows the command, the expected output and how to read the tour.

| Folder | Problem class | Instance | Result |
|---|---|---|---|
| [atsp](atsp/README.md) | ATSP | 15 nodes | cost 375 |
| [acvrp](acvrp/README.md) | ACVRP: capacity, several vehicles | 13 nodes, 3 vehicles | cost 564 |
| [atsptw](atsptw/README.md) | ATSPTW: time windows | 12 nodes | cost 499 |
| [acvrptw](acvrptw/README.md) | ACVRPTW: capacity and time windows | 13 nodes, 3 vehicles | cost 495 |
| [pdtsp](pdtsp/README.md) | PDTSP: pickup and delivery | 11 nodes, 5 pairs | cost 414 |

The folder `atsp` also has a parameter file for a run without a
heatmap.

## Running an example

Build the solver first (see the README at the top of the repository).
Then start it in the folder of the example, because the file names in
a parameter file are relative to the directory the solver is started
in:

```
cd examples/atsp
../../solver/nls atsp.par
```

On Windows the executable is `nls.exe`; in `cmd` and in PowerShell the
command is `..\..\solver\nls.exe atsp.par`.

Every run prints one line on standard error that names the search core,
and ends with the result line on standard output (a terminal may show
the two lines in either order):

```
atsp: Cost = 375_375, Runs = 1, Time = 0.01 sec.
```

The second number of `Cost = <P>_<cost>` is the cost of the tour. The
tour meets all constraints exactly when the two numbers are equal. The
tour itself is written to the file named by `TOUR_FILE`.

With the parameter files of these folders the solver finds the optimal
cost of every instance, on Linux and on Windows. The optima in the
table were confirmed by an exact method (dynamic programming over
subsets of nodes).

## Checking a tour

`tests/verify_tour.py` reads a problem file and a tour file, recomputes
the cost and checks every constraint without using any code of the
solver:

```
cd examples/acvrptw
python ../../tests/verify_tour.py acvrptw.vrp acvrptw.tour --schedule
```

It prints the routes of the vehicles with their loads and, with
`--schedule`, the arrival time at every node. The regression tests
(`python tests/run_tests.py`) run all examples and check them in this
way. Where Python 3 is installed under the name `python3`, type
`python3` in these commands.

## The heatmaps

A heatmap gives every arc a score; the solver searches among the arcs
with the highest scores of every node. In normal use the heatmap is the
output of a trained model and is exported by the guidance package (see
`guidance/` at the top of the repository).

The heatmaps in these folders are not learned, so that the examples run
without a model. They follow the rule score = 1 / (1 + cost) and were
written by `cost_heatmap.py`:

```
python cost_heatmap.py atsp/atsp.atsp atsp/atsp.heat
```

For a problem with m vehicles the script adds m - 1 rows and columns
for the copies of the depot. The script is also a simple way to get a
first heatmap for an instance of your own; such a heatmap makes the
solver search among the cheapest arcs of every node and uses no
information about demands, time windows or pairs.

The file formats are described in `docs/file-formats.md`, the
parameter file and the output in `docs/parameters.md`.

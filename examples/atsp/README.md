# Example: ATSP

An asymmetric traveling salesman problem with 15 nodes and no side
constraints.

| File | Content |
|---|---|
| `atsp.atsp` | the problem file: a 15 x 15 matrix of integer arc costs |
| `atsp.heat` | the heatmap: one score per arc |
| `atsp.par` | the parameter file |
| `atsp_no_heatmap.par` | a parameter file for a run without a heatmap |

## Run

```
cd examples/atsp
../../solver/nls atsp.par
```

On Windows the executable is `nls.exe` (in `cmd` and in PowerShell:
`..\..\solver\nls.exe atsp.par`). All file names in the parameter file
are relative to the directory the solver is started in, so start it in
this folder.

`atsp.par`:

```
PROBLEM_FILE = atsp.atsp
HEATMAP_FILE = atsp.heat
MAX_TRIALS = 100
SEED = 1
TOUR_FILE = atsp.tour
```

## Expected output

```
NLS: TYPE=ATSP constraints=[] -> atsp core
atsp: Cost = 375_375, Runs = 1, Time = 0.01 sec.
```

- The first line is written to standard error. It says which of the two
  search cores solves the problem: the file has type ATSP and no
  constraint keyword, so the ATSP core runs.
- The last line is the result, `Cost = <P>_<cost>`. The second number
  is the cost of the best tour. The two numbers are equal exactly when
  the tour meets all constraints, which is always the case for a
  problem without constraints. The label in front is the name of the
  problem file without directory and extension. The time varies from
  run to run.

For this instance 375 is the optimal cost.

## The tour

The run writes `atsp.tour`:

```
NAME : atsp.375_375.tour
COMMENT : Cost = 375_375
COMMENT : Found by LKH-AMZ [Keld Helsgaun] <date and time of the run>
COMMENT : TW viol.: 0 #: 0
TYPE : TOUR
DIMENSION : 15
TOUR_SECTION
1
6
11
14
15
2
4
7
9
8
12
10
5
13
3
-1
EOF
```

`TOUR_SECTION` lists the nodes in the order of the tour, starting at
node 1. The tour is directed and closed: each node is followed by its
successor, and node 3, the last one, is followed by node 1. The cost is
the sum of the matrix entries along the tour. Row i of the matrix holds
the costs of the arcs that leave node i, so the first arc, 1 -> 6, costs
the sixth number of the first row:

```
9 + 28 + 30 + 17 + 33 + 42 + 3 + 48 + 47 + 30 + 15 + 12 + 38 + 11 + 12 = 375
```

The second comment line is the signature of the LKH-AMZ code that
writes the file; it ends with the date and time of the run.

## Check the tour

```
python ../../tests/verify_tour.py atsp.atsp atsp.tour
```

```
problem     : 15 nodes
constraints : none
tour        : 1 6 11 14 15 2 4 7 9 8 12 10 5 13 3 1   cost 375
cost        : 375
result      : FEASIBLE
```

## The heatmap

`atsp.heat` has 15 rows of 15 numbers. The number in row i, column j is
the score of arc i -> j; a higher score marks an arc that is more likely
to be part of a good tour. For every node the solver keeps the 8 arcs
with the highest scores (`HEATMAP_CANDIDATES`) and searches among these
arcs only.

The heatmap of this example is not learned. It follows a simple rule,
score = 1 / (1 + cost), and was written by

```
python ../cost_heatmap.py atsp.atsp atsp.heat
```

It stands in for the heatmap of a trained model, which the guidance
package exports in the same format (see `guidance/` at the top of the
repository).

## Without a heatmap

```
../../solver/nls atsp_no_heatmap.par
```

`atsp_no_heatmap.par` has no `HEATMAP_FILE` entry. The solver then
computes its candidate lists the way LKH does, from the costs alone.

```
NLS: TYPE=ATSP constraints=[] -> atsp core
atsp: Cost = 375_375, Runs = 1, Time = 0.00 sec.
```

The tour is written to `atsp_no_heatmap.tour`.

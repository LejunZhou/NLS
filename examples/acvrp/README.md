# Example: ACVRP

An asymmetric capacitated vehicle routing problem: a depot (node 1),
12 customers with a total demand of 68, and 3 vehicles of capacity 27.
Every vehicle starts at the depot, serves a route and returns.

| File | Content |
|---|---|
| `acvrp.vrp` | the problem file: cost matrix, capacity, number of vehicles, demands |
| `acvrp.heat` | the heatmap: 15 x 15 scores |
| `acvrp.par` | the parameter file |

## Run

```
cd examples/acvrp
../../solver/nls acvrp.par
```

On Windows the executable is `nls.exe`.

`acvrp.par`:

```
PROBLEM_FILE = acvrp.vrp
HEATMAP_FILE = acvrp.heat
MAX_TRIALS = 100
SEED = 1
TOUR_FILE = acvrp.tour
```

## Expected output

```
NLS: TYPE=ACVRP constraints=[CAPACITY,VEHICLES,DEMAND_SECTION,DEPOT_SECTION] -> constrained core
acvrp: Cost = 564_564, Runs = 1, Time = 0.02 sec.
```

- The first line (standard error) lists the constraint keywords found
  in the problem file; they send the problem to the constrained core.
- The solver searches one tour over 15 nodes: the 13 nodes of the file
  and 2 copies of the depot (see below).
- `Cost = 564_564`: the two numbers are equal, so no vehicle is
  overloaded, and the total cost of the routes is 564. With an
  overloaded vehicle the first number would be larger than the second.

For this instance 564 is the optimal cost. The time varies from run to
run.

## The tour and its routes

A problem with m vehicles is solved as one tour over n + m - 1 nodes:
the n nodes of the file and m - 1 **depot copies**, numbered n + 1 to
n + m - 1. Here n = 13 and m = 3, so nodes 14 and 15 are depot copies.
The `TOUR_SECTION` of `acvrp.tour` is

```
1 6 13 12 4 9 14 8 2 7 15 10 5 11 3
```

(one node per line in the file, closed by `-1`). To get the routes, cut
the list in front of every number above 13 and let every piece start
and end at the depot:

```
1  6 13 12  4  9 | 14  8  2  7 | 15 10  5 11  3

route 1:  1 6 13 12 4 9 1     demand  6 + 7 + 2 + 4 + 6 = 25
route 2:  1 8 2 7 1           demand  6 + 7 + 4         = 17
route 3:  1 10 5 11 3 1       demand  4 + 8 + 8 + 6     = 26
```

A depot copy has the costs of the depot, so the cost of a route is read
from the matrix with node 1 in place of the copy:

```
route 1:  34 + 47 + 17 + 13 + 19 + 62 = 192
route 2:  14 + 38 + 51 + 30           = 133
route 3:  77 + 24 + 28 + 58 + 52      = 239
                                        564
```

A piece that consists of a depot node alone (two depot nodes next to
each other in the tour) would be a vehicle that stays at the depot. An
arc between two depot nodes costs 0.

## Check the tour

```
python ../../tests/verify_tour.py acvrp.vrp acvrp.tour
```

```
problem     : 13 nodes, 3 vehicles (tour of 15 nodes)
constraints : capacity
route 1     : 1 6 13 12 4 9 1   cost 192, load 25 of 27
route 2     : 1 8 2 7 1   cost 133, load 17 of 27
route 3     : 1 10 5 11 3 1   cost 239, load 26 of 27
vehicles    : 3 of 3 used
cost        : 564
penalty     : 0 (capacity 0, pickup and delivery 0, time windows 0)
result      : FEASIBLE
```

## The heatmap

The heatmap needs a row and a column for every node of the search, the
depot copies included: `acvrp.heat` has 15 rows of 15 numbers. Rows and
columns 14 and 15 belong to the depot copies.

The heatmap of this example is not learned. It was written by

```
python ../cost_heatmap.py acvrp.vrp acvrp.heat
```

with the rule score = 1 / (1 + cost). The rows and columns of the depot
copies repeat those of the depot, and arcs between two depot nodes have
the score 0. The rule ignores the demands. Heatmaps for real use come
from a trained model; the guidance package exports them in the same
format (see `guidance/` at the top of the repository).

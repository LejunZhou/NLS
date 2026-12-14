# Examples

One small, self-contained instance per problem class, in the folders of
`examples/`. Each folder holds a problem file, a heatmap file and a
parameter file; the sections below show the command, the expected
output and how to read the tour.

| Folder | Problem class | Instance | Result |
|---|---|---|---|
| [atsp](#example-atsp) | ATSP | 15 nodes | cost 375 |
| [acvrp](#example-acvrp) | ACVRP: capacity, several vehicles | 13 nodes, 3 vehicles | cost 564 |
| [atsptw](#example-atsptw) | ATSPTW: time windows | 12 nodes | cost 499 |
| [acvrptw](#example-acvrptw) | ACVRPTW: capacity and time windows | 13 nodes, 3 vehicles | cost 495 |
| [pdtsp](#example-pdtsp) | PDTSP: pickup and delivery | 11 nodes, 5 pairs | cost 414 |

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

## Example: ATSP

An asymmetric traveling salesman problem with 15 nodes and no side
constraints.

| File | Content |
|---|---|
| `atsp.atsp` | the problem file: a 15 x 15 matrix of integer arc costs |
| `atsp.heat` | the heatmap: one score per arc |
| `atsp.par` | the parameter file |
| `atsp_no_heatmap.par` | a parameter file for a run without a heatmap |

### Run

```
cd examples/atsp
../../solver/nls atsp.par
```

On Windows the executable is `nls.exe` (in `cmd` and in PowerShell:
`..\..\solver\nls.exe atsp.par`). All file names in the parameter file
are relative to the directory the solver is started in, so start it in
`examples/atsp`.

`atsp.par`:

```
PROBLEM_FILE = atsp.atsp
HEATMAP_FILE = atsp.heat
MAX_TRIALS = 100
SEED = 1
TOUR_FILE = atsp.tour
```

### Expected output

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

### The tour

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

### Check the tour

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

### The heatmap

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

### Without a heatmap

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

## Example: ACVRP

An asymmetric capacitated vehicle routing problem: a depot (node 1),
12 customers with a total demand of 68, and 3 vehicles of capacity 27.
Every vehicle starts at the depot, serves a route and returns.

| File | Content |
|---|---|
| `acvrp.vrp` | the problem file: cost matrix, capacity, number of vehicles, demands |
| `acvrp.heat` | the heatmap: 15 x 15 scores |
| `acvrp.par` | the parameter file |

### Run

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

### Expected output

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

### The tour and its routes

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

### Check the tour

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

### The heatmap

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

## Example: ATSPTW

An asymmetric traveling salesman problem with time windows: 12 nodes,
one vehicle, a window `[earliest, latest]` for every node and a service
time of 5 at every customer. The cost of an arc is also its travel
time.

| File | Content |
|---|---|
| `atsptw.atsp` | the problem file: cost matrix, service time, time windows |
| `atsptw.heat` | the heatmap: 12 x 12 scores |
| `atsptw.par` | the parameter file |

### Run

```
cd examples/atsptw
../../solver/nls atsptw.par
```

On Windows the executable is `nls.exe`.

`atsptw.par`:

```
PROBLEM_FILE = atsptw.atsp
HEATMAP_FILE = atsptw.heat
MAX_TRIALS = 100
SEED = 1
TOUR_FILE = atsptw.tour
```

### Expected output

```
NLS: TYPE=TSPTW constraints=[SERVICE_TIME,TIME_WINDOW_SECTION] -> constrained core
atsptw: Cost = 499_499, Runs = 1, Time = 0.03 sec.
```

- The first line (standard error) names the search core. The time
  windows send the problem to the constrained core.
- `Cost = 499_499`: the two numbers are equal, so every node is reached
  inside its window, and the cost of the tour is 499. If some node were
  reached late, the first number would be
  1500 x (total lateness) + cost.

For this instance 499 is the optimal cost of a tour without lateness.
Without the windows the best tour would cost 303. The time in the last
line varies from run to run.

### The tour

The `TOUR_SECTION` of `atsptw.tour` is

```
1 10 9 2 11 8 4 12 3 5 6 7
```

(one node per line in the file, closed by `-1`). The vehicle leaves the
depot, node 1, at the earliest time of the depot (0) and visits the
nodes in this order. The cost counts the arcs only:

```
75 + 51 + 33 + 20 + 66 + 4 + 48 + 26 + 54 + 57 + 42 + 23 = 499
```

The clock also counts waiting and service. A vehicle that arrives
before a window opens waits until it opens; waiting is free. Service
starts on arrival or at the earliest time, and the service time is
added when the vehicle leaves. The return to the depot must be inside
the window of the depot.

### Check the tour

```
python ../../tests/verify_tour.py atsptw.atsp atsptw.tour --schedule
```

```
problem     : 12 nodes
constraints : time windows
tour        : 1 10 9 2 11 8 4 12 3 5 6 7 1   cost 499, back at 631
              node 10   arrival 75     window [0, 115]
              node 9    arrival 131    window [46, 238]
              node 2    arrival 169    window [246, 363] waits 77
              node 11   arrival 271    window [109, 298]
              node 8    arrival 342    window [168, 347]
              node 4    arrival 351    window [309, 439]
              node 12   arrival 404    window [286, 517]
              node 3    arrival 435    window [382, 485]
              node 5    arrival 494    window [437, 547]
              node 6    arrival 556    window [503, 638]
              node 7    arrival 603    window [565, 652]
              node 1    arrival 631    window [0, 700]
cost        : 499
penalty     : 0 (capacity 0, pickup and delivery 0, time windows 0)
result      : FEASIBLE
```

The schedule shows the clock at work. Node 10 is reached at time 75
(the cost of arc 1 -> 10); after 5 units of service the vehicle leaves
at 80 and reaches node 9 at 80 + 51 = 131. Node 2 is reached at 169,
before its window opens: the vehicle waits until 246 and leaves at 251.
The vehicle is back at the depot at time 631 = 499 (travel) + 55
(service at 11 customers) + 77 (waiting).

### The heatmap

`atsptw.heat` has 12 rows of 12 numbers; the number in row i, column j
is the score of arc i -> j. The heatmap of this example is not learned.
It was written by

```
python ../cost_heatmap.py atsptw.atsp atsptw.heat
```

with the rule score = 1 / (1 + cost), which ignores the time windows.
Heatmaps for real use come from a trained model; the guidance package
exports them in the same format (see `guidance/` at the top of the
repository).

## Example: ACVRPTW

An asymmetric capacitated vehicle routing problem with time windows: a
depot (node 1), 12 customers with a total demand of 63, 3 vehicles of
capacity 28, a time window for every node and a service time of 4 at
every customer. The cost of an arc is also its travel time.

| File | Content |
|---|---|
| `acvrptw.vrp` | the problem file: cost matrix, capacity, vehicles, service time, demands, time windows |
| `acvrptw.heat` | the heatmap: 15 x 15 scores |
| `acvrptw.par` | the parameter file |

### Run

```
cd examples/acvrptw
../../solver/nls acvrptw.par
```

On Windows the executable is `nls.exe`.

`acvrptw.par`:

```
PROBLEM_FILE = acvrptw.vrp
HEATMAP_FILE = acvrptw.heat
MAX_TRIALS = 100
SEED = 1
TOUR_FILE = acvrptw.tour
```

### Expected output

```
NLS: TYPE=ACVRP constraints=[CAPACITY,VEHICLES,SERVICE_TIME,DEMAND_SECTION,DEPOT_SECTION,TIME_WINDOW_SECTION] -> constrained core
acvrptw: Cost = 495_495, Runs = 1, Time = 0.02 sec.
```

- The problem type is `ACVRP`; the time windows are given by the
  section `TIME_WINDOW_SECTION`, not by the type.
- The search runs over 15 nodes: 13 nodes of the file and 2 depot
  copies.
- `Cost = 495_495`: the two numbers are equal, so no vehicle is
  overloaded and no node is reached late; the total cost is 495.

For this instance 495 is the optimal cost of a plan that meets all
constraints. Without the windows the best plan would cost 479. The
time in the last line varies from run to run.

### The tour and its routes

The `TOUR_SECTION` of `acvrptw.tour` is

```
1 4 3 8 6 5 14 12 13 15 2 11 9 10 7
```

(one node per line in the file, closed by `-1`). The file has 13 nodes,
so 14 and 15 are copies of the depot. Cut the list in front of every
number above 13 and let every piece start and end at the depot:

```
1  4  3  8  6  5 | 14 12 13 | 15  2 11  9 10  7

route 1:  1 4 3 8 6 5 1       cost 39 + 35 + 5 + 36 + 14 + 66 = 195
route 2:  1 12 13 1           cost 10 + 30 + 34               =  74
route 3:  1 2 11 9 10 7 1     cost 30 + 30 + 19 + 29 + 44 + 74 = 226
                                                                495
```

Every vehicle has its own clock, which starts at the earliest time of
the depot (0): the vehicles run in parallel, and the order of the
routes in the tour says nothing about time. Every vehicle must be back
by the latest time of the depot (400).

### Check the tour

```
python ../../tests/verify_tour.py acvrptw.vrp acvrptw.tour --schedule
```

```
problem     : 13 nodes, 3 vehicles (tour of 15 nodes)
constraints : capacity, time windows
route 1     : 1 4 3 8 6 5 1   cost 195, load 26 of 28, back at 228
              node 4    arrival 39     window [0, 144] load 4
              node 3    arrival 78     window [91, 230] waits 13 load 9
              node 8    arrival 100    window [10, 114] load 17
              node 6    arrival 140    window [86, 190] load 24
              node 5    arrival 158    window [147, 276] load 26
              node 1    arrival 228    window [0, 400]
route 2     : 1 12 13 1   cost 74, load 10 of 28, back at 288
              node 12   arrival 10     window [0, 87] load 3
              node 13   arrival 44     window [250, 398] waits 206 load 10
              node 1    arrival 288    window [0, 400]
route 3     : 1 2 11 9 10 7 1   cost 226, load 27 of 28, back at 281
              node 2    arrival 30     window [0, 69] load 8
              node 11   arrival 64     window [99, 251] waits 35 load 11
              node 9    arrival 122    window [67, 228] load 18
              node 10   arrival 155    window [60, 203] load 20
              node 7    arrival 203    window [142, 292] load 27
              node 1    arrival 281    window [0, 400]
vehicles    : 3 of 3 used
cost        : 495
penalty     : 0 (capacity 0, pickup and delivery 0, time windows 0)
result      : FEASIBLE
```

On route 1 the vehicle reaches node 4 at time 39, leaves after 4 units
of service at 43 and reaches node 3 at 78, where it waits until the
window opens at 91. On route 2 the vehicle waits 206 units at node 13;
waiting costs nothing, only the arcs count.

### The heatmap

`acvrptw.heat` has 15 rows of 15 numbers: one row and one column for
each of the 13 nodes and for each of the 2 depot copies (rows and
columns 14 and 15). The heatmap of this example is not learned. It was
written by

```
python ../cost_heatmap.py acvrptw.vrp acvrptw.heat
```

with the rule score = 1 / (1 + cost), which ignores demands and time
windows. The rows and columns of the depot copies repeat those of the
depot. Heatmaps for real use come from a trained model; the guidance
package exports them in the same format (see `guidance/` at the top of
the repository).

## Example: PDTSP

A pickup-and-delivery traveling salesman problem: a depot (node 1) and
5 pairs of nodes. One vehicle visits all nodes; the pickup node of a
pair must be visited before its delivery node.

| Pickup | Delivery |
|---|---|
| 2 | 5 |
| 3 | 8 |
| 6 | 10 |
| 7 | 11 |
| 9 | 4 |

| File | Content |
|---|---|
| `pdtsp.atsp` | the problem file: cost matrix and the pairs |
| `pdtsp.heat` | the heatmap: 11 x 11 scores |
| `pdtsp.par` | the parameter file |

### Run

```
cd examples/pdtsp
../../solver/nls pdtsp.par
```

On Windows the executable is `nls.exe`.

`pdtsp.par`:

```
PROBLEM_FILE = pdtsp.atsp
HEATMAP_FILE = pdtsp.heat
MAX_TRIALS = 100
SEED = 1
TOUR_FILE = pdtsp.tour
```

### The pairs in the problem file

The pairs are given in `PICKUP_AND_DELIVERY_SECTION`, one line of seven
fields per node:

```
node demand earliest latest service pickup delivery
```

```
2 0 0 0 0 0 5       node 2 is a pickup node, its delivery node is 5
5 0 0 0 0 2 0       node 5 is a delivery node, its pickup node is 2
1 0 0 0 0 0 0       the depot belongs to no pair
```

The four fields in the middle must be 0. The problem type is `ATSP`;
the section makes it a pickup-and-delivery problem.

### Expected output

```
NLS: TYPE=ATSP constraints=[PICKUP_AND_DELIVERY_SECTION] -> constrained core
pdtsp: Cost = 414_414, Runs = 1, Time = 0.01 sec.
```

- The first line (standard error) names the search core. The section
  with the pairs sends the problem to the constrained core, although
  the type is `ATSP`.
- `Cost = 414_414`: the two numbers are equal, so every delivery comes
  after its pickup, and the cost of the tour is 414. With k deliveries
  ahead of their pickups the first number would be 1500 x k + cost.

For this instance 414 is the optimal cost of a tour that respects all
pairs. The time in the last line varies from run to run.

### The tour

The `TOUR_SECTION` of `pdtsp.tour` is

```
1 2 6 9 3 5 4 7 11 8 10
```

(one node per line in the file, closed by `-1`). The vehicle starts at
node 1, visits the nodes in this order and returns to node 1:

```
73 + 26 + 28 + 56 + 9 + 73 + 39 + 19 + 25 + 23 + 43 = 414
```

Several loads can be on board at the same time: the vehicle picks up
at nodes 2, 6, 9 and 3 before it makes its first delivery at node 5.

### Check the tour

```
python ../../tests/verify_tour.py pdtsp.atsp pdtsp.tour --schedule
```

```
problem     : 11 nodes
constraints : pickup and delivery
tour        : 1 2 6 9 3 5 4 7 11 8 10 1   cost 414
              node 2    pickup (delivery at 5)
              node 6    pickup (delivery at 10)
              node 9    pickup (delivery at 4)
              node 3    pickup (delivery at 8)
              node 5    delivery (pickup at 2)
              node 4    delivery (pickup at 9)
              node 7    pickup (delivery at 11)
              node 11   delivery (pickup at 7)
              node 8    delivery (pickup at 3)
              node 10   delivery (pickup at 6)
              node 1
cost        : 414
penalty     : 0 (capacity 0, pickup and delivery 0, time windows 0)
result      : FEASIBLE
```

### The heatmap

`pdtsp.heat` has 11 rows of 11 numbers; the number in row i, column j
is the score of arc i -> j. The heatmap of this example is not learned.
It was written by

```
python ../cost_heatmap.py pdtsp.atsp pdtsp.heat
```

with the rule score = 1 / (1 + cost), which ignores the pairs.
Heatmaps for real use come from a trained model; the guidance package
exports them in the same format (see `guidance/` at the top of the
repository).

### Variants

Pickup and delivery can be combined with a capacity, several vehicles
and time windows; see `docs/file-formats.md` for the rules and a small
example with loads and a capacity.

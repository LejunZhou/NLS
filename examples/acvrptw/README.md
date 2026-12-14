# Example: ACVRPTW

An asymmetric capacitated vehicle routing problem with time windows: a
depot (node 1), 12 customers with a total demand of 63, 3 vehicles of
capacity 28, a time window for every node and a service time of 4 at
every customer. The cost of an arc is also its travel time.

| File | Content |
|---|---|
| `acvrptw.vrp` | the problem file: cost matrix, capacity, vehicles, service time, demands, time windows |
| `acvrptw.heat` | the heatmap: 15 x 15 scores |
| `acvrptw.par` | the parameter file |

## Run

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

## Expected output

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

## The tour and its routes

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

## Check the tour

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

## The heatmap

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

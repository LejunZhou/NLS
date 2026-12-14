# Example: ATSPTW

An asymmetric traveling salesman problem with time windows: 12 nodes,
one vehicle, a window `[earliest, latest]` for every node and a service
time of 5 at every customer. The cost of an arc is also its travel
time.

| File | Content |
|---|---|
| `atsptw.atsp` | the problem file: cost matrix, service time, time windows |
| `atsptw.heat` | the heatmap: 12 x 12 scores |
| `atsptw.par` | the parameter file |

## Run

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

## Expected output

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

## The tour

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

## Check the tour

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

## The heatmap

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

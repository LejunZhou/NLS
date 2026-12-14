# Example: PDTSP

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

## Run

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

## The pairs in the problem file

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

## Expected output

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

## The tour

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

## Check the tour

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

## The heatmap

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

## Variants

Pickup and delivery can be combined with a capacity, several vehicles
and time windows; see `docs/file-formats.md` for the rules and a small
example with loads and a capacity.

# File formats

This page describes the files the solver reads and writes:

| File | Named by | Read by |
|---|---|---|
| problem file | `PROBLEM_FILE` | both cores |
| heatmap file | `HEATMAP_FILE` | both cores |
| tour file (output) | `TOUR_FILE` | |
| potentials | `PI_FILE` | ATSP core |
| LKH-3 candidate file | `JV_CANDIDATE_FILE` | ATSP core |
| start tour | `INITIAL_TOUR_FILE` | ATSP core |

The parameter file itself is described in
[parameters.md](parameters.md). Every example on this page is complete
and can be run as shown.

## The problem file

The problem file is a TSPLIB file with an explicit full cost matrix.
It has a specification part, with one `KEYWORD : value` entry per
line, and a data part made of sections. Keywords are not case
sensitive; `:`, `=` and blanks separate a keyword from its value.

General rules:

- Nodes are numbered 1 to n, where n is the value of `DIMENSION`
  (at least 3).
- Node 1 is the depot: tours are written starting there, time is
  counted from there, and vehicles start and end there. A problem with
  one vehicle may name another depot in a `DEPOT_SECTION`.
- All arc costs are integers. The matrix is not assumed to be
  symmetric: row i holds the costs of the arcs that leave node i.
- `TYPE`, `DIMENSION`, `EDGE_WEIGHT_TYPE`, `EDGE_WEIGHT_FORMAT` and
  `VEHICLES` must come before the first section. The sections may
  follow in any order.
- `COMMENT` lines are ignored. `EOF` ends the file (optional).
- A keyword that the reader does not know is an error
  (`Unknown keyword: ...`). This includes TSPLIB keywords for
  coordinates and display data.

Specification entries:

| Entry | Value | Meaning |
|---|---|---|
| `NAME` | text without blanks | Name of the instance; used in the header of the tour file. |
| `TYPE` | `ATSP`, `TSP`, `TSPTW` or `ACVRP` | `ACVRP` is required for more than one vehicle. The reader treats the other three alike: the constraints of a problem are given by its sections, not by its type. The type also takes part in the choice of the core, see below. |
| `DIMENSION` | integer >= 3 | Number of nodes n. |
| `EDGE_WEIGHT_TYPE` | `EXPLICIT` | The only type supported. |
| `EDGE_WEIGHT_FORMAT` | `FULL_MATRIX` | The only format supported. |
| `CAPACITY` | integer > 0 | Capacity of every vehicle. |
| `VEHICLES` | integer >= 1 | Number of vehicles m. |
| `SERVICE_TIME` | number >= 0 | One service time for all customers. |

Sections:

| Section | Content |
|---|---|
| `EDGE_WEIGHT_SECTION` | n rows of n integers: the cost matrix. Line breaks are not significant. The diagonal is read, but no arc cost is taken from it. The section is required; every cost off the diagonal, multiplied by `PRECISION`, must fit in a 32-bit signed integer. |
| `TIME_WINDOW_SECTION` | n lines `node earliest latest`. |
| `SERVICE_TIME_SECTION` | lines `node time`, see *Time windows*. |
| `DEMAND_SECTION` | n lines `node demand`. |
| `DEPOT_SECTION` | the number of the depot, then `-1`. |
| `PICKUP_AND_DELIVERY_SECTION` | n lines of seven fields, see *Pickup and delivery*. |

### ATSP

A problem without constraints needs the specification part and the
cost matrix only.

`atsp5.atsp`

```
NAME : atsp5
TYPE : ATSP
DIMENSION : 5
EDGE_WEIGHT_TYPE : EXPLICIT
EDGE_WEIGHT_FORMAT : FULL_MATRIX
EDGE_WEIGHT_SECTION
0 3 9 8 7
6 0 2 9 8
7 8 0 4 9
9 6 7 0 1
2 9 8 7 0
EOF
```

`atsp5.heat`

```
0.0 0.9 0.1 0.2 0.1
0.2 0.0 0.8 0.1 0.1
0.1 0.1 0.0 0.9 0.2
0.1 0.3 0.1 0.0 0.9
0.8 0.1 0.1 0.2 0.0
```

`atsp5.par`

```
PROBLEM_FILE = atsp5.atsp
HEATMAP_FILE = atsp5.heat
MAX_TRIALS = 10
SEED = 1
TOUR_FILE = atsp5.tour
```

`nls atsp5.par` prints `atsp5: Cost = 12_12, Runs = 1, Time = 0.00 sec.`
and writes the tour 1 2 3 4 5 (cost 3 + 2 + 4 + 1 + 2 = 12).

### Time windows

`TIME_WINDOW_SECTION` gives every node a window `[earliest, latest]`.
The cost of an arc is also its travel time.

- The clock starts at the `earliest` value of the depot when the
  vehicle leaves the depot.
- A vehicle that reaches a node before `earliest` waits; waiting is
  free. A vehicle that reaches a node after `latest` is late, and the
  lateness is added to the penalty of the tour.
- The return to the depot is tested against the `latest` value of the
  depot.
- Service starts on arrival (or at `earliest`). The service time is
  added to the clock when the vehicle leaves the node.
- Every node must have exactly one line. The lines may be in any
  order. Values must lie in [0, 2147483647], with
  `earliest <= latest`.
- A `latest` value of exactly 1000000 means "no deadline". The solver
  then prints a note on standard output, in front of the result line
  and at every `TRACE_LEVEL`
  (`TIME_WINDOW_SECTION: 1 node(s) with Latest == 1000000 have no
  deadline ...`). Do not let a real deadline take this value.
- Use integers. Real numbers are accepted, but the clock is an integer
  and every update is truncated; the penalty that the solver reports
  for such data can also be off by a few units (see *Limits* in
  [parameters.md](parameters.md#limits)).

Service times are given in one of two ways. `SERVICE_TIME : s` in the
specification part sets the service time of every customer to `s`.
`SERVICE_TIME_SECTION` gives one line `node time` per node; in a
problem with m vehicles it must have n + m - 1 lines, the last m - 1
for the depot copies (see *Capacity and several vehicles*). A nonzero
`SERVICE_TIME` overrides the section. The service time of the depot is
always 0.

The example adds windows and a service time of 1 to the instance
above. Node 5 must be reached by time 9, which the tour 1 2 3 4 5
(arrival at time 13) does not do.

`tw5.atsp`

```
NAME : tw5
TYPE : TSPTW
DIMENSION : 5
SERVICE_TIME : 1
EDGE_WEIGHT_TYPE : EXPLICIT
EDGE_WEIGHT_FORMAT : FULL_MATRIX
EDGE_WEIGHT_SECTION
0 3 9 8 7
6 0 2 9 8
7 8 0 4 9
9 6 7 0 1
2 9 8 7 0
TIME_WINDOW_SECTION
1 0 100
2 0 100
3 0 100
4 0 100
5 0 9
EOF
```

`tw5.par`

```
PROBLEM_FILE = tw5.atsp
HEATMAP_FILE = atsp5.heat
MAX_TRIALS = 20
SEED = 1
TOUR_FILE = tw5.tour
```

Result: `Cost = 29_29`, tour 1 5 4 2 3. Node 5 is reached at time 7.

### Capacity and several vehicles

A problem with m vehicles has `TYPE : ACVRP`, a `CAPACITY`, a
`VEHICLES` entry and a `DEMAND_SECTION`.

- The depot must be node 1. `DEPOT_SECTION` may state this (`1`, then
  `-1`); it is optional.
- `DEMAND_SECTION` has one line `node demand` for each of the n nodes.
  Write 0 for the depot. Demands are not negative (but see *Pickup and
  delivery*).
- Every vehicle starts at the depot, serves a route and returns to the
  depot. The load of a vehicle is the sum of the demands served so far
  on its route. Wherever the load exceeds the capacity, the excess is
  added to the penalty of the tour.
- At most m vehicles are used. A vehicle may stay at the depot; an
  unused vehicle costs nothing. The solver does not minimize the
  number of vehicles.

Internally the solver searches one tour over n + m - 1 nodes: the n
nodes of the file and m - 1 **depot copies**, numbered n + 1 to
n + m - 1. A copy has the costs of the depot. An arc between two depot
nodes (the depot and a copy, or two copies) costs 0. The depot and its
copies cut the tour into the m routes. The heatmap and the tour file
use these n + m - 1 nodes.

`cvrp7.vrp`

```
NAME : cvrp7
TYPE : ACVRP
DIMENSION : 7
EDGE_WEIGHT_TYPE : EXPLICIT
EDGE_WEIGHT_FORMAT : FULL_MATRIX
CAPACITY : 8
VEHICLES : 2
EDGE_WEIGHT_SECTION
0 3 7 8 4 8 9
7 0 2 7 9 8 9
8 7 0 2 9 9 8
3 8 7 0 8 9 9
8 9 8 9 0 2 7
9 8 9 8 7 0 3
4 9 9 8 8 7 0
DEMAND_SECTION
1 0
2 4
3 4
4 1
5 1
6 2
7 2
DEPOT_SECTION
1
-1
EOF
```

The heatmap has 8 rows and 8 columns: 7 nodes and one depot copy. In
this example the score of an arc is 1 / (1 + cost), and row 8 and
column 8 repeat row 1 and column 1.

`cvrp7.heat`

```
0.00 0.25 0.12 0.11 0.20 0.11 0.10 0.00
0.12 0.00 0.33 0.12 0.10 0.11 0.10 0.12
0.11 0.12 0.00 0.33 0.10 0.10 0.11 0.11
0.25 0.11 0.12 0.00 0.11 0.10 0.10 0.25
0.11 0.10 0.11 0.10 0.00 0.33 0.12 0.11
0.10 0.11 0.10 0.11 0.12 0.00 0.25 0.10
0.20 0.10 0.10 0.11 0.11 0.12 0.00 0.20
0.00 0.25 0.12 0.11 0.20 0.11 0.10 0.00
```

`cvrp7.par`

```
PROBLEM_FILE = cvrp7.vrp
HEATMAP_FILE = cvrp7.heat
MAX_TRIALS = 20
SEED = 1
TOUR_FILE = cvrp7.tour
```

Result: `Cost = 33_33`, tour 1 5 6 7 4 8 2 3. Node 8 is the depot
copy, so the routes are 1 5 6 7 4 1 (load 6, cost 20) and 1 2 3 1
(load 8, cost 13). The cheaper route 1 2 3 4 1 would carry a load
of 9.

Capacity and time windows can be combined. The windows are given for
the n nodes of the file. Every vehicle has its own clock, which starts
at the `earliest` value of the depot, and every vehicle must be back
by the `latest` value of the depot.

`cvrptw7.vrp`

```
NAME : cvrptw7
TYPE : ACVRP
DIMENSION : 7
EDGE_WEIGHT_TYPE : EXPLICIT
EDGE_WEIGHT_FORMAT : FULL_MATRIX
CAPACITY : 8
VEHICLES : 2
EDGE_WEIGHT_SECTION
0 3 7 8 4 8 9
7 0 2 7 9 8 9
8 7 0 2 9 9 8
3 8 7 0 8 9 9
8 9 8 9 0 2 7
9 8 9 8 7 0 3
4 9 9 8 8 7 0
DEMAND_SECTION
1 0
2 4
3 4
4 1
5 1
6 2
7 2
DEPOT_SECTION
1
-1
TIME_WINDOW_SECTION
1 0 40
2 0 40
3 0 40
4 0 12
5 0 40
6 0 40
7 0 40
EOF
```

`cvrptw7.par`

```
PROBLEM_FILE = cvrptw7.vrp
HEATMAP_FILE = cvrp7.heat
MAX_TRIALS = 20
SEED = 1
TOUR_FILE = cvrptw7.tour
```

Result: `Cost = 38_38`, tour 1 4 5 6 7 8 2 3. Node 4 must be reached
by time 12, which rules out the route 1 5 6 7 4 1 of the previous
example (arrival at time 17).

### Pickup and delivery

`PICKUP_AND_DELIVERY_SECTION` pairs nodes: the pickup node of a pair
must be visited before its delivery node, on the same route. The
section has one line of seven fields for each of the n nodes:

```
node demand earliest latest service pickup delivery
```

- For a **pickup** node, `delivery` is the number of its delivery node
  and `pickup` is 0.
- For a **delivery** node, `pickup` is the number of its pickup node
  and `delivery` is 0.
- For the depot and for a node that belongs to no pair, both are 0.
- The two nodes of a pair must name each other.
- The four fields `demand`, `earliest`, `latest` and `service` must be
  0. Demands are given in `DEMAND_SECTION` and time windows in
  `TIME_WINDOW_SECTION`.

Every delivery that is not preceded by its pickup on the same route
adds 1 to the penalty of the tour.

In the example a load is picked up at node 3 and delivered to node 2,
and another is picked up at node 4 and delivered to node 5.

`pd5.atsp`

```
NAME : pd5
TYPE : ATSP
DIMENSION : 5
EDGE_WEIGHT_TYPE : EXPLICIT
EDGE_WEIGHT_FORMAT : FULL_MATRIX
EDGE_WEIGHT_SECTION
0 3 9 8 7
6 0 2 9 8
7 8 0 4 9
9 6 7 0 1
2 9 8 7 0
PICKUP_AND_DELIVERY_SECTION
1 0 0 0 0 0 0
2 0 0 0 0 3 0
3 0 0 0 0 0 2
4 0 0 0 0 0 5
5 0 0 0 0 4 0
EOF
```

`pd5.par`

```
PROBLEM_FILE = pd5.atsp
HEATMAP_FILE = atsp5.heat
MAX_TRIALS = 20
SEED = 1
TOUR_FILE = pd5.tour
```

Result: `Cost = 29_29`, tour 1 3 2 4 5.

Pickup and delivery can be combined with capacity, several vehicles
and time windows. With a capacity the demands follow a sign rule:

- a pickup node has a demand d >= 0 and its delivery node the demand
  -d;
- the demand of the depot is 0;
- a node that belongs to no pair has a demand >= 0;
- at least one demand is not 0.

The load of a vehicle then rises at a pickup and falls at a delivery.

`pdcap7.vrp`

```
NAME : pdcap7
TYPE : ACVRP
DIMENSION : 7
EDGE_WEIGHT_TYPE : EXPLICIT
EDGE_WEIGHT_FORMAT : FULL_MATRIX
CAPACITY : 4
VEHICLES : 2
EDGE_WEIGHT_SECTION
0 3 7 8 4 8 9
7 0 2 7 9 8 9
8 7 0 2 9 9 8
3 8 7 0 8 9 9
8 9 8 9 0 2 7
9 8 9 8 7 0 3
4 9 9 8 8 7 0
DEMAND_SECTION
1 0
2 3
3 -3
4 2
5 3
6 -3
7 -2
DEPOT_SECTION
1
-1
PICKUP_AND_DELIVERY_SECTION
1 0 0 0 0 0 0
2 0 0 0 0 0 3
3 0 0 0 0 2 0
4 0 0 0 0 0 7
5 0 0 0 0 0 6
6 0 0 0 0 5 0
7 0 0 0 0 4 0
EOF
```

`pdcap7.par`

```
PROBLEM_FILE = pdcap7.vrp
HEATMAP_FILE = cvrp7.heat
MAX_TRIALS = 20
SEED = 1
TOUR_FILE = pdcap7.tour
```

Result: `Cost = 31_31`, tour 1 5 6 2 3 4 7 8. One vehicle serves all
three pairs one after the other (its load never exceeds 3). The depot
copy 8 comes last: the second vehicle is not used. The tour 1 2 3 4 5
6 7 would be cheaper, but the vehicle would carry 5 units after
node 5.

### Other entries

- `FIXED_EDGES_SECTION` (lines `node node`, closed by `-1`) is read
  and then rejected (`FIXED_EDGES_SECTION: fixed edges are not
  supported`): the search cannot keep fixed edges in the tour.
- The reader still accepts the entries for sets and zones of LKH-AMZ
  (`GTSP_SETS`, `GTSP_SET_SECTION`, `ZONE_PATH_SECTION` and similar).
  The search does not evaluate these constraints.

## Which core solves a problem

The solver scans the whole problem file before it starts. It uses the
**ATSP core** only if

- `TYPE` is `ATSP` or `TSP`, and
- none of the following keywords occurs at the start of a line of the
  problem file: `CAPACITY`, `VEHICLES`, `SALESMEN`, `DEMAND_SECTION`,
  `DEPOT_SECTION`, `TIME_WINDOW_SECTION`, `SERVICE_TIME`,
  `SERVICE_TIME_SECTION`, `PICKUP_AND_DELIVERY_SECTION`,
  `FIXED_EDGES_SECTION`, or a keyword for sets or zones (`GTSP_SETS`,
  `ZONE_PATH_SECTION` and similar), and
- the parameter file does not contain `TIME_WINDOWS = YES`.

In every other case the **constrained core** runs. This also holds
when the parameter file or the problem file cannot be read; the
constrained core then prints the error message.

The test looks at the keywords only, not at their values. A problem
file without real constraints that contains, say, `VEHICLES : 1` or
`SERVICE_TIME : 0` is solved by the constrained core. That core
handles such a problem correctly, but the ATSP core is the one built
for it, so remove such lines from a pure ATSP file.

The choice is reported on standard error:

```
NLS: TYPE=ACVRP constraints=[CAPACITY,VEHICLES,DEMAND_SECTION,DEPOT_SECTION] -> constrained core
```

## The heatmap file

The heatmap gives every arc a score. A higher score marks an arc that
is more likely to belong to a good tour. The solver uses the scores
for one purpose: to choose, for every node, the few arcs the search
will try (the candidate lists).

Layout:

- N rows of N numbers, separated by blanks or line breaks. N is the
  number of nodes of the search: n for one vehicle, n + m - 1 for m
  vehicles.
- The number in row i, column j is the score of arc i->j. Rows and
  columns are in the order of the node numbers of the problem file,
  followed by the depot copies n + 1 to n + m - 1.
- The diagonal is read and not used.
- Any real numbers will do; only their order matters. Numbers beyond
  the first N x N are ignored. Fewer numbers are an error
  (`HEATMAP_FILE: number expected in row 5, column 3 (the heatmap needs
  5 rows of 5 numbers)`).

For a problem with several vehicles the heatmap must have a row and a
column for every depot copy. A simple choice is to repeat the row and
the column of the depot, as in `cvrp7.heat` above.

How the scores are used:

- **Out-lists (both cores).** For every node i the arcs i->j are
  sorted by score, highest first. The first `HEATMAP_CANDIDATES` arcs
  (default 8) form the out-list of i.
- **In-lists, ATSP core.** For every node j the arcs i->j are sorted
  by the scores in column j, highest first. The first 8 arcs form the
  in-list of j. This list does not depend on the out-lists.
- **In-lists, constrained core.** The in-list of j holds the arcs i->j
  that are in the out-list of their tail i. They are ordered by their
  rank in that out-list.
- **Ties.** Arcs with equal scores are ordered by lower arc cost, then
  by lower node number (of j in an out-list, of i in an in-list). A
  heatmap of equal scores therefore yields the cheapest arcs.

The ATSP core compares scores within a column as well as within a
row. A transformation that is applied row by row, such as a softmax
over each row, keeps the out-lists but can change the in-lists. The
constrained core compares scores within a row only.

## The tour file

The best tour is written to the `TOUR_FILE` when the run ends. For the
capacity example above:

```
NAME : cvrp7.33_33.tour
COMMENT : Cost = 33_33
COMMENT : Found by LKH-AMZ [Keld Helsgaun] <date and time of the run>
COMMENT : TW viol.: 0 #: 0
TYPE : TOUR
DIMENSION : 8
TOUR_SECTION
1
5
6
7
4
8
2
3
-1
EOF
```

- `Cost = <P>_<cost>` is the result as explained in
  [parameters.md](parameters.md#reading-the-result). The tour meets
  all constraints exactly when the two numbers are equal.
- `TW viol.: <a> #: <b>` gives the total lateness `a` and the number
  `b` of late arrivals. Both are 0 for a problem without time windows.
- The second comment line is the signature of the LKH-AMZ code that
  writes the file; it ends with the date and time of the run.
- `DIMENSION` is the number of nodes of the search: n + m - 1 for m
  vehicles.
- `TOUR_SECTION` lists every node once, in the order of the tour,
  starting at the depot. The tour is directed: each node is followed
  by its successor, and the last node is followed by the first. `-1`
  ends the list.

To split the tour of a problem with several vehicles into routes, cut
the list in front of every number greater than n. Each piece is the
route of one vehicle; replace a depot copy at its head by the depot
and close the route at the depot. A piece that consists of a depot
node alone is a vehicle that is not used. The list above gives the
routes 1 5 6 7 4 1 and 1 2 3 1.

To check the cost of a tour, add up the arc costs of the problem file
along the tour, with every depot copy replaced by the depot and with
cost 0 for an arc between two depot nodes.

## Optional input files of the ATSP core

The three files below are read by the ATSP core only. They serve
comparisons with LKH-3 and experiments with given start tours; a
normal run needs none of them.

### PI_FILE

Node potentials for the search. The first number is the number of
nodes. One line follows for every node: its number and two integers,
`PiOut` and `PiIn`.

`atsp5.pi`

```
5
1 0 0
2 100 -100
3 0 0
4 -50 50
5 0 0
```

The search then works with the arc costs

```
PRECISION * cost(a, b) + PiOut(a) + PiIn(b)
```

so the potentials are in units of 1 / `PRECISION` of a cost unit.
Every tour has one arc out of and one arc into each node. The
potentials therefore shift the cost of all tours by the same amount,
and the reported cost is not affected. They change the order in which
the search looks at moves. Potentials of this kind are produced by the
ascent of LKH-3 on its transformed instance (the pi-value of node x is
`PiOut(x)`, that of node n + x is `PiIn(x)`).

### JV_CANDIDATE_FILE

A candidate file as LKH-3 writes it (LKH-3 parameter
`CANDIDATE_FILE`) for the same instance. LKH-3 transforms an
asymmetric instance with n nodes into a symmetric one with 2n nodes:
node x stands for node x as the tail of an arc, node n + y for node y
as the head of an arc, and the edge between x and n + y for arc x->y.

The file starts with the number 2n. One line follows for each of the
2n nodes:

```
node father count  neighbor alpha  neighbor alpha ...
```

with `count` pairs `neighbor alpha`. The closing `-1` and `EOF` are
not needed.

`atsp5.cand`

```
10
1 6 3 6 -2147483648 7 0 10 150
2 7 3 7 -2147483648 8 0 6 300
3 8 3 8 -2147483648 9 0 6 200
4 9 3 9 -2147483648 10 0 7 250
5 10 3 10 -2147483648 6 0 9 400
6 5 3 1 -2147483648 5 0 2 300
7 1 3 2 -2147483648 1 0 4 250
8 2 3 3 -2147483648 2 0 5 500
9 3 3 4 -2147483648 3 0 5 400
10 4 3 5 -2147483648 4 0 1 150
-1
EOF
```

- The line of node x (1 to n) becomes the out-list of x: neighbor
  n + y is arc x->y.
- The line of node n + y becomes the in-list of y: neighbor x is arc
  x->y.
- The order of the entries and their alpha values are kept.
- The edge between x and n + x, which LKH-3 lists first with the alpha
  value -2147483648, is skipped. So are edges between two tails or two
  heads. `father` is not used.

In the example the out-list of node 1 is 1->2, 1->5 and its in-list is
5->1, 2->1.

With a `JV_CANDIDATE_FILE` the candidate lists do not come from a
heatmap, and a `HEATMAP_FILE` is not needed.

### INITIAL_TOUR_FILE

A tour in the format of the tour file. `TOUR_SECTION` must list every
node exactly once; end the list with `-1` (the reader also accepts the
end of the file in its place). The header lines are optional; a
`DIMENSION` line must match the problem. A tour file written by the
solver can be used as it is.

`atsp5.init`

```
TYPE : TOUR
DIMENSION : 5
TOUR_SECTION
1
3
5
2
4
-1
EOF
```

The first trial starts from this tour instead of a constructed one.

`atsp5_files.par`

```
PROBLEM_FILE = atsp5.atsp
JV_CANDIDATE_FILE = atsp5.cand
PI_FILE = atsp5.pi
INITIAL_TOUR_FILE = atsp5.init
MAX_TRIALS = 10
SEED = 1
TOUR_FILE = atsp5_files.tour
```

Result: `Cost = 12_12`, tour 1 2 3 4 5.

With `MAX_TRIALS = 0` no search is made, and the solver reports the
cost of the given tour:

`atsp5_eval.par`

```
PROBLEM_FILE = atsp5.atsp
HEATMAP_FILE = atsp5.heat
INITIAL_TOUR_FILE = atsp5.init
MAX_TRIALS = 0
TOUR_FILE = atsp5_eval.tour
```

Result: `Cost = 45_45`, tour 1 3 5 2 4.

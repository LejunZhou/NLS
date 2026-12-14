# Running the solver: parameters, output, exit codes

This page describes how to start `nls`, the keywords of its parameter
file, what it prints and what it returns. The formats of the problem
file, the heatmap file, the tour file and the optional input files are
described in [file-formats.md](file-formats.md).

## Running

```
nls <parameter-file>
```

The solver takes one argument, the name of a parameter file. All file
names inside the parameter file are used as they are written, so
relative names are relative to the directory the solver is started in.

The executable contains two search cores. The **ATSP core** solves
problems without side constraints. The **constrained core** solves
problems with capacity, time windows or pickup and delivery. The solver
reads the problem file, chooses the core and reports the choice in one
line on standard error, for example:

```
NLS: TYPE=ATSP constraints=[] -> atsp core
```

The rule for this choice is given in
[file-formats.md](file-formats.md#which-core-solves-a-problem).

## The parameter file

Each line holds one entry of the form `KEYWORD = value` or
`KEYWORD value`.

- Keywords are not case sensitive. The order of the lines is free.
- If a keyword occurs several times, the last entry counts.
- A line that starts with `#` or with the keyword `COMMENT` is a
  comment. After a value, the rest of the line may hold a comment that
  starts with `#`.
- A file name is the rest of its line, up to the first tab. It may
  contain spaces. Do not put a comment behind a file name on the same
  line unless a tab separates them.
- `YES` and `NO` may be shortened to `Y` and `N`.
- The optional keyword `EOF` ends the file.
- An unknown keyword is an error.

The smallest useful parameter file names the problem, the heatmap, the
number of trials, the seed and the file for the result:

```
PROBLEM_FILE = atsp5.atsp
HEATMAP_FILE = atsp5.heat
MAX_TRIALS = 10
SEED = 1
TOUR_FILE = atsp5.tour
```

With the two files shown in [file-formats.md](file-formats.md) this
run prints

```
atsp5: Cost = 12_12, Runs = 1, Time = 0.00 sec.
```

on standard output and writes the tour 1 2 3 4 5 to `atsp5.tour`.

## Keywords you normally set

"Both" in the column *Core* means that both cores read the keyword.
A keyword that only the ATSP core knows is an error (`Unknown keyword`)
when the problem is routed to the constrained core.

| Keyword | Default | Core | Meaning |
|---|---|---|---|
| `PROBLEM_FILE` | none, mandatory | both | Name of the problem file. |
| `HEATMAP_FILE` | none | both | Name of the heatmap file: one score per arc. The candidate lists of the search are built from it. Without a heatmap the solver computes its candidate lists the way LKH does (see `HEATMAP_CANDIDATES_ONLY`). |
| `HEATMAP_CANDIDATES` | 8 when a `HEATMAP_FILE` is given | both | Number of arcs in the out-list of each node, at least 1. In the ATSP core the in-lists taken from the heatmap always have 8 arcs, whatever this value is. |
| `HEATMAP_CANDIDATES_ONLY` | 1 when a `HEATMAP_FILE` is given | both | `1`: the out-lists are taken from the heatmap and no ascent is made. `0`: the out-lists are computed as in LKH, by the ascent and the alpha-values (see the inherited keywords). The ATSP core then still takes its in-lists from the heatmap; the constrained core then does not use the heatmap at all. |
| `MAX_TRIALS` | 8 x number of nodes | both | Number of trials. One trial is one restart followed by one local search descent. `0` evaluates the start tour only. |
| `SEED` | 1 | both | Seed of the random number generator. `0` takes the seed from the system clock. |
| `TOUR_FILE` | none | both | File the best tour is written to at the end of the run. Every `$` in the name is replaced by the result `<P>_<cost>` (see *Reading the result*). Without this keyword no tour is written. |
| `TIME_LIMIT` | no limit | both | Time limit in seconds, counted from the start of the program. It is tested before every trial after the first one, so the first trial always runs to its end. |
| `TRACE_LEVEL` | 0 | both | Amount of output, see *What the solver prints*. |
| `RUNS` | 1 | both | Number of runs. Only the value 1 is accepted. |
| `KICK_TYPE` | 0 in the ATSP core, 4 in the constrained core | both | How every trial after the first one starts. `0`: rebuild restart, a new tour is built from the candidate lists with a preference for arcs of the best tour. `k >= 4`: kick restart, the best tour is perturbed by a random k-swap kick (an extension of the double-bridge move). Values 1 to 3 are rejected; a value above half the number of nodes (depot copies included) is lowered to that number. With fewer than 8 nodes this leaves less than 4, and no kick is made: every later trial starts again from the best tour. See the note below. |
| `PRECISION` | 100 | both | Factor by which arc costs are multiplied inside the search. See *Limits* before you change it or use large costs. |
| `HEATMAP_SYMMETRIC` | `NO` | both | `YES` (or `1`): every arc x->y of an out-list taken from the heatmap is also entered as y->x in the out-list of y. |
| `PI_FILE` | none | ATSP | File with two potentials per node that are added to the arc costs the search works with. See [file-formats.md](file-formats.md#pi_file). |
| `JV_CANDIDATE_FILE` | none | ATSP | Candidate file written by LKH-3 for the same instance. Both candidate lists are taken from it; neither the heatmap nor the ascent is used for them. See [file-formats.md](file-formats.md#jv_candidate_file). |
| `INITIAL_TOUR_FILE` | none | ATSP | File with a tour. The first trial starts from it. With `MAX_TRIALS = 0` the solver only evaluates this tour. See [file-formats.md](file-formats.md#initial_tour_file). |

Note on `KICK_TYPE`. Leave it out unless you want to compare restart
schemes: each core has its own default. In the constrained core the
default changes to 0 for a problem that has one vehicle, no capacity,
no time windows, no pickup-and-delivery pairs and 500 or more nodes.
An explicit `KICK_TYPE` entry always wins. With `TRACE_LEVEL >= 1` the
change is reported:

```
Default restart: KICK_TYPE = 0 (rebuild restarts; no constraints and DIMENSION >= 500)
```

## Keywords inherited from LKH

The parameter reader comes from LKH-AMZ, and the following keywords of
LKH are still accepted. You normally leave all of them out.

| Keyword | Default | What happens if you set it |
|---|---|---|
| `ASCENT_CANDIDATES` | 50 | Used only when the out-lists are computed by the ascent, that is, without a heatmap or with `HEATMAP_CANDIDATES_ONLY = 0` (and without `JV_CANDIDATE_FILE`): number of candidate edges per node during the ascent, at least 2. |
| `EXCESS` | 1 / number of nodes | Ascent only: largest alpha-value of a candidate, as a fraction of the lower bound. |
| `INITIAL_PERIOD` | half the number of nodes, at least 100 | Ascent only: length of the first period of the subgradient optimization. |
| `MAX_CANDIDATES` | 6 | Ascent only: number of arcs in each out-list. May be followed by `SYMMETRIC`. A value above the number of nodes minus 1 is lowered. |
| `SUBGRADIENT` | `YES` | Ascent only: `NO` skips the subgradient optimization. |
| `DEPOT` | 1 | The depot node. A `DEPOT_SECTION` in the problem file overrides it. A problem with several vehicles requires depot 1. |
| `HASHING` | `YES` | `NO` switches off the hash table of tours that have been searched. |
| `TIME_WINDOWS` | `NO` | `YES` routes the problem to the constrained core and switches the handling of time windows on even if the problem file has no `TIME_WINDOW_SECTION`. With such a section it is on in any case. |
| `PENALTY_MULTIPLIER` | 1500 | Changes the first number of the result, see *Reading the result*. It has no effect on the search. |
| `CTSP_TRANSFORM` | `NO` | Acts only on problem files with GTSP sets, which are not a supported problem class. |
| `MERGING` | `YES` | No effect: tours are merged only between runs, and there is one run. |
| `MOVE_TYPE` | 3 | No effect on the moves of the search. The constrained core sizes its undo stack with the value and accepts 0 to 1000 (`MOVE_TYPE: integer in [0, 1000] expected`); the ATSP core accepts any integer and ignores it. You need not set it. |
| `PENALTY` | `YES` | No effect. |
| `COMMENT` | | The rest of the line is ignored. |
| `EOF` | | Ends the parameter file. |

When the ascent is used, the solver prints a line
`Lower bound = ...` at `TRACE_LEVEL >= 1`. The ascent works on the
asymmetric cost matrix as it is, so this number is not a valid lower
bound on the cost of a tour.

## What the solver prints

Standard error carries the line that names the chosen core and all
error messages. Everything else goes to standard output.

With `TRACE_LEVEL = 0` standard output has one line, the result (in
the constrained core it is preceded by one note if a time window uses
the value 1000000, see
[file-formats.md](file-formats.md#time-windows)):

```
atsp5: Cost = 12_12, Runs = 1, Time = 0.00 sec.
```

With `TRACE_LEVEL = 1` the solver also prints the files it reads
(`Reading PROBLEM_FILE: "..." ... done`), the values of the parameters,
one line for every trial that improves the best tour, and statistics:

```
* 1: Cost = 0_43, Time = 0.00 sec.
* 2: Cost = 0_38, Time = 0.00 sec.
Run 1: Cost = 38_38, Time = 0.00 sec.

Writing TOUR_FILE: "cvrptw7.tour" ... done
Successes/Runs = 0/1
Cost.min = 38, Cost.avg = 38.00, Cost.max = 38
Penalty.min = 38, Penalty.avg = 38.00, Penalty.max = 38
Trials.min = 20, Trials.avg = 20.0, Trials.max = 20
Time.min = 0.00 sec., Time.avg = 0.00 sec., Time.max = 0.00 sec.
Time.total = 0.01 sec.
cvrptw7: Cost = 38_38, Runs = 1, Time = 0.01 sec.
```

A line `* <trial>: Cost = <penalty>_<cost>` shows the penalty itself
(0 for a tour that meets all constraints) and the cost of the new best
tour. The parameter listing shows the values after the adjustments made
for the problem (for example `MAX_CANDIDATES` limited to the number of
nodes minus 1); it does not list the `HEATMAP_` keywords. When the
time limit ends the run, `*** Time limit exceeded ***` is printed.

With `TRACE_LEVEL = 2` there is a line for every trial (without `*` if
the trial did not improve the best tour) and a report on the size of
the candidate lists.

All times come from the C library function `clock`: processor time on
Linux, elapsed time on Windows.

### Reading the result

The last line of standard output is

```
<label>: Cost = <P>_<cost>, Runs = 1, Time = <seconds> sec.
```

- `<cost>` is the cost of the best tour: the sum of its arc costs as
  given in the problem file.
- `<P>` is `PENALTY_MULTIPLIER * penalty + cost`. The penalty is 0 for
  a tour that meets all constraints. **The tour is feasible exactly
  when the two numbers are equal.** `Cost = 38_38` is a feasible tour
  of cost 38. `Cost = 9023_23` is a tour of cost 23 with penalty 6
  (1500 * 6 + 23).
- The penalty of a tour is the sum of three terms: for every customer
  at which the load of the vehicle exceeds the capacity, the excess
  load; the number of deliveries that are not preceded by their pickup
  on the same route; for every node that is reached after the end of
  its time window, the lateness.
- The search minimizes the penalty first and the cost second. The run
  ends normally also when the best tour still has a penalty.
- `<label>` is the name of the `PROBLEM_FILE` without its directory
  and without its extension (`atsp5` for `data/atsp5.atsp`).

The same pair `<P>_<cost>` appears in the `Run 1:` line, in the
statistics (`Penalty.min` and so on hold `<P>`, not the penalty) and in
the header of the tour file.

## Exit codes

| Code | Meaning |
|---|---|
| 0 | The run finished. The result line was printed and the tour file was written if `TOUR_FILE` was given. The best tour may still violate constraints; compare the two numbers of the result. |
| 1 | An error in the parameter file or in one of the input files. The message follows the line `*** Error ***` on standard error, preceded by the input line that caused it where there is one. Also: the run finished and printed its result line, but the `TOUR_FILE` could not be opened (`Cannot open TOUR_FILE: "..."`). |
| 2 | The solver was started without an argument. It prints `Usage: nls <parameter-file>`. |
| other | Abnormal termination by the operating system (see *Limits*). |

## Limits

The solver stops with exit code 1 and the quoted message in these
cases.

- **One run only.** `RUNS = 2` or more gives
  `RUNS must be 1 (got 2)`.
- **Problem type.** `TYPE` must be `TSP`, `ATSP`, `TSPTW` or `ACVRP`
  (`Unknown TYPE: ...`). The costs must be given as a full matrix:
  `EDGE_WEIGHT_TYPE : EXPLICIT` (`Unknown EDGE_WEIGHT_TYPE: ...`) and
  `EDGE_WEIGHT_FORMAT : FULL_MATRIX` (`Unknown EDGE_WEIGHT_FORMAT: ...`).
  At least 3 nodes (`DIMENSION < 3 or not specified`).
- **Cost matrix.** A problem file without the section gives
  `EDGE_WEIGHT_SECTION is missing`. A matrix with fewer than n x n
  numbers, or with a cost that is not an integer such as `3.5`, gives
  `EDGE_WEIGHT_SECTION: Missing weight`.
- **Size of the costs.** Every arc cost times `PRECISION` must fit in
  a 32-bit signed integer, so with the default `PRECISION = 100` an arc
  cost must not exceed 21,474,836. A larger cost gives, for example,
  `EDGE_WEIGHT_SECTION: the cost 30000000 of arc (1, 2) is too large:
  cost * PRECISION (PRECISION = 100) must lie within [-2147483648,
  2147483647]`. Set `PRECISION = 1` for larger costs. The diagonal of
  the matrix is not tested: it may hold any marker. On a problem with
  time windows keep the marker times `PRECISION` within the same range
  as well; otherwise the solver falls back to a slower evaluation of
  the time windows (with the same tours for integer times).
- **Several vehicles only for `TYPE : ACVRP`.** `VEHICLES` above 1 with
  any other type, also together with time windows, gives
  `VEHICLES: several vehicles are supported only for TYPE ACVRP`.
  The `VEHICLES` line must stand before the first data section
  (`VEHICLES must appear before the first data section (depot copies
  were created for 1 vehicle(s), the file declares 2)`).
  An ACVRP needs a capacity (`ACVRP: CAPACITY not specified`) and
  depot 1 (`ACVRP: depot must be node 1 (DEPOT_SECTION)`).
- **No fixed edges.** A `FIXED_EDGES_SECTION` gives
  `FIXED_EDGES_SECTION: fixed edges are not supported`.
- **Demands.** Without pickup-and-delivery pairs a demand must not be
  negative
  (`DEMAND_SECTION: negative demand for node 4 (signed demands need PICKUP_AND_DELIVERY_SECTION)`).
- **Times.** Window bounds and service times must lie in
  [0, 2147483647] (`TIME_WINDOW_SECTION: time out of range [0, 2147483647] for node ...`)
  and `Earliest` must not exceed `Latest`
  (`TIME_WINDOW_SECTION: Earliest > Latest for node ...`).
- **Tour file that cannot be written.** The `TOUR_FILE` is opened only
  after the search. If that fails, for example because the directory
  does not exist, the run reports `Cannot open TOUR_FILE: "..."` on
  standard error, still prints its result line and ends with exit
  code 1. On Windows a path that starts with a POSIX-style drive such
  as `/c/Users/...` is not understood; write `C:/Users/...` or a
  relative path.

The following limit is not checked by the solver.

- **Non-integer times.** Time windows and service times may be written
  as real numbers, but the clock of the solver is an integer and every
  update is truncated. With such data the fast evaluation of the time
  windows is also no longer exact: the penalty that the search works
  with, and reports, can differ from the step-by-step evaluation with
  this truncating clock by at most one unit per late arrival (see
  [architecture.md](architecture.md), section 6.6). Scale such data to
  integers.

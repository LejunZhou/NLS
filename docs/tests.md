# Tests

A small regression suite for the solver, and two tools that are useful
on their own: a tour verifier and a brute-force certifier. Everything
is plain Python 3 with the standard library.

| File | Content |
|---|---|
| `run_tests.py` | the regression suite |
| `verify_tour.py` | checks a tour file against its problem file |
| `certify.py` | finds the optimum of a tiny instance by enumerating all tours |
| `fixtures/` | 23 tiny instances with known optimum |
| `negative/` | 37 malformed problem files that the solver must reject |

## Running the suite

Build the solver, then run from the top of the repository:

```
python tests/run_tests.py
```

Where Python 3 is installed under the name `python3`, as on most Linux
systems, type `python3` here and in the commands below.

The script looks for the executable in `solver/` (`nls`, or `nls.exe`
on Windows). To test another build:

```
python tests/run_tests.py --solver path/to/nls
```

A run takes a few seconds and ends like this:

```
nls regression tests
solver: /path/to/solver/nls
python: 3.12.3
[verifier]
  27 checks, 0 failed (0.1 s)
[certify]
  24 checks, 0 failed (0.4 s)
[fixtures]
  486 checks, 0 failed (0.3 s)
[negative]
  155 checks, 0 failed (0.3 s)
[examples]
  35 checks, 0 failed (0.4 s)
[routing]
  37 checks, 0 failed (0.0 s)
[parameters]
  9 checks, 0 failed (0.0 s)
[robustness]
  20 checks, 0 failed (0.1 s)

Summary: 793 checks, 793 passed, 0 failed (1.7 s)
ALL TESTS PASSED
```

On Windows the suite has one check more (a problem file name with a
backslash). The exit code is 0 if all checks pass, 1 if a check fails
and 2 if the solver executable is not found. A failed check is printed with the
output of the solver run that caused it.

| Option | Meaning |
|---|---|
| `--solver PATH` | the executable to test (default: `solver/nls`, or the environment variable `NLS_SOLVER`) |
| `-v`, `--verbose` | list every check, not only the failed ones |
| `--only GROUP` | run one group only; may be repeated |
| `--seeds N [N ...]` | seeds for the fixtures (default 1 2 3) |
| `--keep` | keep the work directory with all parameter files, outputs and tours |

The suite writes nothing into the repository: it works in a temporary
directory, to which it copies the fixtures and the examples.

The file can also be run with pytest (`pytest tests/run_tests.py`),
which reports one test per group. pytest is not needed.

## What is checked

| Group | Checks |
|---|---|
| `verifier` | `verify_tour.py` itself, on tours whose cost and violations are known by hand; invalid tours and wrong file headers must be detected; the exit codes of its command line. No solver run. |
| `certify` | The expected optimum of every fixture is derived again by enumerating all tours. No solver run. |
| `fixtures` | The solver runs on every fixture with three seeds. The reported result, the tour file and the verifier must all agree with the certified optimum, and the tour must start at the depot. |
| `negative` | Malformed problem files, parameter files and heatmaps must be rejected: exit code 1, an error message, no tour file. A start without an argument must give exit code 2. |
| `examples` | Every example of `examples/` must give the result that [examples.md](examples.md) quotes, with a feasible tour. The heatmaps of the examples must be the ones `examples/cost_heatmap.py` writes. |
| `routing` | The line on standard error that names the search core: a file of type ATSP or TSP without constraint keywords goes to the ATSP core, a file with any constraint keyword (or a parameter file with `TIME_WINDOWS = YES`) to the constrained core. |
| `parameters` | A few rules of the parameter file: runs without a heatmap, file names with spaces, `$` in `TOUR_FILE`, comments and repeated entries, `MOVE_TYPE` accepted by both cores, evaluation of a given tour with `MAX_TRIALS = 0`, equal tours for equal seeds. |
| `robustness` | Limits of the input: the label of the result line is the name of the problem file; a cost that is too large for the default `PRECISION` is named in the message and accepted with `PRECISION = 1`; a large marker on the diagonal is accepted; with a `PI_FILE` the reported cost is the cost of the tour, also for the start tour of `MAX_TRIALS = 0`; `HASHING = NO` on an instance with 60 nodes that the suite generates; a `TOUR_FILE` in a missing directory gives the result line, an error message and exit code 1. If the sources lie next to the executable (`src/`), the suite also checks that the stamp counter of the move chains is unsigned, which no run can show. |

The checks of the group `negative` compare a short fragment of each
error message. If a later version of the solver words a message
differently, adapt the fragment in the table `NEGATIVE` of
`run_tests.py`.

## The fixtures

Each fixture is a problem with 3 to 8 nodes whose optimum was found by
enumerating all tours. The comment lines at the top of each file say
which rule the instance is built to test. The solver compares tours by
penalty first and cost second, and so does the certifier; two fixtures
have no tour that meets all constraints, and their optimum has a
penalty above 0.

| Fixture | Tests | Optimum |
|---|---|---|
| `atsp5_ring` | no constraints | 5 |
| `tw5_loose` | windows that do not bind | 5 |
| `tw4_reverse` | waiting, a deadline, a common service time | 36 |
| `tw4_late_return` | no tour is on time: late return to the depot | penalty 1, cost 36 |
| `tw3_depot_deadline` | the return to the depot is checked | 41 |
| `tw5_repair` | a cost increase is needed to remove lateness | 35 |
| `tw6_service_times` | service times per node (`SERVICE_TIME_SECTION`) | 60 |
| `tw5_depot3` | a depot other than node 1 | 54 |
| `tw4_open_window` | the latest time 1000000 means "no deadline" | 4 |
| `cvrp8_two_routes` | capacity, two vehicles | 235 |
| `cvrp7_unused_vehicle` | a vehicle that stays at the depot | 111 |
| `cvrptw5_capacity` | capacity binds, windows do not | 86 |
| `cvrptw5_windows` | one clock per vehicle | 68 |
| `cvrptw5_depot_deadline` | every vehicle must be back in time | 88 |
| `cvrptw5_joint` | capacity and windows bind together | 78 |
| `cvrptw6_service_times` | capacity, windows, service times per node | 78 |
| `pd5_order` | pickup before delivery | 79 |
| `pd5_interleaved` | two loads on board at the same time | 104 |
| `pd6_unpaired` | a node that belongs to no pair | 90 |
| `pdcap5_load` | pairs with loads and a capacity | 30 |
| `pdcap4_same_route` | pickup and delivery on the same route | 68 |
| `pdtw4_wait` | pairs with time windows | 33 |
| `pdtw4_infeasible` | no tour meets all constraints | penalty 1, cost 14 |

In the suite each fixture is solved with a heatmap of equal scores, for
which the solver takes the cheapest arcs of every node as candidates.
The parameter file of a run has five lines: `PROBLEM_FILE`,
`HEATMAP_FILE`, `MAX_TRIALS = 50`, `SEED` and `TOUR_FILE`.

To add a fixture, put the problem file into `fixtures/`, find its
optimum with `certify.py` and add a line to the table `FIXTURES` of
`run_tests.py`.

## verify_tour.py

```
python tests/verify_tour.py PROBLEM_FILE TOUR_FILE [--schedule]
```

The script reads the two files and checks, without any code of the
solver,

- that the tour lists every node once, depot copies included;
- its cost: the sum of the arc costs, where a depot copy has the costs
  of the depot and an arc between two depot nodes costs 0;
- the capacity: the load of every vehicle along its route;
- pickup and delivery: every delivery after its pickup, on the same
  route;
- the time windows: the clock of every vehicle with waiting and service
  times, the lateness at every node and at the return to the depot;
- the number of vehicles used;
- the numbers in the header of the tour file (`Cost = <P>_<cost>` and
  the lateness line) against the recomputed ones.

The rules are those of `docs/file-formats.md`. Example (the capacity
example of that document):

```
problem     : 7 nodes, 2 vehicles (tour of 8 nodes)
constraints : capacity
route 1     : 1 5 6 7 4 1   cost 20, load 6 of 8
route 2     : 1 2 3 1   cost 13, load 8 of 8
vehicles    : 2 of 2 used
cost        : 33
penalty     : 0 (capacity 0, pickup and delivery 0, time windows 0)
result      : FEASIBLE
```

With `--schedule` every stop is listed with its arrival time, its
window, the waiting time and the load. The penalty is the number the
solver minimizes before the cost: the excess load summed over the
customers at which a vehicle is overloaded, plus the number of
deliveries without a preceding pickup, plus the total lateness.

Exit code: 0 for a valid tour that meets all constraints, 1 for a valid
tour that violates a constraint, 2 if the tour is not valid, a file
cannot be read, or the header of the tour file disagrees with the
recomputed numbers. If the run used another `PENALTY_MULTIPLIER` than
the default 1500, pass it with `--penalty-multiplier`.

The script supports the problem files described in
`docs/file-formats.md` with integer time data. It takes the depot from
`DEPOT_SECTION` (default: node 1); a depot set with the parameter
`DEPOT` is not known to it.

The functions of the module can be used from Python:

```python
import verify_tour

problem = verify_tour.read_problem("acvrp.vrp")
tour, header = verify_tour.read_tour("acvrp.tour")
assert not verify_tour.check_permutation(tour, problem)
result = verify_tour.evaluate(problem, tour)
print(result.cost, result.penalty, result.routes)
```

## certify.py

```
python tests/certify.py tests/fixtures/cvrptw5_windows.vrp
```

```
tests/fixtures/cvrptw5_windows.vrp: 5 nodes, 2 vehicle(s), constraints: capacity, time windows
  penalty 0    cost 68     tour 1 2 4 5 6 3
  penalty 0    cost 68     tour 1 2 5 4 6 3
  penalty 0    cost 68     tour 1 3 6 2 4 5
  OPTIMUM: penalty 0, cost 68 (4 of 120 tours)
```

The script enumerates every tour of the instance (for several vehicles:
every order of the customers and the depot copies), evaluates each one
with the functions of `verify_tour.py` and prints the best ones. The
last line gives the optimum and the number of tours that reach it. The
number of tours grows as the factorial of the number of nodes, so the
script is meant for instances of up to about 9 nodes and refuses larger
ones (`--max-tours`).

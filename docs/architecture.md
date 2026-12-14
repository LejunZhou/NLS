# Architecture

This page explains how the solver works, for a reader who knows the
Lin-Kernighan heuristic and LKH. It follows the sources in `solver/src`, and
the names of files, functions, variables and constants are the ones used
there. How to run the solver is described in [parameters.md](parameters.md),
the files it reads and writes in [file-formats.md](file-formats.md).

## 1. The idea

LKH solves an asymmetric problem with n nodes as a symmetric problem with 2n
nodes: every node is split into a copy that only arcs leave and a copy that
only arcs enter, and the edge between the two copies is forced into the tour.
NLS searches the directed graph of the problem itself.

- There is one `Node` per node of the problem. The tour is a doubly linked
  ring (`Suc`, `Pred`) with a fixed orientation: `a->SUC(a)` is a tour arc for
  every node `a` (`base/Segment.h`).
- The cost of arc `a->b` is `a->C[b->Id]`, a row of the full cost matrix
  (`Distance_FULL_MATRIX` in `base/Distance.c`). The search reads it through
  `C(a, b)`, an inline function over the row `CS`, which holds the costs
  multiplied by `PRECISION` (`SearchCost` in each `LKH.h`).
- A move removes k tour arcs and adds k arcs. A removed arc leaves a tail
  without successor and a head without predecessor, and every added arc joins
  one of these tails to one of these heads. Tails stay tails and heads stay
  heads, so every tour segment between two removed arcs keeps its direction.
  No part of the tour is ever reversed.

Several things follow from the last point.

- A reconnection is 2k pointer assignments (`Reconnect3opt`, `Reconnect4opt`,
  `ReconnectChain` in `Reconnect.c`). There is no 2-opt flip, and the
  orientation flag `Reversed` of LKH stays 0.
- A move is undone from the list of the arcs it removed alone: it has written
  only the `Suc` of their tails and the `Pred` of their heads. A `MoveRecord`
  holds these (tail, head) pairs, the reconnections push one record on
  `MoveStack`, `RestoreTour` links the pairs again, and `StoreTour` commits by
  dropping the records.
- The gain of a move is the cost of the removed arcs minus the cost of the
  added arcs, each read in its direction.
- Fewer exchanges exist than in the symmetric case. Two removed arcs can only
  be joined into two cycles. Three removed arcs `t1->t2`, `t3->t4`, `t5->t6`
  have one reconnection that gives a tour: add `t1->t4`, `t3->t6`, `t5->t2`,
  which moves the segment `t2..t3` behind `t5`. Four removed arcs have one as
  well, the double bridge, which is not sequential. A sequential exchange
  (remove `CT[i]->CH[i]`, add `CT[i+1]->CH[i]`, close with `CT[1]->CH[d]`)
  gives one tour only for an odd number d of removed arcs: the map that sends
  each segment to the segment that follows it in the new ring is a product of
  two cycles of length d and therefore an even permutation, while a single
  cycle of even length is odd. Both cores close sequential exchanges at 3 and
  5 removed arcs, and whether a given exchange gives one tour depends only on
  the order of its tails around the tour.
- Candidates are arcs, and a node has two candidate lists: the **out-list**
  (`CandidateSet`: arcs that leave the node, `To` is the head) and the
  **in-list** (`InCandidateSet`: arcs that enter it, `To` is the tail). A
  candidate list always supplies an arc that the move adds, in its direction.

## 2. The executable

`nls` contains an entry point and two search cores.

| Part | Directory | Solves |
|---|---|---|
| entry point | `src/nls.c`, `src/dispatch.h` | chooses the core |
| ATSP core | `src/atsp` | problems without side constraints |
| constrained core | `src/constrained` | capacity, vehicles, time windows, pickup and delivery |
| base | `src/base` | compiled into both cores |

`main` in `nls.c` calls `UseConstrainedCore` (`dispatch.h`). That function
reads the parameter file to find the problem file (`ProblemFileOfParameters`)
and scans the whole problem file, because constraint sections may follow the
cost matrix (`ScanProblemFile`). The ATSP core is chosen only if the type is
`ATSP` or `TSP`, none of the keywords in the table `ConstraintKeywords`
occurs, and the parameter file does not set `TIME_WINDOWS = YES`. The test is
lexical. A file that cannot be read goes to the constrained core, whose
readers print the error. One line on standard error reports the choice.

The two cores define the same function and variable names with different
content (`LinKernighan`, `Penalty`, the `Node` structure and so on). The
Makefile therefore compiles the files of `base` once per core, against the
`LKH.h` of that core, links each core into one relocatable object (`ld -r`),
and hides all of its symbols except the entry point
(`objcopy --keep-global-symbol`). The entry points are the `main` of
`base/LKHmain.c`, renamed `NlsAtspMain` and `NlsConstrainedMain` at compile
time. Only one core runs per process.

## 3. What the base contributes

Most files of `src/base` are files of LKH-AMZ (see
[../NOTICE.md](../NOTICE.md)).

- `LKHmain.c`, `LKH.c`: the main function (section 4) and the global variables
  of LKH.
- `ReadHeatmap.c`, `ReadHeatmap.h`: the heatmap and `HeatmapScore(from, to)`.
- `Segment.h`, `Between.c`, `Distance.c`, `C.c`, `Forbidden.c`: access to the
  tour (`SUC`, `PRED`, `BETWEEN`), arc costs, and a test that allows every
  arc.
- `Activate.c`, `RemoveFirstActive.c`: the queue of active nodes.
- `Hashing.c`, `Hashing.h`: the hash table of tours.
- `KSwapKick.c`, `PrepareKicking.c`: the random K-swap kick of the kick
  restart.
- `RecordBetterTour.c`, `RecordBestTour.c`: recording the best tour
  (`BestSuc`, `NextBestSuc`, `BetterTour`, `BestTour`).
- `NormalizeNodeList.c`: a function of LKH that the constrained core calls at
  the end of a descent; it changes nothing here.
- `Ascent.c`, `Minimum1TreeCost.c`, `MinimumSpanningTree.c`, `Connect.c`,
  `GenerateCandidates.c`, `Heap.c`, `Heap.h`: the ascent and the alpha-values
  of LKH, used only when the out-lists are not taken from a heatmap.
- `AddCandidate.c`, `AddTourCandidates.c`, `SymmetrizeCandidateSet.c`,
  `IsCandidate.c`, `IsPossibleCandidate.c`, `FixedCandidates.c`,
  `CandidateReport.c`: helpers for candidate lists.
- `MergeTourWithBestTour.c`, `MergeWithTour.c`: the merge of LKH between runs,
  which is not reached because there is one run.
- `WriteTour.c`, `PrintParameters.c`, `Statistics.c`, `StatusReport.c`:
  output.
- `ReadLine.c`, `fscanint.c`, `eprintf.c`, `printff.c`, `GetTime.c`,
  `Random.c`: utilities.

## 4. The life of a run

`main` in `base/LKHmain.c` runs the following steps; the functions named
without a directory exist once per core.

1. **Parameters.** `ReadParameters` reads the parameter file and sets the
   defaults. With a `HEATMAP_FILE` the defaults are `HEATMAP_CANDIDATES = 8`
   and `HEATMAP_CANDIDATES_ONLY = 1`.
2. **Problem.** `ReadProblem` creates the nodes, reads the cost matrix into
   the rows `C` and fills the scaled rows `CS`. The constrained core also
   reads the constraint sections, creates the depot copies (section 6.1) and
   checks the problem as a whole.
3. **Heatmap.** `ReadHeatmap` (`base/ReadHeatmap.c`) reads one score per arc.
   The scores are used only to rank arcs when the candidate lists are built
   (the out-lists in step 5, the in-lists of the ATSP core at the first
   descent in step 6); the search never reads them.
4. **Working storage.** `AllocateStructures` allocates the tour tables, the
   hash table with its random numbers and `MoveStack`.
5. **Out-lists.** `CreateCandidateSet` calls `GenerateHeatmapCandidates`,
   which gives every node the `HEATMAP_CANDIDATES` arcs with the highest
   scores in its heatmap row (ties: lower cost, then lower node number). The
   field `Alpha` of an entry is its rank, 0 for the best. Without a heatmap
   the out-lists come from LKH's ascent and alpha-values; the ATSP core can
   also take both lists from a candidate file of LKH-3 (`ReadLKH3Candidates`).
6. **Trials.** `FindTour` makes `MAX_TRIALS` trials. Each trial picks a random
   `FirstNode`, builds a start tour (`ChooseInitialTour`: the restart),
   improves it to a local optimum (`LinKernighan`: the descent) and compares
   the result with the best tour of the run. The first call of `LinKernighan`
   builds the in-lists (`BuildInCandidates`).
7. **A better tour.** `RecordBetterTour` stores it in the `BestSuc` fields
   (the previous one moves to `NextBestSuc`). `AdjustCandidateSet` is the
   function of LKH, which works on edges, and treats both tour neighbors of a
   node alike: it appends the tour arc `a->SUC(a)` and also the arc
   `a->PRED(a)`, the reverse of a tour arc, to the out-list of `a`, and it
   moves an entry to the front if the arc or its reverse is in each of the two
   best tours. The in-lists stay as they are. `PrepareKicking` prepares the
   node data of the kick, and the hash table is emptied and given the new
   tour.
8. **Result.** `RecordBestTour` copies the tour to `BestTour`, `WriteTour`
   writes the tour file, and the last line reports `Cost = <P>_<cost>` with
   `P = PENALTY_MULTIPLIER * penalty + cost`.

`MAX_TRIALS` is only a loop bound: unless the time limit ends the run, the
first T trials of a longer run are the run with `MAX_TRIALS = T`.

## 5. The ATSP core

### 5.1 Candidate lists

The out-lists come from the rows of the heatmap (step 5 above). With a
heatmap, `BuildInCandidates` takes the in-list of a node from its heatmap
column in the same way: the `IN_LIST_SIZE` best-scored arcs that enter the
node. The two lists are independent. Without a heatmap the in-lists are the
transpose of the out-lists. At the first descent the `Cost` field of every
list entry is overwritten with the search cost of its arc, so that the move
tree reads the cost of an added arc from the entry it is scanning.

### 5.2 The descent

`LinKernighan` (`atsp/LinKernighan.c`) follows the control flow of LKH-3, with
one hash exit instead of three (see Hashing below):

```
repeat
    while the queue of active nodes is not empty:     sequential phase
        t1 = RemoveFirstActive(), t2 = SUC(t1)
        for View = HEAD_VIEW, TAIL_VIEW:
            chain steps of BestDirected5OptMove from the arc t1->t2
            improving step: commit (StoreTour) and leave the loop
            otherwise: undo the whole chain (RestoreTour)
    record the tour in the hash table
    one pass of NonSequentialMove over the tour arcs
until the pass finds nothing
```

**Anchor loop.** At the start all nodes are active. A node `t1` anchors moves
whose first removed arc is its outgoing tour arc `t1->t2`; every arc has one
tail, so this covers all arcs. With rebuild restarts, from trial
`RESTRICTED_SEARCH_AFTER + 1` on, an anchor arc that is an arc of the best
tour is skipped. `StoreTour` puts the tails of the removed arcs of a committed
move back into the queue.

**The two views.** `BestDirected5OptMove` (`atsp/Moves.c`) grows a sequential
exchange from the anchor arc in one of two mirror-image ways. In the head view
the open end is a head `h` (first `t2`): for an entry `w` of the in-list of
`h` it adds `w->h` and removes `w->SUC(w)`, and `SUC(w)` is the new open head.
In the tail view the open end is a tail `u` (first `t1`): for an entry `w` of
the out-list of `u` it adds `u->w` and removes `PRED(w)->w`, and `PRED(w)` is
the new open tail. The two views are the counterpart of LKH trying both tour
neighbors of `t1`. Before the tree, the function tries to move the single node
`t2` to another place, a 3-exchange for which it needs only the candidate arc
`t2->y` from the out-list of `t2`; the tree finds the same exchange only when
two of its added arcs are in the lists it scans.

**Chains of 5-exchange steps.** The tree goes down to five removed arcs and
can close an exchange with three or five. As soon as a closed exchange has
positive gain and gives one tour, it is executed and the function returns
`IMPROVING_STEP`. Otherwise the 5-exchange with the largest gain before its
closing arc (`G8`) is executed as a continuation and the function returns
`CHAIN_STEP`: the caller removes the closing arc again and calls the function
from there, as LKH-3 does with `BestSubsequentMove`. A chain has at most
`Dimension` steps. If it does not end in an improving step, it is undone as a
whole. The arcs that the chain has added are marked (`BeginChain`,
`MarkAddedArc`), and a continuation may not remove one of them as its last arc
(`AddedByChain`).

**Gain tests.** `G1, G3, G5, G7` are the gains after each added arc,
`G2, G4, G6, G8` after each removed arc. With fewer than `GAIN_TEST_SWITCH_N`
nodes a branch is followed only while the gain after every added arc is
positive, the criterion of LKH. From that size on the test is made after every
removed arc, so that a costly added arc passes if the arc it displaces costs
more. On the smaller instances with rebuild restarts, levels 4 and 5 of the
tree scan only the first `NARROW_WIDTH` entries of a list after trial
`NARROW_AFTER_TRIAL`.

**Feasibility masks.** `GivesOneTourRel` decides from the order of the tails
whether a sequential exchange gives one tour. For three removed arcs
`GivesOneTour` calls it with the ranks. For five, the result is tabulated:
once four arcs are chosen, the tails of arcs 2, 3 and 4 divide the tour into
four gaps, and only the gap of the fifth tail matters. `BuildGapMasks` fills
`GapMaskHead` and `GapMaskTail` (8 order codes, 4 bits each); the innermost
loop tests one bit before it reads any cost, and a level-4 state whose mask is
0 is not extended. Positions come from `Node.Rank`. `Reconnect.c` keeps the
ranks current at low cost: after an exchange `PartialRenumber` renumbers all
segments except the longest (`RankAfterPush`, `RankAfterPop`, `RankedMoves`).

**Look-ahead bounds.** A non-improving 5-exchange qualifies as a continuation
only if `G8` is positive and passes the look-ahead test of LKH-3: the cheapest
candidate arc that the next step could add at the new open end leaves a gain
of at least `PRECISION`. `LookaheadIn` and `LookaheadOut` hold, for every
node, the smallest cost among its list entries other than its tour neighbor.
They are derived from per-list minima (`RefreshListMinima`, once per descent)
and refreshed for the end nodes of every committed exchange
(`RefreshLookahead`).

**Non-sequential pass.** When the queue is empty, `NonSequentialMove` is
offered every tour arc once; it is the counterpart of `Gain23` in LKH-3. For
`t4` in the out-list of `t1` and `t3 = PRED(t4)`, removing `t1->t2`, `t3->t4`
and adding `t1->t4`, `t3->t2` splits the tour into two cycles. Removing one
arc of each cycle, `t5->t6` and `t7->t8`, and adding `t5->t8`, `t7->t6` always
joins them. If the split has positive gain, the function walks both cycles (at
most `NONSEQ_WALK_MAX` positions each) with the second added arc taken from an
out-list; in any case it tries the four joins next to the split points. The
first improving move is committed, and the sequential phase runs again.

**Acceptance and bookkeeping.** `Improvement` keeps a move with positive gain
and undoes any other. The reconnections keep three things current with the
ring: `SucCost` (the search cost of the tour arc out of each node), the tour
hash, and the move stack.

**Hashing.** The hash of a tour is the XOR of `Rand[tail] * Rand[head]` over
its arcs, updated by every reconnection and every undo. At the end of each
sequential phase the pair (hash, cost) is entered in the table. When a move
committed in the sequential phase leads to a tour that is in the table, the
descent stops at once: the tour was the end of an earlier sequential phase or
is the best tour. LKH-3 has two more exits of this kind, which this core does
not have: a tour that is already in the table at the end of a sequential phase
is not entered again but still gets its non-sequential pass, and the tour
after a non-sequential move is not looked up. `FindTour` empties the table
whenever a trial finds a better tour.

### 5.3 The per-trial merge

From the second trial on, `FindTour` merges every local optimum with the best
tour (`MergeWithBestTourIPT` in `atsp/FindTour.c`), by iterative partial
transcription as in LKH-3. Nodes whose two tour neighbors agree in both tours
are contracted. Where the two tours visit the same set of nodes between the
same end nodes at different cost, the cheaper sub-path is copied into the
other tour. Only sub-paths in tour direction are compared. The cheaper of the
two resulting tours replaces the local optimum if a transcription has changed
it and it costs less than the local optimum; the unchanged best tour never
replaces it.

### 5.4 The restart

The default is the rebuild restart (`KICK_TYPE = 0`): `ChooseInitialTour`
constructs every start tour by the random walk of LKH over the out-lists. From
the current node `N` the next node is chosen at random among the unvisited
nodes offered by the first of these rules that offers one: (B) an out-list
entry with `Alpha <= AlphaMax` whose arc `N->NextN` is an arc of the best tour
or of the best tour before it; (C) any out-list entry; (D) the next node of
the ring. Rule (B) carries the best tour into the new start tour. `AlphaMax`
is `REBUILD_RANK` = 0: the walk keeps an arc of the best tour only where it is
the first choice of the heatmap and rebuilds the tour at random elsewhere. On
instances with at least `REBUILD_LATE_MIN_N` nodes whose out-lists come from
the heatmap, the bound becomes `REBUILD_RANK_LATE` after trial
`REBUILD_LATE_TRIAL`. With `KICK_TYPE >= 4` the trials after the first perturb
the best tour with `KSwapKick` instead.

### 5.5 Files

| File | Content |
|---|---|
| `LKH.h` | declarations of the core: `Node`, `Candidate`, `MoveRecord`, `SearchCost`, prototypes |
| `ReadParameters.c` | the parameter file and the defaults of this core |
| `ReadProblem.c` | the problem file, the scaled rows `CS`, `PI_FILE`, `INITIAL_TOUR_FILE` |
| `AllocateStructures.c` | tour tables, hash table, `MoveStack` |
| `CreateCandidateSet.c` | chooses the source of the out-lists |
| `GenerateHeatmapCandidates.c` | out-lists from heatmap rows; `ReadLKH3Candidates` |
| `BuildInCandidates.c` | in-lists from heatmap columns, or as transpose of the out-lists |
| `AdjustCandidateSet.c` | adds the tour neighbors of a new best tour to the out-lists |
| `FindTour.c` | the trial loop and `MergeWithBestTourIPT` |
| `ChooseInitialTour.c` | the start tour of a trial: rebuild or kick |
| `LinKernighan.c` | the descent: sequential phase, non-sequential pass, hashing |
| `Moves.c` | `BestDirected5OptMove`, `NonSequentialMove`, single-tour test, masks, bounds |
| `Reconnect.c` | the three reconnections, tour hash, rank maintenance |
| `Improvement.c` | accepts a move with positive gain, undoes any other |
| `StoreTour.c` | commits the moves on the stack and queues their tails |
| `RestoreTour.c` | undoes the moves on the stack |
| `Penalty.c` | stubs for the base: the penalty is always 0 |

## 6. The constrained core

### 6.1 Vehicles as depot copies

A problem with m vehicles is one tour through the nodes of the file and m - 1
copies of the depot, which `CreateNodes` (`constrained/ReadProblem.c`) appends
to the node set: `Dimension = FileDimension + Salesmen - 1`. A copy has the
cost row and column of the depot, and an arc between two depot nodes costs 0.
The depot and its copies are the nodes with `DepotId != 0`; they cut the ring
into m routes, and two adjacent depot nodes are an unused vehicle. The heatmap
has `Dimension` rows and columns and so includes the copies.

### 6.2 The penalty

`Penalty()` (`constrained/Penalty.c`) returns a nonnegative integer that is 0
exactly for the tours that satisfy every constraint. It is the sum of up to
three terms.

- **Capacity** (`Capacity > 0`): the load of a route at a customer is the sum
  of the demands from the start of the route. Every customer at which the load
  exceeds the capacity adds the excess. With pickup and delivery the demands
  are signed, and the same rule bounds the load carried along the route.
- **Pickup and delivery** (`PickupDeliveryUsed`): one unit for every delivery
  node that is not preceded by its pickup node within its route. One pass with
  a route stamp (`PdSeen`) counts them.
- **Time windows** (`TimeWindowsUsed`): every route has its own clock, which
  starts at the opening time of the depot. Travel along an arc takes its cost,
  the service time of a node is added when the vehicle leaves it, an early
  arrival waits, and a late arrival adds its lateness. The return to the depot
  is checked against the closing time of the depot.

`Penalty()` stops early: all terms are nonnegative, so once the running sum
can no longer pass the acceptance test, it returns a value that fails the
test.

### 6.3 Acceptance and repair mode

`Improvement` (`constrained/Improvement.c`) compares tours by the pair
(penalty, cost), penalty first: a move is accepted if it lowers the penalty,
or leaves it unchanged and lowers the cost. This is the rule of LKH-3. On a
feasible tour only moves with positive gain are submitted to the test. While
the tour violates a constraint (`CurrentPenalty > 0`), the search is in
**repair mode**: every move of the families 1, 2 and 3(b) of section 6.4 and
every close of a chain (family 4) is submitted, whatever its gain, so the
search can pay cost to remove a violation (`Repair` in `SearchMovesWith`).
The sweeps 3(a) submit moves of positive gain only, and a chain is extended
only while its gain is positive, in repair mode too. Each accepted move lowers
(penalty, cost) lexicographically, so the descent terminates.

### 6.4 The move search

`LinKernighan` (`constrained/LinKernighan.c`) takes the active nodes one by
one as anchor `t1` and calls `SearchMoves` (`constrained/Moves.c`) for the arc
`t1->SUC(t1)`. The search is first improvement: it stops at the first accepted
move, which `StoreTour` commits. The in-lists of this core are the transpose
of the out-lists. The move families, in the order in which they are tried:

1. **Relocation** of the node `t2` to the place in front of a node of its
   out-list.
2. **Directed 3-opt**: `t4` from the out-list of `t1`, `t6` from the out-list
   of `t3 = PRED(t4)`; the third added arc is determined.
3. **Patching** of the two cycles that the pair (`t3`, `t4`) of family 2
   splits the tour into: (a) if the split has positive gain, sweeps over both
   cycles with the fourth arc from an out-list; (b) four fixed patches next to
   the split points.
4. **Sequential chain** over the in-lists with closes at 3 and 5 removed arcs.
   The single-tour test is a comparison of positions for three arcs and the
   slot masks `CLOSE5_SLOTS` / `CLOSE5_SLOT_OK` for five.

Which parts run depends on the constraints of the instance:

| Constraints | 1, 2, 3(b), 4 | sweeps 3(a) | chains of moves | repair mode |
|---|---|---|---|---|
| none active (for example an ATSP file with `VEHICLES : 1`) | yes | yes | yes | no |
| capacity | yes | yes | no | yes |
| time windows | yes | no | no | yes |
| capacity and time windows | yes | yes | no | yes |
| pickup and delivery, alone or combined | yes | no | no | yes |

The sweeps take O(n) steps per split, unlike all other families, and submit
only moves of positive gain. "Chains of moves" is the driver in `LinKernighan`
for instances without an active constraint: when no single move improves, it
applies the best move from the anchor even though it loses (`ChainStep`) and
searches again from the new tour, for at most `MAX_CHAIN_STEPS` steps and only
while the partial sum of the gains stays positive.

### 6.5 Start tours and the kick restart

The first trial builds a tour by the walk of LKH over the out-lists. With time
windows `ScheduleByDeadline` then puts the nodes in order of their deadlines,
and with a capacity `PlaceDepotsFirstFit` places the depot copies so that a
new route opens where the load would exceed the capacity
(`constrained/ChooseInitialTour.c`). A rebuild restart (`KICK_TYPE = 0`)
repeats the walk in every trial, with a preference for the arcs of the best
tour.

The default restart is the kick (`KICK_TYPE = 4`): every later trial restores
the best tour and perturbs it with `KSwapKick` (`base/KSwapKick.c`), which
picks K tour arcs by random walks on the out-lists and reorders the K segments
without reversing any. A depot repair follows. With capacity and time windows
and without pickup and delivery, `RepairOverload` moves depot nodes only where
a route is overloaded, and only if the kicked ring violates the capacity; in
all other classes `PlaceDepotsFirstFit` is applied (it does nothing without a
capacity). After `REPAIR_IF_BETTER_AFTER` trials a repair is kept only if it
lowers the penalty (`RepairIfBetter`), except on instances with pickup and
delivery.

**Scoped activation.** The best tour is a local optimum of the descent. After
a kick, `LinKernighan` therefore makes only those nodes active that are next
to an arc that the kick or the depot repair changed: a node is left out if
both of its tour arcs are arcs of the best tour. `StoreTour` activates the
nodes of every accepted move, so the search spreads as far as it finds
improvements. A descent also stops when it reaches a tour whose hash is in the
table of earlier local optima. For an instance without constraints and with at
least `REBUILD_DEFAULT_MIN_N` nodes, `ReadProblem` changes the default to the
rebuild restart, which activates all nodes.

### 6.6 The exact speed devices

Almost all submitted moves are rejected. `LinKernighan` keeps a **committed
tour**, the ring while no move is pending, and three devices use data cached
for it to decide a candidate without walking the whole ring. On every instance
without time windows, and on an instance with time windows whose time
arithmetic is exact in integers (`TwExactInt`, see the end of this section),
each returns the value of the plain walk, or a value that fails the acceptance
test where the plain walk fails it too, so the search takes the same decisions
with and without them. The end of this section says what holds for other time
data.

- **Cached time-window walk** (`TwWalkBuild`, `TwWalkCached` in `Penalty.c`).
  For the committed tour the clock, the summed lateness and the position of
  every node are stored. A candidate differs only in the successors of the
  tails of its removed arcs. Its walk starts at the first of these tails with
  the stored clock and the stored lateness of the tour up to there, follows
  the candidate, and ends when all rewired tails are behind and the clock
  equals the stored clock (the rest repeats the committed walk and adds the
  stored remainder), or when a lower bound is rejected: a later clock can only
  give more lateness. Between two rewired tails it jumps over a stretch that
  it reaches with the stored clock.
- **Capacity filter** (`CapFilter` and its callers in `Moves.c`,
  `Penalty_BuildRouteCache` in `Penalty.c`). The capacity and time-window
  terms of the penalty are sums over routes, and a move changes only the
  routes that contain a removed arc. The filter is used on instances with a
  capacity and without pickup and delivery: the route cache keeps no
  precedence term, and the load bounds of the filter need nonnegative demands.
  From per-node prefix and suffix demands of the committed routes the filter
  computes the load of every route that the move creates, without applying the
  move. If that already shows that the penalty cannot pass the acceptance
  test, the move is skipped, which leaves the same state as applying,
  rejecting and undoing it. Otherwise the filter hands the capacity term to
  `Penalty()` (`CapTermKnown`), which skips its capacity walk. The cache is
  declared valid (`CapCacheValid`) only under the conditions listed at
  `Penalty_BuildRouteCache`, the last of which is that the route penalties add
  up to the penalty of the committed tour.
- **Virtual evaluation** (`VirtualEval`, the `VIRTUAL3/4/5` macros,
  `Penalty_VirtualOK`). With time windows and neither capacity nor pickup and
  delivery, `Penalty()` reads the successors of a candidate only in the cached
  walk, which needs no more than the new successors of the rewired tails. The
  move is evaluated from that list and applied only if it is accepted. The
  value is the one that `Penalty()` returns for the applied move, since both
  come from the cached walk.

Two smaller devices are exact on every instance: `SearchMovesWith` is compiled
twice, with and without the capacity filter, and a bound memo
(`Close5MemoBound`) skips a scan of depth-5 closes when the best gain it could
reach is known from an earlier scan in the same call.

**Integer time data.** The clock and the penalty are 64-bit integers, while
windows and service times are read as real numbers. On an instance with time
windows, `TwExactInt` (`Penalty.c`) tests once per run whether the time
arithmetic is exact in integers:

- the window of the depot, the windows of all customers and all service times
  are integers;
- every entry of the cost matrix, the diagonal included, multiplied by
  `PRECISION` fits in a 32-bit integer, also with the Pi-values of its two
  nodes added;
- a bound on every clock and penalty value that a walk can reach is below
  2^52.

If the test holds, the time-window walks use an integer clock, every stored
sum is exact, and the statement at the head of this section applies. If it
fails, three things change.

- The cached walk makes its steps in double, like the plain walk, and does not
  jump. It still takes the lateness of the tour up to the first rewired tail
  and the remainder at its end from the cache, and it still applies the lower
  bound. A lateness step with non-integral data is truncated at the running
  total, so each of these stored sums can differ from the plain walk by at
  most one unit for every late arrival that it covers.
- Virtual evaluation returns the value of this walk.
- The route cache is not built and the capacity filter is not used: every
  candidate is evaluated by `Penalty()`.

With non-integral windows or service times the search therefore works with
penalties that can differ by a few units from those of the plain walk, and its
decisions and the penalty it reports can differ accordingly. If the time data
are integral and the test fails only because of a large marker on the diagonal
of the matrix, every step is still exact and the tours are the same; the run
is slower.

### 6.7 Files

| File | Content |
|---|---|
| `LKH.h` | declarations of the core: `Node` with the constraint data, the caches, prototypes |
| `ReadParameters.c` | the parameter file and the defaults of this core |
| `ReadProblem.c` | the problem file with all constraint sections, depot copies, checks |
| `AllocateStructures.c` | tour tables, hash table, `MoveStack` |
| `CreateCandidateSet.c` | chooses the source of the out-lists |
| `GenerateHeatmapCandidates.c` | out-lists from heatmap rows |
| `BuildInCandidates.c` | in-lists as transpose of the out-lists |
| `AdjustCandidateSet.c` | adds the tour neighbors of a new best tour to the out-lists |
| `FindTour.c` | the trial loop; compares tours by (penalty, cost) |
| `ChooseInitialTour.c` | start tour, deadline order, depot placement, kick and depot repair |
| `LinKernighan.c` | the descent: anchor loop, scoped activation, chains of moves, hashing |
| `Moves.c` | `SearchMoves`, the capacity filter, virtual evaluation, `ChainStep` |
| `Penalty.c` | the penalty terms, the cached time-window walk, the route cache |
| `Reconnect.c` | the three reconnections and `RenumberRanks` |
| `Improvement.c` | the lexicographic acceptance test |
| `StoreTour.c` | commits the moves on the stack and activates their nodes |
| `RestoreTour.c` | undoes the moves on the stack |

## 7. Constants you might tune

Everything a normal run needs is a keyword of the parameter file
([parameters.md](parameters.md)); `HEATMAP_CANDIDATES`, `KICK_TYPE` and
`MAX_TRIALS` are the ones that shape the search. The constants below are fixed
at compile time.

ATSP core (`src/atsp`):

| Constant | File | Value | Meaning |
|---|---|---|---|
| `IN_LIST_SIZE` | `BuildInCandidates.c` | 8 | length of an in-list taken from the heatmap |
| `GAIN_TEST_SWITCH_N` | `Moves.c` | 500 | size from which the gain is tested after removed arcs |
| `NARROW_AFTER_TRIAL` | `Moves.c` | 500 | last trial with full scans at levels 4 and 5 |
| `NARROW_WIDTH` | `Moves.c` | 6 | entries scanned at these levels afterward |
| `NONSEQ_WALK_MAX` | `Moves.c` | 1000 | longest walk along a cycle in `NonSequentialMove` |
| `RESTRICTED_SEARCH_AFTER` | `LinKernighan.c` | 5 | last trial with best-tour arcs as anchors |
| `REBUILD_RANK` | `ChooseInitialTour.c` | 0 | `AlphaMax` of rule (B), section 5.4 |
| `REBUILD_RANK_LATE` | `ChooseInitialTour.c` | 7 | the same in late trials on large instances |
| `REBUILD_LATE_TRIAL` | `ChooseInitialTour.c` | 100 | last trial before the late value applies |
| `REBUILD_LATE_MIN_N` | `ChooseInitialTour.c` | 500 | smallest instance with a late value |

Constrained core (`src/constrained`):

| Constant | File | Value | Meaning |
|---|---|---|---|
| `MAX_CHAIN_STEPS` | `LinKernighan.c` | 25 | longest chain of moves |
| `REPAIR_IF_BETTER_AFTER` | `ChooseInitialTour.c` | 100 | last trial that keeps every depot repair |
| `REBUILD_DEFAULT_MIN_N` | `ReadProblem.c` | 500 | size from which rebuild restarts are the default |

Base and build:

| Constant | File | Value | Meaning |
|---|---|---|---|
| `WALK_STEPS` | `base/KSwapKick.c` | 50 | steps of one random walk of the kick |
| `HUNT_COUNT` | `base/KSwapKick.c` | 10 + n/1000 | nodes tried as the start of the kick |
| `CFLAGS` | `Makefile` | `-O3` | compiler options |

The rules that depend on the number of the trial depend on nothing else, so a
run with fewer trials stays the beginning of a run with more trials.

## 8. Where to start

**A new constraint** belongs in the constrained core.

1. `dispatch.h`: add the keyword of its section to `ConstraintKeywords`, so
   that such a file is routed to this core.
2. `constrained/ReadProblem.c` and `constrained/LKH.h`: read the section into
   new fields of `Node` and check it at the end of `ReadProblem`, where all
   sections have been read.
3. `constrained/Penalty.c`: add a nonnegative integer term to `Penalty()` that
   is 0 exactly when the constraint holds, with the early stop of the other
   terms. This is enough for a correct search: constraints act through the
   acceptance test alone.
4. Check the conditions of the speed devices. The capacity filter requires
   that every term of the penalty is a sum over routes and is part of the
   cached route penalties (`Penalty_BuildRouteCache` must return before it
   sets `CapCacheValid` otherwise), virtual evaluation
   requires that `Penalty()` reads successors only in the cached time-window
   walk (`Penalty_VirtualOK`), and the bound in `TwExactInt` must cover the
   new term.
5. Decide the policies: repair mode and the sweeps (`Repair` and the condition
   of family 3(a) in `SearchMovesWith`), chains of moves (the condition in
   `LinKernighan`), the start tour and the repair after a kick
   (`ChooseInitialTour`).
6. Teach `tests/verify_tour.py` and `tests/certify.py` the constraint and add
   small fixtures with certified optima
   ([../tests/README.md](../tests/README.md)); if a model is to be trained for
   the class, add its node or arc features to the guidance package
   ([../guidance/README.md](../guidance/README.md)).

**A new move** needs three things: an enumeration that takes every added arc
but the last from a candidate list, a test that the result is one tour, and a
reconnection that pushes a `MoveRecord` with the removed arcs (at most five).

- In the constrained core, add a family to `SearchMovesWith` and submit each
  move with `SUBMIT_MOVE(skip, apply, virtual)`: `apply` is the reconnection,
  `skip` the capacity filter called with the segments of the move in the order
  of the new ring (see `CapFilter3`, `CapFilter4`, `CapFilter5`), and
  `virtual` the list of rewired tails with their new successors. Acceptance,
  undo, repair mode and the caches then work unchanged.
- In the ATSP core, a sequential move extends the tree of
  `BestDirected5OptMove` and a non-sequential one belongs in
  `NonSequentialMove`. The reconnection must also update `SucCost` and the
  tour hash, as the functions of `atsp/Reconnect.c` do, and the move is
  submitted to `Improvement`, which updates the ranks.

The regression suite solves small instances whose optimum is certified and
checks every tour with an independent verifier, and the brute-force certifier
`tests/certify.py` gives the optimum of a small instance for any combination
of the constraints.

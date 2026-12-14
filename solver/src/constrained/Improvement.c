#include "Segment.h"
#include "LKH.h"

/*
 * Improvement.c -- the acceptance test for a move that has been applied.
 *
 * A tour is rated by the pair (penalty, cost). The penalty measures by
 * how much the tour violates the side constraints (Penalty.c); it is 0
 * for a feasible tour. The cost is the length of the tour. Tours are
 * compared lexicographically, penalty first: a move is accepted if it
 * lowers the penalty, whatever it does to the cost, or if it leaves the
 * penalty unchanged and lowers the cost. This is the rule of LKH-3. It
 * lets the search pay length for feasibility while the tour is
 * infeasible, and never feasibility for length.
 */

/*
 * Improvement is called with the move applied to the ring (its record
 * is on MoveStack) and *Gain holding its cost gain.
 *
 * If the move is accepted, the function returns 1. PenaltyGain is the
 * amount by which the penalty fell; the caller subtracts it from
 * CurrentPenalty. The ranks are renumbered, and the caches of Penalty.c
 * that describe the committed tour are rebuilt for the new ring: from
 * here on the move is never undone (StoreTour only pops its record).
 *
 * If the move is rejected, the function undoes it, sets *Gain and
 * PenaltyGain to 0 and returns 0.
 *
 * CurrentGain is set before Penalty() is called because Penalty() stops
 * as soon as the outcome of the test below is certain, and that depends
 * on the sign of the gain. After such a stop the value it returns is
 * only guaranteed to fail the test; a value that passes is the penalty
 * of the new tour, not such a substitute, which is what the cache
 * rebuild relies on. (With non-integral time data it is the value of
 * the cached walk, which can differ slightly from that of a plain walk;
 * see Penalty.c. The route cache is not built in that case.) The
 * arguments t1 and SUCt1 are not used; the signature is LKH's.
 */
int Improvement(long long *Gain, Node *t1, Node *SUCt1)
{
    long long NewPenalty;

    CurrentGain = *Gain;
    NewPenalty = Penalty();
    if (NewPenalty <= CurrentPenalty) {
        if (NewPenalty < CurrentPenalty || CurrentGain > 0) {
            PenaltyGain = CurrentPenalty - NewPenalty;
            RenumberRanks();
            Penalty_BuildTwCache();
            Penalty_BuildRouteCache(NewPenalty);
            return 1;
        }
    }
    RestoreTour();
    *Gain = PenaltyGain = 0;
    return 0;
}

#include "Segment.h"
#include "LKH.h"

/*
 * Improvement.c -- accept or reject the move that was just executed.
 *
 * Improvement is called after a move with gain *Gain (in search units)
 * has been executed and pushed on the move stack. A move with positive
 * gain is kept: the ranks are updated and 1 is returned. Any other move
 * is undone, *Gain is set to 0 and 0 is returned. The undo removes the
 * top record of the move stack only, so the earlier steps of a chain
 * stay in place.
 *
 * This is the test that Improvement of LKH-3 applies to a problem
 * without a penalty function. The move functions of this core submit
 * only moves whose gain they have found positive. The parameters t1 and
 * SUCt1 are not used.
 */

int Improvement(long long *Gain, Node *t1, Node *SUCt1)
{
    if (*Gain > 0) {
        RankAfterPush();
        return 1;
    }
    KeptMoves = Moves - 1;
    RestoreTour();
    KeptMoves = 0;
    *Gain = 0;
    return 0;
}

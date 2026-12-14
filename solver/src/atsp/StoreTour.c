#include "Segment.h"
#include "LKH.h"

/*
 * StoreTour.c -- commit the exchanges on the move stack.
 *
 * StoreTour is called when the exchanges recorded on MoveStack have
 * improved the tour. For every removed arc of every record it puts the
 * tail into the queue of active nodes and refreshes the look-ahead
 * bounds of both end nodes, which depend on a node's tour neighbors.
 * Only tails are queued: a queued node serves as the tail of the first
 * removed arc of a move, and the tails are the nodes whose outgoing tour
 * arc has changed. On return the stack is empty and the exchanges can no
 * longer be undone.
 */

void StoreTour()
{
    Node *t;
    int j;
    int RanksCurrent = RankedMoves == Moves;

    while (Moves > 0) {
        Moves--;
        for (j = 0; j < 2 * MoveStack[Moves].Arcs; j++) {
            t = MoveStack[Moves].t[j];
            if (!(j & 1))
                Activate(t);
            RefreshLookahead(t);
        }
    }
    /* Ranks that were current remain current for the empty stack. */
    RankedMoves = RanksCurrent ? 0 : -1;
}

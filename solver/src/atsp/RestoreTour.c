#include "Segment.h"
#include "LKH.h"

/*
 * RestoreTour.c -- undo the exchanges on the move stack.
 *
 * RestoreTour pops the records of MoveStack down to KeptMoves and
 * links the removed arcs of each record again. An exchange rewrites only
 * the successor of the tail and the predecessor of the head of each arc
 * it removes, so linking every recorded (tail, head) pair restores the
 * tour exactly, whatever arcs the exchange added. SucCost, the tour hash
 * and, where possible, the ranks are restored along the way.
 */

/* Number of records at the bottom of MoveStack that RestoreTour keeps.
   It is 0 except while Improvement undoes a rejected move, which leaves
   the earlier steps of a chain in place. */
int KeptMoves = 0;

void RestoreTour()
{
    Node *a, *b;
    int j;

    while (Moves > KeptMoves) {
        Moves--;
        for (j = 0; j < MoveStack[Moves].Arcs; j++) {
            a = MoveStack[Moves].t[2 * j];
            b = MoveStack[Moves].t[2 * j + 1];
            /* Hash: the added arc out of a goes out, the removed arc
               a->b comes back. a->Suc is read before it is overwritten. */
            if (HashingUsed)
                Hash ^= Rand[a->Id] * Rand[a->Suc->Id]
                      ^ Rand[a->Id] * Rand[b->Id];
            a->Suc = b;
            b->Pred = a;
            SET_SUC_COST(a, b);
        }
        RankAfterPop();
    }
}

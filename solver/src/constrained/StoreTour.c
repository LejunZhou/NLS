#include "Segment.h"
#include "LKH.h"

/*
 * StoreTour.c -- commits the moves that are on MoveStack.
 *
 * LinKernighan calls StoreTour after a move, or a chain of moves, has
 * been accepted. Every node whose Suc or Pred link one of the moves
 * changed is made active, so that the search resumes around the changed
 * arcs, and its links are copied to OldSuc and OldPred as in LKH's
 * StoreTour. The records are popped. With an empty MoveStack the
 * current ring is the committed tour: RestoreTour has nothing left to
 * undo.
 */

void StoreTour()
{
    Node *t;
    int j;

    while (Moves > 0) {
        Moves--;
        for (j = 0; j < 2 * MoveStack[Moves].Arcs; j++) {
            t = MoveStack[Moves].t[j];
            Activate(t);
            t->OldPred = t->Pred;
            t->OldSuc = t->Suc;
        }
    }
}

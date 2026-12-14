#include "Segment.h"
#include "LKH.h"

/*
 * RestoreTour.c -- undoes the moves that are on MoveStack.
 *
 * The records are popped, last move first, and the arcs each of them
 * removed are put back. A record lists its removed arcs as the pairs
 * t[2j]->t[2j+1], j = 0..Arcs-1, and a reconnection writes only the
 * Suc field of these tails and the Pred field of these heads
 * (Reconnect.c). Relinking the pairs therefore restores the ring
 * exactly, whatever arcs the move added. The Rank fields are not
 * touched; a caller that renumbered them for an undone move calls
 * RenumberRanks afterward.
 */

/* Stack depth at which RestoreTour stops. It is 0, so that every pending
   move is undone, except while the chain driver of LinKernighan tries to
   close a chain: there it is the number of chain steps on the stack, so
   that a rejected closing move is undone alone and the steps stay
   applied. */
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
            a->Suc = b;
            b->Pred = a;
        }
    }
}

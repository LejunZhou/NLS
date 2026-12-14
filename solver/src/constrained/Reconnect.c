#include "Segment.h"
#include "LKH.h"

/*
 * Reconnect.c -- the tour reconnections of the constrained core.
 *
 * The tour is a directed ring of Suc/Pred links. A move removes k tour
 * arcs (tail -> head) and adds k arcs, each of which again joins one of
 * the tails to one of the heads. Every tour segment therefore keeps its
 * direction, a reconnection is 2k pointer assignments, and the segment
 * reversal ("flip") of symmetric LKH does not exist here.
 *
 * Each reconnection pushes one MoveRecord on MoveStack that lists the
 * removed arcs. A reconnection writes only the Suc field of the removed
 * arcs' tails and the Pred field of their heads, so RestoreTour undoes
 * it from the record alone, and StoreTour commits it by dropping the
 * record.
 *
 * The functions do not test whether the result is a single cycle; that
 * is the caller's job (Moves.c). They do not update the Rank fields
 * either: RenumberRanks renumbers the ring once a move is kept.
 */

/*
 * Directed 3-opt move: removes the arcs t1->t2, t3->t4, t5->t6 and adds
 * t1->t4, t3->t6, t5->t2. The result is one cycle if and only if t5
 * does not lie on the tour path t2 .. t3. With t3 == t2 (and t4 the
 * successor of t2) the move relocates the single node t2 between t5
 * and t6.
 */
void Reconnect3opt(Node *t1, Node *t2, Node *t3,
                   Node *t4, Node *t5, Node *t6)
{
    MoveStack[Moves].t[0] = t1;
    MoveStack[Moves].t[1] = t2;
    MoveStack[Moves].t[2] = t3;
    MoveStack[Moves].t[3] = t4;
    MoveStack[Moves].t[4] = t5;
    MoveStack[Moves].t[5] = t6;
    MoveStack[Moves].Arcs = 3;
    Moves++;

    t1->Suc = t4;
    t4->Pred = t1;
    t3->Suc = t6;
    t6->Pred = t3;
    t5->Suc = t2;
    t2->Pred = t5;
}

/*
 * Directed non-sequential 4-opt move (double bridge): removes the arcs
 * t1->t2, t3->t4, t5->t6, t7->t8 and adds t1->t4, t3->t2, t5->t8,
 * t7->t6. Removing the first two arcs and adding t1->t4, t3->t2 alone
 * would split the tour into the cycles t2 .. t3 and t4 .. t1. The other
 * two arcs join them again: the result is one cycle if and only if
 * t5->t6 and t7->t8 lie on different cycles. The search takes t5->t6
 * from the first and t7->t8 from the second.
 */
void Reconnect4opt(Node *t1, Node *t2, Node *t3, Node *t4,
                   Node *t5, Node *t6, Node *t7, Node *t8)
{
    MoveStack[Moves].t[0] = t1;
    MoveStack[Moves].t[1] = t2;
    MoveStack[Moves].t[2] = t3;
    MoveStack[Moves].t[3] = t4;
    MoveStack[Moves].t[4] = t5;
    MoveStack[Moves].t[5] = t6;
    MoveStack[Moves].t[6] = t7;
    MoveStack[Moves].t[7] = t8;
    MoveStack[Moves].Arcs = 4;
    Moves++;

    t1->Suc = t4;
    t4->Pred = t1;
    t3->Suc = t2;
    t2->Pred = t3;
    t5->Suc = t8;
    t8->Pred = t5;
    t7->Suc = t6;
    t6->Pred = t7;
}

/*
 * Directed sequential d-opt move. CT[i]->CH[i], i = 1..d, are the
 * removed arcs in the order in which the chain of the search cut them
 * (CT[1]->CH[1] is the anchor arc t1->t2). The move adds the arcs
 *     CT[i+1]->CH[i], i = 1..d-1,   and the closing arc CT[1]->CH[d].
 * Whether the result is one cycle depends on the order of the cuts
 * along the tour; the caller tests it (see the chain section of
 * Moves.c). d is at most 5, the capacity of a record.
 */
void ReconnectChain(Node **CT, Node **CH, int d)
{
    int i;

    for (i = 1; i <= d; i++) {
        MoveStack[Moves].t[2 * (i - 1)] = CT[i];
        MoveStack[Moves].t[2 * (i - 1) + 1] = CH[i];
    }
    MoveStack[Moves].Arcs = d;
    Moves++;

    for (i = 1; i < d; i++) {
        CT[i + 1]->Suc = CH[i];
        CH[i]->Pred = CT[i + 1];
    }
    CT[1]->Suc = CH[d];
    CH[d]->Pred = CT[1];
}

/*
 * Renumbers the Rank fields 1..Dimension along the tour, starting at
 * FirstNode. Called whenever a changed tour is kept, so that the rank
 * tests of the search (BETWEEN and the single-cycle tests of the chain)
 * always see the ranks of the current tour. The function is
 * O(Dimension).
 */
void RenumberRanks()
{
    Node *N = FirstNode;
    int i = 0;
    do {
        N->Rank = ++i;
    } while ((N = N->Suc) != FirstNode);
}

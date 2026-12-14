#include "Segment.h"
#include "LKH.h"

/*
 * Reconnect.c -- executing an exchange on the tour, and node ranks.
 *
 * The tour is a doubly linked ring (Suc, Pred) that is never reversed. An
 * exchange removes k arcs and adds k arcs so that the tail of every
 * removed arc gets a new successor and its head a new predecessor; every
 * path between two removed arcs keeps its direction. Each of the three
 * functions Reconnect3opt, Reconnect4opt and ReconnectChain rewrites
 * these 2k pointers, updates SucCost and the tour hash, and pushes one
 * record with the removed arcs on MoveStack, from which RestoreTour can
 * undo the exchange. They do not test whether the result is one tour and
 * do not update the ranks; RankAfterPush, RankAfterPop and RenumberRanks
 * do the latter.
 */

/*
 * Reconnect3opt removes the arcs t1->t2, t3->t4, t5->t6 and adds the
 * arcs t1->t4, t3->t6, t5->t2. With t3 == t2 this moves the single node
 * t2 to the place between t5 and t6.
 */
void Reconnect3opt(Node *t1, Node *t2, Node *t3,
                   Node *t4, Node *t5, Node *t6)
{
    /* The record lists the removed arcs as (tail, head) pairs. */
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
    SET_SUC_COST(t1, t4);
    SET_SUC_COST(t3, t6);
    SET_SUC_COST(t5, t2);
    /* The hash of a tour is the XOR of Rand[tail] * Rand[head] over its
       arcs: take the removed arcs out and put the added arcs in. */
    if (HashingUsed)
        Hash ^= Rand[t1->Id] * Rand[t2->Id] ^ Rand[t3->Id] * Rand[t4->Id]
              ^ Rand[t5->Id] * Rand[t6->Id]
              ^ Rand[t1->Id] * Rand[t4->Id] ^ Rand[t3->Id] * Rand[t6->Id]
              ^ Rand[t5->Id] * Rand[t2->Id];
}

/*
 * Reconnect4opt removes the arcs t1->t2, t3->t4, t5->t6, t7->t8 and adds
 * the arcs t1->t4, t3->t2, t5->t8, t7->t6. Removing the first two arcs
 * and adding the first two splits the tour into the cycles t2..t3 and
 * t4..t1; the other two pairs join them again, provided that t5->t6 lies
 * on the first cycle and t7->t8 on the second.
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
    SET_SUC_COST(t1, t4);
    SET_SUC_COST(t3, t2);
    SET_SUC_COST(t5, t8);
    SET_SUC_COST(t7, t6);
    if (HashingUsed)
        Hash ^= Rand[t1->Id] * Rand[t2->Id] ^ Rand[t3->Id] * Rand[t4->Id]
              ^ Rand[t5->Id] * Rand[t6->Id] ^ Rand[t7->Id] * Rand[t8->Id]
              ^ Rand[t1->Id] * Rand[t4->Id] ^ Rand[t3->Id] * Rand[t2->Id]
              ^ Rand[t5->Id] * Rand[t8->Id] ^ Rand[t7->Id] * Rand[t6->Id];
}

/*
 * ReconnectChain executes a sequential d-exchange. It removes the arcs
 * CT[i]->CH[i], i = 1..d, and adds the arcs CT[i+1]->CH[i], i = 1..d-1,
 * and the closing arc CT[1]->CH[d]. Whether the result is one tour
 * depends on the order of the removed arcs around the tour; the caller
 * tests it (see the single-tour test in Moves.c).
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
        SET_SUC_COST(CT[i + 1], CH[i]);
    }
    CT[1]->Suc = CH[d];
    CH[d]->Pred = CT[1];
    SET_SUC_COST(CT[1], CH[d]);
    if (HashingUsed) {
        for (i = 1; i <= d; i++)          /* removed arcs */
            Hash ^= Rand[CT[i]->Id] * Rand[CH[i]->Id];
        for (i = 1; i < d; i++)           /* added arcs */
            Hash ^= Rand[CT[i + 1]->Id] * Rand[CH[i]->Id];
        Hash ^= Rand[CT[1]->Id] * Rand[CH[d]->Id];     /* closing arc */
    }
}

/*
 * Node.Rank is the position of a node on the ring. The search uses ranks
 * only to compare positions relative to a reference node, so any
 * numbering that increases by one along the ring and wraps from
 * Dimension to 1 at one place is valid.
 *
 * RankedMoves is the number of records MoveStack held when the ranks were
 * last brought up to date; the ranks describe the current ring exactly
 * when RankedMoves == Moves. The value -1 means that they are not valid
 * for any state of the stack.
 */
int RankedMoves = -1;

/*
 * PartialRenumber updates the ranks after the exchange R was executed or
 * undone, given ranks that are valid for the ring before that operation.
 * The tails of the removed arcs of R cut the old ring into d paths, and
 * the operation only rearranges these paths. The longest path keeps its
 * numbers; the nodes of the other paths are renumbered consecutively
 * along the new ring, starting behind the end of the longest path.
 */
static void PartialRenumber(const MoveRecord *R)
{
    int d = R->Arcs, n = Dimension, i, j, best = 0, bestLen = -1, rank, k;
    Node *T[5], *N;             /* a record has at most five arcs */
    int r[5];

    for (i = 0; i < d; i++) {
        T[i] = R->t[2 * i];
        r[i] = T[i]->Rank;
    }
    /* Sort the tails by rank. Path i then ends at T[i] and has
       r[i] - r[i - 1] nodes; path 0 wraps around the end of the
       numbering. */
    for (i = 1; i < d; i++) {
        Node *tn = T[i];
        int rv = r[i];
        for (j = i - 1; j >= 0 && r[j] > rv; j--) {
            r[j + 1] = r[j];
            T[j + 1] = T[j];
        }
        r[j + 1] = rv;
        T[j + 1] = tn;
    }
    for (i = 0; i < d; i++) {
        int len = r[i] - (i ? r[i - 1] : r[d - 1] - n);
        if (len > bestLen) {
            bestLen = len;
            best = i;
        }
    }
    rank = r[best];
    N = T[best]->Suc;
    for (k = n - bestLen; k > 0; k--) {
        if (++rank > n)
            rank = 1;
        N->Rank = rank;
        N = N->Suc;
    }
}

/*
 * RankAfterPush is called after one record has been pushed on MoveStack.
 * If the ranks were valid just before the push, only the paths moved by
 * that exchange are renumbered; otherwise the whole ring is.
 */
void RankAfterPush()
{
    if (RankedMoves == Moves - 1 && Moves > 0) {
        PartialRenumber(&MoveStack[Moves - 1]);
        RankedMoves = Moves;
    } else
        RenumberRanks();
}

/*
 * RankAfterPop is called by RestoreTour right after it has undone the
 * record MoveStack[Moves]. If the ranks were valid with that record
 * applied, they are updated. Otherwise they are left alone, and
 * RankedMoves != Moves shows that they need RenumberRanks before use.
 */
void RankAfterPop()
{
    if (RankedMoves == Moves + 1) {
        PartialRenumber(&MoveStack[Moves]);
        RankedMoves = Moves;
    }
}

/*
 * RenumberRanks renumbers the whole ring: Rank = 1..Dimension, starting at
 * FirstNode.
 */
void RenumberRanks()
{
    Node *N = FirstNode;
    int i = 0;
    do {
        N->Rank = ++i;
    } while ((N = N->Suc) != FirstNode);
    RankedMoves = Moves;
}

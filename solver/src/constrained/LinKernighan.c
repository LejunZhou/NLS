#include "Segment.h"
#include "LKH.h"
#include "Hashing.h"

/*
 * LinKernighan.c -- the descent of the constrained core.
 *
 * LinKernighan improves the current tour until no node offers an
 * accepted move. It returns the cost of the resulting tour and leaves
 * the penalty of that tour in CurrentPenalty. The outline is that of
 * LKH-3's LinKernighan: a queue of active nodes, each of which is tried
 * as the anchor t1 of a move, and a hash table of the local optima that
 * earlier descents ended in.
 *
 * The tour is directed, so an anchor has a single arc to remove, t1->t2
 * with t2 = SUC(t1), and every tour arc is the anchor arc of its tail.
 * SearchMoves searches the moves that remove this arc and stops at the
 * first one that Improvement accepts. Acceptance is lexicographic in
 * (penalty, cost), see Improvement.c. An accepted move is committed by
 * StoreTour, which also makes the nodes of the changed arcs active.
 */

/* Maximum number of steps (ChainStep) in one chain of moves; see the
   chain driver in LinKernighan. */
#define MAX_CHAIN_STEPS 25

/* 1 if no node has a fixed edge and every Pi value is 0. C(a, b) then
   is a plain read of the scaled cost row (SearchCost in LKH.h). Decided
   on the first call of LinKernighan. */
int CostIsPlain = 0;

long long LinKernighan()
{
    long long Cost, Gain;
    int i;
    Node *t1, *t2;
    static int InListsBuilt = 0;

    /* The in-lists are derived from the out-lists once, before the first
       descent. Arcs that AdjustCandidateSet adds to the out-lists after
       a better tour do not enter them. */
    if (!InListsBuilt) {
        BuildInCandidates();
        InListsBuilt = 1;
    }

    {
        /* The Pi values are final when the first descent starts, and
           ReadProblem rejects fixed edges, so one test serves the whole
           run. */
        static int Checked = 0;
        if (!Checked) {
            Node *N = FirstNode;
            Checked = 1;
            CostIsPlain = 1;
            do
                if (N->FixedTo1 || N->FixedTo2 || N->Pi)
                    CostIsPlain = 0;
            while ((N = N->Suc) != FirstNode);
        }
    }
    Cost = 0;
    Reversed = 0;
    Hash = 0;
    FirstActive = LastActive = 0;
    Moves = 0;

    /* Compute the cost and the hash value of the start tour, number the
       nodes along it (Rank), and fill the queue of active nodes. */
    i = 0;
    t1 = FirstNode;
    do {
        t2 = t1->OldSuc = t1->Suc;
        t1->OldPred = t1->Pred;
        t1->Rank = ++i;
        Cost += C(t1, t2) - t1->Pi - t2->Pi;
        if (HashingUsed)
            Hash ^= Rand[t1->Id] * Rand[t2->Id];
        /* Next is the link of the queue of active nodes, and Activate
           takes a nonzero Next for "already in the queue".
           ChooseInitialTour uses the same field for its lists of
           alternatives, so it is cleared here. */
        t1->Next = 0;
        /* A kick restart starts from the best tour of the run with a few
           arcs changed by the kick and by the depot repair that follows
           it (ChooseInitialTour). The best tour is a local optimum of
           this descent, so, as in LKH-3, only the nodes next to a
           changed arc are made active: t1 is left out if both of its
           tour arcs, PRED(t1)->t1 and t1->t2, are arcs of the best
           tour. StoreTour activates the nodes of every accepted move, so
           the search spreads from there as far as it finds improvements.
           The first trial and rebuild restarts activate all nodes. */
        {
            int Act;
            if (KickType == 0 || Trial == 1)
                Act = 1;
            else
                Act = t1->BestSuc != t2 || t1->Pred->BestSuc != t1;
            if (Act)
                Activate(t1);
        }
    } while ((t1 = t1->Suc) != FirstNode);
    Cost /= Precision;

    /* The penalty of the start tour. With CurrentPenalty at its maximum
       Penalty() cannot stop early, so the value is exact. No move is
       pending (Moves == 0), which makes this ring the committed tour:
       Penalty() stores its time-window walk for it, and the route cache
       of the capacity filter is built for it. */
    CurrentPenalty = LLONG_MAX;
    CurrentPenalty = Penalty();
    Penalty_BuildRouteCache(CurrentPenalty);

    /* Take the active nodes one by one as the anchor t1. */
    while ((t1 = RemoveFirstActive())) {
        t2 = SUC(t1);

        if (Fixed(t1, t2))
            continue;

        /* G0 is the gain of removing the anchor arc. SearchMoves returns
           with an accepted move applied (Gain > 0 or PenaltyGain > 0) or
           with the tour unchanged (both 0). */
        Gain = 0;
        long long G0 = C(t1, t2);
        SearchMoves(t1, t2, &G0, &Gain);

        /* Chains of moves, in the manner of Lin and Kernighan, for
           instances on which no constraint is active (the penalty is
           then always 0; a problem of type ATSP with the entry
           VEHICLES : 1 is an example of such an instance in this
           core). Under capacity, time windows or
           pickup and delivery the search uses the single moves of
           SearchMoves only.

           No single move from this anchor improves the tour. The driver
           therefore applies the best move from the anchor even though
           it loses (ChainStep; Delta is the gain of the chain so
           far, which is not positive) and searches again from the new
           tour. The arc t1->SUC(t1) that closed the last step is the
           anchor arc of the next one: G0 = Delta + C(t1, SUC(t1)) is
           the gain of the chain with that arc removed again. The chain
           goes on only while G0 is positive, the partial-sum rule of
           Lin and Kernighan. SearchMoves then looks for a move that
           makes the total gain of the chain positive; if there is one,
           the whole chain is kept, and Gain is its total. Otherwise the
           next losing step is applied. All steps stay on MoveStack, so a
           chain that ends without a positive total is undone by one
           call of RestoreTour.

           KeptMoves is raised while SearchMoves tries to close the
           chain, so that a closing move that Improvement rejects would
           be undone alone, leaving the steps of the chain applied. With
           a penalty of 0 Improvement accepts every move submitted to it
           (only moves with a positive gain are submitted). */
        if (Capacity == 0 && !TimeWindowsUsed &&
            !PickupDeliveryUsed && !(PenaltyGain > 0 || Gain > 0)) {
            long long Delta = 0;
            int Steps = 0;
            BeginChain();
            while (Steps < MAX_CHAIN_STEPS) {
                if (Steps > 0) {
                    t2 = SUC(t1);
                    G0 = Delta + C(t1, t2);   /* reopen the closing arc */
                    if (G0 <= 0)              /* partial-sum rule */
                        break;
                    Gain = 0;
                    KeptMoves = Moves;
                    SearchMoves(t1, t2, &G0, &Gain);
                    KeptMoves = 0;
                    if (PenaltyGain > 0 || Gain > 0)
                        break;                /* the chain is kept */
                }
                if (!ChainStep(t1, t2, &G0, &Delta))
                    break;                    /* no step from here */
                Steps++;
            }
            if (!(PenaltyGain > 0 || Gain > 0) && Moves > 0) {
                RestoreTour();                /* undo the whole chain */
                RenumberRanks();              /* ranks of the old tour */
            }
        }

        if (PenaltyGain > 0 || Gain > 0) {
            /* An improvement has been found. Gain is in the units of
               C(), that is, scaled by Precision. The Pi terms cancel in
               every move, because each node keeps one incoming and one
               outgoing tour arc, so Gain is a multiple of Precision. */
            assert(Gain % Precision == 0);
            Cost -= Gain / Precision;
            /* PenaltyGain is consumed here, so that it cannot count as
               an improvement for the next anchor. */
            CurrentPenalty -= PenaltyGain;
            PenaltyGain = 0;
            StoreTour();
            if (HashingUsed) {
                /* The hash value is recomputed from the tour: moves are
                   committed far less often than they are tried, so no
                   incremental value is kept while moves are tried. */
                Hash = 0;
                Node *N = FirstNode;
                do {
                    Hash ^= Rand[N->Id] * Rand[N->Suc->Id];
                } while ((N = N->Suc) != FirstNode);
                /* If an earlier descent ended in this tour, no node has
                   an accepted move from it: stop, as LKH-3 does. */
                if (HashSearch(HTable, Hash, Cost))
                    goto EndLK;
            }
            /* Make t1 active again */
            Activate(t1);
        }
        /* Otherwise the tour is unchanged and MoveStack is empty. */
    }

    /* Record the local optimum. FindTour empties the table whenever a
       trial finds a better tour; until then a later trial that reaches
       this tour again stops at the test above. */
    if (HashingUsed && !HashSearch(HTable, Hash, Cost))
        HashInsert(HTable, Hash, Cost);
  EndLK:
    NormalizeNodeList();
    Reversed = 0;
    /* The route cache of the capacity filter describes the committed
       tour of this descent only; the next restart changes the tour
       without updating it. */
    CapCacheValid = 0;
    CapTermKnown = -1;

    return Cost;
}

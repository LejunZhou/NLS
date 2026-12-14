#include "Segment.h"
#include "LKH.h"
#include "Hashing.h"

/*
 * LinKernighan.c -- one descent: improve the current tour to a local
 * optimum.
 *
 * The control flow follows LKH-3's LinKernighan. A queue of active
 * nodes drives a sequential phase, in which each node t1 anchors chains
 * of 5-exchange steps that start by removing the arc t1->SUC(t1). When
 * the queue is empty, one pass of non-sequential moves follows; if it
 * improves the tour, the sequential phase runs again. Of the three exits
 * that LKH-3 takes on a tour found in the hash table, this function has
 * one (see LinKernighan below).
 */

/* SucCost[x->Id] is the search cost C(x, SUC(x)) of the tour arc out of
   x. It is allocated at the first descent, filled at the start of every
   descent and kept current by every reconnection and every undo. */
int *SucCost = 0;

/* 1 when C(a, b) is a plain read of the search matrix, which holds when
   no node has a fixed edge or a nonzero Pi. Set at the first descent. */
int CostIsPlain = 0;

/* With rebuild restarts, an anchor on an arc of the best tour is skipped
   from trial RESTRICTED_SEARCH_AFTER + 1 on. */
#define RESTRICTED_SEARCH_AFTER 5

/*
 * LinKernighan improves the tour held in the Suc/Pred ring to a local
 * optimum and returns its cost in the units of the problem file.
 *
 *   repeat
 *       while the active queue is not empty:        (sequential phase)
 *           t1 = pop, t2 = SUC(t1)
 *           for View = HEAD_VIEW, TAIL_VIEW:
 *               chain 5-exchange steps from the anchor arc t1->t2
 *               if a step applies an improving move: commit, which
 *               queues t1 again; otherwise undo the whole chain
 *       record the tour in the hash table
 *       one pass of non-sequential moves; the first improving move is
 *       committed and the tails of the arcs it removed are queued
 *   until the pass finds nothing
 *
 * Only the outgoing tour arc of t1 is tried as first removed arc. Every
 * arc has exactly one tail, so the loop over all t1 covers every arc.
 * LKH-3 tries both tour neighbors of t1, which on a transformed
 * asymmetric instance reaches each arc from both of its end nodes; the
 * two views are the counterpart of that.
 *
 * The descent ends at once when a move committed in the sequential phase
 * leads to a tour whose (hash, cost) pair is already in the hash table.
 * LKH-3 has two more exits of this kind, which this function does not
 * have: the descent does not end when the tour at the end of the
 * sequential phase is already in the table (it is only not entered
 * again), nor when a non-sequential move leads to a tour in the table.
 *
 * Invariants: Hash and SucCost always describe the tour in the ring,
 * and so do the ranks whenever a move function is called. The move stack
 * holds the steps of the current chain and is empty between chains.
 */
long long LinKernighan()
{
    long long Cost, Gain;
    int i, View, PassImproved;
    Node *t1, *t2, *Stop;
    static int InListsBuilt = 0;
    static Node *PassStart = 0;

    /* The in-lists are built once per run, before the first descent. */
    if (!InListsBuilt) {
        BuildInCandidates();
        InListsBuilt = 1;
    }

    {
        /* Decide once whether C(a, b) is a plain read of the search
           matrix. Potentials read from a PI_FILE are part of the matrix
           and do not prevent it. */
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
    Hash = 0;
    FirstActive = LastActive = 0;
    Moves = 0;

    if (!SucCost) {
        Node *N;
        Candidate *E;
        SucCost = (int *) malloc((Dimension + 1) * sizeof(int));
        if (!SucCost)
            eprintf("LinKernighan: out of memory");
        /* Overwrite the Cost of every candidate list entry with the
           search cost of its arc: N->To for an out-list entry, To->N for
           an in-list entry. The move tree reads the cost of an added arc
           from the entry; PrepareKicking reads the same field. */
        N = FirstNode;
        do {
            for (E = N->CandidateSet; E && E->To; E++)
                E->Cost = C(N, E->To);
            for (E = N->InCandidateSet; E && E->To; E++)
                E->Cost = C(E->To, N);
        } while ((N = N->Suc) != FirstNode);
    }
    /* The lists change only between descents, so the per-node minima of
       their entry costs are recomputed here. */
    RefreshListMinima();
    /* Walk the ring once: number the nodes (Rank), fill SucCost, add up
       the tour cost and the tour hash, queue every node. */
    i = 0;
    t1 = FirstNode;
    do {
        t2 = t1->Suc;
        t1->Rank = ++i;
        SucCost[t1->Id] = C(t1, t2);
        /* A search cost includes the potentials PiOut of its tail and
           PiIn of its head when a PI_FILE was read, and Pi when set. In
           a tour every node is a tail once and a head once, so
           subtracting them arc by arc leaves the file cost times
           Precision. */
        Cost += C(t1, t2) - t1->PiOut - t2->PiIn - t1->Pi - t2->Pi;
        if (HashingUsed)
            Hash ^= Rand[t1->Id] * Rand[t2->Id];
        /* ChooseInitialTour uses Next for its list of alternatives, and
           Activate takes a node with Next != 0 as already queued. */
        t1->Next = 0;
        Activate(t1);
    } while ((t1 = t1->Suc) != FirstNode);
    RankedMoves = Moves;        /* the ranks are valid for this tour */
    Cost /= Precision;
    /* For every node, the cheapest candidate arc that is not its current
       tour arc (the look-ahead bound of the move tree). */
    t1 = FirstNode;
    do
        RefreshLookahead(t1);
    while ((t1 = t1->Suc) != FirstNode);

    /* Alternate between the sequential phase and one non-sequential pass
       until the pass finds nothing. */
    do {
        /* Sequential phase */
        while ((t1 = RemoveFirstActive())) {
            /* The anchor arc is the outgoing tour arc of t1. */
            t2 = SUC(t1);

            /* Restricted search, as in LKH-3 (its Near test), applied to
               the directed arc: with rebuild restarts, from trial
               RESTRICTED_SEARCH_AFTER + 1 on, an arc of the best tour is
               not removed first. t1 is tried again only if a committed
               move queues it. */
            if (KickType == 0 && Trial > RESTRICTED_SEARCH_AFTER &&
                t1->BestSuc == t2)
                continue;

            /* Two views of the anchor arc, each with its own chain. The
               head view grows the exchange at the head t2 (added arcs
               come from in-lists), the tail view at the tail t1 (added
               arcs come from out-lists). The chain goes on as long as
               BestDirected5OptMove returns CHAIN_STEP: it has then
               applied the best non-improving 5-exchange, ChainAnchor is
               the tail of the closing arc of that exchange, and Delta is
               the gain of the chain so far. The next step removes the
               closing arc again, so it starts from G0 = Delta + cost of
               that arc. This is the gain of the exchange before its
               closing arc, which is positive for every exchange that
               the function applies. LKH-3 continues a chain in the same
               way with BestSubsequentMove. A chain that does not end
               with IMPROVING_STEP is undone as a whole. A chain has at
               most Dimension steps, which is what the move stack is
               sized for. */
            for (View = HEAD_VIEW; View <= TAIL_VIEW; View++) {
                Node *ChainAnchor = t1;
                long long G0 = C(t1, t2), Delta = 0;
                int Steps = 0, Status = NO_STEP;
                Gain = 0;
                BeginChain();
                while (Steps < Dimension) {
                    Status = BestDirected5OptMove(&ChainAnchor, View,
                                                  &G0, &Gain, &Delta);
                    if (Status != CHAIN_STEP)
                        break;
                    Steps++;
                    G0 = Delta + C(ChainAnchor, SUC(ChainAnchor));
                }
                if (Status == IMPROVING_STEP)
                    break;
                if (Moves > 0) {
                    RestoreTour();
                    /* Renumber the tour if the undo could not restore
                       the ranks. */
                    if (RankedMoves != Moves)
                        RenumberRanks();
                }
                Gain = 0;
            }

            if (Gain > 0) {
                /* Commit. Gain is in search units (file cost times
                   Precision; the potentials cancel over a complete
                   exchange) and Cost in file units, so the division is
                   exact. StoreTour queues the tails of the removed arcs;
                   t1 is one of them. */
                assert(Gain % Precision == 0);
                Cost -= Gain / Precision;
                StoreTour();
                /* The reconnections keep Hash current. A tour that is in
                   the table was the end of an earlier sequential phase,
                   or is the best tour: stop, as LKH-3 does. */
                if (HashingUsed && HashSearch(HTable, Hash, Cost))
                    return Cost;
            }
            /* Otherwise the chain was undone and the move stack is
               empty. */
        }

        /* The tour is a local optimum of the sequential moves: record
           it. The table lives across trials; FindTour empties it when it
           finds a new best tour. */
        if (HashingUsed && !HashSearch(HTable, Hash, Cost))
            HashInsert(HTable, Hash, Cost);

        /* One pass of non-sequential moves, the counterpart of the call
           of Gain23 in LKH-3's LinKernighan. Each tour arc t1->t2 is
           offered once to NonSequentialMove, starting at the node where the
           last successful pass stopped (PassStart is kept across
           descents, like the static start node of Gain23). The first
           improving move is committed and ends the pass; StoreTour
           queues the tails of the arcs it removed, and the sequential
           phase runs again. */
        PassImproved = 0;
        if (!PassStart)
            PassStart = FirstNode;
        t1 = Stop = PassStart;
        do {
            long long G0;
            t2 = SUC(t1);
            G0 = C(t1, t2);
            NonSequentialMove(t1, t2, &G0, &Gain);
            if (Gain > 0) {
                assert(Gain % Precision == 0);
                Cost -= Gain / Precision;
                StoreTour();
                PassImproved = 1;
                PassStart = t1;
                break;
            }
        } while ((t1 = SUC(t1)) != Stop);
    } while (PassImproved);

    return Cost;
}

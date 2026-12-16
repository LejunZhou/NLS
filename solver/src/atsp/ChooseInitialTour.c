#include "LKH.h"

/*
 * ChooseInitialTour.c -- the start tour of a trial.
 *
 * ChooseInitialTour follows the function of the same name in LKH. With
 * the rebuild restart (the default), every trial constructs a new tour
 * by a random walk on the out-lists that is biased toward the arcs of
 * the best tour. With the kick restart, the trials after the first
 * perturb the best tour instead.
 */

/* Largest Alpha of a best-tour arc that the walk follows (rule B in
   ChooseInitialTour), unless REBUILD_RANK_LARGE or REBUILD_RANK_LATE
   applies. */
#define REBUILD_RANK 0
/* Up to trial REBUILD_LATE_TRIAL, on instances with at least
   REBUILD_LATE_MIN_N nodes whose out-lists come from the heatmap alone,
   the walk follows best-tour arcs up to this heatmap rank. With rank 0
   the walk keeps an arc of the best tour only where it is the first
   choice of the heatmap, about half of the arcs with the released ATSP
   model, and rebuilds the rest; on large instances such a trial costs
   much and helps little. With rank 1 about three quarters of the arcs
   are kept. Measured with the released model: better and faster at
   n = 750 and 1000 (10 to 1000 trials); at n = 500 better at 10 trials
   and about even at 100 and 1000 trials; at n = 300 about even; worse at
   n = 100 to 238. Below REBUILD_LATE_MIN_N rank 0 stays. */
#define REBUILD_RANK_LARGE 1
/* Last trial in which the walk follows best-tour arcs up to Alpha
   REBUILD_RANK (REBUILD_RANK_LARGE on large instances). */
#define REBUILD_LATE_TRIAL 100
/* After trial REBUILD_LATE_TRIAL, on instances with at least
   REBUILD_LATE_MIN_N nodes whose out-lists come from the heatmap alone,
   the walk follows best-tour arcs up to this heatmap rank. With rank 4
   about 97% of the arcs of the best tour are kept (rank 7: 99.7%), so at
   n = 1000 each late trial rebuilds about 25 to 30 arcs instead of
   about 3. Measured with the released model at n = 500 to 1000 against
   rank 7: better at every budget from 200 trials on, about 3.4 times the
   cost per late trial, and still better at equal time (about even at
   n = 500). Out-lists of 5 or more entries hold all of these ranks, so
   the rule is the same for any such HEATMAP_CANDIDATES. The rule depends
   on the number of the trial only, so a run with fewer trials is the
   beginning of a run with more trials. */
#define REBUILD_RANK_LATE 4
/* Smallest number of nodes for which REBUILD_RANK_LARGE and
   REBUILD_RANK_LATE apply. */
#define REBUILD_LATE_MIN_N 500

/*
 * ChooseInitialTour builds the start tour of the current trial in the
 * Suc/Pred ring.
 *
 * Kick restart (KICK_TYPE > 0), trials after the first: the best tour is
 * put back into the ring and perturbed by a random K-swap kick
 * (KSwapKick).
 *
 * Rebuild restart (KICK_TYPE = 0, the default), and the first trial in
 * any case: a new tour is constructed by a walk, as in LKH. The walk
 * starts at FirstNode. As long as not all nodes have been chosen, the
 * node NextN that follows the current node N is chosen among the nodes
 * not chosen so far, by the first of these rules that offers a node:
 *
 *   (A) (N,NextN) is a fixed edge. No reader of this core creates a
 *       fixed edge, so this rule never applies; it is kept, like the
 *       other tests on fixed edges, as it stands in the walk of LKH.
 *   (B) From the second trial on: N->NextN is an arc of the out-list of
 *       N with Alpha <= AlphaMax, and it is an arc of the best tour or
 *       of the previous best tour.
 *   (C) N->NextN is an arc of the out-list of N.
 *   (D) NextN is the next node in the current order of the ring.
 *
 * When a rule offers more than one node, one of them is chosen at
 * random.
 *
 * Rule (B) biases the new tour toward the best tour. In an out-list
 * built from the heatmap, Alpha is the rank of the entry, 0 for the arc
 * with the best score. With AlphaMax = 0 the walk therefore keeps an
 * arc of the best tour only where that arc is the first choice of the
 * heatmap, and the tour is rebuilt at random elsewhere. LKH tests
 * whether the edge is in the best tour in either direction; here the
 * arc must be in the tour in the direction of the walk
 * (N->BestSuc == NextN), because the opposite arc is a different arc of
 * an asymmetric problem.
 *
 * An INITIAL_TOUR_FILE replaces the walk of the first trial.
 */
void ChooseInitialTour()
{
    Node *N, *NextN, *FirstAlternative, *Last;
    Candidate *NN;
    int Alternatives, Count, i;
    /* Largest Alpha that rule (B) accepts in this trial. On instances
       with at least REBUILD_LATE_MIN_N nodes it is REBUILD_RANK_LARGE up
       to trial REBUILD_LATE_TRIAL and REBUILD_RANK_LATE after it. This
       requires that the out-lists come from the heatmap alone, because
       only then Alpha is a rank; the lists of a JV_CANDIDATE_FILE or of
       the ascent hold alpha-values. */
    int AlphaMax =
        Dimension >= REBUILD_LATE_MIN_N && !LKH3CandidateFileName &&
        HeatmapFileName && HeatmapCandidatesOnly ?
        (Trial > REBUILD_LATE_TRIAL ? REBUILD_RANK_LATE : REBUILD_RANK_LARGE) :
        REBUILD_RANK;

    if (KickType > 0 && Trial > 1) {
        /* Kick restart: put the best tour into the ring and perturb
           it. */
        for (Last = FirstNode; (N = Last->BestSuc) != FirstNode; Last = N)
            Follow(N, Last);
        KSwapKick(KickType);
        return;
    }

    /* An INITIAL_TOUR_FILE gives the start tour of the first trial. With
       MAX_TRIALS = 0 that tour is also the result of the run, and its
       cost is computed here. */
    if (Trial == 1 && FirstNode->InitialSuc) {
        Last = FirstNode;
        while ((N = Last->InitialSuc) != FirstNode) {
            Follow(N, Last);
            Last = N;
        }
        if (MaxTrials == 0) {
            long long Cost = 0;
            N = FirstNode;
            do {
                Cost += C(N, N->Suc) - N->PiOut - N->Suc->PiIn
                        - N->Pi - N->Suc->Pi;
            }
            while ((N = N->Suc) != FirstNode);
            Cost /= Precision;
            if (Cost < BetterCost) {
                BetterCost = Cost;
                RecordBetterTour();
            }
        }
        return;
    }

Start:
    /* Mark all nodes as "not chosen" by setting their V field to zero */
    N = FirstNode;
    do
        N->V = 0;
    while ((N = N->Suc) != FirstNode);
    Count = 0;

    /* Choose FirstNode without two incident fixed or common candidate
       edges */
    do {
        if (FixedCandidates(N) < 2)
            break;
    }
    while ((N = N->Suc) != FirstNode);

    /* Move nodes with two incident fixed or common candidate edges in
       front of FirstNode */
    for (Last = FirstNode->Pred; N != Last; N = NextN) {
        NextN = N->Suc;
        if (FixedCandidates(N) == 2)
            Follow(N, Last);
    }
    /* Mark FirstNode as chosen */
    FirstNode->V = 1;
    N = FirstNode;

    /* Loop as long as not all nodes have been chosen */
    while (N->Suc != FirstNode) {
        FirstAlternative = 0;
        Alternatives = 0;
        Count++;

        /* Case A */
        for (NN = N->CandidateSet; NN && (NextN = NN->To); NN++) {
            if (!NextN->V && Fixed(N, NextN)) {
                Alternatives++;
                NextN->Next = FirstAlternative;
                FirstAlternative = NextN;
            }
        }
        if (Alternatives == 0 && Trial > 1) {
            /* Case B: a candidate arc N->NextN that the best tour or the
               previous best tour contains in this direction */
            for (NN = N->CandidateSet; NN && (NextN = NN->To); NN++) {
                if (!NextN->V && FixedCandidates(NextN) < 2 &&
                    NN->Alpha <= AlphaMax &&
                    (N->BestSuc == NextN || N->NextBestSuc == NextN)) {
                    Alternatives++;
                    NextN->Next = FirstAlternative;
                    FirstAlternative = NextN;
                }
            }
        }
        if (Alternatives == 0) {
            /* Case C */
            for (NN = N->CandidateSet; NN && (NextN = NN->To); NN++) {
                if (!NextN->V && FixedCandidates(NextN) < 2) {
                    Alternatives++;
                    NextN->Next = FirstAlternative;
                    FirstAlternative = NextN;
                }
            }
        }
        if (Alternatives == 0) {
            /* Case D (actually not really a random choice) */
            NextN = N->Suc;
            while ((FixedCandidates(NextN) == 2 ||
                    Forbidden(N, NextN)) && NextN->Suc != FirstNode)
                NextN = NextN->Suc;
            if (FixedCandidates(NextN) == 2 || Forbidden(N, NextN)) {
                FirstNode = N;
                goto Start;
            }
        } else {
            NextN = FirstAlternative;
            if (Alternatives > 1) {
                /* Select NextN at random among the alternatives */
                i = Random() % Alternatives;
                while (i--)
                    NextN = NextN->Next;
            }
        }
        /* Include NextN as the successor of N */
        Follow(NextN, N);
        N = NextN;
        N->V = 1;
    }
    if (Forbidden(N, N->Suc)) {
        FirstNode = N;
        goto Start;
    }
    /* With MAX_TRIALS = 0 the walk is the result of the run, and its cost
       is computed here, without the potentials of a PI_FILE. */
    if (MaxTrials == 0) {
        long long Cost = 0;
        N = FirstNode;
        do
            Cost += C(N, N->Suc) - N->PiOut - N->Suc->PiIn
                    - N->Pi - N->Suc->Pi;
        while ((N = N->Suc) != FirstNode);
        Cost /= Precision;
        if (Cost < BetterCost) {
            BetterCost = Cost;
            RecordBetterTour();
        }
    }
}

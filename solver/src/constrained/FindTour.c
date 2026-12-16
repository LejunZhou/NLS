#include "LKH.h"

/*
 * After the candidate set has been created the FindTour function is
 * called once: there is one run.
 *
 * FindTour performs a number of trials, where in each trial it attempts
 * to improve a chosen initial tour (ChooseInitialTour) using the
 * Lin-Kernighan search of this core (LinKernighan). The result of a
 * trial is better than the best tour of the run if its penalty is
 * lower, or if the penalty is equal and its cost is lower.
 *
 * Each time a better tour is found, the tour is recorded
 * (RecordBetterTour), the out-lists are extended and reordered by the
 * AdjustCandidateSet function (except under pickup and delivery without
 * time windows and capacity), and the hash table of local optima is
 * emptied and given the new tour. The out-lists are not restored when
 * FindTour returns.
 *
 * From the second trial on, the local optimum of a trial is first merged
 * with the best tour (MergeWithBestTourIPT, as in the ATSP core). The
 * merge compares costs only, so the merged tour is kept only if its
 * penalty is not larger than that of the local optimum; then it is
 * lexicographically better. A merged tour that becomes the best tour has
 * not been descended itself, as in LKH-3, which also merges every trial;
 * the partial activation after a kick (LinKernighan) and the hash-table
 * stop treat it as a local optimum all the same.
 *
 * With MAX_TRIALS = 0 no trial is made: the start tour that
 * ChooseInitialTour builds is the result. FindTour returns the cost of
 * the best tour and leaves its penalty in CurrentPenalty; the tour is
 * in the Suc/Pred ring and in the BestSuc fields.
 */

long long FindTour()
{

    long long Cost;
    Node *t;
    int i;
    double EntryTime = GetTime();

    t = FirstNode;
    do
        t->OldPred = t->OldSuc = t->NextBestSuc = t->BestSuc = 0;
    while ((t = t->Suc) != FirstNode);
    BetterCost = LLONG_MAX;
    BetterPenalty = CurrentPenalty = LLONG_MAX;
    if (MaxTrials > 0) {
        if (HashingUsed)
            HashInitialize(HTable);
    } else {
        Trial = 1;
        ChooseInitialTour();
        CurrentPenalty = LLONG_MAX;
        CurrentPenalty = BetterPenalty = Penalty();
    }
    PrepareKicking();
    for (Trial = 1; Trial <= MaxTrials; Trial++) {
        if (Trial > 1 && GetTime() - StartTime >= TimeLimit) {
            if (TraceLevel >= 1)
                printff("*** Time limit exceeded ***\n");
            break;
        }
        /* Choose FirstNode at random */
        if (Dimension == DimensionSaved)
            FirstNode = &NodeSet[1 + Random() % Dimension];
        else
            for (i = Random() % Dimension; i > 0; i--)
                FirstNode = FirstNode->Suc;
        ChooseInitialTour();
        Cost = LinKernighan();
        if (Trial > 1 && FirstNode->BestSuc && BetterCost < LLONG_MAX) {
            /* The merge replaces the ring only by a cheaper tour; its
               penalty is computed here (no move is pending, so Penalty()
               walks the whole ring) and the old ring is put back if it
               is larger. The time-window cache then describes the merged
               ring; the next LinKernighan rebuilds it before any use. */
            static Node **SavedSuc = 0;
            long long OldPenalty = CurrentPenalty, MergedCost;
            int k;
            if (!SavedSuc &&
                !(SavedSuc = (Node **) malloc((Dimension + 1) *
                                              sizeof(Node *))))
                eprintf("FindTour: out of memory");
            for (k = 1; k <= Dimension; k++)
                SavedSuc[k] = NodeSet[k].Suc;
            MergedCost = MergeWithBestTourIPT(Cost);
            if (MergedCost < Cost) {
                long long MergedPenalty;
                CurrentPenalty = LLONG_MAX;
                MergedPenalty = Penalty();
                if (MergedPenalty <= OldPenalty) {
                    Cost = MergedCost;
                    CurrentPenalty = MergedPenalty;
                } else {
                    for (k = 1; k <= Dimension; k++) {
                        NodeSet[k].Suc = SavedSuc[k];
                        SavedSuc[k]->Pred = &NodeSet[k];
                    }
                    if (HashingUsed) {
                        Node *N = FirstNode;
                        Hash = 0;
                        do
                            Hash ^= Rand[N->Id] * Rand[N->Suc->Id];
                        while ((N = N->Suc) != FirstNode);
                    }
                    CurrentPenalty = OldPenalty;
                }
            }
        }
        if (CurrentPenalty < BetterPenalty ||
            (CurrentPenalty == BetterPenalty && Cost < BetterCost)) {
            if (TraceLevel >= 1) {
                printff("* %d: ", Trial);
                StatusReport(Cost, EntryTime, "");
            }
            BetterCost = Cost;
            BetterPenalty = CurrentPenalty;
            RecordBetterTour();
            /* Under pickup and delivery without time windows and
               capacity (PDTSP) the lists stay as the heatmap made them:
               on PDTSP the adjustment (new tour arcs and their reverses
               appended, arcs of both best tours moved to the front)
               cost quality. */
            if (!PickupDeliveryUsed || TimeWindowsUsed || Capacity > 0)
                AdjustCandidateSet();
            PrepareKicking();
            if (HashingUsed) {
                HashInitialize(HTable);
                HashInsert(HTable, Hash, Cost);
            }
        } else if (TraceLevel >= 2) {
            printff("  %d: ", Trial);
            StatusReport(Cost, EntryTime, "");
        }
    }
    t = FirstNode;
    if (Norm == 0 || MaxTrials == 0 || !t->BestSuc) {
        do
            t = t->BestSuc = t->Suc;
        while (t != FirstNode);
    }
    do
        (t->Suc = t->BestSuc)->Pred = t;
    while ((t = t->BestSuc) != FirstNode);
    if (HashingUsed) {
        Hash = 0;
        do
            Hash ^= Rand[t->Id] * Rand[t->Suc->Id];
        while ((t = t->BestSuc) != FirstNode);
    }
    if (Trial > MaxTrials)
        Trial = MaxTrials;
    CurrentPenalty = BetterPenalty;
    return BetterCost;
}

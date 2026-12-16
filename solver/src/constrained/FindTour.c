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
 * with the best tour (MergeKeepingPenalty, which uses
 * ../base/MergeWithBestTourIPT.c, as the ATSP core does). The merge
 * compares costs only, so the merged tour is kept only if its penalty
 * is not larger than that of the local optimum; then it is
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

/*
 * MergeKeepingPenalty merges the local optimum in the ring (cost Cost,
 * penalty CurrentPenalty) with the best tour and returns the cost of the
 * tour that is then in the ring. MergeWithBestTourIPT replaces the ring
 * only by a cheaper tour and compares costs only, so the penalty of the
 * merged tour is computed here: with CurrentPenalty = LLONG_MAX and no
 * move pending, Penalty() walks the whole ring. If that penalty is
 * larger, the old ring and its hash value are put back; the caches of
 * Penalty() then still describe the merged tour, and LinKernighan
 * rebuilds them before it reads them.
 */
static long long MergeKeepingPenalty(long long Cost)
{
    static Node **SavedSuc = 0;
    long long OldPenalty = CurrentPenalty, MergedCost, MergedPenalty;
    unsigned OldHash = Hash;
    int k;

    if (!SavedSuc &&
        !(SavedSuc = (Node **) malloc((Dimension + 1) * sizeof(Node *))))
        eprintf("FindTour: out of memory");
    for (k = 1; k <= Dimension; k++)
        SavedSuc[k] = NodeSet[k].Suc;
    MergedCost = MergeWithBestTourIPT(Cost);
    if (MergedCost >= Cost)
        return Cost;            /* the ring is unchanged */
    CurrentPenalty = LLONG_MAX;
    MergedPenalty = Penalty();
    if (MergedPenalty <= OldPenalty) {
        CurrentPenalty = MergedPenalty;
        return MergedCost;
    }
    for (k = 1; k <= Dimension; k++) {
        NodeSet[k].Suc = SavedSuc[k];
        SavedSuc[k]->Pred = &NodeSet[k];
    }
    Hash = OldHash;
    CurrentPenalty = OldPenalty;
    return Cost;
}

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
        if (Trial > 1 && FirstNode->BestSuc && BetterCost < LLONG_MAX)
            Cost = MergeKeepingPenalty(Cost);
        if (CurrentPenalty < BetterPenalty ||
            (CurrentPenalty == BetterPenalty && Cost < BetterCost)) {
            if (TraceLevel >= 1) {
                printff("* %d: ", Trial);
                StatusReport(Cost, EntryTime, "");
            }
            BetterCost = Cost;
            BetterPenalty = CurrentPenalty;
            RecordBetterTour();
            /* Under PickupDeliveryOnly() the out-lists stay as
               CreateCandidateSet made them; for that class the
               adjustment (new tour arcs and their reverses appended,
               arcs of both best tours moved to the front) was found to
               make the tours worse. */
            if (!PickupDeliveryOnly())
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

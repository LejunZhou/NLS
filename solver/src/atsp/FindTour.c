#include "LKH.h"

/*
 * FindTour.c -- one run: the trial loop and the per-trial tour merge.
 *
 * FindTour is the trial loop of LKH: every trial builds a start tour,
 * improves it to a local optimum and keeps it if it is the best so far.
 * As in LKH-3, each local optimum is first merged with the best tour;
 * MergeWithBestTourIPT (../base/MergeWithBestTourIPT.c) is that merge for
 * directed tours.
 */

/*
 * FindTour performs one run of MaxTrials trials and returns the cost of
 * the best tour found. On return that tour is in the Suc/Pred ring and
 * in the BestSuc fields.
 *
 * Each trial picks a random FirstNode, builds a start tour
 * (ChooseInitialTour), improves it to a local optimum (LinKernighan)
 * and, from the second trial on, merges the result with the best tour
 * (MergeWithBestTourIPT). When the result is better than the best tour,
 * it is recorded (RecordBetterTour), the candidate lists are adjusted
 * (AdjustCandidateSet), and the hash table of visited tours is emptied
 * and given the new best tour as its first entry.
 *
 * MaxTrials is only a loop bound. Unless the time limit ends the run, the
 * first T trials of a longer run are the run with MAX_TRIALS = T.
 *
 * With MAX_TRIALS = 0 no trial is made: the start tour that
 * ChooseInitialTour builds is the result.
 */
long long FindTour()
{
    long long Cost;
    Node *t;
    double EntryTime = GetTime();

    t = FirstNode;
    do
        t->NextBestSuc = t->BestSuc = 0;
    while ((t = t->Suc) != FirstNode);
    BetterCost = LLONG_MAX;
    /* The files of ../base report a penalty next to every cost. The
       problems of this core have no constraint that a tour could
       violate, so the penalty is 0. */
    CurrentPenalty = 0;
    if (MaxTrials > 0) {
        if (HashingUsed)
            HashInitialize(HTable);
    } else {
        Trial = 1;
        ChooseInitialTour();
    }
    PrepareKicking();
    for (Trial = 1; Trial <= MaxTrials; Trial++) {
        if (Trial > 1 && GetTime() - StartTime >= TimeLimit) {
            if (TraceLevel >= 1)
                printff("*** Time limit exceeded ***\n");
            break;
        }
        /* Choose FirstNode at random */
        FirstNode = &NodeSet[1 + Random() % Dimension];
        ChooseInitialTour();
        Cost = LinKernighan();
        /* Merge the local optimum with the best tour. */
        if (Trial > 1 && FirstNode->BestSuc && BetterCost < LLONG_MAX)
            Cost = MergeWithBestTourIPT(Cost);
        if (Cost < BetterCost) {
            if (TraceLevel >= 1) {
                printff("* %d: ", Trial);
                StatusReport(Cost, EntryTime, "");
            }
            BetterCost = Cost;
            RecordBetterTour();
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
    return BetterCost;
}

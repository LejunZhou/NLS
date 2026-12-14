#include "LKH.h"
#include "ReadHeatmap.h"

/*
 * The CreateCandidateSet function determines for each node its out-list,
 * the set of its candidate arcs.
 *
 * With a JV_CANDIDATE_FILE both candidate lists are read from that file
 * (ReadLKH3Candidates). Otherwise, with a heatmap and
 * HEATMAP_CANDIDATES_ONLY = 1, the out-lists are taken from the heatmap
 * (GenerateHeatmapCandidates). In both cases no ascent is made.
 *
 * In all other cases the function works as in LKH. The Ascent function
 * is called to determine the Pi-values by subgradient optimization, and
 * the value reported as lower bound is computed from a minimum 1-tree.
 * The function GenerateCandidates is called to compute the Alpha-values
 * and to associate to each node a set of incident candidate edges. The
 * Pi-values are never read from a file: a PI_FILE does not replace the
 * ascent, and its potentials are already part of the search costs (see
 * ReadProblem).
 *
 * The CreateCandidateSet function itself is called from main
 * (../base/LKHmain.c).
 */

void CreateCandidateSet()
{
    /* A candidate file of LKH-3 (JV_CANDIDATE_FILE) takes precedence
       over a heatmap. Like the heatmap branch below, it replaces the
       ascent and the alpha-values. */
    if (LKH3CandidateFileName) {
        ReadLKH3Candidates();
        return;
    }
    if (HeatmapFileName && HeatmapCandidatesOnly) {
        GenerateHeatmapCandidates(HeatmapCandidates, HeatmapSymmetric);
        return;
    }

    long long Cost, MaxAlpha;
    Node *Na;
    int i;
    double EntryTime = GetTime();

    Norm = 9999;
    if (C == C_EXPLICIT) {
        Na = FirstNode;
        do {
            for (i = 1; i < Na->Id; i++)
                Na->C[i] *= Precision;
        }
        while ((Na = Na->Suc) != FirstNode);
    }
    if (TraceLevel >= 2)
        printff("Creating candidates ...\n");
    Na = FirstNode;
    do
        Na->Pi = 0;
    while ((Na = Na->Suc) != FirstNode);
    Cost = Ascent();
    if (MaxCandidates > 0) {
        if (TraceLevel >= 2)
            printff("Computing lower bound ... ");
        Cost = Minimum1TreeCost(0);
        if (TraceLevel >= 2)
            printff("done\n");
    } else {
        if (TraceLevel >= 2)
            printff("Computing lower bound ... ");
        Cost = Minimum1TreeCost(1);
        if (TraceLevel >= 2)
            printff("done\n");
    }
    LowerBound = (double) Cost / Precision;
    if (TraceLevel >= 1) {
        printff("Lower bound = %0.1f", LowerBound);
        printff(", Ascent time = %0.2f sec.",
                fabs(GetTime() - EntryTime));
        printff("\n");
    }
    MaxAlpha = (long long) fabs(Excess * Cost);
    GenerateCandidates(MaxCandidates, MaxAlpha, CandidateSetSymmetric);

    if (MaxTrials > 0) {
        Na = FirstNode;
        do {
            if (!Na->CandidateSet || !Na->CandidateSet[0].To) {
                if (MaxCandidates == 0)
                    eprintf
                        ("MAX_CANDIDATES = 0: Node %d has no candidates",
                         Na->Id);
                else
                    eprintf("Node %d has no candidates", Na->Id);
            }
        }
        while ((Na = Na->Suc) != FirstNode);
    }
    if (C == C_EXPLICIT) {
        Na = FirstNode;
        do
            for (i = 1; i < Na->Id; i++)
                Na->C[i] += Na->Pi + NodeSet[i].Pi;
        while ((Na = Na->Suc) != FirstNode);
    }
    if (TraceLevel >= 1) {
        CandidateReport();
        printff("Preprocessing time = %0.2f sec.\n",
                fabs(GetTime() - EntryTime));
    }
}

#include "LKH.h"
#include "ReadHeatmap.h"

/*
 * This file contains the main function of the program.
 *
 * The file is compiled once for each search core, with main renamed to
 * the entry point of the core (see the Makefile); nls.c calls one of the
 * two entry points.
 */

/*
 * ProblemLabel returns the label of the result line: the name of the
 * problem file without its directory and without its extension. The
 * slash and the backslash both count as directory separators. The name
 * is shortened in place.
 */
static char *ProblemLabel(void)
{
    char *Label = ProblemFileName, *p;

    for (p = ProblemFileName; *p; p++)
        if (*p == '/' || *p == '\\')
            Label = p + 1;
    if ((p = strrchr(Label, '.')) && p != Label)
        *p = '\0';
    return Label;
}

int main(int argc, char *argv[])
{
    long long Cost;
    double Time, LastTime;

    /* Read the specification of the problem */
    if (argc >= 2)
        ParameterFileName = argv[1];
    ReadParameters();
    StartTime = LastTime = GetTime();
    MaxMatrixDimension = 20000;
    ReadProblem();
    if (HeatmapFileName)
        ReadHeatmap();
    AllocateStructures();
    CreateCandidateSet();
    InitializeStatistics();

    /* LKH stops here if the ascent ended in a 1-tree that is a tour;
       here the search runs in every case. */
    BestCost = LLONG_MAX;
    BestPenalty = CurrentPenalty = LLONG_MAX;

    /* Find a specified number (Runs) of local optima */

    for (Run = 1; Run <= Runs; Run++) {
        LastTime = GetTime();
        if (Run > 1 && LastTime - StartTime >= TimeLimit) {
            if (TraceLevel >= 1)
                printff("*** Time limit exceeded ***\n");
            break;
        }
        Cost = FindTour();    /* using the Lin-Kernighan heuristic */
        CurrentPenalty = PenaltyMultiplier * CurrentPenalty + Cost;
        if (CurrentPenalty < BestPenalty ||
            (CurrentPenalty == BestPenalty && Cost < BestCost)) {
            BestPenalty = CurrentPenalty;
            BestCost = Cost;
            RecordBetterTour();
            RecordBestTour();
        }
        Time = fabs(GetTime() - LastTime);
        UpdateStatistics(Cost, Time);
        if (TraceLevel >= 1 && Cost != LLONG_MAX) {
            printff("Run %d: ", Run);
            StatusReport(Cost, LastTime, "");
            printff("\n");
        }
        SRandom(++Seed);
    }
    CurrentPenalty = BestPenalty;
    WriteTour(TourFileName, BestTour, BestCost);
    if (TraceLevel >= 1)
        PrintStatistics();
    printff("%s: Cost = %lld_%lld, Runs = %d, Time = %0.2f sec.\n",
            ProblemLabel(), BestPenalty, BestCost, Run - 1,
            fabs(GetTime() - StartTime));
    return TourFileError ? EXIT_FAILURE : EXIT_SUCCESS;
}

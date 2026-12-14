/*
 * GenerateHeatmapCandidates.c -- out-lists from a heatmap.
 *
 * GenerateHeatmapCandidates gives every node the out-list of its
 * best-scored outgoing arcs. CreateCandidateSet calls it in place of
 * LKH's ascent and alpha-values when a heatmap is given and
 * HEATMAP_CANDIDATES_ONLY is 1. The in-lists are built later, from the
 * columns of the heatmap (BuildInCandidates).
 */

#include "LKH.h"
#include "ReadHeatmap.h"

#include <limits.h>
#include <stdlib.h>

/* One arc From->To that is considered for the out-list of From. */
typedef struct {
    Node *To;
    double Score;       /* heatmap score of the arc */
    int Cost;           /* cost of the arc in the problem file */
} OutArc;

/* Order of the arcs that leave one node: higher score first, equal
 * scores by lower cost, then by lower node number. No two arcs compare
 * equal, so the sorted order does not depend on the qsort of the C
 * library. With a constant heatmap the order is nearest arc first. */
static int CmpOutArcs(const void *a, const void *b)
{
    const OutArc *x = (const OutArc *) a;
    const OutArc *y = (const OutArc *) b;

    if (x->Score > y->Score) return -1;
    if (x->Score < y->Score) return  1;

    if (x->Cost < y->Cost) return -1;
    if (x->Cost > y->Cost) return  1;

    if (x->To->Id < y->To->Id) return -1;
    if (x->To->Id > y->To->Id) return  1;

    return 0;
}

/* Allocate the out-list of From, with room for MaxCandidates entries,
 * unless it exists already. A new list is terminated at once, because
 * IsPossibleCandidate scans the list (through IsCandidate) while it is
 * being filled and must never read uninitialized entries. */
static void AllocateOutList(Node *From, int MaxCandidates)
{
    if (!From->CandidateSet) {
        From->CandidateSet =
            (Candidate *) malloc((MaxCandidates + 1) * sizeof(Candidate));
        if (!From->CandidateSet)
            eprintf("GenerateHeatmapCandidates: out of memory");
        From->CandidateSet[0].To = 0;   /* an empty list */
    }
}

/*
 * GenerateHeatmapCandidates builds the out-list (CandidateSet) of every
 * node From: the MaxCandidates arcs From->To with the highest heatmap
 * scores, in the order of CmpOutArcs. The Alpha field of an entry is the
 * rank of the arc in that order (0 is the best) and its Cost field the
 * cost of the arc in the problem file. In LKH Alpha is the alpha-value
 * of an edge; here it is only a rank. Arcs that cannot be in a tour
 * together with the fixed edges are left out, and a fixed edge gets
 * Alpha = INT_MIN, as in LKH.
 *
 * AddTourCandidates then adds the fixed edges that are missing. If
 * Symmetric is nonzero (parameter HEATMAP_SYMMETRIC), then for every
 * candidate arc x->y the reverse arc y->x is appended to the out-list
 * of y, unless it is there already, with the Alpha of x->y.
 */
void GenerateHeatmapCandidates(int MaxCandidates, int Symmetric)
{
    Node *From, *To;
    int n = Dimension;

    if (MaxCandidates <= 0)
        eprintf("HEATMAP_CANDIDATES must be >= 1");

    /* The scores have been read by ReadHeatmap (called from main). */
    if (HeatmapFileName)
        ; /* ok */
    else
        eprintf("GenerateHeatmapCandidates: HEATMAP_FILE is not specified");

    From = FirstNode;
    do {
        OutArc *E = (OutArc *) malloc((size_t)(n - 1) * sizeof(OutArc));
        int m = 0, k = 0, i;

        if (!E)
            eprintf("GenerateHeatmapCandidates: out of memory");

        AllocateOutList(From, MaxCandidates);

        To = FirstNode;
        do {
            if (To != From) {
                if (!Forbidden(From, To) && IsPossibleCandidate(From, To)) {
                    E[m].To = To;
                    E[m].Score = HeatmapScore(From->Id, To->Id);
                    E[m].Cost = (int) Distance(From, To);
                    m++;
                }
            }
        } while ((To = To->Suc) != FirstNode);

        qsort(E, (size_t)m, sizeof(OutArc), CmpOutArcs);

        for (i = 0; i < m && k < MaxCandidates; i++) {
            Candidate *Cand = &From->CandidateSet[k++];
            Cand->To = E[i].To;
            Cand->Cost = E[i].Cost;
            Cand->Alpha = i;               /* the rank, 0 is the best */
            if (Fixed(From, E[i].To))
                Cand->Alpha = INT_MIN;     /* a fixed edge */
        }

        From->CandidateSet[k].To = 0;      /* end of the list */
        free(E);
    } while ((From = From->Suc) != FirstNode);

    AddTourCandidates();
    if (Symmetric)
        SymmetrizeCandidateSet();
    if (TraceLevel >= 2)
        CandidateReport();
}

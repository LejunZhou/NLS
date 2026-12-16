/*
 * GenerateHeatmapCandidates.c -- out-lists from a heatmap, or both
 * candidate lists from a candidate file of LKH-3.
 *
 * GenerateHeatmapCandidates gives every node the out-list of its
 * best-scored outgoing arcs. CreateCandidateSet calls it in place of
 * LKH's ascent and alpha-values when a heatmap is given and
 * HEATMAP_CANDIDATES_ONLY is 1. The in-lists are built later, from the
 * columns of the heatmap (BuildInCandidates).
 *
 * ReadLKH3Candidates is the alternative for a controlled comparison with
 * LKH-3: it turns the candidate file that LKH-3 has written for the
 * same instance into out-lists and in-lists, so that both solvers
 * search the same candidate arcs.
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

/* 1 if no node has a fixed edge. Then every arc passes the filters
 * Forbidden and IsPossibleCandidate (Forbidden is 0 in this core, and
 * IsPossibleCandidate rejects an arc only next to a fixed edge), and the
 * lists can be built without calling them. */
int NoFixedEdges(void)
{
    Node *N = FirstNode;
    do
        if (N->FixedTo1 || N->FixedTo2)
            return 0;
    while ((N = N->Suc) != FirstNode);
    return 1;
}

/* TopInsertOut offers the arc A to Best[0..*Count-1], the at most K best
 * arcs seen so far in the order of CmpOutArcs. Since CmpOutArcs is a
 * strict total order for scores that are not NaN, Best ends up with the
 * same arcs in the same order as the first K entries of the whole sorted
 * set. */
static void TopInsertOut(OutArc *Best, int *Count, int K, const OutArc *A)
{
    int j = *Count;
    if (j == K) {
        if (CmpOutArcs(A, &Best[K - 1]) >= 0)
            return;
        j = K - 1;
    } else
        (*Count)++;
    while (j > 0 && CmpOutArcs(A, &Best[j - 1]) < 0) {
        Best[j] = Best[j - 1];
        j--;
    }
    Best[j] = *A;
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

    if (NoFixedEdges()) {
        /* Without fixed edges no filter applies, and the best
           MaxCandidates arcs of a row are selected in one pass instead
           of sorting all n - 1 (TopInsertOut). A row with a NaN score is
           sorted as below. */
        OutArc *E = (OutArc *) malloc((size_t) n * sizeof(OutArc));
        OutArc *Best =
            (OutArc *) malloc((size_t) MaxCandidates * sizeof(OutArc));
        if (!E || !Best)
            eprintf("GenerateHeatmapCandidates: out of memory");
        From = FirstNode;
        do {
            int m = 0, k = 0, i, HasNaN = 0;
            OutArc A;
            AllocateOutList(From, MaxCandidates);
            To = FirstNode;
            do {
                if (To != From) {
                    A.To = To;
                    A.Score = HeatmapScore(From->Id, To->Id);
                    A.Cost = (int) Distance(From, To);
                    if (A.Score != A.Score)
                        HasNaN = 1;
                    E[m++] = A;
                    if (!HasNaN)
                        TopInsertOut(Best, &k, MaxCandidates, &A);
                }
            } while ((To = To->Suc) != FirstNode);
            if (HasNaN) {
                qsort(E, (size_t) m, sizeof(OutArc), CmpOutArcs);
                for (k = 0; k < m && k < MaxCandidates; k++)
                    Best[k] = E[k];
            }
            for (i = 0; i < k; i++) {
                Candidate *Cand = &From->CandidateSet[i];
                Cand->To = Best[i].To;
                Cand->Cost = Best[i].Cost;
                Cand->Alpha = i;           /* the rank, 0 is the best */
            }
            From->CandidateSet[k].To = 0;  /* end of the list */
        } while ((From = From->Suc) != FirstNode);
        free(E);
        free(Best);
        From = 0;
    } else
        From = FirstNode;
    if (From) do {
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

/*
 * ReadLKH3Candidates builds the out-list and the in-list of every node
 * from the file named by LKH3CandidateFileName (JV_CANDIDATE_FILE), a
 * candidate file written by LKH-3 for the same instance.
 *
 * LKH-3 solves an asymmetric instance with n nodes as a symmetric one
 * with 2n nodes (the Jonker-Volgenant transformation, hence "JV"):
 * node x stands for city x as the tail of an arc, node n + y for city y
 * as the head of an arc, and the edge {x, n + y} for arc x->y. The
 * file holds the number 2n and then, for each of the 2n nodes, a line
 *
 *     Id Dad Count To_1 Alpha_1 ... To_Count Alpha_Count
 *
 * The line of node x <= n becomes the out-list of city x and the line
 * of node n + y the in-list of city y; an in-list entry holds the tail
 * of its arc. The entries keep the order and the Alpha values of the
 * file, so Alpha is here a true alpha-value, not a rank. Entries that
 * are not arcs are skipped: the edge {x, n + x} that joins the two
 * nodes of a city, and edges between two tails or two heads. Dad, the
 * father of the node in LKH-3's minimum 1-tree, is not used. The Cost
 * field of an entry is the cost of the arc in the problem file.
 */
void ReadLKH3Candidates(void)
{
    FILE *F;
    int n = Dimension, N2 = 0, line, id, dad, cnt, to, alpha, k, j;
    Node *x, *y;
    Candidate *E;

    if (!(F = fopen(LKH3CandidateFileName, "r")))
        eprintf("Cannot open JV_CANDIDATE_FILE: \"%s\"",
                LKH3CandidateFileName);
    if (fscanf(F, "%d", &N2) != 1 || N2 != 2 * n)
        eprintf("JV_CANDIDATE_FILE: dimension %d != 2 * %d", N2, n);
    for (line = 1; line <= N2; line++) {
        if (fscanf(F, "%d %d %d", &id, &dad, &cnt) != 3 ||
            id < 1 || id > N2 || cnt < 0)
            eprintf("JV_CANDIDATE_FILE: bad node line %d", line);
        if (id <= n) {
            x = &NodeSet[id];
            if (x->CandidateSet)
                free(x->CandidateSet);
            x->CandidateSet =
                (Candidate *) malloc((cnt + 1) * sizeof(Candidate));
            if (!x->CandidateSet)
                eprintf("ReadLKH3Candidates: out of memory");
            for (k = 0, j = 0; j < cnt; j++) {
                if (fscanf(F, "%d %d", &to, &alpha) != 2)
                    eprintf("JV_CANDIDATE_FILE: bad entry, node %d", id);
                if (to <= n || to - n == id || to > N2)
                    continue;           /* not an arc x->y, y != x */
                E = &x->CandidateSet[k++];
                E->To = &NodeSet[to - n];
                E->Cost = (int) Distance(x, E->To);
                E->Alpha = alpha;
            }
            x->CandidateSet[k].To = 0;
        } else {
            y = &NodeSet[id - n];
            if (y->InCandidateSet)
                free(y->InCandidateSet);
            y->InCandidateSet =
                (Candidate *) malloc((cnt + 1) * sizeof(Candidate));
            if (!y->InCandidateSet)
                eprintf("ReadLKH3Candidates: out of memory");
            for (k = 0, j = 0; j < cnt; j++) {
                if (fscanf(F, "%d %d", &to, &alpha) != 2)
                    eprintf("JV_CANDIDATE_FILE: bad entry, node %d", id);
                if (to > n || to == id - n || to < 1)
                    continue;           /* not an arc x->y, x != y */
                E = &y->InCandidateSet[k++];
                E->To = &NodeSet[to];           /* tail of arc to->y */
                E->Cost = (int) Distance(E->To, y);
                E->Alpha = alpha;
            }
            y->InCandidateSet[k].To = 0;
        }
    }
    fclose(F);
    AddTourCandidates();
    if (TraceLevel >= 2)
        CandidateReport();
}

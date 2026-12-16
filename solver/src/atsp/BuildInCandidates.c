/*
 * BuildInCandidates.c -- the in-lists.
 *
 * The out-list of a node x (CandidateSet) holds candidate arcs x->y,
 * the arcs that the search may add when it extends a move at a tail x.
 * The search also extends a move at a head y, by an arc w->y. For this
 * it needs the candidate arcs that enter y: the in-list of y
 * (InCandidateSet). The To field of an in-list entry is the tail of
 * its arc.
 *
 * BuildInCandidates builds the in-lists in one of three ways:
 *
 *   - With a candidate file of LKH-3 (JV_CANDIDATE_FILE) nothing is
 *     left to do: ReadLKH3Candidates has built them.
 *   - With a heatmap, the in-list of y holds the IN_LIST_SIZE best-scored
 *     arcs that enter y. They are taken from column y of the heatmap
 *     in the same way as GenerateHeatmapCandidates takes the out-list
 *     of a node from its row. The two lists are independent: an arc
 *     x->y that ranks high among the arcs that enter y is in the
 *     in-list of y even if it is not in the out-list of x.
 *   - Otherwise the in-lists are the transpose of the out-lists: the
 *     in-list of y holds every node x whose out-list holds y, with the
 *     Alpha and the Cost of that out-list entry. A node that is in no
 *     out-list gets an empty in-list.
 *
 * LinKernighan calls the function once, before the first descent. The
 * in-lists stay as they are when AdjustCandidateSet later extends and
 * reorders the out-lists.
 */

#include "LKH.h"
#include "ReadHeatmap.h"

/* Length of an in-list that is built from a column of the heatmap. */
#define IN_LIST_SIZE 8

/* One arc x->y that is considered for the in-list of y. */
typedef struct {
    Node *To;                   /* the tail x */
    double Score;               /* heatmap score of the arc */
    int Cost;                   /* cost of the arc in the problem file */
} InArc;

/* Order of the arcs that enter one node: higher score first, equal
 * scores by lower cost, then by lower node number of the tail. This is
 * the order GenerateHeatmapCandidates uses for the arcs that leave a
 * node. */
static int CmpInArcs(const void *a, const void *b)
{
    const InArc *x = (const InArc *) a;
    const InArc *y = (const InArc *) b;
    if (x->Score > y->Score) return -1;
    if (x->Score < y->Score) return 1;
    if (x->Cost != y->Cost)
        return x->Cost < y->Cost ? -1 : 1;
    return x->To->Id < y->To->Id ? -1 : 1;
}

/* TopInsertIn: as TopInsertOut in GenerateHeatmapCandidates.c, for the
 * arcs that enter one node. */
static void TopInsertIn(InArc *Best, int *Count, int K, const InArc *A)
{
    int j = *Count;
    if (j == K) {
        if (CmpInArcs(A, &Best[K - 1]) >= 0)
            return;
        j = K - 1;
    } else
        (*Count)++;
    while (j > 0 && CmpInArcs(A, &Best[j - 1]) < 0) {
        Best[j] = Best[j - 1];
        j--;
    }
    Best[j] = *A;
}

/* Order of an in-list that is the transpose of the out-lists: lower
 * Alpha first, then lower cost, then lower node number of the tail. */
static int CmpAlphaCost(const void *a, const void *b)
{
    const Candidate *x = (const Candidate *) a;
    const Candidate *y = (const Candidate *) b;
    if (x->Alpha != y->Alpha)
        return x->Alpha < y->Alpha ? -1 : 1;
    if (x->Cost != y->Cost)
        return x->Cost < y->Cost ? -1 : 1;
    return x->To->Id < y->To->Id ? -1 : 1;
}

void BuildInCandidates()
{
    Node *x, *y;
    Candidate *Cand, *E;
    int *deg, i;

    /* ReadLKH3Candidates has built the in-lists from the candidate file. */
    if (LKH3CandidateFileName)
        return;

    if (HeatmapFileName && NoFixedEdges()) {
        /* Without fixed edges no filter applies, and one pass over the
           rows of the heatmap offers every arc x->y to the best
           IN_LIST_SIZE of column y (TopInsertIn). This gives the lists of
           the column-by-column build below. A column with a NaN score is
           built as below. */
        InArc *Best = (InArc *) malloc((size_t) (Dimension + 1) *
                                       IN_LIST_SIZE * sizeof(InArc));
        int *Cnt = (int *) calloc(Dimension + 1, sizeof(int));
        char *NaN = (char *) calloc(Dimension + 1, 1);
        int j, k, m, AnyNaN = 0;
        InArc A;
        if (!Best || !Cnt || !NaN)
            eprintf("BuildInCandidates: out of memory");
        for (j = 1; j <= Dimension; j++) {
            x = &NodeSet[j];
            for (i = 1; i <= Dimension; i++) {
                if (i == j)
                    continue;
                A.To = x;
                A.Score = HeatmapScore(j, i);
                if (A.Score != A.Score) {
                    NaN[i] = AnyNaN = 1;
                    continue;
                }
                A.Cost = (int) Distance(x, &NodeSet[i]);
                TopInsertIn(&Best[(size_t) i * IN_LIST_SIZE], &Cnt[i],
                            IN_LIST_SIZE, &A);
            }
        }
        for (i = 1; i <= Dimension; i++) {
            InArc *Col = &Best[(size_t) i * IN_LIST_SIZE], *All = 0;
            y = &NodeSet[i];
            k = Cnt[i];
            if (NaN[i]) {
                /* The whole column, sorted. */
                All = (InArc *) malloc((size_t) Dimension * sizeof(InArc));
                if (!All)
                    eprintf("BuildInCandidates: out of memory");
                for (m = 0, j = 1; j <= Dimension; j++) {
                    if (j == i)
                        continue;
                    x = &NodeSet[j];
                    All[m].To = x;
                    All[m].Score = HeatmapScore(x->Id, y->Id);
                    All[m].Cost = (int) Distance(x, y);
                    m++;
                }
                qsort(All, (size_t) m, sizeof(InArc), CmpInArcs);
                k = m < IN_LIST_SIZE ? m : IN_LIST_SIZE;
                Col = All;
            }
            if (y->InCandidateSet)
                free(y->InCandidateSet);
            y->InCandidateSet =
                (Candidate *) malloc((k + 1) * sizeof(Candidate));
            if (!y->InCandidateSet)
                eprintf("BuildInCandidates: out of memory");
            for (j = 0; j < k; j++) {
                E = &y->InCandidateSet[j];
                E->To = Col[j].To;
                E->Cost = Col[j].Cost;
                E->Alpha = j;
            }
            y->InCandidateSet[k].To = 0;        /* end of the list */
            free(All);
        }
        free(Best);
        free(Cnt);
        free(NaN);
        (void) AnyNaN;
        return;
    }

    if (HeatmapFileName) {
        /* Column y of the heatmap, with the filters and the order that
           GenerateHeatmapCandidates applies to a row. Alpha is the
           rank of the arc, 0 is the best. */
        InArc *Col = (InArc *) malloc((size_t) Dimension * sizeof(InArc));
        int m, k, j;
        if (!Col)
            eprintf("BuildInCandidates: out of memory");
        for (i = 1; i <= Dimension; i++) {
            y = &NodeSet[i];
            m = 0;
            for (j = 1; j <= Dimension; j++) {
                if (j == i)
                    continue;
                x = &NodeSet[j];
                if (Forbidden(x, y) || !IsPossibleCandidate(x, y))
                    continue;
                Col[m].To = x;
                Col[m].Score = HeatmapScore(x->Id, y->Id);
                Col[m].Cost = (int) Distance(x, y);
                m++;
            }
            qsort(Col, (size_t) m, sizeof(InArc), CmpInArcs);
            k = m < IN_LIST_SIZE ? m : IN_LIST_SIZE;
            if (y->InCandidateSet)
                free(y->InCandidateSet);
            y->InCandidateSet =
                (Candidate *) malloc((k + 1) * sizeof(Candidate));
            if (!y->InCandidateSet)
                eprintf("BuildInCandidates: out of memory");
            for (j = 0; j < k; j++) {
                E = &y->InCandidateSet[j];
                E->To = Col[j].To;
                E->Cost = Col[j].Cost;
                E->Alpha = j;
            }
            y->InCandidateSet[k].To = 0;        /* end of the list */
        }
        free(Col);
        return;
    }

    /* Transpose the out-lists. deg[y] counts the out-lists that hold
       y; it gives the size of the in-list of y and is then reused as
       the index of the next free entry. */
    deg = (int *) calloc(Dimension + 1, sizeof(int));
    if (!deg)
        eprintf("BuildInCandidates: out of memory");

    for (i = 1; i <= Dimension; i++) {
        x = &NodeSet[i];
        if (x->CandidateSet)
            for (Cand = x->CandidateSet; Cand->To; Cand++)
                deg[Cand->To->Id]++;
    }
    for (i = 1; i <= Dimension; i++) {
        y = &NodeSet[i];
        if (y->InCandidateSet)
            free(y->InCandidateSet);
        y->InCandidateSet =
            (Candidate *) malloc((deg[i] + 1) * sizeof(Candidate));
        if (!y->InCandidateSet)
            eprintf("BuildInCandidates: out of memory");
        y->InCandidateSet[deg[i]].To = 0;       /* end of the list */
        deg[i] = 0;
    }
    for (i = 1; i <= Dimension; i++) {
        x = &NodeSet[i];
        if (x->CandidateSet)
            for (Cand = x->CandidateSet; Cand->To; Cand++) {
                y = Cand->To;
                E = &y->InCandidateSet[deg[y->Id]++];
                E->To = x;                      /* tail of arc x->y */
                E->Cost = Cand->Cost;
                E->Alpha = Cand->Alpha;
            }
    }
    for (i = 1; i <= Dimension; i++) {
        y = &NodeSet[i];
        qsort(y->InCandidateSet, (size_t) deg[i], sizeof(Candidate),
              CmpAlphaCost);
    }
    free(deg);
}

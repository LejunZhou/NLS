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
 * BuildInCandidates builds the in-lists as the transpose of the
 * out-lists: the in-list of y holds every node x whose out-list holds
 * y, with the Alpha and the Cost of that out-list entry. A node that is
 * in no out-list gets an empty in-list.
 *
 * LinKernighan calls the function once, before the first descent. The
 * in-lists stay as they are when AdjustCandidateSet later extends and
 * reorders the out-lists.
 */

#include "LKH.h"
#include "ReadHeatmap.h"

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

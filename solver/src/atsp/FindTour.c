#include "LKH.h"

/*
 * FindTour.c -- one run: the trial loop and the per-trial tour merge.
 *
 * FindTour is the trial loop of LKH: every trial builds a start tour,
 * improves it to a local optimum and keeps it if it is the best so far.
 * As in LKH-3, each local optimum is first merged with the best tour;
 * MergeWithBestTourIPT is that merge for directed tours.
 */

/*
 * MergeWithBestTourIPT merges the current tour T1 (the Suc ring, cost
 * Cost1) with the best tour T2 (the BestSuc fields) by iterative partial
 * transcription (Mobius et al., 1999), following MergeWithTourIPT of
 * LKH-3.
 *
 * Nodes whose predecessor and successor agree in both tours are
 * contracted. On the remaining nodes the tours are compared sub-path by
 * sub-path: where both visit the same set of nodes between the same two
 * end nodes at different cost, the cheaper sub-path is copied into the
 * other tour. Only sub-paths in tour direction are compared; LKH-3 also
 * tries the reversed direction, which would use different arcs here.
 *
 * If the cheaper of the two resulting tours was changed by a
 * transcription and costs less than Cost1, it replaces the ring, Hash is
 * recomputed and its cost is returned. Otherwise (in particular when the
 * cheaper tour is the unchanged best tour) the ring is left as it is and
 * Cost1 is returned. Costs are in the units of the problem file.
 *
 * Arrays, indexed by node id: s1, p1 and s2, p2 are successor and
 * predecessor in T1 and T2; vv marks the nodes that are not contracted;
 * os, oc and ns, nc are successor and arc cost in the contracted T1 and
 * T2; rk is the position in the contracted T1; fs is the successor in
 * the merged tour.
 */
static long long MergeWithBestTourIPT(long long Cost1)
{
    static int *s1 = 0, *s2 = 0, *p1 = 0, *p2 = 0, *os = 0, *ns = 0,
        *rk = 0, *vv = 0, *fs = 0;
    static long long *oc = 0, *nc = 0;
    int n = Dimension, i, N, First = 0, Last, NewDim = 0, Rank;
    int Improved1 = 0, Improved2 = 0, MinSubSize, BestMinSubSize = 3;
    int N1, N2, MinN1, MinN2, SubSize1, SubSize2, MaxSubSize1, *S, cnt;
    long long Gain, MinGain = 0, c1, c2, cost;
    Node *t;

    if (!s1) {
        s1 = (int *) malloc((n + 1) * sizeof(int));
        s2 = (int *) malloc((n + 1) * sizeof(int));
        p1 = (int *) malloc((n + 1) * sizeof(int));
        p2 = (int *) malloc((n + 1) * sizeof(int));
        os = (int *) malloc((n + 1) * sizeof(int));
        ns = (int *) malloc((n + 1) * sizeof(int));
        rk = (int *) malloc((n + 1) * sizeof(int));
        vv = (int *) malloc((n + 1) * sizeof(int));
        fs = (int *) malloc((n + 1) * sizeof(int));
        oc = (long long *) malloc((n + 1) * sizeof(long long));
        nc = (long long *) malloc((n + 1) * sizeof(long long));
        if (!s1 || !s2 || !p1 || !p2 || !os || !ns || !rk || !vv || !fs ||
            !oc || !nc)
            eprintf("MergeWithBestTourIPT: out of memory");
    }
    t = FirstNode;
    do {
        s1[t->Id] = t->Suc->Id;
        p1[t->Suc->Id] = t->Id;
        s2[t->Id] = t->BestSuc->Id;
        p2[t->BestSuc->Id] = t->Id;
    } while ((t = t->Suc) != FirstNode);
    /* Keep a node unless both of its tour neighbors agree. */
    for (i = 1; i <= n; i++) {
        vv[i] = !(s1[i] == s2[i] && p1[i] == p2[i]);
        if (vv[i]) {
            NewDim++;
            First = i;
        }
    }
    if (NewDim == 0)
        return Cost1;
    /* Contracted T1 (os, oc, rk) and T2 (ns, nc). An arc that stands for
       a contracted path gets cost 0: the path is the same in both tours. */
    N = First;
    Last = 0;
    Rank = 0;
    do {
        if (vv[N]) {
            rk[N] = ++Rank;
            if (Last) {
                os[Last] = N;
                oc[Last] = s1[Last] == N ?
                    Distance(&NodeSet[Last], &NodeSet[N]) : 0;
            }
            Last = N;
        }
    } while ((N = s1[N]) != First);
    os[Last] = First;
    oc[Last] = s1[Last] == First ?
        Distance(&NodeSet[Last], &NodeSet[First]) : 0;
    N = First;
    Last = 0;
    do {
        if (vv[N]) {
            if (Last) {
                ns[Last] = N;
                nc[Last] = s2[Last] == N ?
                    Distance(&NodeSet[Last], &NodeSet[N]) : 0;
            }
            Last = N;
        }
    } while ((N = s2[N]) != First);
    ns[Last] = First;
    nc[Last] = s2[Last] == First ?
        Distance(&NodeSet[Last], &NodeSet[First]) : 0;

    /* Transcription loop of MergeWithTourIPT. From N1, N2 runs along T2.
       When the SubSize2 nodes passed in T2 are exactly the next SubSize1
       nodes of T1, the two sub-paths N1..N2 cover the same nodes; the
       shortest such pair with different costs is transcribed, and the
       search restarts behind it. */
    do {
        MinN1 = MinN2 = 0;
        MinSubSize = NewDim / 2;
        N1 = First;
        do {
            while (os[N1] != First && os[N1] == ns[N1])
                N1 = os[N1];
            if (os[N1] == First && os[N1] == ns[N1])
                break;
            N2 = ns[N1];
            if (N2 != os[N1]) {
                SubSize2 = MaxSubSize1 = 0;
                do {
                    if (++SubSize2 >= MinSubSize)
                        break;
                    if ((SubSize1 = rk[N2] - rk[N1]) < 0)
                        SubSize1 += NewDim;
                    if (SubSize1 >= MinSubSize)
                        break;
                    if (SubSize1 > MaxSubSize1) {
                        if (SubSize1 == SubSize2) {
                            Gain = 0;
                            for (N = N1; N != N2; N = os[N])
                                Gain += oc[N];
                            for (N = N1; N != N2; N = ns[N])
                                Gain -= nc[N];
                            if (Gain != 0) {
                                MinSubSize = SubSize1;
                                MinN1 = N1;
                                MinN2 = N2;
                                MinGain = Gain;
                            }
                            break;
                        }
                        MaxSubSize1 = SubSize1;
                    }
                } while ((N2 = ns[N2]) != N1);
            }
        } while ((N1 = os[N1]) != First && MinSubSize != BestMinSubSize);
        if (MinN1) {
            int next;
            BestMinSubSize = MinSubSize;
            if (MinGain > 0) {          /* path of T2 is cheaper: into T1 */
                Improved1 = 1;
                Rank = rk[MinN1];
                for (N = MinN1; N != MinN2; N = next) {
                    next = ns[N];
                    os[N] = next;
                    oc[N] = nc[N];
                    rk[N] = Rank;
                    if (++Rank > NewDim)
                        Rank = 1;
                }
            } else {                    /* path of T1 is cheaper: into T2 */
                Improved2 = 1;
                for (N = MinN1; N != MinN2; N = os[N]) {
                    ns[N] = os[N];
                    nc[N] = oc[N];
                }
            }
            First = MinN2;
        }
    } while (MinN1);
    c1 = c2 = 0;
    N = First;
    do
        c1 += oc[N];
    while ((N = os[N]) != First);
    N = First;
    do
        c2 += nc[N];
    while ((N = ns[N]) != First);
    if (c1 <= c2 ? !Improved1 : !Improved2)
        return Cost1;
    S = c1 <= c2 ? os : ns;
    /* Expand the cheaper contracted tour S to all n nodes. A contracted
       node keeps its common successor. For a kept node i, the arc
       i->S[i] is either an arc of T1 or T2, or it stands for a contracted
       path, which starts at s1[i] (equal to s2[i] in that case). */
    for (i = 1; i <= n; i++) {
        if (!vv[i])
            fs[i] = s1[i];
        else if (s1[i] == S[i] || s2[i] == S[i])
            fs[i] = S[i];
        else
            fs[i] = s1[i];
    }
    /* Check that fs is a single tour and recompute its cost. */
    cost = 0;
    cnt = 0;
    N = 1;
    do {
        cost += Distance(&NodeSet[N], &NodeSet[fs[N]]);
        N = fs[N];
    } while (++cnt <= n && N != 1);
    if (N != 1 || cnt != n) {
        if (TraceLevel >= 1)
            printff("MergeWithBestTourIPT: the merged successors are not "
                    "one tour; merge skipped\n");
        return Cost1;
    }
    if (cost >= Cost1)
        return Cost1;
    for (i = 1; i <= n; i++) {
        NodeSet[i].Suc = &NodeSet[fs[i]];
        NodeSet[fs[i]].Pred = &NodeSet[i];
    }
    if (HashingUsed) {          /* Rand exists only with hashing */
        Hash = 0;
        t = FirstNode;
        do
            Hash ^= Rand[t->Id] * Rand[t->Suc->Id];
        while ((t = t->Suc) != FirstNode);
    }
    return cost;
}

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

#include "Segment.h"
#include "LKH.h"

/*
 * Moves.c -- the moves of the ATSP core.
 *
 * Every move keeps the direction of all tour paths: an exchange removes
 * k arcs and adds k arcs such that tails remain tails and heads remain
 * heads. Its gain is the cost of the removed arcs minus the cost of the
 * added arcs. Two functions search for a move from an anchor arc t1->t2:
 *
 *   BestDirected5OptMove  the tree of sequential 3- and 5-exchanges, the
 *                         counterpart of Best5OptMove in LKH-3;
 *   NonSequentialMove     non-sequential 4-exchanges, the counterpart of
 *                         Gain23 in LKH-3.
 *
 * In front of them the file holds what the tree needs to decide quickly:
 * the test whether a sequential exchange gives one tour, tables of the
 * cheapest entries of the candidate lists, bounds that let it skip
 * level-5 loops, and the marks of the arcs that a chain of exchanges has
 * added.
 */

/*
 * The single-tour test for a sequential exchange.
 *
 * A sequential d-exchange removes the arcs CT[i]->CH[i], i = 1..d, and
 * adds the arcs CT[i+1]->CH[i], i = 1..d-1, and the closing arc
 * CT[1]->CH[d]. The removed arcs cut the tour into d paths, each from
 * the head of one removed arc to the tail of the next one around the
 * tour. The added arcs send the end of every path to the start of
 * another path. The result is one tour exactly when this map from paths
 * to paths is a single cycle of length d, which depends only on the
 * order of the tails CT[1..d] around the tour.
 *
 * The map is the product of two permutations that are each one cycle of
 * length d, so it is an even permutation, whereas a single cycle of even
 * length is odd. Hence no order is feasible for even d, and the move
 * tree closes an exchange only with three or five removed arcs.
 */

/*
 * GivesOneTourRel decides the test from rel[i], the position of the
 * tail CT[i] on the tour relative to CT[1], for i = 1..d (rel[1] = 0).
 * It returns 1 if the exchange gives one tour, and 0 otherwise.
 */
static int GivesOneTourRel(int *rel, int d)
{
    int ord[6], pos[6];
    int i, j, k, cnt, chainNext, target;

    /* ord[j] is the index of the removed arc that comes j-th in tour
       order, starting with arc 1; pos is the inverse of ord. */
    for (i = 1; i <= d; i++)
        ord[i - 1] = i;
    for (i = 1; i < d; i++) {
        k = ord[i];
        for (j = i; j > 0 && rel[ord[j - 1]] > rel[k]; j--)
            ord[j] = ord[j - 1];
        ord[j] = k;
    }
    for (j = 0; j < d; j++)
        pos[ord[j]] = j;
    /* Path j runs from the head of arc ord[j] to the tail of the next
       arc in tour order, c = ord[j + 1]. The new successor of that tail
       is CH[c - 1], or CH[d] for c = 1, which is the start of path
       pos[c - 1] or pos[d]. Follow this map from path 0 and count the
       paths until it returns. */
    cnt = 0;
    j = 0;
    do {
        chainNext = ord[(j + 1) % d];
        target = chainNext == 1 ? d : chainNext - 1;
        j = pos[target];
        cnt++;
    } while (j != 0);
    return cnt == d;
}

/*
 * GivesOneTour returns 1 if the sequential d-exchange that removes the
 * arcs out of CT[1..d] gives one tour, and 0 otherwise. The ranks must
 * be current. The move tree calls it for exchanges with three removed
 * arcs; for five it uses the gap masks below.
 */
static int GivesOneTour(Node **CT, int d)
{
    int rel[6], i;
    int r0 = CT[1]->Rank;

    for (i = 1; i <= d; i++) {
        rel[i] = CT[i]->Rank - r0;
        if (rel[i] < 0)
            rel[i] += Dimension;
    }
    return GivesOneTourRel(rel, d);
}

/*
 * Minima of the candidate list costs, indexed by node id. ListMin1Out is
 * the smallest Cost among the out-list entries of a node, ListMin2Out
 * the second smallest (equal to ListMin1Out when the minimum occurs
 * twice) and ListArgMinOut the id of the node of the cheapest entry.
 * ListMin1In, ListMin2In and ListArgMinIn are the same for the in-list.
 * With these three values the smallest cost among the entries other
 * than a given one is known without a scan of the list (see
 * RefreshLookahead).
 */
static long long *ListMin1Out = 0, *ListMin2Out = 0,
    *ListMin1In = 0, *ListMin2In = 0;
static int *ListArgMinOut = 0, *ListArgMinIn = 0;

/*
 * RefreshListMinima recomputes the minima of all candidate lists.
 * LinKernighan calls it at the start of every descent, because the
 * lists change only between descents.
 */
void RefreshListMinima(void)
{
    Node *N = FirstNode;
    Candidate *E;

    if (!ListMin1Out) {
        ListMin1Out =
            (long long *) malloc((Dimension + 1) * sizeof(long long));
        ListMin2Out =
            (long long *) malloc((Dimension + 1) * sizeof(long long));
        ListMin1In =
            (long long *) malloc((Dimension + 1) * sizeof(long long));
        ListMin2In =
            (long long *) malloc((Dimension + 1) * sizeof(long long));
        ListArgMinOut = (int *) malloc((Dimension + 1) * sizeof(int));
        ListArgMinIn = (int *) malloc((Dimension + 1) * sizeof(int));
        if (!ListMin1Out || !ListMin2Out || !ListMin1In || !ListMin2In ||
            !ListArgMinOut || !ListArgMinIn)
            eprintf("RefreshListMinima: out of memory");
    }
    do {
        long long m1 = LLONG_MAX, m2 = LLONG_MAX, v;
        int a1 = 0;
        for (E = N->CandidateSet; E && E->To; E++) {
            v = E->Cost;
            if (v < m1) {
                m2 = m1;
                m1 = v;
                a1 = E->To->Id;
            } else if (v < m2)
                m2 = v;
        }
        ListMin1Out[N->Id] = m1;
        ListMin2Out[N->Id] = m2;
        ListArgMinOut[N->Id] = a1;
        m1 = m2 = LLONG_MAX;
        a1 = 0;
        for (E = N->InCandidateSet; E && E->To; E++) {
            v = E->Cost;
            if (v < m1) {
                m2 = m1;
                m1 = v;
                a1 = E->To->Id;
            } else if (v < m2)
                m2 = v;
        }
        ListMin1In[N->Id] = m1;
        ListMin2In[N->Id] = m2;
        ListArgMinIn[N->Id] = a1;
    } while ((N = N->Suc) != FirstNode);
}

/*
 * Masks for the fifth removed arc of a 5-exchange.
 *
 * Whether a 5-exchange gives one tour depends only on the order of its
 * five tails around the tour. Once four removed arcs are chosen, the
 * tails of arcs 2, 3 and 4 divide the positions behind t1 into four
 * gaps, and the result for a fifth tail depends only on the gap it lies
 * in. GapMaskHead (head view) and GapMaskTail (tail view) hold these
 * results. The index is the order code (a < b) | (a < c) << 1 |
 * (b < c) << 2 of the positions a, b, c of the tails of arcs 2, 3, 4
 * relative to t1. Bit j is set if a fifth tail that lies behind exactly
 * j of these three tails gives one tour. A mask of 0 means that no
 * fifth arc can complete the four chosen ones.
 */
static unsigned char GapMaskHead[8], GapMaskTail[8];
static int GapMasksBuilt = 0;

/*
 * BuildGapMasks fills both tables from GivesOneTourRel. In the tail
 * view the removed arcs are passed to ReconnectChain in reverse order
 * (the fifth first, the anchor arc last), so there the positions are
 * taken relative to the fifth tail.
 */
static void BuildGapMasks(void)
{
    static const int perm[6][3] = {{1, 2, 3}, {1, 3, 2}, {2, 1, 3},
                                   {2, 3, 1}, {3, 1, 2}, {3, 2, 1}};
    int q, j, rel[6];

    for (q = 0; q < 6; q++) {
        int pa = perm[q][0], pb = perm[q][1], pc = perm[q][2];
        int code = (pa < pb) | ((pa < pc) << 1) | ((pb < pc) << 2);
        unsigned char mh = 0, mt = 0;
        /* The three tails take the positions 2, 4, 6 in the order q; the
           odd position E of the fifth tail lies behind j of them. */
        for (j = 0; j < 4; j++) {
            int E = 2 * j + 1;
            rel[1] = 0;
            rel[2] = 2 * pa;
            rel[3] = 2 * pb;
            rel[4] = 2 * pc;
            rel[5] = E;
            if (GivesOneTourRel(rel, 5))
                mh |= 1 << j;
            rel[1] = 0;
            rel[2] = (2 * pc - E + 8) % 8;
            rel[3] = (2 * pb - E + 8) % 8;
            rel[4] = (2 * pa - E + 8) % 8;
            rel[5] = (8 - E) % 8;
            if (GivesOneTourRel(rel, 5))
                mt |= 1 << j;
        }
        GapMaskHead[code] = mh;
        GapMaskTail[code] = mt;
    }
    GapMasksBuilt = 1;
}

/* Position of x on the tour relative to t1, in 0..Dimension-1. Rank1 is
   the rank of t1. */
#define REL_POS(x)\
    (((x)->Rank - Rank1) + ((x)->Rank < Rank1 ? Dimension : 0))

/* Below this number of nodes the move tree tests the gain after every
   added arc; from this number on, after every removed arc. */
#define GAIN_TEST_SWITCH_N 500

/* On an instance with fewer than GAIN_TEST_SWITCH_N nodes that is solved
   with rebuild restarts, levels 4 and 5 of the move tree scan only the
   first NARROW_WIDTH entries of each candidate list in the trials after
   trial NARROW_AFTER_TRIAL. The rule depends on the number of the trial
   only, so a run with fewer trials is the beginning of a run with more
   trials. */
#define NARROW_AFTER_TRIAL 500
#define NARROW_WIDTH 6

/* CAND_COST is the cost of an added arc, read from its candidate list
   entry N. SUC_COST is the cost of the tour arc out of a, read from
   SucCost. The other arguments name the arc for the reader. */
#define CAND_COST(N, a, b) ((long long) (N)->Cost)
#define SUC_COST(a, b) ((long long) SucCost[(a)->Id])

/* Look-ahead bounds, indexed by node id: LookaheadOut is the smallest
   Cost among the out-list entries of a node other than its tour
   successor, LookaheadIn the smallest Cost among its in-list entries
   other than its tour predecessor. They play the role of Node.Cost in
   LKH-3 and, like it, are refreshed at the start of a descent and for
   the end nodes of every committed exchange, not inside a chain. */
static long long *LookaheadOut = 0, *LookaheadIn = 0;

/*
 * RefreshLookahead recomputes the two look-ahead bounds of t for its
 * current tour neighbors. The minimum over the other entries is the
 * second smallest cost if the cheapest entry is the tour neighbor, and
 * the smallest cost otherwise.
 */
void RefreshLookahead(Node *t)
{
    if (!LookaheadOut) {
        LookaheadOut =
            (long long *) malloc((Dimension + 1) * sizeof(long long));
        LookaheadIn =
            (long long *) malloc((Dimension + 1) * sizeof(long long));
        if (!LookaheadOut || !LookaheadIn)
            eprintf("RefreshLookahead: out of memory");
    }
    LookaheadOut[t->Id] = ListArgMinOut[t->Id] == t->Suc->Id ?
        ListMin2Out[t->Id] : ListMin1Out[t->Id];
    LookaheadIn[t->Id] = ListArgMinIn[t->Id] == t->Pred->Id ?
        ListMin2In[t->Id] : ListMin1In[t->Id];
}

/*
 * The arcs added by the continuation steps of the current chain, indexed
 * by the id of their tail. AddedHead[a] is the id of the head of the arc
 * out of a that was marked last; the entry counts only if AddedStamp[a]
 * equals ChainStamp, the stamp of the current chain. The stamp is
 * unsigned, so its wrap-around is defined.
 */
static int *AddedHead = 0;
static unsigned *AddedStamp = 0;
static unsigned ChainStamp = 0;

/* BeginChain starts a new chain, in which no arc is marked yet. When
   the stamp wraps, all marks are cleared, so that an old mark can never
   equal a new stamp. */
void BeginChain()
{
    if (!AddedHead) {
        AddedHead = (int *) calloc(Dimension + 1, sizeof(int));
        AddedStamp = (unsigned *) calloc(Dimension + 1, sizeof(unsigned));
        if (!AddedHead || !AddedStamp)
            eprintf("BeginChain: out of memory");
    }
    if (++ChainStamp == 0) {
        memset(AddedStamp, 0, (Dimension + 1) * sizeof(unsigned));
        ChainStamp = 1;
    }
}

/* MarkAddedArc records that the current chain has added the arc a->b. */
static void MarkAddedArc(Node *a, Node *b)
{
    AddedHead[a->Id] = b->Id;
    AddedStamp[a->Id] = ChainStamp;
}

/* AddedByChain returns 1 if the tour arc a->SUC(a) was added by an
   earlier step of the current chain. */
static int AddedByChain(Node *a)
{
    return AddedStamp[a->Id] == ChainStamp && AddedHead[a->Id] == SUC(a)->Id;
}

/*
 * Bounds that let the move tree skip a whole level-5 loop. A level-5
 * loop scans one candidate list; each entry (a leaf of the tree) gives
 * a 5-exchange, which is made if it improves the tour or kept if it is
 * the best open continuation so far. For the node h whose list the loop
 * scans (the open head CH[4] in the head view, the open tail v4 in the
 * tail view), Level5MaxStep[h] is the largest value of G8 - G6 and
 * Level5MaxClose[h] the largest value of Close - G6 over the entries of
 * that list. The tour does not change during one call of
 * BestDirected5OptMove, so both are computed once per call and node
 * (Level5Stamp == Level5Call). If G6 + Level5MaxClose <= 0, no leaf of
 * the loop improves; if moreover G6 + Level5MaxStep <= max(BestOpen, 0),
 * no leaf can become the best continuation. The loop is then skipped,
 * which changes nothing else: the tests inside the loop only remove
 * leaves.
 */
static long long *Level5MaxStep = 0, *Level5MaxClose = 0;
static unsigned *Level5Stamp = 0, Level5Call = 0;

/* The bounds of the head view for the open head h, whose in-list the
   loop scans; t1 is the anchor tail. A leaf whose closing arc would lead
   from t1 to t1 never acts and is left out of Level5MaxClose. */
static void HeadLevel5Bounds(Node *h, Node *t1)
{
    long long b1 = LLONG_MIN, b2 = LLONG_MIN, v;
    Candidate *Nm;
    Node *wm;

    for (Nm = h->InCandidateSet; (wm = Nm->To); Nm++) {
        v = SUC_COST(wm, SUC(wm)) - CAND_COST(Nm, wm, h);
        if (v > b1)
            b1 = v;
        if (SUC(wm) != t1 && v - C(t1, SUC(wm)) > b2)
            b2 = v - C(t1, SUC(wm));
    }
    Level5MaxStep[h->Id] = b1;
    Level5MaxClose[h->Id] = b2;
    Level5Stamp[h->Id] = Level5Call;
}

/* The bounds of the tail view for the open tail v4, whose out-list the
   loop scans; t2 is the anchor head. A leaf with v5 == t2 never acts and
   is left out of Level5MaxClose. */
static void TailLevel5Bounds(Node *v4, Node *t2)
{
    long long b1 = LLONG_MIN, b2 = LLONG_MIN, v;
    Candidate *Nm;
    Node *wm, *pm;

    for (Nm = v4->CandidateSet; (wm = Nm->To); Nm++) {
        pm = PRED(wm);
        v = SUC_COST(pm, wm) - CAND_COST(Nm, v4, wm);
        if (v > b1)
            b1 = v;
        if (pm != t2 && v - C(pm, t2) > b2)
            b2 = v - C(pm, t2);
    }
    Level5MaxStep[v4->Id] = b1;
    Level5MaxClose[v4->Id] = b2;
    Level5Stamp[v4->Id] = Level5Call;
}

/* 1 if the level-5 loop over the list of h can be skipped, at the gain
   G6 of the open exchange and the best open continuation BestOpen. The
   bounds of h must be those of the current call. */
static int SkipLevel5(Node *h, long long G6, long long BestOpen)
{
    return Level5MaxClose[h->Id] == LLONG_MIN ||
        (G6 + Level5MaxClose[h->Id] <= 0 &&
         G6 + Level5MaxStep[h->Id] <= (BestOpen > 0 ? BestOpen : 0));
}

/*
 * BestDirected5OptMove performs one step of a Lin-Kernighan chain from
 * the anchor arc t1->t2, where t1 = *Anchor and t2 = SUC(t1). It is the
 * counterpart of Best5OptMove in LKH-3 for exchanges that keep the
 * direction of all paths.
 *
 * *G0 is the gain of the earlier steps of the chain plus the cost of the
 * anchor arc, which this step removes. From there the step grows a
 * sequential exchange by adding a candidate arc at the open end and
 * removing the tour arc which that arc displaces, up to five removed
 * arcs. G1, G3, G5, G7 are the gains after the first to fourth added
 * arc, and G2, G4, G6, G8 the gains after the second to fifth removed
 * arc. A branch is followed only while the gain stays positive. With
 * fewer than GAIN_TEST_SWITCH_N nodes this is tested after every added
 * arc (G1, G3, G5, G7 > 0), which is the positive gain criterion of
 * LKH. From GAIN_TEST_SWITCH_N nodes on it is tested after every removed
 * arc (G2, G4, G6 > 0), so that a costly added arc passes if the arc it
 * displaces costs more.
 *
 * The exchange grows in one of two mirror-image ways, selected by View:
 *
 *   HEAD_VIEW  The open end is a head h, at first t2. For each entry w
 *              of the in-list of h: add w->h and remove w->SUC(w). The
 *              new open head is SUC(w). The closing arc leads from t1 to
 *              the last open head.
 *   TAIL_VIEW  The open end is a tail u, at first t1. For each entry w
 *              of the out-list of u: add u->w and remove PRED(w)->w. The
 *              new open tail is PRED(w). The closing arc leads from the
 *              last open tail to t2.
 *
 * An exchange can be closed when it has three or five removed arcs.
 * Entries are tried in list order. The function returns
 *
 *   IMPROVING_STEP  as soon as a closed exchange has positive gain and
 *                   gives one tour. The exchange has been executed and
 *                   accepted by Improvement, and *Gain is its gain,
 *                   which includes the gain of the earlier steps of the
 *                   chain.
 *   CHAIN_STEP      if no closed exchange improves, but some 5-exchange
 *                   qualifies as a continuation of the chain. It must
 *                   give one tour, its last removed arc must not be an
 *                   arc added by an earlier step of the chain, its G8
 *                   must be positive and pass the look-ahead test (see
 *                   the head view below). Among these the one
 *                   with the largest G8, the gain before the closing
 *                   arc, has been executed (the first one found if
 *                   several have that G8). This is the rule of
 *                   Best5OptMove without its tie-break, which prefers a
 *                   last removed edge that is not in the best tour (in
 *                   the first trial: not in the minimum 1-tree), and
 *                   without its filter for moves whose gain does not
 *                   vary. Its added arcs are marked, *Anchor is the tail
 *                   of its closing arc and *Delta the gain of the chain
 *                   including the closing arc. The caller goes on by
 *                   removing the closing arc again.
 *   NO_STEP         otherwise. The tour is unchanged.
 *
 * Before the tree, in both views, the function tries to move the single
 * node t2 to another place: between x and y, for an arc t2->y of the
 * out-list of t2 and x = PRED(y). This attempt needs only that one
 * candidate arc. The tree reaches the same 3-exchange only when two of
 * its added arcs are candidate arcs: x->t2 and t2->y from the in-lists
 * of t2 and y in the head view, t1->SUC(t2) and t2->y from the out-lists
 * of t1 and t2 in the tail view.
 *
 * The tour does not change while the tree is searched, so the tour
 * predecessor of the head of a removed arc is the tail of that arc, and
 * the reverse.
 */
int BestDirected5OptMove(Node **Anchor, int View, long long *G0,
                         long long *Gain, long long *Delta)
{
    Node *t1 = *Anchor, *t2 = SUC(t1), *w2, *w3, *w4, *w5;
    Node *v2, *v3, *v4, *v5, *t2s, *target, *targetPred;
    Node *CT[6], *CH[6], *RT[6], *RH[6];
    Node *BestCT[6], *BestCH[6], *BestAnchor = 0;
    Candidate *N2, *N3, *N4, *N5;
    long long G1, G2, G3, G4, G5, G6, G7, G8, Close;
    long long BestOpen = LLONG_MIN, BestClose = 0;
    int i, Scanned4, Scanned5;
    int Rank1 = t1->Rank, Pos2 = 0, Pos3 = 0, Pos4, PosLo, PosMid, PosHi,
        Pos5;
    unsigned GapMask;
    /* 1 if the gain is tested after every added arc, 0 if it is tested
       after every removed arc */
    const int GainTestAfterAdd = Dimension < GAIN_TEST_SWITCH_N;
    /* 1 if levels 4 and 5 scan only the first NARROW_WIDTH entries of a
       list */
    const int Narrow = GainTestAfterAdd && KickType == 0 &&
        Trial > NARROW_AFTER_TRIAL;

    if (!GapMasksBuilt)
        BuildGapMasks();
    if (!Level5Stamp) {
        Level5MaxStep =
            (long long *) malloc((Dimension + 1) * sizeof(long long));
        Level5MaxClose =
            (long long *) malloc((Dimension + 1) * sizeof(long long));
        Level5Stamp = (unsigned *) calloc(Dimension + 1, sizeof(unsigned));
        if (!Level5MaxStep || !Level5MaxClose || !Level5Stamp)
            eprintf("BestDirected5OptMove: out of memory");
    }
    if (++Level5Call == 0) {     /* a new stamp; clear all on wrap */
        memset(Level5Stamp, 0, (Dimension + 1) * sizeof(unsigned));
        Level5Call = 1;
    }
    *Gain = 0;

    /* Move the single node t2: remove t1->t2, t2->t2s and x->y, and add
       t1->t2s, x->t2 and t2->y, for every node y (target) in the out-list
       of t2, with x (targetPred) the tour predecessor of y. Every such
       exchange gives one tour. Neither t2->t2s nor x->y may be an arc
       added by an earlier step of the chain. The move is taken only if
       it improves; it is never used as a continuation. */
    t2s = SUC(t2);
    if (!AddedByChain(t2)) {
        G2 = *G0 + C(t2, t2s) - C(t1, t2s);
        for (N2 = t2->CandidateSet; (target = N2->To); N2++) {
            if (target == t2s)
                continue;
            targetPred = PRED(target);
            if (AddedByChain(targetPred))
                continue;
            Close = G2 + C(targetPred, target)
                    - C(targetPred, t2) - C(t2, target);
            if (Close > 0) {
                Reconnect3opt(t1, t2, t2, t2s, targetPred, target);
                *Gain = Close;
                if (Improvement(Gain, t1, t2))
                    return IMPROVING_STEP;
            }
        }
    }

    if (View == TAIL_VIEW)
        goto TailView;

    /* Head view. CT[i]->CH[i] is the i-th removed arc, and the i-th added
       arc is CT[i+1]->CH[i]. At every level the new tail w must not be
       the tail of an arc that is already removed. For the arc removed
       last this also excludes the tour predecessor of the open head,
       with which the step would add and remove the same arc. */
    CT[1] = t1;
    CH[1] = t2;
    for (N2 = t2->InCandidateSet; (w2 = N2->To); N2++) {
        if (w2 == t1)
            continue;
        G1 = *G0 - CAND_COST(N2, w2, t2);
        if (GainTestAfterAdd && G1 <= 0)
            continue;
        CT[2] = w2;
        CH[2] = SUC(w2);
        G2 = G1 + SUC_COST(w2, CH[2]);
        if (!GainTestAfterAdd && G2 <= 0)
            continue;
        Pos2 = REL_POS(w2);
        for (N3 = CH[2]->InCandidateSet; (w3 = N3->To); N3++) {
            if (w3 == t1 || w3 == CT[2])
                continue;
            G3 = G2 - CAND_COST(N3, w3, CH[2]);
            if (GainTestAfterAdd && G3 <= 0)
                continue;
            CT[3] = w3;
            CH[3] = SUC(w3);
            G4 = G3 + SUC_COST(w3, CH[3]);
            if (!GainTestAfterAdd && G4 <= 0)
                continue;

            /* Close with three removed arcs by adding t1->CH[3]. */
            if (CH[3] != t1) {
                Close = G4 - C(t1, CH[3]);
                if (Close > 0 && GivesOneTour(CT, 3)) {
                    ReconnectChain(CT, CH, 3);
                    *Gain = Close;
                    if (Improvement(Gain, t1, t2))
                        return IMPROVING_STEP;
                }
            }

            Scanned4 = 0;
            Pos3 = REL_POS(w3);
            for (N4 = CH[3]->InCandidateSet; (w4 = N4->To); N4++) {
                /* A narrowed level stops after NARROW_WIDTH entries. */
                if (Narrow && ++Scanned4 > NARROW_WIDTH)
                    break;
                if (w4 == t1 || w4 == CT[2] || w4 == CT[3])
                    continue;
                G5 = G4 - CAND_COST(N4, w4, CH[3]);
                if (GainTestAfterAdd && G5 <= 0)
                    continue;
                CT[4] = w4;
                CH[4] = SUC(w4);
                G6 = G5 + SUC_COST(w4, CH[4]);
                if (!GainTestAfterAdd && G6 <= 0)
                    continue;
                /* Pos2, Pos3, Pos4 are the positions of the tails of
                   arcs 2, 3 and 4. GapMask tells in which of the four
                   gaps between them a fifth tail gives one tour; if in
                   none, no fifth arc can complete these four.
                   PosLo < PosMid < PosHi are the three positions in
                   increasing order. */
                Pos4 = REL_POS(w4);
                GapMask = GapMaskHead[(Pos2 < Pos3) | ((Pos2 < Pos4) << 1) |
                                      ((Pos3 < Pos4) << 2)];
                if (!GapMask)
                    continue;
                PosLo = Pos2 < Pos3 ? Pos2 : Pos3;
                PosHi = Pos2 < Pos3 ? Pos3 : Pos2;
                if (Pos4 < PosLo)
                    PosLo = Pos4;
                if (Pos4 > PosHi)
                    PosHi = Pos4;
                PosMid = Pos2 + Pos3 + Pos4 - PosLo - PosHi;
                /* Skip the loop if no leaf can act (see Level5MaxStep). */
                if (Level5Stamp[CH[4]->Id] != Level5Call)
                    HeadLevel5Bounds(CH[4], t1);
                if (SkipLevel5(CH[4], G6, BestOpen))
                    continue;
                Scanned5 = 0;
                for (N5 = CH[4]->InCandidateSet; (w5 = N5->To); N5++) {
                    if (Narrow && ++Scanned5 > NARROW_WIDTH)
                        break;
                    /* The gap of w5 decides whether the 5-exchange gives
                       one tour, before any cost is read. */
                    Pos5 = REL_POS(w5);
                    if (!((GapMask >> ((Pos5 > PosLo) + (Pos5 > PosMid) +
                                       (Pos5 > PosHi))) & 1))
                        continue;
                    if (w5 == t1 || w5 == CT[2] || w5 == CT[3] ||
                        w5 == CT[4] || AddedByChain(w5))
                        continue;
                    G7 = G6 - CAND_COST(N5, w5, CH[4]);
                    if (GainTestAfterAdd && G7 <= 0)
                        continue;
                    CT[5] = w5;
                    CH[5] = SUC(w5);
                    /* The closing arc would lead from t1 to t1. */
                    if (CH[5] == t1)
                        continue;
                    G8 = G7 + SUC_COST(w5, CH[5]);
                    Close = G8 - C(t1, CH[5]);
                    /* An exchange that does not improve when closed is
                       of interest only as a continuation. For that its
                       G8 must exceed the best G8 so far, */
                    if (Close <= 0 && G8 <= BestOpen)
                        continue;
                    /* and its G8 must be positive and pass the look-ahead
                       test of LKH-3: the cheapest candidate arc that the
                       next step could add at the new open head CH[5]
                       leaves a gain of at least Precision. */
                    if (Close <= 0 &&
                        (G8 <= 0 || G8 - Precision < LookaheadIn[CH[5]->Id]))
                        continue;
                    if (Close > 0) {
                        ReconnectChain(CT, CH, 5);
                        *Gain = Close;
                        if (Improvement(Gain, t1, t2))
                            return IMPROVING_STEP;
                    }
                    /* Keep the best continuation so far. */
                    if (G8 > BestOpen) {
                        BestOpen = G8;
                        BestClose = Close;
                        BestAnchor = t1;
                        for (i = 1; i <= 5; i++) {
                            BestCT[i] = CT[i];
                            BestCH[i] = CH[i];
                        }
                    }
                }
            }
        }
    }
    goto Done;

    /* Tail view, the mirror image of the head view. With v1 = t1 and
       w1 = t2, the i-th removed arc is v_i->w_i and the i-th added arc
       is v_i->w_(i+1). At every level the new head w must not be the
       head of an arc that is already removed. RT and RH list the removed
       arcs in reverse order, the anchor arc last; in this order they
       have the form that GivesOneTour and ReconnectChain expect. */
  TailView:
    for (N2 = t1->CandidateSet; (w2 = N2->To); N2++) {
        if (w2 == t2)
            continue;
        v2 = PRED(w2);
        G1 = *G0 - CAND_COST(N2, t1, w2);
        if (GainTestAfterAdd && G1 <= 0)
            continue;
        G2 = G1 + SUC_COST(v2, w2);
        if (!GainTestAfterAdd && G2 <= 0)
            continue;
        Pos2 = REL_POS(v2);
        for (N3 = v2->CandidateSet; (w3 = N3->To); N3++) {
            if (w3 == t2 || w3 == w2)
                continue;
            v3 = PRED(w3);
            G3 = G2 - CAND_COST(N3, v2, w3);
            if (GainTestAfterAdd && G3 <= 0)
                continue;
            G4 = G3 + SUC_COST(v3, w3);
            if (!GainTestAfterAdd && G4 <= 0)
                continue;

            /* Close with three removed arcs by adding v3->t2. */
            if (v3 != t2) {
                RT[1] = v3; RH[1] = w3;
                RT[2] = v2; RH[2] = w2;
                RT[3] = t1; RH[3] = t2;
                Close = G4 - C(v3, t2);
                if (Close > 0 && GivesOneTour(RT, 3)) {
                    ReconnectChain(RT, RH, 3);
                    *Gain = Close;
                    if (Improvement(Gain, t1, t2))
                        return IMPROVING_STEP;
                }
            }

            Scanned4 = 0;
            Pos3 = REL_POS(v3);
            for (N4 = v3->CandidateSet; (w4 = N4->To); N4++) {
                if (Narrow && ++Scanned4 > NARROW_WIDTH)
                    break;
                if (w4 == t2 || w4 == w2 || w4 == w3)
                    continue;
                v4 = PRED(w4);
                G5 = G4 - CAND_COST(N4, v3, w4);
                if (GainTestAfterAdd && G5 <= 0)
                    continue;
                G6 = G5 + SUC_COST(v4, w4);
                if (!GainTestAfterAdd && G6 <= 0)
                    continue;
                Pos4 = REL_POS(v4);
                GapMask = GapMaskTail[(Pos2 < Pos3) | ((Pos2 < Pos4) << 1) |
                                      ((Pos3 < Pos4) << 2)];
                if (!GapMask)
                    continue;
                PosLo = Pos2 < Pos3 ? Pos2 : Pos3;
                PosHi = Pos2 < Pos3 ? Pos3 : Pos2;
                if (Pos4 < PosLo)
                    PosLo = Pos4;
                if (Pos4 > PosHi)
                    PosHi = Pos4;
                PosMid = Pos2 + Pos3 + Pos4 - PosLo - PosHi;
                /* Skip the loop if no leaf can act (see Level5MaxStep). */
                if (Level5Stamp[v4->Id] != Level5Call)
                    TailLevel5Bounds(v4, t2);
                if (SkipLevel5(v4, G6, BestOpen))
                    continue;
                Scanned5 = 0;
                for (N5 = v4->CandidateSet; (w5 = N5->To); N5++) {
                    if (Narrow && ++Scanned5 > NARROW_WIDTH)
                        break;
                    if (w5 == t2 || w5 == w2 || w5 == w3 || w5 == w4)
                        continue;
                    v5 = PRED(w5);
                    Pos5 = REL_POS(v5);
                    if (!((GapMask >> ((Pos5 > PosLo) + (Pos5 > PosMid) +
                                       (Pos5 > PosHi))) & 1))
                        continue;
                    /* With v5 == t2 the closing arc would lead from t2
                       to t2. */
                    if (AddedByChain(v5) || v5 == t2)
                        continue;
                    G7 = G6 - CAND_COST(N5, v4, w5);
                    if (GainTestAfterAdd && G7 <= 0)
                        continue;
                    G8 = G7 + SUC_COST(v5, w5);
                    RT[1] = v5; RH[1] = w5;
                    RT[2] = v4; RH[2] = w4;
                    RT[3] = v3; RH[3] = w3;
                    RT[4] = v2; RH[4] = w2;
                    RT[5] = t1; RH[5] = t2;
                    Close = G8 - C(v5, t2);
                    /* The same two tests as in the head view; the next
                       step would add an arc out of the new open tail
                       v5. */
                    if (Close <= 0 && G8 <= BestOpen)
                        continue;
                    if (Close <= 0 &&
                        (G8 <= 0 || G8 - Precision < LookaheadOut[v5->Id]))
                        continue;
                    if (Close > 0) {
                        ReconnectChain(RT, RH, 5);
                        *Gain = Close;
                        if (Improvement(Gain, t1, t2))
                            return IMPROVING_STEP;
                    }
                    if (G8 > BestOpen) {
                        BestOpen = G8;
                        BestClose = Close;
                        BestAnchor = v5;
                        for (i = 1; i <= 5; i++) {
                            BestCT[i] = RT[i];
                            BestCH[i] = RH[i];
                        }
                    }
                }
            }
        }
    }

    /* No closed exchange improves. Execute the best continuation, if
       there is one, and mark its five added arcs for AddedByChain. */
  Done:
    if (!BestAnchor)
        return NO_STEP;
    ReconnectChain(BestCT, BestCH, 5);
    for (i = 1; i < 5; i++)
        MarkAddedArc(BestCT[i + 1], BestCH[i]);
    MarkAddedArc(BestCT[1], BestCH[5]);
    RankAfterPush();
    *Anchor = BestAnchor;
    *Delta = BestClose;
    return CHAIN_STEP;
}

/* Largest number of tour positions that each of the two walks of
   NonSequentialMove visits for one split of the tour. */
#define NONSEQ_WALK_MAX 1000

/* ON_PATH(a, b, c) is true if the node b lies on the tour path from a
   to c, both end nodes included. The ranks must be current. */
#define ON_PATH(a, b, c)\
    ((a)->Rank <= (c)->Rank ?\
     (b)->Rank >= (a)->Rank && (b)->Rank <= (c)->Rank :\
     (b)->Rank >= (a)->Rank || (b)->Rank <= (c)->Rank)

/*
 * NonSequentialMove searches for an improving non-sequential 4-exchange that
 * removes the anchor arc t1->t2. t2 must be SUC(t1), and *G0 is the cost
 * of the anchor arc. The function is the counterpart of Gain23 in LKH-3.
 * LinKernighan calls it for every tour arc once the sequential moves are
 * exhausted.
 *
 * For each t4 in the out-list of t1, with t3 = PRED(t4): removing t1->t2
 * and t3->t4 and adding t1->t4 and t3->t2 splits the tour into the two
 * cycles C1 = t2..t3 and C2 = t4..t1, with gain G3. The cycles are
 * joined again by removing one arc of each, t5->t6 of C1 and t7->t8 of
 * C2, and adding t5->t8 and t7->t6. Every such pair of arcs gives one
 * tour. Two families of pairs are tried:
 *
 *   - if G3 > 0 (the rule of Gain23: only a split with positive gain is
 *     joined at an arbitrary place): t5 walks along C1 from t2, and t8
 *     is taken from the out-list of t5; then t7 walks along C2 from t4,
 *     and t6 is taken from the out-list of t7. Each walk visits at most
 *     NONSEQ_WALK_MAX positions;
 *   - whatever the sign of G3: the four pairs in which t5->t6 is the arc
 *     into PRED(t3) or the arc out of SUC(t2), and t7->t8 is the arc
 *     into PRED(t1) or the arc out of SUC(t4).
 *
 * The first exchange with positive gain is executed (Reconnect4opt) and
 * submitted to Improvement. If it is accepted, the function returns with
 * the gain in *Gain, and the caller commits the exchange. Otherwise the
 * tour is unchanged and *Gain is 0.
 */
void NonSequentialMove(Node *t1, Node *t2, long long *G0, long long *Gain)
{
    Node *t3, *t4, *t5, *t6, *t7, *t8, *t6Old = 0, *t7Old = 0;
    Candidate *Nt1, *Ng;
    long long G1, G3, G4;
    int Case56, Case78, Walked;

    /* For each t4 in the out-list of t1, the second removed arc is
       t3->t4 and the first added arc is the candidate arc t1->t4. */
    for (Nt1 = t1->CandidateSet; (t4 = Nt1->To); Nt1++) {
        /* t4 == t2 would add the arc that was removed. */
        if (t4 == t2)
            continue;
        t3 = t4->Pred;
        /* t3 == t2 would make the cycle C1 the single node t2. */
        if (t3 == t2)
            continue;

        /* Gain after removing t1->t2 (in *G0) and t3->t4 and adding
           t1->t4. */
        G1 = *G0 - C(t1, t4) + C(t3, t4);

        /* G3 is the gain of the split: G1 less the cost of the arc t3->t2
           that closes the cycle C1 = t2..t3. The arc t1->t4 closes the
           other cycle, C2 = t4..t1. */
        G3 = G1 - C(t3, t2);

        /* A split with positive gain is joined at an arbitrary place. A
           node lies on C1 exactly when it lies on the path from t2 to t3
           of the tour as it was before the split. */
        if (G3 > 0) {
            /* First walk: t5->t6 runs over the arcs of C1, from t2 on.
               t8 comes from the out-list of t5, so that the added arc
               t5->t8 is a candidate arc. */
            Walked = 0;
            for (t5 = t2; t5 != t3; t5 = t6) {
                if (++Walked > NONSEQ_WALK_MAX)
                    break;
                t6 = SUC(t5);
                G4 = G3 + C(t5, t6);
                for (Ng = t5->CandidateSet; (t8 = Ng->To); Ng++) {
                    /* t8 must lie on C2, and t8 == t4 would remove the
                       arc t3->t4 a second time. */
                    if (t8 == t4 || ON_PATH(t2, t8, t3))
                        continue;
                    t7 = t8->Pred;
                    *Gain = G4 + C(t7, t8) - C(t5, t8) - C(t7, t6);
                    if (*Gain > 0) {
                        Reconnect4opt(t1, t2, t3, t4, t5, t6, t7, t8);
                        if (Improvement(Gain, t1, t2))
                            return;
                    }
                }
            }
            /* Second walk: t7->t8 runs over the arcs of C2, from t4 on.
               t6 comes from the out-list of t7, so that the added arc
               t7->t6 is a candidate arc. */
            Walked = 0;
            for (t7 = t4; t7 != t1; t7 = t8) {
                if (++Walked > NONSEQ_WALK_MAX)
                    break;
                t8 = SUC(t7);
                G4 = G3 + C(t7, t8);
                for (Ng = t7->CandidateSet; (t6 = Ng->To); Ng++) {
                    /* t6 must lie on C1, and t6 == t2 would remove the
                       arc t1->t2 a second time. */
                    if (t6 == t2 || !ON_PATH(t2, t6, t3))
                        continue;
                    t5 = t6->Pred;
                    *Gain = G4 + C(t5, t6) - C(t5, t8) - C(t7, t6);
                    if (*Gain > 0) {
                        Reconnect4opt(t1, t2, t3, t4, t5, t6, t7, t8);
                        if (Improvement(Gain, t1, t2))
                            return;
                    }
                }
            }
        }

        /* Whatever the sign of G3, try the four joins near the split
           points. Each cycle needs at least three nodes, so that the
           two arcs considered on it lie on it. */
        if (t3 == t2->Suc || t4->Suc == t1)
            continue;
        for (Case56 = 1; Case56 <= 2; Case56++) {
            if (Case56 == 1) {
                /* t5->t6 is the arc into PRED(t3). */
                t6 = t3->Pred;
                t5 = t6->Pred;
                t6Old = t6;
            } else {
                /* t5->t6 is the arc out of SUC(t2). */
                t5 = t2->Suc;
                t6 = t5->Suc;
                if (t6 == t6Old)    /* the same arc as in case 1 */
                    break;
            }
            G4 = G3 + C(t5, t6);
            for (Case78 = 1; Case78 <= 2; Case78++) {
                if (Case78 == 1) {
                    /* t7->t8 is the arc into PRED(t1). */
                    t8 = t1->Pred;
                    t7 = t8->Pred;
                    t7Old = t7;
                } else {
                    /* t7->t8 is the arc out of SUC(t4). */
                    t7 = t4->Suc;
                    t8 = t7->Suc;
                    if (t7 == t7Old)    /* the same arc as in case 1 */
                        break;
                }
                /* Gain of the complete 4-exchange. */
                *Gain = G4 + C(t7, t8) - C(t5, t8) - C(t7, t6);
                if (*Gain > 0) {
                    Reconnect4opt(t1, t2, t3, t4, t5, t6, t7, t8);
                    if (Improvement(Gain, t1, t2))
                        return;
                }
            }
        }
    }

    *Gain = 0;
}

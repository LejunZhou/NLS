#include "Segment.h"
#include "LKH.h"

/*
 * Moves.c -- the moves of the constrained core.
 *
 * SearchMoves searches the moves that remove the anchor arc t1->t2,
 * t2 = SUC(t1), and stops at the first one that is accepted (first
 * improvement). Every move keeps all tour segments in their direction
 * and is executed by a reconnection of Reconnect.c. Gains are computed
 * with C() from the arcs that a move removes and adds. The move
 * families, in the order in which they are tried:
 *
 * 1. Relocation of one node. t2 is taken out and inserted between t5
 *    and t6: remove t1->t2, t2->SUC(t2), t5->t6 and add t1->SUC(t2),
 *    t5->t2, t2->t6. t6 runs over the out-list of t2.
 *
 * 2. Directed 3-opt. Remove t1->t2, t3->t4, t5->t6 and add t1->t4,
 *    t3->t6, t5->t2. t4 runs over the out-list of t1, with
 *    t3 = PRED(t4), and t6 over the out-list of t3, with t5 = PRED(t6).
 *    The third added arc, t5->t2, is determined by the other two. The
 *    result is a tour if and only if t5 is not on the path t2 .. t3.
 *
 * 3. Patching of two cycles, the directed counterpart of LKH's Gain23
 *    and of its non-sequential 4-opt move, for every pair (t3, t4) of
 *    family 2. Removing t1->t2, t3->t4 and adding t1->t4, t3->t2 splits
 *    the tour into the cycles C1 = t2 .. t3 and C2 = t4 .. t1. Removing
 *    one more arc from each, t5->t6 from C1 and t7->t8 from C2, and
 *    adding t5->t8, t7->t6 joins them into one tour, whichever two arcs
 *    are taken. The four removed arcs form a non-sequential move.
 *    (a) If the split alone has a positive gain, every arc of the path
 *        t2 .. t3 is tried as t5->t6 with t8 from the out-list of t5,
 *        and every arc of the path t4 .. t1 as t7->t8 with t6 from the
 *        out-list of t7.
 *    (b) In any case, the four patches with t5->t6 the arc that ends
 *        at PRED(t3) or the arc that starts at SUC(t2), and t7->t8 the
 *        arc that ends at PRED(t1) or the arc that starts at SUC(t4).
 *
 * 4. Sequential chains with closes at depths 3 and 5. The chain holds
 *    the removed arcs CT[i]->CH[i], i = 1, 2, ..., starting with the
 *    anchor arc. A step takes a node w from the in-list of the open
 *    head CH[i], adds w->CH[i] and removes w->SUC(w), which makes
 *    SUC(w) the next open head. A chain is extended only while its gain
 *    stays positive, and it is closed by adding t1->CH[d].
 *
 * In all families the arcs that come from a candidate list are arcs
 * that the move adds, taken in their direction: an out-list supplies
 * the head of an added arc, an in-list its tail.
 *
 * Constraints act through the acceptance test alone (Improvement.c). A
 * move whose gain is positive is submitted to the test. While the tour
 * is infeasible, the relocations, the 3-opt moves, the fixed patches
 * 3(b) and the chain closes are submitted whatever their gain (repair
 * mode, see SearchMovesWith); the sweeps 3(a) and the inner steps of a
 * chain keep their gain tests. Two devices avoid most of the work of a
 * submission without changing its outcome: the capacity filter and the
 * virtual evaluation, both described below.
 *
 * ChainStep, at the end of the file, is the step function of the move
 * chains of LinKernighan.
 */

/*
 * The single-cycle test of a chain close.
 *
 * A chain of depth d has removed the arcs CT[i]->CH[i], i = 1..d, and
 * added CT[i+1]->CH[i], i = 1..d-1; the close adds CT[1]->CH[d]. The
 * removed arcs cut the tour into d segments, each from a head CH[i] to
 * the next tail along the tour. In the new ring the segment that ends at
 * the tail CT[j] is followed by the segment that starts at CH[j-1], or
 * at CH[d] if j = 1. The result is a tour if and only if this successor
 * map of the segments is a single cycle of length d, which depends only
 * on the order in which the tails CT[2..d] follow CT[1] along the tour.
 *
 * The order is read from the ranks: RelPos(N, t1->Rank) is the number of
 * steps from t1 to N along the tour. Ranks change only when a move is
 * accepted, and the search returns then, so each value is computed once
 * per level of the chain.
 *
 *   d = 3   One of the two orders gives a tour: CT[3] before CT[2].
 *
 *   d = 5   8 of the 24 orders give a tour. Let a, b, c be the values of
 *           CT[2], CT[3], CT[4]. CT[5] can fall into four slots,
 *           numbered by how many of CT[2..4] precede it.
 *           CLOSE5_SLOTS(a, b, c) is the set of the slots that give a
 *           tour, as a 4-bit mask:
 *             order of CT[2..4]  2,3,4  2,4,3  3,2,4  3,4,2  4,2,3  4,3,2
 *             slots              none   0      0,1,2  1      2      0,2
 *           CLOSE5_SLOT_OK(m, a, b, c, e) tests the slot of a tail with
 *           value e against the mask m. A chain of depth 4 whose mask is
 *           empty is not extended.
 *
 *   even d  No order gives a tour. The successor map is the product of
 *           two cycles of length d, one from the order of the segments
 *           along the tour and one from the order of the chain, and so
 *           it is an even permutation; a single cycle of even length is
 *           odd. The chain therefore has no close at depth 4. (Depth 2
 *           is the split into two cycles that family 3 patches.)
 */
static inline int RelPos(const Node *N, int r0)
{
    int x = N->Rank - r0;
    return x + (Dimension & -(x < 0));
}
/* The six slot masks of the table above, 4 bits each, indexed by the
   bits (b < a), (c < a), (c < b) of the order of CT[2..4]. */
#define CLOSE5_MASKS 0x54012070u
#define CLOSE5_SLOTS(a, b, c)                                           \
    (CLOSE5_MASKS >> 4 * ((unsigned) ((b) < (a)) |                      \
                          (unsigned) ((c) < (a)) << 1 |                 \
                          (unsigned) ((c) < (b)) << 2) & 0xFu)
#define CLOSE5_SLOT_OK(m, a, b, c, e)                                   \
    ((m) >> (((a) <= (e)) + ((b) <= (e)) + ((c) <= (e))) & 1u)

/* BETWEEN(a, b, c) on ranks: 1 if the node of rank rb lies on the tour
   path from the node of rank ra to the node of rank rc, ends included. */
#define RANK_BETWEEN(ra, rb, rc)                                        \
    ((ra) <= (rc) ? (rb) >= (ra) && (rb) <= (rc)                        \
                  : (rb) >= (ra) || (rb) <= (rc))

/* Bound memo of the depth-5 close loop (see SearchMovesWith).
   Close5MemoBound[Id] is valid in the current call of SearchMoves if
   Close5MemoStamp[Id] == Close5MemoCall. The counter is unsigned, so
   its wrap-around is defined; the stamps are cleared when it wraps. */
static unsigned *Close5MemoStamp = 0, Close5MemoCall = 0;
static long long *Close5MemoBound = 0;

/*
 * The capacity filter.
 *
 * On an instance with a capacity constraint most submitted moves are
 * rejected because they overload a route. The filter recognizes such
 * moves from the route cache of the committed tour (Penalty_BuildRouteCache
 * in Penalty.c) before they are applied.
 *
 * Segments. A move removes k arcs with distinct tails. They cut the
 * committed tour into k segments, each from the head of a removed arc
 * to the tail of the next one, and the new ring is these segments in
 * another order, which the move family fixes. CapFilter receives the
 * segments in the order of the new ring: segment s runs from sH[s] to
 * sT[s] along the committed tour, and the added arcs are
 * sT[s]->sH[s+1], cyclically.
 *
 * Junction routes. A route of the new ring that contains an added arc is
 * called a junction route. It starts at the last depot node of a segment
 * that holds a depot node, goes on to the end of that segment, through
 * the following segments that hold none, and into the next segment that
 * holds one, up to its first depot node. Every other route of the new
 * ring lies inside one segment: it is a route of the committed tour,
 * unchanged, and keeps its cached penalty. The committed routes that are
 * not kept are those that contain the tail of a removed arc, the
 * affected routes. Each junction route starts at the depot node of one
 * affected route, and together they hold the same customers.
 *
 * Bound. Let CP be the penalty of the committed tour, Y the cached
 * penalty of the affected routes, and X the sum over the junction routes
 * of max(0, load - Capacity), where load is the total demand of the
 * route. Demands are nonnegative, so X counts the excess at the last
 * customer of each junction route, which is one part of their capacity
 * term. The penalty of the candidate is CP - Y plus the penalty of the
 * junction routes, hence at least CP - Y + X. Improvement() accepts a
 * move if and only if its penalty is below CP, or equal to CP with a
 * positive gain. The move is therefore certain to be rejected if X > Y,
 * or if X == Y and the gain is not positive. If a positive X passes
 * this test, the exact capacity term XP of the junction routes is
 * computed (CapExcessJunction) and the test is repeated with XP in
 * place of X. If CP == 0, every cached penalty is 0 and only moves with
 * a positive gain are submitted, so the test is whether a junction
 * route is overloaded.
 *
 * A filtered move. Not applying a move that Improvement() would reject
 * leaves the state that applying, rejecting and undoing it leaves: the
 * ring, MoveStack, the ranks and the caches are as before, and
 * SUBMIT_MOVE sets CurrentGain, *Gain and PenaltyGain as Improvement()
 * does on a reject. The one difference is the route at which the next
 * capacity walk of Penalty() starts, which does not affect its result.
 *
 * Hand-over. For a move that passes, the filter knows the capacity term
 * of the candidate: CapTermTotal, minus the capacity terms of the affected
 * routes, plus XP (or 0 if no junction route is overloaded). It leaves
 * this value in CapTermKnown, and Penalty() uses it in place of its
 * capacity walk.
 *
 * The filter is used when the cache is valid and no move is pending
 * (CapCacheValid && Moves == 0, tested once per call of SearchMoves).
 * CapCacheValid implies a capacity constraint, no pickup and delivery,
 * nonnegative demands and, with time windows, exact integer time
 * arithmetic (see Penalty_BuildRouteCache). SearchMovesWith is compiled
 * twice, with and without the filter, so that the other instances do
 * not pay for its tests.
 */

/* The capacity term of the customers at the positions x .. y of one
   committed route (x <= y), when the load of the new route in front of
   position x is O. Position c contributes max(0, RouteLoad[c] - th)
   with th = Capacity - O + RouteLoad[x - 1]. RouteLoad does not decrease
   along a route, so the positions that contribute are lo .. y for some
   lo, found by binary search, and their sum is taken from
   RouteLoadSum. */
static inline long long CapExcessRun(int x, int y, long long O)
{
    long long th = (long long) Capacity - O + RouteLoad[x - 1];
    int lo, hi;

    if (RouteLoad[y] <= th)
        return 0;
    lo = x;
    hi = y;
    while (lo < hi) {       /* first c in [x..y] with RouteLoad[c] > th */
        int mid = (lo + hi) >> 1;
        if (RouteLoad[mid] > th)
            hi = mid;
        else
            lo = mid + 1;
    }
    return (RouteLoadSum[y] - RouteLoadSum[lo - 1])
        - (long long) (y - lo + 1) * th;
}

/* 1 if the segment from h to t contains a depot node: it runs past the
   Depot (position 0), or its two ends are in different routes.
   RouteAsHead of a depot node is one less than the number of its route,
   so a segment that starts at a depot node always qualifies. */
#define SEG_HOLDS_DEPOT(h, t)                                           \
    ((h)->RoutePos > (t)->RoutePos || (h)->RouteAsHead != (t)->Route)

/* The capacity term of all junction routes, for the segment list of
   CapFilter. The walk starts at the last depot node of the first
   segment that holds one and goes once around the new ring. O is the
   load of the junction route that is open. */
static long long CapExcessJunction(Node *const *sH, Node *const *sT, int k)
{
    int s, s0, step, x, y;
    long long O = 0, XP = 0;

    for (s0 = 0; s0 < k; s0++)
        if (SEG_HOLDS_DEPOT(sH[s0], sT[s0]))
            break;
    x = RouteStart[sT[s0]->Route] + 1;  /* open at s0's last depot node */
    y = sT[s0]->RoutePos;
    if (x <= y) {
        XP += CapExcessRun(x, y, O);
        O += RouteLoad[y];
    }
    for (step = 1; step <= k; step++) {
        const Node *h, *t;
        s = s0 + step;
        if (s >= k)
            s -= k;
        h = sH[s];
        t = sT[s];
        if (SEG_HOLDS_DEPOT(h, t)) {
            if (!h->DepotId)            /* prefix: h .. end of its route */
                XP += CapExcessRun(h->RoutePos,
                                   RouteStart[h->Route + 1] - 1, O);
            if (step == k)
                break;
            O = 0;                      /* open at t's route start */
            x = RouteStart[t->Route] + 1;
            y = t->RoutePos;
            if (x <= y) {
                XP += CapExcessRun(x, y, O);
                O += RouteLoad[y];
            }
        } else {                        /* depot-free segment */
            x = h->RoutePos;
            y = t->RoutePos;
            XP += CapExcessRun(x, y, O);
            O += RouteLoad[y] - RouteLoad[x - 1];
        }
    }
    return XP;
}

/* Returns 1 if Improvement() is certain to reject the move whose
   segments, in the order of the new ring, are sH[s] .. sT[s], s < k, and
   whose gain is Gain. Otherwise returns 0 and leaves the capacity term
   of the candidate in CapTermKnown for the call of Penalty() that follows.
   L is the load of the junction route that is open. Lead is the load
   met before the first depot node; it belongs to the junction route
   that the last segment with a depot node opens, since the ring is
   cyclic. Y and YC sum the cached penalty and its capacity part over the
   affected routes. */
static inline int CapFilter(Node *const *sH, Node *const *sT, int k,
                            long long Gain)
{
    int s, first = 1;
    long long L = 0, Lead = 0, X = 0, Y = 0, YC = 0;

    if (CurrentPenalty == 0) {
        for (s = 0; s < k; s++) {
            const Node *h = sH[s], *t = sT[s];
            if (SEG_HOLDS_DEPOT(h, t)) {
                L += h->DemandToEnd;          /* close the open route */
                if (first) {
                    Lead = L;
                    first = 0;
                } else if (L > Capacity)
                    return 1;
                L = t->DemandFromStart; /* open at its last depot node */
            } else
                L += t->DemandFromStart - h->DemandFromStart + h->Demand;
        }
        if (L + Lead > Capacity || Gain <= 0)
            return 1;
        CapTermKnown = 0;
        return 0;
    }
    for (s = 0; s < k; s++) {
        const Node *h = sH[s], *t = sT[s];
        if (SEG_HOLDS_DEPOT(h, t)) {
            L += h->DemandToEnd;
            if (first) {
                Lead = L;
                first = 0;
            } else if (L > Capacity)
                X += L - Capacity;
            L = t->DemandFromStart;
            Y += RoutePenalty[t->Route];
            YC += RouteCapTerm[t->Route];
        } else
            L += t->DemandFromStart - h->DemandFromStart + h->Demand;
    }
    L += Lead;
    if (L > Capacity)
        X += L - Capacity;
    if (X > Y || (X == Y && Gain <= 0))
        return 1;
    if (X == 0)
        CapTermKnown = CapTermTotal - YC;    /* no junction route overloads */
    else {
        long long XP = CapExcessJunction(sH, sT, k),
            LB = CurrentPenalty - Y + XP;
        if (LB > CurrentPenalty || (LB == CurrentPenalty && Gain <= 0))
            return 1;
        CapTermKnown = CapTermTotal - YC + XP;
    }
    return 0;
}

/* The filter for the families with three removed arcs. Their segments
   S0, S1, S2, in the order of the committed tour, appear in the new ring
   in the order S0, S2, S1:
     relocation  S0 = t2 .. t2      S1 = SUC(t2) .. t5   S2 = t6 .. t1
     3-opt       S0 = t2 .. t3      S1 = t4 .. t5        S2 = t6 .. t1
     chain, d=3  S0 = CH[1]..CT[3]  S1 = CH[3]..CT[2]    S2 = CH[2]..CT[1]
   The arguments are the ends of S0, S2, S1, in this order. */
static inline int CapFilter3(Node *h0, Node *t0, Node *h2, Node *t2_,
                             Node *h1, Node *t1_, long long g)
{
    Node *sH[3], *sT[3];
    sH[0] = h0; sT[0] = t0;
    sH[1] = h2; sT[1] = t2_;
    sH[2] = h1; sT[2] = t1_;
    return CapFilter(sH, sT, 3, g);
}

/* The filter for the patching moves (family 3). Their segments
   A = t2 .. t5, B = t6 .. t3, C = t4 .. t7, D = t8 .. t1, in the order
   of the committed tour, appear in the new ring in the order A, D, C,
   B. */
static inline int CapFilter4(Node *t1, Node *t2, Node *t3, Node *t4,
                             Node *t5, Node *t6, Node *t7, Node *t8,
                             long long g)
{
    Node *sH[4], *sT[4];
    sH[0] = t2; sT[0] = t5;
    sH[1] = t8; sT[1] = t1;
    sH[2] = t4; sT[2] = t7;
    sH[3] = t6; sT[3] = t3;
    return CapFilter(sH, sT, 4, g);
}

/* The segments of a depth-5 close in the order of the new ring, for each
   of the 8 orders of the tails that give a tour. Segment i of entry
   [code] runs from CH[h[i]] to CT[t[i]]. The code is CLOSE5_ORDER(a, b, c,
   e) for the RelPos values of CT[2..5]: bit by bit, whether CT[j]
   precedes CT[i] for the pairs (i, j) = (2,3) (2,4) (3,4) (2,5) (3,5)
   (4,5), lowest bit first. The comment of an entry gives the order of
   the chain indices along the tour. All other entries are zero. */
static const struct {
    unsigned char h[5], t[5];
} Close5Segments[64] = {
    [15] = { { 1, 3, 4, 2, 5 }, { 4, 5, 3, 1, 2 } },   /* order 1,4,3,5,2 */
    [22] = { { 1, 3, 5, 2, 4 }, { 4, 1, 3, 5, 2 } },   /* order 1,4,2,5,3 */
    [33] = { { 1, 2, 4, 5, 3 }, { 3, 5, 1, 4, 2 } },   /* order 1,3,2,5,4 */
    [41] = { { 1, 2, 3, 4, 5 }, { 3, 4, 5, 1, 2 } },   /* order 1,3,5,2,4 */
    [43] = { { 1, 2, 5, 3, 4 }, { 3, 1, 4, 5, 2 } },   /* order 1,3,5,4,2 */
    [57] = { { 1, 4, 5, 2, 3 }, { 5, 1, 3, 4, 2 } },   /* order 1,5,3,2,4 */
    [60] = { { 1, 4, 2, 3, 5 }, { 5, 3, 4, 1, 2 } },   /* order 1,5,2,4,3 */
    [63] = { { 1, 4, 2, 5, 3 }, { 5, 3, 1, 4, 2 } },   /* order 1,5,4,3,2 */
};
#define CLOSE5_ORDER(a, b, c, e)                                           \
    ((unsigned) ((b) < (a)) | (unsigned) ((c) < (a)) << 1 |             \
     (unsigned) ((c) < (b)) << 2 | (unsigned) ((e) < (a)) << 3 |        \
     (unsigned) ((e) < (b)) << 4 | (unsigned) ((e) < (c)) << 5)

static inline int CapFilter5(Node **CT, Node **CH, unsigned code, long long g)
{
    int i;
    Node *sH[5], *sT[5];
    if (!Close5Segments[code].h[0])
        return 0;               /* not an order that gives a tour */
    for (i = 0; i < 5; i++) {
        sH[i] = CH[Close5Segments[code].h[i]];
        sT[i] = CT[Close5Segments[code].t[i]];
    }
    return CapFilter(sH, sT, 5, g);
}

/*
 * Virtual evaluation.
 *
 * On an instance with time windows and neither capacity nor pickup and
 * delivery, Penalty() reads the successors of a candidate only in the
 * cached time-window walk, and that walk needs no more than the new
 * successors of the rewired tails (Penalty.c). A move is then evaluated
 * without being applied. VIRTUAL3, VIRTUAL4 or VIRTUAL5 list the tails
 * of its added arcs with their new successors; VirtualEval calls
 * Penalty() for this virtual candidate and makes the test of
 * Improvement(). A rejected move has written nothing but the values
 * that Improvement() writes on a reject. An accepted move is applied by
 * its reconnection, and AcceptVirtualMove then does what Improvement()
 * does on an accept.
 *
 * The penalty obtained in this way is the one that Penalty() returns
 * for the applied move, because an applied move with no other move
 * pending is evaluated by the same cached walk. How the cached walk
 * relates to the plain walk is stated in Penalty.c.
 */
static inline int VirtualEval(long long *Gain, long long *NewP)
{
    long long NewPenalty;
    CurrentGain = *Gain;
    VirtualOn = 1;
    NewPenalty = Penalty();
    VirtualOn = 0;
    if (NewPenalty <= CurrentPenalty &&
        (NewPenalty < CurrentPenalty || CurrentGain > 0)) {
        *NewP = NewPenalty;
        return 1;
    }
    *Gain = PenaltyGain = 0;
    return 0;
}
static inline void AcceptVirtualMove(long long NewPenalty)
{
    PenaltyGain = CurrentPenalty - NewPenalty;
    RenumberRanks();
    Penalty_BuildTwCache();
    Penalty_BuildRouteCache(NewPenalty);
}
#define VIRTUAL3(a, x, b, y, c, z)                                      \
    (VirtualCount = 3,                                                  \
     VirtualTail[0] = (a), VirtualSuc[0] = (x),                         \
     VirtualTail[1] = (b), VirtualSuc[1] = (y),                         \
     VirtualTail[2] = (c), VirtualSuc[2] = (z))
#define VIRTUAL4(a, x, b, y, c, z, d, w)                                \
    (VirtualCount = 4,                                                  \
     VirtualTail[0] = (a), VirtualSuc[0] = (x),                         \
     VirtualTail[1] = (b), VirtualSuc[1] = (y),                         \
     VirtualTail[2] = (c), VirtualSuc[2] = (z),                         \
     VirtualTail[3] = (d), VirtualSuc[3] = (w))
#define VIRTUAL5(a, x, b, y, c, z, d, w, e, v)                          \
    (VirtualCount = 5,                                                  \
     VirtualTail[0] = (a), VirtualSuc[0] = (x),                         \
     VirtualTail[1] = (b), VirtualSuc[1] = (y),                         \
     VirtualTail[2] = (c), VirtualSuc[2] = (z),                         \
     VirtualTail[3] = (d), VirtualSuc[3] = (w),                         \
     VirtualTail[4] = (e), VirtualSuc[4] = (v))

/*
 * SUBMIT_MOVE submits one move to the acceptance test.
 *   skip     the call of the capacity filter for the move; evaluated
 *            only in the instance of SearchMovesWith that has the filter
 *            (WithCapFilter)
 *   apply    the reconnection that applies the move
 *   virtual  the VIRTUAL macro that describes the move
 * If the filter proves that the move would be rejected, the macro writes
 * what Improvement() writes on a reject. Otherwise the move is
 * evaluated, virtually if UseVirtual is set, else by applying it and
 * calling Improvement(). If the move is accepted, the macro returns from
 * SearchMovesWith with the move applied; if not, the enumeration goes on
 * with the tour unchanged.
 */
#define SUBMIT_MOVE(skip, apply, virtual)                               \
    do {                                                                \
        if (WithCapFilter && (skip)) {                                  \
            CurrentGain = *Gain;                                        \
            *Gain = PenaltyGain = 0;                                    \
        } else if (UseVirtual) {                                        \
            long long NewP_;                                            \
            virtual;                                                    \
            if (VirtualEval(Gain, &NewP_)) {                            \
                apply;                                                  \
                AcceptVirtualMove(NewP_);                               \
                return;                                                 \
            }                                                           \
        } else {                                                        \
            apply;                                                      \
            if (Improvement(Gain, t1, t2))                              \
                return;                                                 \
        }                                                               \
    } while (0)

/*
 * The search from one anchor; see the head of the file for the moves.
 * t2 must be SUC(t1). *G0 is the gain of removing t1->t2; when
 * LinKernighan extends a chain of moves, it also contains the gain of
 * the chain so far.
 *
 * On return either a move has been accepted and is applied, *Gain is
 * its gain and PenaltyGain the amount by which it lowers the penalty
 * (one of the two is positive), or the tour is unchanged and both are 0.
 *
 * WithCapFilter is a constant in each of the two instances that
 * SearchMoves calls: 1 for the instance with the capacity filter.
 */
static inline __attribute__((always_inline))
void SearchMovesWith(Node *t1, Node *t2, long long *G0, long long *Gain,
                     const int WithCapFilter)
{
    Node *t3, *t4, *t5, *t6, *t7, *t8, *t2s, *t6Old = 0, *t7Old = 0;
    Node *CT[6], *CH[6], *w;
    Candidate *Nt2, *Nt1, *Nt3, *Nc2, *Nc3, *Nc4, *Nc5, *Ng;
    long long G1, G3, G4, GC2, GC3, GC4;
    int Case56, Case78;
    /* The gain that a move must exceed to be submitted outside repair
       mode. The search is first improvement, so the value stays 0. */
    long long BestGain = 0;
    /* Repair mode. While the tour violates a constraint
       (CurrentPenalty > 0), every move of families 1, 2 and 3(b) and
       every close of a chain is submitted, whatever its gain, and
       Improvement() keeps the moves that lower the penalty, or leave it
       unchanged and lower the cost. The search may thus pay length to
       remove a violation. The sweeps 3(a) submit moves of positive gain
       only, and a chain is extended only while its gain is positive, in
       this mode too. On a feasible tour only moves of positive gain are
       submitted, as none of the others could be accepted. LKH-3 has the
       same rule (it keeps a move if Gain > 0 or PenaltyGain > 0). The
       descent terminates in either mode: each accepted move lowers the
       pair (penalty, cost) lexicographically, and both are integers
       bounded from below. */
    const int Repair = (Capacity > 0 || TimeWindowsUsed
                        || PickupDeliveryUsed)
                       && CurrentPenalty > 0;
    /* The rank of t2. Ranks change only when a move is accepted, and
       the function returns then. */
    const int Rank2 = t2->Rank;
    /* Virtual evaluation is used when no move is pending and the
       time-window term is the only term of the penalty: no capacity,
       and Penalty_VirtualOK() for the rest. The instance with the
       capacity filter never uses it; the test folds to 0 there. */
    const int UseVirtual = !WithCapFilter && Capacity == 0 && Moves == 0 &&
        Penalty_VirtualOK();

    /* 1. Relocation of t2: remove t1->t2, t2->t2s, t5->t6 and add
       t1->t2s, t5->t2, t2->t6. This is the 3-opt move of family 2 with
       t3 == t2, which the loops of family 2 do not produce. Every arc
       t5->t6 other than t2->t2s gives a tour. */
    t2s = SUC(t2);                    /* also used by family 2 */
    G1 = *G0 + C(t2, t2s) - C(t1, t2s);
    for (Nt2 = t2->CandidateSet; (t6 = Nt2->To); Nt2++) {
        /* t5->t6 would be the arc t2->t2s, which is removed already */
        if (t6 == t2s)
            continue;
        t5 = t6->Pred;
        *Gain = G1 + C(t5, t6) - C(t5, t2) - C(t2, t6);
        if (*Gain > BestGain || Repair) {
            SUBMIT_MOVE(CapFilter3(t2, t2, t6, t1, t2s, t5, *Gain),
                        Reconnect3opt(t1, t2, t2, t2s, t5, t6),
                        VIRTUAL3(t1, t2s, t2, t6, t5, t2));
        }
    }

    /* 2. and 3. t4 runs over the out-list of t1, so that t1->t4 is an
       added arc; t3 = PRED(t4). */
    for (Nt1 = t1->CandidateSet; (t4 = Nt1->To); Nt1++) {
        /* t3->t4 would be the anchor arc */
        if (t4 == t2)
            continue;
        t3 = t4->Pred;
        /* t3 == t2 is the relocation of t2, family 1 */
        if (t3 == t2)
            continue;

        /* Gain so far: t1->t2 (in *G0) and t3->t4 removed, t1->t4
           added */
        G1 = *G0 - C(t1, t4) + C(t3, t4);
        /* BETWEEN(t2, x, t3) is RANK_BETWEEN(Rank2, x->Rank, Rank3) */
        const int Rank3 = t3->Rank;

        /* 2. Directed 3-opt. t6 runs over the out-list of t3, so that
           t3->t6 is an added arc; t5 = PRED(t6). The third added arc
           is t5->t2. */
        for (Nt3 = t3->CandidateSet; (t6 = Nt3->To); Nt3++) {
            /* Excluded: t6 == t4 (t5->t6 would be the removed arc
               t3->t4), t6 == t2 (it would be the anchor arc) and
               t6 == t2s (t5 == t2: the move would add t2->t2). */
            if (t6 == t4 || t6 == t2 || t6 == t2s)
                continue;
            t5 = t6->Pred;
            /* The submission test is made here first, ahead of the
               test for a single cycle: it rejects most combinations
               before any rank is read. Neither test has a side effect,
               so their order does not matter for the result. */
            *Gain = G1 - C(t3, t6) + C(t5, t6) - C(t5, t2);
            if (!(*Gain > BestGain || Repair))
                continue;
            if (RANK_BETWEEN(Rank2, t5->Rank, Rank3))
                continue;
            if (*Gain > BestGain || Repair) {
                SUBMIT_MOVE(CapFilter3(t2, t3, t6, t1, t4, t5, *Gain),
                            Reconnect3opt(t1, t2, t3, t4, t5, t6),
                            VIRTUAL3(t1, t4, t3, t6, t5, t2));
            }
        }

        /* 3. Patching. G3 is the gain of the split into the cycles
           C1 = t2 .. t3 and C2 = t4 .. t1: G1 and the added arc
           t3->t2. */
        G3 = G1 - C(t3, t2);

        /* 3(a). If the split has a positive gain, every arc of the path
           t2 .. t3 is tried as t5->t6 with t8 from the out-list of t5,
           so that t5->t8 is an added arc, and then every arc of the
           path t4 .. t1 as t7->t8 with t6 from the out-list of t7, so
           that t7->t6 is one. LKH's Gain23 likewise patches only splits
           of positive gain.

           The two sweeps take O(n) steps for each t4, whereas all other
           families are bounded by the lengths of the candidate lists.
           They therefore submit moves of positive gain only, in repair
           mode too, and they are used on instances without time windows
           and on instances with both time windows and capacity, but not
           with time windows alone, and under pickup and delivery only
           without time windows and capacity (PDTSP). */
        if (G3 > 0 &&
            (!PickupDeliveryUsed || (!TimeWindowsUsed && Capacity <= 0)) &&
            (!TimeWindowsUsed || Capacity)) {
            for (t5 = t2; t5 != t3; t5 = t6) {
                t6 = SUC(t5);
                G4 = G3 + C(t5, t6);
                for (Ng = t5->CandidateSet; (t8 = Ng->To); Ng++) {
                    /* t8 must be on C2, and t7->t8 must not be t3->t4 */
                    if (t8 == t4 || RANK_BETWEEN(Rank2, t8->Rank, Rank3))
                        continue;
                    t7 = t8->Pred;
                    *Gain = G4 + C(t7, t8) - C(t5, t8) - C(t7, t6);
                    if (*Gain > BestGain) {
                        SUBMIT_MOVE(
                            CapFilter4(t1, t2, t3, t4, t5, t6, t7, t8, *Gain),
                            Reconnect4opt(t1, t2, t3, t4, t5, t6, t7, t8),
                            VIRTUAL4(t1, t4, t3, t2, t5, t8, t7, t6));
                    }
                }
            }
            for (t7 = t4; t7 != t1; t7 = t8) {
                t8 = SUC(t7);
                G4 = G3 + C(t7, t8);
                for (Ng = t7->CandidateSet; (t6 = Ng->To); Ng++) {
                    /* t6 must be on C1, and t5->t6 must not be t1->t2 */
                    if (t6 == t2 || !RANK_BETWEEN(Rank2, t6->Rank, Rank3))
                        continue;
                    t5 = t6->Pred;
                    *Gain = G4 + C(t5, t6) - C(t5, t8) - C(t7, t6);
                    if (*Gain > BestGain) {
                        SUBMIT_MOVE(
                            CapFilter4(t1, t2, t3, t4, t5, t6, t7, t8, *Gain),
                            Reconnect4opt(t1, t2, t3, t4, t5, t6, t7, t8),
                            VIRTUAL4(t1, t4, t3, t2, t5, t8, t7, t6));
                    }
                }
            }
        }

        /* 3(b). The four fixed patches. Each cycle needs at least three
           nodes for its two arcs to exist. */
        if (t3 == t2->Suc || t4->Suc == t1)
            continue;
        for (Case56 = 1; Case56 <= 2; Case56++) {
            if (Case56 == 1) {
                /* the arc of C1 that ends at PRED(t3) */
                t6 = t3->Pred;
                t5 = t6->Pred;
                t6Old = t6;
            } else {
                /* the arc of C1 that starts at SUC(t2) */
                t5 = t2->Suc;
                t6 = t5->Suc;
                if (t6 == t6Old)    /* the same arc as in case 1 */
                    break;
            }
            G4 = G3 + C(t5, t6);
            for (Case78 = 1; Case78 <= 2; Case78++) {
                if (Case78 == 1) {
                    /* the arc of C2 that ends at PRED(t1) */
                    t8 = t1->Pred;
                    t7 = t8->Pred;
                    t7Old = t7;
                } else {
                    /* the arc of C2 that starts at SUC(t4) */
                    t7 = t4->Suc;
                    t8 = t7->Suc;
                    if (t7 == t7Old)    /* the same arc as in case 1 */
                        break;
                }
                /* Full gain: removed t7->t8, added t5->t8, t7->t6 */
                *Gain = G4 + C(t7, t8) - C(t5, t8) - C(t7, t6);
                if (*Gain > BestGain || Repair) {
                    SUBMIT_MOVE(
                        CapFilter4(t1, t2, t3, t4, t5, t6, t7, t8, *Gain),
                        Reconnect4opt(t1, t2, t3, t4, t5, t6, t7, t8),
                        VIRTUAL4(t1, t4, t3, t2, t5, t8, t7, t6));
                }
            }
        }
    }

    /* 4. Sequential chain with closes at depths 3 and 5. CT[i]->CH[i]
       are the removed arcs, CH[i] = SUC(CT[i]). A step takes w from the
       in-list of the open head CH[i], adds w->CH[i] and removes
       w->SUC(w). The step is kept only if the gain of the chain after
       it (GC2, GC3, GC4) is positive, the gain criterion of Lin and
       Kernighan. Whether a close gives a tour is tested when the close
       is tried (the single-cycle test at the head of the file); the
       chain itself may pass through states that cannot be closed, as in
       LKH. w must not be a tail of the chain already, and
       w == PRED(head) would add the arc that the step removes.

       A close at depth 3 is a 3-opt move whose two chosen arcs come
       from in-lists; family 2 has the 3-opt moves whose chosen arcs
       come from out-lists. */
    const int Rank1 = t1->Rank;
    int Pos2 = 0, Pos3 = 0, Pos4 = 0;   /* RelPos of CT[2], CT[3], CT[4] */
    unsigned SlotMask = 0;              /* slot mask of the depth-4 state */
    CT[1] = t1;
    CH[1] = t2;
    if (!Close5MemoStamp) {
        Close5MemoStamp =
            (unsigned *) calloc(Dimension + 1, sizeof(unsigned));
        Close5MemoBound =
            (long long *) calloc(Dimension + 1, sizeof(long long));
        if (!Close5MemoStamp || !Close5MemoBound)
            eprintf("SearchMoves: out of memory");
    }
    if (++Close5MemoCall == 0) {    /* a new stamp; clear all on wrap */
        memset(Close5MemoStamp, 0, (Dimension + 1) * sizeof(unsigned));
        Close5MemoCall = 1;
    }
    for (Nc2 = t2->InCandidateSet; (w = Nc2->To); Nc2++) {
        if (w == t1 || w == t2->Pred)
            continue;
        GC2 = *G0 - C(w, t2) + C(w, SUC(w));
        if (GC2 <= 0)
            continue;
        CT[2] = w;
        CH[2] = SUC(w);
        Pos2 = RelPos(w, Rank1);
        for (Nc3 = CH[2]->InCandidateSet; (w = Nc3->To); Nc3++) {
            if (w == CH[2]->Pred || w == t1 || w == CT[2])
                continue;
            GC3 = GC2 - C(w, CH[2]) + C(w, SUC(w));
            if (GC3 <= 0)
                continue;
            CT[3] = w;
            CH[3] = SUC(w);
            /* close at depth 3 */
            Pos3 = RelPos(w, Rank1);
            if (CH[3] != t1 && Pos3 < Pos2) {     /* CT[3] before CT[2] */
                *Gain = GC3 - C(t1, CH[3]);
                if (*Gain > BestGain || Repair) {
                    SUBMIT_MOVE(
                        CapFilter3(CH[1], CT[3], CH[2], CT[1], CH[3], CT[2],
                                   *Gain),
                        ReconnectChain(CT, CH, 3),
                        VIRTUAL3(CT[1], CH[3], CT[2], CH[1], CT[3], CH[2]));
                }
            }
            for (Nc4 = CH[3]->InCandidateSet; (w = Nc4->To); Nc4++) {
                if (w == CH[3]->Pred || w == t1 ||
                    w == CT[2] || w == CT[3])
                    continue;
                Pos4 = RelPos(w, Rank1);
                SlotMask = CLOSE5_SLOTS(Pos2, Pos3, Pos4);
                if (!SlotMask)               /* no close at depth 5 */
                    continue;           /* gives a tour */
                GC4 = GC3 - C(w, CH[3]) + C(w, SUC(w));
                CT[4] = w;
                CH[4] = SUC(w);
                /* There is no close at depth 4: it never gives a tour
                   (see the single-cycle test at the head of the file). */
                if (GC4 <= 0)
                    continue;
                /* Depth-5 closes, with a bound memo. During one call
                   the anchor and the tour do not change: a rejected
                   move is undone or has never been applied. A close
                   through w from the open head s4 = CH[4] therefore has
                   the gain GC4 + v(w), v(w) = C(w, s5) - C(w, s4) -
                   C(t1, s5) with s5 = SUC(w), whatever chain has led to
                   s4. The first scan of the in-list of s4 stores the
                   maximum of v over the closes that do not depend on
                   the chain; the tests that do depend on it (w among
                   the tails of the chain, the slot test) can only take
                   closes away. When s4 is reached again and GC4 plus
                   this maximum does not exceed BestGain, no close would
                   be submitted, and the scan is skipped. A scan that is
                   made tries the closes in list order under the usual
                   submission test, so the memo saves work and changes
                   nothing else. In repair mode every close is
                   submitted, and the plain loop below is used. */
                if (!Repair) {
                    Node *s4 = CH[4], *s5;
                    long long bmax = LLONG_MIN, v;
                    int first = Close5MemoStamp[s4->Id] != Close5MemoCall;
                    if (!first && GC4 + Close5MemoBound[s4->Id] <= BestGain)
                        continue;
                    for (Nc5 = s4->InCandidateSet; (w = Nc5->To); Nc5++) {
                        if (w == s4->Pred || w == t1)
                            continue;
                        s5 = SUC(w);
                        if (s5 == t1)
                            continue;
                        v = (long long) C(w, s5) - C(w, s4) - C(t1, s5);
                        if (v > bmax)
                            bmax = v;
                        if (w == CT[2] || w == CT[3] || w == CT[4])
                            continue;
                        if (GC4 + v > BestGain) {
                            if (!CLOSE5_SLOT_OK(SlotMask, Pos2, Pos3, Pos4,
                                                RelPos(w, Rank1)))
                                continue;
                            CT[5] = w;
                            CH[5] = s5;
                            *Gain = GC4 + v;
                            SUBMIT_MOVE(
                                CapFilter5(CT, CH,
                                           CLOSE5_ORDER(Pos2, Pos3, Pos4,
                                                        RelPos(CT[5],
                                                               Rank1)),
                                           *Gain),
                                ReconnectChain(CT, CH, 5),
                                VIRTUAL5(CT[1], CH[5], CT[2], CH[1], CT[3],
                                         CH[2], CT[4], CH[3], CT[5], CH[4]));
                        }
                    }
                    if (first) {
                        Close5MemoStamp[s4->Id] = Close5MemoCall;
                        Close5MemoBound[s4->Id] = bmax;
                    }
                    continue;
                }
                for (Nc5 = CH[4]->InCandidateSet; (w = Nc5->To); Nc5++) {
                    if (w == CH[4]->Pred || w == t1 ||
                        w == CT[2] || w == CT[3] || w == CT[4])
                        continue;
                    {
                        const int Pos5 = RelPos(w, Rank1);
                        if (!CLOSE5_SLOT_OK(SlotMask, Pos2, Pos3, Pos4, Pos5))
                            continue;   /* not a tour */
                    }
                    CT[5] = w;
                    CH[5] = SUC(w);
                    /* close at depth 5 */
                    if (CH[5] == t1)
                        continue;
                    *Gain = GC4 - C(w, CH[4]) + C(w, CH[5])
                            - C(t1, CH[5]);
                    if (*Gain > BestGain || Repair) {
                        SUBMIT_MOVE(
                            CapFilter5(CT, CH,
                                       CLOSE5_ORDER(Pos2, Pos3, Pos4,
                                                    RelPos(CT[5], Rank1)),
                                       *Gain),
                            ReconnectChain(CT, CH, 5),
                            VIRTUAL5(CT[1], CH[5], CT[2], CH[1], CT[3], CH[2],
                                     CT[4], CH[3], CT[5], CH[4]));
                    }
                }
            }
        }
    }

    *Gain = PenaltyGain = 0;
}

/* Chooses, once per anchor, between the two instances of
   SearchMovesWith: with the capacity filter if the route cache is valid
   and no move is pending, without it otherwise. WithCapFilter is a
   constant in each instance, so the tests of the filter are compiled
   out of the second one. */
void SearchMoves(Node *t1, Node *t2, long long *G0, long long *Gain)
{
    if (CapCacheValid && Moves == 0)
        SearchMovesWith(t1, t2, G0, Gain, 1);
    else
        SearchMovesWith(t1, t2, G0, Gain, 0);
}

/*
 * The step function of the move chains of LinKernighan.
 *
 * ChainStep applies the best sequential move from the anchor
 * (t1, t2 = SUC(t1)), whatever the sign of its gain, and returns 1. It
 * returns 0, with the tour unchanged, if there is no such move. *G0 is
 * the gain of the chain so far plus the cost of the anchor arc, so the
 * gain computed for a move is the gain of the whole chain after it;
 * *Delta receives this value for the move that is applied.
 *
 * The moves searched are those of families 1, 2 and 4 of SearchMoves.
 * The patching moves of family 3 are not used as steps: as in LKH, a
 * chain is built from sequential moves only.
 *
 * An arc that an earlier step of the chain added is not removed again
 * (AddedByChain), so that a chain cannot undo its own steps. The arc
 * t1->SUC(t1) is exempt: it is the closing arc of the previous step,
 * and removing it is how the chain continues.
 *
 * The move is applied by its reconnection, which leaves one record on
 * MoveStack, and RenumberRanks renumbers the ranks for the tests of the
 * next step. Improvement() is not called: the penalty is 0 on the
 * instances that use chains, and the driver in LinKernighan keeps or
 * undoes a chain as a whole.
 */

/* The arcs added by the steps of the current chain: a->b has been
   added if AddedStamp[a] == ChainStamp and AddedHead[a] == b (node Ids).
   BeginChain starts a new chain by taking a new stamp. The stamp is
   unsigned, so its wrap-around is defined; when it wraps, all marks are
   cleared, so that an old mark can never equal a new stamp. */
static int *AddedHead = 0;
static unsigned *AddedStamp = 0;
static unsigned ChainStamp = 0;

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

static void MarkAddedArc(Node *a, Node *b)
{
    AddedHead[a->Id] = b->Id;
    AddedStamp[a->Id] = ChainStamp;
}

static int AddedByChain(Node *a)
{
    /* 1 if the tour arc a->SUC(a) was added by a step of this chain */
    return AddedStamp[a->Id] == ChainStamp && AddedHead[a->Id] == SUC(a)->Id;
}

int ChainStep(Node *t1, Node *t2, long long *G0, long long *Delta)
{
    Node *t3, *t4, *t5, *t6, *t2s;
    Node *CT[6], *CH[6], *w;
    Candidate *Nt2, *Nt1, *Nt3, *Nc2, *Nc3, *Nc4, *Nc5;
    long long G1, Gain, GC2, GC3, GC4;
    long long BestGain = LLONG_MIN;
    /* The best move found so far. BestType 3: Reconnect3opt with
       B[0..5] = t1 .. t6. BestType 5: ReconnectChain of depth BestD with
       B = CT[1], CH[1], .., CT[BestD], CH[BestD]. 0: none. */
    Node *B[10] = { 0 };
    int BestType = 0, BestD = 0, i;

    /* 1. Relocation of t2: remove t1->t2, t2->t2s, t5->t6 and add
       t1->t2s, t5->t2, t2->t6 */
    t2s = SUC(t2);
    if (!AddedByChain(t2)) {
        G1 = *G0 + C(t2, t2s) - C(t1, t2s);
        for (Nt2 = t2->CandidateSet; (t6 = Nt2->To); Nt2++) {
            if (t6 == t2s)
                continue;
            t5 = t6->Pred;
            if (AddedByChain(t5))
                continue;
            Gain = G1 + C(t5, t6) - C(t5, t2) - C(t2, t6);
            if (Gain > BestGain) {
                BestGain = Gain;
                BestType = 3;
                B[0] = t1; B[1] = t2; B[2] = t2;
                B[3] = t2s; B[4] = t5; B[5] = t6;
            }
        }
    }

    /* 2. Directed 3-opt */
    for (Nt1 = t1->CandidateSet; (t4 = Nt1->To); Nt1++) {
        if (t4 == t2)
            continue;
        t3 = t4->Pred;
        if (t3 == t2 || AddedByChain(t3))
            continue;
        G1 = *G0 - C(t1, t4) + C(t3, t4);
        for (Nt3 = t3->CandidateSet; (t6 = Nt3->To); Nt3++) {
            if (t6 == t4 || t6 == t2 || t6 == t2s)
                continue;
            t5 = t6->Pred;
            if (AddedByChain(t5))
                continue;
            if (BETWEEN(t2, t5, t3))
                continue;
            Gain = G1 - C(t3, t6) + C(t5, t6) - C(t5, t2);
            if (Gain > BestGain) {
                BestGain = Gain;
                BestType = 3;
                B[0] = t1; B[1] = t2; B[2] = t3;
                B[3] = t4; B[4] = t5; B[5] = t6;
            }
        }
    }

    /* 4. Sequential chain with closes at depths 3 and 5. *G0 includes
       the gain of the earlier steps, so the tests GC2, GC3, GC4 > 0
       require a positive gain of the whole chain of moves. */
    const int Rank1 = t1->Rank;
    int Pos2 = 0, Pos3 = 0, Pos4 = 0;   /* RelPos of CT[2], CT[3], CT[4] */
    unsigned SlotMask = 0;              /* slot mask of the depth-4 state */
    CT[1] = t1;
    CH[1] = t2;
    for (Nc2 = t2->InCandidateSet; (w = Nc2->To); Nc2++) {
        if (w == t1 || w == t2->Pred || AddedByChain(w))
            continue;
        GC2 = *G0 - C(w, t2) + C(w, SUC(w));
        if (GC2 <= 0)
            continue;
        CT[2] = w;
        CH[2] = SUC(w);
        Pos2 = RelPos(w, Rank1);
        for (Nc3 = CH[2]->InCandidateSet; (w = Nc3->To); Nc3++) {
            if (w == CH[2]->Pred || w == t1 || w == CT[2] ||
                AddedByChain(w))
                continue;
            GC3 = GC2 - C(w, CH[2]) + C(w, SUC(w));
            if (GC3 <= 0)
                continue;
            CT[3] = w;
            CH[3] = SUC(w);
            Pos3 = RelPos(w, Rank1);
            if (CH[3] != t1 && Pos3 < Pos2) {     /* CT[3] before CT[2] */
                Gain = GC3 - C(t1, CH[3]);
                if (Gain > BestGain) {
                    BestGain = Gain;
                    BestType = 5;
                    BestD = 3;
                    for (i = 1; i <= 3; i++) {
                        B[2 * (i - 1)] = CT[i];
                        B[2 * (i - 1) + 1] = CH[i];
                    }
                }
            }
            for (Nc4 = CH[3]->InCandidateSet; (w = Nc4->To); Nc4++) {
                if (w == CH[3]->Pred || w == t1 ||
                    w == CT[2] || w == CT[3] || AddedByChain(w))
                    continue;
                Pos4 = RelPos(w, Rank1);
                SlotMask = CLOSE5_SLOTS(Pos2, Pos3, Pos4);
                if (!SlotMask)               /* no close at depth 5 */
                    continue;           /* gives a tour */
                GC4 = GC3 - C(w, CH[3]) + C(w, SUC(w));
                CT[4] = w;
                CH[4] = SUC(w);
                /* no close at depth 4, as in SearchMovesWith */
                if (GC4 <= 0)
                    continue;
                for (Nc5 = CH[4]->InCandidateSet; (w = Nc5->To); Nc5++) {
                    if (w == CH[4]->Pred || w == t1 ||
                        w == CT[2] || w == CT[3] || w == CT[4] ||
                        AddedByChain(w))
                        continue;
                    {
                        const int Pos5 = RelPos(w, Rank1);
                        if (!CLOSE5_SLOT_OK(SlotMask, Pos2, Pos3, Pos4, Pos5))
                            continue;   /* not a tour */
                    }
                    CT[5] = w;
                    CH[5] = SUC(w);
                    if (CH[5] == t1)
                        continue;
                    Gain = GC4 - C(w, CH[4]) + C(w, CH[5])
                           - C(t1, CH[5]);
                    if (Gain > BestGain) {
                        BestGain = Gain;
                        BestType = 5;
                        BestD = 5;
                        for (i = 1; i <= 5; i++) {
                            B[2 * (i - 1)] = CT[i];
                            B[2 * (i - 1) + 1] = CH[i];
                        }
                    }
                }
            }
        }
    }

    if (BestType == 0)
        return 0;               /* no move from this anchor */

    /* Apply the best move, record its added arcs, renumber the ranks. */
    if (BestType == 3) {
        Reconnect3opt(B[0], B[1], B[2], B[3], B[4], B[5]);
        MarkAddedArc(B[0], B[3]);          /* t1->t4  */
        MarkAddedArc(B[2], B[5]);          /* t3->t6  */
        MarkAddedArc(B[4], B[1]);          /* t5->t2  */
    } else {
        for (i = 1; i <= BestD; i++) {
            CT[i] = B[2 * (i - 1)];
            CH[i] = B[2 * (i - 1) + 1];
        }
        ReconnectChain(CT, CH, BestD);
        for (i = 1; i < BestD; i++)
            MarkAddedArc(CT[i + 1], CH[i]);
        MarkAddedArc(CT[1], CH[BestD]);    /* the closing arc */
    }
    RenumberRanks();
    *Delta = BestGain;
    return 1;
}

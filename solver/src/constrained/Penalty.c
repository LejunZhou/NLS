#include "LKH.h"
#include "Segment.h"

/*
 * Penalty.c -- the penalty of a tour: by how much it violates the side
 * constraints.
 *
 * Penalty() returns a nonnegative integer that is 0 exactly for the
 * tours that satisfy every constraint of the instance. The search
 * compares tours by (penalty, cost), see Improvement.c. The penalty is
 * the sum of three terms; a term is present only if the instance has
 * the constraint.
 *
 * Capacity (Capacity > 0). The depot and its copies, the nodes with
 * DepotId != 0, cut the ring into routes, one per vehicle (see
 * ChooseInitialTour.c). The load of a route at a customer is the sum of
 * the demands from the start of the route up to that customer. Every
 * customer at which the load exceeds Capacity adds the excess,
 * load - Capacity. This is the capacity term of LKH-3's Penalty_CVRPTW.
 * With pickup and delivery the demands are signed, and the same rule
 * bounds the load that the vehicle carries along the route.
 *
 * Pickup and delivery (PickupDeliveryUsed). One unit for every delivery
 * node that is not preceded, within its route, by its pickup node.
 *
 * Time windows (TimeWindowsUsed). Every route has its own clock, which
 * starts at the opening time of the depot, Depot->Earliest: the
 * vehicles run in parallel. Travelling along an arc takes its cost. An
 * arrival before the Earliest of a customer waits until then, free of
 * charge. An arrival after its Latest adds the lateness,
 * clock - Latest, and is served at once. The ServiceTime of a node is
 * added when the vehicle leaves it. At the depot node that ends the
 * route the arrival is checked against Depot->Latest. The window fields
 * of the depot copies are never read. This is the time-window term of
 * LKH-3's Penalty_CVRPTW, except that there the clock of a route starts
 * at 0.
 *
 * Units. Time is counted in the units of the cost matrix: the travel
 * time of an arc is (C(a, b) - a->Pi - b->Pi) / Precision, its entry in
 * the matrix. The clock and the penalty are 64-bit integers. Window
 * bounds and service times are stored as doubles and are meant to hold
 * integers. If they do not, each step that involves one of them is
 * computed in double and converted back, which truncates, so that the
 * result of a step can depend on the running total it is added to. The
 * shortcuts below that add stored increments in bulk need exact steps.
 * The jumps of the cached walk and the route-wise sums of the capacity
 * filter are used only if TwExactInt() confirms that the time
 * arithmetic of the instance is exact in integers. The cached walk
 * takes the lateness of its prefix and of its remainder from the cache
 * in every case; TwWalkCached states what that means when TwExactInt()
 * fails.
 *
 * Early stop. Improvement() accepts a move if and only if the new
 * penalty is below CurrentPenalty, or equal to it with CurrentGain > 0.
 * All terms are nonnegative, so the running sum P never exceeds the
 * result. As soon as P > CurrentPenalty, or P == CurrentPenalty with
 * CurrentGain <= 0, the move is certain to be rejected, and Penalty()
 * returns CurrentPenalty + (CurrentGain > 0), a value that fails the
 * test. LKH-3's penalty functions stop in the same way. A caller that
 * needs the exact penalty sets CurrentPenalty to LLONG_MAX first.
 *
 * The committed tour and candidates. LinKernighan keeps a committed
 * tour: the ring as it is when no move is pending (MoveStack empty).
 * The search evaluates candidates, each of which is the committed tour
 * with the arcs of one move exchanged; almost all of them are rejected.
 * Three devices use data cached for the committed tour to evaluate a
 * candidate without a walk around the whole ring:
 *   - the cached time-window walk (TwWalkBuild, TwWalkCached);
 *   - the route cache of the capacity filter (Penalty_BuildRouteCache;
 *     the filter itself is in Moves.c), which also hands Penalty() the
 *     capacity term of a candidate (CapTermKnown);
 *   - virtual evaluation: the candidate is given by its new arcs
 *     instead of being applied to the ring (VirtualOn).
 * With exact integer time arithmetic (TwExactInt), and on every
 * instance without time windows, they are exact in this sense:
 * Penalty() returns the value of the plain walk, or a value that fails
 * the acceptance test where the value of the plain walk fails it too.
 * The comments at each device give the argument.
 *
 * With time windows and without exact integer time arithmetic the
 * following holds instead. The route cache is not used. The cached
 * walk, which virtual evaluation relies on, adds stored lateness sums
 * to steps that are made in double. With non-integral windows or
 * service times its result can differ from that of the plain walk by at
 * most one unit for each late arrival in the stored sums (see
 * TwWalkCached). The search then works with these values, so its
 * decisions and the penalty that it reports can differ accordingly.
 * With integral time data the double steps are exact as long as all
 * values stay below 2^53, and nothing differs; an example is a failure
 * of TwExactInt that is caused only by a marker on the diagonal of the
 * cost matrix.
 */

/* Problem data of this core, set by ReadProblem */
int Capacity = 0;           /* vehicle capacity; 0: no capacity constraint */
int Salesmen = 1;           /* number of vehicles */
int FileDimension = 0;      /* nodes in the problem file (no depot copies) */
int PickupDeliveryUsed = 0; /* 1 if there are pickup-delivery pairs */

/*
 * The cached time-window walk.
 *
 * TwWalkBuild walks the committed tour from the Depot and stores, for
 * every node (index Id),
 *   TwClock[Id]     the clock when service starts at the node, that
 *                   is, after the wait or the lateness check; at a depot
 *                   node the clock after its reset to the opening time;
 *   TwLateness[Id]  the lateness summed up to and including the check
 *                   at the node;
 *   TwPos[Id]       the position of the node, counted from the Depot
 *                   (0);
 * and TwTotal, the time-window term of the whole tour.
 *
 * A candidate differs from the committed tour only in the successors of
 * the tails of the arcs that its move removes, the rewired tails (at
 * most five for one move). Let X0 be the rewired tail with the smallest
 * position. From the Depot to X0 the walk of the candidate visits the
 * nodes of the committed walk in the same order, so it reaches X0 with
 * the clock TwClock[X0] and the lateness TwLateness[X0]. TwWalkCached
 * starts there and follows the candidate: the new successor at a
 * rewired tail, the committed successor everywhere else. It ends
 *   - when the running penalty is certain to be rejected (early stop);
 *   - at a node N where all rewired tails are behind and the clock
 *     equals TwClock[N]: the rest of the walk repeats the committed walk
 *     step for step and adds TwTotal - TwLateness[N];
 *   - at a node N where all rewired tails are behind and the clock is
 *     later than TwClock[N], if P + TwTotal - TwLateness[N] is certain
 *     to be rejected. This is a lower bound on the result: every step of
 *     the walk maps a later clock to a clock that is not earlier and to
 *     a lateness that is not smaller;
 *   - at the Depot.
 * With the integer clock the walk also jumps: at a node N that is not
 * a rewired tail and where the clock equals TwClock[N], the stretch up
 * to the next rewired tail T in position order is the committed
 * stretch, so the walk continues at T with the clock TwClock[T] after
 * adding TwLateness[T] - TwLateness[N]. At a depot node the clock is
 * reset, so it always equals the stored clock there.
 *
 * The early stop is not tested on the part of the walk that is skipped.
 * This does not change a decision: P only grows, so a walk that would
 * have stopped inside a skipped part stops at the next test or ends
 * with a value that fails the acceptance test.
 *
 * All of this is exact with the integer clock. Without it there is no
 * jump and the steps are made in double, like those of the plain walk,
 * but the lateness of the prefix (TwLateness[X0]) and of the remainder
 * (TwTotal - TwLateness[N]) still come from the cache; the second
 * branch of TwWalkCached states how far such a sum can be from the
 * plain walk.
 */
static long long *TwClock = 0, *TwLateness = 0;
static long long TwTotal = 0;
static int *TwPos = 0;
static int TwCacheValid = 0;    /* the arrays exist and have been filled */

/* The rewired tails of the candidate under evaluation. A node is a
   rewired tail if TwTailMark[Id] equals the stamp of the call, so the
   marks of earlier calls need not be cleared. */
static unsigned *TwTailMark = 0, TwStamp = 0;
static unsigned TwCallStamp = 0;       /* stamp of this call */
static Node *TwTail[64];               /* the rewired tails ... */
static int TwTailPos[64];              /* ... and their positions */
static int TwTailCount = 0;            /* their number */
static Node *TwFirstTail = 0;          /* the one with the least position */
static Node **TwNewSuc = 0;            /* successor of each rewired tail in
                                          the candidate */

/*
 * Virtual candidate. While VirtualOn is set, Penalty() does not
 * evaluate the ring but the committed tour in which the successor of
 * VirtualTail[i] is VirtualSuc[i], i < VirtualCount. Nothing is applied:
 * TwWalkCached takes the new successors of the rewired tails from
 * TwNewSuc and the committed Suc of every other node, which are the
 * successors the ring would have with the move applied. Moves.c uses
 * this when the time-window term is the only one that depends on the
 * order of the tour (Penalty_VirtualOK), and applies a move only once it
 * is accepted.
 */
int VirtualOn = 0, VirtualCount = 0;
Node *VirtualTail[8], *VirtualSuc[8];

/* Takes a new stamp for the candidate of this call. When the counter
   wraps, all marks are cleared, so that an old mark can never equal a
   new stamp. */
static void TwNewStamp(void)
{
    unsigned St = ++TwStamp;
    if (St == 0) {
        memset(TwTailMark, 0, (Dimension + 1) * sizeof(unsigned));
        St = TwStamp = 1;
    }
    TwCallStamp = St;
}

/* Marks the rewired tails of the candidate, records their successors in
   the candidate, and finds the first one (X0). A virtual candidate lists
   its tails, which are distinct. For an applied candidate the tails are
   read from all records on MoveStack (t[2j] of each record; the ring
   holds the new successors); a tail that occurs in several records is
   taken once. At most 64 tails are stored; TwTailCount counts them all,
   and the caller gives up if there are more. The file-scope variables
   are copied to locals so that the stores to the mark array do not
   force the compiler to reload them. */
static void TwMarkTails(void)
{
    const unsigned St = TwCallStamp;
    const MoveRecord *R = MoveStack, *RE = MoveStack + Moves;
    unsigned *TM = TwTailMark;
    const int *TP = TwPos;
    int NT = 0, BestPos = INT_MAX;
    Node *X0 = 0;
    if (VirtualOn) {
        int i;
        for (i = 0; i < VirtualCount; i++) {
            Node *T = VirtualTail[i];
            int Id = T->Id, Pos = TP[Id];
            TM[Id] = St;
            TwNewSuc[Id] = VirtualSuc[i];
            TwTail[NT] = T;
            TwTailPos[NT] = Pos;
            NT++;
            if (Pos < BestPos) {
                BestPos = Pos;
                X0 = T;
            }
        }
        TwTailCount = NT;
        TwFirstTail = X0;
        return;
    }
    for (; R < RE; R++) {
        int j, e = R->Arcs;
        for (j = 0; j < e; j++) {
            Node *T = R->t[2 * j];
            int Id = T->Id, Pos;
            if (TM[Id] == St)
                continue;
            TM[Id] = St;
            TwNewSuc[Id] = T->Suc;
            Pos = TP[Id];
            if (NT < 64) {
                TwTail[NT] = T;
                TwTailPos[NT] = Pos;
            }
            NT++;
            if (Pos < BestPos) {
                BestPos = Pos;
                X0 = T;
            }
        }
    }
    TwTailCount = NT;
    TwFirstTail = X0;
}

/* Returns the rewired tail with the smallest position greater than Pos,
   or 0 if there is none. */
static Node *TwNextTail(int Pos)
{
    int i, BP = INT_MAX, n = TwTailCount <= 64 ? TwTailCount : 0;
    Node *B = 0;
    for (i = 0; i < n; i++)
        if (TwTailPos[i] > Pos && TwTailPos[i] < BP) {
            BP = TwTailPos[i];
            B = TwTail[i];
        }
    return B;
}

/*
 * Returns 1 if the time-window arithmetic of this instance is exact in
 * integers, 0 otherwise. Decided on first use, when the Pi values and
 * the cost matrix are final.
 *
 * The steps of the plain walk are double operations: Sum += ServiceTime
 * and P += Sum - Latest add a double to a 64-bit integer. With
 * fractional data each step truncates at the running value, so a stored
 * lateness increment is valid only for the total it was added to. The
 * integer clock of the cached walk and the per-route split of the
 * capacity filter add stored increments in bulk; they are exact only if
 * every step is exact, that is, if
 *   - the windows of the customers and of the depot and all service
 *     times are integers;
 *   - the travel time that the walk uses,
 *     (C(N, M) - N->Pi - M->Pi) / Precision, equals the matrix entry
 *     N->C[M->Id]: no overflow of int in C * Precision or in the sums
 *     with Pi, the scaled row CS holds exactly C * Precision, and no
 *     edge is fixed (C() returns 0 on a fixed edge). The overflow tests
 *     are made for every entry of the matrix, the diagonal included,
 *     although no walk reads the diagonal;
 *   - a bound on every clock and penalty value that a walk can reach,
 *     capacity and precedence terms included, is below 2^52, so that
 *     the double steps of the plain walk are exact as well.
 * If the function returns 0, the walks make their steps in double, as
 * the plain walk does, the cached walk does not jump (it still adds the
 * stored prefix and remainder, see TwWalkCached), and under time
 * windows the route cache of the capacity filter is not built.
 */
static int TwExactState = -1;           /* -1 not decided, 0 no, 1 yes */
static int TwIsInt(double x)
{
    return x >= -1e15 && x <= 1e15 && x == (double) (long long) x;
}
static int TwExactInt(void)
{
    int i, j;
    double EMax, LMax, Travel = 0, DemSum = 0, Bound;
    if (TwExactState >= 0)
        return TwExactState;
    TwExactState = 0;
    if (!TwIsInt(Depot->Earliest) || !TwIsInt(Depot->Latest))
        return 0;
    EMax = fabs(Depot->Earliest);
    LMax = fabs(Depot->Latest);
    for (i = 1; i <= Dimension; i++) {
        Node *A = &NodeSet[i];
        double RowMax = 0;
        if (!A->C || A->FixedTo1 || A->FixedTo2 || !TwIsInt(A->ServiceTime))
            return 0;
        if (!A->DepotId) {      /* windows of depot copies are not used */
            if (!TwIsInt(A->Earliest) || !TwIsInt(A->Latest))
                return 0;
            if (fabs(A->Earliest) > EMax)
                EMax = fabs(A->Earliest);
            if (fabs(A->Latest) > LMax)
                LMax = fabs(A->Latest);
        }
        for (j = 1; j <= Dimension; j++) {
            long long CS = (long long) A->C[j] * Precision,
                PiA = A->Pi, PiB = NodeSet[j].Pi;
            if (CS > INT_MAX || CS < INT_MIN ||
                CS + PiA > INT_MAX || CS + PiA < INT_MIN ||
                CS + PiB > INT_MAX || CS + PiB < INT_MIN ||
                CS + PiA + PiB > INT_MAX || CS + PiA + PiB < INT_MIN)
                return 0;
            if ((long long) A->CS[j] != CS)
                return 0;
            if (j != i && fabs((double) A->C[j]) > RowMax)
                RowMax = fabs((double) A->C[j]);
        }
        Travel += fabs(A->ServiceTime) + RowMax;
        DemSum += fabs((double) A->Demand);
    }
    /* A walk visits every node once, and the clock is only ever reset
       or advanced to a window or depot value, so |clock| <= EMax +
       Travel throughout, and each of the at most Dimension checks adds
       at most EMax + Travel + LMax. */
    Bound = (Dimension + 1.0) * (EMax + Travel + LMax);
    if (Capacity > 0)           /* excess sum <= Dimension * sum |demand| */
        Bound += (Dimension + 1.0) * DemSum;
    if (PickupDeliveryUsed)     /* one unit per pair at most */
        Bound += Dimension + 1.0;
    if (!(Bound < 4503599627370496.0))      /* 2^52 */
        return 0;
    return TwExactState = 1;
}

/* Integer copies of the window data for the integer clock: TwEarliest,
   TwLatest and TwService by node Id, TwDepotEarliest and TwDepotLatest
   for the depot. Made once; TwIntOk is the verdict of TwExactInt. */
static int TwIntOk = -1;               /* -1 not decided, 0 no, 1 yes */
static long long *TwEarliest = 0, *TwLatest = 0, *TwService = 0,
    TwDepotEarliest, TwDepotLatest;
static void TwIntInit(void)
{
    int i;
    TwIntOk = TwExactInt();
    if (!TwIntOk)
        return;
    TwEarliest = (long long *) malloc((Dimension + 1) * sizeof(long long));
    TwLatest = (long long *) malloc((Dimension + 1) * sizeof(long long));
    TwService = (long long *) malloc((Dimension + 1) * sizeof(long long));
    assert(TwEarliest && TwLatest && TwService);
    for (i = 1; i <= Dimension; i++) {
        TwEarliest[i] = (long long) NodeSet[i].Earliest;
        TwLatest[i] = (long long) NodeSet[i].Latest;
        TwService[i] = (long long) NodeSet[i].ServiceTime;
    }
    TwDepotEarliest = (long long) Depot->Earliest;
    TwDepotLatest = (long long) Depot->Latest;
}

/*
 * Walks the whole ring from the Depot, stores the cache described above
 * and returns the time-window term. There is no early stop: the function
 * is called only for a ring that is the committed tour, where the exact
 * value is wanted (Penalty() with no pending move, and Penalty_BuildTwCache
 * after an accepted move).
 */
static long long TwWalkBuild(void)
{
    long long Sum = Depot->Earliest, P = 0;
    Node *N = Depot;
    int Pos = 0;

    if (!TwClock) {
        TwClock = (long long *) malloc((Dimension + 1) * sizeof(long long));
        TwLateness =
            (long long *) malloc((Dimension + 1) * sizeof(long long));
        TwPos = (int *) malloc((Dimension + 1) * sizeof(int));
        assert(TwClock && TwLateness && TwPos);
        TwTailMark = (unsigned *) calloc(Dimension + 1, sizeof(unsigned));
        TwNewSuc = (Node **) calloc(Dimension + 1, sizeof(Node *));
        assert(TwTailMark && TwNewSuc);
    }
    if (TwIntOk < 0)
        TwIntInit();
    if (TwIntOk) {
        Sum = TwDepotEarliest;
        do {
            Node *M = SUC(N);
            int Id = N->Id;
            TwClock[Id] = Sum;
            TwLateness[Id] = P;
            TwPos[Id] = Pos++;
            Sum += TwService[Id] + N->C[M->Id];
            N = M;
            if (N->DepotId != 0) {
                if (Sum > TwDepotLatest)
                    P += Sum - TwDepotLatest;
                Sum = TwDepotEarliest;
            } else if (Sum < TwEarliest[N->Id])
                Sum = TwEarliest[N->Id];
            else if (Sum > TwLatest[N->Id])
                P += Sum - TwLatest[N->Id];
        } while (N != Depot);
    } else
    do {
        TwClock[N->Id] = Sum;
        TwLateness[N->Id] = P;
        TwPos[N->Id] = Pos++;
        Sum += N->ServiceTime;
        Sum += (C(N, SUC(N)) - N->Pi - SUC(N)->Pi) / Precision;
        N = SUC(N);
        if (N->DepotId != 0) {
            if (Sum > Depot->Latest)
                P += Sum - Depot->Latest;
            Sum = Depot->Earliest;
        } else if (Sum < N->Earliest)
            Sum = N->Earliest;
        else if (Sum > N->Latest)
            P += Sum - N->Latest;
    } while (N != Depot);
    TwTotal = P;
    TwCacheValid = 1;
    return P;
}

/*
 * Evaluates the time-window term of a candidate from the cache (see the
 * description above). P0 is the sum of the capacity and precedence terms
 * that Penalty() has already computed; the early stop applies to the
 * whole penalty. Returns the penalty of the candidate, or the value that
 * Penalty() returns on an early stop, or -1 if the walk does not handle
 * the candidate: no rewired tail, or more than 64 (32 with non-integral
 * time data). Penalty() then makes the plain walk. One move rewires at
 * most five tails, so the limits concern stacks of several pending
 * moves only.
 *
 * The function is kept out of line: Penalty() is entered for every
 * evaluated move, and most calls on instances with capacity end before
 * the time-window term.
 */
static __attribute__((noinline)) long long TwWalkCached(long long P0)
{
    Node *N;
    int Remain;                 /* rewired tails still ahead */
    long long Sum, P;
    unsigned St;

    TwNewStamp();
    TwMarkTails();
    St = TwCallStamp;
    if (TwTailCount == 0 || TwTailCount > 64)
        return -1;
    if (!TwIntOk && TwTailCount > 32)
        return -1;
    Remain = TwTailCount;
    N = TwFirstTail;
    Sum = TwClock[N->Id];
    P = P0 + TwLateness[N->Id];
    if (TwIntOk) {
        /* Integer clock */
        do {
            Node *M;
            if (TwTailMark[N->Id] == St) {
                Remain--;
                M = TwNewSuc[N->Id];
            } else
                M = SUC(N);
            Sum += TwService[N->Id] + N->C[M->Id];
            N = M;
            if (N->DepotId != 0) {
                if (Sum > TwDepotLatest) {
                    P += Sum - TwDepotLatest;
                    if (P > CurrentPenalty ||
                        (P == CurrentPenalty && CurrentGain <= 0))
                        return CurrentPenalty + (CurrentGain > 0);
                }
                Sum = TwDepotEarliest;
            } else if (Sum < TwEarliest[N->Id])
                Sum = TwEarliest[N->Id];
            else if (Sum > TwLatest[N->Id]) {
                P += Sum - TwLatest[N->Id];
                if (P > CurrentPenalty ||
                    (P == CurrentPenalty && CurrentGain <= 0))
                    return CurrentPenalty + (CurrentGain > 0);
            }
            if (N != Depot && Sum == TwClock[N->Id]) {
                /* The clock agrees with the committed walk at N. */
                Node *T;
                if (Remain == 0)
                    return P + (TwTotal - TwLateness[N->Id]);
                if (TwTailMark[N->Id] != St &&
                    (T = TwNextTail(TwPos[N->Id]))) {
                    /* Jump over the committed stretch N .. T. */
                    long long D = TwLateness[T->Id] - TwLateness[N->Id];
                    if (D) {
                        P += D;
                        if (P > CurrentPenalty ||
                            (P == CurrentPenalty && CurrentGain <= 0))
                            return CurrentPenalty + (CurrentGain > 0);
                    }
                    Sum = TwClock[T->Id];
                    N = T;
                    continue;
                }
            }
            if (Remain == 0 && N != Depot) {
                if (Sum > TwClock[N->Id]) {
                    /* Later than the committed walk: lower bound. */
                    long long LB = P + (TwTotal - TwLateness[N->Id]);
                    if (LB > CurrentPenalty ||
                        (LB == CurrentPenalty && CurrentGain <= 0))
                        return CurrentPenalty + (CurrentGain > 0);
                }
            }
        } while (N != Depot);
        return P;
    }
    {
        /* No integer clock (TwExactInt() is 0): the steps of the plain
           walk, in double, from the first rewired tail on. There is no
           jump between rewired tails. The cache still supplies the
           clock and the lateness of the prefix up to the first rewired
           tail (added to P0 above) and, once all rewired tails are
           behind, the end of the walk at an equal clock and the lower
           bound at a later clock. The clock values are those of a plain
           walk. The lateness steps of the stored prefix and of the
           stored remainder were truncated at the running totals of the
           committed walk, which started at 0, whereas a plain walk of
           the candidate truncates them at its own totals on top of P0.
           One step gives the whole part of its lateness or one unit
           more, so each of the two sums can differ from the plain walk
           by at most one unit for every late arrival that it covers.
           With integral time data and values below 2^53 every step is
           exact and nothing differs. */
        do {
            Node *M;
            if (TwTailMark[N->Id] == St) {
                Remain--;
                M = TwNewSuc[N->Id];
            } else
                M = SUC(N);
            Sum += N->ServiceTime;
            Sum += (C(N, M) - N->Pi - M->Pi) / Precision;
            N = M;
            if (N->DepotId != 0) {
                if (Sum > Depot->Latest) {
                    P += Sum - Depot->Latest;
                    if (P > CurrentPenalty ||
                        (P == CurrentPenalty && CurrentGain <= 0))
                        return CurrentPenalty + (CurrentGain > 0);
                }
                Sum = Depot->Earliest;
            } else if (Sum < N->Earliest)
                Sum = N->Earliest;
            else if (Sum > N->Latest) {
                P += Sum - N->Latest;
                if (P > CurrentPenalty ||
                    (P == CurrentPenalty && CurrentGain <= 0))
                    return CurrentPenalty + (CurrentGain > 0);
            }
            if (Remain == 0 && N != Depot) {
                if (Sum == TwClock[N->Id])
                    return P + (TwTotal - TwLateness[N->Id]);
                if (Sum > TwClock[N->Id]) {
                    long long LB = P + (TwTotal - TwLateness[N->Id]);
                    if (LB > CurrentPenalty ||
                        (LB == CurrentPenalty && CurrentGain <= 0))
                        return CurrentPenalty + (CurrentGain > 0);
                }
            }
        } while (N != Depot);
        return P;
    }
}

/*
 * The route cache of the capacity filter.
 *
 * The capacity and time-window terms of the penalty are sums over the
 * routes: the capacity excess of a route and the lateness on it, the
 * return to the depot included, depend on that route alone. A move
 * changes a few routes and leaves the others as they are. The filter in
 * Moves.c (CapFilter) uses this to bound, and often to compute, the
 * penalty of a candidate before the move is applied. It reads the
 * following data of the committed tour. Routes are numbered
 * 0 .. Salesmen - 1 from the Depot; route r is the r-th depot node of
 * the ring and the customers up to the next depot node.
 *
 *   per node (fields of Node, see LKH.h): its position from the Depot,
 *     its route, the demand of its route up to and including it, and
 *     the demand of its route from it to the end;
 *   RouteStart[r]    position of the depot node of route r
 *                    (RouteStart[Salesmen] = Dimension);
 *   RouteLoad[p]     load of the route at position p (0 at a depot
 *                    node);
 *   RouteLoadSum[p]  sum of RouteLoad over the positions of the route up
 *                    to p;
 *   RoutePenalty[r]  penalty of route r, capacity and time-window terms;
 *   RouteCapTerm[r]  its capacity term alone;  CapTermTotal  their sum.
 *
 * RouteLoad and RouteLoadSum give the capacity excess of any run of
 * customers of a route under a shifted initial load in O(log n)
 * (CapExcessRun in Moves.c).
 *
 * Penalty_BuildRouteCache rebuilds the cache in one pass over the ring.
 * It is called whenever the committed tour changes within a descent: at
 * the start of LinKernighan and after every accepted move. Expect is
 * the exact penalty of that tour. The cache is declared valid
 * (CapCacheValid = 1) only if the route-wise view is exact for this
 * instance and this tour:
 *   - there is a capacity constraint and no pickup and delivery (the
 *     route cache holds no precedence term, and the load bounds of the
 *     filter need nonnegative demands, which are signed there);
 *   - with time windows, the time arithmetic is exact in integers
 *     (TwExactInt): otherwise each lateness step truncates at the
 *     running penalty, and a sum of per-route values need not equal the
 *     value of the walk;
 *   - no customer has a negative demand;
 *   - the ring has exactly Salesmen routes and Dimension nodes, and the
 *     total demand is far from the range of int;
 *   - the penalties of the routes add up to Expect.
 * When CapCacheValid is 0 the filter is not used and every candidate is
 * evaluated by Penalty() alone.
 *
 * CapTermKnown >= 0 is the capacity term of the next ring that Penalty()
 * evaluates, computed by the filter; Penalty() consumes it and skips its
 * capacity walk. -1 means "not known".
 */
int CapCacheValid = 0;
long long *RoutePenalty = 0, *RouteCapTerm = 0, CapTermTotal = 0,
    CapTermKnown = -1;
long long *RouteLoadSum = 0;
int *RouteLoad = 0, *RouteStart = 0;
static int CapDemandsOk = -1;   /* -1 not checked; 1: no negative demand
                                   and the arrays are allocated */

void Penalty_BuildRouteCache(long long Expect)
{
    Node *N, *D;
    int Pos = 0, R = -1;
    long long Load, DemandSum, Sum, Total = 0, Tot = 0;

    CapCacheValid = 0;
    CapTermKnown = -1;
    if (Capacity <= 0 || PickupDeliveryUsed)
        return;
    if (TimeWindowsUsed && !TwExactInt())
        return;
    if (CapDemandsOk < 0) {
        int i;
        CapDemandsOk = Salesmen >= 1;
        for (i = 1; i <= Dimension; i++)
            if (!NodeSet[i].DepotId && NodeSet[i].Demand < 0)
                CapDemandsOk = 0;
        if (CapDemandsOk) {
            RoutePenalty =
                (long long *) malloc((Salesmen + 1) * sizeof(long long));
            RouteCapTerm =
                (long long *) malloc((Salesmen + 1) * sizeof(long long));
            RouteLoad = (int *) malloc((Dimension + 1) * sizeof(int));
            RouteLoadSum =
                (long long *) malloc((Dimension + 1) * sizeof(long long));
            RouteStart = (int *) malloc((Salesmen + 1) * sizeof(int));
            if (!RoutePenalty || !RouteCapTerm || !RouteLoad ||
                !RouteLoadSum || !RouteStart)
                eprintf("Penalty_BuildRouteCache: out of memory");
        }
    }
    if (!CapDemandsOk)
        return;
    CapTermTotal = 0;
    N = Depot;
    do {                        /* one route per iteration; D starts it */
        D = N;
        if (++R >= Salesmen)
            return;             /* more depot nodes than vehicles */
        RouteStart[R] = Pos;
        RouteLoad[Pos] = 0;
        RouteLoadSum[Pos] = 0;
        D->RoutePos = Pos++;
        D->Route = R;
        D->RouteAsHead = R - 1;
        D->DemandToEnd = D->DemandFromStart = 0;
        Load = DemandSum = 0;
        RoutePenalty[R] = 0;
        for (N = SUC(D); N->DepotId == 0; N = SUC(N)) {
            Load += N->Demand;
            RouteLoad[Pos] = (int) Load;
            RouteLoadSum[Pos] = RouteLoadSum[Pos - 1] + Load;
            N->RoutePos = Pos++;
            N->Route = N->RouteAsHead = R;
            N->DemandFromStart = (int) Load;
            if ((DemandSum += N->Demand) > Capacity)
                RoutePenalty[R] += DemandSum - Capacity;
        }
        for (N = SUC(D); N->DepotId == 0; N = SUC(N))
            N->DemandToEnd = (int) (Load - N->DemandFromStart + N->Demand);
        Total += Load;
        RouteCapTerm[R] = RoutePenalty[R];  /* the lateness is added below */
        CapTermTotal += RouteCapTerm[R];
    } while (N != Depot);
    if (R != Salesmen - 1 || Pos != Dimension || Total > INT_MAX / 4)
        return;
    RouteStart[R + 1] = Pos;
    if (TimeWindowsUsed) {      /* the time-window walk, split by route */
        R = 0;
        Sum = Depot->Earliest;
        N = Depot;
        do {
            Sum += N->ServiceTime;
            Sum += (C(N, SUC(N)) - N->Pi - SUC(N)->Pi) / Precision;
            N = SUC(N);
            if (N->DepotId != 0) {
                if (Sum > Depot->Latest)
                    RoutePenalty[R] += Sum - Depot->Latest;
                Sum = Depot->Earliest;
                R++;
            } else if (Sum < N->Earliest)
                Sum = N->Earliest;
            else if (Sum > N->Latest)
                RoutePenalty[R] += Sum - N->Latest;
        } while (N != Depot);
    }
    for (R = 0; R < Salesmen; R++)
        Tot += RoutePenalty[R];
    if (Tot != Expect) {
        return;                 /* the routes do not add up to Expect */
    }
    CapCacheValid = 1;
}

/*
 * Returns 1 if a candidate may be evaluated virtually: the instance has
 * time windows and no pickup and delivery, and the cache of the
 * committed tour exists. The caller makes sure that there is no capacity
 * term, so that Penalty() reads the successors of the candidate in the
 * cached time-window walk only.
 */
int Penalty_VirtualOK(void)
{
    return TimeWindowsUsed && !PickupDeliveryUsed && TwCacheValid &&
        TwNewSuc != 0;
}

/*
 * Stores the time-window cache for the current ring. Called when a move
 * has been accepted, which makes the ring the committed tour.
 */
void Penalty_BuildTwCache(void)
{
    if (TimeWindowsUsed)
        TwWalkBuild();
}

/*
 * Reporting function for WriteTour: returns the total lateness of the
 * best tour and stores the number of late arrivals, late returns to the
 * depot included, in *num_violation. The clock follows the rules of the
 * time-window term of Penalty(); there is no early stop.
 *
 * The tour is read from the BestTour array, the tour that WriteTour
 * writes; the ring may hold a different one. If BestTour has not been
 * filled yet, the ring is walked instead.
 */
long long TotalTWViolation(int *num_violation)
{
    Node *N, *Next;
    long long P = 0, Sum = 0;
    int i, d, n;

    *num_violation = 0;
    if (!TimeWindowsUsed)
        return 0;
    n = DimensionSaved;
    if (BestTour && BestTour[1]) {
        d = 1;
        for (i = 1; i <= n; i++)
            if (BestTour[i] == MTSPDepot) {
                d = i;
                break;
            }
        for (i = 0; i < n; i++) {
            N = &NodeSet[BestTour[(d + i - 1) % n + 1]];
            Next = &NodeSet[BestTour[(d + i) % n + 1]];
            if (N->DepotId != 0) {
                /* A depot node ends a route, except at i == 0, where the
                   first vehicle leaves and there is no arrival to check. */
                if (i > 0 && Sum > Depot->Latest) {
                    P += Sum - Depot->Latest;
                    (*num_violation)++;
                }
                Sum = Depot->Earliest;
            } else if (Sum < N->Earliest)
                Sum = N->Earliest;
            else if (Sum > N->Latest) {
                P += Sum - N->Latest;
                (*num_violation)++;
            }
            Sum += N->ServiceTime;
            Sum += (C(N, Next) - N->Pi - Next->Pi) / Precision;
        }
    } else {
        N = Depot;
        Sum = Depot->Earliest;
        do {
            Sum += N->ServiceTime;
            Sum += (C(N, N->Suc) - N->Pi - N->Suc->Pi) / Precision;
            N = N->Suc;
            if (N->DepotId != 0) {
                if (Sum > Depot->Latest) {
                    P += Sum - Depot->Latest;
                    (*num_violation)++;
                }
                Sum = Depot->Earliest;
            } else if (Sum < N->Earliest)
                Sum = N->Earliest;
            else if (Sum > N->Latest) {
                P += Sum - N->Latest;
                (*num_violation)++;
            }
        } while (N != Depot);
        return P;       /* the last return was checked in the loop */
    }
    if (Sum > Depot->Latest) {  /* the return of the last vehicle */
        P += Sum - Depot->Latest;
        (*num_violation)++;
    }
    return P;
}

/*
 * Returns the penalty of the ring or, while VirtualOn is set, of the virtual
 * candidate. The terms, the early stop and the value returned on an
 * early stop are described at the head of the file.
 */
long long Penalty(void)
{
    static Node *StartRoute = 0;
    Node *N, *CurrentRoute;
    long long DemandSum, P = 0;

    if (Capacity == 0 && !TimeWindowsUsed && !PickupDeliveryUsed)
        return 0;
    if (Capacity > 0) {
        if (CapTermKnown >= 0) {
            /* The capacity filter has computed the capacity term of this
               candidate (CapFilter in Moves.c). The walk below would
               end with the same value, or stop early exactly when this
               value fails the same test, because P only grows. Only
               StartRoute is not updated here; it decides where the next
               walk starts, not what it returns. */
            P = CapTermKnown;
            CapTermKnown = -1;
            if (P > CurrentPenalty ||
                (P == CurrentPenalty && CurrentGain <= 0))
                return CurrentPenalty + (CurrentGain > 0);
            goto CapDone;
        }
        /* Capacity walk, route by route. As in LKH-3, it starts at the
           route at which the last walk stopped early: a move that is
           rejected next tends to violate the capacity in the same
           place. */
        if (!StartRoute)
            StartRoute = Depot;
        N = StartRoute;
        do {
            CurrentRoute = N;
            DemandSum = 0;
            do {
                if (N->DepotId == 0) {
                    if ((DemandSum += N->Demand) > Capacity)
                        P += DemandSum - Capacity;
                    if (P > CurrentPenalty ||
                        (P == CurrentPenalty && CurrentGain <= 0)) {
                        StartRoute = CurrentRoute;
                        return CurrentPenalty + (CurrentGain > 0);
                    }
                }
                N = SUC(N);
            } while (N->DepotId == 0);
        } while (N != StartRoute);
    }
  CapDone:
    if (PickupDeliveryUsed) {
        /* Precedence walk: one pass from the Depot. A node with
           Delivery != 0 is a pickup, a node with Pickup != 0 is a
           delivery, and the field holds the Id of the partner. PdStamp
           identifies the route: it advances at every depot node, and a
           pickup stores it in PdSeen. A delivery whose pickup does not
           carry the stamp of the route has not been preceded by it in
           this route and adds one unit. The count is exact, one unit
           per violated pair; LKH-3's Penalty_PDTSP charges some
           violations more than once, and both are 0 for the same tours.
           PdStamp is unsigned, so that its wrap-around is defined. */
        static unsigned PdStamp = 0;
        ++PdStamp;
        N = SUC(Depot);
        while (N != Depot) {
            if (N->DepotId != 0)
                ++PdStamp;
            else if (N->Delivery)
                N->PdSeen = PdStamp;
            else if (N->Pickup &&
                     NodeSet[N->Pickup].PdSeen != PdStamp) {
                P++;
                if (P > CurrentPenalty ||
                    (P == CurrentPenalty && CurrentGain <= 0))
                    return CurrentPenalty + (CurrentGain > 0);
            }
            N = SUC(N);
        }
    }
    if (TimeWindowsUsed) {
        long long Sum;
        /* No pending move and no virtual candidate: the ring is the
           committed tour. It is walked in full and the cache is stored.
           Every such call is made with CurrentPenalty at LLONG_MAX, so
           there is no early stop to observe. */
        if (Moves == 0 && !VirtualOn)
            return P + TwWalkBuild();
        /* A candidate: the committed tour with the moves on MoveStack
           applied, or with the virtual move. */
        if (TwCacheValid) {
            long long Ptw = TwWalkCached(P);
            if (Ptw >= 0)
                return Ptw;
        }
        if (VirtualOn)
            eprintf("Penalty: virtual candidate without the time-window "
                    "cache");
        /* The plain walk, for a candidate that the cached walk does not
           handle. */
        Sum = Depot->Earliest;
        N = Depot;
        do {
            Sum += N->ServiceTime;
            Sum += (C(N, SUC(N)) - N->Pi - SUC(N)->Pi) / Precision;
            N = SUC(N);
            if (N->DepotId != 0) {
                /* Back at the depot, at a copy or at the Depot itself:
                   check the return against the deadline of the depot and
                   start the clock of the next vehicle. */
                if (Sum > Depot->Latest) {
                    P += Sum - Depot->Latest;
                    if (P > CurrentPenalty ||
                        (P == CurrentPenalty && CurrentGain <= 0))
                        return CurrentPenalty + (CurrentGain > 0);
                }
                Sum = Depot->Earliest;
            } else if (Sum < N->Earliest)
                Sum = N->Earliest;
            else if (Sum > N->Latest) {
                P += Sum - N->Latest;
                if (P > CurrentPenalty ||
                    (P == CurrentPenalty && CurrentGain <= 0))
                    return CurrentPenalty + (CurrentGain > 0);
            }
        } while (N != Depot);
    }
    return P;
}

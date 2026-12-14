#include "LKH.h"

/*
 * ChooseInitialTour.c -- the start tour of a trial.
 *
 * ChooseInitialTour leaves in the Suc/Pred ring the tour from which
 * LinKernighan descends. A trial starts in one of two ways.
 *
 * Construction: the first trial, and every trial of a rebuild restart
 * (KICK_TYPE = 0). The tour is built by the randomized walk of LKH's
 * ChooseInitialTour over the out-lists. From the current node N the
 * walk goes to an unvisited node NextN chosen at random among, in this
 * order of preference,
 *   A. the out-list entries joined to N by a fixed edge (the rule of
 *      LKH; ReadProblem rejects fixed edges, so it never applies);
 *   B. from the second trial on, the out-list entries whose arc
 *      N->NextN is an arc of the best tour of the run or of the best
 *      tour before it;
 *   C. all out-list entries;
 *   D. the next unvisited node of the node list.
 * Case B is where a rebuild restart inherits from the tours found so
 * far. It differs from LKH in two points. Membership in a tour is
 * tested for the arc in its direction (N->BestSuc == NextN): the
 * reverse of a tour arc is a different arc when costs are asymmetric.
 * And the candidate need not have Alpha 0: with out-lists taken from a
 * heatmap, Alpha is the position of the entry in the list, so exactly
 * one entry per node has Alpha 0, and that condition would leave the
 * walk almost nothing of the best tour to follow. After the walk the
 * tour is put in deadline order if the instance has time windows (first
 * trial only) and the depot copies are placed so that the routes respect
 * the capacity as far as a first-fit split can.
 *
 * Kick restart: from the second trial on when KICK_TYPE > 0. The best
 * tour of the run is restored and perturbed by a random K-swap kick
 * (KSwapKick). Under a capacity constraint the kicked ring is then
 * repaired; the function ChooseInitialTour below states the rules.
 *
 * Vehicles. A fleet of Salesmen vehicles is represented by Salesmen - 1
 * copies of the depot, which ReadProblem appends to the node set. The
 * depot and its copies are the nodes with DepotId != 0. The tour is one
 * directed ring over all nodes; the depot nodes cut it into Salesmen
 * routes, each made of the customers between a depot node and the next
 * one (none if two depot nodes are adjacent: an unused vehicle). The
 * repairs below move depot nodes only; the customers keep their order.
 * They are heuristics: an overload that they leave behind is counted by
 * Penalty() and left to the search, which works in repair mode while
 * the penalty is positive (Moves.c).
 */

/* Number of trials after which a depot repair that follows a kick is
   kept only if it lowers the penalty (see ChooseInitialTour). */
#define REPAIR_IF_BETTER_AFTER 100

/*
 * First-fit placement of the depot copies. The customers keep their
 * order in the ring, starting from the Depot. The depot copies are taken
 * out and put back one at a time: a new route is opened in front of a
 * customer whose demand would push the load of the current route above
 * Capacity, provided that this load is positive and a copy is left.
 * Copies that are left over become empty routes at the end of the ring.
 * The last route takes all remaining customers, so the result can
 * still be overloaded. Does nothing without a capacity constraint.
 */
static void PlaceDepotsFirstFit(void)
{
    Node *N, *Cur;
    Node **Cust, **Copy;
    int NCust = 0, NCopy = 0, Used = 0, i;
    long long Load = 0;

    if (Capacity <= 0)
        return;
    Cust = (Node **) malloc(Dimension * sizeof(Node *));
    Copy = (Node **) malloc(Dimension * sizeof(Node *));
    N = Depot;
    do {
        if (N->DepotId == 0)
            Cust[NCust++] = N;
        else if (N != Depot)
            Copy[NCopy++] = N;
    } while ((N = N->Suc) != Depot);
    Cur = Depot;
    for (i = 0; i < NCust; i++) {
        if (Load > 0 && Load + Cust[i]->Demand > Capacity &&
            Used < NCopy) {
            Link(Cur, Copy[Used]);
            Cur = Copy[Used++];
            Load = 0;
        }
        Link(Cur, Cust[i]);
        Cur = Cust[i];
        Load += Cust[i]->Demand;
    }
    while (Used < NCopy) {          /* left-over copies: empty routes */
        Link(Cur, Copy[Used]);
        Cur = Copy[Used++];
    }
    Link(Cur, Depot);
    free(Cust);
    free(Copy);
}

/*
 * Returns 1 if the running load stays within Capacity on every route
 * of the ring, 0 otherwise.
 */
static int CapacityFeasible(void)
{
    Node *N = Depot;
    long long Load = 0;

    do {
        if (N->DepotId != 0)
            Load = 0;
        else if ((Load += N->Demand) > Capacity)
            return 0;
    } while ((N = N->Suc) != Depot);
    return 1;
}

/*
 * Local repair of overloaded routes. The ring is walked route by route
 * from the Depot. When the load of a route exceeds Capacity at a
 * customer N, the depot node that ends this route is moved to just in
 * front of N: N and the customers behind it now open the next route,
 * whose load is checked in turn as the walk goes on. An overload of the
 * last route (the one that ends at the Depot) is left as it is.
 *
 * Unlike the first-fit placement, this changes arcs only where a route
 * is overloaded. The rest of the ring keeps the arcs of the kicked best
 * tour, which is what keeps the set of active nodes small at the start
 * of the descent (LinKernighan.c).
 */
static void RepairOverload(void)
{
    Node *N, *B, *Prev;
    long long Load = 0;

    if (Capacity <= 0)
        return;
    N = Depot->Suc;
    while (N != Depot) {
        if (N->DepotId != 0) {          /* a new route starts */
            Load = 0;
            N = N->Suc;
            continue;
        }
        if ((Load += N->Demand) > Capacity) {
            /* B = the depot node that ends this route */
            for (B = N; B->DepotId == 0; B = B->Suc)
                if (B == Depot)
                    break;
            if (B == Depot)             /* last route: nothing to move */
                break;
            /* take B out and put it back between PRED(N) and N */
            Prev = N->Pred;
            Link(B->Pred, B->Suc);
            Link(Prev, B);
            Link(B, N);
            Load = 0;                   /* N is the first customer of */
            Load += N->Demand;          /* the next route */
        }
        N = N->Suc;
    }
}

/*
 * Applies Repair to the ring and keeps the result only if it lowers the
 * penalty; otherwise the ring is put back as it was. No move is pending
 * when this is called (Moves == 0) and CurrentPenalty is raised to its
 * maximum for the two evaluations, so Penalty() makes full walks and
 * returns exact values. The cache of the time-window walk that these
 * calls store is stored again at the start of LinKernighan.
 */
static void RepairIfBetter(void (*Repair) (void))
{
    static Node **SaveSuc = 0, **SavePred = 0;
    long long P1, P2, SaveCP = CurrentPenalty;
    int q;

    if (!SaveSuc) {
        SaveSuc = (Node **) malloc((Dimension + 1) * sizeof(Node *));
        SavePred = (Node **) malloc((Dimension + 1) * sizeof(Node *));
        if (!SaveSuc || !SavePred)
            eprintf("RepairIfBetter: out of memory");
    }
    CurrentPenalty = LLONG_MAX;
    P1 = Penalty();
    for (q = 1; q <= Dimension; q++) {
        SaveSuc[q] = NodeSet[q].Suc;
        SavePred[q] = NodeSet[q].Pred;
    }
    Repair();
    P2 = Penalty();
    if (P2 >= P1)
        for (q = 1; q <= Dimension; q++) {
            NodeSet[q].Suc = SaveSuc[q];
            NodeSet[q].Pred = SavePred[q];
        }
    CurrentPenalty = SaveCP;
}

/* Order of ScheduleByDeadline: by Latest, then Earliest, then Id. */
static int CmpDeadline(const void *a, const void *b)
{
    const Node *na = *(Node * const *) a, *nb = *(Node * const *) b;
    if (na->Latest != nb->Latest)
        return na->Latest < nb->Latest ? -1 : 1;
    if (na->Earliest != nb->Earliest)
        return na->Earliest < nb->Earliest ? -1 : 1;
    return na->Id - nb->Id;
}

/*
 * Time windows, first trial only: replaces the constructed tour by the
 * earliest-deadline-first order, that is, the Depot followed by all
 * other nodes sorted by CmpDeadline. Waiting at a node is free and the
 * penalty counts lateness only, which makes this order a natural start.
 * Depot copies carry the default window [0, INT_MAX] and so come after
 * every customer that has a deadline; under a capacity constraint
 * PlaceDepotsFirstFit, which is called next, places them between the
 * customers. Later constructions (rebuild restarts) are not reordered:
 * they would all start from this same tour.
 */
static void ScheduleByDeadline(void)
{
    Node *N, *Cur;
    Node **Cust;
    int NCust = 0, i;

    if (!TimeWindowsUsed || Trial > 1)
        return;
    Cust = (Node **) malloc(Dimension * sizeof(Node *));
    N = Depot;
    do {
        if (N != Depot)
            Cust[NCust++] = N;
    } while ((N = N->Suc) != Depot);
    qsort(Cust, NCust, sizeof(Node *), CmpDeadline);
    Cur = Depot;
    for (i = 0; i < NCust; i++) {
        Link(Cur, Cust[i]);
        Cur = Cust[i];
    }
    Link(Cur, Depot);
    free(Cust);
}

void ChooseInitialTour()
{
    Node *N, *NextN, *FirstAlternative, *Last;
    Candidate *NN;
    int Alternatives, Count, i;

    if (KickType > 0 && Trial > 1) {
        /* Kick restart: restore the best tour of the run and kick it. */
        for (Last = FirstNode; (N = Last->BestSuc) != FirstNode; Last = N)
            Follow(N, Last);
        KSwapKick(KickType);
        /* Depot repair after the kick.
           Capacity with time windows, no pickup and delivery: only a
           ring that violates the capacity is repaired, and locally
           (RepairOverload), so that the rest of the ring keeps the arcs
           of the best tour.
           All other classes: the depot copies are placed first-fit
           (PlaceDepotsFirstFit; no effect without capacity).
           After REPAIR_IF_BETTER_AFTER trials a repair is kept only if
           it lowers the penalty of the kicked ring; in the second group
           this applies to instances without time windows and without
           pickup and delivery. */
        if (Capacity > 0 && TimeWindowsUsed && !PickupDeliveryUsed) {
            if (!CapacityFeasible()) {
                if (Trial > REPAIR_IF_BETTER_AFTER)
                    RepairIfBetter(RepairOverload);
                else
                    RepairOverload();
            }
        } else if (Trial > REPAIR_IF_BETTER_AFTER && !TimeWindowsUsed &&
                   !PickupDeliveryUsed)
            RepairIfBetter(PlaceDepotsFirstFit);
        else
            PlaceDepotsFirstFit();
        return;
    }

Start:
    /* Mark all nodes as "not chosen" by setting their V field to zero */
    N = FirstNode;
    do
        N->V = 0;
    while ((N = N->Suc) != FirstNode);
    Count = 0;

    /* Choose FirstNode without two incident fixed or common candidate
       edges */
    do {
        if (FixedCandidates(N) < 2)
            break;
    }
    while ((N = N->Suc) != FirstNode);

    /* Move nodes with two incident fixed or common candidate edges in
       front of FirstNode */
    for (Last = FirstNode->Pred; N != Last; N = NextN) {
        NextN = N->Suc;
        if (FixedCandidates(N) == 2)
            Follow(N, Last);
    }
    /* Mark FirstNode as chosen */
    FirstNode->V = 1;
    N = FirstNode;

    /* Loop as long as not all nodes have been chosen */
    while (N->Suc != FirstNode) {
        FirstAlternative = 0;
        Alternatives = 0;
        Count++;

        /* Case A */
        for (NN = N->CandidateSet; NN && (NextN = NN->To); NN++) {
            if (!NextN->V && Fixed(N, NextN)) {
                Alternatives++;
                NextN->Next = FirstAlternative;
                FirstAlternative = NextN;
            }
        }
        if (Alternatives == 0 && Trial > 1) {
            /* Case B: the arc N->NextN is an arc of the best tour of
               the run or of the best tour before it */
            for (NN = N->CandidateSet; NN && (NextN = NN->To); NN++) {
                if (!NextN->V && FixedCandidates(NextN) < 2 &&
                    (N->BestSuc == NextN || N->NextBestSuc == NextN)) {
                    Alternatives++;
                    NextN->Next = FirstAlternative;
                    FirstAlternative = NextN;
                }
            }
        }
        if (Alternatives == 0) {
            /* Case C */
            for (NN = N->CandidateSet; NN && (NextN = NN->To); NN++) {
                if (!NextN->V && FixedCandidates(NextN) < 2) {
                    Alternatives++;
                    NextN->Next = FirstAlternative;
                    FirstAlternative = NextN;
                }
            }
        }
        if (Alternatives == 0) {
            /* Case D (actually not really a random choice) */
            NextN = N->Suc;
            while ((FixedCandidates(NextN) == 2 ||
                    Forbidden(N, NextN)) && NextN->Suc != FirstNode)
                NextN = NextN->Suc;
            if (FixedCandidates(NextN) == 2 || Forbidden(N, NextN)) {
                FirstNode = N;
                goto Start;
            }
        } else {
            NextN = FirstAlternative;
            if (Alternatives > 1) {
                /* Select NextN at random among the alternatives */
                i = Random() % Alternatives;
                while (i--)
                    NextN = NextN->Next;
            }
        }
        /* Include NextN as the successor of N */
        Follow(NextN, N);
        N = NextN;
        N->V = 1;
    }
    if (Forbidden(N, N->Suc)) {
        FirstNode = N;
        goto Start;
    }
    ScheduleByDeadline();           /* time windows, first trial only */
    PlaceDepotsFirstFit();              /* place the depot copies first-fit */
    if (MaxTrials == 0) {
        long long Cost = 0;
        N = FirstNode;
        do
            Cost += C(N, N->Suc) - N->Pi - N->Suc->Pi;
        while ((N = N->Suc) != FirstNode);
        Cost /= Precision;
        if (Cost < BetterCost) {
            BetterCost = Cost;
            RecordBetterTour();
        }
    }
}

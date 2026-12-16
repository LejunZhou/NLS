/*
 * ReadProblem.c -- the problem file.
 *
 * The ReadProblem function reads the problem file, creates the nodes
 * and stores the arc costs. The file is a TSPLIB file with an explicit
 * full cost matrix:
 *
 *   NAME, COMMENT, TYPE (TSP, ATSP, TSPTW or ACVRP), DIMENSION,
 *   EDGE_WEIGHT_TYPE (EXPLICIT), EDGE_WEIGHT_FORMAT (FULL_MATRIX),
 *   EDGE_WEIGHT_SECTION, EOF
 *
 * Constraints are given by further entries, in any combination that
 * the checks at the end of ReadProblem accept:
 *
 *   capacity             CAPACITY, VEHICLES, DEMAND_SECTION,
 *                        DEPOT_SECTION
 *   time windows         TIME_WINDOW_SECTION, SERVICE_TIME,
 *                        SERVICE_TIME_SECTION
 *   pickup and delivery  PICKUP_AND_DELIVERY_SECTION
 *
 * A FIXED_EDGES_SECTION is read and then rejected: the search does not
 * support fixed edges. The readers of the set and zone sections of
 * LKH-AMZ (GTSP_SETS, ZONE_PATH_SECTION and so on) are kept, but the
 * search does not evaluate these constraints.
 *
 * Two things differ from LKH. First, an asymmetric instance is not
 * transformed into a symmetric one with twice the nodes: there is one
 * node per node of the problem, every node has a full row of costs,
 * and the cost of arc a->b is a->C[b->Id]. Second, a problem with m
 * vehicles (TYPE ACVRP) is solved as one tour over the FileDimension nodes
 * of the file and m - 1 copies of the depot. The depot and its copies
 * cut the tour into m routes. Dimension counts the copies.
 * EDGE_WEIGHT_SECTION, DEMAND_SECTION, TIME_WINDOW_SECTION and
 * PICKUP_AND_DELIVERY_SECTION list the FileDimension nodes of the file
 * only; SERVICE_TIME_SECTION has one line for each of the Dimension
 * nodes, the depot copies included.
 *
 * Arc costs must be integers. Time windows and service times are read
 * as reals, but the clock of the penalty is an integer (Penalty.c).
 */

#include "LKH.h"
#include "Heap.h"
#include "FastRead.h"

static const char Delimiters[] = " :=\n\t\r\f\v\xef\xbb\xbf";
static void CheckSpecificationPart(void);
static char *Copy(char *S);
static void CreateNodes(void);
static int FixEdge(Node * Na, Node * Nb);
static void Read_CAPACITY(void);
static void Read_DEMAND_SECTION(void);
static void Read_DEPOT_SECTION(void);
static void Read_DIMENSION(void);
static void Read_EDGE_WEIGHT_FORMAT(void);
static void Read_EDGE_WEIGHT_SECTION(void);
static void Read_EDGE_WEIGHT_TYPE(void);
static void Read_FIXED_EDGES_SECTION(void);
static void Read_GTSP_SETS(void);
static void Read_GTSP_SET_SECTION(void);
static void Read_NAME(void);
static void Read_PICKUP_AND_DELIVERY_SECTION(void);
static void Read_SERVICE_TIME(void);
static void Read_SERVICE_TIME_SECTION(void);
static void Read_SUPER_GTSP_SETS(void);
static void Read_SUPER_GTSP_SET_SECTION(void);
static void Read_SUPER_ZONE_NEIGHBOR_SECTION(void);
static void Read_SUPER_ZONE_PATH_SECTION(void);
static void Read_SUPER_ZONE_PRECEDENCE_SECTION(void);
static void Read_SUPER_SUPER_GTSP_SETS(void);
static void Read_SUPER_SUPER_GTSP_SET_SECTION(void);
static void Read_SUPER_SUPER_ZONE_NEIGHBOR_SECTION(void);
static void Read_SUPER_SUPER_ZONE_PATH_SECTION(void);
static void Read_SUPER_SUPER_ZONE_PRECEDENCE_SECTION(void);
static void Read_TIME_WINDOW_SECTION(void);
static void Read_TYPE(void);
static void Read_VEHICLES(void);
static void Read_ZONE_NEIGHBOR_SECTION(void);
static void Read_ZONE_PATH_SECTION(void);
static void Read_ZONE_PRECEDENCE_SECTION(void);
static void Read_ZONE_SECTION(ZoneConstraint ** First, char * SectionName);

void ReadProblem()
{
    int i, j;
    char *Line, *Keyword;

    if (!(ProblemFile = fopen(ProblemFileName, "r")))
        eprintf("Cannot open PROBLEM_FILE: \"%s\"", ProblemFileName);
    if (TraceLevel >= 1)
        printff("Reading PROBLEM_FILE: \"%s\" ... ", ProblemFileName);
    FirstNode = 0;
    WeightType = WeightFormat = ProblemType = -1;
    Name = Copy("Unnamed");
    Type = EdgeWeightType = EdgeWeightFormat = 0;
    Distance = 0;
    C = 0;
    c = 0;
    while ((Line = ReadLine(ProblemFile))) {
        if (!(Keyword = strtok(Line, Delimiters)))
            continue;
        for (i = 0; i < (int) strlen(Keyword); i++)
            Keyword[i] = (char) toupper(Keyword[i]);
        if (!strcmp(Keyword, "COMMENT"));
        else if (!strcmp(Keyword, "CAPACITY"))
            Read_CAPACITY();
        else if (!strcmp(Keyword, "DEMAND_SECTION"))
            Read_DEMAND_SECTION();
        else if (!strcmp(Keyword, "DEPOT_SECTION"))
            Read_DEPOT_SECTION();
        else if (!strcmp(Keyword, "DIMENSION"))
            Read_DIMENSION();
        else if (!strcmp(Keyword, "EDGE_WEIGHT_FORMAT"))
            Read_EDGE_WEIGHT_FORMAT();
        else if (!strcmp(Keyword, "EDGE_WEIGHT_SECTION"))
            Read_EDGE_WEIGHT_SECTION();
        else if (!strcmp(Keyword, "EDGE_WEIGHT_TYPE"))
            Read_EDGE_WEIGHT_TYPE();
        else if (!strcmp(Keyword, "EOF"))
            break;
        else if (!strcmp(Keyword, "FIXED_EDGES_SECTION"))
            Read_FIXED_EDGES_SECTION();
        else if (!strcmp(Keyword, "GTSP_SETS"))
            Read_GTSP_SETS();
        else if (!strcmp(Keyword, "GTSP_SET_SECTION"))
            Read_GTSP_SET_SECTION();
        else if (!strcmp(Keyword, "NAME"))
            Read_NAME();
        else if (!strcmp(Keyword, "PICKUP_AND_DELIVERY_SECTION"))
            Read_PICKUP_AND_DELIVERY_SECTION();
        else if (!strcmp(Keyword, "SERVICE_TIME"))
            Read_SERVICE_TIME();
        else if (!strcmp(Keyword, "SERVICE_TIME_SECTION"))
            Read_SERVICE_TIME_SECTION();
        else if (!strcmp(Keyword, "SUPER_GTSP_SETS"))
            Read_SUPER_GTSP_SETS();
        else if (!strcmp(Keyword, "SUPER_GTSP_SET_SECTION"))
            Read_SUPER_GTSP_SET_SECTION();
        else if (!strcmp(Keyword, "SUPER_SUPER_GTSP_SETS"))
            Read_SUPER_SUPER_GTSP_SETS();
        else if (!strcmp(Keyword, "SUPER_SUPER_GTSP_SET_SECTION"))
            Read_SUPER_SUPER_GTSP_SET_SECTION();
        else if (!strcmp(Keyword, "TIME_WINDOW_SECTION"))
            Read_TIME_WINDOW_SECTION();
        else if (!strcmp(Keyword, "TYPE"))
            Read_TYPE();
        else if (!strcmp(Keyword, "VEHICLES"))
            Read_VEHICLES();
        else if (!strcmp(Keyword, "ZONE_NEIGHBOR_SECTION"))
            Read_ZONE_NEIGHBOR_SECTION();
        else if (!strcmp(Keyword, "ZONE_PATH_SECTION"))
            Read_ZONE_PATH_SECTION();
        else if (!strcmp(Keyword, "ZONE_PRECEDENCE_SECTION"))
            Read_ZONE_PRECEDENCE_SECTION();
        else if (!strcmp(Keyword, "SUPER_ZONE_NEIGHBOR_SECTION"))
            Read_SUPER_ZONE_NEIGHBOR_SECTION();
        else if (!strcmp(Keyword, "SUPER_ZONE_PATH_SECTION"))
            Read_SUPER_ZONE_PATH_SECTION();
        else if (!strcmp(Keyword, "SUPER_ZONE_PRECEDENCE_SECTION"))
            Read_SUPER_ZONE_PRECEDENCE_SECTION();
        else if (!strcmp(Keyword, "SUPER_SUPER_ZONE_NEIGHBOR_SECTION"))
            Read_SUPER_SUPER_ZONE_NEIGHBOR_SECTION();
        else if (!strcmp(Keyword, "SUPER_SUPER_ZONE_PATH_SECTION"))
            Read_SUPER_SUPER_ZONE_PATH_SECTION();
        else if (!strcmp(Keyword, "SUPER_SUPER_ZONE_PRECEDENCE_SECTION"))
            Read_SUPER_SUPER_ZONE_PRECEDENCE_SECTION();
        else
            eprintf("Unknown keyword: %s", Keyword);
    }
    /* Every problem needs its cost matrix. Without the section no arc
       has a cost, and a file without any data section has no nodes. */
    if (!CostMatrix)
        eprintf("EDGE_WEIGHT_SECTION is missing");
    Swaps = 0;

    /* Adjust parameters */
    if (Seed == 0)
        Seed = (unsigned) time(0);
    if (Precision == 0)
        Precision = 100;
    if (KickType > Dimension / 2)
        KickType = Dimension / 2;
    if (Runs == 0)
        Runs = 10;
    if (MaxCandidates > Dimension - 1)
        MaxCandidates = Dimension - 1;
    if (AscentCandidates > Dimension - 1)
        AscentCandidates = Dimension - 1;
    if (InitialPeriod < 0) {
        InitialPeriod = Dimension / 2;
        if (InitialPeriod < 100)
            InitialPeriod = 100;
    }
    if (Excess < 0)
        Excess = 1.0 / DimensionSaved;
    if (MaxTrials == -1)
        MaxTrials = 8 * DimensionSaved;

    /* Default restart of a large instance without constraints. Unless
       the parameter file has a KICK_TYPE entry, an instance with one
       vehicle, no capacity, time window or pickup-and-delivery
       constraint and at least REBUILD_DEFAULT_MIN_N nodes uses rebuild
       restarts (KICK_TYPE = 0). A k-swap kick changes only k arcs of
       the tour, which perturbs a tour of that size too little. */
/* Number of nodes from which rebuild restarts are the default */
#define REBUILD_DEFAULT_MIN_N 500
    if (!KickTypeGiven && KickType > 0 && Capacity == 0 &&
        !TimeWindowsUsed && !PickupDeliveryUsed && Salesmen == 1 &&
        Dimension >= REBUILD_DEFAULT_MIN_N) {
        KickType = 0;
        if (TraceLevel >= 1)
            printff("Default restart: KICK_TYPE = 0 (rebuild restarts; "
                    "no constraints and DIMENSION >= %d)\n",
                    REBUILD_DEFAULT_MIN_N);
    }
    HeapMake(Dimension);
    /* Checks on the problem as a whole. They are made here, after all
       sections have been read, so that they do not depend on the order
       of the sections. */
    /* The depot must be an existing node: it is dereferenced below. */
    if (MTSPDepot > Dimension)
        eprintf("DEPOT_SECTION: depot %d out of range "
                "(DIMENSION with depot copies = %d)", MTSPDepot, Dimension);
    /* Only one run is supported. Merging the tours of several runs
       (MergeTourWithBestTour) addresses the nodes of LKH's transformed
       instance, which do not exist here. */
    if (Runs > 1)
        eprintf("RUNS must be 1 (got %d)", Runs);
    /* Several vehicles need copies of the depot, and those are
       created for TYPE ACVRP only. */
    if (Salesmen > 1 && ProblemType != ACVRP)
        eprintf("VEHICLES: several vehicles are supported only "
                "for TYPE ACVRP");
    /* CreateNodes makes the depot copies when the first data section
       is read. A VEHICLES entry after that point would change Salesmen
       without creating the copies. */
    if (ProblemType == ACVRP && Dimension != FileDimension + Salesmen - 1)
        eprintf("VEHICLES must appear before the first data section "
                "(depot copies were created for %d vehicle(s), the file "
                "declares %d)", Dimension - FileDimension + 1, Salesmen);
    Depot = &NodeSet[MTSPDepot];
    Depot->DepotId = 1;
    for (i = Dim + 1; i <= DimensionSaved; i++)
        NodeSet[i].DepotId = i - Dim + 1;
    /* Dim equals DimensionSaved (CreateNodes), so the loop above has
       no iterations; the depot copies of an ACVRP are numbered below. */
    if (ProblemType == ACVRP) {
        /* The depot copies FileDimension+1..Dimension get the depot numbers
           2..Salesmen. */
        if (MTSPDepot != 1)
            eprintf("ACVRP: depot must be node 1 (DEPOT_SECTION)");
        if (Capacity <= 0)
            eprintf("ACVRP: CAPACITY not specified");
        for (i = FileDimension + 1; i <= Dimension; i++)
            NodeSet[i].DepotId = i - FileDimension + 1;
    }
    /* Fixed edges are not supported. The moves of the search, the
       start tours for constrained problems (the deadline order under
       time windows, the placement of the depot copies under capacity)
       and the moves that repair a violated constraint relink arcs
       without regard to fixed edges, so a tour would not keep them. */
    for (i = 1; i <= Dim; i++)
        if (NodeSet[i].FixedTo1)
            eprintf("FIXED_EDGES_SECTION: fixed edges are not supported");
    /* Pickup and delivery may be combined with capacity, time windows
       and several vehicles. Demands come from DEMAND_SECTION only (the
       demand and time fields of PICKUP_AND_DELIVERY_SECTION must be
       zero), so these checks see the final data whatever the order of
       the sections. */
    if (PickupDeliveryUsed) {
        if (Depot->Pickup || Depot->Delivery)
            eprintf("PICKUP_AND_DELIVERY_SECTION: depot cannot be "
                    "paired");
        if (Capacity > 0) {
            /* Sign convention of the demands: +d at a pickup node, -d
               at its delivery node, and the vehicle leaves the depot
               empty. A node without a partner is an ordinary customer
               with a demand >= 0. The capacity penalty sums the
               demands along a route; under this convention it is zero
               exactly when the load never exceeds the capacity. */
            if (Depot->Demand != 0)
                eprintf("DEMAND_SECTION: depot demand must be 0 "
                        "under pickup-and-delivery");
            /* The signs are tested before the sums of the pairs, so
               that the more specific error is the one reported. */
            for (i = 1; i <= FileDimension; i++) {
                Node *N = &NodeSet[i];
                if (N->DepotId)
                    continue;
                if (N->Delivery) {              /* pickup node */
                    if (N->Demand < 0)
                        eprintf("DEMAND_SECTION: negative demand for "
                                "pickup node %d", i);
                } else if (N->Pickup) {         /* delivery node */
                    if (N->Demand > 0)
                        eprintf("DEMAND_SECTION: positive demand for "
                                "delivery node %d", i);
                } else if (N->Demand < 0)
                    eprintf("DEMAND_SECTION: negative demand for "
                            "unpaired node %d", i);
            }
            for (i = 1; i <= FileDimension; i++) {
                Node *N = &NodeSet[i];
                if (N->Delivery && !N->DepotId &&
                    N->Demand + NodeSet[N->Delivery].Demand != 0)
                    eprintf("DEMAND_SECTION: pair %d/%d demands "
                            "do not sum to zero", i, N->Delivery);
            }
            /* A capacity with all demands zero constrains nothing; the
               demands are most likely missing from DEMAND_SECTION. */
            for (i = 1; i <= FileDimension; i++)
                if (NodeSet[i].Demand != 0)
                    break;
            if (i > FileDimension)
                eprintf("CAPACITY declared but every demand is 0 "
                        "under pickup-and-delivery: demands must be "
                        "given in DEMAND_SECTION");
        }
    }
    /* Without pickup and delivery a demand must not be negative. */
    if (!PickupDeliveryUsed && Capacity > 0)
        for (i = 1; i <= FileDimension; i++)
            if (NodeSet[i].Demand < 0 && !NodeSet[i].DepotId)
                eprintf("DEMAND_SECTION: negative demand for node %d "
                        "(signed demands need PICKUP_AND_DELIVERY_"
                        "SECTION)", i);
    /* A SERVICE_TIME entry applies to every node and takes precedence
       over a SERVICE_TIME_SECTION, as in LKH-3. The depot and its
       copies have service time 0: the clock of a route starts when the
       vehicle leaves the depot. */
    if (ServiceTime != 0)
        for (i = 1; i <= Dim; i++)
            NodeSet[i].ServiceTime = ServiceTime;
    for (i = 1; i <= Dim; i++)
        if (NodeSet[i].DepotId)
            NodeSet[i].ServiceTime = 0;
    if (CostMatrix == 0 && Dimension <= MaxMatrixDimension &&
        Distance != 0 && Distance != Distance_EXPLICIT &&
        Distance != Distance_ATSP && Distance != Distance_FULL_MATRIX) {
        Node *Ni, *Nj;
        CostMatrix =
            (int *) calloc((size_t) Dim * (Dim - 1) / 2, sizeof(int));
        Ni = FirstNode->Suc;
        do {
            Ni->C =
                &CostMatrix[(size_t) (Ni->Id - 1) * (Ni->Id - 2) / 2] - 1;
            if (Ni->Id <= Dim)
                for (Nj = FirstNode; Nj != Ni; Nj = Nj->Suc)
                    Ni->C[Nj->Id] = Fixed(Ni, Nj) ? 0 : Distance(Ni, Nj);
            else
                for (Nj = FirstNode; Nj != Ni; Nj = Nj->Suc)
                    Ni->C[Nj->Id] = 0;
        }
        while ((Ni = Ni->Suc) != FirstNode);
        c = 0;
        WeightType = EXPLICIT;
    }
    C = WeightType == EXPLICIT ? C_EXPLICIT : C_FUNCTION;
    D = WeightType == EXPLICIT ? D_EXPLICIT : D_FUNCTION;
    /* The search reads arc costs through the inline function SearchCost
       (LKH.h), which assumes this configuration. It is the one that
       Read_EDGE_WEIGHT_SECTION sets up. */
    assert(C == C_FUNCTION && D == D_FUNCTION &&
           Distance == Distance_FULL_MATRIX);
    /* CS holds the cost rows multiplied by Precision. The search
       reads CS[j] where LKH computes C[j] * Precision at every lookup.
       C keeps the costs of the problem file for the code that needs
       them unscaled, such as Distance and the integer-clock walks of
       the time-window penalty. CostMatrix is the full Dimension x
       Dimension matrix of Read_EDGE_WEIGHT_SECTION, so a row of CS has
       Dimension entries and, like a row of C, is indexed from 1.

       The search adds and compares these values as ints, so the cost
       of every arc times Precision must lie in the range of int. The
       product is formed in 64 bits for the test. An entry on the
       diagonal is not the cost of an arc and no move reads it: it is
       not rejected here, so that a file may hold any marker there, and
       it is stored truncated to an int. TwExactInt (Penalty.c) does
       look at it: a marker whose product with Precision does not fit
       in an int makes the time-window walks keep their double
       arithmetic and, under time windows, switches the capacity filter
       off. With integral time data the tours are the same. */
    if (CostMatrix) {
        int *CostScaled =
            (int *) calloc((size_t) Dimension * Dimension, sizeof(int));
        for (i = 1; i <= Dimension; i++) {
            Node *N = &NodeSet[i];
            N->CS = &CostScaled[(size_t) (N->Id - 1) * Dimension] - 1;
            for (j = 1; j <= Dimension; j++) {
                long long Scaled = (long long) N->C[j] * Precision;
                if (j != i && (Scaled > INT_MAX || Scaled < INT_MIN))
                    eprintf("EDGE_WEIGHT_SECTION: the cost %d of arc "
                            "(%d, %d) is too large: cost * PRECISION "
                            "(PRECISION = %d) must lie within [%d, %d]",
                            N->C[j], i, j, Precision, INT_MIN, INT_MAX);
                N->CS[j] = (int) Scaled;
            }
        }
    }
    if (TraceLevel >= 1) {
        printff("done\n");
        PrintParameters();
    }
    fclose(ProblemFile);
    if (InitialTourFileName)
        ReadTour(InitialTourFileName, &InitialTourFile);
    free(LastLine);
    LastLine = 0;
}

static void CheckSpecificationPart()
{
    if (ProblemType == -1)
        eprintf("TYPE is missing");
    if (Dimension < 3)
        eprintf("DIMENSION < 3 or not specified");
    if (WeightType == EXPLICIT && WeightFormat == -1 && !EdgeWeightFormat)
        eprintf("EDGE_WEIGHT_FORMAT is missing");
}

static char *Copy(char *S)
{
    char *Buffer;

    if (!S || strlen(S) == 0)
        return 0;
    Buffer = (char *) malloc(strlen(S) + 1);
    strcpy(Buffer, S);
    return Buffer;
}

/*
 * CreateNodes creates the nodes 1..Dimension and links them into a
 * ring in the order of their numbers. The first FileDimension nodes are the
 * nodes of the problem file. For an ACVRP with Salesmen vehicles the
 * nodes FileDimension+1..Dimension are Salesmen - 1 copies of the depot, so
 * that one tour through all nodes describes Salesmen routes, each from
 * one depot node to the next. Their costs are set by
 * Read_EDGE_WEIGHT_SECTION and their depot numbers by ReadProblem.
 * The function is called by the first data section that is read; a
 * new node has the time window [0, INT_MAX].
 */
static void CreateNodes()
{
    Node *Prev = 0, *N = 0;
    int i;

    if (Dimension <= 0)
        eprintf("DIMENSION is not positive (or not specified)");
    FileDimension = Dimension;
    if (ProblemType == ACVRP && Salesmen > 1)
        Dimension += Salesmen - 1;
    Dim = DimensionSaved = Dimension;
    NodeSet = (Node *) calloc(Dimension + 1, sizeof(Node));
    for (i = 1; i <= Dimension; i++, Prev = N) {
        N = &NodeSet[i];
        if (i == 1)
            FirstNode = N;
        else
            Link(Prev, N);
        N->Id = i;
        N->Latest = INT_MAX;
    }
    Link(N, FirstNode);
}

static int FixEdge(Node * Na, Node * Nb)
{
    if (!Na->FixedTo1 || Na->FixedTo1 == Nb)
        Na->FixedTo1 = Nb;
    else if (!Na->FixedTo2 || Na->FixedTo2 == Nb)
        Na->FixedTo2 = Nb;
    else
        return 0;
    if (!Nb->FixedTo1 || Nb->FixedTo1 == Na)
        Nb->FixedTo1 = Na;
    else if (!Nb->FixedTo2 || Nb->FixedTo1 == Na)
        Nb->FixedTo2 = Na;
    else
        return 0;
    return 1;
}

static void Read_NAME()
{
    if (!(Name = Copy(strtok(0, Delimiters))))
        eprintf("NAME: string expected");
}

static void Read_DEPOT_SECTION()
{
    int i;
    if (!fscanint(ProblemFile, &MTSPDepot))
        eprintf("DEPOT_SECTION: Integer expected");
    else if (MTSPDepot <= 0)
        eprintf("DEPOT_SECTION: Positive value expected");
    if (fscanint(ProblemFile, &i) && i != -1)
        eprintf("DEPOT_SECTION: Only one depot allowed");
}

static void Read_DIMENSION()
{
    char *Token = strtok(0, Delimiters);

    if (!Token || !sscanf(Token, "%d", &Dimension))
        eprintf("DIMENSION: Integer expected");
    if (Dimension < 0)
        eprintf("DIMENSION: < 0");
    DimensionSaved = Dim = Dimension;
}

static void Read_EDGE_WEIGHT_FORMAT()
{
    unsigned int i;

    if (!(EdgeWeightFormat = Copy(strtok(0, Delimiters))))
        eprintf("EDGE_WEIGHT_FORMAT: string expected");
    for (i = 0; i < strlen(EdgeWeightFormat); i++)
        EdgeWeightFormat[i] = (char) toupper(EdgeWeightFormat[i]);
    if (!strcmp(EdgeWeightFormat, "FULL_MATRIX"))
        WeightFormat = FULL_MATRIX;
    else
        eprintf("Unknown EDGE_WEIGHT_FORMAT: %s", EdgeWeightFormat);
}

/*
 * Read_EDGE_WEIGHT_SECTION reads the FileDimension x FileDimension cost
 * matrix of the problem file into a full Dimension x Dimension matrix:
 * C[j] of node i is the cost of arc i->j. The diagonal is read; no arc
 * cost is taken from it.
 * M becomes the largest cost off the diagonal. WeightType is set to -1
 * at the end, which makes ReadProblem choose C_FUNCTION and D_FUNCTION
 * (C_EXPLICIT and D_EXPLICIT read the lower triangle of a symmetric
 * matrix).
 */
static void Read_EDGE_WEIGHT_SECTION()
{
    Node *Ni;
    int i, j, n, W, Status;

    CheckSpecificationPart();
    if (!FirstNode)
        CreateNodes();
    n = Dimension;                  /* includes the depot copies */
    CostMatrix = (int *) calloc((size_t) n * n, sizeof(int));
    for (i = 1; i <= n; i++) {
        Ni = &NodeSet[i];
        Ni->C = &CostMatrix[(size_t) (Ni->Id - 1) * n] - 1;
    }
    switch (WeightFormat) {
    case FULL_MATRIX:
        /* The file holds FileDimension x FileDimension costs. */
        for (i = 1; i <= FileDimension; i++) {
            Ni = &NodeSet[i];
            for (j = 1; j <= FileDimension; j++) {
                /* ReadInt reads as fscanf(ProblemFile, "%d", &W) does.
                   A number that does not fit in an int is an error off
                   the diagonal; on the diagonal, which may hold any
                   marker, it is stored modulo 2^32, as fscanf stores
                   it. */
                if ((Status = ReadInt(ProblemFile, &W)) == 0)
                    eprintf("EDGE_WEIGHT_SECTION: Missing weight");
                if (Status < 0 && j != i)
                    eprintf("EDGE_WEIGHT_SECTION: the weight in row %d, "
                            "column %d does not fit in an int", i, j);
                Ni->C[j] = W;
                if (j != i && W > M)
                    M = W;
            }
        }
        break;
    }
    if (Dimension > FileDimension) {
        /* Depot copies (nodes FileDimension+1..Dimension) get the row and
           the column of the depot. An arc between two depot nodes
           costs 0, so an empty route costs nothing. The depot of an
           ACVRP must be node 1 (tested in ReadProblem). */
        for (i = FileDimension + 1; i <= Dimension; i++) {
            Ni = &NodeSet[i];
            for (j = 1; j <= FileDimension; j++)
                Ni->C[j] = NodeSet[MTSPDepot ? MTSPDepot : 1].C[j];
            for (j = FileDimension + 1; j <= Dimension; j++)
                Ni->C[j] = 0;
            Ni->C[MTSPDepot ? MTSPDepot : 1] = 0;
        }
        for (j = FileDimension + 1; j <= Dimension; j++) {
            for (i = 1; i <= FileDimension; i++)
                NodeSet[i].C[j] =
                    NodeSet[i].C[MTSPDepot ? MTSPDepot : 1];
            NodeSet[MTSPDepot ? MTSPDepot : 1].C[j] = 0;
        }
    }
    Distance = Distance_FULL_MATRIX;
    WeightType = -1;
}

static void Read_EDGE_WEIGHT_TYPE()
{
    unsigned int i;

    if (!(EdgeWeightType = Copy(strtok(0, Delimiters))))
        eprintf("EDGE_WEIGHT_TYPE: string expected");
    for (i = 0; i < strlen(EdgeWeightType); i++)
        EdgeWeightType[i] = (char) toupper(EdgeWeightType[i]);
    if (!strcmp(EdgeWeightType, "EXPLICIT")) {
        WeightType = EXPLICIT;
        Distance = Distance_EXPLICIT;
    } else
        eprintf("Unknown EDGE_WEIGHT_TYPE: %s", EdgeWeightType);
}

static void Read_FIXED_EDGES_SECTION()
{
    Node *Ni, *Nj;
    int i, j, Count = 0;

    CheckSpecificationPart();
    if (!FirstNode)
        CreateNodes();
    while (fscanint(ProblemFile, &i) && i != -1) {
        if (!fscanint(ProblemFile, &j))
            eprintf("FIXED_EDGES_SECTION: Missing node number");
        if (i < 1 || i > DimensionSaved || j < 1 || j > DimensionSaved)
            eprintf("FIXED_EDGES_SECTION: Node number out of range");
        Ni = &NodeSet[i];
        Nj = &NodeSet[j];
        if (!FixEdge(Ni, Nj))
            eprintf("FIXED_EDGES_SECTION: Illegal fix");
        Count++;
    }
    if (TraceLevel >= 1)
        printff("Fixed edges: %d\n", Count);
}

static void Read_TYPE()
{
    unsigned int i;

    if (!(Type = Copy(strtok(0, Delimiters))))
        eprintf("TYPE: string expected");
    for (i = 0; i < strlen(Type); i++)
        Type[i] = (char) toupper(Type[i]);
    if (!strcmp(Type, "TSP"))
        ProblemType = TSP;
    else if (!strcmp(Type, "ATSP"))
        ProblemType = ATSP;
    else if (!strcmp(Type, "TSPTW"))
        ProblemType = TSPTW;
    else if (!strcmp(Type, "ACVRP"))
        ProblemType = ACVRP;
    else
        eprintf("Unknown TYPE: %s", Type);
}

static void Read_CAPACITY()
{
    char *Token = strtok(0, Delimiters);

    if (!Token || !sscanf(Token, "%d", &Capacity))
        eprintf("CAPACITY: Integer expected");
    if (Capacity <= 0)
        eprintf("CAPACITY: <= 0");
}

/* VEHICLES gives the number of vehicles (Salesmen). The entry must
 * precede the first data section, because CreateNodes makes the depot
 * copies from it; ReadProblem tests this. */
static void Read_VEHICLES()
{
    char *Token = strtok(0, Delimiters);

    if (!Token || !sscanf(Token, "%d", &Salesmen))
        eprintf("VEHICLES: Integer expected");
    if (Salesmen < 1)
        eprintf("VEHICLES: < 1");
}

/* DEMAND_SECTION holds one line "Id Demand" for each of the FileDimension
 * nodes of the problem file. Depot copies have demand 0. */
static void Read_DEMAND_SECTION()
{
    int Id, d, i;

    CheckSpecificationPart();
    if (!FirstNode)
        CreateNodes();
    for (i = 1; i <= FileDimension; i++) {
        if (!fscanint(ProblemFile, &Id) || Id < 1 || Id > FileDimension)
            eprintf("DEMAND_SECTION: Node number out of range");
        if (!fscanint(ProblemFile, &d))
            eprintf("DEMAND_SECTION: Missing demand for node %d", Id);
        NodeSet[Id].Demand = d;
    }
}

/* SERVICE_TIME gives one service time for all nodes; ReadProblem
 * assigns it. */
static void Read_SERVICE_TIME()
{
    char *Token = strtok(0, Delimiters);

    if (!Token || !sscanf(Token, "%lf", &ServiceTime))
        eprintf("SERVICE_TIME: Real expected");
    if (!(ServiceTime >= 0 && ServiceTime <= INT_MAX))
        eprintf("SERVICE_TIME: out of range [0, %d]", INT_MAX);
}

/* SERVICE_TIME_SECTION holds one line "Id ServiceTime" for each of the
 * Dim nodes. Dim counts the depot copies. */
static void Read_SERVICE_TIME_SECTION()
{
    int Id, i;

    CheckSpecificationPart();
    if (!FirstNode)
        CreateNodes();
    for (i = 1; i <= Dim; i++) {
        if (!fscanint(ProblemFile, &Id) ||
            Id < 1 || Id > Dim)
            eprintf("SERVICE_TIME_SECTION: Node number out of range");
        /* "!= 1" also catches the end of the file, where fscanf
           returns EOF (-1). */
        if (fscanf(ProblemFile, "%lf", &NodeSet[Id].ServiceTime) != 1)
            eprintf("SERVICE_TIME_SECTION: "
                    "Missing service time for node %d", Id);
        if (!(NodeSet[Id].ServiceTime >= 0 &&
              NodeSet[Id].ServiceTime <= INT_MAX))
            eprintf("SERVICE_TIME_SECTION: service time out of range "
                    "[0, %d] for node %d", INT_MAX, Id);
    }
}

/*
 * Read_TIME_WINDOW_SECTION reads one line "Id Earliest Latest" for each
 * of the FileDimension nodes of the problem file, in any order; every node
 * must occur exactly once. A Latest value of 1000000 stands for "no
 * deadline", as in LKH-AMZ, and is stored as INT_MAX. Depot copies
 * have no line. The penalty tests the return of every route against
 * the window of the depot and does not read the window of a copy,
 * which stays [0, INT_MAX]; this also puts the copies last in the
 * deadline order of the start tour.
 */
static void Read_TIME_WINDOW_SECTION()
{
    int Id, i, Sentinels = 0;
    Node *N;

    CheckSpecificationPart();
    if (!FirstNode)
        CreateNodes();
    TimeWindowsUsed = 1;
    N = FirstNode;
    do
        N->V = 0;
    while ((N = N->Suc) != FirstNode);
    for (i = 1; i <= FileDimension; i++) {
        if (!fscanint(ProblemFile, &Id))
            eprintf("TIME_WINDOW_SECTION: Missing nodes");
        if (Id < 1 || Id > FileDimension)
            eprintf("TIME_WINDOW_SECTION: Node number out of range: %d",
                    Id);
        N = &NodeSet[Id];
        if (N->V == 1)
            eprintf("TIME_WINDOW_SECTION: Node number occurs twice: %d",
                    N->Id);
        N->V = 1;
        /* The test is "!= 1" and not "!fscanf(...)": at the end of the
           file fscanf returns EOF (-1), which the second form accepts. */
        if (fscanf(ProblemFile, "%lf", &N->Earliest) != 1)
            eprintf("TIME_WINDOW_SECTION: "
                    "Missing earliest time for node %d", Id);
        if (fscanf(ProblemFile, "%lf", &N->Latest) != 1)
            eprintf("TIME_WINDOW_SECTION: "
                    "Missing latest time for node %d", Id);
        if (N->Latest == 1000000) {
            N->Latest = INT_MAX;
            Sentinels++;
        }
        /* The negated comparisons also reject NaN. A time in
           [0, INT_MAX] converts exactly to the integer clock of the
           penalty (Penalty.c). */
        if (!(N->Earliest >= 0 && N->Earliest <= INT_MAX) ||
            !(N->Latest >= 0 && N->Latest <= INT_MAX))
            eprintf("TIME_WINDOW_SECTION: time out of range [0, %d] "
                    "for node %d", INT_MAX, N->Id);
        if (N->Earliest > N->Latest)
            eprintf("TIME_WINDOW_SECTION: Earliest > Latest for node %d",
                    N->Id);
    }
    if (Sentinels)
        printff("TIME_WINDOW_SECTION: %d node(s) with Latest == 1000000 "
                "have no deadline (LKH-AMZ convention); a real deadline "
                "must not have this value\n", Sentinels);
    N = FirstNode;
    do
        if (!N->V && N->Id <= FileDimension)
            break;
    while ((N = N->Suc) != FirstNode);
    if (!N->V && N->Id <= FileDimension)
        eprintf("TIME_WINDOW_SECTION: No time window given for node %d",
                N->Id);
}

/*
 * Read_PICKUP_AND_DELIVERY_SECTION reads one line for each of the
 * FileDimension nodes of the problem file, with the seven fields of LKH-3:
 *
 *     Id Demand Earliest Latest ServiceTime Pickup Delivery
 *
 * Only Pickup and Delivery are used. A nonzero Delivery makes the node
 * a pickup node whose delivery node is Delivery; a nonzero Pickup makes
 * it a delivery node whose pickup node is Pickup; a node with both
 * zero belongs to no pair. The four fields in the middle must be 0:
 * demands are given in DEMAND_SECTION and time windows in
 * TIME_WINDOW_SECTION only, so that no value can be given twice.
 * Depot copies have no line and belong to no pair.
 */
static void Read_PICKUP_AND_DELIVERY_SECTION()
{
    int Id, i, Pairs = 0;
    double Demand, Earliest, Latest, Service;
    Node *N;

    CheckSpecificationPart();
    if (!FirstNode)
        CreateNodes();
    N = FirstNode;
    do
        N->V = 0;
    while ((N = N->Suc) != FirstNode);
    for (i = 1; i <= FileDimension; i++) {
        if (!fscanint(ProblemFile, &Id))
            eprintf("PICKUP_AND_DELIVERY_SECTION: Missing nodes");
        if (Id < 1 || Id > FileDimension)
            eprintf("PICKUP_AND_DELIVERY_SECTION: "
                    "Node number out of range: %d", Id);
        N = &NodeSet[Id];
        if (N->V == 1)
            eprintf("PICKUP_AND_DELIVERY_SECTION: "
                    "Node number occurs twice: %d", N->Id);
        N->V = 1;
        /* "!= 1" also catches the end of the file, where fscanf
           returns EOF (-1). */
        if (fscanf(ProblemFile, "%lf", &Demand) != 1 ||
            fscanf(ProblemFile, "%lf", &Earliest) != 1 ||
            fscanf(ProblemFile, "%lf", &Latest) != 1 ||
            fscanf(ProblemFile, "%lf", &Service) != 1)
            eprintf("PICKUP_AND_DELIVERY_SECTION: "
                    "Missing field for node %d", Id);
        if (!fscanint(ProblemFile, &N->Pickup))
            eprintf("PICKUP_AND_DELIVERY_SECTION: "
                    "Missing pickup sibling for node %d", Id);
        if (!fscanint(ProblemFile, &N->Delivery))
            eprintf("PICKUP_AND_DELIVERY_SECTION: "
                    "Missing delivery sibling for node %d", Id);
        if (Demand != 0 || Earliest != 0 || Latest != 0 || Service != 0)
            eprintf("PICKUP_AND_DELIVERY_SECTION: the Demand, Earliest, "
                    "Latest and ServiceTime columns must be 0 (node %d); "
                    "demands are read from DEMAND_SECTION and time "
                    "windows from TIME_WINDOW_SECTION", Id);
        if (N->Pickup && N->Delivery)
            eprintf("PICKUP_AND_DELIVERY_SECTION: node %d has both "
                    "Pickup and Delivery siblings set", Id);
        if (N->Pickup < 0 || N->Pickup > FileDimension ||
            N->Delivery < 0 || N->Delivery > FileDimension)
            eprintf("PICKUP_AND_DELIVERY_SECTION: sibling out of "
                    "range for node %d", Id);
        if (N->Pickup == Id || N->Delivery == Id)
            eprintf("PICKUP_AND_DELIVERY_SECTION: node %d paired "
                    "with itself", Id);
    }
    N = FirstNode;
    do
        if (!N->V && N->Id <= FileDimension)
            eprintf("PICKUP_AND_DELIVERY_SECTION: No entry for node %d",
                    N->Id);
    while ((N = N->Suc) != FirstNode);
    /* The two nodes of a pair must name each other. */
    for (i = 1; i <= FileDimension; i++) {
        N = &NodeSet[i];
        if (N->Delivery) {                       /* pickup node */
            if (NodeSet[N->Delivery].Pickup != i)
                eprintf("PICKUP_AND_DELIVERY_SECTION: pair %d -> %d "
                        "not mirrored", i, N->Delivery);
            Pairs++;
        } else if (N->Pickup) {                  /* delivery node */
            if (NodeSet[N->Pickup].Delivery != i)
                eprintf("PICKUP_AND_DELIVERY_SECTION: pair %d <- %d "
                        "not mirrored", i, N->Pickup);
        }
    }
    /* An assignment, not a conditional set: a later section without
       pairs overwrites every Pickup and Delivery field, and the flag
       must follow. */
    PickupDeliveryUsed = Pairs > 0;
}

static void Read_GTSP_SETS()
{
    char *Token = strtok(0, Delimiters);
    if (!Token || !sscanf(Token, "%d", &GTSPSets))
        eprintf("GTSP_SETS: Integer expected");
}

static void Read_SUPER_GTSP_SETS()
{
    char *Token = strtok(0, Delimiters);
    if (!Token || !sscanf(Token, "%d", &SuperGTSPSets))
        eprintf("SUPER_GTSP_SETS: Integer expected");
}

static void Read_SUPER_SUPER_GTSP_SETS()
{
    char *Token = strtok(0, Delimiters);
    if (!Token || !sscanf(Token, "%d", &SuperSuperGTSPSets))
        eprintf("SUPER_SUPER_GTSP_SETS: Integer expected");
}

static void Read_GTSP_SET_SECTION()
{
    Node *N;
    Cluster *CL;
    int Id, n, *List;

    CheckSpecificationPart();
    if (!FirstNode)
        CreateNodes();
    if (GTSPSets <= 0)
        eprintf("GTSP_SETS not specified or <= 0");
    List = (int *) malloc((Dimension + 1) * sizeof(int));
    FirstCluster = LastCluster = 0;
    for (Id = 1; Id <= GTSPSets; Id++) {
        CL = (Cluster *) calloc(1, sizeof(Cluster));
        CL->Id = Id;
        if (!FirstCluster)
            FirstCluster = LastCluster = CL;
        else {
            LastCluster->Next = CL;
            LastCluster = CL;
        }
        n = 0;
        while (fscanint(ProblemFile, &List[++n]))
            if (List[n] == -1) {
                n--;
                break;
            }
        CL->Size = n;
        for (int k = 1; k <= n; k++) {
            N = &NodeSet[List[k]];
            N->MyCluster = CL;
            if (!CL->First)
                CL->First = N;
            else {
                Node *Last = CL->First;
                while (Last->NextInCluster)
                    Last = Last->NextInCluster;
                Last->NextInCluster = N;
            }
        }
    }
    free(List);
}

static void Read_SUPER_GTSP_SET_SECTION()
{
    SuperCluster *SC;
    int Id, n, *List;

    CheckSpecificationPart();
    if (SuperGTSPSets <= 0)
        eprintf("SUPER_GTSP_SETS not specified or <= 0");
    List = (int *) malloc((GTSPSets + 1) * sizeof(int));
    FirstSuperCluster = LastSuperCluster = 0;
    for (Id = 1; Id <= SuperGTSPSets; Id++) {
        SC = (SuperCluster *) calloc(1, sizeof(SuperCluster));
        SC->Id = Id;
        if (!FirstSuperCluster)
            FirstSuperCluster = LastSuperCluster = SC;
        else {
            LastSuperCluster->Next = SC;
            LastSuperCluster = SC;
        }
        n = 0;
        while (fscanint(ProblemFile, &List[++n]))
            if (List[n] == -1) {
                n--;
                break;
            }
        SC->Size = n;
        Cluster *CL = FirstCluster;
        for (int k = 1; k <= n; k++) {
            while (CL && CL->Id != List[k])
                CL = CL->Next;
            if (CL) {
                CL->MySuperCluster = SC;
                if (!SC->First)
                    SC->First = CL;
                else {
                    Cluster *Last = SC->First;
                    while (Last->NextInSuperCluster)
                        Last = Last->NextInSuperCluster;
                    Last->NextInSuperCluster = CL;
                }
            }
            CL = FirstCluster;
        }
    }
    free(List);
}

static void Read_SUPER_SUPER_GTSP_SET_SECTION()
{
    SuperSuperCluster *SSC;
    int Id, n, *List;

    CheckSpecificationPart();
    if (SuperSuperGTSPSets <= 0)
        eprintf("SUPER_SUPER_GTSP_SETS not specified or <= 0");
    List = (int *) malloc((SuperGTSPSets + 1) * sizeof(int));
    FirstSuperSuperCluster = LastSuperSuperCluster = 0;
    for (Id = 1; Id <= SuperSuperGTSPSets; Id++) {
        SSC = (SuperSuperCluster *) calloc(1, sizeof(SuperSuperCluster));
        SSC->Id = Id;
        if (!FirstSuperSuperCluster)
            FirstSuperSuperCluster = LastSuperSuperCluster = SSC;
        else {
            LastSuperSuperCluster->Next = SSC;
            LastSuperSuperCluster = SSC;
        }
        n = 0;
        while (fscanint(ProblemFile, &List[++n]))
            if (List[n] == -1) {
                n--;
                break;
            }
        SSC->Size = n;
        SuperCluster *SC = FirstSuperCluster;
        for (int k = 1; k <= n; k++) {
            while (SC && SC->Id != List[k])
                SC = SC->Next;
            if (SC) {
                SC->MySuperSuperCluster = SSC;
                if (!SSC->First)
                    SSC->First = SC;
                else {
                    SuperCluster *Last = SSC->First;
                    while (Last->NextInSuperSuperCluster)
                        Last = Last->NextInSuperSuperCluster;
                    Last->NextInSuperSuperCluster = SC;
                }
            }
            SC = FirstSuperCluster;
        }
    }
    free(List);
}

static void Read_ZONE_SECTION(ZoneConstraint ** First, char * SectionName)
{
    ZoneConstraint *Z;
    int A, B;

    while (fscanint(ProblemFile, &A) && A != -1) {
        if (!fscanint(ProblemFile, &B))
            eprintf("%s: Missing node number", SectionName);
        Z = (ZoneConstraint *) malloc(sizeof(ZoneConstraint));
        Z->A = A;
        Z->B = B;
        Z->Next = *First;
        Z->Type = AND;
        *First = Z;
    }
}

static void Read_ZONE_NEIGHBOR_SECTION()
{
    Read_ZONE_SECTION(&FirstZoneNeighborConstraint,
                      "ZONE_NEIGHBOR_SECTION");
}

static void Read_ZONE_PATH_SECTION()
{
    Read_ZONE_SECTION(&FirstZonePathConstraint,
                      "ZONE_PATH_SECTION");
}

static void Read_ZONE_PRECEDENCE_SECTION()
{
    Read_ZONE_SECTION(&FirstZonePrecedenceConstraint,
                      "ZONE_PRECEDENCE_SECTION");
}

static void Read_SUPER_ZONE_NEIGHBOR_SECTION()
{
    Read_ZONE_SECTION(&FirstSuperZoneNeighborConstraint,
                      "SUPER_ZONE_NEIGHBOR_SECTION");
}

static void Read_SUPER_ZONE_PATH_SECTION()
{
    Read_ZONE_SECTION(&FirstSuperZonePathConstraint,
                      "SUPER_ZONE_PATH_SECTION");
}

static void Read_SUPER_ZONE_PRECEDENCE_SECTION()
{
    Read_ZONE_SECTION(&FirstSuperZonePrecedenceConstraint,
                      "SUPER_ZONE_PRECEDENCE_SECTION");
}

static void Read_SUPER_SUPER_ZONE_NEIGHBOR_SECTION()
{
    Read_ZONE_SECTION(&FirstSuperSuperZoneNeighborConstraint,
                      "SUPER_SUPER_ZONE_NEIGHBOR_SECTION");
}

static void Read_SUPER_SUPER_ZONE_PATH_SECTION()
{
    Read_ZONE_SECTION(&FirstSuperSuperZonePathConstraint,
                      "SUPER_SUPER_ZONE_PATH_SECTION");
}

static void Read_SUPER_SUPER_ZONE_PRECEDENCE_SECTION()
{
    Read_ZONE_SECTION(&FirstSuperSuperZonePrecedenceConstraint,
                      "SUPER_SUPER_ZONE_PRECEDENCE_SECTION");
}

/*
 * ReadTour is LKH's reader of a tour file, without a TOUR_SECTION part.
 * No parameter of this core names a tour file to be read, so the
 * function is not called.
 */
void ReadTour(char *FileName, FILE ** File)
{
    char *Line, *Keyword, *Token;
    unsigned int i;
    int Done = 0;

    if (!(*File = fopen(FileName, "r")))
        eprintf("Cannot open tour file: \"%s\"", FileName);
    while ((Line = ReadLine(*File))) {
        if (!(Keyword = strtok(Line, Delimiters)))
            continue;
        for (i = 0; i < strlen(Keyword); i++)
            Keyword[i] = (char) toupper(Keyword[i]);
        if (!strcmp(Keyword, "COMMENT") ||
            !strcmp(Keyword, "DEMAND_SECTION") ||
            !strcmp(Keyword, "DEPOT_SECTION") ||
            !strcmp(Keyword, "EDGE_WEIGHT_FORMAT") ||
            !strcmp(Keyword, "EDGE_WEIGHT_SECTION") ||
            !strcmp(Keyword, "EDGE_WEIGHT_TYPE") ||
            !strcmp(Keyword, "FIXED_EDGES_SECTION") ||
            !strcmp(Keyword, "NAME") ||
            !strcmp(Keyword, "NODE_COORD_SECTION") ||
            !strcmp(Keyword, "NODE_COORD_TYPE") ||
            !strcmp(Keyword, "TYPE"));
        else if (strcmp(Keyword, "DIMENSION") == 0) {
            int Dim = 0;
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &Dim))
                eprintf("[%s] (DIMENSION): Integer expected", FileName);
            if (Dim != DimensionSaved && Dim != Dimension) {
                printff("Dim = %d, DimensionSaved = %d, Dimension = %d\n",
                        Dim, DimensionSaved, Dimension);
                eprintf
                    ("[%s] (DIMENSION): does not match problem dimension",
                     FileName);
            }
        } else if (!strcmp(Keyword, "EOF"))
            break;
        else
            eprintf("[%s] Unknown Keyword: %s", FileName, Keyword);
    }
    if (!Done)
        eprintf("Missing TOUR_SECTION in tour file: \"%s\"", FileName);
    fclose(*File);
}

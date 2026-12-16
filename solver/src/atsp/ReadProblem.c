/*
 * ReadProblem.c -- the problem file.
 *
 * The ReadProblem function reads the problem file, creates the nodes
 * and stores the arc costs. The file is a TSPLIB file with an explicit
 * full cost matrix:
 *
 *   NAME, COMMENT, TYPE (TSP or ATSP), DIMENSION,
 *   EDGE_WEIGHT_TYPE (EXPLICIT), EDGE_WEIGHT_FORMAT (FULL_MATRIX),
 *   EDGE_WEIGHT_SECTION, EOF
 *
 * Any other keyword is an error. A problem file with an entry for a
 * side constraint (capacity, vehicles, time windows, pickup and
 * delivery, fixed edges, the node sets and zones of LKH-AMZ) is solved
 * by the other search core and is never passed to this reader (see
 * ../dispatch.h).
 *
 * One thing differs from LKH: an asymmetric instance is not transformed
 * into a symmetric one with twice the nodes. There is one node per node
 * of the problem, every node has a full row of costs, and the cost of
 * arc a->b is a->C[b->Id].
 *
 * Arc costs must be integers.
 */

#include "LKH.h"
#include "Heap.h"
#include "FastRead.h"

static const char Delimiters[] = " :=\n\t\r\f\v\xef\xbb\xbf";
static void CheckSpecificationPart(void);
static char *Copy(char *S);
static void CreateNodes(void);
static void Read_DIMENSION(void);
static void Read_EDGE_WEIGHT_FORMAT(void);
static void Read_EDGE_WEIGHT_SECTION(void);
static void Read_EDGE_WEIGHT_TYPE(void);
static void Read_NAME(void);
static void Read_TYPE(void);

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
        else if (!strcmp(Keyword, "NAME"))
            Read_NAME();
        else if (!strcmp(Keyword, "TYPE"))
            Read_TYPE();
        else
            eprintf("Unknown keyword: %s", Keyword);
    }
    /* Every problem needs its cost matrix. Without the section no arc
       has a cost, and a file without any data section has no nodes. */
    if (!CostMatrix)
        eprintf("EDGE_WEIGHT_SECTION is missing");

    /* Adjust parameters */
    if (Seed == 0)
        Seed = (unsigned) time(0);
    if (Precision == 0)
        Precision = 100;
    if (KickType > Dimension / 2)
        KickType = Dimension / 2;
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

    HeapMake(Dimension);
    /* The depot is the node given by the parameter DEPOT (node 1 by
       default). The tour file starts at this node; the search does not
       treat it differently from any other node. It must be an existing
       node. */
    if (MTSPDepot > Dimension)
        eprintf("DEPOT: node %d out of range (DIMENSION = %d)",
                MTSPDepot, Dimension);
    /* Only one run is supported. Merging the tours of several runs
       (MergeTourWithBestTour) addresses the nodes of LKH's transformed
       instance, which do not exist here. */
    if (Runs > 1)
        eprintf("RUNS must be 1 (got %d)", Runs);
    Depot = &NodeSet[MTSPDepot];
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
       them unscaled, such as Distance. CostMatrix is the full
       Dimension x Dimension matrix of Read_EDGE_WEIGHT_SECTION, so a
       row of CS has Dimension entries and, like a row of C, is indexed
       from 1.

       The search adds and compares these values as ints, so the cost
       of every arc times Precision must lie in the range of int. The
       product is formed in 64 bits for the test. An entry on the
       diagonal is not the cost of an arc and is never read by the
       search: it is not tested, so that a file may hold any marker
       there, and it is stored truncated to an int. */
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
    /* PI_FILE: node potentials for the search. The file holds the
       number of nodes, which must equal Dimension, and one line
       "Id PiOut PiIn" per node, in units of the scaled costs. Such
       potentials are, for example, the Pi-values of LKH-3's ascent on
       the transformed instance: PiOut of node x is the value of x as a
       tail and PiIn that of x as a head. They are added to the scaled
       costs, CS(a, b) = Precision * c(a, b) + PiOut(a) + PiIn(b).
       Every tour has one arc out of and one arc into each node, so all
       tours change by the same amount and the gain of a complete move
       is unchanged. The potentials alter only the partial gains that
       steer and bound the search. LinKernighan subtracts them again
       when it computes the cost of a tour, and so does
       ChooseInitialTour for the tour of a run with MAX_TRIALS = 0. */
    if (PiFileName) {
        FILE *PF;
        int n2, id, po, pi_;
        if (!CostMatrix)
            eprintf("PI_FILE requires an explicit cost matrix");
        if (!(PF = fopen(PiFileName, "r")))
            eprintf("Cannot open PI_FILE: \"%s\"", PiFileName);
        if (fscanf(PF, "%d", &n2) != 1 || n2 != Dimension)
            eprintf("PI_FILE: node count %d != DIMENSION %d",
                    n2, Dimension);
        for (i = 1; i <= Dimension; i++) {
            if (fscanf(PF, "%d %d %d", &id, &po, &pi_) != 3 ||
                id < 1 || id > Dimension)
                eprintf("PI_FILE: bad line %d", i);
            NodeSet[id].PiOut = po;
            NodeSet[id].PiIn = pi_;
        }
        fclose(PF);
        for (i = 1; i <= Dimension; i++) {
            Node *Na = &NodeSet[i];
            for (j = 1; j <= Dimension; j++) {
                long long V = (long long) Na->CS[j] +
                    Na->PiOut + NodeSet[j].PiIn;
                if (V > INT_MAX || V < INT_MIN)
                    eprintf("PI_FILE: cost overflow at arc (%d, %d)", i, j);
                Na->CS[j] = (int) V;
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
 * ring in the order of their numbers. It is called when the cost
 * matrix is read.
 */
static void CreateNodes()
{
    Node *Prev = 0, *N = 0;
    int i;

    NodeSet = (Node *) calloc(Dimension + 1, sizeof(Node));
    for (i = 1; i <= Dimension; i++, Prev = N) {
        N = &NodeSet[i];
        if (i == 1)
            FirstNode = N;
        else
            Link(Prev, N);
        N->Id = i;
    }
    Link(N, FirstNode);
}

static void Read_NAME()
{
    if (!(Name = Copy(strtok(0, Delimiters))))
        eprintf("NAME: string expected");
}

static void Read_DIMENSION()
{
    char *Token = strtok(0, Delimiters);

    if (!Token || !sscanf(Token, "%d", &Dimension))
        eprintf("DIMENSION: Integer expected");
    if (Dimension < 0)
        eprintf("DIMENSION: < 0");
    DimensionSaved = Dimension;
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
 * Read_EDGE_WEIGHT_SECTION reads the Dimension x Dimension cost matrix
 * of the problem file: C[j] of node i is the cost of arc i->j. The
 * diagonal is read and not used. M becomes the largest cost off the
 * diagonal. WeightType is set to -1 at the end, which makes ReadProblem
 * choose C_FUNCTION and D_FUNCTION (C_EXPLICIT and D_EXPLICIT read the
 * lower triangle of a symmetric matrix).
 */
static void Read_EDGE_WEIGHT_SECTION()
{
    Node *Ni;
    int i, j, n, W, Status;

    CheckSpecificationPart();
    if (!FirstNode)
        CreateNodes();
    n = Dimension;
    CostMatrix = (int *) calloc((size_t) n * n, sizeof(int));
    for (i = 1; i <= n; i++) {
        Ni = &NodeSet[i];
        Ni->C = &CostMatrix[(size_t) (Ni->Id - 1) * n] - 1;
    }
    switch (WeightFormat) {
    case FULL_MATRIX:
        for (i = 1; i <= n; i++) {
            Ni = &NodeSet[i];
            for (j = 1; j <= n; j++) {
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
    else
        eprintf("Unknown TYPE: %s", Type);
}

/*
 * ReadTour reads a tour from a file in the format of a TOUR_FILE and
 * stores it in the InitialSuc fields: the tour goes from N to
 * N->InitialSuc. The TOUR_SECTION must list every node exactly once;
 * the list ends at -1, at the end of the file or at the first entry
 * that is not a number. ReadProblem calls the function for the
 * INITIAL_TOUR_FILE; ChooseInitialTour starts the first trial from the
 * tour.
 */
void ReadTour(char *FileName, FILE ** File)
{
    char *Line, *Keyword, *Token;
    unsigned int i;
    int Done = 0;
    int *Seen = 0, Count = 0, Id, FirstId = 0, LastId = 0;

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
        } else if (!strcmp(Keyword, "TOUR_SECTION")) {
            Seen = (int *) calloc(Dimension + 1, sizeof(int));
            if (!Seen)
                eprintf("Out of memory reading tour file: \"%s\"",
                        FileName);
            while (fscanf(*File, "%d", &Id) == 1 && Id != -1) {
                if (Id < 1 || Id > Dimension)
                    eprintf("[%s] TOUR_SECTION: node %d out of range",
                            FileName, Id);
                if (Seen[Id])
                    eprintf("[%s] TOUR_SECTION: node %d occurs twice",
                            FileName, Id);
                Seen[Id] = 1;
                if (Count++ == 0)
                    FirstId = Id;
                else
                    NodeSet[LastId].InitialSuc = &NodeSet[Id];
                LastId = Id;
            }
            if (Count != Dimension)
                eprintf("[%s] TOUR_SECTION: expected %d nodes, got %d",
                        FileName, Dimension, Count);
            NodeSet[LastId].InitialSuc = &NodeSet[FirstId];
            free(Seen);
            Seen = 0;
            Done = 1;
            break;
        } else if (!strcmp(Keyword, "EOF"))
            break;
        else
            eprintf("[%s] Unknown Keyword: %s", FileName, Keyword);
    }
    if (!Done)
        eprintf("Missing TOUR_SECTION in tour file: \"%s\"", FileName);
    fclose(*File);
}

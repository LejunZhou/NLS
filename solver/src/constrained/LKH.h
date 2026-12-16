#ifndef _LKH_H
#define _LKH_H

/*
 * LKH.h -- the declarations shared by all files of the constrained core.
 *
 * This is the header of LKH (macros, the Node and Candidate structures,
 * global variables, function prototypes), extended for a search on
 * directed arcs under side constraints. The problem is not transformed
 * into a symmetric one: the tour is a ring over the nodes that is never
 * reversed, every node has an out-list and an in-list of candidate
 * arcs, and an executed move is recorded as a MoveRecord. The additions
 * for the constraints are the data of a node (demand, time window,
 * pickup-delivery partner), the copies of the depot that stand for the
 * vehicles, and the caches of the penalty function. The files of
 * ../base include this header too.
 */

#undef NDEBUG
#include <assert.h>
#include <ctype.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "Hashing.h"

/* Macro definitions */

#define Fixed(a, b) ((a)->FixedTo1 == (b) || (a)->FixedTo2 == (b))
#define InBestTour(a, b) ((a)->BestSuc == (b) || (b)->BestSuc == (a))
#define InNextBestTour(a, b)\
    ((a)->NextBestSuc == (b) || (b)->NextBestSuc == (a))
#define Near(a, b)\
    ((a)->BestSuc ? InBestTour(a, b) : (a)->Dad == (b) || (b)->Dad == (a))
#define Link(a, b) { ((a)->Suc = (b))->Pred = (a); }
#define Follow(b, a)\
    { Link((b)->Pred, (b)->Suc); Link(b, b); Link(b, (a)->Suc); Link(a, b); }
#define Precede(a, b)\
    { Link((a)->Pred, (a)->Suc); Link(a, a); Link((b)->Pred, a); Link(a, b); }
#define SLink(a, b) { (a)->Suc = (b); (b)->Pred = (a); }

enum Types {TSP, ATSP, TSPTW, ACVRP };
enum EdgeWeightTypes { EXPLICIT };
enum EdgeWeightFormats { FULL_MATRIX };
enum CandidateSetTypes { ALPHA };
enum InitialTourAlgorithms { WALK };
enum ConstraintType { AND, OR };

typedef struct Node Node;
typedef struct Candidate Candidate;
typedef struct Cluster Cluster;
typedef struct SuperCluster SuperCluster;
typedef struct SuperSuperCluster SuperSuperCluster;
typedef struct SwapRecord SwapRecord;
typedef struct ZoneConstraint ZoneConstraint;
typedef struct MoveRecord MoveRecord;
typedef Node *(*MoveFunction) (Node * t1, Node * t2, long long * G0,
                               long long * Gain);
typedef int (*CostFunction) (Node * Na, Node * Nb);

/* The Node structure is used to represent nodes (cities) of the problem */

struct Node {
    int Id;     /* Number of the node (1...Dimension) */
    int Loc;    /* Location of the node in the heap
                   (zero, if the node is not in the heap) */
    int Rank;   /* During the ascent, the priority of the node.
                   Otherwise, the ordinal number of the node in
                   the tour */
    int V;      /* During the ascent the degree of the node minus 2.
                   Otherwise, the variable is used to mark nodes */
    int LastV;  /* Last value of V during the ascent */
    int Cost;   /* "Best" cost of an edge emanating from the node */
    int NextCost;  /* During the ascent, the next best cost of an edge
                      emanating from the node */
    int SavedCost;
    int Pi;     /* Pi-value of the node */
    int BestPi; /* Currently best pi-value found during the ascent */
    int Beta;   /* Beta-value (used for computing alpha-values) */
    int Sons;   /* Number of sons in the minimum spanning tree */
    int *C;     /* A row in the cost matrix */
    int *CS;    /* The row C multiplied by Precision (ReadProblem).
                   C(a, b) reads this row. The row C is read by the
                   Distance function and by the integer-clock
                   time-window walks; the other time-window walks and
                   TotalTWViolation derive the travel time from C(a, b),
                   as (C(a, b) - Pi - Pi) / Precision */
    int Seq;    /* Sequence number in the current tour */
    int Degree; /* The degree of the node */
    int KickRank; /* Ranks used in for KSwapKick */
    int KickV;    /* V used in KSwapKick */
    Node *Pred, *Suc;  /* Predecessor and successor node in
                          the two-way list of nodes */
    Node *OldPred, *OldSuc; /* Previous values of Pred and Suc */
    Node *BestSuc,     /* Best and next best successor node in the */
         *NextBestSuc; /* currently best tour */
    Node *CanonSuc;    /* Not used */
    Node *Dad;         /* Father of the node in the minimum 1-tree */
    Node *Nearest;     /* Nearest node (used in the greedy heuristics) */
    Node *Next; /* Auxiliary pointer, usually to the next node in a list
                   of nodes (e.g., the list of "active" nodes) */
    Node *Prev; /* Auxiliary pointer, usually to the previous node
                   in a list of nodes */
    Node *Mark; /* Visited mark */
    Node *FixedTo1,    /* Pointers to the opposite end nodes of fixed edges. */
         *FixedTo2;    /* A maximum of two fixed edges can be incident
                          to a node */
    Node *FixedTo1Saved, /* Saved values of FixedTo1 and FixedTo2 */
         *FixedTo2Saved;
    Node *SucSaved;             /* Saved pointer to successor node */
    Candidate *CandidateSet;    /* Out-list: the candidate arcs from
                                   this node to the nodes To */
    Candidate *InCandidateSet;  /* In-list: the candidate arcs from the
                                   nodes To to this node */
    double ServiceTime;
    int DepotId;     /* 1 for the depot, 2, 3, ... for its copies (one
                        copy for each vehicle after the first); 0 for
                        a customer */
    int Demand;      /* Demand of a customer in a problem with a capacity
                        constraint; 0 for the depot and its copies. With
                        pickup and delivery it is signed */
    double Earliest, Latest;    /* Time window of the node. A depot copy
                                   keeps the default [0, INT_MAX]: the
                                   penalty tests every return against
                                   the window of the Depot and never
                                   reads the window of a copy; the
                                   deadline order of the first start
                                   tour does (ScheduleByDeadline) */
    int Pickup;      /* In a pickup-delivery problem: for a delivery
                        node, the Id of its pickup node; otherwise 0
                        (the convention of LKH-3) */
    int Delivery;    /* For a pickup node, the Id of its delivery node;
                        otherwise 0 */
    unsigned PdSeen; /* Mark used by Penalty in a pickup-delivery
                        problem: the stamp of the route walk that last
                        passed this pickup node */
    Cluster *MyCluster;
    Node *NextInCluster;
    /* Route cache of the capacity filter: the place of the node in the
       committed tour (Penalty_BuildRouteCache in Penalty.c). Route r is
       the r-th depot node of the ring, counted from the Depot (route 0),
       with the customers up to the next depot node. */
    int RoutePos;    /* Position in the ring, counted from the Depot (0) */
    int Route;       /* Number of the route of the node */
    int RouteAsHead; /* The same for a customer; one less for a depot
                        node. Compared with Route of the last node of a
                        segment to see whether the segment contains a
                        depot node */
    int DemandToEnd; /* Customer: the demand of its route from this node
                        to the end of the route. Depot node: 0 */
    int DemandFromStart; /* Customer: the demand of its route from the
                            start of the route up to and including this
                            node. Depot node: 0 */
};

/* The Candidate structure is used to represent candidate edges */

struct Candidate {
    Node *To;   /* The end node of the edge */
    int Cost;   /* Cost of the edge. An entry made by
                   GenerateHeatmapCandidates holds the cost of the
                   problem file, an entry added by AdjustCandidateSet
                   the search cost C(From, To) */
    int Alpha;  /* Its alpha-value; in a list taken from the heatmap,
                   the rank of the entry (0 for the best score) */
};

struct SuperSuperCluster {
    SuperSuperCluster *Next;
    SuperCluster *First;
    int Id, Size;
};

struct SuperCluster {
    SuperSuperCluster *MySuperSuperCluster;
    SuperCluster *Next, *NextInSuperSuperCluster;
    Cluster *First;
    int Id, Size, V;
};

struct Cluster {
    SuperCluster *MySuperCluster;
    Cluster *Next, *NextInSuperCluster;
    Node *First;
    int Id, Size, V;
};

struct ZoneConstraint {
    int A, B;
    ZoneConstraint *Next;
    int Type;
};

/* The SwapRecord structure is used to record 2-opt moves (swaps) */

struct SwapRecord {
    Node *t1, *t2, *t3, *t4;    /* The 4 nodes involved in a 2-opt move */
};

/* The MoveRecord structure records one executed move, so that it can be
   undone. The arcs t[2j]->t[2j+1], j = 0..Arcs-1, are the arcs it
   removed (3 to 5). A move changes only the successor of the tail and
   the predecessor of the head of each arc it removes, so linking these
   pairs again restores the tour, whatever arcs the move added (see
   Reconnect.c and RestoreTour.c). */

struct MoveRecord {
    Node *t[10];
    int Arcs;
};

extern int AscentCandidates;   /* Number of candidate edges to be associated
                                  with each node during the ascent */
extern long long BestCost;      /* Cost of the tour in BestTour */
extern long long BestPenalty;   /* Penalty of the tour in BestTour */
extern int *BestTour;           /* Table containing best tour found */
extern long long BetterCost;    /* Cost of the tour stored in BetterTour */
extern long long BetterPenalty; /* Penalty of the tour stored in BetterTour */
extern int *BetterTour;         /* Table containing the currently best tour
                                   in a run */
extern int Capacity;            /* Capacity of a vehicle; 0 if the problem
                                   has no capacity constraint */
extern int *CostMatrix;         /* Cost matrix */
extern long long CurrentGain;
extern long long CurrentPenalty;
extern Node *Depot;
extern int Dimension;          /* Number of nodes in the problem */
extern int DimensionSaved;     /* Saved value of Dimension */
extern int Dim;                /* Equal to DimensionSaved and Dimension:
                                  the nodes of the file plus the depot
                                  copies (CreateNodes) */
extern int FileDimension;      /* Number of nodes in the problem file.
                                  Dimension also counts the copies of the
                                  depot: Dimension = FileDimension +
                                  Salesmen - 1 */
extern int Salesmen;           /* Number of vehicles. The depot has
                                  Salesmen - 1 copies, so that one ring
                                  through all nodes holds Salesmen routes */
extern double Excess;          /* Maximum alpha-value allowed for any
                                  candidate edge is set to Excess times the
                                  absolute value of the lower bound of a
                                  solution tour */
extern Node *FirstActive, *LastActive; /* First and last node in the list
                                          of "active" nodes */
extern Cluster *FirstCluster, *LastCluster;
extern SuperCluster *FirstSuperCluster, *LastSuperCluster;
extern SuperSuperCluster *FirstSuperSuperCluster, *LastSuperSuperCluster;
extern Node *FirstNode;        /* First node in the list of nodes */
extern int CTSPTransform; /* Specifies whether the CTSP transform is used */
extern int GTSPSets;   /* Specifies the number of clusters in a GTSP instance */
extern int SuperGTSPSets;   /* Specifies the number of super clusters */
extern int SuperSuperGTSPSets; /* Specifies the number of
                                  super super clusters */
extern unsigned Hash;  /* Hash value corresponding to the current tour */
extern Node **Heap;    /* Heap used for computing minimum spanning trees */
extern HashTable *HTable;      /* Hash table used for storing tours */
extern int HashingUsed;        /* Specifies whether hashing is used */
extern int InitialPeriod;      /* Length of the first period in the ascent */
extern int KickType;   /* Specifies K for a K-swap-kick */
extern int KickTypeGiven;      /* Specifies whether the parameter file
                                  contains KICK_TYPE */
extern char *LastLine; /* Last input line */
extern double LowerBound;      /* Lower bound found by the ascent */
extern int M;          /* Largest arc cost of the problem file. Read only
                          by Distance_ATSP of ../base, which is never
                          called */
extern long long MM;    /* The MM-value is used when transforming a CTSP-
                           instance to an ATSP-instance */
extern int MaxCandidates;      /* Maximum number of candidate edges to be
                                  associated with each node */
extern int MaxMatrixDimension; /* Set by ../base/LKHmain.c. It does not
                                  limit the cost matrix of the problem
                                  file */
extern int MaxTrials;  /* Maximum number of trials in each run */
extern int KeptMoves;  /* Number of records at the bottom of MoveStack
                          that RestoreTour keeps */
extern int MergingUsed;        /* Specifies whether merging is used */
extern int MoveType;   /* Specifies the sequential move type to be used
                          in local search. A value K >= 2 signifies
                          that a k-opt moves are tried for k <= K */
extern int MoveTypeSpecial; /* A special (3- or 5-opt) move is used */
extern Node *NodeSet;  /* Array of all nodes */
extern int Norm;       /* Measure of a 1-tree's discrepancy from a tour */
extern long long PenaltyGain;
extern int PenaltyMultiplier;
extern int PenaltyUsed;
extern int Precision;  /* Internal precision in the representation of
                          transformed distances */
extern unsigned *Rand; /* Table of random values */
extern short Reversed; /* Boolean used to indicate whether a tour has
                          been reversed */
extern int Run;        /* Current run number */
extern int Runs;       /* Total number of runs */
extern unsigned Seed;  /* Initial seed for random number generation */
extern double ServiceTime;     /* Service time for a CVRP instance */
extern double StartTime;       /* Time when execution starts */
extern int Subgradient;        /* Specifies whether the Pi-values should be
                                  determined by subgradient optimization */
extern SwapRecord *SwapStack;  /* Stack of SwapRecords */
extern int Swaps;      /* Number of swaps made during a tentative move */
extern double TimeLimit;    /* The time limit in seconds */
extern int TourFileError;   /* Set by WriteTour if the tour file could
                               not be opened */
extern int TimeWindowsUsed; /* Specifies whether time window are used */
extern int PickupDeliveryUsed; /* Specifies whether the problem has
                                  pickup-delivery pairs */
/* 1 for pickup and delivery without time windows and without capacity
   (PDTSP). For this class the search uses the Gain23 sweeps (Moves.c)
   and keeps the out-lists as CreateCandidateSet made them (FindTour). */
#define PickupDeliveryOnly() \
    (PickupDeliveryUsed && !TimeWindowsUsed && !Capacity)
extern int TraceLevel; /* Specifies the level of detail of the output
                          given during the solution process.
                          The value 0 signifies a minimum amount of
                          output. The higher the value is the more
                          information is given */
extern int Trial;      /* Ordinal number of the current trial */

extern ZoneConstraint *FirstZoneNeighborConstraint;
extern ZoneConstraint *FirstZonePathConstraint;
extern ZoneConstraint *FirstZonePrecedenceConstraint;

extern ZoneConstraint *FirstSuperZoneNeighborConstraint;
extern ZoneConstraint *FirstSuperZonePathConstraint;
extern ZoneConstraint *FirstSuperZonePrecedenceConstraint;

extern ZoneConstraint *FirstSuperSuperZoneNeighborConstraint;
extern ZoneConstraint *FirstSuperSuperZonePathConstraint;
extern ZoneConstraint *FirstSuperSuperZonePrecedenceConstraint;

extern MoveRecord *MoveStack;  /* Stack of the moves executed since the
                                  last StoreTour */
extern int Moves;      /* Number of records on MoveStack */

/* The following variables are read by the functions ReadParameters and
   ReadProblem: */

extern char *ParameterFileName, *ProblemFileName, *InitialTourFileName,
            *TourFileName;
extern char *Name, *Type, *EdgeWeightType, *EdgeWeightFormat;
extern int CandidateSetSymmetric, MTSPDepot,
           ProblemType, WeightType, WeightFormat;

extern FILE *ParameterFile, *ProblemFile, *InitialTourFile;
extern CostFunction Distance, D, C, c, OldDistance;

/* The cost function of the search. In this core the cost of an arc is
   always the entry of the full matrix, scaled by Precision, plus the Pi
   values of its two nodes, and 0 for a fixed edge: the value that LKH
   computes through the function pointers C, D and Distance. SearchCost
   computes the same value from the scaled row CS without the chain of
   function calls. When CostIsPlain is set (no node has a fixed edge or a
   nonzero Pi, see LinKernighan.c), it is the scaled matrix entry itself.

   The macro replaces every call C(a, b), also in the files of ../base.
   The function pointer C declared above is not affected. */
extern int CostIsPlain;
static inline int SearchCost(Node * Na, Node * Nb)
{
    if (CostIsPlain)
        return Na->CS[Nb->Id];
    return (Fixed(Na, Nb) ? 0 : Na->CS[Nb->Id]) + Na->Pi + Nb->Pi;
}
#define C(a, b) SearchCost(a, b)

/* Route cache of the capacity filter, built by Penalty_BuildRouteCache
   for the committed tour and read by the filter in Moves.c (see both
   files; the per-node part is in the Node structure) */
extern int CapCacheValid;      /* Specifies whether the cache is valid and
                                  the filter may be used */
extern long long *RoutePenalty; /* Penalty of each route */
extern long long *RouteCapTerm, CapTermTotal; /* Its capacity term, and
                                  the sum of these terms over all routes */
extern long long CapTermKnown; /* If >= 0: the capacity term of the ring
                                  that the next call of Penalty evaluates */
extern int *RouteLoad, *RouteStart; /* RouteLoad: load of the route at
                                  each position (0 at a depot node).
                                  RouteStart: position of the depot node
                                  of each route;
                                  RouteStart[Salesmen] = Dimension */
extern long long *RouteLoadSum; /* Sum of RouteLoad along each route */

/* The virtual candidate of Penalty.c: while VirtualOn is set, Penalty()
   evaluates the committed tour in which the successor of VirtualTail[i]
   is VirtualSuc[i], i < VirtualCount (see Penalty.c and Moves.c) */
extern int VirtualOn, VirtualCount;
extern Node *VirtualTail[8], *VirtualSuc[8];

/* Heatmap parameters */
extern char *HeatmapFileName;
extern char *PiFileName;       /* Not used by this core */
extern int HeatmapCandidates;
extern int HeatmapSymmetric;
extern int HeatmapCandidatesOnly;

/* Function prototypes: */

int Distance_ATSP(Node * Na, Node * Nb);
int Distance_FULL_MATRIX(Node * Na, Node * Nb);
int Distance_EXPLICIT(Node * Na, Node * Nb);

int D_EXPLICIT(Node * Na, Node * Nb);
int D_FUNCTION(Node * Na, Node * Nb);

int C_EXPLICIT(Node * Na, Node * Nb);
int C_FUNCTION(Node * Na, Node * Nb);

void Activate(Node * t);
int AddCandidate(Node * From, Node * To, int Cost, int Alpha);
void AddTourCandidates(void);
void AdjustCandidateSet(void);
void AllocateStructures(void);
long long Ascent(void);
int Between(const Node * ta, const Node * tb, const Node * tc);
void ChooseInitialTour(void);
void Connect(Node * N1, int Max, int Sparse);
void CandidateReport(void);
void CreateCandidateSet(void);
void eprintf(const char *fmt, ...);
int FixedCandidates(Node * N);
long long FindTour(void);
long long MergeWithBestTourIPT(long long Cost1);
int Forbidden(Node * Na, Node * Nb);
char *FullName(char * Name, long long Cost);
int fscanint(FILE *f, int *v);
void GenerateCandidates(int MaxCandidates, long long MaxAlpha, int Symmetric);
double GetTime(void);
int Improvement(long long  * Gain, Node * t1, Node * SUCt1);
void InitializeStatistics(void);
int IsCandidate(const Node * ta, const Node * tb);
int IsPossibleCandidate(Node * From, Node * To);
void KSwapKick(int K);
long long LinKernighan(void);
long long MergeTourWithBestTour(void);
long long MergeWithTour(void);
long long Minimum1TreeCost(int Sparse);
void MinimumSpanningTree(int Sparse);
void NormalizeNodeList(void);
long long Penalty(void);
long long TotalTWViolation(int *num_violation);
void PrepareKicking(void);
void printff(const char * fmt, ...);
void PrintParameters(void);
void PrintStatistics(void);
unsigned Random(void);
char *ReadLine(FILE * InputFile);
void ReadParameters(void);
void ReadProblem(void);
void ReadTour(char * FileName, FILE ** File);
void RecordBestTour(void);
void RecordBetterTour(void);
Node *RemoveFirstActive(void);
void RestoreTour(void);
void StatusReport(long long Cost, double EntryTime, char * Suffix);
void StoreTour(void);
void SRandom(unsigned seed);
void SymmetrizeCandidateSet(void);
void UpdateStatistics(long long Cost, double Time);
void WriteTour(char * FileName, int * Tour, long long Cost);

/* Functions of the search on directed arcs: */

void BeginChain(void);
void BuildInCandidates(void);
int ChainStep(Node *t1, Node *t2, long long *G0, long long *Delta);
void Penalty_BuildRouteCache(long long Expect);
void Penalty_BuildTwCache(void);
int Penalty_VirtualOK(void);
void Reconnect3opt(Node *t1, Node *t2, Node *t3,
                   Node *t4, Node *t5, Node *t6);
void Reconnect4opt(Node *t1, Node *t2, Node *t3, Node *t4,
                   Node *t5, Node *t6, Node *t7, Node *t8);
void ReconnectChain(Node **CT, Node **CH, int d);
void RenumberRanks(void);
void SearchMoves(Node *t1, Node *t2, long long *G0, long long *Gain);

#endif

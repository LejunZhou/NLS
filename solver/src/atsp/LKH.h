#ifndef _LKH_H
#define _LKH_H

/*
 * LKH.h -- the declarations shared by all files of the ATSP core.
 *
 * This is the header of LKH (macros, the Node and Candidate structures,
 * global variables, function prototypes), extended for a search on
 * directed arcs. The problem is not transformed into a symmetric one:
 * the tour is a ring over the nodes of the problem file that is never
 * reversed, every node has an out-list and an in-list of candidate arcs,
 * and an executed exchange is recorded as a MoveRecord.
 *
 * The core solves problems without side constraints. The files of
 * ../base are compiled against this header too. They also serve a core
 * for problems with constraints, so a few declarations below exist only
 * because a file of ../base needs them; their comments say so.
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

enum Types { TSP, ATSP };
enum EdgeWeightTypes { EXPLICIT };
enum EdgeWeightFormats { FULL_MATRIX };
enum CandidateSetTypes { ALPHA };
enum InitialTourAlgorithms { WALK };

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
    int *CS;    /* A row in the matrix of search costs, which C(a, b)
                   reads: the row C multiplied by Precision, plus the
                   potentials of a PI_FILE if one was read */
    int PiOut,  /* Potentials read from a PI_FILE (0 without one): */
        PiIn;   /* PiOut is part of the search cost of every arc out of
                   the node, PiIn of every arc into it */
    int Seq;    /* Sequence number in the current tour */
    int Degree; /* The degree of the node */
    int KickRank; /* Ranks used in for KSwapKick */
    int KickV;    /* V used in KSwapKick */
    Node *Pred, *Suc;  /* Predecessor and successor node in
                          the two-way list of nodes */
    Node *OldPred, *OldSuc; /* Previous values of Pred and Suc */
    Node *BestSuc,     /* Best and next best successor node in the */
         *NextBestSuc; /* currently best tour */
    Node *InitialSuc;  /* Successor in the tour of an INITIAL_TOUR_FILE
                          (0 without one) */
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
    Cluster *MyCluster;         /* Always 0. Read by the CTSP transform
                                   of ../base/LKHmain.c, which is never
                                   applied in this core */
};

/* The Candidate structure is one entry of a candidate list: a candidate
   arc between the node that owns the list and the node To */

struct Candidate {
    Node *To;   /* The other end node: the head of the arc in an
                   out-list, its tail in an in-list */
    int Cost;   /* Cost of the arc; from the first descent on, its
                   search cost C(tail, head) */
    int Alpha;  /* In a list built from the heatmap, the rank of the
                   entry (0 for the best score); INT_MAX for an entry
                   added by AdjustCandidateSet; otherwise the
                   alpha-value of the arc */
};

/* The cluster and zone structures of LKH-AMZ and the SwapRecord of LKH
   are the types of variables that ../base/LKH.c defines. This core does
   not use them. */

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

struct SwapRecord {
    Node *t1, *t2, *t3, *t4;    /* The 4 nodes involved in a 2-opt move */
};

/* The MoveRecord structure records one executed exchange, so that it
   can be undone. The arcs t[2j]->t[2j+1], j = 0..Arcs-1, are the arcs
   it removed (3 to 5). An exchange changes only the successor of the
   tail and the predecessor of the head of each arc it removes, so
   linking these pairs again restores the tour, whatever arcs were added
   (see RestoreTour) */

struct MoveRecord {
    Node *t[10];
    int Arcs;
};

extern int AscentCandidates;   /* Number of candidate edges to be associated
                                  with each node during the ascent */
extern long long BestCost;      /* Cost of the tour in BestTour */
extern long long BestPenalty;   /* The first number of the result
                                   "Cost = P_C"; set by ../base/LKHmain.c
                                   and equal to BestCost in this core */
extern int *BestTour;           /* Table containing best tour found */
extern long long BetterCost;    /* Cost of the tour stored in BetterTour */
extern int *BetterTour;         /* Table containing the currently best tour
                                   in a run */
extern int *CostMatrix;         /* Cost matrix */
extern long long CurrentGain;   /* Used by ../base/MergeWithTour.c */
extern long long CurrentPenalty;        /* Penalty of the current tour: 0
                                           during FindTour, which sets it.
                                           After the run ../base/LKHmain.c
                                           stores P = PENALTY_MULTIPLIER *
                                           0 + cost in it, the first number
                                           of "Cost = P_C" in the run line
                                           and in the tour file */
extern Node *Depot;             /* The node given by the parameter DEPOT.
                                   The tour file starts at this node */
extern int Dimension;          /* Number of nodes in the problem */
extern int DimensionSaved;     /* Saved value of Dimension */
extern double Excess;          /* Maximum alpha-value allowed for any
                                  candidate edge is set to Excess times the
                                  absolute value of the lower bound of a
                                  solution tour */
extern Node *FirstActive, *LastActive; /* First and last node in the list
                                          of "active" nodes */
extern Node *FirstNode;        /* First node in the list of nodes */
extern int CTSPTransform; /* Parameter CTSP_TRANSFORM; without effect,
                             because GTSPSets is 0 */
extern int GTSPSets;   /* Number of clusters in a GTSP instance: always 0.
                          Read by ../base/LKHmain.c */
extern unsigned Hash;  /* Hash value corresponding to the current tour */
extern Node **Heap;    /* Heap used for computing minimum spanning trees */
extern HashTable *HTable;      /* Hash table used for storing tours */
extern int HashingUsed;        /* Specifies whether hashing is used */
extern int InitialPeriod;      /* Length of the first period in the ascent */
extern int KickType;   /* Specifies K for a K-swap-kick */
extern char *LastLine; /* Last input line */
extern double LowerBound;      /* Lower bound found by the ascent */
extern int M;          /* Largest arc cost of the problem file. Read only
                          by Distance_ATSP of ../base, which is never
                          called */
extern long long MM;    /* The MM-value is used when transforming a CTSP-
                           instance to an ATSP-instance */
extern int MaxCandidates;      /* Maximum number of candidate edges to be
                                  associated with each node */
extern int MaxMatrixDimension; /* Set by ../base/LKHmain.c; not used by
                                  this core: the size of the cost matrix
                                  is not limited */
extern int MaxTrials;  /* Maximum number of trials in each run */
extern int MergingUsed;        /* Specifies whether merging is used */
extern Node *NodeSet;  /* Array of all nodes */
extern int Norm;       /* Measure of a 1-tree's discrepancy from a tour */
extern int PenaltyMultiplier;  /* Parameter PENALTY_MULTIPLIER, used by
                                  ../base/LKHmain.c */
extern int PenaltyUsed;        /* Parameter PENALTY; only printed */
extern int Precision;  /* Internal precision in the representation of
                          transformed distances */
extern unsigned *Rand; /* Table of random values */
extern short Reversed; /* Boolean used to indicate whether a tour has
                          been reversed */
extern int Run;        /* Current run number */
extern int Runs;       /* Total number of runs */
extern unsigned Seed;  /* Initial seed for random number generation */
extern double StartTime;       /* Time when execution starts */
extern int Subgradient;        /* Specifies whether the Pi-values should be
                                  determined by subgradient optimization */
extern double TimeLimit;    /* The time limit in seconds */
extern int TourFileError;   /* Set by WriteTour if the tour file could
                               not be opened */
extern int TraceLevel; /* Specifies the level of detail of the output
                          given during the solution process.
                          The value 0 signifies a minimum amount of
                          output. The higher the value is the more
                          information is given */
extern int Trial;      /* Ordinal number of the current trial */

/* The following variables are read by the functions ReadParameters and
   ReadProblem: */

extern char *ParameterFileName, *ProblemFileName, *InitialTourFileName,
            *TourFileName;
extern char *Name, *Type, *EdgeWeightType, *EdgeWeightFormat;
extern int CandidateSetSymmetric, MTSPDepot,
           ProblemType, WeightType, WeightFormat;

extern FILE *ParameterFile, *ProblemFile, *InitialTourFile;
extern CostFunction Distance, D, C, c, OldDistance;

extern char *HeatmapFileName;       /* HEATMAP_FILE, or 0 */
extern int HeatmapCandidates;       /* HEATMAP_CANDIDATES */
extern int HeatmapCandidatesOnly;   /* HEATMAP_CANDIDATES_ONLY */
extern int HeatmapSymmetric;        /* HEATMAP_SYMMETRIC */
extern char *LKH3CandidateFileName; /* JV_CANDIDATE_FILE, or 0 */
extern char *PiFileName;            /* PI_FILE, or 0 */

/* The move stack */

extern MoveRecord *MoveStack;  /* Stack of the exchanges executed since
                                  the last StoreTour */
extern int Moves;              /* Number of records on MoveStack */
extern int KeptMoves;          /* Number of records at the bottom of
                                  MoveStack that RestoreTour keeps */
extern int RankedMoves;        /* Number of records on MoveStack for which
                                  the ranks are valid (see Reconnect.c) */

/* Search costs */

/* C(a, b) is the search cost of the arc a->b: its entry in the matrix of
   search costs (the row CS of a), or 0 if it is a fixed edge, plus the
   Pi values of both nodes. Without a PI_FILE this is the value of the
   cost functions that ReadProblem selects for every problem of this core
   (C_FUNCTION, D_FUNCTION, Distance_FULL_MATRIX), computed without the
   function calls. No reader of this core creates a fixed edge; the test
   is the one of C_FUNCTION. When CostIsPlain is set (no node has a fixed
   edge or a nonzero Pi, see LinKernighan), C(a, b) is the matrix entry
   itself.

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

extern int *SucCost;           /* SucCost[x->Id] is C(x, SUC(x)) during a
                                  descent */
/* SET_SUC_COST updates SucCost when the arc a->b enters the tour. */
#define SET_SUC_COST(a, b) (SucCost[(a)->Id] = C(a, b))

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
long long Penalty(void);        /* Called by ../base/MergeWithTour.c */
long long TotalTWViolation(int *num_violation); /* ../base/WriteTour.c */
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

/* The two ways in which BestDirected5OptMove grows an exchange from its
   anchor arc: at the head of the arc or at its tail */
enum Views { HEAD_VIEW, TAIL_VIEW };
/* The results of BestDirected5OptMove: the tour is unchanged, the chain
   was continued by a non-improving exchange, or an improving exchange
   was applied */
enum StepResults { NO_STEP, CHAIN_STEP, IMPROVING_STEP };

void BeginChain(void);
int BestDirected5OptMove(Node **Anchor, int View, long long *G0,
                         long long *Gain, long long *Delta);
void BuildInCandidates(void);
int NoFixedEdges(void);
void NonSequentialMove(Node *t1, Node *t2, long long *G0, long long *Gain);
void RankAfterPop(void);
void RankAfterPush(void);
void ReadLKH3Candidates(void);
void Reconnect3opt(Node *t1, Node *t2, Node *t3,
                   Node *t4, Node *t5, Node *t6);
void Reconnect4opt(Node *t1, Node *t2, Node *t3, Node *t4,
                   Node *t5, Node *t6, Node *t7, Node *t8);
void ReconnectChain(Node **CT, Node **CH, int d);
void RefreshListMinima(void);
void RefreshLookahead(Node *t);
void RenumberRanks(void);

#endif

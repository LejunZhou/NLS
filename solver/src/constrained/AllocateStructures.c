/*
 * AllocateStructures.c -- working storage of the search.
 *
 * The AllocateStructures function allocates all necessary structures
 * except nodes and candidates: the heap, the tables of the best tours,
 * the hash table of tours with its random numbers, and the undo stacks.
 *
 * MoveStack is the undo stack of the search. Every move that is applied
 * to the tour pushes one record that names the arcs it removed, and
 * RestoreTour undoes the moves in reverse order. SwapStack, the undo
 * stack of LKH's 2-opt flips, is allocated but not used.
 */

#include "Segment.h"
#include "LKH.h"
#include "Heap.h"

#define Free(s) { free(s); s = 0; }

MoveRecord *MoveStack;          /* Stack of the moves not yet committed */
int Moves;                      /* Number of records on MoveStack */

void AllocateStructures()
{
    int i;

    Free(Heap);
    Free(BestTour);
    Free(BetterTour);
    Free(HTable);
    Free(Rand);
    Free(SwapStack);
    Free(MoveStack);

    HeapMake(Dimension);
    BestTour = (int *) calloc(1 + Dimension, sizeof(int));
    BetterTour = (int *) calloc(1 + Dimension, sizeof(int));
    SRandom(Seed);
    if (HashingUsed) {
        HTable = (HashTable *) calloc(1, sizeof(HashTable));
        HashInitialize((HashTable *) HTable);
        Rand = (unsigned *) malloc((Dimension + 1) * sizeof(unsigned));
        for (i = 1; i <= Dimension; i++)
            Rand[i] = Random();
    }
    SRandom(Seed);
    SwapStack = (SwapRecord *)
        malloc(6 * MoveType * sizeof(SwapRecord));
    /* Room for the longest chain of uncommitted moves: LinKernighan
       chains at most MAX_CHAIN_STEPS steps of one record each, and the
       attempt to close the chain adds a few more. */
    MoveStack = (MoveRecord *)
        malloc((6 * MoveType + 64) * sizeof(MoveRecord));
    Moves = 0;
}

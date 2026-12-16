#include "Hashing.h"
#include <limits.h>

/*
 * The functions HashInitialize, HashInsert and HashSearch is used
 * to maintain a hash table of tours.
 *
 * A hash function maps tours to locations in a hash table. Each time
 * a tour improvement has been found, the hash table is consulted to
 * see whether the new tour happens to be local optimum found earlier.
 * If this is the case, fruitless checkout time is avoided.
 */

/*
 * HashInitialize(T) empties the hash table T.
 * Empty entries have Cost equal to LLONG_MIN.
 */

/* The value of Magic of a table that has been emptied completely once.
   AllocateStructures allocates the table with calloc, so a new table has
   Magic 0. */
#define HASH_MAGIC 0x48415348u

/* A table that has been emptied completely once (Magic set, Used valid)
   is emptied entry by entry from Used, any other table completely.
   AllocateStructures allocates the table with calloc, so its first
   emptying is a complete one. */
void HashInitialize(HashTable * T)
{
    int i, Partial = T->Magic == HASH_MAGIC && T->Count >= 0 &&
        T->Count <= HashTableSize;

    for (i = 0; Partial && i < T->Count; i++)
        if (T->Used[i] < 0 || T->Used[i] >= HashTableSize)
            Partial = 0;
    if (Partial) {
        for (i = 0; i < T->Count; i++) {
            T->Entry[T->Used[i]].Hash = UINT_MAX;
            T->Entry[T->Used[i]].Cost = LLONG_MIN;
        }
    } else {
        for (i = 0; i < HashTableSize; i++) {
            T->Entry[i].Hash = UINT_MAX;
            T->Entry[i].Cost = LLONG_MIN;
        }
        T->Magic = HASH_MAGIC;
    }
    T->Count = 0;
}

/*
 * HashInsert(T,H,Cost) inserts H and Cost (the cost of the tour) in
 * the table T in a location given by the hash value H.
 *
 * Collisions are handled by double hashing.
 *
 * The table size is fixed. If the load factor becomes greater than
 * a specified maximum, MaxLoadFactor, no more insertions will be
 * made. However, if the table entry given by H has a cost greater
 * than or equal Cost, then Cost of this entry replaces its pervious
 * value.
 */

void HashInsert(HashTable * T, unsigned Hash, long long Cost)
{
    int i = Hash % HashTableSize;
    if (T->Count >= MaxLoadFactor * HashTableSize) {
        if (Cost > T->Entry[i].Cost)
            return;
    } else {
        int p = Hash % 97 + 1;
        while (T->Entry[i].Cost != LLONG_MIN)
            if ((i -= p) < 0)
                i += HashTableSize;
        T->Used[T->Count++] = i;
    }
    T->Entry[i].Hash = Hash;
    T->Entry[i].Cost = Cost;
}

/*
 * HashSearch(T,H,Cost) returns 1 if table T has an entry containing
 * Cost and H. Otherwise, the function returns 0.
 */

int HashSearch(HashTable * T, unsigned Hash, long long Cost)
{
    int i, p;

    i = Hash % HashTableSize;
    p = Hash % 97 + 1;
    while ((T->Entry[i].Hash != Hash || T->Entry[i].Cost != Cost)
           && T->Entry[i].Cost != LLONG_MIN)
        if ((i -= p) < 0)
            i += HashTableSize;
    return T->Entry[i].Hash == Hash;
}

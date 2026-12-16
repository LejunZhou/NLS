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
 *
 * The first call writes every entry; a later call only the entries that
 * HashInsert has occupied since the previous one (listed in Used). The
 * table is allocated with calloc, so Emptied is 0 until the first call.
 */

void HashInitialize(HashTable * T)
{
    int i;

    if (T->Emptied) {
        for (i = 0; i < T->Count; i++) {
            T->Entry[T->Used[i]].Hash = UINT_MAX;
            T->Entry[T->Used[i]].Cost = LLONG_MIN;
        }
    } else {
        for (i = 0; i < HashTableSize; i++) {
            T->Entry[i].Hash = UINT_MAX;
            T->Entry[i].Cost = LLONG_MIN;
        }
        T->Emptied = 1;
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

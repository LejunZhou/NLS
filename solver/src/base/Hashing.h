#ifndef _HASHING_H
#define _HASHING_H

/*
 * This header specifies the interface for hashing.
 */

#define HashTableSize 65521     /* Largest prime less than USHRT_MAX */
#define MaxLoadFactor 0.75

typedef struct HashTableEntry {
    unsigned Hash;
    long long Cost;
} HashTableEntry;

typedef struct HashTable {
    HashTableEntry Entry[HashTableSize];
    int Count; /* Number of occupied entries */
    /* The indices of the occupied entries, so that HashInitialize can
       empty a used table without writing all entries. Emptied is
       nonzero once HashInitialize has emptied the table completely. A
       new table must be zero-filled (allocated with calloc). */
    int Used[HashTableSize];
    int Emptied;
} HashTable;

void HashInitialize(HashTable * T);

void HashInsert(HashTable * T, unsigned Hash, long long Cost);

int HashSearch(HashTable * T, unsigned Hash, long long Cost);

#endif

/*
 * Forbidden.c -- test for arcs that may not be in a tour.
 *
 * The Forbidden function returns 1 if arc Na->Nb is not allowed to
 * belong to a tour, and 0 otherwise. LKH needs the test for the edges
 * that join two nodes of the same half of a transformed asymmetric
 * instance. This solver searches the original nodes, where every arc
 * is allowed, so the function always returns 0. It is kept because the
 * candidate generation of the base calls it.
 */

#include "LKH.h"

int Forbidden(Node * Na, Node * Nb)
{
    return 0;
}

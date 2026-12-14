/*
 * Distance.c -- arc cost functions.
 *
 * The function pointer Distance refers to the function that returns
 * the cost of an arc as given in the problem file. The search runs
 * with Distance_FULL_MATRIX, which Read_EDGE_WEIGHT_SECTION installs:
 * the cost matrix is stored in full, row Na->C holds the costs of the
 * arcs that leave Na, and the cost of arc Na->Nb is Na->C[Nb->Id]. The
 * order of the two arguments matters.
 *
 * Distance_EXPLICIT (lower triangle of a symmetric matrix) and
 * Distance_ATSP (asymmetric instance transformed into a symmetric one
 * with 2n nodes) are the functions of LKH. ReadProblem refers to them,
 * but neither is ever called.
 */

#include "LKH.h"

int Distance_FULL_MATRIX(Node * Na, Node * Nb)
{
    return Na->C[Nb->Id];
}

int Distance_ATSP(Node * Na, Node * Nb)
{
    int n = DimensionSaved;
    if ((Na->Id <= n) == (Nb->Id <= n))
        return M;
    if (abs(Na->Id - Nb->Id) == n)
        return 0;
    return Na->Id <= n ? Na->C[Nb->Id - n] : Nb->C[Na->Id - n];
}

int Distance_EXPLICIT(Node * Na, Node * Nb)
{
    return Na->Id < Nb->Id ? Nb->C[Na->Id] : Na->C[Nb->Id];
}

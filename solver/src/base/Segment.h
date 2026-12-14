/*
 * Segment.h -- access to the tour.
 *
 * The tour is a doubly linked list of nodes with a fixed orientation:
 * the arc a->SUC(a) is in the tour for every node a. A move of the
 * search replaces arcs by relinking nodes and never reverses a part of
 * the tour. LKH's orientation flag Reversed therefore stays 0, SUC and
 * PRED follow the links directly, and there is no 2-opt flip macro.
 *
 *   PRED(a)           the predecessor of a in the tour
 *   SUC(a)            the successor of a in the tour
 *   BETWEEN(a, b, c)  1 if b is met when the tour is followed from a to
 *                     c in the direction of the successors (a and c
 *                     included), else 0; uses the Rank fields
 */

#ifndef _SEGMENT_H
#define _SEGMENT_H

#define PRED(a) ((a)->Pred)
#define SUC(a) ((a)->Suc)
#define BETWEEN(a, b, c) Between(a, b, c)

#endif

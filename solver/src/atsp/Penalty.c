#include "LKH.h"

/*
 * Penalty.c -- the time window violation of a tour, which is always 0
 * in this core.
 *
 * The problems of this core have no side constraints, so no tour can
 * violate one and the search does not compute a penalty. The function
 * below exists because ../base/WriteTour.c, which also serves a core
 * with constraints, calls it for the comment line of the tour file.
 */

/* TotalTWViolation returns the total time window violation of the best
   tour, and in *num_violation the number of violated windows: 0 and
   0. */
long long TotalTWViolation(int *num_violation)
{
    *num_violation = 0;
    return 0;
}

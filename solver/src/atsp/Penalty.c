#include "LKH.h"

/*
 * Penalty.c -- the penalty of a tour, which is always 0 in this core.
 *
 * The problems of this core have no side constraints, so no tour can
 * violate one and the search does not compute a penalty. The two
 * functions below exist because files of ../base, which also serve a
 * core with constraints, call them: MergeWithTour calls Penalty, and
 * WriteTour calls TotalTWViolation for the comment line of the tour
 * file.
 */

/* Penalty returns the penalty of the current tour: 0. */
long long Penalty(void)
{
    return 0;
}

/* TotalTWViolation returns the total time window violation of the best
   tour, and in *num_violation the number of violated windows: 0 and
   0. */
long long TotalTWViolation(int *num_violation)
{
    *num_violation = 0;
    return 0;
}

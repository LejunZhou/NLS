/*
 * GetTime.c -- the clock of the solver.
 *
 * The GetTime function is called before and after the code to be
 * measured. The difference between the two values is the time spent,
 * in seconds. The value comes from the C library function clock, which
 * is available on every platform: it counts processor time on Linux
 * and elapsed time on Windows.
 */

#include <time.h>

double GetTime()
{
    return (double) clock() / CLOCKS_PER_SEC;
}

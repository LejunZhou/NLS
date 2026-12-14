/* nls.c -- entry point of the NLS solver.
 *
 *   nls <parameter-file>
 *
 * The executable holds two search cores built from the same base
 * (src/base):
 *
 *   src/atsp          pure ATSP / TSP instances
 *   src/constrained   everything with side constraints: capacity and
 *                     vehicles (ACVRP), time windows (ATSPTW, ACVRPTW),
 *                     pickup and delivery (PDTSP, PDPTW)
 *
 * The two cores define the same function and variable names, so the
 * build links each of them into one relocatable object whose only
 * visible symbol is its entry point (see the Makefile). This file reads
 * the problem file named in the parameter file and calls the matching
 * entry point. Only one core runs per process.
 *
 * The whole problem file is scanned, not only its header, because
 * constraint sections may follow the weight matrix. A missing TYPE or
 * an unreadable parameter or problem file is routed to the constrained
 * core, which then reports the error. One routing line is written to
 * stderr; stdout carries the output of the core only.
 */

#include "dispatch.h"

extern int NlsAtspMain(int argc, char **argv);
extern int NlsConstrainedMain(int argc, char **argv);

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Usage: nls <parameter-file>\n");
        return 2;
    }
    return UseConstrainedCore(argv[1]) ? NlsConstrainedMain(argc, argv)
                                       : NlsAtspMain(argc, argv);
}

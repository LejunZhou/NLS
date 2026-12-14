#!/usr/bin/env python3
"""Brute-force certifier for tiny instances.

    python certify.py PROBLEM_FILE [PROBLEM_FILE ...]

Enumerates every tour of the problem (the depot first, then every order
of the other nodes and of the depot copies), evaluates each one with
the functions of verify_tour.py, and prints the best tours. Tours are
compared as the solver compares them: a smaller penalty is better, and
among tours of equal penalty the cheaper one. The optimum of a problem
whose constraints can all be met therefore has penalty 0.

The number of tours grows as (n + m - 2)! for n nodes and m vehicles,
so this is meant for instances of up to about 9 nodes. The expected
results of the fixtures in run_tests.py were derived with this script.

Only the standard library is used.
"""

import argparse
import itertools
import math
import sys

sys.dont_write_bytecode = True      # keep the source folder clean

import verify_tour      # noqa: E402


def enumerate_tours(problem):
    """Yield every tour of the problem as a tuple that starts with the
    depot. Depot copies are interchangeable, so only the orders in which
    their numbers increase are produced."""
    others = [i for i in range(1, problem.size + 1) if i != problem.depot]
    for order in itertools.permutations(others):
        copies = [node for node in order if node > problem.n]
        if copies != sorted(copies):
            continue
        yield (problem.depot,) + order


def certify(problem, keep=3):
    """Evaluate all tours. Returns (best, ties, total): `best` is the
    list of the `keep` best tours as (penalty, cost, tour, evaluation),
    best first; `ties` is the number of tours that share the optimal
    (penalty, cost); `total` is the number of tours evaluated."""
    best, ties, total = [], 0, 0
    for tour in enumerate_tours(problem):
        result = verify_tour.evaluate(problem, list(tour))
        key = (result.penalty, result.cost)
        total += 1
        if best and key == best[0][:2]:
            ties += 1
        elif not best or key < best[0][:2]:
            ties = 1
        if len(best) < keep or key < best[-1][:2]:
            best.append((result.penalty, result.cost, tour, result))
            best.sort(key=lambda entry: entry[:3])
            del best[keep:]
    return best, ties, total


def optimum(problem):
    """The optimal (penalty, cost) of the problem."""
    best, _, _ = certify(problem, keep=1)
    return best[0][0], best[0][1]


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Find the optimal tour of a tiny instance by "
                    "enumerating all tours.")
    parser.add_argument("problems", nargs="+", metavar="PROBLEM_FILE")
    parser.add_argument("--top", type=int, default=3,
                        help="number of best tours to print (default 3)")
    parser.add_argument("--max-tours", type=int, default=5000000,
                        help="refuse instances with more tours than this "
                             "(default %(default)s)")
    args = parser.parse_args(argv)
    status = 0
    for path in args.problems:
        try:
            problem = verify_tour.read_problem(path)
        except (verify_tour.FormatError, OSError) as error:
            print("%s: ERROR: %s" % (path, error))
            status = 2
            continue
        count = math.factorial(problem.size - 1)
        if count > args.max_tours:
            print("%s: %d nodes give %d tours, more than --max-tours"
                  % (path, problem.size, count))
            status = 2
            continue
        best, ties, total = certify(problem, keep=max(1, args.top))
        print("%s: %d nodes, %d vehicle(s), constraints: %s"
              % (path, problem.n, problem.vehicles,
                 ", ".join(problem.constraints()) or "none"))
        for penalty, cost, tour, _ in best:
            print("  penalty %-4d cost %-6d tour %s"
                  % (penalty, cost, " ".join(map(str, tour))))
        print("  OPTIMUM: penalty %d, cost %d (%d of %d tours)"
              % (best[0][0], best[0][1], ties, total))
    return status


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Write a heatmap whose scores fall with the arc cost.

    python cost_heatmap.py PROBLEM_FILE HEATMAP_FILE

The score of arc i->j is 1 / (1 + cost(i, j)). The solver takes the
arcs with the highest scores of each row as candidates, so this heatmap
makes it search among the cheapest arcs of every node. It uses no
learning and knows nothing about capacities, time windows or pairs; it
is a stand-in that shows the file format. Heatmaps for real use are
exported from a trained model by the guidance package.

For a problem with m vehicles the heatmap has n + m - 1 rows and
columns: the n nodes of the problem file and m - 1 copies of the depot.
A copy repeats the row and the column of the depot. Arcs between two
depot nodes get the score 0.

Only the standard library is used.
"""

import re
import sys


def read_costs(path):
    """Return (n, m, cost): number of nodes, number of vehicles and the
    cost matrix (0-based) of a problem file with an explicit full
    matrix."""
    with open(path) as handle:
        text = handle.read()
    n = int(re.search(r"^DIMENSION\s*[:=]?\s*(\d+)", text, re.M | re.I)
            .group(1))
    match = re.search(r"^VEHICLES\s*[:=]?\s*(\d+)", text, re.M | re.I)
    m = int(match.group(1)) if match else 1
    body = re.split(r"^EDGE_WEIGHT_SECTION\s*$", text, flags=re.M | re.I)[1]
    numbers = []
    for token in body.split():
        if not re.match(r"^-?\d+$", token):
            break
        numbers.append(int(token))
        if len(numbers) == n * n:
            break
    if len(numbers) != n * n:
        raise SystemExit("%s: %d costs expected, %d found"
                         % (path, n * n, len(numbers)))
    return n, m, [numbers[i * n:(i + 1) * n] for i in range(n)]


def heatmap(n, m, cost, depot=0):
    """Scores for the n + m - 1 nodes of the search."""
    size = n + m - 1

    def original(i):                # a depot copy stands for the depot
        return depot if i >= n else i

    def is_depot(i):
        return i == depot or i >= n

    rows = []
    for i in range(size):
        row = []
        for j in range(size):
            if i == j or (is_depot(i) and is_depot(j)):
                row.append(0.0)
            else:
                row.append(1.0 / (1 + cost[original(i)][original(j)]))
        rows.append(row)
    return rows


def main(argv):
    if len(argv) != 3:
        raise SystemExit(__doc__)
    n, m, cost = read_costs(argv[1])
    with open(argv[2], "w", newline="\n") as handle:
        for row in heatmap(n, m, cost):
            handle.write(" ".join("%.6f" % score for score in row) + "\n")
    print("%s: %d x %d scores" % (argv[2], n + m - 1, n + m - 1))


if __name__ == "__main__":
    main(sys.argv)

#!/usr/bin/env python3
"""Independent check of a tour written by the nls solver.

    python verify_tour.py PROBLEM_FILE TOUR_FILE

The script reads the problem file and the tour file, checks that the
tour visits every node exactly once, recomputes its cost and checks
every constraint of the problem:

    capacity            the load of each vehicle along its route
    pickup and delivery every delivery after its pickup, on the same route
    time windows        arrival times with waiting, service times and one
                        clock per route, including the return to the depot
    vehicles            the number of routes that are used

It shares no code with the solver. The rules are those of
docs/file-formats.md. The same functions are used by certify.py, which
enumerates all tours of a tiny instance, and by run_tests.py.

Exit code: 0 if the tour is valid and meets all constraints, 1 if it is
valid but violates a constraint, 2 if the tour or a file is not valid
or the numbers in the header of the tour file disagree with the
recomputed ones.

Only the standard library is used.
"""

import argparse
import re
import sys

# A "latest" value of exactly 1000000 in TIME_WINDOW_SECTION means
# "no deadline" (docs/file-formats.md, section "Time windows").
OPEN_WINDOW = 1000000
NO_DEADLINE = float("inf")

# Factor of the penalty in the first number of "Cost = <P>_<cost>"
# (parameter PENALTY_MULTIPLIER, default 1500).
PENALTY_MULTIPLIER = 1500

SPECIFICATION_KEYWORDS = (
    "NAME", "TYPE", "COMMENT", "DIMENSION", "EDGE_WEIGHT_TYPE",
    "EDGE_WEIGHT_FORMAT", "CAPACITY", "VEHICLES", "SERVICE_TIME")
SECTION_KEYWORDS = (
    "EDGE_WEIGHT_SECTION", "DEMAND_SECTION", "DEPOT_SECTION",
    "TIME_WINDOW_SECTION", "SERVICE_TIME_SECTION",
    "PICKUP_AND_DELIVERY_SECTION")


class FormatError(Exception):
    """A problem file or a tour file that cannot be used."""


class Problem(object):
    """The data of a problem file.

    Nodes are numbered from 1; index 0 of every list is unused.

    n          number of nodes of the file
    vehicles   number of vehicles m
    size       number of nodes of a tour: n + m - 1 (n nodes and m - 1
               depot copies, numbered n + 1 to n + m - 1)
    depot      the depot node
    cost       cost[i][j] is the cost of arc i->j, for i, j in 1..n
    capacity   capacity of a vehicle, or None
    demand     demand[i], or None
    window     window[i] = (earliest, latest), or None
    service    service[i], the service time of node i (0 at the depot)
    pickup_of  pickup_of[d] = p for every pair: p is picked up, then d
               is delivered
    """

    def __init__(self):
        self.name = ""
        self.type = ""
        self.n = 0
        self.vehicles = 1
        self.depot = 1
        self.cost = []
        self.capacity = None
        self.demand = None
        self.window = None
        self.service = []
        self.pickup_of = {}

    @property
    def size(self):
        return self.n + self.vehicles - 1

    def is_depot(self, node):
        """True for the depot and for its copies."""
        return node == self.depot or node > self.n

    def constraints(self):
        names = []
        if self.capacity is not None:
            names.append("capacity")
        if self.window is not None:
            names.append("time windows")
        if self.pickup_of:
            names.append("pickup and delivery")
        return names


class Evaluation(object):
    """Cost and constraint violations of one tour.

    cost        sum of the arc costs
    capacity    sum, over the customers at which the load exceeds the
                capacity, of the excess load
    precedence  number of deliveries not preceded by their pickup on
                the same route
    lateness    sum of the lateness of all late arrivals
    late        number of late arrivals
    penalty     capacity + precedence + lateness (0: feasible)
    routes      one list of customers per vehicle, in tour order
    """

    def __init__(self, cost, capacity, precedence, lateness, late, routes):
        self.cost = cost
        self.capacity = capacity
        self.precedence = precedence
        self.lateness = lateness
        self.late = late
        self.penalty = capacity + precedence + lateness
        self.routes = routes

    @property
    def feasible(self):
        return self.penalty == 0

    @property
    def vehicles_used(self):
        return vehicles_used(self.routes)


# ---------------------------------------------------------------------
# Reading
# ---------------------------------------------------------------------

def _integer(token, what):
    try:
        return int(token)
    except ValueError:
        raise FormatError("%s: integer expected, found '%s'" % (what, token))


def _integral_time(token, what):
    """A time given as an integer or as a real number without a
    fractional part. The solver truncates fractional times; this script
    refuses them."""
    try:
        value = float(token)
    except ValueError:
        raise FormatError("%s: number expected, found '%s'" % (what, token))
    if value != int(value):
        raise FormatError("%s: %s is not an integer; scale the time data "
                          "to integers" % (what, token))
    return int(value)


def _split_problem_text(text):
    """Split the text of a problem file into its specification entries
    (keyword -> value) and its sections (keyword -> list of tokens)."""
    spec, sections, current = {}, {}, None
    for raw in text.splitlines():
        line = raw.strip()
        if not line:
            continue
        parts = re.split(r"[ \t:=]+", line, maxsplit=1)
        keyword = parts[0].upper()
        if not keyword[0].isalpha():
            if current is None:
                raise FormatError("data outside a section: '%s'" % line)
            sections[current].extend(line.split())
            continue
        if keyword == "EOF":
            break
        if keyword in SECTION_KEYWORDS:
            current = keyword
            sections[current] = parts[1].split() if len(parts) > 1 else []
        elif keyword in SPECIFICATION_KEYWORDS:
            current = None
            spec[keyword] = parts[1].strip() if len(parts) > 1 else ""
        else:
            raise FormatError("keyword %s is not supported by the verifier"
                              % keyword)
    return spec, sections


def _node_lines(tokens, fields, n, section):
    """Split the tokens of a section with one line of `fields` fields
    per node into a dictionary node -> list of the other fields."""
    if len(tokens) != fields * n:
        raise FormatError("%s: %d lines of %d fields expected"
                          % (section, n, fields))
    lines = {}
    for i in range(0, len(tokens), fields):
        node = _integer(tokens[i], section)
        if not 1 <= node <= n:
            raise FormatError("%s: node %d out of range" % (section, node))
        if node in lines:
            raise FormatError("%s: node %d occurs twice" % (section, node))
        lines[node] = tokens[i + 1:i + fields]
    return lines


def read_problem(path):
    """Read a problem file and return a Problem."""
    with open(path, encoding="utf-8-sig", errors="replace") as handle:
        spec, sections = _split_problem_text(handle.read())

    p = Problem()
    p.name = spec.get("NAME", "")
    p.type = spec.get("TYPE", "").upper()
    if "DIMENSION" not in spec:
        raise FormatError("DIMENSION is missing")
    p.n = n = _integer(spec["DIMENSION"], "DIMENSION")
    if n < 3:
        raise FormatError("DIMENSION must be at least 3")
    if spec.get("EDGE_WEIGHT_TYPE", "EXPLICIT").upper() != "EXPLICIT" or \
            spec.get("EDGE_WEIGHT_FORMAT", "").upper() != "FULL_MATRIX":
        raise FormatError("the costs must be given as EXPLICIT FULL_MATRIX")
    if "VEHICLES" in spec:
        p.vehicles = _integer(spec["VEHICLES"], "VEHICLES")
        if p.vehicles < 1:
            raise FormatError("VEHICLES must be at least 1")
    if "CAPACITY" in spec:
        p.capacity = _integer(spec["CAPACITY"], "CAPACITY")

    # Cost matrix
    if "EDGE_WEIGHT_SECTION" not in sections:
        raise FormatError("EDGE_WEIGHT_SECTION is missing")
    weights = sections["EDGE_WEIGHT_SECTION"]
    if len(weights) != n * n:
        raise FormatError("EDGE_WEIGHT_SECTION: %d numbers expected, %d "
                          "found" % (n * n, len(weights)))
    p.cost = [None] + [
        [None] + [_integer(w, "EDGE_WEIGHT_SECTION")
                  for w in weights[(i - 1) * n:i * n]]
        for i in range(1, n + 1)]

    # Depot
    if "DEPOT_SECTION" in sections:
        tokens = sections["DEPOT_SECTION"]
        if not tokens:
            raise FormatError("DEPOT_SECTION: depot expected")
        p.depot = _integer(tokens[0], "DEPOT_SECTION")
        if not 1 <= p.depot <= n:
            raise FormatError("DEPOT_SECTION: depot out of range")
    if p.vehicles > 1 and p.depot != 1:
        raise FormatError("several vehicles need depot 1")

    # Demands
    if "DEMAND_SECTION" in sections:
        lines = _node_lines(sections["DEMAND_SECTION"], 2, n,
                            "DEMAND_SECTION")
        p.demand = [None] + [_integer(lines[i][0], "DEMAND_SECTION")
                             for i in range(1, n + 1)]
    if p.capacity is not None and p.demand is None:
        p.demand = [None] + [0] * n

    # Time windows
    if "TIME_WINDOW_SECTION" in sections:
        lines = _node_lines(sections["TIME_WINDOW_SECTION"], 3, n,
                            "TIME_WINDOW_SECTION")
        p.window = [None]
        for i in range(1, n + 1):
            earliest = _integral_time(lines[i][0], "TIME_WINDOW_SECTION")
            latest = _integral_time(lines[i][1], "TIME_WINDOW_SECTION")
            if latest == OPEN_WINDOW:
                latest = NO_DEADLINE
            if earliest < 0 or earliest > latest:
                raise FormatError("TIME_WINDOW_SECTION: bad window of node "
                                  "%d" % i)
            p.window.append((earliest, latest))

    # Service times: SERVICE_TIME_SECTION has one line per node of the
    # tour, depot copies included. A nonzero SERVICE_TIME overrides it.
    # The depot and its copies have service time 0.
    p.service = [None] + [0] * p.size
    if "SERVICE_TIME_SECTION" in sections:
        lines = _node_lines(sections["SERVICE_TIME_SECTION"], 2, p.size,
                            "SERVICE_TIME_SECTION")
        for i in range(1, p.size + 1):
            p.service[i] = _integral_time(lines[i][0],
                                          "SERVICE_TIME_SECTION")
    common = _integral_time(spec.get("SERVICE_TIME", "0"), "SERVICE_TIME")
    if common != 0:
        p.service = [None] + [common] * p.size
    for i in range(1, p.size + 1):
        if p.is_depot(i):
            p.service[i] = 0

    # Pickup-and-delivery pairs: node demand earliest latest service
    # pickup delivery. A nonzero "delivery" marks a pickup node, a
    # nonzero "pickup" a delivery node.
    if "PICKUP_AND_DELIVERY_SECTION" in sections:
        lines = _node_lines(sections["PICKUP_AND_DELIVERY_SECTION"], 7, n,
                            "PICKUP_AND_DELIVERY_SECTION")
        pickup, delivery = {}, {}
        for i in range(1, n + 1):
            fields = lines[i]
            if any(float(f) != 0 for f in fields[:4]):
                raise FormatError("PICKUP_AND_DELIVERY_SECTION: the fields "
                                  "demand, earliest, latest and service of "
                                  "node %d must be 0" % i)
            pickup[i] = _integer(fields[4], "PICKUP_AND_DELIVERY_SECTION")
            delivery[i] = _integer(fields[5], "PICKUP_AND_DELIVERY_SECTION")
        for i in range(1, n + 1):
            if pickup[i] and delivery[i]:
                raise FormatError("node %d is both pickup and delivery" % i)
            if delivery[i]:                     # i is a pickup node
                d = delivery[i]
                if not 1 <= d <= n or d == i or pickup[d] != i:
                    raise FormatError("pair of pickup node %d is not "
                                      "consistent" % i)
                p.pickup_of[d] = i
            elif pickup[i]:                     # i is a delivery node
                q = pickup[i]
                if not 1 <= q <= n or q == i or delivery[q] != i:
                    raise FormatError("pair of delivery node %d is not "
                                      "consistent" % i)
        if p.depot in pickup and (pickup[p.depot] or delivery[p.depot]):
            raise FormatError("the depot cannot belong to a pair")
    return p


def read_tour(path):
    """Read a tour file. Returns (tour, header): the list of nodes of
    TOUR_SECTION and a dictionary with the numbers of the header
    ('dimension', 'p', 'cost', 'lateness', 'late'), as far as the file
    has them."""
    with open(path, encoding="utf-8-sig", errors="replace") as handle:
        text = handle.read()
    header = {}
    match = re.search(r"^DIMENSION\s*:\s*(\d+)", text, re.M)
    if match:
        header["dimension"] = int(match.group(1))
    match = re.search(r"^COMMENT\s*:\s*Cost\s*=\s*(-?\d+)_(-?\d+)", text,
                      re.M)
    if match:
        header["p"] = int(match.group(1))
        header["cost"] = int(match.group(2))
    match = re.search(r"^COMMENT\s*:\s*TW viol\.\s*:\s*(-?\d+)\s*#:\s*(-?\d+)",
                      text, re.M)
    if match:
        header["lateness"] = int(match.group(1))
        header["late"] = int(match.group(2))
    if "TOUR_SECTION" not in text:
        raise FormatError("%s: TOUR_SECTION is missing" % path)
    tour = []
    for token in text.split("TOUR_SECTION", 1)[1].split():
        if token == "-1":
            break
        tour.append(_integer(token, "TOUR_SECTION"))
    else:
        raise FormatError("%s: TOUR_SECTION does not end with -1" % path)
    return tour, header


# ---------------------------------------------------------------------
# Checks: one function per property
# ---------------------------------------------------------------------

def check_permutation(tour, problem):
    """Every node of the problem, depot copies included, exactly once.
    Returns a list of error messages (empty: the tour is valid)."""
    errors = []
    size = problem.size
    if len(tour) != size:
        errors.append("the tour has %d nodes, the problem needs %d"
                      % (len(tour), size))
    seen = set()
    for node in tour:
        if not 1 <= node <= size:
            errors.append("node %d is out of range 1..%d" % (node, size))
        elif node in seen:
            errors.append("node %d occurs twice" % node)
        seen.add(node)
    missing = [i for i in range(1, size + 1) if i not in seen]
    if missing:
        errors.append("missing nodes: %s" % " ".join(map(str, missing)))
    return errors


def arc_cost(problem, a, b):
    """Cost of arc a->b. A depot copy has the costs of the depot; an
    arc between two depot nodes costs 0."""
    if problem.is_depot(a) and problem.is_depot(b):
        return 0
    if problem.is_depot(a):
        a = problem.depot
    if problem.is_depot(b):
        b = problem.depot
    return problem.cost[a][b]


def tour_cost(tour, problem):
    """Sum of the arc costs along the closed tour."""
    return sum(arc_cost(problem, tour[i - 1], tour[i])
               for i in range(len(tour)))


def split_routes(tour, problem):
    """Cut the tour at the depot and at its copies. Returns one list of
    customers per vehicle, in the order of the tour, starting with the
    route that leaves the depot itself. A vehicle that is not used has
    an empty list."""
    start = tour.index(problem.depot)
    routes = [[]]
    for node in tour[start + 1:] + tour[:start]:
        if problem.is_depot(node):
            routes.append([])
        else:
            routes[-1].append(node)
    return routes


def vehicles_used(routes):
    """Number of routes that serve at least one customer."""
    return sum(1 for route in routes if route)


def route_load(route, problem):
    """Largest load of the vehicle on the route (0 without demands)."""
    load = peak = 0
    if problem.demand is not None:
        for node in route:
            load += problem.demand[node]
            peak = max(peak, load)
    return peak


def capacity_excess(routes, problem):
    """The load of a vehicle is the sum of the demands served so far on
    its route (with pickup and delivery the demands are signed, so the
    load rises and falls). Returns the sum, over all customers at which
    the load exceeds the capacity, of the excess."""
    if problem.capacity is None:
        return 0
    excess = 0
    for route in routes:
        load = 0
        for node in route:
            load += problem.demand[node]
            if load > problem.capacity:
                excess += load - problem.capacity
    return excess


def precedence_violations(routes, problem):
    """Number of delivery nodes that are not preceded by their pickup
    node on the same route."""
    violations = 0
    for route in routes:
        visited = set()
        for node in route:
            if node in problem.pickup_of and \
                    problem.pickup_of[node] not in visited:
                violations += 1
            visited.add(node)
    return violations


def route_schedule(route, problem):
    """Follow the clock of one vehicle. Returns a list of
    (node, arrival, start of service, lateness) for the customers of
    the route and for the final return to the depot.

    The clock starts at the earliest time of the depot. The cost of an
    arc is its travel time. A vehicle that arrives before the window
    opens waits; one that arrives after the window has closed is late
    and is served at once. The service time is added when the vehicle
    leaves the node. The return is tested against the latest time of
    the depot."""
    depot_earliest, depot_latest = problem.window[problem.depot]
    clock, previous, schedule = depot_earliest, problem.depot, []
    for node in route:
        clock += arc_cost(problem, previous, node)
        arrival = clock
        earliest, latest = problem.window[node]
        clock = max(clock, earliest)
        schedule.append((node, arrival, clock, max(0, clock - latest)))
        clock += problem.service[node]
        previous = node
    if route:
        clock += arc_cost(problem, previous, problem.depot)
    schedule.append((problem.depot, clock, clock,
                     max(0, clock - depot_latest)))
    return schedule


def time_window_lateness(routes, problem):
    """Returns (total lateness, number of late arrivals) over all
    routes; every vehicle has its own clock."""
    if problem.window is None:
        return 0, 0
    total = count = 0
    for route in routes:
        for _, _, _, lateness in route_schedule(route, problem):
            if lateness > 0:
                total += lateness
                count += 1
    return total, count


def evaluate(problem, tour):
    """Cost and constraint violations of a tour that has passed
    check_permutation."""
    routes = split_routes(tour, problem)
    lateness, late = time_window_lateness(routes, problem)
    return Evaluation(tour_cost(tour, problem),
                      capacity_excess(routes, problem),
                      precedence_violations(routes, problem),
                      lateness, late, routes)


def check_header(header, problem, result,
                 penalty_multiplier=PENALTY_MULTIPLIER):
    """Compare the numbers in the header of a tour file with the
    recomputed ones. Returns a list of error messages."""
    errors = []
    if "dimension" in header and header["dimension"] != problem.size:
        errors.append("DIMENSION is %d, expected %d"
                      % (header["dimension"], problem.size))
    if "cost" in header:
        if header["cost"] != result.cost:
            errors.append("the header gives cost %d, recomputed %d"
                          % (header["cost"], result.cost))
        expected = penalty_multiplier * result.penalty + result.cost
        if header["p"] != expected:
            errors.append("the header gives Cost = %d_%d, recomputed %d_%d "
                          "(penalty %d)" % (header["p"], header["cost"],
                                            expected, result.cost,
                                            result.penalty))
    if "lateness" in header:
        if (header["lateness"], header["late"]) != (result.lateness,
                                                    result.late):
            errors.append("the header gives lateness %d at %d nodes, "
                          "recomputed %d at %d"
                          % (header["lateness"], header["late"],
                             result.lateness, result.late))
    return errors


def verify(problem_file, tour_file, penalty_multiplier=PENALTY_MULTIPLIER):
    """Read both files and run all checks. Returns
    (problem, tour, result, errors); result is None if the tour is not
    a permutation. `errors` lists everything that makes the tour file
    invalid; constraint violations are in `result`, not in `errors`."""
    problem = read_problem(problem_file)
    tour, header = read_tour(tour_file)
    errors = check_permutation(tour, problem)
    if errors:
        return problem, tour, None, errors
    result = evaluate(problem, tour)
    errors = check_header(header, problem, result, penalty_multiplier)
    return problem, tour, result, errors


# ---------------------------------------------------------------------
# Report
# ---------------------------------------------------------------------

def _row(label, text):
    return "%-12s: %s" % (label, text)


def format_report(problem, result, schedule=False):
    """A readable summary: the routes with their cost, load and return
    time, the total cost and the violations. With `schedule`, every
    stop is listed with its arrival time, its window and the load."""
    lines = []
    described = "%d nodes" % problem.n
    if problem.vehicles > 1:
        described += ", %d vehicles (tour of %d nodes)" % (problem.vehicles,
                                                           problem.size)
    lines.append(_row("problem", described))
    lines.append(_row("constraints", ", ".join(problem.constraints())
                      or "none"))
    for number, route in enumerate(result.routes, 1):
        label = "route %d" % number if problem.vehicles > 1 else "tour"
        if not route:
            lines.append(_row(label, "not used"))
            continue
        stops = [problem.depot] + route + [problem.depot]
        cost = sum(arc_cost(problem, stops[i], stops[i + 1])
                   for i in range(len(stops) - 1))
        text = "%s   cost %d" % (" ".join(map(str, stops)), cost)
        if problem.capacity is not None:
            text += ", load %d of %d" % (route_load(route, problem),
                                         problem.capacity)
        times = None
        if problem.window is not None:
            times = route_schedule(route, problem)
            text += ", back at %d" % times[-1][1]
        lines.append(_row(label, text))
        if schedule:
            lines.extend(_stop_lines(route, problem, times))
        elif times:
            for node, arrival, _, lateness in times:
                if lateness > 0:
                    lines.append("%14snode %d: arrival %d, late by %d"
                                 % ("", node, arrival, lateness))
    if problem.vehicles > 1:
        lines.append(_row("vehicles", "%d of %d used"
                          % (result.vehicles_used, problem.vehicles)))
    lines.append(_row("cost", "%d" % result.cost))
    if problem.constraints():
        lines.append(_row("penalty", "%d (capacity %d, pickup and delivery "
                          "%d, time windows %d)"
                          % (result.penalty, result.capacity,
                             result.precedence, result.lateness)))
    return "\n".join(lines)


def _stop_lines(route, problem, times):
    """One line per stop of a route, for the report with schedule."""
    lines, load, visited = [], 0, set()
    deliveries = dict((p, d) for d, p in problem.pickup_of.items())
    stops = route + [problem.depot]
    for position, node in enumerate(stops):
        text = "%14snode %-4d" % ("", node)
        if times:
            _, arrival, start, lateness = times[position]
            earliest, latest = problem.window[node]
            text += " arrival %-6d window [%d, %s]" % (
                arrival, earliest,
                "none" if latest == NO_DEADLINE else "%d" % latest)
            if start > arrival:
                text += " waits %d" % (start - arrival)
            if lateness > 0:
                text += " LATE by %d" % lateness
        if position < len(route):
            if problem.demand is not None:
                load += problem.demand[node]
                text += " load %d" % load
                if problem.capacity is not None and load > problem.capacity:
                    text += " OVER by %d" % (load - problem.capacity)
            if node in problem.pickup_of:
                pickup = problem.pickup_of[node]
                text += " delivery (pickup at %d)" % pickup
                if pickup not in visited:
                    text += " NOT PICKED UP"
            elif node in deliveries:
                text += " pickup (delivery at %d)" % deliveries[node]
            visited.add(node)
        lines.append(text.rstrip())
    return lines


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Check a tour written by nls against its problem file.")
    parser.add_argument("problem", help="problem file")
    parser.add_argument("tour", help="tour file")
    parser.add_argument("--schedule", action="store_true",
                        help="list every stop with its arrival time, "
                             "window and load")
    parser.add_argument("--penalty-multiplier", type=int,
                        default=PENALTY_MULTIPLIER,
                        help="value of PENALTY_MULTIPLIER used in the run "
                             "(default %(default)s)")
    args = parser.parse_args(argv)
    try:
        problem, _, result, errors = verify(args.problem, args.tour,
                                            args.penalty_multiplier)
    except (FormatError, OSError) as error:
        print("ERROR: %s" % error)
        return 2
    if result is not None:
        print(format_report(problem, result, args.schedule))
    for error in errors:
        print("ERROR: %s" % error)
    if errors:
        print(_row("result", "INVALID"))
        return 2
    print(_row("result", "FEASIBLE" if result.feasible else "INFEASIBLE"))
    return 0 if result.feasible else 1


if __name__ == "__main__":
    sys.exit(main())

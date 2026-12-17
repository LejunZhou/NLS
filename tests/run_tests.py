#!/usr/bin/env python3
"""Regression tests for the nls solver.

    python tests/run_tests.py [--solver PATH] [-v] [--only GROUP] [--keep]

Run it after building the solver. Without --solver the executable is
looked up in ../solver (nls or nls.exe), or taken from the environment
variable NLS_SOLVER. The script needs Python 3 and nothing else; it
runs in well under a minute. It exits with 0 if every check passes and
with 1 otherwise.

Groups of checks:

    verifier    verify_tour.py on tours whose cost and violations are
                known by hand (no solver run)
    certify     the expected optimum of every fixture, re-derived by
                enumerating all tours (certify.py, no solver run)
    fixtures    the solver on the tiny instances of fixtures/: reported
                result, feasibility and tour against the certified
                optimum and against verify_tour.py
    negative    malformed problem and parameter files must be rejected
    examples    the examples of ../examples give the documented results
    routing     a pure ATSP file is solved by the ATSP core, a file
                with any constraint keyword by the constrained core
    parameters  a few properties of the parameter file
    robustness  limits of the input that must be handled cleanly: large
                costs, HASHING = NO, a tour file that cannot be written,
                the label of the result line, the cost of a start tour
                under a PI_FILE

The functions named test_* make the file usable with pytest as well
(pytest tests/run_tests.py); pytest is not required.
"""

import argparse
import contextlib
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
sys.dont_write_bytecode = True      # keep the source folders clean

import certify          # noqa: E402
import verify_tour      # noqa: E402

RELEASE = os.path.dirname(HERE)
FIXTURES_DIR = os.path.join(HERE, "fixtures")
NEGATIVE_DIR = os.path.join(HERE, "negative")
EXAMPLES_DIR = os.path.join(RELEASE, "examples")

TIMEOUT = 120           # seconds for one solver run
SEEDS = (1, 2, 3)       # every fixture is solved with each of these seeds
TRIALS = 50             # MAX_TRIALS for the fixtures
ERROR_MARKER = "*** Error ***"      # precedes every error message

# ---------------------------------------------------------------------
# Expected results
# ---------------------------------------------------------------------

# Fixture, optimal penalty, optimal cost. The optima were found with
# certify.py, which enumerates all tours; the group "certify" derives
# them again. A penalty above 0 means that no tour meets all
# constraints of the fixture.
FIXTURES = [
    ("atsp5_ring.atsp", 0, 5),
    ("tw5_loose.atsp", 0, 5),
    ("tw4_reverse.atsp", 0, 36),
    ("tw4_late_return.atsp", 1, 36),
    ("tw3_depot_deadline.atsp", 0, 41),
    ("tw5_repair.atsp", 0, 35),
    ("tw6_service_times.atsp", 0, 60),
    ("tw5_depot3.atsp", 0, 54),
    ("tw4_open_window.atsp", 0, 4),
    ("cvrp8_two_routes.vrp", 0, 235),
    ("cvrp7_unused_vehicle.vrp", 0, 111),
    ("cvrptw5_capacity.vrp", 0, 86),
    ("cvrptw5_windows.vrp", 0, 68),
    ("cvrptw5_depot_deadline.vrp", 0, 88),
    ("cvrptw5_joint.vrp", 0, 78),
    ("cvrptw6_service_times.vrp", 0, 78),
    ("pd5_order.atsp", 0, 79),
    ("pd5_interleaved.atsp", 0, 104),
    ("pd6_unpaired.atsp", 0, 90),
    ("pdcap5_load.vrp", 0, 30),
    ("pdcap4_same_route.vrp", 0, 68),
    ("pdtw4_wait.atsp", 0, 33),
    ("pdtw4_infeasible.atsp", 1, 14),
]

# Number of vehicles used in every optimal tour, where that is fixed.
VEHICLES_USED = {"cvrp7_unused_vehicle.vrp": 2}

# Tours with known cost and violations, for the checks of the verifier:
# fixture, tour, cost, capacity excess, pairs violated, lateness,
# number of late arrivals. The comments in the fixture files explain
# most of the numbers.
KNOWN_TOURS = [
    ("tw3_depot_deadline.atsp", [1, 2, 3], 9, 0, 0, 3, 1),
    ("tw4_reverse.atsp", [1, 2, 3, 4], 4, 0, 0, 16, 1),
    ("tw4_late_return.atsp", [1, 4, 3, 2], 36, 0, 0, 1, 1),
    ("tw5_repair.atsp", [1, 4, 2, 3, 5], 24, 0, 0, 8, 1),
    ("tw6_service_times.atsp", [1, 2, 5, 3, 4, 6], 50, 0, 0, 22, 2),
    ("tw4_open_window.atsp", [1, 2, 3, 4], 4, 0, 0, 0, 0),
    ("tw5_depot3.atsp", [1, 4, 3, 5, 2], 54, 0, 0, 0, 0),
    ("cvrp8_two_routes.vrp", [1, 2, 3, 4, 5, 6, 7, 8, 9], 390, 28, 0, 0, 0),
    ("cvrptw5_windows.vrp", [1, 2, 3, 4, 5, 6], 78, 0, 0, 28, 1),
    ("cvrptw5_depot_deadline.vrp", [1, 2, 3, 4, 5, 6], 84, 0, 0, 34, 1),
    ("pd5_order.atsp", [1, 3, 2, 5, 4], 64, 0, 2, 0, 0),
    ("pdcap4_same_route.vrp", [1, 2, 5, 4, 3], 66, 0, 1, 0, 0),
    ("pdcap5_load.vrp", [1, 2, 4, 3, 5, 6], 17, 1, 0, 0, 0),
]

# Malformed problem files of negative/ and a fragment of the error
# message that each one must produce. The fragments are short on
# purpose: the wording of the messages may change between versions of
# the solver. If a message was reworded and the file is still rejected
# for the right reason, adapt the fragment here.
NEGATIVE = [
    ("unknown_type.atsp", "Unknown TYPE"),
    ("unknown_weight_type.atsp", "Unknown EDGE_WEIGHT_TYPE"),
    ("unknown_weight_format.atsp", "Unknown EDGE_WEIGHT_FORMAT"),
    ("unknown_keyword.atsp", "Unknown keyword"),
    ("dimension_too_small.atsp", "DIMENSION < 3"),
    ("fractional_cost.atsp", "weight"),
    ("no_weight_section.atsp", "EDGE_WEIGHT_SECTION is missing"),
    ("tw_no_weight_section.atsp", "EDGE_WEIGHT_SECTION is missing"),
    ("weights_truncated.atsp", "Missing weight"),
    ("tw_weights_truncated.atsp", "Missing weight"),
    ("cost_too_large.atsp", "too large"),
    ("tw_cost_too_large.atsp", "too large"),
    ("fixed_edges.atsp", "fixed edges are not supported"),
    ("depot_out_of_range.atsp", "out of range"),
    ("tw_earliest_after_latest.atsp", "Earliest > Latest"),
    ("tw_negative_time.atsp", "out of range"),
    ("tw_node_twice.atsp", "occurs twice"),
    ("tw_node_out_of_range.atsp", "out of range"),
    ("tw_truncated.atsp", "Missing"),
    ("tw_several_vehicles_tsptw.atsp", "TYPE ACVRP"),
    ("cvrp_no_capacity.vrp", "CAPACITY not specified"),
    ("cvrp_depot_not_1.vrp", "depot must be node 1"),
    ("cvrp_negative_demand.vrp", "negative demand"),
    ("cvrp_vehicles_after_matrix.vrp", "VEHICLES must appear before"),
    ("cvrp_fixed_edges.vrp", "fixed edges are not supported"),
    ("gtsp_sets.atsp", "GTSP_SETS: GTSP sets and zone constraints are not "
     "supported"),
    ("zone_path.atsp", "ZONE_PATH_SECTION: GTSP sets and zone constraints "
     "are not supported"),
    ("pd_both_roles.atsp", "both Pickup and Delivery"),
    ("pd_not_mirrored.atsp", "not mirrored"),
    ("pd_self_pair.atsp", "paired with itself"),
    ("pd_depot_paired.atsp", "depot cannot be paired"),
    ("pd_partner_out_of_range.atsp", "out of range"),
    ("pd_node_twice.atsp", "occurs twice"),
    ("pd_truncated.atsp", "Missing"),
    ("pd_nonzero_field.atsp", "must be 0"),
    ("pd_several_vehicles_atsp.atsp", "TYPE ACVRP"),
    ("pdcap_delivery_positive.vrp", "positive demand"),
    ("pdcap_pair_sum.vrp", "sum to zero"),
    ("pdcap_unpaired_negative.vrp", "negative demand"),
]

# Defects of the parameter file and of the heatmap: name, lines added
# to (or replacing parts of) a valid parameter file, message fragment.
# {P} stands for a pure ATSP fixture, {C} for one with time windows and
# {R} for one with time windows on which the search must apply moves.
NEGATIVE_PARAMETERS = [
    ("two runs (ATSP core)", "{P}", ["RUNS = 2"], "RUNS"),
    ("two runs (constrained core)", "{C}", ["RUNS = 2"], "RUNS"),
    ("unknown keyword", "{P}", ["NO_SUCH_KEYWORD = 1"], "Unknown keyword"),
    ("KICK_TYPE = 2", "{P}", ["KICK_TYPE = 2"], "KICK_TYPE"),
    ("HEATMAP_CANDIDATES = 0", "{P}", ["HEATMAP_CANDIDATES = 0"],
     "HEATMAP_CANDIDATES"),
    ("MAX_TRIALS not a number", "{P}", ["MAX_TRIALS = ten"], "MAX_TRIALS"),
    # The constrained core sizes its undo stack with MOVE_TYPE and
    # accepts 0 to 1000.
    ("MOVE_TYPE = -12 (constrained core)", "{R}", ["MOVE_TYPE = -12"],
     "MOVE_TYPE"),
    ("MOVE_TYPE = 400000000 (constrained core)", "{R}",
     ["MOVE_TYPE = 400000000"], "MOVE_TYPE"),
    ("PI_FILE in the constrained core", "{C}", ["PI_FILE = none.pi"],
     "Unknown keyword"),
    ("problem file does not exist", "no_such_file.atsp", [], "PROBLEM_FILE"),
    ("heatmap file does not exist", "{P}",
     ["HEATMAP_FILE = no_such_file.heat"], "HEATMAP_FILE"),
    ("heatmap too small (ATSP core)", "{P}", ["HEATMAP_FILE = small.heat"],
     "heatmap"),
    ("heatmap too small (constrained core)", "{C}",
     ["HEATMAP_FILE = small.heat"], "heatmap"),
]

# Example folder, parameter file, problem file, tour file, cost of the
# tour that the run must find.
EXAMPLES = [
    ("atsp", "atsp.par", "atsp.atsp", "atsp.tour", 375),
    ("atsp", "atsp_no_heatmap.par", "atsp.atsp", "atsp_no_heatmap.tour", 375),
    ("acvrp", "acvrp.par", "acvrp.vrp", "acvrp.tour", 564),
    ("atsptw", "atsptw.par", "atsptw.atsp", "atsptw.tour", 499),
    ("acvrptw", "acvrptw.par", "acvrptw.vrp", "acvrptw.tour", 495),
    ("pdtsp", "pdtsp.par", "pdtsp.atsp", "pdtsp.tour", 414),
]

GROUPS = ("verifier", "certify", "fixtures", "negative", "examples",
          "routing", "parameters", "robustness")


# ---------------------------------------------------------------------
# Infrastructure
# ---------------------------------------------------------------------

class Run(object):
    """Result of one solver run."""

    def __init__(self, code, stdout, stderr):
        self.code = code
        self.stdout = stdout
        self.stderr = stderr

    @property
    def result(self):
        """(P, cost) of the result line 'Cost = <P>_<cost>', or None."""
        found = re.findall(r"Cost = (-?\d+)_(-?\d+), Runs", self.stdout)
        return (int(found[-1][0]), int(found[-1][1])) if found else None

    @property
    def label(self):
        """The label in front of the result line, or None."""
        found = re.findall(r"^(.*): Cost = -?\d+_-?\d+, Runs", self.stdout,
                           re.MULTILINE)
        return found[-1] if found else None

    def output(self, limit=600):
        text = (self.stderr.strip() + "\n" + self.stdout.strip()).strip()
        return text[-limit:]


class Suite(object):
    """Runs the checks and collects their results."""

    def __init__(self, solver, verbose=False, seeds=SEEDS):
        self.solver = os.path.abspath(solver)
        self.verbose = verbose
        self.seeds = tuple(seeds)
        self.work = tempfile.mkdtemp(prefix="nls_tests_")
        self.results = []           # (group, name, passed, detail)
        self.group = ""

    def close(self, keep=False):
        if keep:
            print("work directory kept: %s" % self.work)
        else:
            shutil.rmtree(self.work, ignore_errors=True)

    def directory(self, name):
        path = os.path.join(self.work, name)
        if not os.path.isdir(path):
            os.makedirs(path)
        return path

    def check(self, name, passed, detail=""):
        """Record one check; `detail` is shown if it fails."""
        self.results.append((self.group, name, bool(passed), detail))
        if self.verbose or not passed:
            print("  %-4s %s%s" % ("ok" if passed else "FAIL", name,
                                   "" if passed or not detail
                                   else "\n         " +
                                   str(detail).replace("\n", "\n         ")))
        return bool(passed)

    def solve(self, directory, parameter_file):
        """Run the solver in `directory` on `parameter_file`."""
        try:
            done = subprocess.run([self.solver, parameter_file],
                                  cwd=directory, stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE, timeout=TIMEOUT)
        except subprocess.TimeoutExpired:
            return Run(-1, "", "no result after %d seconds" % TIMEOUT)
        # The output is decoded leniently, so that an unexpected byte
        # cannot stop the suite.
        return Run(done.returncode,
                   done.stdout.decode("utf-8", "replace").replace("\r", ""),
                   done.stderr.decode("utf-8", "replace").replace("\r", ""))


def write_lines(path, lines):
    with open(path, "w", newline="\n") as handle:
        handle.write("\n".join(lines) + "\n")


def write_uniform_heatmap(path, size):
    """A heatmap of equal scores. The solver then takes the cheapest
    arcs of every node as candidates; the fixtures are so small that
    this means all arcs."""
    write_lines(path, [" ".join("0.0" if i == j else "0.5"
                                for j in range(size)) for i in range(size)])


def parameter_lines(problem, heatmap, tour, seed=1, trials=TRIALS, extra=()):
    lines = ["PROBLEM_FILE = %s" % problem]
    if heatmap:
        lines.append("HEATMAP_FILE = %s" % heatmap)
    lines += ["MAX_TRIALS = %d" % trials, "SEED = %d" % seed]
    if tour:
        lines.append("TOUR_FILE = %s" % tour)
    return lines + list(extra)


def read_tour_nodes(path):
    return verify_tour.read_tour(path)[0]


def call_main(function, arguments):
    """Call the main function of a script with the given command line.
    Returns (exit code, printed text)."""
    buffer = io.StringIO()
    with contextlib.redirect_stdout(buffer):
        code = function(arguments)
    return code, buffer.getvalue()


def stem(name):
    return os.path.splitext(name)[0]


# ---------------------------------------------------------------------
# The groups
# ---------------------------------------------------------------------

def check_verifier(suite):
    """verify_tour.py on tours with known properties."""
    for name, tour, cost, capacity, pairs, lateness, late in KNOWN_TOURS:
        problem = verify_tour.read_problem(os.path.join(FIXTURES_DIR, name))
        errors = verify_tour.check_permutation(tour, problem)
        result = verify_tour.evaluate(problem, tour)
        found = (result.cost, result.capacity, result.precedence,
                 result.lateness, result.late)
        expected = (cost, capacity, pairs, lateness, late)
        suite.check("%s, tour %s" % (name, " ".join(map(str, tour))),
                    not errors and found == expected,
                    "expected (cost, capacity excess, pairs, lateness, "
                    "late arrivals) = %s, found %s %s"
                    % (expected, found, errors))

    ring = verify_tour.read_problem(os.path.join(FIXTURES_DIR,
                                                 "atsp5_ring.atsp"))
    for label, tour in (("node twice", [1, 2, 2, 4, 5]),
                        ("node missing", [1, 2, 3, 4]),
                        ("node out of range", [1, 2, 3, 4, 6])):
        suite.check("invalid tour is detected: %s" % label,
                    verify_tour.check_permutation(tour, ring))
    suite.check("valid tour is accepted",
                not verify_tour.check_permutation([3, 1, 5, 2, 4], ring))

    two = verify_tour.read_problem(os.path.join(FIXTURES_DIR,
                                                "cvrp7_unused_vehicle.vrp"))
    routes = verify_tour.split_routes([1, 4, 2, 6, 8, 9, 5, 3, 7], two)
    suite.check("routes are cut at the depot copies",
                routes == [[4, 2, 6], [], [5, 3, 7]] and
                verify_tour.vehicles_used(routes) == 2, routes)

    result = verify_tour.evaluate(ring, [1, 2, 3, 4, 5])
    good = {"dimension": 5, "p": 5, "cost": 5, "lateness": 0, "late": 0}
    suite.check("matching tour header is accepted",
                not verify_tour.check_header(good, ring, result))
    for key, value in (("cost", 6), ("p", 1505), ("dimension", 6),
                       ("late", 1)):
        bad = dict(good)
        bad[key] = value
        suite.check("wrong tour header is detected: %s" % key,
                    verify_tour.check_header(bad, ring, result))

    # The command lines of verify_tour.py and certify.py.
    work = suite.directory("verifier")
    problem = os.path.join(FIXTURES_DIR, "tw3_depot_deadline.atsp")
    path = os.path.join(work, "command.tour")
    for label, nodes, code in (("feasible tour", [1, 3, 2], 0),
                               ("late tour", [1, 2, 3], 1),
                               ("invalid tour", [1, 2, 2], 2)):
        write_lines(path, ["TYPE : TOUR", "DIMENSION : 3", "TOUR_SECTION"] +
                    [str(node) for node in nodes] + ["-1", "EOF"])
        found, text = call_main(verify_tour.main, [problem, path])
        suite.check("verify_tour.py, %s: exit code %d" % (label, code),
                    found == code, "exit code %d\n%s" % (found, text))
    found, text = call_main(certify.main, [problem])
    suite.check("certify.py prints the optimum of a fixture",
                found == 0 and "OPTIMUM: penalty 0, cost 41" in text, text)


def check_certify(suite):
    """Derive the optimum of every fixture again by enumeration."""
    for name, penalty, cost in FIXTURES:
        problem = verify_tour.read_problem(os.path.join(FIXTURES_DIR, name))
        found = certify.optimum(problem)
        suite.check("%s: optimum (penalty, cost) = (%d, %d)"
                    % (name, penalty, cost), found == (penalty, cost),
                    "enumeration gives %s" % (found,))
    listed = set(name for name, _, _ in FIXTURES)
    present = set(name for name in os.listdir(FIXTURES_DIR)
                  if name.endswith((".atsp", ".vrp")))
    suite.check("every fixture file has an expected result",
                listed == present, sorted(listed ^ present))


def check_fixtures(suite):
    """The solver must find the certified optimum of every fixture,
    report it correctly and write a tour that the verifier confirms."""
    work = suite.directory("fixtures")
    multiplier = verify_tour.PENALTY_MULTIPLIER
    for name, penalty, cost in FIXTURES:
        shutil.copy(os.path.join(FIXTURES_DIR, name), work)
        problem = verify_tour.read_problem(os.path.join(work, name))
        heatmap = "uniform%d.heat" % problem.size
        write_uniform_heatmap(os.path.join(work, heatmap), problem.size)
        for seed in suite.seeds:
            label = "%s, seed %d" % (name, seed)
            tour_file = "%s.%d.tour" % (stem(name), seed)
            write_lines(os.path.join(work, "run.par"),
                        parameter_lines(name, heatmap, tour_file, seed))
            run = suite.solve(work, "run.par")
            if not suite.check(label + ": the run ends with exit code 0",
                               run.code == 0, run.output()):
                continue
            expected = (multiplier * penalty + cost, cost)
            suite.check(label + ": reported result Cost = %d_%d" % expected,
                        run.result == expected,
                        "reported %s" % (run.result,))
            suite.check(label + ": feasibility is reported correctly",
                        run.result is not None and
                        (run.result[0] == run.result[1]) == (penalty == 0))
            path = os.path.join(work, tour_file)
            if not suite.check(label + ": the tour file is written",
                               os.path.isfile(path)):
                continue
            try:
                _, tour, result, errors = verify_tour.verify(
                    os.path.join(work, name), path)
            except verify_tour.FormatError as error:
                suite.check(label + ": the tour file is readable", False,
                            error)
                continue
            if not suite.check(label + ": the tour is valid and its header "
                               "agrees with the verifier", not errors,
                               "; ".join(errors)):
                continue
            suite.check(label + ": the verifier finds penalty %d, cost %d"
                        % (penalty, cost),
                        (result.penalty, result.cost) == (penalty, cost),
                        "found penalty %d, cost %d"
                        % (result.penalty, result.cost))
            suite.check(label + ": the tour starts at the depot",
                        tour[0] == problem.depot, tour)
            if name in VEHICLES_USED:
                suite.check(label + ": %d vehicles are used"
                            % VEHICLES_USED[name],
                            result.vehicles_used == VEHICLES_USED[name],
                            result.routes)


def _expect_error(suite, label, work, tour_file, fragment, code=1):
    """Run run.par in `work`; the solver must stop with an error whose
    message contains `fragment`, and must not write a tour."""
    path = os.path.join(work, tour_file)
    if os.path.exists(path):
        os.remove(path)
    run = suite.solve(work, "run.par")
    # The message follows the line "*** Error ***" on standard error.
    # What stands before it (the line that names the core, the input
    # line that caused the error) is not searched.
    message = run.stderr.split(ERROR_MARKER)[-1]
    suite.check(label + ": rejected with exit code %d" % code,
                run.code == code and ERROR_MARKER in run.stderr,
                "exit code %d\n%s" % (run.code, run.output()))
    suite.check(label + ": the message mentions '%s'" % fragment,
                fragment.lower() in message.lower(), run.output())
    suite.check(label + ": no tour is written", not os.path.exists(path))


def check_negative(suite):
    """Malformed input must be rejected with an error message."""
    work = suite.directory("negative")
    write_uniform_heatmap(os.path.join(work, "uniform.heat"), 8)
    write_lines(os.path.join(work, "small.heat"), ["0.0 0.5", "0.5 0.0"])
    for name, fragment in NEGATIVE:
        shutil.copy(os.path.join(NEGATIVE_DIR, name), work)
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines(name, "uniform.heat", "out.tour"))
        _expect_error(suite, name, work, "out.tour", fragment)
    listed = set(name for name, _ in NEGATIVE)
    present = set(name for name in os.listdir(NEGATIVE_DIR)
                  if name.endswith((".atsp", ".vrp")))
    suite.check("every file of negative/ is tested", listed == present,
                sorted(listed ^ present))

    names = {"{P}": "atsp5_ring.atsp", "{C}": "tw5_loose.atsp",
             "{R}": "tw5_repair.atsp"}
    for name in names.values():
        shutil.copy(os.path.join(FIXTURES_DIR, name), work)
    for label, problem, extra, fragment in NEGATIVE_PARAMETERS:
        # A later entry of a keyword replaces an earlier one, so the
        # added lines can override the valid ones.
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines(names.get(problem, problem),
                                    "uniform.heat", "out.tour",
                                    extra=extra))
        _expect_error(suite, label, work, "out.tour", fragment)

    write_lines(os.path.join(work, "run.par"),
                ["HEATMAP_FILE = uniform.heat", "MAX_TRIALS = 1"])
    _expect_error(suite, "parameter file without PROBLEM_FILE", work,
                  "out.tour", "missing")

    try:
        done = subprocess.run([suite.solver], cwd=work,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              timeout=TIMEOUT)
        code, text = done.returncode, (done.stderr + done.stdout).decode(
            "utf-8", "replace")
    except subprocess.TimeoutExpired:
        code, text = -1, "no result"
    suite.check("no argument: exit code 2 and a usage line",
                code == 2 and "usage" in text.lower(),
                "exit code %d\n%s" % (code, text))


def check_examples(suite):
    """Every example must give its expected result."""
    work = os.path.join(suite.work, "examples")
    shutil.copytree(EXAMPLES_DIR, work)
    for folder, parameters, problem, tour_file, cost in EXAMPLES:
        label = "examples/%s/%s" % (folder, parameters)
        directory = os.path.join(work, folder)
        path = os.path.join(directory, tour_file)
        if os.path.exists(path):
            os.remove(path)
        run = suite.solve(directory, parameters)
        if not suite.check(label + ": the run ends with exit code 0",
                           run.code == 0, run.output()):
            continue
        suite.check(label + ": reported result Cost = %d_%d" % (cost, cost),
                    run.result == (cost, cost), "reported %s" % (run.result,))
        if not suite.check(label + ": the tour file is written",
                           os.path.isfile(path)):
            continue
        _, _, result, errors = verify_tour.verify(
            os.path.join(directory, problem), path)
        suite.check(label + ": the tour is valid, feasible and costs %d"
                    % cost,
                    not errors and result.feasible and result.cost == cost,
                    "; ".join(errors) or "penalty %d, cost %d"
                    % (result.penalty, result.cost))

    # The heatmaps of the examples follow the rule of cost_heatmap.py.
    script = os.path.join(EXAMPLES_DIR, "cost_heatmap.py")
    for folder, problem in sorted(set((e[0], e[2]) for e in EXAMPLES)):
        directory = os.path.join(work, folder)
        done = subprocess.run([sys.executable, script, problem, "again.heat"],
                              cwd=directory, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, timeout=TIMEOUT)
        same = False
        if done.returncode == 0:
            with open(os.path.join(directory, "again.heat")) as new, \
                    open(os.path.join(directory, folder + ".heat")) as old:
                same = new.read().split() == old.read().split()
        suite.check("examples/%s: the heatmap is the one cost_heatmap.py "
                    "writes" % folder, same,
                    done.stderr.decode("utf-8", "replace"))


def check_routing(suite):
    """The entry point chooses the core from the problem file and names
    it in one line on standard error."""
    work = suite.directory("routing")
    write_uniform_heatmap(os.path.join(work, "uniform.heat"), 5)
    with open(os.path.join(FIXTURES_DIR, "atsp5_ring.atsp")) as handle:
        ring = handle.read().splitlines()
    matrix = ring.index("EDGE_WEIGHT_SECTION")
    end = ring.index("EOF")
    windows = ["TIME_WINDOW_SECTION"] + ["%d 0 1000" % i for i in range(1, 6)]
    demands = ["DEMAND_SECTION"] + ["%d 0" % i for i in range(1, 6)]
    pairs = ["PICKUP_AND_DELIVERY_SECTION", "1 0 0 0 0 0 0",
             "2 0 0 0 0 0 3", "3 0 0 0 0 2 0", "4 0 0 0 0 0 0",
             "5 0 0 0 0 0 0"]

    def variant(head=(), tail=(), type_line=None):
        lines = list(ring[:matrix]) + list(head) + ring[matrix:end] + \
            list(tail) + ["EOF"]
        if type_line:
            lines = [type_line if line.startswith("TYPE") else line
                     for line in lines]
        return lines

    # name, lines of the problem file, lines added to the parameter
    # file, core. All variants have the optimal tour 1 2 3 4 5, cost 5.
    cases = [
        ("pure ATSP file", ring, [], "atsp"),
        ("TYPE : TSP", variant(type_line="TYPE : TSP"), [], "atsp"),
        ("keywords in lower case",
         [line.lower() if line.startswith(("TYPE", "DIMENSION")) else line
          for line in ring], [], "atsp"),
        ("TYPE : TSPTW without windows", variant(type_line="TYPE : TSPTW"),
         [], "constrained"),
        ("TIME_WINDOW_SECTION after the matrix", variant(tail=windows), [],
         "constrained"),
        ("PICKUP_AND_DELIVERY_SECTION", variant(tail=pairs), [],
         "constrained"),
        ("DEMAND_SECTION", variant(tail=demands), [], "constrained"),
        ("DEPOT_SECTION", variant(tail=["DEPOT_SECTION", "1", "-1"]), [],
         "constrained"),
        ("CAPACITY : 100", variant(head=["CAPACITY : 100"]), [],
         "constrained"),
        ("VEHICLES : 1", variant(head=["VEHICLES : 1"]), [], "constrained"),
        ("SERVICE_TIME : 0", variant(head=["SERVICE_TIME : 0"]), [],
         "constrained"),
        ("TIME_WINDOWS = YES in the parameter file", ring,
         ["TIME_WINDOWS = YES"], "constrained"),
    ]
    for number, (label, lines, extra, core) in enumerate(cases):
        problem = "case%d.atsp" % number
        write_lines(os.path.join(work, problem), lines)
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines(problem, "uniform.heat", "out.tour",
                                    extra=extra))
        run = suite.solve(work, "run.par")
        line = [text for text in run.stderr.splitlines()
                if text.startswith("NLS:")]
        suite.check("%s -> %s core" % (label, core),
                    len(line) == 1 and line[0].endswith("-> %s core" % core),
                    run.output())
        suite.check("%s: solved, Cost = 5_5" % label,
                    run.code == 0 and run.result == (5, 5), run.output())
        suite.check("%s: standard output has no routing line" % label,
                    "NLS:" not in run.stdout)

    write_lines(os.path.join(work, "run.par"),
                parameter_lines("no_such_file.atsp", "uniform.heat",
                                "out.tour"))
    run = suite.solve(work, "run.par")
    suite.check("unreadable problem file -> constrained core, which "
                "reports the error",
                run.code == 1 and "constrained core" in run.stderr,
                run.output())


def check_parameters(suite):
    """Properties of the parameter file."""
    work = suite.directory("parameters")
    for name in ("atsp5_ring.atsp", "tw5_repair.atsp"):
        shutil.copy(os.path.join(FIXTURES_DIR, name), work)
    write_uniform_heatmap(os.path.join(work, "uniform.heat"), 5)

    # Without a heatmap the solver computes its own candidate lists.
    for name, cost in (("atsp5_ring.atsp", 5), ("tw5_repair.atsp", 35)):
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines(name, None, "plain.tour"))
        run = suite.solve(work, "run.par")
        suite.check("%s without HEATMAP_FILE: Cost = %d_%d"
                    % (name, cost, cost),
                    run.code == 0 and run.result == (cost, cost),
                    run.output())

    # A file name may contain spaces and a directory.
    nested = os.path.join(work, "sub dir")
    os.makedirs(nested)
    shutil.copy(os.path.join(work, "atsp5_ring.atsp"),
                os.path.join(nested, "ring five.atsp"))
    write_lines(os.path.join(work, "run.par"),
                parameter_lines("sub dir/ring five.atsp", "uniform.heat",
                                "sub dir/ring five.tour"))
    run = suite.solve(work, "run.par")
    suite.check("file names with spaces and a directory",
                run.code == 0 and run.result == (5, 5) and
                os.path.isfile(os.path.join(nested, "ring five.tour")),
                run.output())

    # "$" in TOUR_FILE is replaced by <P>_<cost>.
    write_lines(os.path.join(work, "run.par"),
                parameter_lines("atsp5_ring.atsp", "uniform.heat",
                                "ring.$.tour"))
    run = suite.solve(work, "run.par")
    suite.check("'$' in TOUR_FILE becomes the result",
                run.code == 0 and
                os.path.isfile(os.path.join(work, "ring.5_5.tour")),
                run.output())

    # Keywords are not case sensitive; "#" starts a comment; the last
    # entry of a keyword counts.
    write_lines(os.path.join(work, "run.par"),
                ["# a comment line", "problem_file = atsp5_ring.atsp",
                 "Heatmap_File = uniform.heat", "MAX_TRIALS = 0",
                 "MAX_TRIALS = 10  # the last entry counts",
                 "tour_file = case.tour", "EOF", "NO_SUCH_KEYWORD = 1"])
    run = suite.solve(work, "run.par")
    suite.check("lower-case keywords, comments, repeated entries, EOF",
                run.code == 0 and run.result == (5, 5), run.output())

    # MOVE_TYPE, a keyword of LKH, is accepted by both cores and does
    # not change the result.
    for name, cost in (("atsp5_ring.atsp", 5), ("tw5_repair.atsp", 35)):
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines(name, "uniform.heat", "move_type.tour",
                                    extra=["MOVE_TYPE = 5"]))
        run = suite.solve(work, "run.par")
        suite.check("%s with MOVE_TYPE = 5: Cost = %d_%d"
                    % (name, cost, cost),
                    run.code == 0 and run.result == (cost, cost),
                    run.output())

    # MAX_TRIALS = 0 with INITIAL_TOUR_FILE evaluates the given tour
    # (ATSP core).
    write_lines(os.path.join(work, "start.tour"),
                ["TYPE : TOUR", "DIMENSION : 5", "TOUR_SECTION", "1", "3",
                 "5", "2", "4", "-1", "EOF"])
    write_lines(os.path.join(work, "run.par"),
                parameter_lines("atsp5_ring.atsp", "uniform.heat",
                                "start_out.tour", trials=0,
                                extra=["INITIAL_TOUR_FILE = start.tour"]))
    run = suite.solve(work, "run.par")
    kept = os.path.isfile(os.path.join(work, "start_out.tour")) and \
        read_tour_nodes(os.path.join(work, "start_out.tour"))
    suite.check("MAX_TRIALS = 0 evaluates the tour of INITIAL_TOUR_FILE",
                run.code == 0 and run.result == (495, 495) and
                kept == [1, 3, 5, 2, 4], "%s\n%s" % (kept, run.output()))

    # The same seed gives the same tour.
    shutil.copy(os.path.join(FIXTURES_DIR, "cvrp8_two_routes.vrp"), work)
    write_uniform_heatmap(os.path.join(work, "uniform9.heat"), 9)
    tours = []
    for attempt in (1, 2):
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines("cvrp8_two_routes.vrp", "uniform9.heat",
                                    "repeat%d.tour" % attempt, seed=7))
        run = suite.solve(work, "run.par")
        path = os.path.join(work, "repeat%d.tour" % attempt)
        tours.append(os.path.isfile(path) and read_tour_nodes(path))
    suite.check("two runs with the same seed give the same tour",
                tours[0] and tours[0] == tours[1], tours)


def geometric_instance(size, seed=1):
    """Lines of an asymmetric problem file with `size` nodes: points in
    a square, the cost of an arc is the distance of its end points
    scaled by a factor between 0.8 and 1.2. The numbers come from a
    linear congruential generator, so the file is the same everywhere.
    Unlike the tiny fixtures, such an instance has many local optima."""
    state = [seed]

    def draw():
        state[0] = (1103515245 * state[0] + 12345) % 2147483648
        return state[0] >> 8

    points = [(draw() % 1000, draw() % 1000) for _ in range(size)]
    rows = []
    for i in range(size):
        row = []
        for j in range(size):
            if i == j:
                row.append(0)
                continue
            dx = points[i][0] - points[j][0]
            dy = points[i][1] - points[j][1]
            distance = int((dx * dx + dy * dy) ** 0.5)
            row.append(10 + distance * (80 + draw() % 41) // 100)
        rows.append(" ".join(str(cost) for cost in row))
    return ["NAME : geometric%d" % size, "TYPE : ATSP",
            "DIMENSION : %d" % size, "EDGE_WEIGHT_TYPE : EXPLICIT",
            "EDGE_WEIGHT_FORMAT : FULL_MATRIX", "EDGE_WEIGHT_SECTION"] + \
        rows + ["EOF"]


def check_robustness(suite):
    """Limits of the input that the solver must handle cleanly."""
    work = suite.directory("robustness")
    write_uniform_heatmap(os.path.join(work, "uniform.heat"), 5)
    with open(os.path.join(FIXTURES_DIR, "atsp5_ring.atsp")) as handle:
        ring = handle.read().splitlines()

    def as_tsptw(lines):
        """The same problem, sent to the constrained core by its TYPE."""
        return ["TYPE : TSPTW" if line.startswith("TYPE") else line
                for line in lines]

    # The label in front of the result line is the name of the problem
    # file without directory and extension.
    nested = os.path.join(work, "sub dir")
    os.makedirs(nested)
    write_lines(os.path.join(work, "ring.atsp"), ring)
    write_lines(os.path.join(nested, "ring five.v2.atsp"), ring)
    names = [("ring.atsp", "ring"),
             ("sub dir/ring five.v2.atsp", "ring five.v2"),
             ("./sub dir/../ring.atsp", "ring")]
    if os.name == "nt":
        names.append(("sub dir\\ring five.v2.atsp", "ring five.v2"))
    for problem, label in names:
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines(problem, "uniform.heat", "label.tour"))
        run = suite.solve(work, "run.par")
        suite.check("PROBLEM_FILE = %s: the result line starts with '%s:'"
                    % (problem, label),
                    run.code == 0 and run.label == label and
                    run.result == (5, 5), run.output())

    # Every arc cost times PRECISION must fit in a 32-bit integer. The
    # files negative/cost_too_large.atsp and tw_cost_too_large.atsp are
    # rejected with the default PRECISION = 100 (group "negative") and
    # must be solved with PRECISION = 1. Their message must name the
    # cost and the limit.
    for name in ("cost_too_large.atsp", "tw_cost_too_large.atsp"):
        shutil.copy(os.path.join(NEGATIVE_DIR, name), work)
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines(name, "uniform.heat", "large.tour"))
        run = suite.solve(work, "run.par")
        message = run.stderr.split(ERROR_MARKER)[-1]
        suite.check("%s: the message names the cost and the limit" % name,
                    "30000000" in message and "2147483647" in message,
                    run.output())
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines(name, "uniform.heat", "large.tour",
                                    extra=["PRECISION = 1"]))
        run = suite.solve(work, "run.par")
        solved = False
        detail = run.output()
        path = os.path.join(work, "large.tour")
        if run.code == 0 and os.path.isfile(path):
            _, _, result, errors = verify_tour.verify(
                os.path.join(work, name), path)
            # A tour that avoids the one large arc costs less than 200.
            solved = not errors and result.feasible and \
                run.result == (result.cost, result.cost) and \
                result.cost < 200
            detail = "; ".join(errors) or detail
            os.remove(path)
        suite.check("%s with PRECISION = 1: solved, the tour avoids the "
                    "large arc" % name, solved, detail)

    # The diagonal of the matrix is not the cost of an arc. A large
    # marker there is accepted with any PRECISION.
    marked = [line.replace("  0", " 99999999", 1) if index > 6 else line
              for index, line in enumerate(ring)]
    for label, lines in (("ATSP core", marked),
                         ("constrained core", as_tsptw(marked))):
        write_lines(os.path.join(work, "marked.atsp"), lines)
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines("marked.atsp", "uniform.heat",
                                    "marked.tour"))
        run = suite.solve(work, "run.par")
        suite.check("diagonal entries of 99999999 are accepted (%s)" % label,
                    run.code == 0 and run.result == (5, 5), run.output())

    # A PI_FILE (ATSP core) adds potentials to the costs that the search
    # works with; the reported cost is the cost of the tour in the
    # units of the problem file. With MAX_TRIALS = 0 the result is the
    # start tour, whose cost is computed apart from the search.
    write_lines(os.path.join(work, "ring.pi"),
                ["5", "1 100 -100", "2 300 0", "3 0 200", "4 -50 50",
                 "5 0 700"])
    for trials in (0, 20):
        label = "PI_FILE with MAX_TRIALS = %d" % trials
        path = os.path.join(work, "potentials.tour")
        if os.path.exists(path):
            os.remove(path)
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines("ring.atsp", "uniform.heat",
                                    "potentials.tour", trials=trials,
                                    extra=["PI_FILE = ring.pi"]))
        run = suite.solve(work, "run.par")
        agree = False
        detail = run.output()
        if run.code == 0 and os.path.isfile(path):
            _, _, result, errors = verify_tour.verify(
                os.path.join(work, "ring.atsp"), path)
            agree = not errors and run.result == (result.cost, result.cost)
            detail = "; ".join(errors) or "reported %s, the tour costs %d" \
                % (run.result, result.cost)
        suite.check(label + ": the reported cost is the cost of the tour",
                    agree, detail)
        if trials:
            suite.check(label + ": Cost = 5_5", run.result == (5, 5),
                        run.output())

    # HASHING = NO. The instance is large enough for the trials to end
    # in different local optima, which makes the ATSP core merge tours.
    size = 60
    write_lines(os.path.join(work, "geometric.atsp"),
                geometric_instance(size))
    write_uniform_heatmap(os.path.join(work, "uniform60.heat"), size)
    for label, heatmap in (("with a heatmap", "uniform60.heat"),
                           ("without a heatmap", None)):
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines("geometric.atsp", heatmap,
                                    "geometric.tour", trials=100,
                                    extra=["HASHING = NO"]))
        path = os.path.join(work, "geometric.tour")
        if os.path.exists(path):
            os.remove(path)
        run = suite.solve(work, "run.par")
        valid = False
        detail = run.output()
        if run.code == 0 and os.path.isfile(path):
            _, _, result, errors = verify_tour.verify(
                os.path.join(work, "geometric.atsp"), path)
            valid = not errors and run.result == (result.cost, result.cost)
            detail = "; ".join(errors) or detail
        suite.check("HASHING = NO, %d nodes, %s: the run ends with a valid "
                    "tour" % (size, label), valid, detail)

    # A tour file that cannot be opened: the result is still printed,
    # the error is reported and the exit code is 1.
    for label, lines in (("ATSP core", ring),
                         ("constrained core", as_tsptw(ring))):
        write_lines(os.path.join(work, "plain.atsp"), lines)
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines("plain.atsp", "uniform.heat",
                                    "no_such_directory/out.tour"))
        run = suite.solve(work, "run.par")
        message = run.stderr.split(ERROR_MARKER)[-1]
        suite.check("TOUR_FILE in a missing directory (%s): error message "
                    "and exit code 1" % label,
                    run.code == 1 and ERROR_MARKER in run.stderr and
                    "TOUR_FILE" in message, "exit code %d\n%s"
                    % (run.code, run.output()))
        suite.check("TOUR_FILE in a missing directory (%s): the result is "
                    "still printed" % label, run.result == (5, 5),
                    run.output())

    # At TRACE_LEVEL 0 standard output holds the result line only, also
    # for a file whose time windows use the latest time 1000000 ("no
    # deadline"); the solver mentions that convention at TRACE_LEVEL 1.
    windows = ["TIME_WINDOW_SECTION"] + \
        ["%d 0 1000000" % i for i in range(1, 6)]
    end = ring.index("EOF")
    write_lines(os.path.join(work, "open.atsp"),
                as_tsptw(ring[:end]) + windows + ["EOF"])
    for level in (0, 1):
        write_lines(os.path.join(work, "run.par"),
                    parameter_lines("open.atsp", "uniform.heat", "open.tour",
                                    extra=["TRACE_LEVEL = %d" % level]))
        run = suite.solve(work, "run.par")
        if level == 0:
            suite.check("latest time 1000000, TRACE_LEVEL = 0: standard "
                        "output is the result line only",
                        run.code == 0 and run.result == (5, 5) and
                        len(run.stdout.strip().splitlines()) == 1,
                        run.output())
        else:
            suite.check("latest time 1000000, TRACE_LEVEL = 1: the "
                        "no-deadline convention is mentioned",
                        run.code == 0 and "Latest == 1000000" in run.stdout,
                        run.output())

    # The marks of a move chain are stamped with a counter. It must be
    # unsigned and the marks must be cleared when it wraps; a run cannot
    # show this, because the counter wraps after about four billion
    # chains. The check reads the sources if they lie next to the
    # executable, as they do in the solver folder.
    source = os.path.join(os.path.dirname(suite.solver), "src")
    for core in ("atsp", "constrained"):
        path = os.path.join(source, core, "Moves.c")
        if not os.path.isfile(path):
            continue
        with open(path) as handle:
            text = handle.read()
        suite.check("src/%s/Moves.c: the chain stamp is unsigned and the "
                    "marks are cleared when it wraps" % core,
                    "static unsigned ChainStamp" in text and
                    re.search(r"if \(\+\+ChainStamp == 0\) \{\s*"
                              r"memset\(AddedStamp, 0,", text) is not None)


CHECKS = {
    "verifier": check_verifier,
    "certify": check_certify,
    "fixtures": check_fixtures,
    "negative": check_negative,
    "examples": check_examples,
    "routing": check_routing,
    "parameters": check_parameters,
    "robustness": check_robustness,
}
NEEDS_SOLVER = ("fixtures", "negative", "examples", "routing", "parameters",
                "robustness")


# ---------------------------------------------------------------------
# Running
# ---------------------------------------------------------------------

def default_solver():
    """NLS_SOLVER, or the executable in ../solver."""
    if os.environ.get("NLS_SOLVER"):
        return os.environ["NLS_SOLVER"]
    folder = os.path.join(RELEASE, "solver")
    for name in ("nls.exe", "nls") if os.name == "nt" else ("nls", "nls.exe"):
        if os.path.isfile(os.path.join(folder, name)):
            return os.path.join(folder, name)
    return os.path.join(folder, "nls.exe" if os.name == "nt" else "nls")


def run_groups(suite, groups):
    """Run the named groups; returns the number of failed checks."""
    for group in groups:
        suite.group = group
        started = time.time()
        before = len(suite.results)
        print("[%s]" % group)
        try:
            CHECKS[group](suite)
        except Exception as error:      # a crash of a group is a failure
            suite.check("the group runs to its end", False,
                        "%s: %s" % (type(error).__name__, error))
        mine = suite.results[before:]
        failed = sum(1 for entry in mine if not entry[2])
        print("  %d checks, %d failed (%.1f s)"
              % (len(mine), failed, time.time() - started))
    return sum(1 for entry in suite.results if not entry[2])


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Regression tests for the nls solver.")
    parser.add_argument("--solver", metavar="PATH", default=None,
                        help="the nls executable (default: ../solver/nls "
                             "or the environment variable NLS_SOLVER)")
    parser.add_argument("--only", metavar="GROUP", action="append",
                        choices=GROUPS,
                        help="run only this group (may be repeated): "
                             + ", ".join(GROUPS))
    parser.add_argument("--seeds", metavar="N", type=int, nargs="+",
                        default=list(SEEDS),
                        help="seeds for the fixtures (default: 1 2 3)")
    parser.add_argument("-v", "--verbose", action="store_true",
                        help="list every check, not only the failed ones")
    parser.add_argument("--keep", action="store_true",
                        help="keep the work directory with all files")
    args = parser.parse_args(argv)

    groups = [group for group in GROUPS if not args.only or
              group in args.only]
    solver = os.path.abspath(args.solver or default_solver())
    print("nls regression tests")
    print("solver: %s" % solver)
    print("python: %s" % sys.version.split()[0])
    if any(group in NEEDS_SOLVER for group in groups) and \
            not os.path.isfile(solver):
        print("ERROR: the solver executable was not found. Build it first "
              "(see ../README.md) or pass --solver PATH.")
        return 2

    started = time.time()
    suite = Suite(solver, args.verbose, args.seeds)
    try:
        failed = run_groups(suite, groups)
    finally:
        suite.close(args.keep)
    total = len(suite.results)
    print("")
    print("Summary: %d checks, %d passed, %d failed (%.1f s)"
          % (total, total - failed, failed, time.time() - started))
    if failed:
        print("Failed checks:")
        for group, name, passed, _ in suite.results:
            if not passed:
                print("  [%s] %s" % (group, name))
        print("TESTS FAILED")
        return 1
    print("ALL TESTS PASSED")
    return 0


# ---------------------------------------------------------------------
# pytest entry points (optional)
# ---------------------------------------------------------------------

def _run_group_for_pytest(group):
    suite = Suite(default_solver())
    try:
        failed = run_groups(suite, [group])
        names = [name for _, name, passed, _ in suite.results if not passed]
    finally:
        suite.close()
    assert failed == 0, "failed checks: %s" % "; ".join(names)


def test_verifier():
    _run_group_for_pytest("verifier")


def test_certify():
    _run_group_for_pytest("certify")


def test_fixtures():
    _run_group_for_pytest("fixtures")


def test_negative():
    _run_group_for_pytest("negative")


def test_examples():
    _run_group_for_pytest("examples")


def test_routing():
    _run_group_for_pytest("routing")


def test_parameters():
    _run_group_for_pytest("parameters")


def test_robustness():
    _run_group_for_pytest("robustness")


if __name__ == "__main__":
    sys.exit(main())

/*
 * ReadParameters.c -- the parameter file.
 *
 * The ReadParameters function reads the parameter file named on the
 * command line.
 *
 * All entries of the parameter file are of the form <keyword> = <value>
 * (or <keyword><whitespace><value>), where <keyword> denotes an
 * alphanumeric keyword and <value> denotes alphanumeric or numeric data.
 * Keywords are not case sensitive. There is one entry per line, the
 * order of the entries is arbitrary, and the last entry for a keyword
 * is the one that counts. A file name is the rest of its line and may
 * contain spaces. An unknown keyword is an error.
 *
 * The following entry is mandatory.
 *
 * PROBLEM_FILE = <string>
 * Specifies the name of the problem file.
 *
 * Entries that control the search:
 *
 * HEATMAP_FILE = <string>
 * Specifies the name of the heatmap file, a matrix with one score per
 * arc. The candidate lists are built from it (see ReadHeatmap.c).
 *
 * HEATMAP_CANDIDATES = <integer>
 * The number of arcs in the out-list of each node.
 * Default: 8 if a heatmap is given
 *
 * HEATMAP_CANDIDATES_ONLY = { 0 | 1 }
 * With 1 the out-lists are taken from the heatmap and no ascent is
 * made. With 0 the out-lists are computed as in LKH, by the ascent and
 * the alpha-values, with MAX_CANDIDATES arcs per node.
 * Default: 1 if a heatmap is given
 *
 * HEATMAP_SYMMETRIC = { YES | NO | 1 | 0 }
 * Specifies whether every arc of an out-list taken from the heatmap is
 * also entered, reversed, in the out-list of its head.
 * Default: NO
 *
 * INITIAL_TOUR_FILE = <string>
 * Specifies the name of a file with a tour (TOUR_SECTION, as in a
 * TOUR_FILE). The first trial starts from this tour.
 *
 * JV_CANDIDATE_FILE = <string>
 * Specifies the name of a candidate file written by LKH-3 for the same
 * instance. Both candidate lists are then taken from it, and neither a
 * heatmap nor the ascent is used for them (see ReadLKH3Candidates).
 *
 * PI_FILE = <string>
 * Specifies the name of a file with two potentials per node. They are
 * added to the arc costs that the search works with (see ReadProblem).
 *
 * KICK_TYPE = <integer>
 * Specifies how a trial after the first one starts. With the value 0
 * a new tour is built from the candidate lists, with a preference for
 * arcs of the best tour (rebuild restart). With a value k >= 4 the best
 * tour is perturbed by a random k-swap kick, an extension of the
 * double-bridge move (kick restart); k is limited to DIMENSION/2. If
 * that leaves k < 4, that is, with fewer than 8 nodes, no kick is made,
 * and every trial after the first starts from the best tour as it is.
 * Default: 0
 *
 * MAX_TRIALS = <integer>
 * The maximum number of trials.
 * Default: 8 * DIMENSION
 *
 * PRECISION = <integer>
 * The factor by which arc costs are multiplied internally:
 *    d[i][j] = PRECISION*c[i][j] + pi[i] + pi[j],
 * where d[i][j], c[i][j], pi[i] and pi[j] are all integral. The product
 * PRECISION*c[i][j] must fit in an int; ReadProblem rejects a problem
 * file with a larger cost.
 * Default: 100
 *
 * RUNS = <integer>
 * The total number of runs. ReadProblem accepts only the value 1.
 * Default: 1
 *
 * SEED = <integer>
 * Specifies the initial seed for random number generation. If zero, the
 * seed is derived from the system clock.
 * Default: 1
 *
 * TIME_LIMIT = <real>
 * Specifies a time limit in seconds, counted from the start of the
 * program. It is tested before each trial after the first one.
 * Default: no limit
 *
 * TOUR_FILE = <string>
 * Specifies the name of a file where the best tour is to be written.
 * The character $ in the name has a special meaning. All occurrences
 * are replaced by the result <P>_<cost> (see PENALTY_MULTIPLIER), which
 * in this core is the cost twice, for example 375_375 (by <cost> alone
 * if P is 0).
 *
 * TRACE_LEVEL = <integer>
 * Specifies the level of detail of the output given during the solution
 * process. The value 0 signifies a minimum amount of output. The higher
 * the value is the more information is given.
 * Default: 0
 *
 * COMMENT <string>
 * A comment.
 *
 * # <string>
 * A comment.
 *
 * EOF
 * Terminates the input data. The entry is optional.
 *
 * Entries inherited from LKH. The first five act only when the ascent
 * is made, that is, when the out-lists are not taken from a heatmap
 * or from a candidate file:
 *
 * ASCENT_CANDIDATES = <integer>
 * The number of candidate edges to be associated with each node during
 * the ascent.
 * Default: 50
 *
 * EXCESS = <real>
 * The maximum alpha-value allowed for any candidate edge is set to
 * EXCESS times the absolute value of the lower bound of a solution
 * tour (determined by the ascent).
 * Default: 1.0/DIMENSION
 *
 * INITIAL_PERIOD = <integer>
 * The length of the first period in the ascent.
 * Default: DIMENSION/2 (but at least 100)
 *
 * MAX_CANDIDATES = <integer> [ SYMMETRIC ]
 * The maximum number of candidate edges to be associated with each node.
 * The integer may be followed by the keyword SYMMETRIC, signifying
 * that the candidate set is to be complemented such that every candidate
 * edge is associated with both its two end nodes.
 * Default: 6
 *
 * SUBGRADIENT = { YES | NO }
 * Specifies whether the Pi-values should be determined by subgradient
 * optimization.
 * Default: YES
 *
 * DEPOT = <integer>
 * Specifies the node at which the tour in the TOUR_FILE starts. The
 * search does not treat this node differently from the others.
 * Default: 1
 *
 * HASHING = { YES | NO }
 * Specifies whether hashing is used to recognize tours that have been
 * searched before.
 * Default: YES
 *
 * PENALTY_MULTIPLIER = <integer>
 * The result of the run is reported as <P>_<cost>, where
 * P = PENALTY_MULTIPLIER * penalty + cost. The problems of this core
 * have no side constraints, so the penalty is 0 and P equals the cost.
 * Default: 1500
 *
 * CTSP_TRANSFORM = { YES | NO }, MERGING = { YES | NO },
 * MOVE_TYPE = <integer>, PENALTY = { YES | NO }, TIME_WINDOWS = NO
 * Accepted, without effect on the search. A parameter file with
 * TIME_WINDOWS = YES is passed to the other search core (see
 * ../dispatch.h).
 *
 * List of abbreviations
 * ---------------------
 *
 * A string value may be abbreviated to the first few letters of the string,
 * if that abbreviation is unambiguous.
 *
 *     Value        Abbreviation
 *     NO                N
 *     SYMMETRIC         S
 *     YES               Y
 */

#include "LKH.h"

/* Set to 1 by the entries RUNS, HEATMAP_CANDIDATES and
 * HEATMAP_CANDIDATES_ONLY. A parameter that the file leaves out gets
 * its default at the end of ReadParameters. */
static int RunsGiven, HeatmapCandidatesGiven, HeatmapCandidatesOnlyGiven;

static char Delimiters[] = "= \n\t\r\f\v\xef\xbb\xbf";
static char *GetFileName(void);
static char *ReadYesOrNo(int *V);

/* Heatmap parameters */
char *HeatmapFileName = 0;
int HeatmapCandidates = 0;
int HeatmapSymmetric = 0;
int HeatmapCandidatesOnly = 0;
/* Name of the LKH-3 candidate file (JV_CANDIDATE_FILE), or 0 */
char *LKH3CandidateFileName = 0;

void ReadParameters()
{
    char *Line, *Keyword, *Token;
    unsigned int i;

    ProblemFileName = TourFileName = 0;
    AscentCandidates = 50;
    CandidateSetSymmetric = 0;
    Excess = -1;
    HashingUsed = 1;
    InitialPeriod = -1;
    KickType = 0;
    MaxCandidates = 6;
    MaxTrials = -1;
    MergingUsed = 1;
    MTSPDepot = 1;
    PenaltyMultiplier = 1500;
    PenaltyUsed = 1;
    Precision = 100;
    Seed = 1;
    Subgradient = 1;
    TimeLimit = DBL_MAX;
    TraceLevel = 0;

    /* Heatmap parameters */
    HeatmapFileName = 0;
    PiFileName = 0;
    HeatmapSymmetric = 0;
    HeatmapCandidatesOnly = 0;
    LKH3CandidateFileName = 0;
    RunsGiven = HeatmapCandidatesGiven = HeatmapCandidatesOnlyGiven = 0;

    /* The program is started with the name of the parameter file (see
       ../nls.c). */
    if (!(ParameterFile = fopen(ParameterFileName, "r")))
        eprintf("Cannot open PARAMETER_FILE: \"%s\"", ParameterFileName);
    while ((Line = ReadLine(ParameterFile))) {
        if (!(Keyword = strtok(Line, Delimiters)))
            continue;
        if (Keyword[0] == '#')
            continue;
        for (i = 0; i < strlen(Keyword); i++)
            Keyword[i] = (char) toupper(Keyword[i]);
        if (!strcmp(Keyword, "ASCENT_CANDIDATES")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &AscentCandidates))
                eprintf("ASCENT_CANDIDATES: integer expected");
            if (AscentCandidates < 2)
                eprintf("ASCENT_CANDIDATES: >= 2 expected");
        } else if (!strcmp(Keyword, "COMMENT")) {
            continue;
        } else if (!strcmp(Keyword, "CTSP_TRANSFORM")) {
            if (!ReadYesOrNo(&CTSPTransform))
                eprintf("CTSP_TRANSFORM: YES or NO expected");
        } else if (!strcmp(Keyword, "DEPOT")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &MTSPDepot))
                eprintf("DEPOT: integer expected");
            if (MTSPDepot <= 0)
                eprintf("DEPOT: positive integer expected");
        } else if (!strcmp(Keyword, "EOF")) {
            break;
        } else if (!strcmp(Keyword, "EXCESS")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%lf", &Excess))
                eprintf("EXCESS: real expected");
            if (Excess < 0)
                eprintf("EXCESS: non-negative real expected");
        } else if (!strcmp(Keyword, "HASHING")) {
            if (!ReadYesOrNo(&HashingUsed))
                eprintf("HASHING: YES or NO expected");
        } else if (!strcmp(Keyword, "INITIAL_PERIOD")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &InitialPeriod))
                eprintf("INITIAL_PERIOD: integer expected");
            if (InitialPeriod < 0)
                eprintf("INITIAL_PERIOD: non-negative integer expected");
        } else if (!strcmp(Keyword, "KICK_TYPE")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &KickType))
                eprintf("KICK_TYPE: integer expected");
            if (KickType != 0 && KickType < 4)
                eprintf("KICK_TYPE: integer >= 4 expected");
        } else if (!strcmp(Keyword, "MAX_CANDIDATES")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &MaxCandidates))
                eprintf("MAX_CANDIDATES: integer expected");
            if (MaxCandidates < 0)
                eprintf("MAX_CANDIDATES: non-negative integer expected");
            if ((Token = strtok(0, Delimiters))) {
                for (i = 0; i < strlen(Token); i++)
                    Token[i] = (char) toupper(Token[i]);
                if (!strncmp(Token, "SYMMETRIC", strlen(Token)))
                    CandidateSetSymmetric = 1;
                else
                    eprintf
                        ("(MAX_CANDIDATES) Illegal SYMMETRIC specification");
            }
        } else if (!strcmp(Keyword, "MAX_TRIALS")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &MaxTrials))
                eprintf("MAX_TRIALS: integer expected");
            if (MaxTrials < 0)
                eprintf("MAX_TRIALS: non-negative integer expected");
        } else if (!strcmp(Keyword, "MERGING")) {
            if (!ReadYesOrNo(&MergingUsed))
                eprintf("MERGING: YES or NO expected");
        } else if (!strcmp(Keyword, "MOVE_TYPE")) {
            /* The entry of LKH is accepted; this core has one move
               type. */
            int MoveType;
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &MoveType))
                eprintf("MOVE_TYPE: integer expected");
        } else if (!strcmp(Keyword, "PENALTY")) {
            if (!ReadYesOrNo(&PenaltyUsed))
                eprintf("PENALTY: YES or NO expected");
        } else if (!strcmp(Keyword, "PENALTY_MULTIPLIER")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &PenaltyMultiplier))
                eprintf("PENALTY_MULTIPLIER: integer expected");
        } else if (!strcmp(Keyword, "PRECISION")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &Precision))
                eprintf("PRECISION: integer expected");
        } else if (!strcmp(Keyword, "PROBLEM_FILE")) {
            if (!(ProblemFileName = GetFileName()))
                eprintf("PROBLEM_FILE: string expected");
        } else if (!strcmp(Keyword, "RUNS")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &Runs))
                eprintf("RUNS: integer expected");
            if (Runs <= 0)
                eprintf("RUNS: positive integer expected");
            RunsGiven = 1;
        } else if (!strcmp(Keyword, "SEED")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%u", &Seed))
                eprintf("SEED: integer expected");
        } else if (!strcmp(Keyword, "SUBGRADIENT")) {
            if (!ReadYesOrNo(&Subgradient))
                eprintf("SUBGRADIENT: YES or NO expected");
        } else if (!strcmp(Keyword, "TIME_LIMIT")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%lf", &TimeLimit))
                eprintf("TIME_LIMIT: real expected");
            if (TimeLimit < 0)
                eprintf("TIME_LIMIT: >= 0 expected");
        } else if (!strcmp(Keyword, "TIME_WINDOWS")) {
            /* With YES the problem is solved by the other search core
               (see ../dispatch.h), so the value read here is NO. */
            int TimeWindows;
            if (!ReadYesOrNo(&TimeWindows))
                eprintf("TIME_WINDOWS: YES or NO expected");
        } else if (!strcmp(Keyword, "INITIAL_TOUR_FILE")) {
            if (!(InitialTourFileName = GetFileName()))
                eprintf("INITIAL_TOUR_FILE: string expected");
        } else if (!strcmp(Keyword, "TOUR_FILE")) {
            if (!(TourFileName = GetFileName()))
                eprintf("TOUR_FILE: string expected");
        } else if (!strcmp(Keyword, "TRACE_LEVEL")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &TraceLevel))
                eprintf("TRACE_LEVEL: integer expected");
        } else if (!strcmp(Keyword, "HEATMAP_FILE")) {
            char *Tmp = GetFileName();
            if (!Tmp)
                eprintf("HEATMAP_FILE: string expected");
            if (HeatmapFileName)
                free(HeatmapFileName);
            HeatmapFileName = Tmp;
        } else if (!strcmp(Keyword, "PI_FILE")) {
            char *Tmp = GetFileName();
            if (!Tmp)
                eprintf("PI_FILE: string expected");
            if (PiFileName)
                free(PiFileName);
            PiFileName = Tmp;
        } else if (!strcmp(Keyword, "JV_CANDIDATE_FILE")) {
            char *Tmp = GetFileName();
            if (!Tmp)
                eprintf("JV_CANDIDATE_FILE: string expected");
            if (LKH3CandidateFileName)
                free(LKH3CandidateFileName);
            LKH3CandidateFileName = Tmp;
        } else if (!strcmp(Keyword, "HEATMAP_CANDIDATES")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &HeatmapCandidates))
                eprintf("HEATMAP_CANDIDATES: integer expected");
            if (HeatmapCandidates < 1)
                eprintf("HEATMAP_CANDIDATES must be >= 1");
            HeatmapCandidatesGiven = 1;
        } else if (!strcmp(Keyword, "HEATMAP_SYMMETRIC")) {
            /* YES or NO (may be abbreviated), or 1 or 0 */
            char *Tmp = strtok(0, Delimiters);
            if (!Tmp)
                eprintf("HEATMAP_SYMMETRIC: YES/NO or 0/1 expected");
            {
                unsigned int k;
                for (k = 0; k < strlen(Tmp); k++)
                    Tmp[k] = (char) toupper(Tmp[k]);
            }
            if (!strncmp(Tmp, "YES", strlen(Tmp)))
                HeatmapSymmetric = 1;
            else if (!strncmp(Tmp, "NO", strlen(Tmp)))
                HeatmapSymmetric = 0;
            else if (!sscanf(Tmp, "%d", &HeatmapSymmetric) ||
                    (HeatmapSymmetric != 0 && HeatmapSymmetric != 1))
                eprintf("HEATMAP_SYMMETRIC: YES/NO or 0/1 expected");
        } else if (!strcmp(Keyword, "HEATMAP_CANDIDATES_ONLY")) {
            if (!(Token = strtok(0, Delimiters)) ||
                !sscanf(Token, "%d", &HeatmapCandidatesOnly))
                eprintf("HEATMAP_CANDIDATES_ONLY: integer expected (0 or 1)");
            if (HeatmapCandidatesOnly != 0 && HeatmapCandidatesOnly != 1)
                eprintf("HEATMAP_CANDIDATES_ONLY must be 0 or 1");
            HeatmapCandidatesOnlyGiven = 1;
        } else
            eprintf("Unknown keyword: %s", Keyword);
        if ((Token = strtok(0, Delimiters)) && Token[0] != '#')
            eprintf("Junk at end of line: %s", Token);
    }
    if (!ProblemFileName)
        eprintf("Problem file name is missing");
    /* Defaults of the parameters that the file has left out */
    if (!RunsGiven)
        Runs = 1;
    if (HeatmapFileName && !HeatmapCandidatesOnlyGiven)
        HeatmapCandidatesOnly = 1;
    if (HeatmapFileName && !HeatmapCandidatesGiven)
        HeatmapCandidates = 8;
    fclose(ParameterFile);
    free(LastLine);
    LastLine = 0;
}

/* Return a copy of the file name in the rest of the line that is being
 * tokenized: the text up to the next tab or the end of the line, without
 * a '=' in front of it and without white space at either end. Returns 0
 * if the name is empty. */
static char *GetFileName(void)
{
    char *Rest = strtok(0, "\n\t\r\f"), *t;

    if (!Rest)
        return 0;
    while (isspace(*Rest))
        Rest++;
    if (*Rest == '=')
        Rest++;
    while (isspace(*Rest))
        Rest++;
    for (t = Rest + strlen(Rest) - 1; isspace(*t); t--)
        *t = '\0';
    if (!strlen(Rest))
        return 0;
    t = (char *) malloc(strlen(Rest) + 1);
    strcpy(t, Rest);
    return t;
}

/* Read the next token of the current line as YES or NO (or an
 * abbreviation) and store 1 or 0 in *V. Returns 0 if the token is
 * missing or is neither. */
static char *ReadYesOrNo(int *V)
{
    char *Token = strtok(0, Delimiters);

    if (Token) {
        unsigned int i;
        for (i = 0; i < strlen(Token); i++)
            Token[i] = (char) toupper(Token[i]);
        if (!strncmp(Token, "YES", strlen(Token)))
            *V = 1;
        else if (!strncmp(Token, "NO", strlen(Token)))
            *V = 0;
        else
            Token = 0;
    }
    return Token;
}

/*
 * dispatch.h -- choice of the search core for a parameter file.
 *
 * UseConstrainedCore reads the parameter file to find the problem file
 * and scans the problem file for its TYPE and for constraint keywords.
 * The ATSP core is chosen only when the type is ATSP or TSP, no
 * constraint keyword occurs anywhere in the problem file and the
 * parameter file does not set TIME_WINDOWS = YES. The test is lexical:
 * a keyword counts even when its value switches nothing on (for example
 * "VEHICLES : 1").
 *
 * The scanners tokenize lines as ReadParameters and ReadProblem do, so
 * both sides agree on which problem file is meant and on what counts as
 * a keyword line. They never report an error: a file that cannot be
 * read is routed to the constrained core, whose own readers then print
 * the message.
 */

#ifndef NLS_DISPATCH_H
#define NLS_DISPATCH_H

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Capacity of the buffer that receives the PROBLEM_FILE name. */
#define PROBLEM_FILE_NAME_MAX 4096

/* Token delimiters of ReadParameters and of ReadProblem; both lists
 * include the three bytes of a UTF-8 byte order mark. */
static const char ParDelimiters[] = "= \n\t\r\f\v\xef\xbb\xbf";
static const char ProbDelimiters[] = " :=\n\t\r\f\v\xef\xbb\xbf";

/* Problem file keywords that select the constrained core. Its reader
 * rejects FIXED_EDGES_SECTION and the GTSP and zone entries with a
 * message; the ATSP core would only call them unknown keywords. */
static const char *ConstraintKeywords[] = {
    "TIME_WINDOW_SECTION", "PICKUP_AND_DELIVERY_SECTION",
    "CAPACITY", "DEMAND_SECTION", "VEHICLES", "SALESMEN",
    "DEPOT_SECTION", "SERVICE_TIME", "SERVICE_TIME_SECTION",
    "FIXED_EDGES_SECTION", "GTSP_SETS", "GTSP_SET_SECTION",
    "SUPER_GTSP_SETS", "SUPER_GTSP_SET_SECTION",
    "SUPER_SUPER_GTSP_SETS", "SUPER_SUPER_GTSP_SET_SECTION",
    "ZONE_NEIGHBOR_SECTION", "ZONE_PATH_SECTION", "ZONE_PRECEDENCE_SECTION",
    "SUPER_ZONE_NEIGHBOR_SECTION", "SUPER_ZONE_PATH_SECTION",
    "SUPER_ZONE_PRECEDENCE_SECTION", "SUPER_SUPER_ZONE_NEIGHBOR_SECTION",
    "SUPER_SUPER_ZONE_PATH_SECTION", "SUPER_SUPER_ZONE_PRECEDENCE_SECTION"
};

/* Convert S to upper case in place. */
static void Uppercase(char *S)
{
    for (; *S; S++)
        *S = (char) toupper((unsigned char) *S);
}

/* Read one complete line of F into the growing buffer *Line (capacity
 * *Cap), with the line ends ReadLine accepts: CR, LF or CR LF. Reading
 * whole lines of any length keeps the tail of a long matrix or comment
 * line from being taken for a keyword line. getc, not fgetc: the C
 * library may implement it as a macro on the buffer of the stream,
 * which matters for a problem file of several megabytes. Returns 1 for
 * a line, 0 at end of file, -1 on an I/O or allocation failure. */
static int DispatchReadLine(FILE *F, char **Line, size_t *Cap)
{
    size_t Len = 0;
    int Ch;
    while ((Ch = getc(F)) != EOF) {
        if (Ch == '\r' || Ch == '\n') {
            if (Ch == '\r') {
                Ch = getc(F);
                if (Ch != '\n' && Ch != EOF)
                    ungetc(Ch, F);
            }
            break;
        }
        if (Len + 1 >= *Cap) {
            size_t NewCap = *Cap ? *Cap * 2 : 256;
            char *NewLine = (char *) realloc(*Line, NewCap);
            if (!NewLine)
                return -1;
            *Line = NewLine;
            *Cap = NewCap;
        }
        (*Line)[Len++] = (char) Ch;
    }
    if (ferror(F))
        return -1;
    if (Ch == EOF && Len == 0)
        return 0;
    if (!*Line) {
        *Line = (char *) malloc(*Cap = 256);
        if (!*Line)
            return -1;
    }
    (*Line)[Len] = '\0';
    return 1;
}

/* Extract a file name from the rest of a parameter line as GetFileName
 * in ReadParameters.c does: skip white space, one optional '=' and more
 * white space, then trim trailing white space. Spaces inside the name
 * are kept. Returns 0 if nothing is left. */
static char *TrimFileName(char *Rest)
{
    char *End;
    if (!Rest)
        return 0;
    while (isspace((unsigned char) *Rest))
        Rest++;
    if (*Rest == '=')
        Rest++;
    while (isspace((unsigned char) *Rest))
        Rest++;
    End = Rest + strlen(Rest);
    while (End > Rest && isspace((unsigned char) End[-1]))
        *--End = '\0';
    return *Rest ? Rest : 0;
}

/* Scan the parameter file Path. Copies the name given by the last
 * PROBLEM_FILE entry before EOF to Out (capacity OutCap) and sets
 * *TimeWindows to 1 if the last TIME_WINDOWS entry is YES. Returns 1 if
 * the file was read and names a problem file, 0 otherwise. */
static int ProblemFileOfParameters(const char *Path, char *Out, size_t OutCap,
                                   int *TimeWindows)
{
    FILE *F = fopen(Path, "r");
    char *Line = 0, *Keyword, *Name, *Value;
    size_t Cap = 0;
    int Found = 0, Status = 0;
    *TimeWindows = 0;
    if (!F)
        return 0;
    while ((Status = DispatchReadLine(F, &Line, &Cap)) > 0) {
        Keyword = strtok(Line, ParDelimiters);
        if (!Keyword || Keyword[0] == '#')
            continue;
        Uppercase(Keyword);
        if (!strcmp(Keyword, "EOF"))
            break;
        if (!strcmp(Keyword, "PROBLEM_FILE")) {
            Name = TrimFileName(strtok(0, "\n\t\r\f"));
            if (!Name || strlen(Name) >= OutCap) {
                Found = 0;
                break;
            }
            strcpy(Out, Name);
            Found = 1;  /* a later PROBLEM_FILE entry overrides this one */
        } else if (!strcmp(Keyword, "TIME_WINDOWS")) {
            Value = strtok(0, ParDelimiters);
            if (Value) {
                Uppercase(Value);
                *TimeWindows = !strncmp(Value, "YES", strlen(Value));
            }
        }
    }
    free(Line);
    fclose(F);
    return Status >= 0 && Found;
}

/* Scan the whole problem file Path, up to its EOF keyword. Type
 * receives the upper-case value of the last TYPE entry (empty if there
 * is none) and KeywordList the comma-separated constraint keywords
 * found, each once. The file is read to its end because constraint
 * sections may follow the cost matrix. Returns 1 if the file was read,
 * 0 otherwise. */
static int ScanProblemFile(const char *Path, char *Type, size_t TypeCap,
                           char *KeywordList, size_t KeywordCap)
{
    FILE *F = fopen(Path, "r");
    char *Line = 0, *Token, *Value;
    size_t Cap = 0, i;
    int Status = 0;
    int Seen[sizeof ConstraintKeywords / sizeof ConstraintKeywords[0]] =
        { 0 };
    Type[0] = KeywordList[0] = '\0';
    if (!F)
        return 0;
    while ((Status = DispatchReadLine(F, &Line, &Cap)) > 0) {
        Token = strtok(Line, ProbDelimiters);
        if (!Token || !isalpha((unsigned char) Token[0]))
            continue;
        Uppercase(Token);
        if (!strcmp(Token, "EOF"))
            break;
        if (!strcmp(Token, "TYPE")) {
            Type[0] = '\0';
            Value = strtok(0, ProbDelimiters);
            if (Value && strlen(Value) < TypeCap) {
                Uppercase(Value);
                strcpy(Type, Value);
            }
            continue;
        }
        for (i = 0;
             i < sizeof ConstraintKeywords / sizeof ConstraintKeywords[0];
             i++) {
            if (Seen[i] || strcmp(Token, ConstraintKeywords[i]))
                continue;
            Seen[i] = 1;
            if (strlen(KeywordList) + strlen(ConstraintKeywords[i]) + 2 <
                KeywordCap) {
                if (KeywordList[0])
                    strcat(KeywordList, ",");
                strcat(KeywordList, ConstraintKeywords[i]);
            }
        }
    }
    free(Line);
    fclose(F);
    return Status >= 0;
}

/* Returns 1 if the problem named in ParFile must be solved by the
 * constrained core, 0 if the ATSP core applies. Writes one line to
 * stderr that reports the type, the constraint keywords found and the
 * core chosen. */
static int UseConstrainedCore(const char *ParFile)
{
    char ProblemFile[PROBLEM_FILE_NAME_MAX], Type[64], KeywordList[1024];
    int TimeWindows, Constrained;
    if (!ProblemFileOfParameters(ParFile, ProblemFile, sizeof ProblemFile,
                                 &TimeWindows)) {
        fprintf(stderr, "NLS: no readable PROBLEM_FILE in \"%s\" -- "
                "using the constrained core\n", ParFile);
        return 1;
    }
    if (!ScanProblemFile(ProblemFile, Type, sizeof Type,
                         KeywordList, sizeof KeywordList)) {
        fprintf(stderr, "NLS: cannot read PROBLEM_FILE \"%s\" -- "
                "using the constrained core\n", ProblemFile);
        return 1;
    }
    Constrained = (strcmp(Type, "ATSP") && strcmp(Type, "TSP")) ||
        KeywordList[0] != '\0' || TimeWindows;
    fprintf(stderr, "NLS: TYPE=%s constraints=[%s%s%s] -> %s core\n",
            Type[0] ? Type : "(missing)", KeywordList,
            TimeWindows && KeywordList[0] ? "," : "",
            TimeWindows ? "TIME_WINDOWS parameter" : "",
            Constrained ? "constrained" : "atsp");
    return Constrained;
}

#endif

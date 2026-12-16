/*
 * ReadHeatmap.c -- the heatmap: one score per arc.
 *
 * The heatmap file holds Dimension rows of Dimension real numbers,
 * separated by white space. The number in row i, column j is the score
 * of arc i->j; a higher score marks an arc that is more likely to be in
 * a good tour. Rows and columns follow the node numbering of the search
 * (1..Dimension), which includes the depot copies of a multi-vehicle
 * problem. Scores are used only to rank arcs when the candidate lists
 * are built (GenerateHeatmapCandidates, BuildInCandidates); the search
 * itself never reads them.
 */

#include "LKH.h"
#include "ReadHeatmap.h"
#include "FastRead.h"

#include <stdio.h>
#include <stdlib.h>

/* The scores, row-major with 1-based indices: the score of arc i->j is
 * H[i * (HDim + 1) + j]. Row 0 and column 0 are unused. */
static double *H = 0;
static int HDim = 0;    /* Dimension at the time the heatmap was read */

/*
 * ReadHeatmap reads the file named by HeatmapFileName into H. It must
 * be called after ReadProblem, which sets Dimension. Any error (file
 * cannot be opened or read, fewer than Dimension * Dimension numbers, a
 * score off the diagonal that is not a number) ends the program. The
 * diagonal is not used. Numbers after the first Dimension * Dimension
 * are ignored.
 */
void ReadHeatmap(void)
{
    int i, j, Status;
    char *Text;
    const char *P;
    FILE *F;
    double *x;

    if (!HeatmapFileName)
        eprintf("HEATMAP_FILE is not specified");

    if (Dimension <= 0)
        eprintf("ReadHeatmap: DIMENSION is not set (call after ReadProblem)");
    if (TraceLevel >= 1)
        printff("Reading HEATMAP_FILE: \"%s\" ... ", HeatmapFileName);

    /* A heatmap read earlier is replaced. */
    if (H) {
        free(H);
        H = 0;
        HDim = 0;
    }

    HDim = Dimension;
    H = (double *) malloc((size_t)(HDim + 1) * (HDim + 1) * sizeof(double));
    if (!H)
        eprintf("ReadHeatmap: out of memory");

    /* The whole file is read into memory; NextNumber converts each
       number to the value that fscanf(F, "%lf", ...) gives. */
    if (!(F = fopen(HeatmapFileName, "r")))
        eprintf("Cannot open HEATMAP_FILE: \"%s\"", HeatmapFileName);
    Text = ReadWholeFile(F);
    fclose(F);
    if (!Text)
        eprintf("HEATMAP_FILE: read error or out of memory");
    P = Text;

    /* Row i holds the scores of the arcs that leave node i. */
    for (i = 1; i <= HDim; i++) {
        for (j = 1; j <= HDim; j++) {
            x = &H[(size_t)i * (HDim + 1) + j];
            if ((Status = NextNumber(&P, x)) < 0)
                eprintf("ReadHeatmap: out of memory");
            if (Status == 0)
                eprintf("HEATMAP_FILE: number expected in row %d, column %d "
                        "(the heatmap needs %d rows of %d numbers)",
                        i, j, HDim, HDim);
            if (*x != *x && i != j)
                eprintf("HEATMAP_FILE: the score in row %d, column %d is "
                        "not a number", i, j);
        }
    }

    free(Text);
    if (TraceLevel >= 1)
        printff("done\n");
}

/*
 * HeatmapScore returns the score of arc fromId->toId (node numbers from
 * 1), or 0.0 if no heatmap is loaded or a number is out of range.
 */
double HeatmapScore(int fromId, int toId)
{
    if (!H || fromId < 1 || fromId > HDim || toId < 1 || toId > HDim)
        return 0.0;
    return H[(size_t)fromId * (HDim + 1) + toId];
}

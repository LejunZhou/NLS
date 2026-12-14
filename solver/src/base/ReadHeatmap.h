/*
 * ReadHeatmap.h -- interface of the heatmap and of the candidate lists
 * built from it.
 */

#ifndef READHEATMAP_H
#define READHEATMAP_H

/* Read the Dimension x Dimension score matrix from HEATMAP_FILE. Call
 * after ReadProblem. */
void ReadHeatmap(void);

/* Score of arc fromId->toId (node numbers from 1). Returns 0.0 if no
 * heatmap is loaded or a number is out of range. */
double HeatmapScore(int fromId, int toId);

/* Build the out-list of every node from the MaxCandidates best-scored
 * arcs that leave it. Defined once per core. */
void GenerateHeatmapCandidates(int MaxCandidates, int Symmetric);

#endif

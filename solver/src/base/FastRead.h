#ifndef _FASTREAD_H
#define _FASTREAD_H

/*
 * FastRead.h -- quick readers for the weight matrix and the heatmap
 * (FastRead.c).
 */

#include <stdio.h>

int ReadInt(FILE *F, int *v);
int NextNumber(const char **P, double *x);
char *ReadWholeFile(const char *Name);

#endif

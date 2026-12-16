/*
 * FastRead.c -- quick readers for the two large inputs: the weight matrix
 * of the problem file and the heatmap.
 *
 * At n = 1000 both inputs hold a million numbers, and one fscanf call
 * per number takes most of a second with some C libraries. The readers
 * here give the same numbers much faster: integers with getc, which the
 * C library may implement as a macro on the buffer of the stream, and
 * the heatmap from a copy of the whole file in memory.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include "FastRead.h"

/*
 * ReadInt reads the next integer from F as fscanf(F, "%d", v) does:
 * white space, an optional sign and decimal digits. It returns 1 and
 * sets *v if an integer follows, and 0 if not (end of file, or another
 * character, which is left in the stream; a sign before it is consumed,
 * as by fscanf). If the number does not fit in an int, it returns -1 and
 * sets *v to the number modulo 2^32, which is what fscanf of the
 * Microsoft C runtime (used by MinGW) stores. Unlike fscanint of LKH,
 * which the other sections of a problem file use, ReadInt detects such
 * numbers, so that a weight out of range is reported.
 */
int ReadInt(FILE *F, int *v)
{
    int c, Negative = 0, TooLarge = 0;
    long long Value;
    unsigned Wrap;

    while (isspace(c = getc(F)));
    if (c == '-' || c == '+') {
        Negative = c == '-';
        c = getc(F);
    }
    if (c < '0' || c > '9') {
        if (c != EOF)
            ungetc(c, F);
        return 0;
    }
    Value = Wrap = (unsigned) (c - '0');
    while ((c = getc(F)) >= '0' && c <= '9') {
        Wrap = 10 * Wrap + (unsigned) (c - '0');
        if (Value <= (long long) INT_MAX + 1)
            Value = 10 * Value + (c - '0');
        else
            TooLarge = 1;
    }
    if (c != EOF)
        ungetc(c, F);
    if (Negative) {
        Value = -Value;
        Wrap = 0u - Wrap;
    }
    if (TooLarge || Value > INT_MAX || Value < INT_MIN) {
        *v = (int) Wrap;
        return -1;
    }
    *v = (int) Value;
    return 1;
}

/* Powers of ten that are exact doubles. */
static const double Pow10[23] = {
    1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
    1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22
};

/* The quotient M / Pow10[k], rounded once to double. Both operands are
   exact doubles, so this is the correctly rounded value of the decimal
   number. On 32-bit x86 without SSE arithmetic the x87 unit computes in
   80-bit registers, where the quotient would be rounded twice (to 64 and
   then to 53 bits), which gives a different double in about one case in
   two thousand; there the precision control is set to 53 bits for the
   division. */
static double Quotient(unsigned long long M, int k)
{
#if defined(__GNUC__) && defined(__i386__) && !defined(__SSE2_MATH__)
    unsigned short Old, New;
    volatile double Num = (double) M, Den = Pow10[k], Q;
    __asm__ volatile ("fnstcw %0" : "=m" (Old) : : "memory");
    New = (unsigned short) ((Old & ~0x300) | 0x200);
    __asm__ volatile ("fldcw %0" : : "m" (New) : "memory");
    Q = Num / Den;
    __asm__ volatile ("fldcw %0" : : "m" (Old) : "memory");
    return Q;
#else
    return (double) M / Pow10[k];
#endif
}

/*
 * NextNumber converts the number that starts at *P (after white space)
 * as fscanf(F, "%lf", x) would, advances *P past it and returns 1; it
 * returns 0 if no number starts there. A number written as an optional
 * sign and at most 19 digits with an optional decimal point, at most 22
 * of them behind the point, whose digits form an integer of at most
 * 2^53, is converted by one division of two exact doubles (Quotient).
 * Every other form goes to strtod, on a copy of the token: strtod of the
 * Microsoft C runtime measures the length of its whole argument first,
 * which on the whole file would take quadratic time. A token of which
 * only a prefix is a number gives that number, and the next call starts
 * at the rest of the token, as with fscanf. For well-formed numbers the
 * values are those of fscanf; on malformed input the two can differ in
 * whether an error is reported (for example "1e 5", which fscanf reads
 * as two numbers). NextNumber returns -1 if it runs out of memory.
 */
int NextNumber(const char **P, double *x)
{
    const char *p = *P, *q, *Start;
    unsigned long long M = 0;
    int Digits = 0, Frac = 0, Negative = 0, Point = 0;

    while (isspace((unsigned char) *p))
        p++;
    if (!*p)
        return 0;
    Start = q = p;
    if (*q == '-' || *q == '+')
        Negative = *q++ == '-';
    for (;; q++) {
        if (*q >= '0' && *q <= '9') {
            if (++Digits > 19)
                break;
            M = 10 * M + (*q - '0');
            Frac += Point;
        } else if (*q == '.' && !Point)
            Point = 1;
        else
            break;
    }
    if (Digits > 0 && Digits <= 19 && Frac <= 22 &&
        M <= (1ULL << 53) && (!*q || isspace((unsigned char) *q))) {
        double Value = Quotient(M, Frac);
        *x = Negative ? -Value : Value;
        *P = q;
        return 1;
    }
    {
        char Small[64], *Token = Small, *End;
        size_t Len = 0;
        while (Start[Len] && !isspace((unsigned char) Start[Len]))
            Len++;
        if (Len >= sizeof Small && !(Token = (char *) malloc(Len + 1)))
            return -1;
        memcpy(Token, Start, Len);
        Token[Len] = '\0';
        *x = strtod(Token, &End);
        Len = (size_t) (End - Token);
        if (Token != Small)
            free(Token);
        if (Len == 0)
            return 0;
        *P = Start + Len;
        return 1;
    }
}

/*
 * ReadWholeFile returns the rest of the stream F, ended by a zero byte,
 * or 0 on a read error or when memory runs out; the caller opens and
 * closes F. The size of a file in bytes bounds what a read in text mode
 * returns, so the buffer is allocated once; it grows only if the size
 * cannot be determined.
 */
char *ReadWholeFile(FILE *F)
{
    char *Buf, *NewBuf;
    size_t Len = 0, Cap = (size_t) 1 << 20, Got;
    long Start = ftell(F), End;

    if (Start >= 0 && fseek(F, 0, SEEK_END) == 0) {
        End = ftell(F);
        if (fseek(F, Start, SEEK_SET) != 0)
            return 0;
        if (End >= Start)
            Cap = (size_t) (End - Start) + 1;
    }
    if (!(Buf = (char *) malloc(Cap + 1)))
        return 0;
    while ((Got = fread(Buf + Len, 1, Cap - Len, F)) > 0) {
        Len += Got;
        if (Len == Cap) {
            if (Cap > ((size_t) -1) / 2 - 1 ||
                !(NewBuf = (char *) realloc(Buf, 2 * Cap + 1))) {
                free(Buf);
                return 0;
            }
            Buf = NewBuf;
            Cap *= 2;
        }
    }
    if (ferror(F)) {
        free(Buf);
        return 0;
    }
    Buf[Len] = '\0';
    return Buf;
}

/* SPDX-License-Identifier: MPL-2.0
 * LONG ORBIT: ashtonwallen, 2027 */
/* The written music on its own (app/dsp/score.h): every line held against the chord under it, the voicings' spacing,
 * the tunes' shape, the patterns' lengths.  score_test [print] */
#include <stdio.h>
#include <string.h>
#include "score.h"
static int fails;
#define BAD(...) (printf("FAIL "), printf(__VA_ARGS__), printf("\n"), fails++)
static const char *const PN[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
static unsigned pcs(const chd_t *c, int n)
{
    unsigned m = 1u << c->bass;
    int i;
    for (i = 0; i < n; i++)
        m |= 1u << (c->v[i] % 12);
    return m;
}
static int clash(unsigned m, int p) { p %= 12; return !(m >> p & 1u) && (m >> ((p + 11) % 12) & 1u); }
static void chords(int s, const char *w, const chd_t *c, int n, int far)
{
    int i, j, k;
    for (i = 0; i < n; i++) {
        unsigned m = pcs(&c[i], 4);
        for (j = 0; j < 4; j++)
            for (k = 0; k < j; k++) {
                int d = c[i].v[j] - c[i].v[k];
                d = d < 0 ? -d : d;
                if (d == 1 || d == 13)
                    BAD("suite %d %s %d: %d and %d rub", s, w, i, c[i].v[k], c[i].v[j]);
                if (d == 0)
                    BAD("suite %d %s %d: the same note twice", s, w, i);
            }
        if (!far)
            for (j = 1; j < 4; j++)
                if (c[i].v[j] < c[i].v[j - 1])
                    BAD("suite %d %s %d: not low to high", s, w, i);
        if (!(m >> c[i].root & 1u) && !far)
            printf("  note: suite %d %s %d has no root in it\n", s, w, i);
        for (j = 0; j < 4; j++)
            if (c[i].v[j] < 2 || c[i].v[j] > 24)
                BAD("suite %d %s %d: voice %d", s, w, i, c[i].v[j]);
        if (i && !far) {                         /* voice leading: how far the four move, all told */
            int mv = 0;
            for (j = 0; j < 4; j++) {
                int d = c[i].v[j] - c[i - 1].v[j];
                mv += d < 0 ? -d : d;
            }
            if (mv > 15)
                BAD("suite %d %s %d: the voices move %d", s, w, i, mv);
        }
    }
}
static int line(int s, const char *w, const nt_t *t, const chd_t *c, int n8, int max, int print)
{
    int i, end = 0, top = -99, tops = 0, lo = 99, last = -1;
    if (print)
        printf("  %s:", w);
    for (i = 0; i < max && t[i].len; i++) {
        const chd_t *ch = &c[t[i].at / 16];
        unsigned m = pcs(ch, 4);
        if (print) {
            if (t[i].at / 16 != last)
                printf(" |%s%s", PN[ch->root], ch->bass != ch->root ? "/" : "");
            last = t[i].at / 16;
            printf(" %s%d", PN[t[i].p % 12], t[i].p / 12 + 3);
        }
        if (t[i].at < end)
            BAD("suite %d %s: note %d starts before the last ends", s, w, i);
        end = t[i].at + t[i].len;
        if (clash(m, t[i].p))
            BAD("suite %d %s: %d at %d clashes", s, w, t[i].p, t[i].at);
        if ((end - 1) / 16 != t[i].at / 16 && clash(pcs(&c[(end - 1) / 16], 4), t[i].p))
            BAD("suite %d %s: %d at %d hangs over into a clash", s, w, t[i].p, t[i].at);
        if (t[i].len >= 7 && !(m >> (t[i].p % 12) & 1u))
            printf("  note: suite %d %s: long %s at %d is a colour over %s\n", s, w, PN[t[i].p % 12], t[i].at, PN[ch->root]);
        if (t[i].p > top)
            top = t[i].p, tops = 1;
        else if (t[i].p == top)
            tops++;
        lo = t[i].p < lo ? t[i].p : lo;
        if (i && (t[i].p - t[i - 1].p > 9 || t[i - 1].p - t[i].p > 9))
            BAD("suite %d %s: a leap of %d at %d", s, w, t[i].p - t[i - 1].p, t[i].at);
    }
    if (print)
        printf("   (%d notes, %d..%d, the top %d times)\n", i, lo, top, tops);
    if (i == max)
        BAD("suite %d %s has no end", s, w);
    if (end > n8)
        BAD("suite %d %s runs over: %d", s, w, end);
    return top;
}
int main(int argc, char **argv)
{
    int s, i, k, l, print = argc > 1 && !strcmp(argv[1], "print");
    for (s = 0; s < NSUITE; s++) {
        const suite_t *u = &SUITES[s];
        int any[4] = {0};
        if (print)
            printf("suite %d\n", s);
        chords(s, "far", u->far, 4, 1);
        chords(s, "mid", u->mid, 4, 0);
        chords(s, "near", u->near, 8, 0);
        line(s, "line", u->line, u->mid, 64, 16, print);
        line(s, "theme", u->theme, u->near, 128, NT_MAX, print);
        for (i = 0; i < 8; i++) {
            unsigned m = pcs(&u->near[i], 4);
            if (clash(m, u->ctr[i]))
                BAD("suite %d second line %d clashes", s, i);
            for (k = 0; k < 4; k++) {
                int d = u->ctr[i] - u->near[i].v[k];
                if (d == 1 || d == -1 || d == 13 || d == -13)
                    BAD("suite %d second line %d rubs", s, i);
            }
        }
        for (i = 0; i < 4; i++) {                /* each far chord has a beginning that sits on it */
            for (k = 0; k < 4; k++) {
                unsigned m = pcs(&u->far[i], 4);
                if (!clash(m, u->cell[k][0]) && !clash(m, u->cell[k][1]) && !clash(m, u->cell[k][2]))
                    any[i]++;
            }
            if (any[i] < 2)
                BAD("suite %d far %d: %d cells fit", s, i, any[i]);
        }
    }
    for (i = 0; i < NARP; i++)
        for (l = 0; l < 4; l++)
            for (k = 0; k < 2; k++)
                if (strlen(ARPS[i][l][k]) != 32)
                    BAD("pattern %d %d %d is %d long", i, l, k, (int)strlen(ARPS[i][l][k]));
    printf(fails ? "score_test: %d FAILED\n" : "score_test: all passed\n", fails);
    return fails != 0;
}

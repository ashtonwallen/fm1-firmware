/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * HIGHLIFE VERANDA: ashtonwallen, 2026 */
/* The instrument on the host: the written music (every bar full, the tunes against their chords), the titles, the
 * presets' recipes; and the render: every preset makes sound, nothing is NaN, the peaks stay under -1 dBFS over long
 * runs, pieces move on, a skip works, resting is silent, the keys play along, repeat holds, each mix part off silences
 * just that part, the order does not repeat. The playing is read against its chords, and the parts against each other.
 *   highlife_test                       the checks
 *   highlife_test dump PRESET SEED BARS [FIRST]   what a piece plays, every part on one grid, bar by bar
 *   highlife_test lines PRESET SEED SECTIONS      one piece's sections (of IABGKHE), a line a bar
 *   highlife_test demos DIR             the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   highlife_test wav PRESET SEED SEC FILE [START]  a clip of one piece. SOLO=g|b|p|h in the environment: one part
 *   highlife_test voice WHAT GUITAR NOTE VEL SEC FILE   one sound alone (en_dbg_play)
 *   highlife_test tunes | theory | levels | bench */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "highlife.h"

static int fails;
#define CHECK(c, ...)                                                                                              \
    do {                                                                                                           \
        if (!(c)) {                                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                            \
            printf(__VA_ARGS__);                                                                                   \
            printf("\n");                                                                                          \
            fails++;                                                                                               \
        }                                                                                                          \
    } while (0)

static void style(int i)
{
    int16_t p[P_NPARAMS];
    int k;
    en_style_recipe(i, p);
    en_style(i);
    for (k = 0; k < P_NSTYLE; k++)
        en_set(k, p[k]);
}

typedef struct {
    double peak, sum2;
    uint32_t n, nan, maxv;
} stats_t;

static FILE *wav;
static uint32_t wav_n;
static uint32_t lev_n, lev_hot;                  /* blocks rendered; those the leveller turned down by over 2 dB */
static void wav_open(const char *path)
{
    static const uint8_t H[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0,
                                  1, 0, 2, 0, 0x44, 0xAC, 0, 0, 0x10, 0xB1, 2, 0, 4, 0, 16, 0,
                                  'd', 'a', 't', 'a', 0, 0, 0, 0};
    wav = fopen(path, "wb");
    if (wav)
        fwrite(H, 1, 44, wav);
    wav_n = 0;
}
static void wav_close(void)
{
    uint32_t d = wav_n * 4u, r = d + 36u;
    if (!wav)
        return;
    fseek(wav, 4, SEEK_SET);
    fwrite(&r, 4, 1, wav);
    fseek(wav, 40, SEEK_SET);
    fwrite(&d, 4, 1, wav);
    fclose(wav);
    wav = 0;
}

static int master = 4096;                        /* the output level */
static double wav_g = 1.0;                       /* the clips' fades */
static double wav_dg;
static void run(double sec, stats_t *s)
{
    static int32_t buf[512];
    uint32_t b, nb = (uint32_t)(sec * 44100.0 / 256.0), j;
    for (b = 0; b < nb; b++) {
        en_render(buf, 256, (uint32_t)master);
        lev_n++, lev_hot += en_dbg_level() > 0.78f;
        if (en_voices > s->maxv)
            s->maxv = en_voices;
        for (j = 0; j < 512; j++) {
            double v = (double)buf[j] / 8388608.0;
            if (v != v)
                s->nan++;
            if (fabs(v) > s->peak)
                s->peak = fabs(v);
            s->sum2 += v * v;
            s->n++;
            if (wav) {
                int16_t x = (int16_t)lrint(v * wav_g * 32767.0);
                fwrite(&x, 2, 1, wav);
                if (j & 1)
                    wav_g += wav_dg, wav_g = wav_g > 1.0 ? 1.0 : wav_g < 0.0 ? 0.0 : wav_g;
            }
        }
        if (wav)
            wav_n += 256u;
    }
}
static double db(double x) { return 20.0 * log10(x + 1e-12); }
static double rms(const stats_t *s) { return db(sqrt(s->sum2 / (s->n ? s->n : 1))); }

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

/* ---- the ear: a bar's notes kept, then printed on one grid, and read against the chord and each other */
typedef struct { int tick, lane, note, dur, x; float vel; } nt_t;
static nt_t nt[512];
static int nnt, cur_bar = -1, printing, first_bar, secn, sib;
static struct { int tick, root, type; uint16_t pcs, sc; } chs[8];
static int nchs;
static long n_all[L_N], n_out[L_N], n_ct[L_N], n_clash, n_bars, n_cross;
static int lo_n[L_N], hi_n[L_N];
static const char *const LANE[L_N] = {"bell", "pick", "bass", "lead", "drum", "mute", "horn", "organ", "shak", "keys"};
static const char *const DRN[] = {"cl", "bo", "H", "L", "O", "o", "s", "m", "st", "K", "x", "h", "ho", "sn"};
static void nname(int n, char *b) { sprintf(b, "%s%u", EN_NOTE_NAME[(unsigned)n % 12u], (unsigned)(n & 127) / 12u - 1u); }
static int pitched(int l) { return l == L_PICK || l == L_BASS || l == L_LEAD || l == L_MUTE || l == L_HORN || l == L_ORGAN; }
static const char *only;                         /* "lines": these sections, one line a bar: the tune, the horns, the bass */
static void line_bar(void)
{
    static const int SHOW[4] = {L_LEAD, L_HORN, L_BASS, L_ORGAN};
    char cn[16];
    int i, j, k, st = en_six ? 4 : 3;
    printf("%c%d", secn, sib + 1);
    for (i = 0; i < nchs; i++) {
        en_chord_name(chs[i].root, chs[i].type, cn);
        printf("%s%s", i ? "-" : " ", cn);
    }
    for (k = 0; k < (getenv("NOBASS") ? 2 : 3); k++) {
        int last = -1, any = 0;
        for (i = 0; i < nnt; i++)
            any |= nt[i].lane == SHOW[k];
        if (!any)
            continue;
        printf("  %s", k == 0 ? "gtr" : k == 1 ? "HORN" : "bass");
        for (j = 0; j < 48; j++)
            for (i = 0; i < nnt; i++)
                if (nt[i].lane == SHOW[k] && nt[i].tick == j) {
                    nname(nt[i].note, cn);
                    if (last == j)
                        printf("/%s", cn);
                    else
                        printf(" %d:%s", j / st, cn);
                    last = j;
                }
    }
    printf("\n");
}
static void end_bar(void)
{
    int i, j, l, st = en_six ? 4 : 3, ns = 48 / st;
    char cn[16];
    if (cur_bar < 0)
        return;
    n_bars++;
    for (i = 0; i < nnt; i++) {
        int c = 0;
        if (!pitched(nt[i].lane))
            continue;
        for (j = 1; j < nchs; j++)
            if (nt[i].tick >= chs[j].tick)
                c = j;
        l = nt[i].lane;
        if (l == L_PICK)                         /* (the picking stops what the next harmony does not hold) */
            for (j = 1; j < nchs; j++)
                if (nt[i].tick < chs[j].tick && nt[i].tick + nt[i].dur > chs[j].tick && !(chs[j].pcs >> (nt[i].note % 12) & 1u))
                    nt[i].dur = chs[j].tick - nt[i].tick;
        n_all[l]++;
        lo_n[l] = !lo_n[l] || nt[i].note < lo_n[l] ? nt[i].note : lo_n[l];
        hi_n[l] = nt[i].note > hi_n[l] ? nt[i].note : hi_n[l];
        n_out[l] += !(chs[c].sc >> (nt[i].note % 12) & 1u);
        n_ct[l] += chs[c].pcs >> (nt[i].note % 12) & 1u;
        for (j = 0; j < i; j++) {                /* two long notes a semitone (or a minor ninth) apart */
            int a = nt[i].tick > nt[j].tick ? nt[i].tick : nt[j].tick, d = abs(nt[i].note - nt[j].note);
            int e1 = nt[i].tick + nt[i].dur, e2 = nt[j].tick + nt[j].dur, e = e1 < e2 ? e1 : e2;
            if (pitched(nt[j].lane) && (d == 1 || d == 13) && e - a >= 9) {
                n_clash++;
                if (printing && cur_bar >= first_bar) {
                    char a1[16], b1[16];
                    nname(nt[i].note, a1), nname(nt[j].note, b1);
                    printf("   ! %s %s against %s %s at %d\n", LANE[l], a1, LANE[nt[j].lane], b1, a);
                }
            }
        }
    }
    if (only && strchr(only, secn))
        line_bar();
    if (printing && cur_bar >= first_bar) {
        printf("bar %d  %c%d ", cur_bar, secn, sib + 1);
        for (i = 0; i < nchs; i++) {
            en_chord_name(chs[i].root, chs[i].type, cn);
            printf(" %s", cn);
        }
        printf("\n");
        for (l = 0; l < L_N; l++) {
            char cell[16][40];
            int any = 0;
            memset(cell, 0, sizeof cell);
            for (i = 0; i < nnt; i++)
                if (nt[i].lane == l) {
                    char b[16];
                    int k = nt[i].tick / st;
                    any = 1;
                    if (pitched(l))
                        nname(nt[i].note, b);
                    else
                        sprintf(b, "%s", DRN[nt[i].note]);
                    if (strlen(cell[k]) + strlen(b) < 30) {
                        if (cell[k][0])
                            strcat(cell[k], l == L_LEAD || l == L_HORN || l == L_PICK ? "/" : "+");
                        if (l == L_MUTE && cell[k][0])
                            cell[k][strlen(cell[k]) - 1] = 0;
                        else
                            strcat(cell[k], b);
                    }
                }
            if (!any)
                continue;
            printf("  %-5s|", LANE[l]);
            for (i = 0; i < ns; i++)
                printf("%-*s%s", l == L_ORGAN ? 11 : 8, cell[i][0] ? cell[i] : ".", i % (ns / 4) == ns / 4 - 1 ? "|" : "");
            printf("\n");
        }
    }
    nnt = 0;
}
static void dbg_chord(int bar, int tick, int root, int type, uint16_t pcs, uint16_t scale, int section, int ib)
{
    if (bar != cur_bar) {
        end_bar();
        cur_bar = bar;
        nchs = 0;
    }
    secn = section, sib = ib;
    if (nchs < 8)
        chs[nchs].tick = tick, chs[nchs].root = root, chs[nchs].type = type, chs[nchs].pcs = pcs, chs[nchs++].sc = scale;
}
static void dbg_note(int bar, int tick, int lane, int note, float vel, int dur, int x)
{
    (void)bar;
    if (nnt < 512)
        nt[nnt].tick = tick, nt[nnt].lane = lane, nt[nnt].note = note, nt[nnt].vel = vel, nt[nnt].dur = dur, nt[nnt++].x = x;
}
static void start(int st, uint32_t seed)
{
    en_init();
    style(st);
    en_play(1);
    en_track(0, seed);
}
static int dump(int st, uint32_t seed, int bars, int first)
{
    stats_t s = {0};
    int b0 = (int)en_bar_no;
    en_dbg_note = dbg_note, en_dbg_chord = dbg_chord;
    printing = 1, first_bar = first;
    start(st, seed);
    run(0.1, &s);
    printf("%s, seed %u: \"%s\" in %s, %d beats a minute, %u s\n", en_style_name(st), seed, en_tune_title(en_tune),
           EN_NOTE_NAME[en_key], en_bpm, en_track_len_ms / 1000u);
    while ((int)en_bar_no - b0 < bars && en_tracks_played <= 1 + (uint32_t)(st >= 0))
        run(0.1, &s);
    return 0;
}

static void tunes(void)
{
    int t, p, i, n;
    for (t = 0; t < en_ntunes(); t++)
        for (p = 0; p < 2; p++) {
            int on, du, se, lo = 99, hi = -99;
            uint16_t pcs;
            n = en_tune_note(t, p, 0, &on, &du, &se, &pcs);
            printf("%-20s %c %3d notes:", en_tune_title(t), 'A' + p, n);
            for (i = 0; i < n; i++) {
                en_tune_note(t, p, i, &on, &du, &se, &pcs);
                lo = se < lo ? se : lo, hi = se > hi ? se : hi;
                if (du >= 12 && !(pcs >> ((se + 24) % 12) & 1u))   /* a quarter or more, outside its chord */
                    printf(" [bar %d tick %d: %s]", on / 48 + 1, on % 48, EN_NOTE_NAME[(se + 24) % 12]);
            }
            printf("  range %d..%d\n", lo, hi);
        }
}
static void theory(void)
{
    stats_t s = {0};
    int i, k, l;
    en_dbg_note = dbg_note, en_dbg_chord = dbg_chord;
    for (i = 0; i < EN_NSTYLES; i++)
        for (k = 0; k < 3; k++) {
            start(i, 100u + (uint32_t)k * 77u);
            run(150.0, &s);
            end_bar();
            cur_bar = -1;
        }
    for (l = 0; l < L_N; l++)
        if (n_all[l]) {
            char a[16], b[16];
            nname(lo_n[l], a), nname(hi_n[l], b);
            printf("%-6s %6ld notes, %.1f%% on the chord, %ld outside the key, %s to %s\n", LANE[l], n_all[l],
                   100.0 * (double)n_ct[l] / (double)n_all[l], n_out[l], a, b);
        }
    printf("%ld bars, %ld long semitone clashes\n", n_bars, n_clash);
    (void)n_cross;
}

static void style_file(int i, char *name)        /* a file name: spaces to dashes */
{
    const char *s = en_style_name(i);
    for (; *s; s++)
        *name++ = (char)(*s == ' ' ? '-' : *s);
    *name = 0;
}
/* a clip: sec seconds, faded in and out over f */
static void clip(double sec, double f, stats_t *s)
{
    wav_g = 0.0, wav_dg = 1.0 / (0.03 * 44100.0);
    run(sec - f, s);
    wav_dg = -1.0 / (f * 44100.0);
    run(f, s);
}
static int demos(const char *dir)
{
    char path[512], nm[64];
    stats_t s = {0};
    int i;
    static const struct { int st; uint32_t seed; double at, sec; } LIST[] = {
        {0, 11, 0.0, 46.0}, {1, 5, 20.0, 34.0}, {3, 9, 22.0, 32.0}, {13, 4, 55.0, 36.0}, {12, 6, 36.0, 33.0}};
    sprintf(path, "%s/00-listen.wav", dir);
    wav_open(path);
    if (!wav)
        return 1;
    for (i = 0; i < (int)(sizeof LIST / sizeof LIST[0]); i++) {
        FILE *w = wav;
        wav = 0;
        start(LIST[i].st, LIST[i].seed);
        run(LIST[i].at, &s);
        wav = w;
        clip(LIST[i].sec, 1.5, &s);
    }
    wav_close();
    for (i = 0; i < EN_NSTYLES; i++) {
        style_file(i, nm);
        sprintf(path, "%s/%02d-%s.wav", dir, i + 1, nm);
        start(i, 21u + (uint32_t)i);
        run(28.0, &s);
        wav_open(path);
        if (!wav)
            return 1;
        clip(20.0, 1.0, &s);
        wav_close();
    }
    return 0;
}
static void solo(void)
{
    const char *e = getenv("SOLO");
    if (!e)
        return;
    if (strchr(e, '-'))                          /* (the guitars without the tune and answers) */
        en_set(P_LEAD, 0);
    en_set(P_GTR, strchr(e, 'g') ? 30 : 0);
    en_set(P_BASS, strchr(e, 'b') ? 30 : 0);
    en_set(P_PERC, strchr(e, 'p') ? 30 : 0);
    en_set(P_BAND, strchr(e, 'h') ? 30 : 0);
}
static void levels(void)
{
    int i, k;
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t s = {0};
        double part[4];
        for (k = 0; k < 3; k++) {
            start(i, 7u + (uint32_t)k * 13u);
            run(60.0, &s);
        }
        printf("%4.1f%% of the time the leveller holds it down  ", 100.0 * lev_hot / lev_n), lev_n = lev_hot = 0;
        for (k = 0; k < 4; k++) {
            stats_t t = {0}, w = {0};
            int j;
            start(i, 20u);
            for (j = 0; j < 4; j++)
                en_set(P_GTR + j, j == k ? 30 : 0);
            en_set(P_ROOM, 0), en_set(P_ECHO, 0);
            run(28.0, &w);
            run(30.0, &t);
            part[k] = rms(&t);
        }
        printf("%-16s rms %6.1f dB  peak %6.2f dBFS  voices %2u   guitars %6.1f bass %6.1f perc %6.1f band %6.1f\n",
               en_style_name(i), rms(&s), db(s.peak), s.maxv, part[0], part[1], part[2], part[3]);
    }
}
static double cost(int st, double skip)          /* the quickest of six ten-second stretches, % of real time */
{
    stats_t s = {0};
    double best = 1e9;
    int i;
    start(st, 3u);
    run(skip, &s);
    for (i = 0; i < 6; i++) {
        double t = now();
        run(10.0, &s);
        t = now() - t;
        best = t < best ? t : best;
    }
    return best * 10.0;
}
static void bench(void)
{
    int i;
    for (i = 0; i < EN_NSTYLES; i++)
        printf("%-16s %.3f%% of real time\n", en_style_name(i), cost(i, 40.0));
}

int main(int argc, char **argv)
{
    int i, k;
    if (argc > 4 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), (uint32_t)atoi(argv[3]), atoi(argv[4]), argc > 5 ? atoi(argv[5]) : 0);
    if (argc > 4 && !strcmp(argv[1], "lines")) {
        stats_t s = {0};
        en_dbg_note = dbg_note, en_dbg_chord = dbg_chord;
        only = argv[4];
        start(atoi(argv[2]), (uint32_t)atoi(argv[3]));
        run(0.2, &s);
        printf("## %s %s: %s in %s %d, %us\n", en_style_name(atoi(argv[2])), argv[3], en_tune_title(en_tune), EN_NOTE_NAME[en_key],
               en_bpm, en_track_len_ms / 1000u);
        for (k = (int)en_tracks_played; (int)en_tracks_played == k && en_phase != PH_GAP;)
            run(0.1, &s);
        end_bar();
        return 0;
    }
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 5 && !strcmp(argv[1], "wav")) {
        stats_t s = {0};
        start(atoi(argv[2]), (uint32_t)atoi(argv[3]));
        solo();
        if (argc > 6)
            run(atof(argv[6]), &s);
        wav_open(argv[5]);
        memset(&s, 0, sizeof s);
        run(atof(argv[4]), &s);
        wav_close();
        printf("%s: rms %.1f dB, peak %.2f dBFS\n", argv[5], rms(&s), db(s.peak));
        return 0;
    }
    if (argc > 7 && !strcmp(argv[1], "voice")) {
        stats_t s = {0};
        en_init();
        en_play(0);
        en_set(P_ROOM, 0), en_set(P_ECHO, 0);
        run(0.1, &s);
        wav_open(argv[7]);
        en_dbg_play(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), (float)atof(argv[5]), (float)atof(argv[6]));
        run(atof(argv[6]) + 0.6, &s);
        wav_close();
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "tunes"))
        return tunes(), 0;
    if (argc > 1 && !strcmp(argv[1], "theory"))
        return theory(), 0;
    if (argc > 1 && !strcmp(argv[1], "levels"))
        return levels(), 0;
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench(), 0;

    k = en_check_tunes();                        /* the written music */
    CHECK(k == 0, "%d badly written lines", k);
    for (i = 0; i < en_ntunes(); i++) {
        CHECK(strlen(en_tune_title(i)) <= 22, "title too long: %s", en_tune_title(i));
        for (k = 0; k < i; k++)
            CHECK(strcmp(en_tune_title(i), en_tune_title(k)), "title twice: %s", en_tune_title(i));
    }
    for (i = 0; i < EN_NSTYLES; i++) {           /* the recipes: in range */
        int16_t p[P_NPARAMS];
        CHECK(strlen(en_style_name(i)) <= 16, "name too long: %s", en_style_name(i));
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "%s: %s %d", en_style_name(i),
                  en_param_info(k)->name, p[k]);
    }
    {                                            /* every preset: sound, no NaN, a safe peak, levels alike */
        double lo = 99.0, hi = -99.0;
        for (i = 0; i < EN_NSTYLES; i++) {
            stats_t s = {0};
            start(i, 1u);
            run(100.0, &s);
            CHECK(!s.nan, "%s: NaN", en_style_name(i));
            CHECK(s.peak < 0.891, "%s: peak %.2f dBFS", en_style_name(i), db(s.peak));
            CHECK(rms(&s) > -32.0, "%s: quiet, %.1f dB", en_style_name(i), rms(&s));
            lo = rms(&s) < lo ? rms(&s) : lo, hi = rms(&s) > hi ? rms(&s) : hi;
        }
        printf("levels: %.1f to %.1f dB\n", lo, hi);
        CHECK(hi - lo < 4.0, "the presets are %.1f dB apart", hi - lo);
    }
    {                                            /* the output turned up full: still clean */
        stats_t s = {0};
        start(13, 2u);
        for (k = P_GTR; k <= P_BAND; k++)
            en_set(k, 36);
        run(90.0, &s);
        CHECK(s.peak < 1.0 && !s.nan, "every part up: peak %.2f", db(s.peak));
    }
    {                                            /* pieces end and move on; a skip is quick; repeat holds */
        stats_t s = {0}, q = {0};
        uint32_t n0, t0;
        start(0, 5u);
        en_set(P_LENGTH, 0);
        en_track(0, 5u);
        run(0.2, &s);
        t0 = en_tracks_played;
        run((double)en_track_len_ms / 1000.0 + 8.0, &s);
        CHECK(en_tracks_played == t0 + 1, "the next piece: %u begun", en_tracks_played - t0);
        CHECK(en_track_no == 2, "piece %u", en_track_no);
        en_skip();
        run(4.0, &s);
        CHECK(en_track_no == 3, "a skip: piece %u", en_track_no);
        en_repeat(1);
        run((double)en_track_len_ms / 1000.0 + 60.0, &s);
        CHECK(en_track_no == 3, "repeat: piece %u", en_track_no);
        en_repeat(0);
        en_play(0);                              /* resting: silent, and the keys still play */
        run(6.0, &s);
        run(2.0, &q);
        CHECK(q.peak < 0.002, "resting: %.1f dB", db(q.peak));
        n0 = en_notes_played;
        memset(&q, 0, sizeof q);
        en_note(64, 100);
        run(0.5, &q);
        CHECK(en_notes_played == n0 + 1 && q.peak > 0.02, "a key: %.1f dB", db(q.peak));
        en_note(64, 0);
        run(3.0, &s);
        memset(&q, 0, sizeof q);
        run(1.0, &q);
        CHECK(q.peak < 0.002, "a key let go: %.1f dB", db(q.peak));
        en_play(1);
        memset(&q, 0, sizeof q);
        run(8.0, &q);
        CHECK(q.peak > 0.05, "playing again");
    }
    for (k = 0; k < 4; k++) {                    /* a mix part off: gone, its sends too, and the others still there */
        stats_t s = {0}, t = {0};
        int j;
        start(2, 8u);
        en_set(P_GTR + k, 0);
        run(40.0, &s);
        for (j = 0; j < 4; j++)
            CHECK(j == k ? en_part_peak[j] < 1e-4f : en_part_peak[j] > 1e-5f, "part %d off: part %d at %.5f", k, j,
                  (double)en_part_peak[j]);
        start(2, 8u);
        for (j = 0; j < 4; j++)
            en_set(P_GTR + j, 0);
        run(2.0, &s);
        run(20.0, &t);
        CHECK(t.peak < 1e-4, "all off: %.1f dB", db(t.peak));
    }
    {                                            /* eight power-ons of each preset: no two alike */
        for (i = 0; i < EN_NSTYLES; i++) {
            uint32_t h[8];
            int j;
            for (k = 0; k < 8; k++) {
                stats_t s = {0};
                start(i, en_track_rand(0x4E464C54u, (uint32_t)k + 1u));
                run(0.5, &s);
                h[k] = en_track_seed;
                for (j = 0; j < k; j++)
                    CHECK(h[j] != h[k], "%s: power-ons %d and %d alike", en_style_name(i), j, k);
            }
        }
    }
    {                                            /* a preset's tunes: none twice before all have been heard */
        int seen[32] = {0};
        stats_t s = {0};
        start(0, 77u);
        for (k = 0; k < 5; k++) {
            run(1.0, &s);
            CHECK(!seen[en_tune], "a tune came round early: %s", en_tune_title(en_tune));
            seen[en_tune] = 1;
            en_skip();
            run(3.0, &s);
        }
    }
    printf(fails ? "%d FAILED\n" : "highlife: all checks passed\n", fails);
    return fails ? 1 : 0;
}

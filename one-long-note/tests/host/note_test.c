/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * ONE LONG NOTE: ashtonwallen, 2026 */
/* The instrument on the host: the written material (every harmonic belongs to its colour, nothing held together closer
 * than a whole tone), and the render: every preset sounds and moves, the note never stops, nothing is NaN, peaks under
 * -1 dBFS over long runs, levels near each other, openings differ, the turn keeps its shared overtone, resting is silent,
 * the keys play, holding holds, each mix part alone sounds and all off is silent.
 *   note_test                        the checks (four presets at a time)
 *   note_test dump PRESET SEED [MIN] what it plays, a scene a line: harmonics and lengths, and the turns
 *   note_test openings PRESET        the first scene of eight power-ons
 *   note_test parts PRESET           each part's level alone, settled
 *   note_test solo PRESET PART SECS FILE [SEED]   one part (ground overtones shimmer room all) into a WAV
 *   note_test turn PRESET FILE       a minute round a turn asked for
 *   note_test demos DIR [PART]       NN-<preset>.wav (20 s, from a tune) and 00-listen.wav
 *   note_test bench                  the cost, quickest of several stretches (thread CPU) */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>
#include "longnote.h"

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
static void mix_all(int v)
{
    int k;
    for (k = P_GROUND; k <= P_ROOM; k++)
        en_set(k, v);
}
typedef struct {
    double peak, sum2;
    uint32_t n, nan, maxv;
} stats_t;

static FILE *wav;
static uint32_t wav_n;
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
static int master = 4096;
static void run(double sec, stats_t *s)
{
    static int32_t buf[512];
    uint32_t b, nb = (uint32_t)(sec * 44100.0 / 256.0), j;
    for (b = 0; b < nb; b++) {
        en_render(buf, 256, (uint32_t)master);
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
                int16_t x = (int16_t)(buf[j] >> 8);
                fwrite(&x, 2, 1, wav);
            }
        }
        if (wav)
            wav_n += 256u;
    }
}
static double db(double x) { return 20.0 * log10(x + 1e-12); }
static double rms_db(const stats_t *s) { return db(sqrt(s->sum2 / (s->n ? s->n : 1))); }
static double cpu_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static void start(int st, uint32_t seed, int visit, int len)
{
    en_dbg_note = 0;
    en_dbg_scene = 0;
    en_dbg_turn = 0;
    en_init();
    style(st);
    en_set(P_LENGTH, len);
    en_start(seed, visit);
    en_play(1);
}

/* ---- the dump */
static int d_quiet;
static void hname(float f, char *b)
{
    int n = en_note_of(f);
    sprintf(b, "%s%d", EN_NOTE_NAME[(n % 12 + 12) % 12], n / 12 - 1);
}
static void dbg_scene(char s, float t, const char *w)
{
    (void)w;
    if (!d_quiet)
        printf("\n%4d:%02d %c ", (int)t / 60, (int)t % 60, s);
}
static char d_last;
static float d_end;
static void dbg_note(char s, char k, int h, float t, float len, float v)
{
    (void)s, (void)v;
    if (d_quiet)
        return;
    if (k == 'm') {
        if (d_last == 'm' && t > d_end + 0.3f)
            printf(" |");
        printf(" %d:%.1f", h, (double)len);
        d_end = t + len;
    } else if (k == 's')
        printf(" *%d", h);
    else if (k == '2' || k == 'u')
        printf("%s%d", k == '2' ? "/" : "_", h);
    else
        printf(" %s%d", k == 'p' ? "&" : k == 'w' ? "=" : k == 't' ? "HOLD " : k == 'c' ? "." : "", h);
    d_last = k;
}
static void dbg_turn(float f0, float f1, int h, int h2)
{
    char a[8], b[8], c[8];
    hname(f0, a);
    hname(f1, b);
    hname(f0 * (float)h, c);
    printf("\n      ---- turn: %s -> %s by %s (its %d is the new one's %d; %.2f Hz, %.2f Hz)", a, b, c, h, h2,
           (double)f0 * h, (double)f1 * h2);
}
static int dump(int st, uint32_t seed, double min)
{
    stats_t a = {0};
    char n[8];
    start(st, seed, 0, 2);
    en_dbg_note = dbg_note;
    en_dbg_scene = dbg_scene;
    en_dbg_turn = dbg_turn;
    run(0.1, &a);
    hname(en_f0, n);
    printf("# %s, seed %u: on %s (%.1f Hz)", en_style_name(st), seed, n, (double)en_f0);
    run(min * 60.0, &a);
    printf("\n");
    return 0;
}
static int openings(int st)
{
    int i;
    for (i = 0; i < 8; i++) {
        stats_t a = {0};
        char n[8];
        start(st, 1000u + (uint32_t)i * 7u, 1, 2);
        en_dbg_note = dbg_note;
        en_dbg_scene = dbg_scene;
        en_dbg_turn = dbg_turn;
        run(0.1, &a);
        hname(en_f0, n);
        printf("\n# on %s:", n);
        run(16.0, &a);
    }
    printf("\n");
    return 0;
}
static int part_of(const char *w)
{
    return !strcmp(w, "ground") ? P_GROUND : !strcmp(w, "overtones") ? P_OVER : !strcmp(w, "shimmer") ? P_SHIM : -1;
}
static int solo(int st, const char *w, double sec, const char *path, uint32_t seed)
{
    stats_t a = {0};
    int k;
    start(st, seed, 1, 2);
    if (part_of(w) >= 0) {
        for (k = P_GROUND; k <= P_ROOM; k++)
            en_set(k, k == part_of(w) ? 0 : MIX_OFF);
    }
    run(4.0, &a);
    memset(&a, 0, sizeof a);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s %s rms %.1f peak %.1f\n", en_style_name(st), w, rms_db(&a), db(a.peak));
    return 0;
}
static int turn_wav(int st, const char *path)
{
    stats_t a = {0};
    start(st, 77u, 0, 2);
    run(20.0, &a);
    wav_open(path);
    run(6.0, &a);
    en_turn();
    run(54.0, &a);
    wav_close();
    return 0;
}
static int parts(int st)
{
    static const char *const N[5] = {"all", "ground", "overtones", "shimmer", "dry"};
    int k, j;
    for (k = 0; k < 5; k++) {
        stats_t a = {0};
        start(st, 77u, 0, 0);
        if (k >= 1 && k <= 3)
            for (j = P_GROUND; j < P_ROOM; j++)
                en_set(j, j == P_GROUND + k - 1 ? 0 : MIX_OFF);
        if (k == 4)
            en_set(P_ROOM, MIX_OFF);
        run(60.0, &a);
        memset(&a, 0, sizeof a);
        run(300.0, &a);
        printf("%-16s %-9s rms %.1f dB, peak %.1f dB\n", en_style_name(st), N[k], rms_db(&a), db(a.peak));
    }
    return 0;
}
static void fname(int i, char *name)
{
    const char *s = en_style_name(i);
    int j = 0, k;
    for (k = 0; s[k] && j < 63; k++)
        name[j++] = s[k] == ' ' ? '-' : s[k];
    name[j] = 0;
}
static int demos(const char *dir, const char *part)
{
    static int32_t buf[512];
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        /* the scene that says most about each: a tune for most, lights, pairs or a wide chord for the still ones */
        static const char WANT[EN_NSTYLES + 1] = "scSSpScSsswwS";
        stats_t c = {0};
        long guard = 0;
        start(i, 0x0E1007Eu + (uint32_t)i * 7919u, 0, 1);
        en_dbg_c = 0;
        while (en_dbg_c != WANT[i] && guard++ < 44100L / 256 * 3600)
            en_render(buf, 256, 4096);
        if (part && part_of(part) >= 0) {
            int k;
            for (k = P_GROUND; k <= P_ROOM; k++)
                en_set(k, k == part_of(part) ? 0 : MIX_OFF);
        }
        fname(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &c);
        wav_close();
        printf("%s (%c, rms %.1f dB, peak %.1f dB)\n", path, WANT[i], rms_db(&c), db(c.peak));
    }
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    start(0, 0x4F4C4E31u, 1, 2);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (rms %.1f dB, peak %.1f dB)\n", path, rms_db(&a), db(a.peak));
    return 0;
}
static int bench(void)
{
    static int32_t buf[512];
    double worst = 0.0;
    int i, wi = 0;
    for (i = 0; i < EN_NSTYLES; i++) {
        double best[30], top = 0.0, mean = 0.0;
        int r, b, seg;
        for (seg = 0; seg < 30; seg++)
            best[seg] = 1e9;
        for (r = 0; r < 3; r++) {                /* the same five minutes three times: each stretch at its quickest */
            start(i, 5u, 0, 0);
            for (seg = 0; seg < 30; seg++) {
                double t0 = cpu_now(), t;
                for (b = 0; b < 44100 * 10 / 256; b++)
                    en_render(buf, 256, 4096);
                t = (cpu_now() - t0) * 1e9 / (44100.0 * 10.0);
                best[seg] = t < best[seg] ? t : best[seg];
            }
        }
        for (seg = 0; seg < 30; seg++) {
            top = best[seg] > top ? best[seg] : top;
            mean += best[seg] / 30.0;
        }
        printf("  %-16s busiest 10 s: %.1f ns/frame, mean %.1f\n", en_style_name(i), top, mean);
        if (top > worst)
            worst = top, wi = i;
    }
    printf("busiest: %s %.1f ns/frame\n", en_style_name(wi), worst);
    return 0;
}

#include "note_checks.h"

int main(int argc, char **argv)
{
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), argc > 4 ? atof(argv[4]) : 32.0);
    if (argc > 2 && !strcmp(argv[1], "openings"))
        return openings(atoi(argv[2]));
    if (argc > 2 && !strcmp(argv[1], "parts"))
        return parts(atoi(argv[2]));
    if (argc > 3 && !strcmp(argv[1], "turn"))
        return turn_wav(atoi(argv[2]), argv[3]);
    if (argc > 5 && !strcmp(argv[1], "solo"))
        return solo(atoi(argv[2]), argv[3], atof(argv[4]), argv[5], argc > 6 ? (uint32_t)strtoul(argv[6], 0, 0) : 77u);
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2], argc > 3 ? argv[3] : 0);
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench();
    return checks();
}

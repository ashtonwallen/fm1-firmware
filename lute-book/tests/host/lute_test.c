/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LUTE BOOK: ashtonwallen, 2026 */
/* The instrument on the host: the pure parts (titles, the styles' recipes) and the render: every style makes sound,
 * nothing is NaN, the peaks stay under -1 dBFS over long runs, pieces move on, a skip works, resting is silent, the
 * keys play along, repeat holds, each mix part off silences just that part. A theory check reads every voice against
 * the others and the harmony: no consecutive fifths or octaves, no leaps off the chord, no voices crossing, every note
 * under a hand. Openings differ by seed. Then the render's cost, in ns a frame.
 *   lute_test                       the checks
 *   lute_test dump STYLE SEED BARS  what a piece plays, bar by bar: the harmony and the four voices, to read
 *   lute_test theory N              N pieces of every style read by the rules
 *   lute_test openings STYLE N      how many of N seeds open differently
 *   lute_test demos DIR             the demo clips: NN-<style>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   lute_test wav STYLE SEED SEC FILE [TREBLE INNER BASS ROOM]   a clip of one piece (the mix levels optional)
 *   lute_test note N FILE           one key struck
 *   lute_test levels                each style's level and spectrum over a minute
 *   lute_test bench                 the cost, as app/build/bench/run.sh compares it */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "lute.h"
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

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

static float *cap;                               /* a capture of the left channel (levels) */
static uint32_t cap_n, cap_max;
static int master = 4096;                        /* the output level */
static void run(double sec, stats_t *s)
{
    static int32_t buf[512];
    uint32_t b, nb = (uint32_t)(sec * 44100.0 / 256.0), j;
    for (b = 0; b < nb; b++) {
        en_render(buf, 256, master);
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
            if (cap && !(j & 1) && cap_n < cap_max)
                cap[cap_n++] = (float)v;
        }
        if (wav)
            wav_n += 256u;
    }
}
static double db(double x) { return 20.0 * log10(x + 1e-12); }

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

/* ---- the ear: every note of a strain by voice, read when the strain is over: consecutive fifths and octaves
 * between any two voices, notes off the chord that are not stepped to and from, voices crossing */
static const char *const VOICE = "SATB";
typedef struct {
    int t, d, p, co, fr;
    float vel;
} note_t;
static note_t vn[4][4096];
static int nvn[4];
static struct {
    int t, root, type;
    uint16_t scale;
} chd[2048];
static int nchd, tbar = 16, printing, pass0;
static uint8_t starts[512];                       /* bars a strain begins at */
static long n_notes, n_par, n_leap, n_cross, n_scale;
static void dbg_chord(int bar, int tick, int root, int type, uint16_t scale)
{
    if (nchd < 2048)
        chd[nchd].t = bar * tbar + tick, chd[nchd].root = root, chd[nchd].type = type, chd[nchd].scale = scale, nchd++;
}
static void dbg_note(int bar, int tick, int v, int note, int d, float vel, int co, int fr)
{
    note_t *n = &vn[v][nvn[v]];
    if (en_pass != pass0)
        pass0 = en_pass, starts[bar & 511] = 1;
    if (nvn[v] >= 4096)
        return;
    n->t = bar * tbar + tick, n->d = d, n->p = note, n->vel = vel, n->co = co, n->fr = fr;
    nvn[v]++;
}
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static int chord_at(int t)
{
    int i = nchd - 1;
    while (i > 0 && chd[i].t > t)
        i--;
    return i;
}
static int perfect(int a, int b) { return abs(a - b) % 12 == 0 || abs(a - b) % 12 == 7; }
static void read_piece(int pitch, int bars)
{
    static const uint16_t IV[] = {0x091, 0x089, 0x491, 0x489, 0x891, 0x291, 0x289, 0x249, 0x449, 0x0A1, 0x049};
    int v, w, i, j;
    for (v = 0; v < 4; v++)
        for (i = 0; i < nvn[v]; i++) {
            const note_t *n = &vn[v][i], *p = i ? n - 1 : 0, *q = i + 1 < nvn[v] ? n + 1 : 0;
            int c = chord_at(n->t), rel = (n->p + pitch + 24 - chd[c].root) % 12, in = IV[chd[c].type] >> rel & 1;
            n_notes++;
            if (!in && !(chd[c].scale >> ((n->p + pitch + 24) % 12) & 1) && !(p && p->p == n->p)) {
                n_scale++;
                if (printing)
                    printf("  ! bar %d.%d %c off the scale\n", n->t / tbar, n->t % tbar, VOICE[v]);
            }
            if (!in && p && q && n->t != chd[c].t && p->t + p->d == n->t && n->t + n->d == q->t &&
                (abs(q->p - n->p) > 2 || abs(p->p - n->p) > 2)) {
                n_leap++;
                if (printing)
                    printf("  ! bar %d.%d %c leaps off the chord\n", n->t / tbar, n->t % tbar, VOICE[v]);
            }
            for (w = v + 1; w < 4; w++)
                for (j = 0; j < nvn[w]; j++) {
                    const note_t *m = &vn[w][j], *m0 = j ? m - 1 : 0;
                    if (m->t > n->t)
                        break;
                    if (m->t <= n->t && n->t < m->t + m->d && m->p > n->p)
                        n_cross++;
                    if (m->t == n->t && p && m0 && !(n->t % tbar == 0 && starts[n->t / tbar & 511]) && p->t + p->d == n->t && m0->t + m0->d == n->t &&
                        p->p != n->p && m0->p != m->p && perfect(n->p, m->p) && perfect(p->p, m0->p) &&
                        abs(n->p - m->p) % 12 == abs(p->p - m0->p) % 12) {
                        n_par++;
                        if (printing)
                            printf("  ! bar %d.%d parallel %c%c\n", n->t / tbar, n->t % tbar, VOICE[v], VOICE[w]);
                    }
                }
        }
    if (!printing)
        return;
    for (i = 0; i < bars; i++) {
        printf("bar %3d |", i);
        for (j = 0; j < nchd; j++)
            if (chd[j].t / tbar == i) {
                char c[24];
                en_chord_name(chd[j].root, chd[j].type, -1, c);
                printf(" %s", c);
            }
        for (v = 0; v < 4; v++) {
            printf(" | %c:", VOICE[v]);
            for (j = 0; j < nvn[v]; j++)
                if (vn[v][j].t / tbar == i) {
                    char c[16];
                    nname(vn[v][j].p + pitch, c);
                    printf(" %s", c);
                    if (vn[v][j].d != 4)
                        printf("/%d", vn[v][j].d);
                    if (j == 0 || vn[v][j - 1].t + vn[v][j - 1].d != vn[v][j].t)
                        printf("@%d", vn[v][j].t % tbar);
                }
        }
        printf("\n");
    }
}
static void piece(int st, uint32_t seed, int len)
{
    static int32_t buf[512];
    uint32_t tp0;
    memset(nvn, 0, sizeof nvn);
    nchd = 0, pass0 = -1;
    memset(starts, 0, sizeof starts);
    en_init();
    style(st);
    en_set(P_LENGTH, len);
    en_dbg_note = 0, en_dbg_chord = 0;
    en_track(0, seed);
    en_play(1);
    en_render(buf, 256, 0);
    tbar = en_meter * 4;
    en_dbg_note = dbg_note, en_dbg_chord = dbg_chord;
    tp0 = en_tracks_played;
    en_dbg_fast = 1;
    while (en_tracks_played == tp0 && en_phase != PH_GAP)
        en_render(buf, 256, 0);
    en_dbg_note = 0, en_dbg_chord = 0, en_dbg_fast = 0;
}
static int dump(int st, uint32_t seed, int bars)
{
    char t[32];
    printing = 1;
    piece(st, seed, 1);
    en_title(en_track_seed, en_idiom, t);
    printf("# %s: '%s', %s in %s %s, %d/4, %d bpm, lute %d; form %s\n", en_style_name(st), t, en_idiom_name(en_idiom),
           EN_NOTE_NAME[en_key], en_minor ? "minor" : "major", en_meter, en_bpm, en_pitch, en_dbg_form());
    read_piece(en_pitch, bars);
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < nvn[i]; j++)
            if (vn[i][j].co < 0)
                printf("  ! bar %d.%d %c %d out of reach\n", vn[i][j].t / tbar, vn[i][j].t % tbar, VOICE[i], vn[i][j].p);
    printf("# %u s; %ld notes; parallels %ld, leaps off the chord %ld, crossings %ld, off the scale %ld, cut short %d, "
           "out of reach %d\n", (unsigned)(en_track_ms / 1000u), n_notes, n_par, n_leap, n_cross, n_scale, en_dbg_cut, en_dbg_drop);
    return 0;
}

/* the theory check: several pieces of every style read by the rules */
static void theory(int pieces)
{
    int st, seed;
    printing = 0;
    for (st = 0; st < EN_NSTYLES; st++) {
        n_notes = n_par = n_leap = n_cross = n_scale = 0;
        en_dbg_cut = en_dbg_drop = 0;
        for (seed = 0; seed < pieces; seed++) {
            piece(st, 0x77A0u + (uint32_t)seed * 7919u + (uint32_t)st, 1);
            read_piece(en_pitch, 0);
        }
        printf("  %-16s %6ld notes; parallels %ld, leaps off the chord %ld, crossings %ld, off the scale %ld; cut short "
               "%.1f%%, out of reach %d\n", en_style_name(st), n_notes, n_par, n_leap, n_cross, n_scale,
               100.0 * en_dbg_cut / (double)n_notes, en_dbg_drop);
        CHECK(n_par == 0, "%s: %ld consecutive fifths or octaves", en_style_name(st), n_par);
        CHECK(n_leap == 0, "%s: %ld leaps off the chord", en_style_name(st), n_leap);
        CHECK(n_cross == 0, "%s: %ld crossings", en_style_name(st), n_cross);
        CHECK(n_scale == 0, "%s: %ld notes off the scale", en_style_name(st), n_scale);
        CHECK(en_dbg_drop == 0, "%s: %d notes out of reach", en_style_name(st), en_dbg_drop);
        CHECK(en_dbg_cut * 100 < n_notes * 8, "%s: %d notes cut short", en_style_name(st), en_dbg_cut);
    }
}

/* the openings: from power-on with many seeds, the first twelve notes of the treble with their times */
static int openings(int st, int n)
{
    static uint32_t seen[256];
    static int32_t buf[512];
    int i, j, k, same = 0;
    for (i = 0; i < n && i < 256; i++) {
        uint32_t h = 2166136261u;
        memset(nvn, 0, sizeof nvn);
        nchd = 0;
        en_init();
        style(st);
        en_dbg_note = dbg_note;
        en_track(0, en_track_rand(0xA11CE5u, (uint32_t)i));
        en_play(1);
        en_dbg_fast = 1;
        for (j = 0; j < 172 * 16; j++)
            en_render(buf, 256, 0);
        en_dbg_note = 0, en_dbg_fast = 0;
        for (k = 0; k < 12 && k < nvn[0]; k++)
            h = (h ^ (uint32_t)(vn[0][k].t * 128 + vn[0][k].p + en_pitch)) * 16777619u;
        seen[i] = h;
        for (j = 0; j < i; j++)
            if (seen[j] == h) {
                same++;
                break;
            }
    }
    return n - same;
}

static void style_file(int i, char *name)       /* a file name: spaces to dashes, no punctuation */
{
    const char *sn = en_style_name(i);
    int j = 0, k;
    for (k = 0; sn[k] && j < 63; k++)
        if (sn[k] == ' ')
            name[j++] = '-';
        else if (sn[k] != 39 && sn[k] != ',')
            name[j++] = sn[k];
    name[j] = 0;
}

/* the demo clips: 20 s of every style, settled; and three minutes of the default style from power-on */
static int demos(const char *dir)
{
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t s = {0};
        en_init();
        style(i);
        en_track(0, 0xFE170000u + (uint32_t)i * 7919u);
        en_play(1);
        run(14.0, &a);                           /* past the opening */
        style_file(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &s);
        wav_close();
        printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(s.peak), db(sqrt(s.sum2 / s.n)));
    }
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    en_init();
    style(0);
    en_play(1);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (peak %.1f dB)\n", path, db(a.peak));
    return 0;
}

static int one_wav(int st, uint32_t seed, double sec, const char *path, int argc, char **argv)
{
    stats_t a = {0};
    int k;
    en_init();
    style(st);
    for (k = 0; k < 4 && k < argc; k++)
        en_set(P_MEL + k, atoi(argv[k]));
    en_track(0, seed);
    en_play(1);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s: peak %.1f dB rms %.1f dB\n", path, db(a.peak), db(sqrt(a.sum2 / a.n)));
    return 0;
}

/* levels and the spectrum: each style for a minute; the energy in bands (a DFT on a few frames), and how the level
 * and brightness move over ten-second windows */
static int levels(void)
{
    static const double BANDS[] = {40, 80, 160, 320, 640, 1280, 2560, 5120, 10240, 20000};
    int st;
    cap_max = 44100u * 60u;
    cap = malloc(sizeof(float) * cap_max);
    for (st = 0; st < EN_NSTYLES; st++) {
        stats_t a = {0};
        double e[9] = {0}, tot = 0;
        int f, b;
        en_init();
        style(st);
        en_track(0, 0x1234u + (uint32_t)st);
        en_play(1);
        run(5.0, &a);
        memset(&a, 0, sizeof a);
        cap_n = 0;
        run(60.0, &a);
        for (f = 0; f < 60; f++) {               /* a 4096-sample frame each second */
            const float *x = cap + (size_t)f * 44100u;
            int k;
            for (k = 1; k < 1024; k++) {
                double re = 0, im = 0, fr = (double)k * 44100.0 / 4096.0;
                int j;
                if (k > 64 && (k & 3))
                    continue;                    /* (the highs coarser) */
                for (j = 0; j < 4096; j++) {
                    double w = 0.5 - 0.5 * cos(2 * M_PI * j / 4095.0), ph = 2 * M_PI * k * j / 4096.0;
                    re += (double)x[j] * w * cos(ph);
                    im += (double)x[j] * w * sin(ph);
                }
                for (b = 0; b < 9; b++)
                    if (fr >= BANDS[b] && fr < BANDS[b + 1]) {
                        double p = (re * re + im * im) * (k > 64 ? 4.0 : 1.0);
                        e[b] += p;
                        tot += p;
                    }
            }
        }
        printf("%-17s rms %5.1f dB peak %5.1f |", en_style_name(st), db(sqrt(a.sum2 / a.n)), db(a.peak));
        for (b = 0; b < 9; b++)
            printf(" %4.0f", 10.0 * log10(e[b] / tot + 1e-12));
        printf("  (bands from 40 Hz, octaves; dB of the whole)\n");
    }
    free(cap);
    cap = 0;
    return 0;
}

/* the busiest moments: every style with Division full, the quickest of six 10 s stretches (thread CPU clock) */
static int bench(void)
{
    static int32_t buf[512];
    int st, r, b;
    double worst = 0;
    for (st = 0; st < EN_NSTYLES; st++) {
        double best = 1e9;
        en_init();
        style(st);
        en_set(P_DENSITY, 100);
        en_set(P_RING, 100);
        en_play(1);
        for (b = 0; b < 172 * 40; b++)
            en_render(buf, 256, 4096);
        for (r = 0; r < 6; r++) {
            struct timespec t0, t1;
            double d;
            clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t0);
            for (b = 0; b < 1722; b++)
                en_render(buf, 256, 4096);
            clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t1);
            d = ((double)(t1.tv_sec - t0.tv_sec) * 1e9 + (double)(t1.tv_nsec - t0.tv_nsec)) / (1722.0 * 256.0);
            best = d < best ? d : best;
        }
        worst = best > worst ? best : worst;
        printf("  %-16s %.1f ns/frame\n", en_style_name(st), best);
    }
    printf("busiest %.1f ns/frame\n", worst);
    return 0;
}

int main(int argc, char **argv)
{
    int i;
    char t[32], u[32];
    if (argc > 4 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), atoi(argv[4]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 5 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), atof(argv[4]), argv[5], argc - 6, argv + 6);
    if (argc > 3 && !strcmp(argv[1], "note")) {   /* one key, struck: its pitch and decay to read */
        stats_t a = {0};
        en_init();
        en_play(0);
        run(1.0, &a);
        wav_open(argv[3]);
        en_note(atoi(argv[2]), 100);
        run(3.0, &a);
        en_note(atoi(argv[2]), 0);
        run(1.0, &a);
        wav_close();
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "theory")) {
        theory(argc > 2 ? atoi(argv[2]) : 6);
        return fails != 0;
    }
    if (argc > 1 && !strcmp(argv[1], "keys")) {      /* how each style lies under the hand in each of its keys */
        for (i = 0; i < EN_NSTYLES; i++) {
            int k, n[12] = {0}, nn[12] = {0}, th[12] = {0}, wd[12] = {0}, ct[12] = {0};
            for (k = 0; k < 40; k++) {
                n_notes = 0, en_dbg_thin = en_dbg_wide = en_dbg_cut = 0;
                piece(i, 0x1234u + (uint32_t)k * 77u, 1);
                read_piece(en_pitch, 0);
                n[en_key]++, nn[en_key] += (int)n_notes, th[en_key] += en_dbg_thin, wd[en_key] += en_dbg_wide,
                    ct[en_key] += en_dbg_cut;
            }
            printf("%-16s", en_style_name(i));
            for (k = 0; k < 12; k++)
                if (n[k])
                    printf("  %s(%d): thin %.1f%% wide %.1f%% cut %.1f%%", EN_NOTE_NAME[k], n[k], 100.0 * th[k] / nn[k],
                           100.0 * wd[k] / nn[k], 100.0 * ct[k] / nn[k]);
            printf("\n");
        }
        return 0;
    }
    if (argc > 3 && !strcmp(argv[1], "openings")) {
        printf("%d of %d openings\n", openings(atoi(argv[2]), atoi(argv[3])), atoi(argv[3]));
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench();
    if (argc > 1 && !strcmp(argv[1], "levels"))
        return levels();
    /* the pure parts */
    for (i = 0; i < 3000; i++) {
        en_title(en_track_rand(1234u, (uint32_t)i), i % ID_N, t);
        CHECK(strlen(t) > 3 && strlen(t) < 28, "title %d: '%s'", i, t);
    }
    en_title(42u, ID_SONG, t);
    en_title(42u, ID_SONG, u);
    CHECK(!strcmp(t, u), "the same seed, the same title");
    en_chord_name(4, 1, -1, t);
    CHECK(!strcmp(t, "Em"), "chord name %s", t);
    en_chord_name(0, 0, 4, t);
    CHECK(!strcmp(t, "C/E"), "chord name %s", t);
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 17, "style name %s too long", en_style_name(i));
    }
    /* the voices by the rules */
    theory(6);
    for (i = 0; i < EN_NSTYLES; i += 3) {
        int d = openings(i, 24);
        printf("  %-16s %d of 24 seeds open differently\n", en_style_name(i), d);
        CHECK(d >= 16, "%s: only %d of 24 openings differ", en_style_name(i), d);
    }
    /* every style: sound within seconds, bounded over a long run, pieces move on */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, b = {0};
        uint32_t tr0;
        en_init();
        style(i);
        en_set(P_LENGTH, 0);                     /* two-minute pieces: several in the run */
        en_track((uint32_t)i * 10u, 0xC0FFEEu + (uint32_t)i);
        en_play(1);
        run(60.0, &a);
        tr0 = en_tracks_played;
        run(480.0, &b);
        printf("%-17s first minute rms %5.1f dB peak %5.1f dB; next 8 min peak %5.1f dB, rms %5.1f dB, pieces %u, "
               "voices %u\n",
               en_style_name(i), db(sqrt(a.sum2 / a.n)), db(a.peak), db(b.peak), db(sqrt(b.sum2 / b.n)),
               (unsigned)(en_tracks_played - tr0), (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(db(sqrt(a.sum2 / a.n)) > -34.0, "%s: too quiet", en_style_name(i));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
        CHECK(en_tracks_played - tr0 >= 2, "%s: pieces did not move on", en_style_name(i));
    }
    /* the extremes: everything up, then down */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(9);
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->hi);
        for (k = P_MEL; k <= P_ROOM; k++)
            en_set(k, en_param_info(k)->hi);
        en_play(1);
        run(300.0, &a);
        printf("everything up: peak %.1f dB rms %.1f dB voices %u\n", db(a.peak), db(sqrt(a.sum2 / a.n)), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything up: peak %.1f", db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(120.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -50.0, "everything down still plays: %.1f", db(a.peak));
    }
    /* the mix: each part off silences it (its stem), the others play on; all off is silence */
    {
        int p, s;
        for (s = 1; s < EN_NSTYLES; s += 3)
            for (p = 0; p < 3; p++) {
                stats_t a = {0};
                double pk[3] = {0, 0, 0};
                int k;
                uint32_t b;
                static int32_t buf[512];
                en_init();
                style(s);
                en_set(P_MEL + p, 0);
                en_play(1);
                run(3.0, &a);
                for (b = 0; b < 40u * 172u; b++) {
                    en_render(buf, 256, 4096);
                    for (k = 0; k < 3; k++)
                        if ((double)en_part_peak[k] > pk[k])
                            pk[k] = (double)en_part_peak[k];
                }
                CHECK(pk[p] == 0.0, "%s: part %d off still sounds (%g)", en_style_name(s), p, pk[p]);
                for (k = 0; k < 3; k++)
                    if (k != p)
                        CHECK(pk[k] > 0.005, "%s: part %d silent with part %d off", en_style_name(s), k, p);
            }
        {
            stats_t a = {0};
            int k;
            en_init();
            style(0);
            for (k = P_MEL; k <= P_ROOM; k++)
                en_set(k, 0);
            en_play(1);
            run(3.0, &a);
            memset(&a, 0, sizeof a);
            run(20.0, &a);
            CHECK(db(a.peak) < -90.0, "everything off: peak %.1f dB", db(a.peak));
        }
    }
    /* a skip: the next piece within a few seconds */
    {
        stats_t a = {0};
        uint32_t no;
        en_init();
        style(0);
        en_play(1);
        run(20.0, &a);
        no = en_track_no;
        en_skip();
        run(4.0, &a);
        CHECK(en_track_no == no + 1, "skip: piece %u -> %u", (unsigned)no, (unsigned)en_track_no);
        CHECK(en_track_ms < 3000u, "skip: %u ms into the new one", (unsigned)en_track_ms);
    }
    /* resting: silence; playing again: sound */
    {
        stats_t a = {0}, b = {0};
        en_init();
        style(2);
        en_play(1);
        run(15.0, &a);
        en_play(0);
        run(5.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(8.0, &b);
        CHECK(db(sqrt(b.sum2 / b.n)) > -45.0, "resumed: rms %.1f", db(sqrt(b.sum2 / b.n)));
    }
    /* the keys play along */
    {
        stats_t a = {0};
        en_init();
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        en_note(60, 100);
        run(0.5, &a);
        en_note(60, 0);
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
    }
    /* repeat: the piece plays on */
    {
        stats_t a = {0};
        uint32_t no;
        int s;
        for (s = 0; s < EN_NSTYLES; s += 2) {
            en_init();
            style(s);
            en_set(P_LENGTH, 0);
            en_repeat(1);
            en_play(1);
            no = en_track_no;
            run(400.0, &a);
            CHECK(en_track_no == no, "repeat (%s): moved on to %u", en_style_name(s), (unsigned)en_track_no);
            CHECK(a.nan == 0, "repeat NaN");
        }
    }
    /* the cost: ns a frame, each style as it is, then each with Density full */
    {
        static int32_t buf[512];
        double worst = 0.0;
        int wi = 0, pass;
        for (pass = 0; pass < 2; pass++)
            for (i = 0; i < EN_NSTYLES; i++) {
                double t0, dt;
                int b, mv = 0;
                en_init();
                style(i);
                en_track(0, 0xBEEF00u + (uint32_t)i);
                if (pass)
                    en_set(P_DENSITY, 100);
                en_play(1);
                for (b = 0; b < 4000; b++)
                    en_render(buf, 256, 4096);
                t0 = now();
                for (b = 0; b < 12000; b++) {
                    en_render(buf, 256, 4096);
                    mv = en_voices > mv ? en_voices : mv;
                }
                dt = (now() - t0) / (12000.0 * 256.0) * 1e9;
                printf("  %-17s%s %.1f ns/frame, %d voices at most\n", en_style_name(i), pass ? " dense:" : "", dt, mv);
                if (dt > worst)
                    worst = dt, wi = i + pass * 100;
            }
        printf("render: busiest %s%s %.1f ns/frame\n", en_style_name(wi % 100), wi >= 100 ? " (dense)" : "", worst);
        {                                        /* every voice sounding at once (the worst moment) */
            double t0, dt;
            int b, n;
            en_init();
            en_play(0);
            for (b = 0; b < 200; b++)
                en_render(buf, 256, 4096);
            for (n = 0; n < 14; n++)
                en_note(40 + n * 3, 110);
            t0 = now();
            for (b = 0; b < 100; b++)
                en_render(buf, 256, 4096);
            dt = (now() - t0) / (100.0 * 256.0) * 1e9;
            printf("render: every voice struck %.1f ns/frame\n", dt);
        }
    }
    printf(fails ? "lute_test: %d FAILED\n" : "lute_test: all passed\n", fails);
    return fails != 0;
}

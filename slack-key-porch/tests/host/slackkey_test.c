/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLACK KEY PORCH: ashtonwallen, 2026 */
/* The instrument on the host: the written tunes and grips, the titles, the presets' recipes; and the render: every
 * preset makes sound, nothing is NaN, the peaks stay under -1 dBFS over long runs, pieces move on, a skip works,
 * resting is silent, the keys play along, repeat holds, each mix part off silences just that part. A theory check
 * reads every note against its chord and the hands: no string asked for two notes, no stretch wider than a hand.
 *   slackkey_test                       the checks
 *   slackkey_test dump PRESET SEED BARS what a piece plays, bar by bar: role string/fret:note@tick (M melody, h its
 *                                       harmony, B bass, i inner, C chime, g grace), to read
 *   slackkey_test demos DIR             the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   slackkey_test wav PRESET SEED SEC FILE [MEL BASS CHIME PORCH]   a clip of one piece (the mix levels optional)
 *   slackkey_test levels | tunes | theory | bench */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "slackkey.h"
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
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

/* ---- the ear: every chord as it begins (its notes and scale), every note read against the chord sounding */
static const char *const ROLE[] = {"M", "h", "B", "i", "C", "g"};
static int last_bar = -1, printing;
static char line[16384];
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void flush_bar(void)
{
    if (line[0] && (printing || (getenv("GT_BAD") && strchr(line, '!'))))
        printf("%s\n", line);
    line[0] = 0;
}
static struct {
    int bar, tick;
    uint16_t pcs, sc;
} chs[64];
static int nchs;
static long n_notes[R_NROLE], n_out[R_NROLE], n_chordtone[R_NROLE], n_clash, n_stretch, n_bars, n_downbass;
static struct { int bar, t0, t1, str, fret, role; } held[96];   /* this bar's notes: what the hands do */
static int nheld;
static void new_bar(int bar)
{
    flush_bar();
    sprintf(line, "bar %3d |", bar);
    last_bar = bar;
    nheld = 0;
    n_bars++;
}
static void dbg_chord(int bar, int tick, int root, int type, uint16_t pcs, uint16_t scale, int section)
{
    char t[96], cn[24];
    if (bar != last_bar)
        new_bar(bar);
    if (nchs == 64)
        memmove(chs, chs + 1, sizeof chs[0] * 63), nchs--;
    chs[nchs].bar = bar, chs[nchs].tick = tick, chs[nchs].pcs = pcs, chs[nchs].sc = scale;
    nchs++;
    en_chord_name(root, type, cn);
    sprintf(t, " %c[%s@%d]", section, cn, tick);
    strcat(line, t);
}
static void dbg_note(int bar, int tick, int note, float vel, int role, int dur, int str, int fret)
{
    char t[64], nn[24];
    int i, k = -1, pcl = note % 12, bad = 0;
    if (bar != last_bar)
        new_bar(bar);
    for (i = nchs - 1; i >= 0; i--)
        if (chs[i].bar < bar || (chs[i].bar == bar && chs[i].tick <= tick)) {
            k = i;
            break;
        }
    n_notes[role]++;
    if (k >= 0 && role != R_GRACE) {
        int in = chs[k].pcs >> pcl & 1;
        n_chordtone[role] += in;
        if (!in && !(chs[k].sc >> pcl & 1))
            n_out[role]++, bad = 1;
    }
    if (role == R_BASS && tick == 0)
        n_downbass++;
    if (role != R_GRACE && nheld < 96) {         /* one string, one note; no stretch wider than a hand */
        for (i = 0; i < nheld; i++)
            if (held[i].t1 > tick && held[i].t0 < tick + dur) {
                int hi = fret > held[i].fret ? fret : held[i].fret, d = abs(fret - held[i].fret);
                if (held[i].str == str)
                    n_clash++, bad = 2;
                else if (fret && held[i].fret && d > (hi >= 7 ? 4 : 3) && !(role == R_CHIME && held[i].role == R_CHIME))
                    n_stretch++, bad = 3;
            }
        held[nheld].t0 = tick, held[nheld].t1 = tick + dur, held[nheld].str = str, held[nheld].fret = fret;
        held[nheld++].role = role;
    }
    nname(note, nn);
    sprintf(t, " %s%d/%d:%s%s@%d", ROLE[role], 6 - str, fret, nn, bad == 1 ? "!" : bad == 2 ? "#" : bad ? "<>" : "", tick);
    (void)vel;
    if (strlen(line) + strlen(t) < sizeof line - 1)
        strcat(line, t);
}

static int dump(int st, uint32_t seed, int bars)
{
    stats_t a = {0};
    char t[40];
    printing = 1;
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_init();
    style(st);
    last_bar = -1, line[0] = 0;
    en_track(0, seed);
    en_play(1);
    en_title(en_track_seed, en_idiom, t);
    run(0.05, &a);
    en_title(en_track_seed, en_idiom, t);
    printf("# %s: '%s', %s in %s, %s, %d/4, %d bpm, capo %d, %d verses\n", en_style_name(st), t, en_idiom_name(en_idiom),
           EN_NOTE_NAME[en_key], en_tuning_name(en_tuning), en_meter, en_bpm, en_capo, en_nverse);
    {
        uint32_t tp0 = en_tracks_played;
        while (last_bar < bars && en_tracks_played == tp0)
            run(1.0, &a);
    }
    flush_bar();
    printf("# peak %.1f dB, voices %u, length %u s (took %u)\n", db(a.peak), (unsigned)a.maxv,
           (unsigned)(en_track_len_ms / 1000u), (unsigned)(en_track_ms / 1000u));
    return 0;
}

/* the theory check: several pieces of every preset read against their chords and the hands */
static void theory(void)
{
    static int32_t buf[512];
    int st, seed, r;
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    for (st = 0; st < EN_NSTYLES; st++) {
        memset(n_notes, 0, sizeof n_notes), memset(n_out, 0, sizeof n_out), memset(n_chordtone, 0, sizeof n_chordtone);
        n_clash = n_stretch = n_bars = n_downbass = 0;
        for (seed = 0; seed < 6; seed++) {
            uint32_t tp0;
            en_init();
            style(st);
            en_set(P_LENGTH, 1);
            en_track(0, 0x77A0u + (uint32_t)seed * 7919u + (uint32_t)st);
            en_play(1);
            nchs = 0;
            last_bar = -1;
            en_render(buf, 256, 4096);
            tp0 = en_tracks_played;
            while (en_tracks_played == tp0)
                en_render(buf, 256, 4096);
        }
        printf("  %-17s bars %4ld (bass on the one %3.0f%%) melody %4ld (%2.0f%% chord) harmony %4ld bass %4ld inner %4ld "
               "chimes %3ld graces %3ld; clashes %ld stretches %ld\n",
               en_style_name(st), n_bars, 100.0 * (double)n_downbass / (double)n_bars, n_notes[0],
               100.0 * (double)n_chordtone[0] / (double)n_notes[0], n_notes[1], n_notes[2], n_notes[3], n_notes[4],
               n_notes[5], n_clash, n_stretch);
        for (r = 0; r < R_NROLE; r++)
            CHECK(n_out[r] == 0, "%s: %ld %s notes out of the chord's scale", en_style_name(st), n_out[r], ROLE[r]);
        CHECK(n_clash == 0 && n_stretch == 0, "%s: %ld string clashes, %ld stretches", en_style_name(st), n_clash, n_stretch);
        CHECK(n_downbass * 100 >= n_bars * 96, "%s: bass missing on the one", en_style_name(st));
        CHECK(n_notes[0] > 200 && n_notes[4] > 5, "%s: hardly any melody or chimes", en_style_name(st));
    }
    en_dbg_note = 0;
    en_dbg_chord = 0;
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

/* the cost, as the other firmwares measure it: thread CPU clock, the quickest of six 10 s stretches */
static void bench(void)
{
    static int32_t buf[512];
    double worst = 0.0;
    int wi = 0, i, r, b;
    for (i = 0; i < EN_NSTYLES; i++) {
        double best = 1e9;
        en_init();
        style(i);
        en_set(P_FULL, 100);
        en_set(P_OUT, 100);
        en_track(0, 0xBEEF00u + (uint32_t)i);
        en_play(1);
        for (b = 0; b < 44100 * 20 / 256; b++)
            en_render(buf, 256, 4096);
        for (r = 0; r < 6; r++) {
            double t0 = now(), t;
            for (b = 0; b < 44100 * 10 / 256; b++)
                en_render(buf, 256, 4096);
            t = (now() - t0) * 1e9 / (44100.0 * 10.0);
            best = t < best ? t : best;
        }
        if (best > worst)
            worst = best, wi = i;
    }
    printf("render: busiest %s %.1f ns/frame (Fullness and Outdoors at 100)\n", en_style_name(wi), worst);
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
    if (argc > 1 && !strcmp(argv[1], "tunes"))
        return en_check_tunes() != 0;
    if (argc > 1 && !strcmp(argv[1], "theory")) {
        theory();
        return fails != 0;
    }
    if (argc > 1 && !strcmp(argv[1], "bench")) {
        bench();
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "levels"))
        return levels();
    /* the pure parts */
    {
        int bad = en_check_tunes();
        CHECK(bad == 0, "the written tunes: %d problems", bad);
    }
    for (i = 0; i < 3000; i++) {
        en_title(en_track_rand(1234u, (uint32_t)i), i % ID_N, t);
        CHECK(strlen(t) > 3 && strlen(t) < 28, "title %d: '%s'", i, t);
    }
    en_title(42u, ID_WALTZ, t);
    en_title(42u, ID_WALTZ, u);
    CHECK(!strcmp(t, u), "the same seed, the same title");
    en_chord_name(9, 6, t);
    CHECK(!strcmp(t, "A7"), "chord name %s", t);
    en_chord_name(0, 4, t);
    CHECK(!strcmp(t, "Cm"), "chord name %s", t);
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "style name %s too long", en_style_name(i));
    }
    /* the tune against the harmony */
    theory();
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
        style(5);
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->hi);
        for (k = P_MEL; k <= P_PORCH; k++)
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
            for (k = P_MEL; k <= P_PORCH; k++)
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
    bench();
    printf(fails ? "slackkey_test: %d FAILED\n" : "slackkey_test: all passed\n", fails);
    return fails != 0;
}

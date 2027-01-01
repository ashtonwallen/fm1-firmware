/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WARM CIRCUITS: ashtonwallen, 2026 */
/* The instrument on the host: the written material (every bar adds up, nothing clashes on a strong beat) and the render
 * (every preset makes sound, nothing is NaN, the peaks stay under -1 dBFS over long runs, pieces move on, each part of
 * the mix goes off, a skip works, resting is silent, the keys play along, repeat holds).
 *   warm_test                        the checks
 *   warm_test tunes                  the written tunes' strong beats and seconds, for reading
 *   warm_test dump PRESET SEED [D]   what a piece plays, bar by bar (the drums with D = 1)
 *   warm_test demos DIR              the demo clips: NN-<Preset>.wav (20 s) and 00-listen.wav (3 min)
 *   warm_test wav PRESET SEED SEC FILE [PART]   a piece from its start (PART 0..3: that part of the mix alone)
 *   warm_test levels                 each preset's loudness over six minutes
 *   warm_test bench                  the render's cost, ns a frame */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "warm.h"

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
static double rms(const stats_t *s) { return db(sqrt(s->sum2 / (s->n ? s->n : 1))); }

/* ---- the dump: what each bar plays */
static const char *const ROLE[] = {"m", "c", "a", "P", "B", "D", "+", "k"};
static int last_bar = -1, show_drums;
static char line[8192];
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void flush_bar(void)
{
    if (line[0])
        printf("%s\n", line);
    line[0] = 0;
}
static void newbar(int bar)
{
    if (bar != last_bar) {
        flush_bar();
        sprintf(line, "%3d |", bar);
        last_bar = bar;
    }
}
static void app(const char *t)
{
    if (strlen(line) + strlen(t) < sizeof line - 1)
        strcat(line, t);
}
static int last_role = -1;
static void dbg_note(int bar, int step, int note, float vel, int role, int len)
{
    char t[64], nn[24];
    if (role == R_DRUM && !show_drums)
        return;
    newbar(bar);
    if (role != last_role) {
        sprintf(t, "  %s:", ROLE[role]);
        app(t);
        last_role = role;
    }
    if (role == R_DRUM) {
        sprintf(t, " %c%d", note, step);
    } else {
        nname(note, nn);
        sprintf(t, " %s@%d/%d", nn, step, len);
    }
    (void)vel;
    app(t);
}
static void dbg_chord(int bar, int bass, const int *n, int k)
{
    char t[64], nn[24];
    int i;
    newbar(bar);
    sprintf(t, " [%s:", EN_NOTE_NAME[bass % 12]);
    app(t);
    for (i = 0; i < k; i++) {
        nname(n[i], nn);
        sprintf(t, " %s", nn);
        app(t);
    }
    app("]");
    last_role = -1;
}
static void dbg_mark(int bar, int sec, int secbar, const char *what)
{
    char t[64];
    newbar(bar);
    if (secbar == 0) {
        sprintf(t, " <%s %s>", en_section_name(sec), what);
        app(t);
    }
}

static int dump(int st, uint32_t seed)
{
    stats_t a = {0};
    uint32_t tp0;
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_mark = dbg_mark;
    en_init();
    style(st);
    en_track(0, seed);
    en_play(1);
    run(0.05, &a);
    printf("# %s: '%s', %s %s, %d bpm, %d sections\n# %s\n", en_style_name(st), en_title(en_tune), EN_NOTE_NAME[en_key],
           en_mode_name(en_mode), en_bpm, en_nsec, en_plan_text());
    tp0 = en_tracks_played;
    while (en_tracks_played == tp0)
        run(1.0, &a);
    flush_bar();
    printf("# peak %.1f dB, max voices %u\n", db(a.peak), (unsigned)a.maxv);
    return 0;
}

/* ---- the tunes read for clashes: what sounds together on the beats (melody, second line, chord, bass) */
static int cl_mel[32], cl_ctr[32], cl_bar = -1, cl_n, cl_steps, cl_bad, cl_say;
static uint16_t cl_pcs;
static int cl_bass;
static char cl_what[64];
static void cl_close(void)
{
    int s;
    for (s = 0; s < cl_steps && cl_bar >= 0; s++) {
        int m = cl_mel[s] & 0xFF, c = cl_ctr[s] & 0xFF, strong = s % 8 == 0;
        int mo = cl_mel[s] >> 8, co = cl_ctr[s] >> 8;      /* struck here */
        cl_n++;
        if (m && c && (mo || co)) {
            int d = abs(m - c) % 12;
            if (d == 1 || d == 11 || abs(m - c) == 2) {
                int held = (cl_mel[s] & 0x10000) || (cl_ctr[s] & 0x10000);
                if ((d == 1 || (d == 11 && abs(m - c) < 11)) && strong)
                    cl_bad++;
                if (cl_say)
                    printf("   %s bar %d step %d: melody %s%d, second %s%d%s%s\n", cl_what, cl_bar + 1, s,
                           EN_NOTE_NAME[m % 12], m / 12 - 1, EN_NOTE_NAME[c % 12], c / 12 - 1,
                           strong ? " ON THE BEAT" : "", held ? "" : "");
            }
        }
        if (s == 0 || (strong && cl_steps == 16)) {   /* a semitone over a chord note, on the beat */
            int k;
            for (k = 0; k < 2; k++) {
                int x = k ? c : m, on = k ? co : mo;
                if (x && on && !(cl_pcs >> (x % 12) & 1)) {
                    int rub = (cl_pcs >> ((x + 11) % 12) & 1);
                    if (cl_say)
                        printf("   %s bar %d step %d: %s %s%d not in the chord%s\n", cl_what, cl_bar + 1, s,
                               k ? "second" : "melody", EN_NOTE_NAME[x % 12], x / 12 - 1,
                               rub ? ", a SEMITONE OVER it" : "");
                    if (rub)
                        cl_bad++;
                }
            }
        }
    }
    memset(cl_mel, 0, sizeof cl_mel);
    memset(cl_ctr, 0, sizeof cl_ctr);
}
static void cl_note(int bar, int step, int note, float vel, int role, int len)
{
    int *a = role == R_MEL ? cl_mel : role == R_CTR ? cl_ctr : 0, i;
    (void)vel, (void)bar;
    if (!a)
        return;
    a[step] = note | 0x100;
    for (i = 1; i < len && step + i < 32; i++)
        a[step + i] = note;
}
static void cl_chord(int bar, int bass, const int *n, int k)
{
    int i;
    cl_close();
    cl_bar = bar;
    cl_pcs = (uint16_t)(1u << (bass % 12));
    cl_bass = bass;
    for (i = 0; i < k; i++)
        cl_pcs |= (uint16_t)(1u << (n[i] % 12));
}

static void fname(int i, char *name)
{
    const char *sn = en_style_name(i);
    int j = 0, k;
    for (k = 0; sn[k] && j < 63; k++)
        name[j++] = sn[k] == ' ' ? '-' : sn[k];
    name[j] = 0;
}
#define DEMO_SEED 0x57430000u
static int demos(const char *dir)
{
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        double skip;
        en_init();
        style(i);
        en_track(0, DEMO_SEED + (uint32_t)i * 7919u);
        en_play(1);
        run(0.3, &a);                            /* from the second statement of the tune, all in */
        skip = 20.0 * 4.0 * 60.0 / (double)en_bpm;
        run(skip, &a);
        fname(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &a);
        wav_close();
        printf("%s (%s, %s)\n", path, en_title(en_tune), en_plan_text());
    }
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    en_init();
    style(0);
    en_track(0, 0x5741524Du);
    en_play(1);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (peak %.1f dB)\n", path, db(a.peak));
    return 0;
}

static double cpu(void)
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static int bench(void)
{
    double worst = 0.0;
    int k, r;
    for (k = 0; k < EN_NSTYLES; k++) {
        double best = 1e9;
        stats_t a = {0};
        en_init();
        style(k);
        en_play(1);
        run(70.0, &a);
        for (r = 0; r < 6; r++) {                /* the quickest of six stretches: the machine's other work left out */
            static int32_t buf[512];
            int b, nb = 44100 * 10 / 256;
            double t0 = cpu(), ns;
            for (b = 0; b < nb; b++)
                en_render(buf, 256, 4096);
            ns = (cpu() - t0) / ((double)nb * 256.0) * 1e9;
            if (ns < best)
                best = ns;
        }
        printf("%-16s %.1f ns/frame\n", en_style_name(k), best);
        if (best > worst)
            worst = best;
    }
    printf("WARM CIRCUITS, busiest: %.1f ns/frame\n", worst);
    return 0;
}

int main(int argc, char **argv)
{
    int i;
    char t[32];
    if (argc > 3 && !strcmp(argv[1], "dump")) {
        show_drums = argc > 4 && atoi(argv[4]);
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0));
    }
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench();
    if (argc > 5 && !strcmp(argv[1], "wav")) {
        stats_t a = {0};
        int k, solo = argc > 6 ? atoi(argv[6]) : -1;
        en_init();
        style(atoi(argv[2]));
        for (k = 0; k < 4 && solo >= 0; k++)
            if (k != solo)
                en_set(P_MELODY + k, MIX_OFF);
        en_track(0, (uint32_t)strtoul(argv[3], 0, 0));
        en_play(1);
        wav_open(argv[5]);
        run(atof(argv[4]), &a);
        wav_close();
        printf("%s: peak %.1f dB rms %.1f dB\n", en_plan_text(), db(a.peak), rms(&a));
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "levels")) {
        for (i = 0; i < EN_NSTYLES; i++) {
            int k;
            stats_t a = {0};
            en_init();
            style(i);
            en_track(0, 77u);
            en_play(1);
            run(360.0, &a);
            printf("%-16s all %6.1f peak %5.1f |", en_style_name(i), rms(&a), db(a.peak));
            for (k = 0; k < 4; k++) {            /* each part by itself */
                stats_t s = {0};
                int q;
                en_init();
                style(i);
                for (q = 0; q < 4; q++)
                    if (q != k)
                        en_set(P_MELODY + q, MIX_OFF);
                en_track(0, 77u);
                en_play(1);
                run(360.0, &s);
                printf(" %s %6.1f", en_param_info(P_MELODY + k)->name, rms(&s));
            }
            printf("\n");
        }
        return 0;
    }
    cl_say = argc > 1 && !strcmp(argv[1], "tunes");
    /* the written material */
    i = en_check_tunes(cl_say);
    CHECK(i == 0, "%d faults in the written bars", i);
    en_dbg_note = cl_note;
    en_dbg_chord = cl_chord;
    for (i = 0; i < en_ntunes(); i++) {
        stats_t a = {0};
        uint32_t tp;
        en_force_tune(i);
        en_init();
        style(0);
        en_track(0, 3u);                         /* (a plan with both parts and both lines) */
        en_set(P_LENGTH, 0);
        en_play(1);
        run(0.3, &a);
        cl_steps = en_nstep;
        cl_bar = -1;
        snprintf(cl_what, sizeof cl_what, "%s (%s %s)", en_title(i), EN_NOTE_NAME[en_key], en_mode_name(en_mode));
        tp = en_tracks_played;
        while (en_tracks_played == tp)
            run(0.5, &a);
        cl_close();
        CHECK(strlen(en_title(i)) <= 20, "title %s too long", en_title(i));
    }
    en_force_tune(-1);
    en_dbg_note = 0;
    en_dbg_chord = 0;
    printf("the tunes: %d steps read, %d clashes on a strong beat\n", cl_n, cl_bad);
    CHECK(cl_bad == 0, "%d clashes on a strong beat (warm_test tunes)", cl_bad);
    if (cl_say)
        return 0;
    /* the recipes */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "preset %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 15, "preset name %s too long", en_style_name(i));
    }
    for (i = 0; i < P_NPARAMS; i++) {
        en_param_text(i, en_param_info(i)->hi, t);
        CHECK(strlen(t) > 0 && strlen(t) < 12, "param %d's text", i);
    }
    /* every preset: sound within seconds, bounded over a long run, pieces move on */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, b = {0};
        uint32_t tr0;
        en_init();
        style(i);
        en_set(P_LENGTH, 0);
        en_track((uint32_t)i * 10u, 0xC0FFEEu + (uint32_t)i);
        en_play(1);
        run(60.0, &a);
        tr0 = en_tracks_played;
        run(480.0, &b);
        printf("%-16s first minute rms %5.1f dB peak %5.1f dB; next 8 min peak %5.1f dB, rms %5.1f dB, pieces %u, "
               "voices %u\n",
               en_style_name(i), rms(&a), db(a.peak), db(b.peak), rms(&b), (unsigned)(en_tracks_played - tr0),
               (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(rms(&a) > -32.0, "%s: too quiet", en_style_name(i));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
        CHECK(en_tracks_played - tr0 >= 2, "%s: pieces did not move on", en_style_name(i));
    }
    /* the mix: every part is heard alone, and with all four off there is nothing */
    for (i = 0; i < 5; i++) {
        stats_t a = {0};
        int k;
        en_init();
        style(0);
        for (k = 0; k < 4; k++)
            if (k != i)
                en_set(P_MELODY + k, MIX_OFF);
        en_play(1);
        run(2.0, &a);
        memset(&a, 0, sizeof a);
        run(60.0, &a);
        printf("mix, %s alone: rms %.1f dB\n", i < 4 ? en_param_info(P_MELODY + i)->name : "nothing", rms(&a));
        CHECK(i < 4 ? rms(&a) > -45.0 : db(a.peak) < -90.0, "mix %d: %.1f", i, rms(&a));
    }
    /* the extremes: everything up, then down */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(2);
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->hi);
        for (k = P_MELODY; k <= P_DRUMS; k++)
            en_set(k, 6);
        en_play(1);
        run(300.0, &a);
        printf("everything up: peak %.1f dB rms %.1f dB\n", db(a.peak), rms(&a));
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything up: peak %.1f", db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(120.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        printf("everything down: peak %.1f dB\n", db(a.peak));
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
        memset(&a, 0, sizeof a);
        run(10.0, &a);
        CHECK(rms(&a) > -45.0, "after a skip: %.1f dB", rms(&a));
    }
    /* resting: silence within a few seconds; the keys still play */
    {
        stats_t a = {0}, b = {0};
        en_init();
        style(3);
        en_play(1);
        run(30.0, &a);
        en_play(0);
        run(8.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -60.0, "resting: %.1f dB", db(b.peak));
        for (i = 0; i < 4; i++) {                /* each of the keys' sounds */
            en_set(P_KEYS, i);
            en_note(60, 100);
            memset(&b, 0, sizeof b);
            run(0.5, &b);
            CHECK(db(b.peak) > -40.0, "the keys while resting, sound %d: %.1f dB", i, db(b.peak));
            en_note(60, 0);
            run(1.0, &b);
        }
        en_play(1);
        memset(&b, 0, sizeof b);
        run(12.0, &b);
        CHECK(rms(&b) > -45.0, "playing again: %.1f dB", rms(&b));
    }
    /* repeat: the piece goes on past its length */
    {
        stats_t a = {0};
        uint32_t no;
        en_init();
        style(2);
        en_set(P_LENGTH, 0);
        en_play(1);
        run(5.0, &a);
        no = en_track_no;
        en_repeat(1);
        run(400.0, &a);
        CHECK(en_track_no == no, "repeat: piece %u -> %u", (unsigned)no, (unsigned)en_track_no);
        en_repeat(0);
        run(240.0, &a);
        CHECK(en_track_no > no, "repeat off: on to the next");
    }
    printf(fails ? "%d FAILED\n" : "all engine checks passed\n", fails);
    return fails ? 1 : 0;
}

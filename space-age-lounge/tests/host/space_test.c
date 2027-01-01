/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SPACE-AGE LOUNGE: ashtonwallen, 2027 */
/* The instrument on the host: the written material (every bar adds up, the tune and its answers fit the chords) and the
 * render (every preset makes sound, nothing is NaN, the peaks stay under -1 dBFS over long runs, pieces move on, each
 * part of the mix goes off, a skip works, resting is silent, the keys play along, repeat holds).
 *   space_test                        the checks
 *   space_test tunes                  where a long or strong note is not in its chord, and where tune and answer rub
 *   space_test dump PRESET SEED [D]   what a piece plays, bar by bar (the percussion with D = 1)
 *   space_test demos DIR              the demo clips: NN-<Preset>.wav (20 s) and 00-listen.wav (3 min)
 *   space_test wav PRESET SEED SEC FILE [PART]   a piece from its start (PART 0..3: that part of the mix alone)
 *   space_test voice INST NOTE VEL SEC FILE      one sound alone (en_solo_voice)
 *   space_test levels                 each preset's loudness over eight minutes, and each part's
 *   space_test bench                  the render's cost, ns a frame */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "space.h"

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
    double peak, sum2, l2, r2;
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
            if (j & 1)
                s->r2 += v * v;
            else
                s->l2 += v * v;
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
static const char *const ROLE[] = {"tune", "ans", "str", "cho", "bass", "comp", "harp", "perc", "key"};
static int last_bar = -1, show_drums;
static char line[16384];
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void flush_bar(void)
{
    if (line[0])
        printf("%s\n", line);
    line[0] = 0;
}
static int last_role = -1;
static void newbar(int bar)
{
    if (bar != last_bar) {
        flush_bar();
        sprintf(line, "%3d |", bar);
        last_bar = bar;
        last_role = -1;
    }
}
static void app(const char *t)
{
    if (strlen(line) + strlen(t) < sizeof line - 1)
        strcat(line, t);
}
static int dump_bad;
static uint16_t ch_pcs[2], ch_sc[2];
static int ch_half;
static void dbg_note(int bar, int tick, int note, float vel, int role, int len)
{
    char t[64], nn[24];
    if (role == R_PERC && !show_drums)
        return;
    newbar(bar);
    if (role != last_role) {
        sprintf(t, "\n      %-5s", ROLE[role]);
        app(t);
        last_role = role;
    }
    if (role == R_PERC) {
        sprintf(t, " %c%c%d", len, note, tick);
    } else {
        int h = ch_half && tick >= ch_half;
        nname(note, nn);
        sprintf(t, " %s%s@%d/%d", nn, (ch_pcs[h] >> (note % 12) & 1) ? "" : (ch_sc[h] >> (note % 12) & 1) ? "'" : "!", tick, len);
        if (note < 20 || note > 110)
            dump_bad++;
    }
    (void)vel;
    app(t);
}
static void dbg_chord(int bar, int tick, int root, int bass, uint16_t pcs, uint16_t scale, const char *name)
{
    char t[64];
    int i;
    newbar(bar);
    for (i = 0; name[i] && name[i] != ' ' && name[i] != ',' && i < 20; i++)
        t[i + 2] = name[i];
    t[0] = ' ', t[1] = '[';
    sprintf(t + i + 2, " = %s/%s]", EN_NOTE_NAME[root], EN_NOTE_NAME[bass]);
    app(t);
    ch_pcs[tick > 0] = pcs;
    ch_sc[tick > 0] = scale;
    ch_half = tick;
    last_role = -1;
}
static void dbg_mark(int bar, int sec, int secbar, const char *what)
{
    char t[64];
    newbar(bar);
    if (secbar == 0) {
        sprintf(t, " <%s>%s", en_section_name(sec), what);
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
    printf("# %s: '%s', %s %s, %s, %d bpm, %d sections, about %u s\n# %s\n", en_style_name(st), en_title(en_tune),
           EN_NOTE_NAME[en_key], en_minor ? "minor" : "major", en_rhythm_name(en_rhythm), en_bpm, en_nsec,
           (unsigned)(en_track_len_ms / 1000u), en_plan_text());
    tp0 = en_tracks_played;
    while (en_tracks_played == tp0)
        run(1.0, &a);
    flush_bar();
    printf("# peak %.1f dB, rms %.1f dB, max voices %u, out of range %d\n", db(a.peak), rms(&a), (unsigned)a.maxv, dump_bad);
    return 0;
}

/* ---- the tunes read for clashes: a long or strong note outside its chord; the tune and its answer a semitone apart */
static int cl_bar = -1, cl_n, cl_bad, cl_say;
static uint16_t cl_pcs[2], cl_sc[2];
static int cl_half, cl_mel[48], cl_ans[48];
static void cl_close(void)
{
    int s;
    for (s = 0; s < 48 && cl_bar >= 0; s++)
        if (cl_mel[s] && cl_ans[s] && ((cl_mel[s] | cl_ans[s]) & 0x100)) {
            int m = cl_mel[s] & 0xFF, a = cl_ans[s] & 0xFF, d = abs(m - a) % 12;
            cl_n++;
            if (d == 1 || d == 11) {
                if (s % 12 == 0)
                    cl_bad++;
                if (cl_say)
                    printf("   bar %d tick %d: tune %s%d, answer %s%d%s\n", cl_bar, s, EN_NOTE_NAME[m % 12], m / 12 - 1,
                           EN_NOTE_NAME[a % 12], a / 12 - 1, s % 12 == 0 ? " ON THE BEAT" : "");
            }
        }
    memset(cl_mel, 0, sizeof cl_mel);
    memset(cl_ans, 0, sizeof cl_ans);
}
static void cl_note(int bar, int tick, int note, float vel, int role, int len)
{
    int *a = role == R_MEL ? cl_mel : role == R_ANS ? cl_ans : 0, i, h = cl_half && tick >= cl_half;
    (void)vel;
    if (!a)
        return;
    if (a[tick] & 0x100)                         /* (the tune alone: not its harmony) */
        return;
    for (i = 0; i < len && tick + i < 48; i++)
        a[tick + i] = note | (i ? 0 : 0x100);
    cl_n++;
    if (!(cl_pcs[h] >> (note % 12) & 1) && (len >= 18 || (len >= 12 && tick % 24 == 0))) {
        int out = !(cl_sc[h] >> (note % 12) & 1), rub = cl_pcs[h] >> ((note + 11) % 12) & 1;
        if (cl_say)
            printf("   bar %d tick %d: %s %s%d for %d is %s%s\n", bar, tick, role == R_MEL ? "tune" : "answer",
                   EN_NOTE_NAME[note % 12], note / 12 - 1, len, out ? "OUTSIDE the scale" : "a tension",
                   rub ? ", a semitone over a chord note" : "");
        if (out)
            cl_bad++;
    }
}
static void cl_chord(int bar, int tick, int root, int bass, uint16_t pcs, uint16_t scale, const char *name)
{
    (void)root, (void)bass, (void)name;
    if (tick == 0) {
        cl_close();
        cl_half = 0;
    } else {
        cl_half = tick;
    }
    cl_bar = bar;
    cl_pcs[tick > 0] = pcs;
    cl_sc[tick > 0] = scale;
}
static int tunes(int say)
{
    int t, bad = en_check_tunes(1), rub = 0;
    stats_t a = {0};
    cl_say = say;
    for (t = 0; t < en_ntunes(); t++) {
        int b0;
        uint32_t tp0;
        en_force_tune(t);
        en_init();
        style(1);
        en_dbg_note = 0, en_dbg_chord = 0;
        en_set(P_LENGTH, 1);
        en_track(0, 7u + (uint32_t)t);
        en_play(1);
        cl_bar = -1;
        cl_bad = 0;
        b0 = cl_n;
        en_dbg_note = cl_note, en_dbg_chord = cl_chord;
        run(0.02, &a);
        if (say)
            printf("%s (%s)\n", en_title(t), en_plan_text());
        tp0 = en_tracks_played;
        while (en_tracks_played == tp0)
            run(1.0, &a);
        en_dbg_note = 0, en_dbg_chord = 0;
        cl_close();
        if (cl_bad)
            printf("%s: %d of %d\n", en_title(t), cl_bad, cl_n - b0);
        rub += cl_bad;
    }
    en_force_tune(-1);
    CHECK(bad == 0, "%d faults in the written material", bad);
    printf("tunes: %d written, %d faults, %d notes that do not fit\n", en_ntunes(), bad, rub);
    return rub;
}

static void fname(int i, char *name)
{
    const char *s = en_style_name(i);
    int j = 0, k;
    for (k = 0; s[k] && j < 63; k++)
        name[j++] = s[k] == ' ' ? '-' : s[k];
    name[j] = 0;
}
#define DEMO_SEED 0x53410000u
static int demos(const char *dir)
{
    char path[512], name[64];
    int i;
    stats_t a = {0};
    uint32_t used = 0, k;
    for (i = 0; i < EN_NSTYLES; i++) {
        for (k = 0; k < 40; k++) {               /* a tune no clip has had yet */
            en_init();
            style(i);
            en_track(0, DEMO_SEED + (uint32_t)i * 7919u + k * 104729u);
            en_play(1);
            run(0.3, &a);
            if (!(used >> en_tune & 1u))
                break;
        }
        used |= 1u << en_tune;
        while (en_sec < 1)                       /* from the tune's first bar */
            run(0.05, &a);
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
    en_track(0, 0x53414C31u);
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
        run(40.0, &a);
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
        printf("%-18s %.1f ns/frame\n", en_style_name(k), best);
        if (best > worst)
            worst = best;
    }
    printf("worst preset %.1f ns/frame\n", worst);
    return 0;
}

static int levels(void)
{
    double lo = 99.0, hi = -99.0;
    int k, p, i;
    for (k = 0; k < EN_NSTYLES; k++) {
        stats_t a = {0};
        en_init();
        style(k);
        en_track(0, 0xA5u + (uint32_t)k);
        en_play(1);
        run(480.0, &a);
        printf("%-18s rms %6.1f dB  peak %5.1f dB  L-R %+4.1f dB  voices %2u  ", en_style_name(k), rms(&a), db(a.peak),
               10.0 * log10(a.l2 / a.r2), (unsigned)a.maxv);
        lo = fmin(lo, rms(&a));
        hi = fmax(hi, rms(&a));
        for (p = 0; p < 4; p++) {
            stats_t b = {0};
            en_init();
            style(k);
            for (i = 0; i < 4; i++)
                en_set(P_LEAD + i, i == p ? 0 : MIX_OFF);
            en_track(0, 0xA5u + (uint32_t)k);
            en_play(1);
            run(200.0, &b);
            printf(" %s %.1f", en_param_info(P_LEAD + p)->name, rms(&b));
        }
        printf("\n");
    }
    printf("spread %.1f dB\n", hi - lo);
    return 0;
}

static void checks(void)
{
    int i, k;
    for (i = 0; i < EN_NSTYLES; i++) {           /* every preset, four minutes */
        stats_t a = {0};
        uint32_t t0;
        en_init();
        style(i);
        en_track(0, 1000u + (uint32_t)i * 77u);
        en_play(1);
        t0 = en_tracks_played;
        run(240.0, &a);
        CHECK(a.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(db(a.peak) < -1.0, "%s: peak %.2f dBFS", en_style_name(i), db(a.peak));
        CHECK(rms(&a) > -30.0 && rms(&a) < -12.0, "%s: rms %.1f dB", en_style_name(i), rms(&a));
        CHECK(en_notes_played > 400u, "%s: %u notes", en_style_name(i), (unsigned)en_notes_played);
        run(150.0, &a);
        CHECK(en_tracks_played > t0, "%s: the first piece never ended", en_style_name(i));
        CHECK(strlen(en_style_name(i)) <= 16, "%s: too long a name", en_style_name(i));
    }
    for (k = 0; k < 4; k++) {                    /* each part of the mix, off: all four off is silence, one is not */
        stats_t a = {0}, b = {0};
        int j;
        en_init();
        style(0);
        for (j = 0; j < 4; j++)
            en_set(P_LEAD + j, j == k ? 0 : MIX_OFF);
        en_track(0, 42u);
        en_play(1);
        run(40.0, &a);
        CHECK(rms(&a) > -60.0, "part %d alone is silent (%.1f dB)", k, rms(&a));
        en_set(P_LEAD + k, MIX_OFF);
        run(6.0, &b);
        memset(&b, 0, sizeof b);
        run(4.0, &b);
        CHECK(b.peak < 2e-5, "all parts off: %.1f dB", db(b.peak));
    }
    {                                            /* a skip, resting, the keys, repeat */
        stats_t a = {0}, b = {0};
        uint32_t t0;
        en_init();
        style(3);
        en_play(1);
        run(20.0, &a);
        t0 = en_tracks_played;
        en_skip();
        run(4.0, &a);
        CHECK(en_tracks_played == t0 + 1, "skip: %u pieces", (unsigned)(en_tracks_played - t0));
        en_play(0);
        run(8.0, &a);
        memset(&b, 0, sizeof b);
        run(2.0, &b);
        CHECK(b.peak < 1e-4, "resting: %.1f dB", db(b.peak));
        for (k = 0; k <= 4; k++) {
            memset(&b, 0, sizeof b);
            en_set(P_KEYS, k);
            en_note(67, 100);
            run(0.5, &b);
            CHECK(rms(&b) > -50.0, "key sound %d: %.1f dB", k, rms(&b));
            en_note(67, 0);
            run(6.0, &b);
            memset(&b, 0, sizeof b);
            run(1.0, &b);
            CHECK(b.peak < 2e-4, "key sound %d stays on: %.1f dB", k, db(b.peak));
        }
        en_play(1);
        en_repeat(1);
        t0 = en_tracks_played;
        run(420.0, &a);
        CHECK(en_tracks_played == t0, "repeat: the piece ended");
        en_repeat(0);
        run(260.0, &a);
        CHECK(en_tracks_played > t0, "repeat off: the piece never ended");
        en_panic();
        en_play(0);
        run(6.0, &a);
        memset(&b, 0, sizeof b);
        run(1.0, &b);
        CHECK(b.peak < 1e-4, "panic: %.1f dB", db(b.peak));
    }
    for (k = 0; k < 4; k++) {                    /* the lengths come out about right */
        stats_t a = {0};
        static const int WANT[4] = {120, 180, 240, 300};
        en_init();
        style(0);
        en_set(P_LENGTH, k);
        en_track(0, 9u);
        run(0.02, &a);
        CHECK(abs((int)(en_track_len_ms / 1000u) - WANT[k]) < 50, "length %d: %u s", WANT[k], (unsigned)(en_track_len_ms / 1000u));
    }
    for (k = 0; k < P_NPARAMS; k++) {            /* every value has its words */
        const en_param_t *p = en_param_info(k);
        int v;
        for (v = p->lo; v <= p->hi; v++) {
            char t[32];
            memset(t, 'x', sizeof t);
            en_param_text(k, v, t);
            CHECK(memchr(t, 0, 12) != 0, "%s %d: too long a text", p->name, v);
        }
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "tunes"))
        return tunes(1) > 9999;
    if (argc > 3 && !strcmp(argv[1], "dump")) {
        show_drums = argc > 4 && atoi(argv[4]);
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0));
    }
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 5 && !strcmp(argv[1], "wav")) {
        stats_t a = {0};
        int p = argc > 6 ? atoi(argv[6]) : -1, i;
        en_init();
        style(atoi(argv[2]));
        for (i = 0; i < 4 && p >= 0; i++)
            en_set(P_LEAD + i, i == p ? 0 : MIX_OFF);
        en_track(0, (uint32_t)strtoul(argv[3], 0, 0));
        en_play(1);
        wav_open(argv[5]);
        run(atof(argv[4]), &a);
        wav_close();
        printf("%s: %s, %s; rms %.1f dB, peak %.1f dB\n", argv[5], en_title(en_tune), en_plan_text(), rms(&a), db(a.peak));
        return 0;
    }
    if (argc > 6 && !strcmp(argv[1], "voice")) {
        stats_t a = {0};
        en_init();
        style(0);
        en_play(0);
        run(0.05, &a);
        memset(&a, 0, sizeof a);
        wav_open(argv[6]);
        en_solo_voice(atoi(argv[2]), atoi(argv[3]), (float)atof(argv[4]), (float)atof(argv[5]));
        run(atof(argv[5]) + 1.5, &a);
        wav_close();
        printf("%s: rms %.1f dB, peak %.1f dB\n", argv[6], rms(&a), db(a.peak));
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "levels"))
        return levels();
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench();
    CHECK(tunes(0) == 0, "notes that do not fit their chords");
    checks();
    printf(fails ? "%d FAILED\n" : "all good\n", fails);
    return fails != 0;
}

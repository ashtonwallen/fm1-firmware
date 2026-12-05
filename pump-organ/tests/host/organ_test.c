/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * PUMP ORGAN: ashtonwallen, 2026 */
/* The instrument on the host: the pure parts (titles, the styles' recipes, the tunes' tables), the part-writing, and
 * the render: every style makes sound, nothing is NaN, the peaks stay under -1 dBFS over long runs, pieces move on,
 * a skip works, resting is silent, the keys play along, repeat holds, a part at Off is silent. Then the render's cost,
 * in ns a frame (the CPU check: compare with AMB-1's busiest piece), as each style is and with every stop drawn.
 *   organ_test                       the checks
 *   organ_test dump STYLE SEED BARS  what a piece plays, bar by bar (chords, bass, inner parts, tune), to read
 *   organ_test parts                 the part-writing check, with its faults printed
 *   organ_test demos DIR             the demo clips: NN-<style>.wav (20 s, settled) and 00-listen.wav (3 min) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "organ.h"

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

static void run(double sec, stats_t *s)
{
    static int32_t buf[512];
    uint32_t b, nb = (uint32_t)(sec * 44100.0 / 256.0), j;
    for (b = 0; b < nb; b++) {
        en_render(buf, 256, 4096);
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

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

/* ---- the dump: what each bar plays */
static const char *const ROLE[] = {"B", "i", "T", "P"};
static int last_bar = -1;
static char line[8192];
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void bar_line(int bar)
{
    if (bar != last_bar) {
        if (line[0])
            printf("%s\n", line);
        sprintf(line, "bar %3d |", bar);
        last_bar = bar;
    }
}
static void dbg_note(int bar, int tick, int note, int role, int dur)
{
    char t[64], nn[24];
    bar_line(bar);
    nname(note, nn);
    sprintf(t, " %s:%s@%d/%d", ROLE[role & 3], nn, tick, dur);
    if (strlen(line) + strlen(t) < sizeof line - 1)
        strcat(line, t);
}
static void dbg_chord(int bar, int tick, int root, uint16_t pcs)
{
    char t[80];
    int p, k;
    bar_line(bar);
    k = sprintf(t, " [%s@%d:", EN_NOTE_NAME[root], tick);
    for (p = 0; p < 12; p++)
        if (pcs >> p & 1u)
            k += sprintf(t + k, " %s", EN_NOTE_NAME[p]);
    sprintf(t + k, "]");
    if (strlen(line) + strlen(t) < sizeof line - 1)
        strcat(line, t);
}

/* ---- the four parts: every chord's notes, checked as a harmony teacher would (the singing school's open fifths
 * and parallels counted apart: they are the idiom) */
static uint16_t ch_now;
static int ch_root, sat_prev[4], sat_have, sat_print;
static int sat_n, sat_bad, sat_inc, sat_par, sat_cross, sat_open_n, sat_open_par, sat_leap;
static void chk_chord(int bar, int tick, int root, uint16_t pcs)
{
    (void)bar, (void)tick;
    ch_now = pcs;
    ch_root = root;
}
static void chk_satb(int bar, int tick, const int *v, int fl)
{
    int i, j, has_root = 0, has_third = 0, third_in = 0, p, open = fl & 1;
    if (fl & 2)                                  /* a new phrase, after a breath: no line to follow from */
        sat_have = 0;
    if (open)
        sat_open_n++;
    else
        sat_n++;
    for (p = 0; p < 12; p++)
        if (ch_now >> p & 1u)
            third_in |= ((p - ch_root + 12) % 12 == 3 || (p - ch_root + 12) % 12 == 4);
    for (i = 0; i < 4; i++) {
        int pp = v[i] % 12, rel = (pp - ch_root + 12) % 12;
        if (!(ch_now >> pp & 1u)) {
            sat_bad++;
            if (sat_print-- > 0)
                printf("  bar %d tick %d: part %d (%d) not in the chord\n", bar, tick, i, v[i]);
        }
        has_root |= rel == 0;
        has_third |= rel == 3 || rel == 4;
    }
    if (!open && (!has_root || (third_in && !has_third))) {
        sat_inc++;
        if (sat_print-- > 0)
            printf("  bar %d tick %d: incomplete chord %d %d %d %d\n", bar, tick, v[0], v[1], v[2], v[3]);
    }
    if (v[1] > v[0] || v[2] > v[1] || v[3] > v[2]) {
        sat_cross++;
        if (sat_print-- > 0)
            printf("  bar %d tick %d: crossed parts %d %d %d %d\n", bar, tick, v[0], v[1], v[2], v[3]);
    }
    if (sat_have) {
        for (i = 1; i < 3; i++)
            if (abs(v[i] - sat_prev[i]) > 7) {
                sat_leap++;
                if (sat_print-- > 0)
                    printf("  key %d bar %d tick %d: part %d leaps (%d %d %d %d -> %d %d %d %d)\n", (int)en_key, bar,
                           tick, i, sat_prev[0], sat_prev[1], sat_prev[2], sat_prev[3], v[0], v[1], v[2], v[3]);
            }
        for (i = 0; i < 4; i++)
            for (j = i + 1; j < 4; j++) {
                int a = v[i] - v[j], q = sat_prev[i] - sat_prev[j], mi = v[i] - sat_prev[i], mj = v[j] - sat_prev[j];
                if (a % 12 == q % 12 && (a % 12 == 0 || a % 12 == 7) && mi && mj && (mi > 0) == (mj > 0)) {
                    if (open) {
                        sat_open_par++;
                        continue;
                    }
                    sat_par++;
                    if (sat_print-- > 0)
                        printf("  key %d bar %d tick %d: parallel %s, parts %d and %d (%d %d %d %d -> %d %d %d %d)\n",
                               (int)en_key, bar, tick, a % 12 ? "fifths" : "octaves", i, j, sat_prev[0], sat_prev[1],
                               sat_prev[2], sat_prev[3], v[0], v[1], v[2], v[3]);
                }
            }
    }
    for (i = 0; i < 4; i++)
        sat_prev[i] = v[i];
    sat_have = 1;
}
static void parts_check(int verbose)
{
    static int32_t buf[512];
    int st, seed;
    en_dbg_chord = chk_chord;
    en_dbg_satb = chk_satb;
    sat_print = verbose ? 60 : 0;
    for (st = 0; st < EN_NSTYLES; st++) {
        int id = en_style_idiom(st);
        if (id != ID_HYMN && id != ID_SHAPE && id != ID_AMEN)
            continue;
        for (seed = 0; seed < 12; seed++) {
            uint32_t tp0;
            en_init();
            style(st);
            en_set(P_LENGTH, 0);
            en_track(0, 0x5A7Bu + (uint32_t)seed * 7919u);
            en_play(1);
            sat_have = 0;
            en_render(buf, 256, 4096);
            tp0 = en_tracks_played;
            while (en_tracks_played == tp0)
                en_render(buf, 256, 4096);
        }
    }
    en_dbg_chord = 0;
    en_dbg_satb = 0;
    printf("parts: %d chords; %d notes outside the chord, %d without root or third, %d parallels, %d crossings, "
           "%d inner leaps over a fifth; open (shape note) %d chords, %d parallels\n",
           sat_n, sat_bad, sat_inc, sat_par, sat_cross, sat_leap, sat_open_n, sat_open_par);
}

static int dump(int st, uint32_t seed, int bars)
{
    stats_t a = {0};
    char t[32];
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_init();
    style(st);
    en_set(P_LENGTH, 1);
    en_track(0, seed);
    en_play(1);
    run(0.05, &a);
    en_title(en_track_seed, en_idiom, t);
    printf("# %s: '%s', %s in %s %s, %d/4, %d bpm\n", en_style_name(st), t, en_idiom_name(en_idiom),
           EN_NOTE_NAME[en_key], en_mode_name(en_mode), en_meter, en_bpm);
    {
        uint32_t tp0 = en_tracks_played;
        while (last_bar < bars && en_tracks_played == tp0)
            run(1.0, &a);
    }
    if (line[0])
        printf("%s\n", line);
    printf("# peak %.1f dB, rms %.1f dB, max voices %u, length %u s\n", db(a.peak), rms(&a), (unsigned)a.maxv,
           (unsigned)(en_track_len_ms / 1000u));
    return 0;
}

/* the demo clips: 20 s of every style (its number in the name) and 00-listen.wav, three minutes of the default
 * style from power-on */
static int demos(const char *dir)
{
    char path[512], name[64];
    int i, k;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        en_init();
        style(i);
        en_track(0, 0x504D0000u + (uint32_t)i * 7919u);
        en_play(1);
        run(26.0, &a);                           /* past the giving out, into a verse */
        {
            const char *sn = en_style_name(i);
            int j = 0;
            for (k = 0; sn[k] && j < 63; k++)
                if (sn[k] == ' ')
                    name[j++] = '-';
                else if (sn[k] != 39 && sn[k] != ',')
                    name[j++] = sn[k];
            name[j] = 0;
        }
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &a);
        wav_close();
        printf("%s\n", path);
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

int main(int argc, char **argv)
{
    int i;
    char t[32], u[32];
    if (argc > 4 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), atoi(argv[4]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 1 && !strcmp(argv[1], "parts")) {
        parts_check(1);
        return 0;
    }
    /* the pure parts */
    for (i = 0; i < 3000; i++) {
        en_title(en_track_rand(1234u, (uint32_t)i), i % ID_N, t);
        CHECK(strlen(t) > 3 && strlen(t) < 28, "title %d: '%s'", i, t);
    }
    en_title(42u, ID_HYMN, t);
    en_title(42u, ID_HYMN, u);
    CHECK(!strcmp(t, u), "the same seed, the same title");
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "style name %s too long", en_style_name(i));
        for (k = 0; k < i; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "style name %s twice", en_style_name(i));
    }
    CHECK(en_mix_gain(0) == 0.0f, "mix off");
    CHECK(fabs(en_mix_gain(MIX_DEF) - 1.0f) < 1e-4, "mix default unity");
    CHECK(fabs(db(en_mix_gain(100)) - 6.0) < 0.3, "mix top +6 dB: %.2f", db(en_mix_gain(100)));
    /* the tunes' tables: every phrase parses, fills whole bars, in range; the hymns' outer parts without parallels */
    {
        int n = en_dbg_phrases(), kind, meter, e, par, c;
        CHECK(n > 20, "phrases: %d", n);
        for (i = 0; i < n; i++) {
            c = en_dbg_phrase(i, &kind, &meter, &e, &par);
            CHECK(c > 0, "phrase %d: %d", i, c);
            if (c <= 0)
                continue;
            CHECK(e % (meter * 2) == 0, "phrase %d (kind %d): %d eighths in %d/4", i, kind, e, meter);
            CHECK(kind == 1 || par == 0, "phrase %d (kind %d): %d outer parallels", i, kind, par);
        }
    }
    /* the part-writing: in the chord, complete, no parallels, no crossed parts, no wild leaps in the inner parts */
    parts_check(0);
    CHECK(sat_n > 1000 && sat_bad == 0 && sat_inc == 0 && sat_par == 0 && sat_cross == 0, "part-writing");
    CHECK(sat_leap * 50 < sat_n, "inner parts leap too often: %d", sat_leap);
    CHECK(sat_open_n > 300 && sat_cross == 0, "shape note");
    /* every style: sound within seconds, bounded over a long run, pieces move on */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, b = {0}, c = {0};
        uint32_t tr0;
        en_init();
        style(i);
        en_set(P_LENGTH, 0);                     /* two-minute pieces: several in the run */
        en_track((uint32_t)i * 10u, 0xC0FFEEu + (uint32_t)i);
        en_play(1);
        run(5.0, &c);
        run(55.0, &a);
        tr0 = en_tracks_played;
        run(480.0, &b);
        printf("%-16s first 5 s rms %5.1f; first minute rms %5.1f dB peak %5.1f dB; next 8 min peak %5.1f dB, rms "
               "%5.1f dB, pieces %u, voices %u\n",
               en_style_name(i), rms(&c), rms(&a), db(a.peak), db(b.peak), rms(&b), (unsigned)(en_tracks_played - tr0),
               (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(rms(&c) > -45.0, "%s: silent at the start", en_style_name(i));
        CHECK(rms(&a) > -32.0, "%s: too quiet", en_style_name(i));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
        CHECK(en_tracks_played - tr0 >= 2, "%s: pieces did not move on", en_style_name(i));
    }
    /* the extremes: everything up (the mix at +6 dB too), then down */
    {
        stats_t a = {0};
        int k;
        for (i = 0; i < EN_NSTYLES; i += 4) {
            en_init();
            style(i);
            for (k = 0; k < P_NPARAMS; k++)
                if (k != P_TEMPO && k != P_LENGTH)
                    en_set(k, en_param_info(k)->hi);
            en_play(1);
            memset(&a, 0, sizeof a);
            run(300.0, &a);
            printf("everything up (%s): peak %.1f dB rms %.1f dB voices %u\n", en_style_name(i), db(a.peak), rms(&a),
                   a.maxv);
            CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything up: peak %.1f", db(a.peak));
        }
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(120.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -50.0, "everything down still plays: %.1f", db(a.peak));
    }
    /* the mix: each part off in turn still plays; everything off is silent */
    {
        int k;
        for (k = P_TUNE; k <= P_AIR; k++) {
            stats_t a = {0};
            en_init();
            style(0);
            en_set(k, 0);
            en_play(1);
            run(30.0, &a);
            CHECK(rms(&a) > -40.0, "mix: %s off, the rest silent", en_param_info(k)->name);
        }
        {
            stats_t a = {0};
            en_init();
            style(0);
            for (k = P_TUNE; k <= P_AIR; k++)
                en_set(k, 0);
            en_play(1);
            run(30.0, &a);
            CHECK(db(a.peak) < -80.0, "mix: all off, peak %.1f dB", db(a.peak));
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
        run(8.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(8.0, &b);
        CHECK(rms(&b) > -45.0, "resumed: rms %.1f", rms(&b));
    }
    /* the keys play along */
    {
        stats_t a = {0};
        en_init();
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        en_note(60, 100);
        run(0.8, &a);
        en_note(60, 0);
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
    }
    /* repeat: the piece plays on */
    {
        stats_t a = {0};
        uint32_t no;
        int s;
        for (s = 0; s < EN_NSTYLES; s += 3) {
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
    /* the cost: ns a frame, each style as it is, then each with every stop drawn and the room full */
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
                if (pass) {
                    en_set(P_STOPS, EN_NREG - 1);
                    en_set(P_COUPLER, 1);
                    en_set(P_SUB, 1);
                    en_set(P_TREM, 100);
                }
                en_play(1);
                for (b = 0; b < 4000; b++)
                    en_render(buf, 256, 4096);
                t0 = now();
                for (b = 0; b < 12000; b++) {
                    en_render(buf, 256, 4096);
                    mv = en_voices > mv ? en_voices : mv;
                }
                dt = (now() - t0) / (12000.0 * 256.0) * 1e9;
                printf("  %-16s%s %.1f ns/frame, %d voices at most\n", en_style_name(i), pass ? " full organ:" : "", dt,
                       mv);
                if (dt > worst)
                    worst = dt, wi = i + pass * 100;
            }
        printf("render: busiest %s%s %.1f ns/frame\n", en_style_name(wi % 100), wi >= 100 ? " (full organ)" : "",
               worst);
        {                                        /* every voice held at once, full organ (the worst moment) */
            double t0, dt;
            int b, n;
            en_init();
            en_set(P_STOPS, EN_NREG - 1);
            en_set(P_COUPLER, 1);
            en_set(P_TREM, 100);
            en_play(0);
            for (b = 0; b < 200; b++)
                en_render(buf, 256, 4096);
            for (n = 0; n < 14; n++)
                en_note(40 + n * 3, 90);
            t0 = now();
            for (b = 0; b < 400; b++)
                en_render(buf, 256, 4096);
            dt = (now() - t0) / (400.0 * 256.0) * 1e9;
            printf("render: every voice held, full organ %.1f ns/frame\n", dt);
        }
    }
    printf(fails ? "organ_test: %d FAILED\n" : "organ_test: all passed\n", fails);
    return fails != 0;
}

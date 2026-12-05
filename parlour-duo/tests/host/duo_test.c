/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * PARLOUR DUO: ashtonwallen, 2026 */
/* The instrument on the host: the pure parts (titles, the styles' recipes) and the render: every style makes sound,
 * nothing is NaN, the peaks stay under -1 dBFS over long runs, pieces move on, the two trade, a skip works, resting
 * is silent, the keys play along, repeat holds, each part of the mix off is silent. Then the render's cost, in ns a
 * frame (the CPU check: compare with AMB-1's busiest piece).
 *   duo_test                       the checks
 *   duo_test dump STYLE SEED       what a piece plays, bar by bar: chords [..], P piano (B bass, C chords, a
 *                                  arpeggio, M melody, F answers), c cello (S singing, L bass line, Z pizzicato)
 *   duo_test notes STYLE N         every note of N pieces against its chord: the clashes counted
 *   duo_test demos DIR             the demo clips: NN-<style>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   duo_test wav STYLE SEED SEC FILE [CELLO PIANO BASS ROOM]   a piece, with a mix
 *   duo_test levels                each style's level, and each part's, over a few minutes */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "duo.h"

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
static void mix(int c, int p, int b, int r)
{
    en_set(P_MCELLO, c);
    en_set(P_MPIANO, p);
    en_set(P_MBASS, b);
    en_set(P_MROOM, r);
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
static const char *const ROLE[] = {"PB", "PC", "Pa", "PM", "PF", "cS", "cL", "cZ", "k"};
static int last_bar = -1;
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
        sprintf(line, "bar %3d |", bar);
        last_bar = bar;
    }
}
static int show_acc = 1;
static void dbg_note(int bar, int tick, int note, float vel, int role, int dur)
{
    char t[64], nn[24];
    newbar(bar);
    if (!show_acc && (role == R_CHORD || role == R_ARP))
        return;
    nname(note, nn);
    sprintf(t, " %s:%s@%d/%d(%.2f)", ROLE[role], nn, tick, dur, (double)vel);
    if (strlen(line) + strlen(t) < sizeof line - 1)
        strcat(line, t);
}
static void dbg_chord(int bar, int tick, int root, uint16_t pcs)
{
    char t[64];
    int p, k;
    newbar(bar);
    k = sprintf(t, " [%s@%d:", EN_NOTE_NAME[root], tick);
    for (p = 0; p < 12; p++)
        if (pcs >> p & 1u)
            k += sprintf(t + k, " %s", EN_NOTE_NAME[p]);
    sprintf(t + k, "]");
    strcat(line, t);
}
static void dbg_phrase(int bar, int lead, int job, int what)
{
    static const char *const J[] = {"sings", "bass line", "pizzicato", "rests"};
    (void)what;
    flush_bar();
    last_bar = -1;
    printf("  -- bar %d: %s leads, the cello %s\n", bar, lead == LEAD_PIANO ? "PIANO" : "CELLO", J[job & 3]);
}

static void start(int st, uint32_t seed)
{
    en_init();
    style(st);
    en_set(P_LENGTH, 1);
    en_track(0, seed);
    en_play(1);
}

static int dump(int st, uint32_t seed)
{
    stats_t a = {0};
    char t[32];
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_phrase = dbg_phrase;
    start(st, seed);
    run(0.05, &a);
    en_title(en_track_seed, en_idiom, t);
    printf("# %s: '%s', %s in %s %s, %d/%d, %d bpm\n", en_style_name(st), t, en_idiom_name(en_idiom),
           EN_NOTE_NAME[en_key], en_mode_name(en_mode), en_compound ? en_meter * 3 : en_meter, en_compound ? 8 : 4,
           en_bpm);
    {
        uint32_t tp0 = en_tracks_played;
        while (en_tracks_played == tp0)
            run(1.0, &a);
    }
    flush_bar();
    printf("# peak %.1f dB, max voices %u, length %u s\n", db(a.peak), (unsigned)a.maxv,
           (unsigned)(en_track_len_ms / 1000u));
    return 0;
}

/* ---- the notes against the chords: what a teacher would circle. A cello or melody note on a strong beat, long,
 * outside the chord and not its ninth; a semitone against a held chord note */
static uint16_t cur_pcs, ch_pcs2[2];
static int cur_root, n_mel, n_bad, n_print, ch_bar = -1, ch_tick2[2], ch_root2[2], ch_n;
static void chk_chord(int bar, int tick, int root, uint16_t pcs)   /* a bar's harmonies (two at most) */
{
    if (bar != ch_bar)
        ch_bar = bar, ch_n = 0;
    if (ch_n < 2) {
        ch_tick2[ch_n] = tick;
        ch_root2[ch_n] = root;
        ch_pcs2[ch_n++] = pcs;
    }
}
static void chk_note(int bar, int tick, int note, float vel, int role, int dur)
{
    int p = note % 12;
    (void)vel;
    if (bar == ch_bar && ch_n) {                 /* the harmony at the note's tick */
        int k = ch_n == 2 && tick >= ch_tick2[1];
        cur_pcs = ch_pcs2[k];
        cur_root = ch_root2[k];
    }
    if (role != R_MEL && role != R_CMEL && role != R_CBASS && role != R_PIZZ)
        return;
    n_mel++;
    if (dur >= 18 && tick % 12 == 0 && !(cur_pcs >> p & 1u) && p != (cur_root + 2) % 12) {
        n_bad++;
        if (n_print-- > 0)
            printf("  bar %d tick %d: %s %d (len %d) outside the chord (root %s)\n", bar, tick, ROLE[role], note, dur,
                   EN_NOTE_NAME[cur_root]);
    }
}
static void notes_check(int st, int pieces, int verbose)
{
    int k;
    en_dbg_note = chk_note;
    en_dbg_chord = chk_chord;
    n_print = verbose ? 30 : 0;
    for (k = 0; k < pieces; k++) {
        stats_t a = {0};
        uint32_t tp0;
        start(st, 0x1234u + (uint32_t)k * 7717u);
        run(0.05, &a);
        tp0 = en_tracks_played;
        while (en_tracks_played == tp0)
            run(2.0, &a);
    }
    en_dbg_note = 0;
    en_dbg_chord = 0;
}

static void fname(int i, char *name)             /* a file name: spaces to dashes, no punctuation */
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
static int demos(const char *dir)
{
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        en_init();
        style(i);
        en_track(0, 0xD0E70000u + (uint32_t)i * 7919u);
        en_play(1);
        run(30.0, &a);                           /* past the opening */
        fname(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &a);
        wav_close();
        printf("%s\n", path);
    }
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    en_init();
    style(0);
    en_track(0, 0x4455454Fu);
    en_play(1);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (peak %.1f dB)\n", path, db(a.peak));
    return 0;
}

static int wavfile(int st, uint32_t seed, double sec, const char *path, int argc, char **argv)
{
    stats_t a = {0};
    start(st, seed);
    if (argc >= 10)
        mix(atoi(argv[6]), atoi(argv[7]), atoi(argv[8]), atoi(argv[9]));
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s: peak %.1f dB, rms %.1f dB\n", path, db(a.peak), rms(&a));
    return 0;
}

static void levels(void)
{
    int i, p;
    for (i = 0; i < EN_NSTYLES; i++) {
        double part[5];
        for (p = 0; p < 5; p++) {
            stats_t a = {0};
            start(i, 0x77u + (uint32_t)i);
            if (p < 4)
                mix(p == 0 ? 70 : 0, p == 1 ? 70 : 0, p == 2 ? 70 : 0, p == 3 ? 70 : 0);
            run(150.0, &a);
            part[p] = p == 4 ? db(a.peak) : rms(&a);
            if (p == 4)
                part[4] = rms(&a), printf("%-16s all %5.1f dB rms (peak %5.1f)", en_style_name(i), rms(&a), db(a.peak));
        }
        printf("  cello %5.1f  piano %5.1f  bass %5.1f  room-only %5.1f\n", part[0], part[1], part[2], part[3]);
    }
}

int main(int argc, char **argv)
{
    int i;
    char t[32], u[32];
    if (argc > 3 && !strcmp(argv[1], "dump")) {
        show_acc = argc > 4 ? atoi(argv[4]) : 1;
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0));
    }
    if (argc > 3 && !strcmp(argv[1], "notes")) {
        notes_check(atoi(argv[2]), atoi(argv[3]), 1);
        printf("%d melody and bass notes, %d long strong ones outside the chord\n", n_mel, n_bad);
        return 0;
    }
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 5 && !strcmp(argv[1], "wav"))
        return wavfile(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), atof(argv[4]), argv[5], argc, argv);
    if (argc > 1 && !strcmp(argv[1], "levels")) {
        levels();
        return 0;
    }
    /* the pure parts */
    for (i = 0; i < 3000; i++) {
        en_title(en_track_rand(1234u, (uint32_t)i), i % ID_N, t);
        CHECK(strlen(t) > 3 && strlen(t) < 28, "title %d: '%s'", i, t);
    }
    en_title(42u, ID_ELEGY, t);
    en_title(42u, ID_ELEGY, u);
    CHECK(!strcmp(t, u), "the same seed, the same title");
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "style name %s too long", en_style_name(i));
    }
    {
        char b[16];
        en_param_text(P_MCELLO, 70, b);
        CHECK(!strcmp(b, "0 dB"), "mix 70: '%s'", b);
        en_param_text(P_MCELLO, 100, b);
        CHECK(!strcmp(b, "+6 dB"), "mix 100: '%s'", b);
        en_param_text(P_MCELLO, 0, b);
        CHECK(!strcmp(b, "Off"), "mix 0: '%s'", b);
    }
    /* the notes fit: long notes on strong beats are chord notes (or a ninth), every style, several pieces */
    for (i = 0; i < EN_NSTYLES; i++) {
        int m0 = n_mel, b0 = n_bad;
        notes_check(i, 4, 0);
        printf("%-16s %d notes, %d long strong ones outside the chord\n", en_style_name(i), n_mel - m0, n_bad - b0);
        CHECK(n_bad - b0 <= (n_mel - m0) / 50, "%s: %d notes outside the chord", en_style_name(i), n_bad - b0);
    }
    /* every style: sound within seconds, bounded over a long run, pieces move on, the cello plays, the two trade */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, b = {0};
        uint32_t tr0, c0;
        int pianos = 0, k;
        en_init();
        style(i);
        en_set(P_LENGTH, 0);                     /* two-minute pieces: several in the run */
        en_track((uint32_t)i * 10u, 0xC0FFEEu + (uint32_t)i);
        en_play(1);
        run(60.0, &a);
        tr0 = en_tracks_played;
        c0 = en_cello_notes;
        for (k = 0; k < 480; k++) {
            run(1.0, &b);
            pianos += en_lead == LEAD_PIANO;
        }
        printf("%-16s first minute rms %5.1f dB peak %5.1f dB; next 8 min peak %5.1f dB, rms %5.1f dB, pieces %u, "
               "voices %u, cello notes %u, piano leads %d s\n",
               en_style_name(i), rms(&a), db(a.peak), db(b.peak), rms(&b), (unsigned)(en_tracks_played - tr0),
               (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv), (unsigned)(en_cello_notes - c0), pianos);
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(rms(&a) > -36.0, "%s: too quiet", en_style_name(i));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
        CHECK(en_tracks_played - tr0 >= 2, "%s: pieces did not move on", en_style_name(i));
        CHECK(en_cello_notes - c0 > 100, "%s: the cello hardly played", en_style_name(i));
        CHECK(pianos > 5, "%s: the piano never took a verse", en_style_name(i));
    }
    /* the extremes: everything up, then down */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(1);
        for (k = 0; k < P_NPARAMS; k++)
            if (k != P_LENGTH)
                en_set(k, en_param_info(k)->hi);
        en_play(1);
        run(300.0, &a);
        printf("everything up: peak %.1f dB rms %.1f dB voices %u\n", db(a.peak), rms(&a), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything up: peak %.1f", db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        mix(70, 70, 70, 70);
        memset(&a, 0, sizeof a);
        run(120.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -50.0, "everything down still plays: %.1f", db(a.peak));
    }
    /* the mix: each part off is silent (the rest off too: nothing left), and off with the rest on still plays */
    {
        static const char *const PART[4] = {"cello", "piano", "bass", "room"};
        int p;
        for (p = 0; p < 3; p++) {
            stats_t a = {0}, b = {0};
            start(p == 1 ? 0 : 2, 0x5151u);
            en_set(P_TRADE, 100);
            mix(p == 0 ? 70 : 0, p == 1 ? 70 : 0, p == 2 ? 70 : 0, 0);
            run(150.0, &a);
            start(p == 1 ? 0 : 2, 0x5151u);
            en_set(P_TRADE, 100);
            mix(p == 0 ? 0 : 70, p == 1 ? 0 : 70, p == 2 ? 0 : 70, 70);
            run(150.0, &b);
            printf("mix: only the %s %.1f dB rms; all but the %s %.1f dB rms\n", PART[p], rms(&a), PART[p], rms(&b));
            CHECK(rms(&a) > -50.0 && rms(&b) > -45.0, "mix %s", PART[p]);
        }
        {
            stats_t a = {0};
            start(0, 0x5151u);
            mix(0, 0, 0, 100);
            run(60.0, &a);
            printf("mix: everything off but the room %.1f dB peak\n", db(a.peak));
            CHECK(db(a.peak) < -36.0, "the room alone is only its air: %.1f", db(a.peak));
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
        CHECK(rms(&b) > -45.0, "resumed: rms %.1f", rms(&b));
    }
    /* the keys play along on the cello */
    {
        stats_t a = {0};
        en_init();
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        en_note(57, 100);
        run(1.0, &a);
        en_note(57, 0);
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
        run(2.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "the key let go: peak %.1f dB", db(a.peak));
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
    /* the cost: ns a frame, each style as it is, then each with Density full */
    {
        static int32_t buf[512];
        double worst = 0.0;
        int wi = 0, pass;
        for (pass = 0; pass < 2; pass++)
            for (i = 0; i < EN_NSTYLES; i++) {
                double best = 1e9;
                int b, mv = 0, r;
                en_init();
                style(i);
                en_track(0, 0xBEEF00u + (uint32_t)i);
                if (pass)
                    en_set(P_DENSITY, 100);
                en_play(1);
                for (b = 0; b < 4000; b++)
                    en_render(buf, 256, 4096);
                for (r = 0; r < 3; r++) {
                    double t0 = now(), dt;
                    for (b = 0; b < 4000; b++) {
                        en_render(buf, 256, 4096);
                        mv = en_voices > mv ? en_voices : mv;
                    }
                    dt = (now() - t0) / (4000.0 * 256.0) * 1e9;
                    best = dt < best ? dt : best;
                }
                printf("  %-16s%s %.1f ns/frame, %d voices at most\n", en_style_name(i), pass ? " dense:" : "", best, mv);
                if (best > worst)
                    worst = best, wi = i + pass * 100;
            }
        printf("render: busiest %s%s %.1f ns/frame\n", en_style_name(wi % 100), wi >= 100 ? " (dense)" : "", worst);
    }
    printf(fails ? "duo_test: %d FAILED\n" : "duo_test: all passed\n", fails);
    return fails != 0;
}

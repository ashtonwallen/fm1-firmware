/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LONG STRAIGHT ROAD: ashtonwallen, 2026 */
/* The instrument on the host: the written music (every bar adds up, every note fits), every preset (sound, levels,
 * peaks), the controls, each mix part off, hold, and the render's cost.
 *   road_test                             all the checks
 *   road_test songs                       only the written music, with each line's range
 *   road_test levels [SEC]                each preset's loudness and peak (default 600 s)
 *   road_test bench                       the cost of a frame, each preset at its fullest
 *   road_test parts                       each mix part's level alone, each preset in its lift
 *   road_test lengths                     how long the pieces run at each Length, in minutes
 *   road_test dump PRESET SEED [DRUMS]    what a piece plays, bar by bar (equal bars folded)
 *   road_test plan PRESET SEED            only its parts, with their times
 *   road_test wav PRESET SEED SEC FILE [PART] [SKIP]   PART 0-3 alone (guitar, keys, bass, drums), -1 all; from SKIP s
 *   road_test role R PRESET SEED SEC FILE [SKIP]   one role alone (road.h's R_*: 0 chime, 1 lead, 3 organ, 4 sequencer,
 *                                         5 tune, 6 bass, 7 drums), from the first lift or from SKIP s
 *   road_test demos DIR                   the demo clips: 00-listen.wav (3 min) and NN-<preset>.wav (20 s) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "road.h"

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
    uint32_t n, nan;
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
        for (j = 0; s && j < 512; j++) {
            double v = (double)buf[j] / 8388608.0;
            if (v != v)
                s->nan++;
            if (fabs(v) > s->peak)
                s->peak = fabs(v);
            s->sum2 += v * v;
            s->n++;
        }
        if (wav) {
            int16_t o[512];
            for (j = 0; j < 512; j++)
                o[j] = (int16_t)(buf[j] >> 8);
            fwrite(o, 2, 512, wav);
            wav_n += 256u;
        }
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
static void start(int st, uint32_t seed)
{
    en_init();
    style(st);
    en_track(0, seed);
    en_play(1);
}

/* ---- the dump: what each bar plays; a part's line is printed when it changes */
static const char *const ROLE[R_N] = {"gtr", "LEAD", "harm", "organ", "seq", "TUNE", "bass", "drum", "keys"};
static int show_drums, last_bar = -1, only_plan;
static char rl[R_N][600], rp[R_N][600], head[300];
static double bar_t;
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void flush_bar(void)
{
    int r;
    if (last_bar < 0)
        return;
    if (head[0])
        printf("%s", head);
    for (r = 0; r < R_N && !only_plan; r++) {
        if (r == R_DRUM && !show_drums)
            continue;
        if (strcmp(rl[r], rp[r]) && rl[r][0])
            printf("  %3d %-5s%s\n", last_bar + 1, ROLE[r], rl[r]);
        else if (rp[r][0] && !rl[r][0] && (r == R_LEAD || r == R_TUNE))
            printf("  %3d %-5s -\n", last_bar + 1, ROLE[r]);
        strcpy(rp[r], rl[r]);
        rl[r][0] = 0;
    }
    head[0] = 0;
}
static void newbar(int bar)
{
    if (bar != last_bar) {
        flush_bar();
        last_bar = bar;
        bar_t = en_track_ms * 0.001;
    }
}
static void dbg_note(int bar, int step, int note, float vel, int role, int len)
{
    char t[40], nn[16];
    (void)vel;
    newbar(bar);
    if (role == R_DRUM) {
        sprintf(t, " %c%d", note, step);
    } else {
        nname(note, nn);
        if (role == R_ORGAN || role == R_SEQ || role == R_CHIME || role == R_BASS)
            sprintf(t, " %s", nn);
        else
            sprintf(t, " %s@%d/%d", nn, step, len);
    }
    if (strlen(rl[role]) + strlen(t) < sizeof rl[0] - 1)
        strcat(rl[role], t);
}
static void dbg_chord(int bar, const char *name, int root, uint16_t pcs)
{
    (void)root, (void)pcs;
    newbar(bar);
    if (!only_plan)
        sprintf(head + strlen(head), "%4d [%s]\n", bar + 1, name);
}
static void dbg_mark(int bar, int part, int section, int unit, const char *what)
{
    newbar(bar);
    sprintf(head + strlen(head), "%d:%02d bar %d part %d.%d <%s>%s%s%s%s%s%s%s%s %s\n", (int)(en_track_ms / 60000u), (int)(en_track_ms / 1000u % 60u),
            bar + 1, part + 1, unit + 1, en_section_name(section), en_layer[0] ? " drums" : "", en_layer[1] ? " bass" : "",
            en_layer[2] ? " guitar" : "", en_layer[3] ? " organ" : "", en_layer[4] ? " seq" : "", en_layer[5] ? " LEAD" : "",
            en_layer[6] ? " TUNE" : "", en_layer[7] ? " ride" : "", part == 0 && unit == 0 ? what : "");
}
static int dump(int st, uint32_t seed, int plan)
{
    uint32_t tp;
    only_plan = plan;
    en_dbg_fast = 1;
    start(st, seed);
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_mark = dbg_mark;
    run(0.01, 0);
    printf("# %s: '%s' in %s%s, %d BPM\n", en_style_name(st), en_title(en_song), EN_NOTE_NAME[en_key], en_minor ? " minor" : "", en_bpm);
    tp = en_tracks_played;
    while (en_tracks_played == tp)
        run(0.5, 0);
    flush_bar();
    return 0;
}

static void fname(int i, char *name)
{
    const char *sn = en_style_name(i);
    int j = 0, k;
    for (k = 0; sn[k] && j < 63; k++)
        if (sn[k] == ' ')
            name[j++] = '-';
        else if (sn[k] != 39)
            name[j++] = sn[k];
    name[j] = 0;
}
static int demos(const char *dir)
{
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        double t = 0.0;
        start(i, 0x5A110000u + (uint32_t)i * 7919u);
        while (!(en_section == S_TUNE && (en_layer[LY_LEAD] || en_layer[LY_TUNE]) && t > 100.0) && t < 400.0) {
            run(0.25, &a);                       /* into its first tune */
            t += 0.25;
        }
        fname(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &a);
        wav_close();
        printf("%s: '%s' from %d:%02d\n", path, en_title(en_song), (int)t / 60, (int)t % 60);
    }
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    start(0, 0x4C535231u);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s: '%s'\n", path, en_title(en_song));
    return 0;
}

static void levels(double sec)
{
    int i;
    double lo = 0.0, hi = -99.0;
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, t;
        int s, k;
        double d;
        memset(&t, 0, sizeof t);
        for (s = 0; s < 3; s++) {
            start(i, 0xC0FFEEu + (uint32_t)(i * 31 + s));
            en_set(P_LENGTH, 0);
            run(60.0, 0);
            for (k = 0; k < 4; k++) {
                run(sec / 24.0, &a);
                run(sec / 24.0, 0);
            }
        }
        d = rms(&a);
        printf("%-16s rms %6.1f dB  peak %5.1f dB\n", en_style_name(i), d, db(a.peak));
        CHECK(a.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(db(a.peak) < -1.0, "%s: peak %.2f dB", en_style_name(i), db(a.peak));
        CHECK(d > -32.0, "%s: too quiet", en_style_name(i));
        lo = d < lo ? d : lo;
        hi = d > hi ? d : hi;
    }
    printf("spread %.1f dB\n", hi - lo);
    CHECK(hi - lo < 4.0, "the presets are %.1f dB apart", hi - lo);
}
static void bench(void)
{
    int i, r;
    double worst = 0.0;
    for (i = 0; i < EN_NSTYLES; i++) {
        double best = 1e9;
        for (r = 0; r < 3; r++) {
            double t0, t;
            int k;
            start(i, 77u + (uint32_t)r);
            run(1.0, 0);
            for (k = 0; k < 9; k++) {            /* on to its first lift: everyone playing */
                if (en_section == S_LIFT)
                    break;
                en_on();
                run(2.5, 0);
            }
            run(4.0, 0);
            t0 = now();
            run(20.0, 0);
            t = (now() - t0) / (20.0 * 44100.0) * 1e9;
            best = t < best ? t : best;
        }
        printf("%-16s %.1f ns/frame\n", en_style_name(i), best);
        worst = best > worst ? best : worst;
    }
    printf("busiest %.1f ns/frame\n", worst);
}
static double part_rms(int st, int part, int all_off_but)
{
    stats_t a = {0};
    int k;
    start(st, 4242u);
    for (k = 0; k < 4; k++)
        en_set(P_GUITAR + k, all_off_but ? (k == part ? 0 : MIX_OFF) : (k == part ? MIX_OFF : 0));
    run(1.0, 0);
    for (k = 0; k < 9 && en_section != S_LIFT; k++) {
        en_on();
        run(2.5, 0);
    }
    run(4.0, 0);
    run(15.0, &a);
    return rms(&a);
}

int main(int argc, char **argv)
{
    int i;
    const char *cmd = argc > 1 ? argv[1] : "";
    if (argc > 3 && (!strcmp(cmd, "dump") || !strcmp(cmd, "plan"))) {
        show_drums = argc > 4 && atoi(argv[4]);
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), cmd[0] == 'p');
    }
    if (argc > 2 && !strcmp(cmd, "demos"))
        return demos(argv[2]);
    if (argc > 5 && !strcmp(cmd, "wav")) {
        stats_t a = {0};
        int p = argc > 6 ? atoi(argv[6]) : -1, k;
        start(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0));
        for (k = 0; k < 4 && p >= 0; k++)
            en_set(P_GUITAR + k, k == p ? 0 : MIX_OFF);
        if (argc > 7)
            run(atof(argv[7]), 0);
        wav_open(argv[5]);
        run(atof(argv[4]), &a);
        wav_close();
        printf("peak %.1f dB rms %.1f dB\n", db(a.peak), rms(&a));
        return 0;
    }
    if (argc > 6 && !strcmp(cmd, "role")) {
        stats_t a = {0};
        int k;
        en_dbg_only = atoi(argv[2]);
        start(atoi(argv[3]), (uint32_t)strtoul(argv[4], 0, 0));
        if (argc > 7) {
            run(atof(argv[7]), 0);
        } else {
            run(1.0, 0);
            for (k = 0; k < 30 && en_section != S_LIFT; k++) {
                en_on();
                run(2.7, 0);
            }
        }
        wav_open(argv[6]);
        run(atof(argv[5]), &a);
        wav_close();
        printf("role %s, %s: '%s' %s: peak %.1f dB rms %.1f dB\n", argv[2], en_style_name(atoi(argv[3])), en_title(en_song), en_section_name(en_section),
               db(a.peak), rms(&a));
        return 0;
    }
    if (!strcmp(cmd, "songs"))
        return en_check_songs(1) ? 1 : 0;
    if (!strcmp(cmd, "levels")) {
        levels(argc > 2 ? atof(argv[2]) : 600.0);
        return fails != 0;
    }
    if (!strcmp(cmd, "bench")) {
        bench();
        return 0;
    }
    if (!strcmp(cmd, "lengths")) {               /* each preset's pieces at each Length, minutes */
        int l, k;
        en_dbg_fast = 1;
        for (i = 0; i < EN_NSTYLES; i++) {
            printf("%-16s", en_style_name(i));
            for (l = 0; l < 5; l++) {
                double lo = 99.0, hi = 0.0;
                for (k = 0; k < 12; k++) {
                    double m;
                    start(i, 1000u + (uint32_t)(k * 77));
                    en_set(P_LENGTH, l);
                    run(0.02, 0);
                    en_track(1, 1000u + (uint32_t)(k * 77));
                    run(0.02, 0);
                    m = en_track_len_ms / 60000.0;
                    lo = m < lo ? m : lo;
                    hi = m > hi ? m : hi;
                }
                printf("  %4.1f-%4.1f", lo, hi);
            }
            printf("\n");
        }
        return 0;
    }
    if (!strcmp(cmd, "parts")) {                 /* each part's level alone, each preset in its lift */
        for (i = 0; i < EN_NSTYLES; i++)
            printf("%-16s guitar %6.1f keys %6.1f bass %6.1f drums %6.1f\n", en_style_name(i), part_rms(i, 0, 1), part_rms(i, 1, 1),
                   part_rms(i, 2, 1), part_rms(i, 3, 1));
        return 0;
    }

    /* the written music */
    CHECK(en_check_songs(0) == 0, "faults in the written music");
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "preset %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "preset name %s too long", en_style_name(i));
    }
    /* every piece with every plan runs to its end, and about as long as asked */
    {
        int s, m;
        for (s = 0; s < en_nsongs(); s++)
            for (m = s % 3; m < en_nmaps(); m += 3) {
                stats_t a = {0};
                uint32_t n;
                en_force(s, m);
                start(0, (uint32_t)(s * 100 + m));
                en_set(P_LENGTH, 0);
                en_skip();
                run(3.0, 0);
                n = en_tracks_played;
                CHECK(en_track_len_ms > 360000u && en_track_len_ms < 660000u, "%s, %s: %u s for 8 minutes", en_title(s), en_map_name(m),
                      (unsigned)(en_track_len_ms / 1000u));
                for (i = 0; i < 40 && en_tracks_played == n; i++) {   /* hurried through: each part's first bars */
                    run(4.0, &a);
                    en_on();
                }
                run(12.0, &a);
                CHECK(en_tracks_played > n, "%s, %s: it didn't end", en_title(s), en_map_name(m));
                CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s, %s: peak %.1f", en_title(s), en_map_name(m), db(a.peak));
            }
        en_force(-1, -1);
    }
    levels(360.0);
    /* everything up, then down */
    {
        stats_t a = {0};
        int k;
        start(9, 5u);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        run(240.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything up: peak %.1f", db(a.peak));
        for (k = 0; k < P_GUITAR; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(120.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        for (k = P_GUITAR; k < P_NPARAMS; k++)
            en_set(k, MIX_OFF);
        run(8.0, 0);
        memset(&a, 0, sizeof a);
        run(20.0, &a);
        CHECK(db(a.peak) < -80.0, "the whole mix off: %.1f dB", db(a.peak));
    }
    /* the mix: each part off takes only that part away, and alone it still plays */
    for (i = 0; i < 4; i++) {
        double alone = part_rms(1, i, 1), without = part_rms(1, i, 0);
        printf("mix part %d: alone %.1f dB, the rest without it %.1f dB\n", i, alone, without);
        CHECK(alone > -45.0 && without > -30.0, "mix part %d", i);
    }
    /* Tunes at none: no lead and no tune */
    {
        start(0, 9u);
        en_set(P_TUNES, 0);
        i = en_hits[HIT_LEAD] + en_hits[HIT_TUNE] * 256;
        run(400.0, 0);
        CHECK(en_hits[HIT_LEAD] + en_hits[HIT_TUNE] * 256 == i, "a tune with Tunes at none");
    }
    /* a skip, and on to the next part */
    {
        uint32_t no;
        int sc;
        start(0, 3u);
        run(20.0, 0);
        sc = en_sc;
        en_on();
        run(2.2, 0);
        CHECK(en_sc == sc + 1, "on: part %d -> %d", sc, en_sc);
        no = en_track_no;
        en_skip();
        run(4.0, 0);
        CHECK(en_track_no == no + 1, "skip: piece %u -> %u", (unsigned)no, (unsigned)en_track_no);
    }
    /* hold: the part stays; let go, it moves on */
    {
        int sc;
        start(0, 3u);
        en_set(P_LENGTH, 0);
        run(60.0, 0);
        sc = en_sc;
        en_hold(1);
        run(200.0, 0);
        CHECK(en_sc == sc, "hold: part %d -> %d", sc, en_sc);
        en_hold(0);
        run(40.0, 0);
        CHECK(en_sc > sc, "hold let go");
    }
    /* resting: silent in a few seconds; the keys still play, both sounds */
    {
        int k;
        start(3, 1u);
        run(60.0, 0);
        en_play(0);
        run(9.0, 0);
        for (k = 0; k < 2; k++) {
            stats_t b = {0}, a = {0};
            run(1.0, &b);
            CHECK(db(b.peak) < -60.0, "resting: %.1f dB", db(b.peak));
            en_set(P_KEYS, k);
            en_note(64, 100);
            run(0.5, &a);
            CHECK(db(a.peak) > -40.0, "keys sound %d while resting: %.1f dB", k, db(a.peak));
            en_note(64, 0);
            run(9.0, 0);
        }
    }
    bench();
    printf(fails ? "%d FAILED\n" : "all engine checks passed\n", fails);
    return fails ? 1 : 0;
}

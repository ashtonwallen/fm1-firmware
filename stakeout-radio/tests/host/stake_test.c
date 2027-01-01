/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * STAKEOUT RADIO: ashtonwallen, 2027 */
/* The instrument on the host: the written music (every bar adds up, every note fits), every preset (sound, levels,
 * peaks), the controls, each mix part off, hold, and the render's cost.
 *   stake_test                             all the checks
 *   stake_test songs                       only the written music, with each line's range
 *   stake_test levels [SEC]                each preset's loudness and peak (default 600 s)
 *   stake_test bench                       the cost of a frame, each preset where everybody plays
 *   stake_test parts                       each mix part's level alone, each preset where everybody plays
 *   stake_test lengths                     how long the tunes run at each Length, in minutes
 *   stake_test dump PRESET SEED [DRUMS]    what a tune plays, bar by bar (equal bars folded)
 *   stake_test plan PRESET SEED            only its parts, with their times
 *   stake_test notes PRESET SEED           every note, a line each: bar, step, note, length, velocity, role
 *   stake_test wav PRESET SEED SEC FILE [PART] [SKIP]   PART 0-3 alone (groove, lead, band, rhythm), -1 all; from SKIP s
 *   stake_test role R PRESET SEED SEC FILE [SECTION]    one role alone (stake.h's R_*), from a part of that kind (S_*
 *                                         ...)
 *   stake_test song SONG PLAN PRESET FILE  one theme with one plan, all of it
 *   stake_test lead WHO FILE               a player alone (W_*): a short phrase, a turn, a long note
 *   stake_test voice NAME FILE [P V ...]  guitar, clav, keys, bass, brass, strings: a few notes of it alone
 *   stake_test key SOUND NOTE SEC FILE    one key held (0 electric piano, 1 clavinet, 2 flute, 3 guitar)
 *   stake_test hit LETTER FILE            one drum (K S g X h p o T U C c d L m s t b)
 *   stake_test demos DIR                   the demo clips: 00-listen.wav (3 min) and NN-<preset>.wav (20 s) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "stake.h"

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
static const char *const ROLE[R_N] = {"LEAD", "2nd", "gtr", "clav", "piano", "bass", "strgs", "brass", "drum", "perc"};
static int show_drums, last_bar = -1, only_plan;
static char rl[R_N][900], rp[R_N][900], head[400];
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void flush_bar(void)
{
    int r;
    if (last_bar < 0)
        return;
    if (head[0])
        printf("%s", head);
    for (r = 0; r < R_N && !only_plan; r++) {
        if ((r == R_DRUM || r == R_PERC) && !show_drums)
            continue;
        if (strcmp(rl[r], rp[r]) && rl[r][0])
            printf("  %3d %-5s%s\n", last_bar + 1, ROLE[r], rl[r]);
        else if (rp[r][0] && !rl[r][0] && r == R_LEAD)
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
    }
}
static void dbg_note(int bar, int step, int note, float vel, int role, int len)
{
    char t[40], nn[16];
    (void)vel;
    newbar(bar);
    if (role == R_DRUM || role == R_PERC) {
        sprintf(t, " %c%d", note, step);
    } else {
        nname(note, nn);
        if (!note)
            sprintf(t, " x%d", step);
        else
            sprintf(t, " %s@%d/%d", nn, step, len);
    }
    if (strlen(rl[role]) + strlen(t) < sizeof rl[0] - 1)
        strcat(rl[role], t);
}
static void raw_note(int bar, int step, int note, float vel, int role, int len)
{
    printf("N %d %d %d %d %.2f %s\n", bar, step, note, len, (double)vel, ROLE[role]);
}
static void raw_chord(int bar, int step, const char *name, int root, uint16_t pcs, uint16_t scale)
{
    printf("C %d %d %d %s %u %u\n", bar, step, root, name, (unsigned)pcs, (unsigned)scale);
}
static void raw_mark(int bar, int part, int section, int unit, const char *what)
{
    printf("M %d %d %s %d %s: %s\n", bar, part, en_section_name(section), unit, en_who_name(en_who), what);
}
static int notes(int st, uint32_t seed)
{
    uint32_t tp;
    en_dbg_fast = 1;
    start(st, seed);
    en_dbg_note = raw_note;
    en_dbg_chord = raw_chord;
    en_dbg_mark = raw_mark;
    run(0.01, 0);
    printf("T %s, %s, %d\n", en_style_name(st), en_title(en_song), en_kind);
    tp = en_tracks_played;
    while (en_tracks_played == tp)
        run(0.25, 0);
    return 0;
}
static void dbg_chord(int bar, int step, const char *name, int root, uint16_t pcs, uint16_t scale)
{
    (void)root, (void)pcs, (void)scale;
    newbar(bar);
    if (!only_plan)
        sprintf(head + strlen(head), "%4d.%d [%s]\n", bar + 1, step, name);
}
static void dbg_mark(int bar, int part, int section, int unit, const char *what)
{
    newbar(bar);
    sprintf(head + strlen(head), "%d:%02d bar %d part %d.%d <%s> players %d, %s%s%s\n", (int)(en_track_ms / 60000u), (int)(en_track_ms / 1000u % 60u),
            bar + 1, part + 1, unit + 1, en_section_name(section), part < en_nsc ? en_scforce[part] : 0, en_who ? en_who_name(en_who) : "no tune",
            part == 0 && unit == 0 ? "  plan: " : "", part == 0 && unit == 0 ? what : "");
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
    printf("# %s: '%s' in %s%s, %d BPM, about %d:%02d\n", en_style_name(st), en_title(en_song), EN_NOTE_NAME[en_key], en_minor ? " minor" : "", en_bpm,
           (int)(en_track_len_ms / 60000u), (int)(en_track_len_ms / 1000u % 60u));
    tp = en_tracks_played;
    while (en_tracks_played == tp)
        run(0.5, 0);
    flush_bar();
    return 0;
}

static void fname(int i, char *name)             /* "Cold Coffee" -> "Cold-Coffee" */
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
/* on through the tune, quickly, to a part of a kind (any: -1) with at least that many playing; 1 when it is there */
static int to_part(int sec, int force)
{
    int k;
    run(1.0, 0);
    for (k = 0; k < 60; k++) {
        if (en_phase == PH_BODY && (sec < 0 || en_section == sec) && en_scforce[en_sc] >= force)
            return 1;
        en_on();
        run(4.2, 0);
    }
    return 0;
}
/* a preset, on one of its own tunes, in a plan where everybody plays */
static void on_tune(int i, uint32_t seed, int song)
{
    int k, c;
    for (k = 0; k < 200; k++) {
        start(i, seed + (uint32_t)k * 7919u);
        run(0.5, 0);
        for (c = 0; c < en_nsc && en_sckind[c] != S_FULL; c++)
            ;
        if (en_song == song && c < en_nsc)
            return;
    }
}
static int demos(const char *dir)
{
    static const uint8_t TUNE[EN_NSTYLES] = {1, 4, 7, 11, 3, 8, 12, 6, 2, 0, 5, 9, 10};   /* (the order of SG_...) */
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        double t = 0.0;
        on_tune(i, 0x53540000u + (uint32_t)i * 7919u, TUNE[i]);
        while (t < 400.0) {                      /* the last bars before everybody plays, and into it */
            if (en_sc + 1 < en_nsc && en_sckind[en_sc + 1] == S_FULL && en_sckind[en_sc] != S_FULL) {
                double bar = 240.0 / en_bpm, sum = 0.0;
                int k;
                for (k = 0; k <= en_sc; k++)
                    sum += en_sclen[k];
                if (en_track_ms * 0.001 >= sum * bar - 7.0)
                    break;
            }
            run(0.25, &a);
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
    on_tune(0, 0x5354414Bu, 0);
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
        stats_t a = {0};
        int s, k;
        double d;
        en_dbg_gr = en_dbg_frames = 0.0;
        en_dbg_pre = 0.0f;
        for (s = 0; s < 3; s++) {
            start(i, 0xC0FFEEu + (uint32_t)(i * 31 + s));
            en_set(P_LENGTH, 0);
            run(5.0, 0);
            for (k = 0; k < 6; k++) {
                run(sec / 36.0, &a);
                run(sec / 36.0, 0);
            }
        }
        d = rms(&a);
        printf("%-16s rms %6.1f dB  peak %5.1f dB  into the leveller %5.1f dB, held down %.2f dB\n", en_style_name(i), d, db(a.peak), db(en_dbg_pre),
               -db(1.0 - en_dbg_gr / en_dbg_frames));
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
        int w = 4;
        for (r = 0; r < 3; r++) {
            double t0, t;
            start(i, 77u + (uint32_t)r);
            for (w = 4; w > 0 && !to_part(-1, w); w--)   /* where everybody plays */
                start(i, 77u + (uint32_t)r);
            run(6.0, 0);
            t0 = now();
            run(14.0, 0);
            t = (now() - t0) / (14.0 * 44100.0) * 1e9;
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
    int k, w;
    for (w = 4; w > 0; w--) {
        start(st, 4242u);
        for (k = 0; k < 4; k++)
            en_set(P_GROOVE + k, all_off_but ? (k == part ? 0 : MIX_OFF) : (k == part ? MIX_OFF : 0));
        if (to_part(S_FULL, w))
            break;
    }
    run(4.0, 0);
    run(12.0, &a);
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
    if (argc > 3 && !strcmp(cmd, "notes"))
        return notes(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0));
    if (argc > 2 && !strcmp(cmd, "demos"))
        return demos(argv[2]);
    if (argc > 5 && !strcmp(cmd, "wav")) {
        stats_t a = {0};
        int p = argc > 6 ? atoi(argv[6]) : -1, k;
        start(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0));
        for (k = 0; k < 4 && p >= 0; k++)
            en_set(P_GROOVE + k, k == p ? 0 : MIX_OFF);
        if (argc > 7)
            run(atof(argv[7]), 0);
        wav_open(argv[5]);
        run(atof(argv[4]), &a);
        wav_close();
        printf("peak %.1f dB rms %.1f dB\n", db(a.peak), rms(&a));
        return 0;
    }
    if (argc > 5 && !strcmp(cmd, "song")) {
        stats_t a = {0};
        uint32_t n;
        en_force(atoi(argv[2]), atoi(argv[3]));
        start(atoi(argv[4]), 1u);
        run(0.1, 0);
        n = en_tracks_played;
        wav_open(argv[5]);
        while (en_tracks_played == n)
            run(0.25, &a);
        wav_close();
        printf("'%s', %s: peak %.1f dB rms %.1f dB\n", en_title(atoi(argv[2])), en_plan_name(atoi(argv[3])), db(a.peak), rms(&a));
        return 0;
    }
    if (argc > 6 && !strcmp(cmd, "role")) {
        stats_t a = {0};
        int sec = argc > 7 ? atoi(argv[7]) : S_FULL, k;
        en_dbg_only = atoi(argv[2]);
        start(atoi(argv[3]), (uint32_t)strtoul(argv[4], 0, 0));
        for (k = 8; k + 1 < argc; k += 2)        /* and any settings: number value ... */
            en_set(atoi(argv[k]), atoi(argv[k + 1]));
        to_part(sec, 0);
        en_dbg_gr = en_dbg_frames = 0.0;
        en_dbg_pre = 0.0f;
        if (argv[6][0] != '-')
            wav_open(argv[6]);
        run(atof(argv[5]), &a);
        wav_close();
        printf("%-6s %-16s '%s' %s: peak %.1f dB rms %.1f dB, into the leveller %.1f, held down %.1f\n", atoi(argv[2]) < 0 ? "all" : ROLE[atoi(argv[2])], en_style_name(atoi(argv[3])),
               en_title(en_song), en_section_name(en_section), db(a.peak), rms(&a), db(en_dbg_pre), db(1.0 - en_dbg_gr / en_dbg_frames));
        return 0;
    }
    if (argc > 3 && !strcmp(cmd, "lead")) {      /* a player alone: a short phrase, a turn, a long note, a low one */
        static const int8_t N[12] = {-7, 0, 2, 3, 5, 3, 0, 7, 5, 3, 0, -5};
        static const float L[12] = {0.45f, 0.30f, 0.15f, 0.15f, 0.90f, 0.60f, 1.2f, 2.5f, 0.15f, 0.15f, 0.3f, 2.5f};
        static const uint8_t MID[W_N] = {0, 76, 72, 69, 76, 69};
        stats_t a = {0};
        int w = atoi(argv[2]);
        en_init();
        style(0);
        for (i = 4; i + 1 < argc; i += 2)
            en_set(atoi(argv[i]), atoi(argv[i + 1]));
        run(0.2, 0);
        wav_open(argv[3]);
        for (i = 0; i < 12; i++) {
            en_dbg_lead(w, MID[w] + N[i], i == 7 ? 0.84f : 0.74f, L[i] * (i == 7 || i == 6 ? 0.9f : 1.0f), i == 5 ? 2 : 0);
            run(L[i], &a);
        }
        run(2.0, &a);
        wav_close();
        printf("%-12s peak %.1f rms %.1f\n", en_who_name(w), db(a.peak), rms(&a));
        return 0;
    }
    if (argc > 3 && !strcmp(cmd, "voice")) {
        stats_t a = {0};
        const char *v = argv[2];
        static const int EM[4] = {55, 62, 66, 71}, A13[4] = {55, 61, 66, 71}, HI[4] = {64, 67, 71, 78}, BR1[4] = {61, 66, 67, 73}, BR2[4] = {62, 67, 71, 74};
        en_init();
        style(0);
        for (i = 4; i + 1 < argc; i += 2)
            en_set(atoi(argv[i]), atoi(argv[i + 1]));
        run(0.2, 0);
        wav_open(argv[3]);
        if (!strcmp(v, "guitar")) {
            en_dbg_gtr("x.xCx.xxcxxCx.xx", "1.37.4.2.36.4.2.", EM, 98.0f);
            run(2.449, &a);
            en_dbg_gtr("x.xCx.xxCxcxx.Cx", "1.37.4.25.6.3.72", A13, 98.0f);
            run(2.449, &a);
            en_dbg_gtr("H.......H.......", "0.3.6.9.9.6.3.0.", EM, 98.0f);
            run(3.5, &a);
        } else if (!strcmp(v, "clav")) {
            static const uint8_t N[10] = {52, 52, 59, 62, 64, 52, 55, 59, 40, 64};
            static const float L[10] = {0.15f, 0.30f, 0.15f, 0.15f, 0.30f, 0.15f, 0.15f, 0.30f, 1.2f, 1.2f};
            for (i = 0; i < 10; i++) {
                en_dbg_clav(N[i], 0.76f, i > 7 ? L[i] * 0.9f : 0.11f);
                run(L[i], &a);
            }
            run(0.5, &a);
        } else if (!strcmp(v, "keys")) {
            en_dbg_keys(HI, 4, 0.55f, 2.0f);
            run(2.2, &a);
            en_dbg_keys(HI, 4, 0.80f, 0.15f);
            run(0.6, &a);
            en_dbg_keys(A13, 4, 0.62f, 2.0f);
            run(3.0, &a);
        } else if (!strcmp(v, "bass")) {
            static const uint8_t N[9] = {28, 28, 40, 38, 35, 38, 28, 31, 28};
            static const float L[9] = {0.45f, 0.45f, 0.15f, 0.30f, 0.15f, 0.30f, 0.45f, 0.15f, 2.0f};
            for (i = 0; i < 9; i++) {
                en_dbg_bass(N[i], 0.82f, L[i] * 0.9f, i == 1 ? 2 : i == 7 ? 1 : 0);
                run(L[i], &a);
            }
            run(0.5, &a);
        } else if (!strcmp(v, "brass")) {
            en_dbg_brass(BR1, 4, 0.84f, 0.12f, 0);
            run(0.45, &a);
            en_dbg_brass(BR1, 4, 0.84f, 0.12f, 0);
            run(0.75, &a);
            en_dbg_brass(BR2, 4, 0.66f, 1.2f, 1);
            run(1.6, &a);
            en_dbg_brass(BR1, 4, 0.72f, 1.6f, 3);
            run(1.6, &a);
            en_dbg_brass(BR2, 4, 0.80f, 0.36f, 2);
            run(1.5, &a);
        } else {
            en_dbg_pad(HI, 4, 0.36f, 3.0f);
            run(3.0, &a);
            en_dbg_pad(A13, 4, 0.50f, 2.0f);
            run(3.5, &a);
        }
        wav_close();
        printf("%-8s peak %.1f rms %.1f\n", v, db(a.peak), rms(&a));
        return 0;
    }
    if (argc > 5 && !strcmp(cmd, "key")) {       /* one key held: sound, note, seconds, file, settings */
        stats_t a = {0};
        int k;
        en_init();
        style(0);
        for (k = 6; k + 1 < argc; k += 2)
            en_set(atoi(argv[k]), atoi(argv[k + 1]));
        en_set(P_KEYS, atoi(argv[2]));
        run(0.2, 0);
        en_note(atoi(argv[3]), 100);
        wav_open(argv[5]);
        run(atof(argv[4]), &a);
        wav_close();
        printf("key %s note %s: peak %.1f rms %.1f\n", argv[2], argv[3], db(a.peak), rms(&a));
        return 0;
    }
    if (argc > 3 && !strcmp(cmd, "hit")) {       /* one drum: letter, file */
        stats_t a = {0};
        en_init();
        run(0.1, 0);
        en_dbg_hit(argv[2][0], argv[2][0] == 'g' ? 0.26f : 0.85f);
        wav_open(argv[3]);
        run(2.0, &a);
        wav_close();
        printf("%s: peak %.1f\n", argv[2], db(a.peak));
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
    if (!strcmp(cmd, "lengths")) {               /* each preset's tunes at each Length, minutes */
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
    if (!strcmp(cmd, "parts")) {                 /* each part's level alone, where everybody plays */
        for (i = 0; i < EN_NSTYLES; i++)
            printf("%-16s groove %6.1f lead %6.1f band %6.1f rhythm %6.1f\n", en_style_name(i), part_rms(i, 0, 1), part_rms(i, 1, 1),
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
    /* every theme with every plan that suits it runs to its end, and about as long as asked */
    {
        int s, m;
        for (s = 0; s < en_nsongs(); s++)
            for (m = 0; m < en_nplans(); m++) {
                stats_t a = {0};
                uint32_t n;
                if (!(en_plan_kind(m) >> en_song_kind(s) & 1))
                    continue;
                en_force(s, m);
                start((s + m) % EN_NSTYLES, (uint32_t)(s * 100 + m));
                en_set(0, 100);
                run(0.5, 0);
                n = en_tracks_played;
                CHECK(en_track_len_ms > 130000u && en_track_len_ms < 225000u, "%s, %s: %u s for 3 minutes", en_title(s), en_plan_name(m),
                      (unsigned)(en_track_len_ms / 1000u));
                for (i = 0; i < 60 && en_tracks_played == n; i++) {   /* hurried through: each part's first bars */
                    run(4.2, &a);
                    en_on();
                }
                run(10.0, &a);
                CHECK(en_tracks_played > n, "%s, %s: it didn't end", en_title(s), en_plan_name(m));
                CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s, %s: peak %.1f", en_title(s), en_plan_name(m), db(a.peak));
            }
        en_force(-1, -1);
    }
    /* and none of it is ever lost for want of room in the schedule */
    {
        en_dbg_fast = 1;
        en_dbg_lost = 0;
        for (i = 0; i < EN_NSTYLES; i++) {
            start(i, 31u + (uint32_t)i);
            run(900.0, 0);
        }
        en_dbg_fast = 0;
        CHECK(en_dbg_lost == 0, "%d events lost", en_dbg_lost);
    }
    levels(360.0);
    /* everything up, then down */
    {
        stats_t a = {0};
        int k;
        start(5, 5u);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        run(200.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything up: peak %.1f", db(a.peak));
        for (k = 0; k < P_GROOVE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(120.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        for (k = P_GROOVE; k < P_NPARAMS; k++)
            en_set(k, MIX_OFF);
        run(12.0, 0);
        memset(&a, 0, sizeof a);
        run(20.0, &a);
        CHECK(db(a.peak) < -80.0, "the whole mix off: %.1f dB", db(a.peak));
    }
    /* the mix: each part off takes only that part away, and alone it still plays */
    for (i = 0; i < 4; i++) {
        double alone = part_rms(0, i, 1), without = part_rms(0, i, 0);
        printf("mix part %d: alone %.1f dB, the rest without it %.1f dB\n", i, alone, without);
        CHECK(alone > -45.0 && without > -30.0, "mix part %d", i);
    }
    /* Players at its least: the bass, the kit, the guitar and the tune, and nobody else */
    {
        uint8_t h[NHITS];
        float top = 0.0f;
        start(0, 9u);
        en_set(P_PLAYERS, 0);
        run(0.1, 0);
        en_track(1, 9u);
        run(1.0, 0);
        for (i = 0; i < NHITS; i++)
            h[i] = en_hits[i];
        for (i = 0; i < 500; i++) {
            run(0.3, 0);
            top = en_strings > top ? en_strings : top;
        }
        CHECK(en_hits[HIT_CONGA] == h[HIT_CONGA] && en_hits[HIT_CLAV] == h[HIT_CLAV] && en_hits[HIT_BRASS] == h[HIT_BRASS] && top == 0.0f,
              "Players at its least: somebody else");
        CHECK(en_hits[HIT_LEAD] != h[HIT_LEAD] && en_hits[HIT_GTR] != h[HIT_GTR] && en_hits[HIT_BASS] != h[HIT_BASS], "Players at its least: somebody missing");
    }
    /* a skip, and on to the next part */
    {
        uint32_t no;
        int sc;
        start(0, 3u);
        run(14.0, 0);
        sc = en_sc;
        en_on();
        run(3.0, 0);
        CHECK(en_sc == sc + 1, "on: part %d -> %d", sc, en_sc);
        no = en_track_no;
        en_skip();
        run(4.0, 0);
        CHECK(en_track_no == no + 1, "skip: tune %u -> %u", (unsigned)no, (unsigned)en_track_no);
    }
    /* hold: the part stays; let go, it moves on */
    {
        int sc;
        start(0, 3u);
        run(30.0, 0);
        sc = en_sc;
        en_hold(1);
        run(90.0, 0);
        CHECK(en_sc == sc, "hold: part %d -> %d", sc, en_sc);
        en_hold(0);
        run(40.0, 0);
        CHECK(en_sc > sc, "hold let go");
    }
    /* resting: silent in a few seconds; the keys still play, all four sounds */
    {
        int k;
        start(3, 1u);
        run(60.0, 0);
        en_play(0);
        run(14.0, 0);
        for (k = 0; k < 4; k++) {
            stats_t b = {0}, a = {0};
            run(1.0, &b);
            CHECK(db(b.peak) < -60.0, "resting: %.1f dB", db(b.peak));
            en_set(P_KEYS, k);
            en_note(64, 100);
            run(0.8, &a);
            CHECK(db(a.peak) > -40.0, "keys sound %d while resting: %.1f dB", k, db(a.peak));
            en_note(64, 0);
            run(14.0, 0);
        }
    }
    bench();
    printf(fails ? "%d FAILED\n" : "all engine checks passed\n", fails);
    return fails ? 1 : 0;
}

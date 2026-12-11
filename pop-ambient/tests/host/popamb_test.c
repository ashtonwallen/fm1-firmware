/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * POP AMBIENT: ashtonwallen, 2026 (from KANKYO's) */
/* The instrument on the host: the pure parts (titles, the styles' recipes, the progressions' consonance) and the
 * render: no loop note against its chord in any style, every style makes sound, nothing is NaN, the peaks stay under
 * -1 dBFS over long runs, pieces move on, a skip works, resting is silent, the keys play along, repeat holds, each
 * mix part alone sounds and off is silent. Then the render's cost, in ns a frame (the CPU check: compare with
 * AMB-1's busiest piece).
 *   popamb_test                       the checks
 *   popamb_test dump STYLE SEED BARS  what a piece plays, bar by bar (sections, chords, every note, the drums)
 *   popamb_test demos DIR             the demo clips: NN-<style>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   popamb_test stems DIR STYLE       20 s of a style, all parts, then each part alone (mix-*.wav)
 *   popamb_test levels                each style's level over its first six minutes, a minute at a time
 *   popamb_test cost                  the render's cost alone */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "popamb.h"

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
    for (k = P_LOOPS; k <= P_HAZE; k++)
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
static double rms_db(const stats_t *s) { return db(sqrt(s->sum2 / (s->n ? s->n : 1))); }

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

/* ---- the dump: what each bar plays */
static const char *const ISH[I_N] = {"str", "hrn", "gtr", "chr", "pno"};
static const char *const DSH[3] = {"K", "h", "s"};
static int last_bar = -1;
static char line[8192];
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void flush_bar(void)
{
    if (line[0])
        printf("%s\n", line);
    line[0] = 0;
}
static void open_bar(int bar)
{
    if (bar != last_bar) {
        flush_bar();
        sprintf(line, "bar %3d |", bar);
        last_bar = bar;
    }
}
static void dbg_note(int bar, int tick, int note, float vel, int role, int dur)
{
    char t[64], nn[24];
    open_bar(bar);
    nname(note, nn);
    sprintf(t, " %c%s:%s@%d/%d(%.2f)", "ABCE????"[role / 16], ISH[role % 16], nn, tick, dur, (double)vel);
    if (strlen(line) + strlen(t) < sizeof line - 1)
        strcat(line, t);
}
static int drum_bar = -1, drum_mask[3];
static void dbg_drum(int bar, int tick, int kind, float vel)
{
    char t[32];
    (void)vel;
    open_bar(bar);
    if (bar != drum_bar) {
        drum_bar = bar;
        drum_mask[0] = drum_mask[1] = drum_mask[2] = 0;
    }
    if (drum_mask[kind]++ == 0) {
        sprintf(t, " %s", DSH[kind]);
        strcat(line, t);
    }
    (void)tick;
}
static void dbg_chord(int bar, int tick, int root, uint16_t pcs)
{
    char t[64];
    int p, k = 0;
    open_bar(bar);
    k = sprintf(t, " [%s@%d:", EN_NOTE_NAME[root], tick);
    for (p = 0; p < 12; p++)
        if (pcs >> p & 1u)
            k += sprintf(t + k, " %s", EN_NOTE_NAME[p]);
    sprintf(t + k, "]");
    strcat(line, t);
}
static void dbg_section(int bar, int sec, int pulse)
{
    flush_bar();
    printf("---- bar %d: %s, drums %d\n", bar, en_section_name(sec), pulse);
    last_bar = -1;
}

static int dump(int st, uint32_t seed, int bars)
{
    stats_t a = {0};
    char t[32];
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_drum = dbg_drum;
    en_dbg_section = dbg_section;
    en_init();
    style(st);
    en_track(0, seed);
    en_play(1);
    run(0.05, &a);
    en_title(en_track_seed, t);
    printf("# %s: '%s', %s %s, %d bpm, loops %s/%s/%s\n", en_style_name(st), t, EN_NOTE_NAME[en_key],
           en_mode_name(en_mode), en_bpm, en_src_inst[0] < I_N ? ISH[en_src_inst[0]] : "-",
           en_src_inst[1] < I_N ? ISH[en_src_inst[1]] : "-", en_src_inst[2] < I_N ? ISH[en_src_inst[2]] : "-");
    {
        uint32_t tp0 = en_tracks_played;
        while (last_bar < bars && en_tracks_played == tp0)
            run(1.0, &a);
    }
    flush_bar();
    printf("# peak %.1f dB, max voices %u, length %u s\n", db(a.peak), (unsigned)a.maxv,
           (unsigned)(en_track_len_ms / 1000u));
    en_dbg_note = 0;
    en_dbg_chord = 0;
    en_dbg_drum = 0;
    en_dbg_section = 0;
    return 0;
}

/* ---- the ear's check: every note scheduled against the chord sounding at its bar (a note a semitone above a chord
 * note that is not itself one is a clash); the most notes begun in a bar counted too (too busy) */
static uint16_t ck_pcs;
static int ck_notes, ck_bad, ck_print, ck_maxbar, ck_barn, ck_bar = -1;
static void ck_chord(int bar, int tick, int root, uint16_t pcs)
{
    (void)bar, (void)tick, (void)root;
    ck_pcs = pcs;
}
static void ck_note(int bar, int tick, int note, float vel, int role, int dur)
{
    int p = note % 12;
    (void)vel, (void)dur, (void)tick;
    ck_notes++;
    if (bar != ck_bar) {
        ck_bar = bar;
        ck_barn = 0;
    }
    if (++ck_barn > ck_maxbar)
        ck_maxbar = ck_barn;
    if (!(ck_pcs >> p & 1u) && (ck_pcs >> ((p + 11) % 12) & 1u)) {
        ck_bad++;
        if (ck_print-- > 0)
            printf("  clash: bar %d note %d (src %d inst %d) over chord %03X\n", bar, note, role / 16, role % 16,
                   (unsigned)ck_pcs);
    }
}
static void harmony_check(void)
{
    static int32_t buf[512];
    int st, seed;
    en_dbg_note = ck_note;
    en_dbg_chord = ck_chord;
    ck_print = 20;
    for (st = 0; st < EN_NSTYLES; st++) {
        int busiest = 0;
        for (seed = 0; seed < 8; seed++) {
            uint32_t tp0;
            en_init();
            style(st);
            en_set(P_LENGTH, 0);
            en_track(0, 0x5A7Bu + (uint32_t)seed * 7919u + (uint32_t)st * 131u);
            en_play(1);
            ck_maxbar = 0;
            ck_bar = -1;
            en_render(buf, 256, 4096);
            tp0 = en_tracks_played;
            while (en_tracks_played == tp0)
                en_render(buf, 256, 4096);
            busiest = ck_maxbar > busiest ? ck_maxbar : busiest;
        }
        printf("  %-14s most notes begun in a bar: %d\n", en_style_name(st), busiest);
    }
    en_dbg_note = 0;
    en_dbg_chord = 0;
    printf("harmony: %d notes, %d against their chord\n", ck_notes, ck_bad);
}

/* the demo clips: 20 s of every style (settled: in its full section), and 00-listen.wav: three minutes of the
 * default style from power-on */
static void fname(int i, char *name)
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
        stats_t c = {0};
        int guard = 0;
        en_init();
        style(i);
        en_track(0, 0xFE170000u + (uint32_t)i * 7919u);
        en_play(1);
        while (en_section < SEC_FULL && guard++ < 600)   /* on to the full section */
            run(1.0, &a);
        run(8.0, &a);
        fname(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &c);
        wav_close();
        printf("%s (rms %.1f dB, peak %.1f dB)\n", path, rms_db(&c), db(c.peak));
    }
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    en_init();
    style(0);
    en_track(0, 0x504F5041u);
    en_play(1);
    wav_open(path);
    memset(&a, 0, sizeof a);
    run(180.0, &a);
    wav_close();
    printf("%s (rms %.1f dB, peak %.1f dB)\n", path, rms_db(&a), db(a.peak));
    return 0;
}
static int stems(const char *dir, int st)
{
    static const char *const NM[4] = {"loops", "chords", "pulse", "haze"};
    char path[512];
    int k;
    for (k = -1; k < 5; k++) {
        stats_t a = {0};
        int guard = 0;
        en_init();
        style(st);
        en_track(0, 0xFE170000u + (uint32_t)st * 7919u);
        if (k >= 0 && k < 4) {
            mix_all(MIX_OFF);
            en_set(P_LOOPS + k, 0);
        } else if (k == 4)
            en_set(P_LOOPS, MIX_OFF);
        en_play(1);
        while (en_section < SEC_FULL && guard++ < 600)
            run(1.0, &a);
        snprintf(path, sizeof path, "%s/mix-%s.wav", dir, k < 0 ? "default" : k == 4 ? "no-loops" : NM[k]);
        wav_open(path);
        memset(&a, 0, sizeof a);
        run(20.0, &a);
        wav_close();
        printf("%s (rms %.1f dB, peak %.1f dB)\n", path, rms_db(&a), db(a.peak));
    }
    return 0;
}
static int levels(void)
{
    int i, m;
    for (i = 0; i < EN_NSTYLES; i++) {
        printf("%-14s", en_style_name(i));
        en_init();
        style(i);
        en_track(0, 0xC0FFEEu + (uint32_t)i);
        en_play(1);
        for (m = 0; m < 6; m++) {
            stats_t a = {0};
            run(60.0, &a);
            printf(" %5.1f/%5.1f", rms_db(&a), db(a.peak));
        }
        printf("\n");
    }
    return 0;
}

static double cost(int verbose)
{
    static int32_t buf[512];
    double worst = 0.0;
    int wi = 0, pass, i;
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < EN_NSTYLES; i++) {
            double t0, dt;
            int b, mv = 0;
            en_init();
            style(i);
            en_track(0, 0xBEEF00u + (uint32_t)i);
            if (pass) {
                en_set(P_DENSITY, 100);
                en_set(P_BLUR, 100);
                en_set(P_ECHO, 100);
                en_set(P_WOW, 100);
            }
            en_play(1);
            for (b = 0; b < 12000; b++)          /* (on into the piece: everything playing) */
                en_render(buf, 256, 4096);
            t0 = now();
            for (b = 0; b < 12000; b++) {
                en_render(buf, 256, 4096);
                mv = en_voices > mv ? en_voices : mv;
            }
            dt = (now() - t0) / (12000.0 * 256.0) * 1e9;
            if (verbose)
                printf("  %-14s%s %.1f ns/frame, %d voices at most\n", en_style_name(i), pass ? " dense" : "", dt, mv);
            if (dt > worst)
                worst = dt, wi = i + pass * 100;
        }
    printf("render: busiest %s%s %.1f ns/frame\n", en_style_name(wi % 100), wi >= 100 ? " (dense)" : "", worst);
    {                                            /* every voice and ten pad notes at once (the worst moment) */
        double t0, dt;
        int b, n;
        en_init();
        style(0);
        en_play(1);
        for (b = 0; b < 3000; b++)
            en_render(buf, 256, 4096);
        for (n = 0; n < 14; n++) {
            en_set(P_KEYS, n % 2 ? I_STR : I_CHOIR);
            en_note(48 + n * 2, 90);
        }
        t0 = now();
        for (b = 0; b < 400; b++)
            en_render(buf, 256, 4096);
        dt = (now() - t0) / (400.0 * 256.0) * 1e9;
        printf("render: every voice held %.1f ns/frame\n", dt);
    }
    return worst;
}

int main(int argc, char **argv)
{
    int i;
    char t[32], u[32];
    if (argc > 4 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), atoi(argv[4]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 3 && !strcmp(argv[1], "stems"))
        return stems(argv[2], atoi(argv[3]));
    if (argc > 1 && !strcmp(argv[1], "levels"))
        return levels();
    if (argc > 2 && !strcmp(argv[1], "inst")) {    /* each instrument alone on the keys: a slow phrase (inst-*.wav) */
        static const int PH[8] = {57, 60, 64, 67, 72, 67, 64, 69};
        char path[512];
        int k, n;
        for (k = 0; k < I_N; k++) {
            stats_t a = {0};
            en_init();
            en_play(0);
            mix_all(MIX_OFF);
            en_set(P_KEYS, k);
            run(1.0, &a);
            snprintf(path, sizeof path, "%s/inst-%s.wav", argv[2], en_inst_name(k));
            wav_open(path);
            memset(&a, 0, sizeof a);
            for (n = 0; n < 8; n++) {
                en_note(PH[n], 90);
                run(0.9, &a);
                en_note(PH[n], 0);
                run(0.1, &a);
            }
            run(2.0, &a);
            wav_close();
            printf("%s (rms %.1f dB, peak %.1f dB)\n", path, rms_db(&a), db(a.peak));
        }
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "cost"))
        return cost(1) < 0.0;
    if (argc > 2 && !strcmp(argv[1], "cost1")) {   /* one style, timed as AMB-1's Low Tide is (512-frame blocks,
                                                   * 60 s, CPU time), from its full section; "dense" with everything up */
        static int32_t buf[1024];
        struct timespec a, b;
        long frames = 0;
        int guard = 0, k;
        stats_t s = {0};
        en_init();
        style(atoi(argv[2]));
        if (argc > 3)
            en_set(P_DENSITY, 100), en_set(P_BLUR, 100), en_set(P_ECHO, 100), en_set(P_WOW, 100);
        en_play(1);
        while (en_section < SEC_FULL && guard++ < 600)
            run(1.0, &s);
        run(10.0, &s);
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &a);
        for (k = 0; k < 44100 * 60 / 512; k++) {
            en_render(buf, 512, 4096);
            frames += 512;
        }
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &b);
        printf("%s%s %.1f ns/frame\n", en_style_name(atoi(argv[2])), argc > 3 ? " dense" : "",
               ((double)(b.tv_sec - a.tv_sec) * 1e9 + (double)(b.tv_nsec - a.tv_nsec)) / (double)frames);
        return 0;
    }
    /* the pure parts */
    for (i = 0; i < 3000; i++) {
        en_title(en_track_rand(1234u, (uint32_t)i), t);
        CHECK(strlen(t) > 3 && strlen(t) < 28, "title %d: '%s'", i, t);
    }
    en_title(42u, t);
    en_title(42u, u);
    CHECK(!strcmp(t, u), "the same seed, the same title");
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "style name %s too long", en_style_name(i));
    }
    for (i = 0; i < P_NPARAMS; i++) {
        const en_param_t *p = en_param_info(i);
        int v;
        for (v = p->lo; v <= p->hi; v++) {
            en_param_text(i, v, t);
            CHECK(strlen(t) > 0 && strlen(t) < 12, "param %d value %d: '%s'", i, v, t);
        }
    }
    CHECK(en_mix_gain(MIX_OFF) == 0.0f && fabs(en_mix_gain(0) - 1.0f) < 1e-3 && en_mix_gain(6) > 1.9f, "mix gains");
    /* the progressions: every pentatonic note sits on every chord of its progression (and its bass) */
    for (i = 0; i < en_dbg_nfields(); i++) {
        uint16_t ch[6], pent;
        int n, k, p;
        en_dbg_field(i, ch, &n, &pent);
        for (k = 0; k < n; k++)
            for (p = 0; p < 12; p++)
                if (pent >> p & 1u)
                    CHECK((ch[k] >> p & 1u) || !(ch[k] >> ((p + 11) % 12) & 1u),
                          "progression %d chord %d: the pentatonic's %d a semitone over a chord note", i, k, p);
    }
    /* every note of every style against its chord */
    harmony_check();
    CHECK(ck_notes > 5000 && ck_bad == 0, "harmony: %d clashes", ck_bad);
    /* every style: sound within seconds, bounded over a long run, pieces move on */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, b = {0};
        uint32_t tr0;
        en_init();
        style(i);
        en_set(P_LENGTH, 0);                     /* three-minute pieces: several in the run */
        en_track((uint32_t)i * 10u, 0xC0FFEEu + (uint32_t)i);
        en_play(1);
        run(60.0, &a);
        tr0 = en_tracks_played;
        run(600.0, &b);
        printf("%-14s first minute rms %5.1f dB peak %5.1f dB; next 10 min peak %5.1f dB, rms %5.1f dB, pieces %u, "
               "voices %u\n",
               en_style_name(i), rms_db(&a), db(a.peak), db(b.peak), rms_db(&b), (unsigned)(en_tracks_played - tr0),
               (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(rms_db(&a) > -40.0, "%s: too quiet", en_style_name(i));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
        CHECK(en_tracks_played - tr0 >= 2, "%s: pieces did not move on", en_style_name(i));
    }
    /* the extremes: everything up (the mix at +6 dB too), then down */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(3);
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->hi);
        mix_all(6);
        en_play(1);
        run(400.0, &a);
        printf("everything up: peak %.1f dB rms %.1f dB voices %u\n", db(a.peak), rms_db(&a), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything up: peak %.1f", db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        mix_all(0);
        memset(&a, 0, sizeof a);
        run(120.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -50.0, "everything down still plays: %.1f", db(a.peak));
    }
    /* the mix: each part alone sounds (the drums only where a style has them); all off is silent (the sends too) */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        int k;
        for (k = 0; k < 4; k++) {
            stats_t a = {0};
            if (k == PT_PULSE && !en_style_pulse(i))
                continue;
            en_init();
            style(i);
            mix_all(MIX_OFF);
            en_set(P_LOOPS + k, 0);
            en_play(1);
            run(k == PT_PULSE ? 150.0 : 70.0, &a);   /* the drums come in with the build */
            printf("  %-14s part %d alone: rms %.1f dB, peak %.1f dB\n", en_style_name(i), k, rms_db(&a),
                   db(a.peak));
            CHECK(db(a.peak) > -50.0, "%s: part %d alone is silent", en_style_name(i), k);
        }
        {
            stats_t a = {0};
            en_init();
            style(i);
            mix_all(MIX_OFF);
            en_play(1);
            run(5.0, &a);
            memset(&a, 0, sizeof a);
            run(60.0, &a);
            CHECK(db(a.peak) < -90.0, "%s: every part off, peak %.1f dB", en_style_name(i), db(a.peak));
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
        run(25.0, &a);
        en_play(0);
        run(8.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(12.0, &b);
        CHECK(rms_db(&b) > -50.0, "resumed: rms %.1f", rms_db(&b));
    }
    /* the keys play along, on each instrument */
    for (i = 0; i < I_N; i++) {
        stats_t a = {0};
        en_init();
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        en_set(P_KEYS, i);
        en_note(72, 100);
        run(1.0, &a);
        en_note(72, 0);
        CHECK(db(a.peak) > -40.0, "a key (%s): peak %.1f dB", en_inst_name(i), db(a.peak));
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
            run(1.0, &a);
            no = en_track_no;
            run(500.0, &a);
            CHECK(en_track_no == no, "repeat (%s): moved on to %u", en_style_name(s), (unsigned)en_track_no);
            CHECK(a.nan == 0, "repeat NaN");
        }
    }
    cost(1);
    printf(fails ? "popamb_test: %d FAILED\n" : "popamb_test: all passed\n", fails);
    return fails != 0;
}

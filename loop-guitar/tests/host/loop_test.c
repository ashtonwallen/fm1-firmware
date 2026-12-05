/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LOOP GUITAR: ashtonwallen, 2026 */
/* The instrument on the host: the pure parts (titles, the styles' recipes, the mix's words) and the render: every
 * style makes sound, nothing is NaN, the peaks stay under -1 dBFS over long runs, pieces move on, a skip works,
 * resting is silent, the keys play along, repeat holds, each mix part off is silent. Then the render's cost, in ns a
 * frame (the CPU check: compare with AMB-1 Drift's busiest piece).
 *   loop_test                        the checks
 *   loop_test dump STYLE SEED        what a piece plays, pass by pass (fields, notes, the loop's level), to read
 *   loop_test arc STYLE SEED         a piece's level, brightness and loop fill every 10 s
 *   loop_test demos DIR              the demo clips: NN-<style>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   loop_test stem STYLE PART SEC FILE   a clip with only one mix part (0 guitar, 1 loop, 2 drone, 3 tape; -1 all) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "loop.h"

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
    double peak, sum2, d2;
    double last;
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
            if (!(j & 1)) {
                s->d2 += (v - s->last) * (v - s->last);
                s->last = v;
            }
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
static double rms(const stats_t *s) { return s->n ? sqrt(s->sum2 / s->n) : 0.0; }
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

/* ---- the dump: what each pass plays */

static int last_pass = -1, bad_notes;
static uint16_t field_pcs;
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static int dump_on;
static void dbg_note(int pass, int half, int note, float vel, int role, int dur)
{
    char t[16];
    if (!(field_pcs >> (note % 12) & 1u))
        bad_notes++;
    if (!dump_on)
        return;
    if (pass != last_pass) {
        printf("\n  pass %3d  fb %.2f  loop %.2f |", pass, (double)en_dbg_fb, (double)en_loop_level);
        last_pass = pass;
    }
    nname(note, t);
    printf(" %s@%d/%d%s%s", t, half, dur, vel > 0.7f ? "!" : "", role == R_LEAD ? "*" : "");
}
static void dbg_field(int pass, int field, int root, uint16_t pcs)
{
    char t[16];
    field_pcs = pcs;
    if (!dump_on)
        return;
    en_field_name(field, root, t);
    printf("\n  == pass %d: %s", pass, t);
}

static int dump(int st, uint32_t seed)
{
    stats_t a = {0};
    char t[32];
    uint32_t tp0;
    dump_on = 1;
    en_dbg_note = dbg_note;
    en_dbg_field = dbg_field;
    en_init();
    style(st);
    en_set(P_LENGTH, 1);
    en_track(0, seed);
    en_play(1);
    run(0.05, &a);
    en_title(en_track_seed, t);
    printf("# %s: '%s', %s %s, loop %u ms, %u s", en_style_name(st), t, EN_NOTE_NAME[en_key], en_mode_name(en_mode),
           (unsigned)en_loop_ms, (unsigned)(en_track_len_ms / 1000u));
    tp0 = en_tracks_played;
    while (en_tracks_played == tp0)
        run(1.0, &a);
    printf("\n# peak %.1f dB, rms %.1f dB, max voices %u, out-of-field notes %d\n", db(a.peak), db(rms(&a)),
           (unsigned)a.maxv, bad_notes);
    return 0;
}

static int arc(int st, uint32_t seed)
{
    uint32_t tp0;
    int t = 0;
    en_init();
    style(st);
    en_set(P_LENGTH, 1);
    en_track(0, seed);
    en_play(1);
    { stats_t z = {0}; run(0.05, &z); }
    tp0 = en_tracks_played;
    while (en_tracks_played == tp0 && t < 1200) {
        stats_t a = {0};
        run(10.0, &a);
        t += 10;
        printf("%4d s  phase %d pass %3u  rms %6.1f dB  peak %6.1f  bright %5.2f  loop %.3f  voices %u\n", t, en_phase,
               (unsigned)en_pass, db(rms(&a)), db(a.peak), sqrt(a.d2 / (a.n / 2 + 1)) / (rms(&a) + 1e-9), (double)en_loop_level,
               a.maxv);
    }
    return 0;
}

static void style_file(int i, char *name)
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
        en_track(0, 0xFE170000u + (uint32_t)i * 7919u);
        en_play(1);
        run(70.0, &a);                           /* the loop has gathered */
        style_file(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &a);
        wav_close();
        printf("%s\n", path);
    }
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    en_init();
    style(0);
    en_track(0, 0x4C4F4F50u);
    en_play(1);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (peak %.1f dB)\n", path, db(a.peak));
    return 0;
}

static void solo(int part)                       /* one mix part (or all: -1) */
{
    int k;
    for (k = 0; k < 4; k++)
        en_set(P_MGTR + k, part < 0 || part == k ? EN_MIX_UNITY : 0);
}

static int stem(int st, int part, double sec, const char *path)
{
    stats_t a = {0};
    en_init();
    style(st);
    solo(part);
    en_track(0, 0xFE170000u + (uint32_t)st * 7919u);
    en_play(1);
    run(60.0, &a);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s peak %.1f rms %.1f\n", path, db(a.peak), db(rms(&a)));
    return 0;
}

int main(int argc, char **argv)
{
    int i;
    char t[32], u[32];
    if (argc > 1 && !strcmp(argv[1], "cost"))
        goto cost;
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0));
    if (argc > 3 && !strcmp(argv[1], "arc"))
        return arc(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 3 && !strcmp(argv[1], "key")) {     /* one key, resting: its tuning and tone */
        stats_t a = {0};
        en_init();
        en_set(P_SWELL, 0);
        en_set(P_ROOM, 0);
        run(1.0, &a);
        en_note(atoi(argv[2]), 110);
        wav_open(argv[3]);
        run(3.0, &a);
        wav_close();
        return 0;
    }
    if (argc > 5 && !strcmp(argv[1], "stem"))
        return stem(atoi(argv[2]), atoi(argv[3]), atof(argv[4]), argv[5]);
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
    en_param_text(P_MLOOP, 0, t);
    CHECK(!strcmp(t, "Off"), "mix off: '%s'", t);
    en_param_text(P_MLOOP, EN_MIX_UNITY, t);
    CHECK(!strcmp(t, "0 dB"), "mix unity: '%s'", t);
    en_param_text(P_MLOOP, 100, t);
    CHECK(!strcmp(t, "+6 dB"), "mix top: '%s'", t);
    en_param_text(P_LOOP, 45, t);
    CHECK(!strcmp(t, "4.5 s"), "loop: '%s'", t);
    /* every style: sound within seconds, every note in its field, bounded over a long run, pieces move on */
    en_dbg_note = dbg_note;
    en_dbg_field = dbg_field;
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a0 = {0}, a = {0}, b = {0};
        uint32_t tr0;
        en_init();
        style(i);
        en_set(P_LENGTH, 0);                     /* the shortest pieces: several in the run */
        en_track((uint32_t)i * 10u, 0xC0FFEEu + (uint32_t)i);
        en_play(1);
        run(4.0, &a0);
        run(56.0, &a);
        tr0 = en_tracks_played;
        run(600.0, &b);
        printf("%-16s first 4 s %5.1f dB; minute rms %5.1f dB peak %5.1f dB; next 10 min peak %5.1f dB, rms %5.1f dB, "
               "pieces %u, voices %u\n",
               en_style_name(i), db(a0.peak), db(rms(&a)), db(a.peak), db(b.peak), db(rms(&b)),
               (unsigned)(en_tracks_played - tr0), (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(db(a0.peak) > -45.0, "%s: no sound at first", en_style_name(i));
        CHECK(db(rms(&a)) > -34.0, "%s: too quiet", en_style_name(i));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
        CHECK(en_tracks_played - tr0 >= 2, "%s: pieces did not move on", en_style_name(i));
    }
    CHECK(bad_notes == 0, "%d notes outside their field", bad_notes);
    /* the extremes: everything up, then down */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(3);
        for (k = 0; k < P_NPARAMS; k++)
            if (k != P_LENGTH)
                en_set(k, en_param_info(k)->hi);
        en_play(1);
        run(400.0, &a);
        printf("everything up: peak %.1f dB rms %.1f dB voices %u\n", db(a.peak), db(rms(&a)), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything up: peak %.1f", db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        for (k = P_MGTR; k < P_NPARAMS; k++)
            en_set(k, EN_MIX_UNITY);
        memset(&a, 0, sizeof a);
        run(200.0, &a);
        printf("everything down: peak %.1f dB rms %.1f dB\n", db(a.peak), db(rms(&a)));
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -50.0, "everything down still plays: %.1f", db(a.peak));
    }
    /* the mix: each part alone sounds; everything off is silence */
    {
        int part;
        double alone[4];
        for (part = -1; part < 5; part++) {
            stats_t a = {0};
            int k;
            en_init();
            style(3);
            if (part == 4)
                for (k = 0; k < 4; k++)
                    en_set(P_MGTR + k, 0);
            else
                solo(part);
            en_play(1);
            run(70.0, &a);
            memset(&a, 0, sizeof a);
            run(20.0, &a);
            printf("mix %s: rms %.1f dB peak %.1f dB\n",
                   part < 0 ? "all" : part == 4 ? "none" : (const char *[]){"guitar", "loop", "drone", "tape"}[part],
                   db(rms(&a)), db(a.peak));
            if (part >= 0 && part < 4)
                alone[part] = db(rms(&a));
            if (part == 4)
                CHECK(db(a.peak) < -90.0, "every part off: peak %.1f dB", db(a.peak));
        }
        CHECK(alone[0] > -45.0 && alone[1] > -45.0 && alone[2] > -55.0 && alone[3] > -80.0 && alone[3] < -45.0,
              "a part alone: %.1f %.1f %.1f %.1f", alone[0], alone[1], alone[2], alone[3]);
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
        run(30.0, &a);
        en_play(0);
        run(6.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(10.0, &b);
        CHECK(db(rms(&b)) > -45.0, "resumed: rms %.1f", db(rms(&b)));
    }
    /* the keys play along */
    {
        stats_t a = {0};
        en_init();
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        en_note(60, 100);
        run(1.5, &a);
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
            run(1.0, &a);
            no = en_track_no;
            run(600.0, &a);
            CHECK(en_track_no == no, "repeat (%s): moved on to %u", en_style_name(s), (unsigned)en_track_no);
            CHECK(a.nan == 0 && db(a.peak) < -1.0, "repeat (%s): NaN or peak %.1f", en_style_name(s), db(a.peak));
        }
    }
    /* the cost: ns a frame, each style as it is, then with Pace full and every string sounding ("cost": only this) */
cost:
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
                    en_set(P_PACE, 100), en_set(P_DRIVE, 100);
                en_play(1);
                for (b = 0; b < 8000; b++)
                    en_render(buf, 256, 4096);
                t0 = now();
                for (b = 0; b < 12000; b++) {
                    en_render(buf, 256, 4096);
                    mv = en_voices > mv ? en_voices : mv;
                }
                dt = (now() - t0) / (12000.0 * 256.0) * 1e9;
                printf("  %-16s%s %.1f ns/frame, %d strings at most\n", en_style_name(i), pass ? " busy:" : "", dt, mv);
                if (dt > worst)
                    worst = dt, wi = i + pass * 100;
            }
        printf("render: busiest %s%s %.1f ns/frame\n", en_style_name(wi % 100), wi >= 100 ? " (busy)" : "", worst);
        {
            double t0, dt;
            int b, n;
            en_init();
            for (b = 0; b < 2000; b++)
                en_render(buf, 256, 4096);
            for (n = 0; n < 6; n++)
                en_note(45 + n * 5, 100);
            t0 = now();
            for (b = 0; b < 400; b++)
                en_render(buf, 256, 4096);
            dt = (now() - t0) / (400.0 * 256.0) * 1e9;
            printf("render: six strings held, the loop and drone running %.1f ns/frame\n", dt);
        }
    }
    printf(fails ? "loop_test: %d FAILED\n" : "loop_test: all passed\n", fails);
    return fails != 0;
}

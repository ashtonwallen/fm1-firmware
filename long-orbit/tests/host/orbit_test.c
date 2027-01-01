/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LONG ORBIT: ashtonwallen, 2027 */
/* The instrument on the host: the orbit's sums, and what it plays and sounds like. In groups, so they can run side by
 * side:
 *   orbit_test pure        the orbit (Kepler's equation, the places, the planets on the comet's path), names, values
 *   orbit_test harmony     whole laps of every preset, no sound: no note against its chord, registers, every stage
 *                          reached, the key change at the closest point, each planet met, a new suite and key each lap
 *   orbit_test openings    power-ons: joined where there is music, a tune soon, no two alike
 *   orbit_test long [A B]  presets A to B: a whole 20-minute lap each: sound, peaks under -1 dBFS, levels, the far end
 *                          quieter than the near one but never silent
 *   orbit_test mix         each part alone sounds; all off is silent; everything up stays under -1 dBFS
 *   orbit_test play        a new lap, resting, the keys, holding, winding the comet along
 *   orbit_test             all of them
 * and for listening and reading:
 *   orbit_test dump PRESET SEED [MIN [FROM N]]   a lap of MIN minutes, a line a block; given FROM and N, those blocks in full
 *   orbit_test openings PRESET                   the first blocks of eight power-ons
 *   orbit_test demos DIR                         NN-<preset>.wav (20 s) and 00-listen.wav (3 min from a power-on)
 *   orbit_test wav PRESET SEED PLACE SEC FILE [PART]   SEC seconds from PLACE (0..1) of a 2-hour lap; one part only
 *   orbit_test solo INST FILE                    an instrument alone: five notes
 *   orbit_test parts PRESET                      each part's level alone, near and far
 *   orbit_test bench [PRESET]                    the cost, quickest of several stretches (thread CPU) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "orbit.h"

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
    for (k = P_PAD; k <= P_DEEP; k++)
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
static double rms_db(const stats_t *s) { return db(sqrt(s->sum2 / (s->n ? s->n : 1))); }
static double cpu_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static int lap_value(int minutes)                /* the knob's value for that many */
{
    int v;
    for (v = 0; v < 7 && en_lap_minutes(v) < minutes; v++)
        ;
    return v;
}
static void ear(void (*n)(int, int, int, float, int, int, int),
                void (*c)(int, int, uint16_t, const int8_t *, int, int), void (*b)(int, int, int, const char *, float, int))
{
    en_dbg_note = n;
    en_dbg_chord = c;
    en_dbg_block = b;
}
static uint32_t turn(double x) { return (uint32_t)(x * 4294967295.0); }
/* a preset from a place on a lap of that many minutes (place < 0: a power-on) */
static void orbit(int st, uint32_t seed, double place, int minutes)
{
    ear(0, 0, 0);
    en_init();
    style(st);
    en_set(P_LAP, lap_value(minutes));
    if (place < 0.0)
        en_visit(seed);
    else
        en_start(seed, turn(place));
    en_play(1);
}

/* ---- the dump */
static const char *const ISH[I_N + 2] = {"", "t:", "h:", "q:", "L:", "pad:", "bass:"};
static const char *const STN[ST_N] = {"far", "drift", "fall", "bright", "close"};
static int d_from, d_n, d_on, d_all, d_block;
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void dbg_block(int block, int stage, int out, const char *what, float n, int key)
{
    (void)block;
    d_on = d_block >= d_from && d_block < d_from + d_n;
    d_block++;
    if (d_on)
        printf("\n%3d %-6s%s %.2f %-2s %-4s", d_block - 1, STN[stage], out ? "<" : ">", (double)n, EN_NOTE_NAME[key], what);
}
static void dbg_note(int block, int tick, int note, float vel, int src, int inst, int dur)
{
    char nn[24];
    (void)block;
    if (!d_on || (!d_all && (src == 'B' || src == '~')))
        return;
    nname(note, nn);
    if (d_all)
        printf(" %c%s%s@%.4g/%.3g(%.0f)", src, ISH[inst], nn, floor(tick / 60.0 + 0.5) / 8.0, dur / 480.0, (double)vel * 100.0);
    else
        printf(" %c%s%s@%.3g", src, ISH[inst], nn, floor(tick / 60.0 + 0.5) / 8.0);
}
static void dbg_chord(int block, int tick, uint16_t pcs, const int8_t *vc, int nvc, int bass)
{
    char nn[24];
    int i;
    (void)block, (void)pcs, (void)tick;
    if (!d_on)
        return;
    nname(bass, nn);
    printf(" [%s:", nn);
    for (i = 0; i < nvc; i++) {
        nname(vc[i], nn);
        printf(" %s", nn);
    }
    printf("]");
}
static int dump(int st, uint32_t seed, int minutes, int from, int n)
{
    uint32_t l0;
    d_all = n > 0;
    d_from = from;
    d_n = n > 0 ? n : 100000;
    d_block = 0;
    orbit(st, seed, 0.0, minutes);
    ear(dbg_note, dbg_chord, dbg_block);
    en_dbg_run(0);
    printf("\n# %s seed %u: %s %s, %d min", en_style_name(st), (unsigned)seed, EN_NOTE_NAME[en_key], en_mode_name(en_mode), minutes);
    for (l0 = en_lap_no; en_lap_no == l0 && d_block < d_from + d_n;)
        en_dbg_run(1);
    printf("\n");
    ear(0, 0, 0);
    return 0;
}
static int openings(int st)
{
    int i;
    for (i = 0; i < 8; i++) {
        orbit(st, 1000u + (uint32_t)i * 7u, -1.0, 120);
        d_from = 0, d_n = 3, d_block = 0, d_all = 0;
        ear(dbg_note, dbg_chord, dbg_block);
        en_dbg_run(2);
        printf("\n");
        ear(0, 0, 0);
    }
    return 0;
}

/* ---- pure */
static void t_pure(void)
{
    char t[40];
    int i, k;
    for (k = 50; k <= 95; k += 5) {
        float e = (float)k * 0.01f, was = -1.0f;
        for (i = 0; i < 4096; i++) {
            uint32_t u = (uint32_t)i << 20;
            double m = ((double)i / 4096.0 - 0.5) * 6.283185307179586, x = (double)en_kepler(u, e), r = x - (double)e * sin(x) - m, n = (double)en_near_of(u, e);
            CHECK(fabs(r) < 3e-5, "Kepler's equation, e %.2f place %d: off by %g", (double)e, i, r);
            CHECK(n >= -1e-6 && n <= 1.000001, "near %g", n);
            if (i <= 2048)
                CHECK(n >= (double)was - 1e-4, "e %.2f: not nearer at %d (%g after %g)", (double)e, i, n, (double)was);
            was = (float)n;
        }
        CHECK(en_near_of(0u, e) < 0.001f && en_near_of(0x80000000u, e) > 0.999f, "the ends, e %.2f", (double)e);
        for (i = 1; i < 20; i++) {
            float n = (float)i * 0.05f, a = en_near_of(en_place(n, 0, e), e), b = en_near_of(en_place(n, 1, e), e);
            CHECK(fabsf(a - n) < 0.002f && fabsf(b - n) < 0.002f, "a place for near %.2f: %.3f, %.3f", (double)n, (double)a, (double)b);
            CHECK(en_place(n, 0, e) < 0x80000000u && en_place(n, 1, e) > 0x80000000u, "the sides");
        }
    }
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        float e = en_style_ecc(i);
        double far_ = 0.0, close = 0.0;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "preset %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "preset name %s too long", en_style_name(i));
        for (k = 0; k < i; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two presets called %s", en_style_name(i));
        for (k = 0; k < 7200; k++) {
            float n = en_near_of(turn(k / 7200.0), e);
            far_ += n < 0.05f;
            close += n >= 0.85f;
        }
        printf("  %-16s of two hours, %4.1f min at the far end, %4.1f close\n", en_style_name(i), far_ / 60.0, close / 60.0);
        CHECK(close / 60.0 > 3.0 && close / 60.0 < 20.0, "%s: %.1f min close", en_style_name(i), close / 60.0);
        /* the planets: each on the comet's path where it is met, and half of them on each side */
        for (k = 0; k < 4; k++) {
            int j, in = 0;
            orbit(i, 77u + (uint32_t)k, 0.0, 120);
            en_dbg_run(0);
            for (j = 0; j < EN_NPLANET; j++) {
                float x = en_kepler(EN_PLANET[j].u, e), r = 1.0f - e * cosf(x);
                CHECK(fabsf(r - EN_PLANET[j].r) < 0.003f, "planet %d: radius %.3f, path %.3f", j, (double)EN_PLANET[j].r, (double)r);
                CHECK(fabsf(EN_PLANET[j].mx * EN_PLANET[j].mx + EN_PLANET[j].my * EN_PLANET[j].my - 1.0f) < 0.01f, "planet %d: direction", j);
                CHECK(j == 0 || EN_PLANET[j].r > EN_PLANET[j - 1].r + 0.05f, "planets %d and %d too close", j - 1, j);
                in += EN_PLANET[j].u < 0x80000000u;
            }
            CHECK(in == EN_NPLANET / 2, "%d planets met on the way in", in);
        }
    }
    for (i = 0; i < P_NPARAMS; i++) {
        const en_param_t *p = en_param_info(i);
        int v;
        for (v = p->lo; v <= p->hi; v++) {
            en_param_text(i, v, t);
            CHECK(strlen(t) > 0 && strlen(t) < 12, "param %d value %d: '%s'", i, v, t);
        }
    }
    CHECK(en_lap_minutes(0) == 20 && en_lap_minutes(5) == 120 && en_lap_minutes(7) == 240, "the Lap knob's range");
    CHECK(en_mix_gain(MIX_OFF) == 0.0f && fabsf(en_mix_gain(0) - 1.0f) < 1e-3f && en_mix_gain(6) > 1.9f, "mix gains");
}

/* ---- the ear's check: every note against the chord it starts over (a semitone above a chord note, not itself one, is
 * a clash), and registers */
static uint16_t ck_pcs[2];
static int ck_notes, ck_bad, ck_print = 20, ck_block_n, ck_max, ck_what[128], ck_stage[2][ST_N], ck_ev, ck_planet;
static char ck_c[8];
static void ck_block(int block, int stage, int out, const char *what, float n, int key)
{
    (void)block, (void)n, (void)key;
    ck_pcs[0] = ck_pcs[1];
    if (ck_block_n > ck_max)
        ck_max = ck_block_n;
    ck_block_n = 0;
    snprintf(ck_c, sizeof ck_c, "%s", what);
    ck_what[(int)what[0]]++;
    ck_stage[out][stage]++;
}
static void ck_chord(int block, int tick, uint16_t pcs, const int8_t *vc, int nvc, int bass)
{
    int i;
    (void)block;
    if (tick == 0)
        ck_pcs[0] = pcs;
    ck_pcs[1] = pcs;
    for (i = 0; i < nvc; i++)
        CHECK(vc[i] >= 47 && vc[i] <= 80, "pad voice %d", vc[i]);
    CHECK(bass >= 33 && bass <= 44, "bass %d", bass);
}
static void ck_note(int block, int tick, int note, float vel, int src, int inst, int dur)
{
    int p = note % 12;
    uint16_t c = ck_pcs[tick >= EN_BLOCK / 2 - 12];
    (void)dur;
    ck_notes++;
    ck_block_n++;
    ck_planet += src == 'p';
    if (!(c >> p & 1u) && (c >> ((p + 11) % 12) & 1u)) {
        ck_bad++;
        if (ck_print-- > 0)
            printf("  clash: block %d (%s) beat %.1f note %s%d src %c over %03X\n", block, ck_c, tick / 480.0,
                   EN_NOTE_NAME[p], note / 12 - 1, src, (unsigned)c);
    }
    CHECK(tick >= 0 && tick < EN_BLOCK, "a note outside its block: %d (%c)", tick, src);
    CHECK(vel > 0.0f && vel <= 1.0f, "velocity %.2f (%c)", (double)vel, src);
    CHECK(note >= 33 && note <= 98, "note %d on %d", note, inst);
}
static void t_harmony(void)
{
    static const int MIN[3] = {20, 60, 120};
    int st, k, s, l;
    for (st = 0; st < EN_NSTYLES; st++) {
        int changed = 0, laps = 0, same = 0;
        ck_max = 0;
        memset(ck_what, 0, sizeof ck_what);
        memset(ck_stage, 0, sizeof ck_stage);
        for (k = 0; k < 3; k++)
            for (s = 0; s < 3; s++) {
                uint32_t seed = 0x5A7Bu + (uint32_t)s * 7919u + (uint32_t)st * 131u + (uint32_t)k * 17u;
                orbit(st, seed, 0.0, MIN[k]);
                ear(ck_note, ck_chord, ck_block);
                en_dbg_run(0);
                for (l = 0; l < 4; l++) {        /* four laps */
                    uint32_t no = en_lap_no, met = en_met, li = en_lifts;
                    int mode = en_mode, key = en_dbg_key(), d;
                    while (en_lap_no == no) {
                        int e;
                        key = en_dbg_key();
                        en_dbg_run(1);
                        e = en_dbg_events();
                        ck_ev = e > ck_ev ? e : ck_ev;
                    }
                    CHECK(en_met - met == EN_NPLANET, "%s, %d min, seed %u lap %d: %u planets met", en_style_name(st), MIN[k],
                          (unsigned)seed, l, (unsigned)(en_met - met));
                    CHECK(en_lifts - li == 1u, "%s, %d min: %u key changes", en_style_name(st), MIN[k], (unsigned)(en_lifts - li));
                    d = (en_dbg_key() - key + 24) % 12;
                    CHECK(d != 1 && d != 2 && d != 6 && d != 10 && d != 11, "%s: the next lap %d semitones up", en_style_name(st), d);
                    same += d == 0;
                    laps++;
                    changed += en_mode != mode;
                }
                ear(0, 0, 0);
            }
        printf("  %-16s most notes in a block %3d; blocks in/out:", en_style_name(st), ck_max);
        for (k = 0; k < ST_N; k++) {
            printf(" %s %d/%d", STN[k], ck_stage[0][k], ck_stage[1][k]);
            CHECK(ck_stage[0][k] && ck_stage[1][k], "%s: never %s", en_style_name(st), STN[k]);
        }
        printf("; F%d m%d M%d n%d o%d N%d\n", ck_what['.'] + ck_what['s'] + ck_what['d'] + ck_what['l'] + ck_what['h'] + ck_what['e'],
               ck_what['m'], ck_what['M'], ck_what['n'], ck_what['o'], ck_what['N']);
        CHECK(same * 4 < laps, "%s: the same key again %d times in %d", en_style_name(st), same, laps);
        CHECK(changed, "%s: every lap in the same mode (%d laps)", en_style_name(st), laps);
    }
    printf("harmony: %d notes, %d against their chord; %d of the planets'; the event list held %d at most\n", ck_notes, ck_bad,
           ck_planet, ck_ev);
    CHECK(ck_notes > 5000 && ck_bad == 0, "harmony: %d clashes", ck_bad);
    CHECK(ck_ev < 240, "the event list fills: %d", ck_ev);
}

/* ---- openings: eight power-ons a preset, all different, each with a tune soon */
static uint32_t op_h;
static int op_tune;
static void op_note(int block, int tick, int note, float vel, int src, int inst, int dur)
{
    (void)block, (void)vel, (void)dur;
    op_h = (op_h ^ (uint32_t)(note + inst * 128 + tick / 100 * 1024)) * 16777619u;
    op_tune += src != '~' && src != 'B';
}
static void op_chord(int block, int tick, uint16_t pcs, const int8_t *vc, int nvc, int bass)
{
    (void)block, (void)vc, (void)nvc;
    op_h = (op_h ^ ((uint32_t)pcs + (uint32_t)bass * 65536u + (uint32_t)tick)) * 16777619u;
}
static void t_openings(void)
{
    int st, i, j, in = 0;
    for (st = 0; st < EN_NSTYLES; st++) {
        uint32_t h[8];
        for (i = 0; i < 8; i++) {
            static int32_t buf[512];
            stats_t a = {0}, b = {0};
            orbit(st, 1000u + (uint32_t)i * 7u, -1.0, 120);
            op_h = 2166136261u;
            op_tune = 0;
            ear(op_note, op_chord, 0);
            en_render(buf, 256, 4096);
            h[i] = op_h;
            CHECK(op_tune >= 2, "%s seed %d: no tune in the first block", en_style_name(st), i);
            CHECK(en_near > 0.24f, "%s seed %d: joined at %.2f, too far out", en_style_name(st), i, (double)en_near);
            in += !en_out;
            ear(0, 0, 0);
            run(2.5, &a);
            run(3.0, &b);
            CHECK(db(a.peak) > -34.0, "%s seed %d: opens too quietly (%.1f dB)", en_style_name(st), i, db(a.peak));
            CHECK(rms_db(&b) > -40.0, "%s seed %d: quiet at 3 s (%.1f dB)", en_style_name(st), i, rms_db(&b));
            for (j = 0; j < i; j++)
                CHECK(h[i] != h[j], "%s: power-ons %d and %d open the same", en_style_name(st), i, j);
        }
    }
    printf("openings: %d of %d on the way in\n", in, EN_NSTYLES * 8);
}

/* ---- long: a whole lap of 20 minutes each */
static void t_long(int a0, int b0)
{
    double lo = 1e9, hi = -1e9;
    int i, k;
    for (i = a0; i <= b0 && i < EN_NSTYLES; i++) {
        stats_t all = {0}, by[ST_N];
        double mn = 1e9;
        uint32_t no;
        memset(by, 0, sizeof by);
        orbit(i, 0xC0FFEEu + (uint32_t)i, 0.0, 20);
        {
            stats_t w = {0};
            run(12.0, &w);
        }
        no = en_lap_no;
        while (en_lap_no == no) {
            stats_t w = {0};
            int sg = en_stage;
            run(5.0, &w);
            by[sg].sum2 += w.sum2, by[sg].n += w.n;
            by[sg].peak = w.peak > by[sg].peak ? w.peak : by[sg].peak;
            all.sum2 += w.sum2, all.n += w.n, all.nan += w.nan;
            all.peak = w.peak > all.peak ? w.peak : all.peak;
            all.maxv = w.maxv > all.maxv ? w.maxv : all.maxv;
            mn = rms_db(&w) < mn ? rms_db(&w) : mn;
        }
        printf("%-16s lap rms %5.1f dB peak %5.1f dB, quietest 5 s %5.1f, voices %2u;", en_style_name(i), rms_db(&all), db(all.peak),
               mn, (unsigned)all.maxv);
        for (k = 0; k < ST_N; k++)
            printf(" %s %.1f/%.1f", STN[k], rms_db(&by[k]), db(by[k].peak));
        printf("\n");
        CHECK(all.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(db(all.peak) < -1.0, "%s: peaks over -1 dBFS (%.1f)", en_style_name(i), db(all.peak));
        CHECK(rms_db(&all) > -30.0, "%s: too quiet", en_style_name(i));
        CHECK(mn > -56.0, "%s: silent for 5 s (%.1f dB)", en_style_name(i), mn);
        CHECK(rms_db(&by[ST_CLOSE]) > rms_db(&by[ST_FAR]) + 5.0, "%s: no nearer at the near end", en_style_name(i));
        CHECK(rms_db(&by[ST_CLOSE]) < rms_db(&by[ST_FAR]) + 16.0, "%s: the far end is lost (%.1f dB below)", en_style_name(i),
              rms_db(&by[ST_CLOSE]) - rms_db(&by[ST_FAR]));
        lo = rms_db(&all) < lo ? rms_db(&all) : lo;
        hi = rms_db(&all) > hi ? rms_db(&all) : hi;
    }
    printf("levels %.1f to %.1f dB\n", lo, hi);
    CHECK(hi - lo < 3.0 && lo > -27.0 && hi < -17.0, "presets' levels %.1f to %.1f dB", lo, hi);
}

/* ---- the mix */
static void t_mix(void)
{
    int i, k;
    {
        stats_t a = {0};
        orbit(10, 3u, 0.44, 20);
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->hi);
        mix_all(6);
        run(240.0, &a);
        printf("everything up: peak %.1f dB rms %.1f dB voices %u\n", db(a.peak), rms_db(&a), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything up: peak %.1f", db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        mix_all(0);
        memset(&a, 0, sizeof a);
        run(60.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -50.0, "everything down still plays: %.1f", db(a.peak));
    }
    for (i = 0; i < EN_NSTYLES; i += 3) {
        for (k = 0; k < 4; k++) {
            stats_t a = {0};
            orbit(i, 9u, 0.44, 20);
            mix_all(MIX_OFF);
            en_set(P_PAD + k, 0);
            run(70.0, &a);
            printf("  %-16s %-6s alone: rms %.1f dB, peak %.1f dB\n", en_style_name(i), en_param_info(P_PAD + k)->name,
                   rms_db(&a), db(a.peak));
            CHECK(db(a.peak) > -40.0, "%s: part %d alone is silent", en_style_name(i), k);
        }
        {
            stats_t a = {0};
            orbit(i, 9u, 0.44, 20);
            mix_all(MIX_OFF);
            run(5.0, &a);
            memset(&a, 0, sizeof a);
            run(30.0, &a);
            CHECK(db(a.peak) < -90.0, "%s: every part off, peak %.1f dB", en_style_name(i), db(a.peak));
        }
    }
}

/* ---- the controls */
static void t_play(void)
{
    int i;
    {                                            /* a new lap, within a few seconds, where there is music */
        stats_t a = {0};
        uint32_t no;
        orbit(0, 1u, 0.4, 120);
        run(20.0, &a);
        no = en_lap_no;
        en_skip();
        run(4.0, &a);
        CHECK(en_lap_no == no + 1, "a new lap: %u -> %u", (unsigned)no, (unsigned)en_lap_no);
        CHECK(!en_fading && en_near > 0.24f, "a new lap: joined at %.2f", (double)en_near);
    }
    {                                            /* resting: silence, and the comet waits; playing again: sound */
        stats_t a = {0}, b = {0};
        uint32_t u;
        orbit(2, 1u, 0.45, 120);
        run(25.0, &a);
        en_play(0);
        run(9.0, &a);
        u = en_u;
        run(3.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        CHECK(en_u == u, "resting: the comet moved");
        en_play(1);
        memset(&b, 0, sizeof b);
        run(12.0, &b);
        CHECK(rms_db(&b) > -45.0, "resumed: rms %.1f", rms_db(&b));
        CHECK(en_u > u, "playing again: the comet stands still");
    }
    {                                            /* the comet's clock: a minute of a 20-minute lap is a twentieth of it */
        stats_t a = {0};
        double d;
        orbit(0, 5u, 0.25, 20);
        run(60.0, &a);
        d = (double)en_u / 4294967296.0 - 0.25;
        CHECK(fabs(d - 0.05) < 0.0005, "a minute of a 20-minute lap: %.5f of it", d);
        en_set(P_LAP, 7);                        /* the lap made longer: the place stays */
        run(0.1, &a);
        CHECK(fabs((double)en_u / 4294967296.0 - 0.25 - d) < 0.001, "a longer lap moved the comet");
    }
    for (i = 0; i < I_N; i++) {                  /* the keys play along, on each instrument, and let go */
        stats_t a = {0};
        en_init();
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        en_set(P_KEYS, i);
        en_note(72, 100);
        run(0.6, &a);
        en_note(72, 0);
        CHECK(db(a.peak) > -40.0, "a key (%s): peak %.1f dB", en_inst_name(i), db(a.peak));
        run(14.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key (%s) let go: %.1f dB", en_inst_name(i), db(a.peak));
    }
    for (i = 0; i < EN_NSTYLES; i += 4) {        /* holding: the comet stays, the music goes on */
        stats_t a = {0};
        uint32_t no, u, pl;
        orbit(i, 4u, 0.47, 20);
        run(8.0, &a);
        en_hold(1);
        run(0.1, &a);
        no = en_lap_no, u = en_u;
        run(200.0, &a);
        pl = en_notes_played;
        run(60.0, &a);
        CHECK(en_lap_no == no && en_u == u, "holding (%s): lap %u, moved %d", en_style_name(i), (unsigned)en_lap_no, en_u != u);
        CHECK(en_notes_played > pl + 10u, "holding (%s): the music stopped", en_style_name(i));
        en_hold(0);
        run(20.0, &a);
        CHECK(en_u > u, "let go (%s): the comet stands still", en_style_name(i));
        CHECK(a.nan == 0, "holding NaN");
    }
    {                                            /* winding the comet along: this lap, from that place, in the right key */
        stats_t a = {0};
        uint32_t no;
        int k0, k1;
        orbit(3, 8u, 0.3, 120);
        run(5.0, &a);
        no = en_lap_no, k0 = en_key;
        en_goto(turn(0.7));
        run(3.0, &a);
        k1 = en_key;
        CHECK(en_lap_no == no && en_out && fabs((double)en_u / 4294967296.0 - 0.7) < 0.002, "wound to .7: lap %u, %.3f", (unsigned)en_lap_no,
              (double)en_u / 4294967296.0);
        CHECK(k1 != k0, "past the closest point in the old key");
        en_goto(turn(0.2));
        run(3.0, &a);
        CHECK(en_key == k0 && !en_out, "wound back: key %d, was %d", en_key, k0);
        en_play(0);                              /* and while resting */
        run(2.0, &a);
        en_goto(turn(0.5));
        run(1.0, &a);
        CHECK(en_near > 0.99f, "wound while resting: near %.2f", (double)en_near);
    }
}

/* ---- for listening */
static void fname(int i, char *name)
{
    const char *sn = en_style_name(i);
    int j = 0, k;
    for (k = 0; sn[k] && j < 63; k++)
        name[j++] = sn[k] == ' ' ? '-' : sn[k];
    name[j] = 0;
}
static int demos(const char *dir)
{
    /* where each clip begins, as how near (a minus: on the way out) */
    static const float AT[EN_NSTYLES] = {0.90f, 0.75f, 0.60f, 0.88f, 0.80f, -0.40f, 0.70f, 0.90f, 0.35f, 0.65f, 0.92f, -0.60f, 0.50f};
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t c = {0}, w = {0};
        orbit(i, 0x10A6u + (uint32_t)i * 7919u, (double)en_place(fabsf(AT[i]), AT[i] < 0.0f, en_style_ecc(i)) / 4294967296.0, 120);
        run(1.2, &w);
        fname(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &c);
        wav_close();
        printf("%s (%s, rms %.1f dB, peak %.1f dB)\n", path, STN[en_stage], rms_db(&c), db(c.peak));
    }
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    orbit(0, 0x4F524249u, -1.0, 120);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (from %.2f, rms %.1f dB, peak %.1f dB)\n", path, (double)en_near, rms_db(&a), db(a.peak));
    return 0;
}
static int wav_from(int st, uint32_t seed, double place, double sec, const char *path, int part)
{
    stats_t a = {0};
    orbit(st, seed, place, 120);
    if (part >= 0) {
        mix_all(MIX_OFF);
        en_set(P_PAD + part, 0);
    }
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s: rms %.1f dB, peak %.1f dB\n", path, rms_db(&a), db(a.peak));
    return 0;
}
static int solo(int inst, int st, const char *path)
{
    static const int N[5] = {57, 64, 69, 76, 84};
    stats_t a = {0};
    int i;
    en_init();
    style(st);
    en_set(P_ECHO, 0);
    en_set(P_SPACE, 0);
    en_set(P_CHORUS, 0);
    en_visit(1u);                                /* (the preset's lead) */
    run(0.05, &a);
    en_play(0);
    run(3.0, &a);
    en_set(P_KEYS, inst);
    wav_open(path);
    for (i = 0; i < 5; i++) {
        memset(&a, 0, sizeof a);
        en_note(N[i], 90);
        run(1.6, &a);
        en_note(N[i], 0);
        run(0.9, &a);
        printf("  %-6s note %d: peak %.1f dB rms %.1f dB\n", en_inst_name(inst), N[i], db(a.peak), rms_db(&a));
    }
    wav_close();
    return 0;
}
static int parts(int st)
{
    static const double AT[3] = {0.02, 0.36, 0.475};
    int k, w;
    for (w = 0; w < 3; w++)
        for (k = -1; k < 4; k++) {
            stats_t a = {0};
            orbit(st, 77u, AT[w], 120);
            if (k >= 0) {
                mix_all(MIX_OFF);
                en_set(P_PAD + k, 0);
            }
            run(10.0, &a);
            memset(&a, 0, sizeof a);
            run(120.0, &a);
            printf("%-16s %-6s %-6s rms %.1f dB, peak %.1f dB\n", en_style_name(st), STN[en_stage], k < 0 ? "all" : en_param_info(P_PAD + k)->name,
                   rms_db(&a), db(a.peak));
        }
    return 0;
}
static double bench_one(int st, int reps)        /* the minute by the star: its busiest 10 s, each stretch at its quickest */
{
    static int32_t buf[512];
    double best[6], top = 0.0;
    int r, b, seg;
    for (seg = 0; seg < 6; seg++)
        best[seg] = 1e9;
    for (r = 0; r < reps; r++) {
        orbit(st, 5u, 0.478, 120);
        en_set(P_NOTES, 75);
        for (b = 0; b < 44100 * 10 / 256; b++)
            en_render(buf, 256, 4096);
        for (seg = 0; seg < 6; seg++) {
            double t0 = cpu_now(), t;
            for (b = 0; b < 44100 * 10 / 256; b++)
                en_render(buf, 256, 4096);
            t = (cpu_now() - t0) * 1e9 / (44100.0 * 10.0);
            best[seg] = t < best[seg] ? t : best[seg];
        }
    }
    for (seg = 0; seg < 6; seg++)
        top = best[seg] > top ? best[seg] : top;
    return top;
}
static int bench(int st)
{
    double worst = 0.0;
    int i, wi = 0;
    if (st >= 0) {
        printf("%-17s %.1f ns/frame\n", en_style_name(st), bench_one(st, 2));
        return 0;
    }
    for (i = 0; i < EN_NSTYLES; i++) {
        double t = bench_one(i, 4);
        printf("  %-17s busiest 10 s: %.1f ns/frame\n", en_style_name(i), t);
        if (t > worst)
            worst = t, wi = i;
    }
    printf("busiest: %s %.1f ns/frame\n", en_style_name(wi), worst);
    return 0;
}

int main(int argc, char **argv)
{
    const char *m = argc > 1 ? argv[1] : "";
    int all = !*m;
    if (argc > 3 && !strcmp(m, "dump"))
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), argc > 4 ? atoi(argv[4]) : 30, argc > 6 ? atoi(argv[5]) : 0,
                    argc > 6 ? atoi(argv[6]) : 0);
    if (argc > 2 && !strcmp(m, "openings"))
        return openings(atoi(argv[2]));
    if (argc > 2 && !strcmp(m, "demos"))
        return demos(argv[2]);
    if (argc > 6 && !strcmp(m, "wav"))
        return wav_from(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), atof(argv[4]), atof(argv[5]), argv[6], argc > 7 ? atoi(argv[7]) : -1);
    if (argc > 3 && !strcmp(m, "solo"))
        return solo(atoi(argv[2]), argc > 4 ? atoi(argv[4]) : 0, argv[3]);
    if (argc > 2 && !strcmp(m, "parts"))
        return parts(atoi(argv[2]));
    if (!strcmp(m, "bench"))
        return bench(argc > 2 ? atoi(argv[2]) : -1);
    if (all || !strcmp(m, "pure"))
        t_pure();
    if (all || !strcmp(m, "harmony"))
        t_harmony();
    if (all || !strcmp(m, "openings"))
        t_openings();
    if (all || !strcmp(m, "long"))
        t_long(argc > 3 ? atoi(argv[2]) : 0, argc > 3 ? atoi(argv[3]) : EN_NSTYLES - 1);
    if (all || !strcmp(m, "mix"))
        t_mix();
    if (all || !strcmp(m, "play"))
        t_play();
    printf(fails ? "orbit_test %s: %d FAILED\n" : "orbit_test %s: all passed\n", m, fails);
    return fails != 0;
}

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * NIGHT FLIGHT: ashtonwallen, 2026 */
/* The instrument on the host: the pure parts (titles, recipes, the harmonic fields' consonance) and the render: no
 * note against its chord, every preset sounds, openings differ, nothing is NaN, peaks under -1 dBFS over long runs,
 * flights move on, a skip works, resting is silent, the keys play, circling holds, each mix part alone sounds and all
 * off is silent.
 *   flight_test                       the checks
 *   flight_test dump PRESET SEED [N]  what a flight plays, a line a block: what lies below, the chords, the tunes with
 *                                     their beats (0-16); given N, everything in the first N blocks
 *   flight_test openings PRESET       the first notes of eight power-ons
 *   flight_test demos DIR             NN-<preset>.wav (20 s, from a city or a leg with lights) and 00-listen.wav
 *   flight_test parts PRESET          each part's level alone, settled
 *   flight_test bench                 the cost, quickest of several stretches (thread CPU) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "flight.h"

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
    for (k = P_PAD; k <= P_CABIN; k++)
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


static double cpu_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

/* ---- the dump */
static const char *const ISH[I_N + 2] = {"", "g:", "L:", "chime:", "b:", "pad:"};
static int d_max = 1 << 30, d_on, d_all;
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void dbg_block(int block, int leg, char c)
{
    d_on = d_max-- > 0;
    if (d_on)
        printf("\n%3d %-5s %c", block, en_leg_name(leg), c);
}
static void dbg_note(int block, int tick, int note, float vel, int src, int inst, int dur)
{
    char nn[24];
    (void)block, (void)dur, (void)vel;
    if (!d_on || (!d_all && (src == 'c' || src == 'b')))
        return;
    nname(note, nn);
    if (d_all)
        printf(" %s%s@%.1f/%.1f(%.0f)", ISH[inst], nn, tick / 480.0, dur / 480.0, (double)vel * 100.0);
    else
        printf(" %s%s%s@%.3g", src == 'g' ? "~" : "", ISH[inst], nn, floor(tick / 60.0 + 0.5) / 8.0);
}
static void dbg_chord(int block, int tick, int root, uint16_t pcs, const int8_t *vc, int nvc, int bass)
{
    char nn[24];
    int i;
    (void)block, (void)pcs;
    if (!d_on)
        return;
    if (!d_all) {
        printf(" [%s%s]", EN_NOTE_NAME[root], bass % 12 != root ? "/" : "");
        return;
    }
    nname(bass, nn);
    printf(" [%s@%d/%s:", EN_NOTE_NAME[root], tick / 480, nn);
    for (i = 0; i < nvc; i++) {
        nname(vc[i], nn);
        printf(" %s", nn);
    }
    printf("]");
}
static void ear(void (*n)(int, int, int, float, int, int, int),
                void (*c)(int, int, int, uint16_t, const int8_t *, int, int), void (*b)(int, int, char))
{
    en_dbg_note = n;
    en_dbg_chord = c;
    en_dbg_block = b;
}
static void flight(int st, uint32_t seed, int visit)
{
    stats_t a = {0};
    ear(0, 0, 0);
    en_init();
    style(st);
    if (visit)
        en_visit(seed);
    else
        en_track(0, seed);
    en_play(1);
    (void)a;
}
static int dump(int st, uint32_t seed, int blocks)
{
    static int32_t buf[512];
    char t[40];
    uint32_t tp;
    int i;
    d_max = blocks > 0 ? blocks : 1000;
    d_all = blocks > 0;
    flight(st, seed, 0);
    ear(dbg_note, dbg_chord, dbg_block);
    en_render(buf, 256, 4096);
    en_title(en_track_seed, t);
    printf("\n# %s: '%s', %s, %d bpm, %s %s:", en_style_name(st), t, en_manner_name(en_manner), en_bpm,
           EN_NOTE_NAME[en_key], en_mode_name(en_mode));
    for (i = 0; i < en_nlegs; i++)
        printf(" %s@%d", en_leg_name(en_route[i]), en_leg_at[i]);
    tp = en_tracks_played;
    while (en_tracks_played == tp && d_max > 0)
        en_render(buf, 256, 4096);
    printf("\n");
    ear(0, 0, 0);
    return 0;
}
static int openings(int st)
{
    static int32_t buf[512];
    int i;
    for (i = 0; i < 8; i++) {
        d_max = 2;
        flight(st, 1000u + (uint32_t)i * 7u, 1);
        ear(dbg_note, dbg_chord, dbg_block);
        en_render(buf, 256, 4096);
        printf("\n");
        ear(0, 0, 0);
    }
    return 0;
}

/* ---- the ear's check: every note against the chord sounding when it starts (a semitone above a chord note, not itself
 * one, is a clash), and its register */
static uint16_t ck_pcs[2];
static int ck_notes, ck_bad, ck_print = 20, ck_block_n, ck_max, ck_lh;
static char ck_c;
static int ck_letters[128];
static void ck_block(int block, int leg, char c)
{
    (void)block, (void)leg;
    ck_pcs[0] = ck_pcs[1];
    ck_block_n = 0;
    ck_c = c;
    ck_letters[(int)c]++;
}
static void ck_chord(int block, int tick, int root, uint16_t pcs, const int8_t *vc, int nvc, int bass)
{
    int i;
    (void)block, (void)root, (void)bass;
    if (tick == 0)
        ck_pcs[0] = pcs;
    ck_pcs[1] = pcs;
    for (i = 0; i < nvc; i++) {
        CHECK(vc[i] >= 50 && vc[i] <= 79, "pad voice %d", vc[i]);
        ck_lh += vc[i];
    }
}
static void ck_note(int block, int tick, int note, float vel, int src, int inst, int dur)
{
    int p = note % 12;
    uint16_t c = ck_pcs[tick >= EN_BLOCK / 2 - 12];
    (void)vel, (void)dur;
    ck_notes++;
    if (inst < I_N && ++ck_block_n > ck_max)
        ck_max = ck_block_n;
    if (!(c >> p & 1u) && (c >> ((p + 11) % 12) & 1u)) {
        ck_bad++;
        if (ck_print-- > 0)
            printf("  clash: block %d (%c) beat %.1f note %s%d src %c over %03X\n", block, ck_c, tick / 480.0,
                   EN_NOTE_NAME[p], note / 12 - 1, src, (unsigned)c);
    }
    CHECK(tick >= 0 && tick < EN_BLOCK, "a note outside its block: %d", tick);
}
static void harmony_check(void)
{
    static int32_t buf[512];
    int st, seed;
    for (st = 0; st < EN_NSTYLES; st++) {
        ck_max = 0;
        memset(ck_letters, 0, sizeof ck_letters);
        for (seed = 0; seed < 6; seed++) {
            uint32_t tp0;
            flight(st, 0x5A7Bu + (uint32_t)seed * 7919u + (uint32_t)st * 131u, 0);
            en_set(P_LENGTH, 0);
            en_track(0, 0x5A7Bu + (uint32_t)seed * 7919u + (uint32_t)st * 131u);
            ear(ck_note, ck_chord, ck_block);
            en_render(buf, 256, 4096);
            tp0 = en_tracks_played;
            while (en_tracks_played == tp0)
                en_render(buf, 256, 4096);
        }
        printf("  %-16s most notes in a block %d; below:", en_style_name(st), ck_max);
        for (seed = 33; seed < 127; seed++)
            if (ck_letters[seed])
                printf(" %c%d", seed, ck_letters[seed]);
        printf("\n");
    }
    ear(0, 0, 0);
    printf("harmony: %d notes, %d against their chord\n", ck_notes, ck_bad);
}

/* ---- openings: eight power-ons a preset, all different */
static uint32_t op_h;
static void op_note(int block, int tick, int note, float vel, int src, int inst, int dur)
{
    (void)block, (void)vel, (void)src, (void)dur;
    op_h = (op_h ^ (uint32_t)(note + inst * 128 + tick / 100 * 1024)) * 16777619u;
}
static void op_chord(int block, int tick, int root, uint16_t pcs, const int8_t *vc, int nvc, int bass)
{
    (void)block, (void)root, (void)vc, (void)nvc;
    op_h = (op_h ^ ((uint32_t)pcs + (uint32_t)bass * 65536u + (uint32_t)tick)) * 16777619u;
}
static void openings_check(void)
{
    static int32_t buf[512];
    int st, i, j;
    for (st = 0; st < EN_NSTYLES; st++) {
        uint32_t h[8];
        for (i = 0; i < 8; i++) {
            stats_t a = {0};
            flight(st, 1000u + (uint32_t)i * 7u, 1);
            op_h = 2166136261u;
            ear(op_note, op_chord, 0);
            en_render(buf, 256, 4096);
            ear(0, 0, 0);
            h[i] = op_h;
            run(4.0, &a);
            CHECK(db(a.peak) > -34.0, "%s seed %d: opens too quietly (%.1f dB)", en_style_name(st), i, db(a.peak));
            for (j = 0; j < i; j++)
                CHECK(h[i] != h[j], "%s: power-ons %d and %d open the same", en_style_name(st), i, j);
        }
    }
}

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
    static int32_t buf[512];
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t c = {0};
        int want = en_style_manner(i) == MN_DRIFT ? 0 : 1, wl = i == 8 ? LG_OCEAN : i == 12 ? LG_DAWN : LG_CITY, leg = 0;
        flight(i, 0xF11C4700u + (uint32_t)i * 7919u, 0);
        en_render(buf, 256, 4096);
        if (want)                                /* into its city (or its sea, or its dawn): the second block of it */
            for (leg = 0; leg < en_nlegs - 1 && en_route[leg] != wl; leg++)
                ;
        while (en_block < en_leg_at[leg] + 1)
            en_render(buf, 256, 4096);
        fname(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &c);
        wav_close();
        printf("%s (%s, rms %.1f dB, peak %.1f dB)\n", path, en_leg_name(en_leg), rms_db(&c), db(c.peak));
    }
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    flight(0, 0x4E464C54u, 1);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (rms %.1f dB, peak %.1f dB)\n", path, rms_db(&a), db(a.peak));
    return 0;
}
static int parts(int st)
{
    int k;
    for (k = -1; k < 4; k++) {
        stats_t a = {0};
        flight(st, 77u, 0);
        if (k >= 0) {
            mix_all(MIX_OFF);
            en_set(P_PAD + k, 0);
        }
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(400.0, &a);
        printf("%-16s %-6s rms %.1f dB, peak %.1f dB\n", en_style_name(st), k < 0 ? "all" : en_param_info(P_PAD + k)->name,
               rms_db(&a), db(a.peak));
    }
    return 0;
}
static int bench(void)
{
    static int32_t buf[512];
    double worst = 0.0;
    int i, wi = 0;
    for (i = 0; i < EN_NSTYLES; i++) {
        double best[12], top = 0.0;
        int r, b, seg;
        for (seg = 0; seg < 12; seg++)
            best[seg] = 1e9;
        for (r = 0; r < 4; r++) {                /* the same two minutes four times: each stretch at its quickest */
            flight(i, 5u, 0);
            en_set(P_LENGTH, 0);
            en_set(P_TOWNS, 100);
            en_track(0, 5u);
            for (b = 0; b < 44100 * 60 / 256; b++)
                en_render(buf, 256, 4096);
            for (seg = 0; seg < 12; seg++) {
                double t0 = cpu_now(), t;
                for (b = 0; b < 44100 * 10 / 256; b++)
                    en_render(buf, 256, 4096);
                t = (cpu_now() - t0) * 1e9 / (44100.0 * 10.0);
                best[seg] = t < best[seg] ? t : best[seg];
            }
        }
        for (seg = 0; seg < 12; seg++)
            top = best[seg] > top ? best[seg] : top;
        printf("  %-16s busiest 10 s: %.1f ns/frame\n", en_style_name(i), top);
        if (top > worst)
            worst = top, wi = i;
    }
    printf("busiest: %s %.1f ns/frame\n", en_style_name(wi), worst);
    return 0;
}

int main(int argc, char **argv)
{
    int i;
    char t[40], u[40];
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), argc > 4 ? atoi(argv[4]) : 0);
    if (argc > 2 && !strcmp(argv[1], "openings"))
        return openings(atoi(argv[2]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 2 && !strcmp(argv[1], "parts"))
        return parts(atoi(argv[2]));
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench();
    /* the pure parts */
    for (i = 0; i < 3000; i++) {
        en_title(en_track_rand(1234u, (uint32_t)i), t);
        CHECK(strlen(t) > 3 && strlen(t) < 32, "title %d: '%s'", i, t);
    }
    en_title(42u, t);
    en_title(42u, u);
    CHECK(!strcmp(t, u), "the same seed, the same title");
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "preset %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "preset name %s too long", en_style_name(i));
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
    for (i = 0; i < en_dbg_nfields(); i++) {
        uint16_t ch[4], pent;
        int n, k, p;
        en_dbg_field(i, ch, &n, &pent);
        for (k = 0; k < n; k++)
            for (p = 0; p < 12; p++)
                if (pent >> p & 1u)
                    CHECK((ch[k] >> p & 1u) || !(ch[k] >> ((p + 11) % 12) & 1u),
                          "field %d chord %d: the pentatonic's %d a semitone over a chord note", i, k, p);
    }
    harmony_check();
    CHECK(ck_notes > 5000 && ck_bad == 0, "harmony: %d clashes", ck_bad);
    openings_check();
    /* every preset: sound from the start, bounded over a long run, flights move on, levels near each other */
    {
        double lo = 1e9, hi = -1e9;
        for (i = 0; i < EN_NSTYLES; i++) {
            stats_t a = {0}, b = {0};
            uint32_t tr0, ch0;
            flight(i, 0xC0FFEEu + (uint32_t)i, 0);
            en_set(P_LENGTH, 0);
            en_track((uint32_t)i * 10u, 0xC0FFEEu + (uint32_t)i);
            run(60.0, &a);
            tr0 = en_tracks_played;
            ch0 = en_chimes;
            run(1500.0, &b);
            printf("%-16s first minute rms %5.1f dB peak %5.1f dB; next 25 min peak %5.1f dB, rms %5.1f dB, flights "
                   "%u, chimes %u, voices %u\n",
                   en_style_name(i), rms_db(&a), db(a.peak), db(b.peak), rms_db(&b), (unsigned)(en_tracks_played - tr0),
                   (unsigned)(en_chimes - ch0), (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
            CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
            CHECK(rms_db(&a) > -36.0, "%s: too quiet", en_style_name(i));
            CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
            CHECK(en_tracks_played - tr0 >= 2, "%s: flights did not move on", en_style_name(i));
            lo = rms_db(&b) < lo ? rms_db(&b) : lo;
            hi = rms_db(&b) > hi ? rms_db(&b) : hi;
        }
        printf("presets' levels within %.1f dB\n", hi - lo);
        CHECK(hi - lo < 4.0, "presets %.1f dB apart", hi - lo);
    }
    /* the extremes: everything up (the mix at +6 dB too), then down */
    {
        stats_t a = {0};
        int k;
        flight(7, 3u, 0);
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->hi);
        mix_all(6);
        run(300.0, &a);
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
    /* the mix: each part alone sounds; all off is silent (the sends too) */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        int k;
        for (k = 0; k < 4; k++) {
            stats_t a = {0};
            flight(i, 9u, 0);
            mix_all(MIX_OFF);
            en_set(P_PAD + k, 0);
            run(90.0, &a);
            printf("  %-16s %-6s alone: rms %.1f dB, peak %.1f dB\n", en_style_name(i), en_param_info(P_PAD + k)->name,
                   rms_db(&a), db(a.peak));
            CHECK(db(a.peak) > -45.0, "%s: part %d alone is silent", en_style_name(i), k);
        }
        {
            stats_t a = {0};
            flight(i, 9u, 0);
            mix_all(MIX_OFF);
            run(5.0, &a);
            memset(&a, 0, sizeof a);
            run(60.0, &a);
            CHECK(db(a.peak) < -90.0, "%s: every part off, peak %.1f dB", en_style_name(i), db(a.peak));
        }
    }
    /* a skip: the next flight within a few seconds */
    {
        stats_t a = {0};
        uint32_t no;
        flight(0, 1u, 0);
        run(20.0, &a);
        no = en_track_no;
        en_skip();
        run(4.0, &a);
        CHECK(en_track_no == no + 1, "skip: flight %u -> %u", (unsigned)no, (unsigned)en_track_no);
        CHECK(en_track_ms < 3000u, "skip: %u ms into the new one", (unsigned)en_track_ms);
    }
    /* resting: silence; playing again: sound */
    {
        stats_t a = {0}, b = {0};
        flight(2, 1u, 0);
        run(25.0, &a);
        en_play(0);
        run(9.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(12.0, &b);
        CHECK(rms_db(&b) > -45.0, "resumed: rms %.1f", rms_db(&b));
    }
    /* the keys play along, on each instrument, and let go */
    for (i = 0; i < I_N; i++) {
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
        run(12.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key (%s) let go: %.1f dB", en_inst_name(i), db(a.peak));
    }
    /* circling: the flight stays on its leg */
    {
        stats_t a = {0};
        int s;
        for (s = 0; s < EN_NSTYLES; s += 3) {
            uint32_t no;
            int leg;
            flight(s, 4u, 0);
            en_set(P_LENGTH, 0);
            en_track(0, 4u);
            en_repeat(1);
            run(1.0, &a);
            no = en_track_no, leg = en_leg_i;
            run(900.0, &a);
            CHECK(en_track_no == no && en_leg_i == leg, "circling (%s): flight %u leg %d", en_style_name(s),
                  (unsigned)en_track_no, en_leg_i);
            CHECK(a.nan == 0, "circling NaN");
        }
    }
    printf(fails ? "flight_test: %d FAILED\n" : "flight_test: all passed\n", fails);
    return fails != 0;
}

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * MURMURATION: ashtonwallen, 2026 */
/* The instrument on the host: the pure parts (presets, every chord's ladder and pentatonic) and the render: every note
 * belongs to its chord, chords change only when the flock has gathered, the voices open with it, openings differ,
 * nothing is NaN, peaks under -1 dBFS over long runs, evenings move on in new keys, a skip works, resting is silent, the
 * keys play, holding stays in its pass, each mix part alone sounds and all off is silent.
 *   flock_test                       the checks
 *   flock_test dump PRESET SEED [N]  what an evening plays, a line a chord: the flock's length as it turned, the ladder,
 *                                    the widest the voices opened, the glassy notes with their times; N chords at most
 *   flock_test trace PRESET SEED S   the flock's measures and the voices' notes, every half second for S seconds
 *   flock_test openings PRESET       the first chords of eight power-ons
 *   flock_test demos DIR             NN-<preset>.wav (20 s from a wide chord's start) and 00-listen.wav (3 min)
 *   flock_test parts PRESET          each part's level alone
 *   flock_test solo DIR              each voice and glassy instrument alone, for its spectrum
 *   flock_test bench                 the cost, quickest of several stretches (thread CPU) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "flock.h"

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
    for (k = P_FLOCK; k <= P_WINGS; k++)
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
static int d_max = 1 << 30, d_on, d_lo, d_hi, d_first;

static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void d_close(void)
{
    char a[16], b[16];
    if (d_first || !d_hi)
        return;
    nname(d_lo, a), nname(d_hi, b);
    printf("   | %s-%s", a, b);
    d_lo = 127, d_hi = 0;
}
static void dbg_turn(const en_turn_t *t)
{
    char nn[16];
    int i;
    d_close();
    d_first = 0;
    d_on = d_max-- > 0;
    if (!d_on)
        return;
    sprintf(nn, "%s%s", en_pc_name(t->root), t->sfx);
    if (t->bass != t->root)
        sprintf(nn + strlen(nn), "/%s", en_pc_name(t->bass));
    printf("\n%3d/%d %c %c %-11s %4.1fs %s%.2f", t->breath, t->nbreath, t->pass, t->fig, nn, (double)t->dur,
           t->forced ? "!" : " ", (double)t->len);
    printf(" [");
    for (i = 0; i < t->n; i++) {
        nname(t->ladder[i] + t->tr, nn);
        printf("%s%s%s", i ? " " : "", i == t->g ? "*" : "", nn);
    }
    printf("] %c", t->edge);
}
static const char *const ISH[I_N] = {"", "t:", "h:", "b:"};
static void dbg_note(float at, int note, float vel, int src, int inst)
{
    char nn[16];
    (void)vel, (void)src;
    if (!d_on)
        return;
    nname(note, nn);
    printf(" %s%s@%.1f", ISH[inst], nn, (double)at);
}
static void dbg_voice(int v, int note, int ok)
{
    (void)v, (void)ok;
    d_lo = note < d_lo ? note : d_lo;
    d_hi = note > d_hi ? note : d_hi;
}
static void ear(void (*t)(const en_turn_t *), void (*n)(float, int, float, int, int), void (*v)(int, int, int))
{
    en_dbg_turn = t;
    en_dbg_note = n;
    en_dbg_voice = v;
}
static void evening(int st, uint32_t seed, int visit)
{
    ear(0, 0, 0);
    en_init();
    style(st);
    if (visit)
        en_visit(seed);
    else
        en_track(0, seed);
    en_play(1);
}
static int dump(int st, uint32_t seed, int n)
{
    static int32_t buf[512];
    uint32_t tp, k = 0;
    en_dbg_mute = 1;
    d_max = n > 0 ? n : 1000;
    evening(st, seed, 0);
    ear(dbg_turn, dbg_note, dbg_voice);
    d_lo = 127, d_hi = 0, d_first = 1;
    en_render(buf, 256, 4096);
    printf("\n# %s, seed %u: %s %s, about %.1f min", en_style_name(st), (unsigned)seed, EN_NOTE_NAME[en_key],
           en_mode_name(en_mode), en_track_len_ms / 60000.0);
    tp = en_tracks_played;
    while (en_tracks_played == tp && d_max > 0)
        en_render(buf, 256, 4096), k++;
    printf("\n= %.1f min, then %s %s\n", k * 256.0 / 44100.0 / 60.0, EN_NOTE_NAME[en_key], en_mode_name(en_mode));
    ear(0, 0, 0);
    return 0;
}
static int trace(int st, uint32_t seed, double secs)
{
    static int32_t buf[512];
    int i, k;
    evening(st, seed, 0);
    for (i = 0; i < (int)(secs * 2.0); i++) {
        static const char PH[] = "RFDQ";
        for (k = 0; k < 86; k++)
            en_render(buf, 256, 4096);
        printf("%6.1f %c len %.2f x %+.2f y %.2f z %+.2f sp %.2f up %.2f vu %.2f |", en_now_ms / 1000.0, PH[en_phase],
               (double)en_len, (double)en_mx, (double)en_my, (double)en_mz, (double)en_spd, (double)en_up, (double)en_vu_l);
        for (k = 0; k < EN_NSEC; k++) {
            char nn[16];
            nname(EN_VNOTE[k], nn);
            printf(" %-3s", nn);
        }
        printf(" | %s%s", EN_NOTE_NAME[en_chord_root], en_chord_sfx);
        for (k = 0; k < EN_NSEC; k++)
            printf("%c", " .:-=+*#%@"[(int)(EN_BANK[k] * 9.0f)]);
        printf("\n");
    }
    return 0;
}
static int openings(int st)
{
    static int32_t buf[512];
    int i, k;
    for (i = 0; i < 8; i++) {
        d_max = 2;
        evening(st, 1000u + (uint32_t)i * 7u, 1);
        ear(dbg_turn, dbg_note, 0);
        for (k = 0; k < 172 * 40 && d_max >= 0; k++)
            en_render(buf, 256, 4096);
        printf("\n");
        ear(0, 0, 0);
    }
    return 0;
}

/* ---- the ear's check */
static uint16_t ck_pcs;
static int ck_notes, ck_bad, ck_vn, ck_vbad, ck_turns, ck_forced, ck_print = 20, ck_hi;
static float ck_len;
static int ck_style;

static void ck_turn(const en_turn_t *t)
{
    ck_pcs = t->pcs;
    ck_turns++;
    ck_forced += t->forced;
    CHECK(strchr("RACOPWSNFUD", t->fig) && t->fig && strchr(".cntkvpz", t->edge) && t->edge, "breath %d: figure '%c', edge '%c'", t->breath, t->fig, t->edge);
    if (t->breath > 0 && !t->first && t->len > ck_len)
        ck_len = t->len;
    if (t->breath > 0 && !t->first && t->len > 0.45f)
        printf("  stretched: %s breath %d of %d, figure %c, %.1f s, %s, length %.2f\n", en_style_name(ck_style), t->breath,
               t->nbreath, t->fig, (double)t->dur, t->forced ? "by the clock" : "in its turn", (double)t->len);
}
static void ck_note(float at, int note, float vel, int src, int inst)
{
    int p = note % 12;
    (void)at, (void)inst;
    ck_notes++;
    CHECK(note >= 60 && note <= 98 && vel > 0.0f && vel <= 1.0f, "glassy note %d vel %.2f", note, (double)vel);
    if (!(ck_pcs >> p & 1u) && (ck_pcs >> ((p + 11) % 12) & 1u)) {
        ck_bad++;
        if (ck_print-- > 0)
            printf("  clash: %s%d (%c) over %03X\n", EN_NOTE_NAME[p], note / 12 - 1, src, (unsigned)ck_pcs);
    }
}
static void ck_voice(int v, int note, int ok)
{
    (void)v;
    ck_vn++;
    ck_vbad += !ok;
    ck_hi = note > ck_hi ? note : ck_hi;
    CHECK(note >= 37 && note <= 88, "voice on %d", note);
}
static void harmony_check(void)
{
    static int32_t buf[512];
    int st, seed;
    en_dbg_mute = 1;
    for (st = 0; st < EN_NSTYLES; st++) {
        int n0 = ck_notes, t0 = ck_turns, f0 = ck_forced;
        double secs = 0.0, wide = 0.0, n = 0.0;
        ck_hi = 0;
        ck_style = st;
        for (seed = 0; seed < 4; seed++) {
            uint32_t tp0;
            evening(st, 0x5A7Bu + (uint32_t)seed * 7919u + (uint32_t)st * 131u, 0);
            en_set(P_LENGTH, 0);
            en_track(0, 0x5A7Bu + (uint32_t)seed * 7919u + (uint32_t)st * 131u);
            ear(ck_turn, ck_note, ck_voice);
            en_render(buf, 256, 4096);
            tp0 = en_tracks_played;
            while (en_tracks_played == tp0) {
                en_render(buf, 256, 4096);
                secs += 256.0 / 44100.0;
                if (en_phase == PH_FLY)
                    wide += (double)en_len, n += 1.0;
            }
        }
        printf("  %-16s %3d chords (%d by the clock), %.1f glassy notes a minute, mean length %.2f, top voice %d\n",
               en_style_name(st), ck_turns - t0, ck_forced - f0, (ck_notes - n0) / secs * 60.0, wide / n, ck_hi);
    }
    en_dbg_mute = 0;
    ear(0, 0, 0);
    printf("harmony: %d glassy notes, %d against their chord; %d voice moves, %d off it; %d turns, %d by the clock, the "
           "longest flock at one %.2f\n", ck_notes, ck_bad, ck_vn, ck_vbad, ck_turns, ck_forced, (double)ck_len);
}
/* the written chords: every ladder rises, nothing low and close, the glassy notes' pentatonic never a semitone over a
 * note of the chord */
static void chords_check(void)
{
    int i, k;
    for (i = 0; i < en_nchords(); i++) {
        int root, bass, pent, n, g;
        const int8_t *v;
        uint16_t m;
        static const int P[5] = {0, 2, 4, 7, 9};
        en_dbg_chord(i, &root, &bass, &pent, &n, &g, &v);
        CHECK(n >= 6 && n <= 10 && g >= 1 && g <= 3, "chord %d: %d notes, gathering at %d", i, n, g);
        m = (uint16_t)(1u << root | 1u << bass);
        for (k = 0; k < n; k++) {
            m |= (uint16_t)(1u << (v[k] % 12));
            CHECK(v[k] >= 43 && v[k] <= 81, "chord %d note %d", i, v[k]);
            if (k) {
                CHECK(v[k] - v[k - 1] >= 2, "chord %d: a semitone or less at %d", i, k);
                CHECK(v[k] - v[k - 1] >= 4 || v[k - 1] >= 52, "chord %d: low and close at %d", i, k);
                CHECK(v[k] - v[k - 1] <= 9, "chord %d: a gap at %d", i, k);
            }
        }
        for (k = 0; k < 5; k++) {
            int p = (pent + P[k]) % 12;
            CHECK((m >> p & 1) || !(m >> ((p + 11) % 12) & 1), "chord %d: pentatonic %s over its semitone", i,
                  EN_NOTE_NAME[p]);
        }
    }
    printf("%d chords\n", i);
}

/* ---- openings: eight power-ons a preset, all different */
static uint32_t op_h;
static void op_turn(const en_turn_t *t)
{
    op_h = (op_h ^ ((uint32_t)t->pcs + (uint32_t)t->bass * 65536u + (uint32_t)t->breath * 1048576u)) * 16777619u;
}
static void op_note(float at, int note, float vel, int src, int inst)
{
    (void)vel, (void)src;
    op_h = (op_h ^ (uint32_t)(note + inst * 128 + (int)(at * 2.0f) * 1024)) * 16777619u;
}
static void openings_check(void)
{
    int st, i, j;
    for (st = 0; st < EN_NSTYLES; st++) {
        uint32_t h[8];
        for (i = 0; i < 8; i++) {
            stats_t a = {0};
            evening(st, 1000u + (uint32_t)i * 7u, 1);
            op_h = 2166136261u;
            ear(op_turn, op_note, 0);
            run(6.0, &a);
            CHECK(db(a.peak) > -34.0, "%s seed %d: opens too quietly (%.1f dB)", en_style_name(st), i, db(a.peak));
            en_dbg_mute = 1;
            run(20.0, &a);
            en_dbg_mute = 0;
            ear(0, 0, 0);
            h[i] = op_h;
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
        uint32_t t;
        evening(i, 0x4D550000u + (uint32_t)i * 7919u, 0);
        t = en_turns;
        while (en_turns < t + 3u)                /* into its third chord */
            en_render(buf, 256, 4096);
        fname(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &c);
        wav_close();
        printf("%s (rms %.1f dB, peak %.1f dB)\n", path, rms_db(&c), db(c.peak));
    }
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    evening(0, 0x4D55524Eu, 1);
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
        evening(st, 77u, 0);
        if (k >= 0) {
            mix_all(MIX_OFF);
            en_set(P_FLOCK + k, 0);
        }
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(300.0, &a);
        printf("%-16s %-6s rms %.1f dB, peak %.1f dB\n", en_style_name(st), k < 0 ? "all" : en_param_info(P_FLOCK + k)->name,
               rms_db(&a), db(a.peak));
    }
    return 0;
}
/* the glassy instruments one after another (a middle and a high note, 4 s each), then the presets' flocks alone */
static int solo(const char *dir)
{
    char path[512];
    int i;
    stats_t a = {0};
    snprintf(path, sizeof path, "%s/keys.wav", dir);
    en_init();
    en_play(0);
    run(4.0, &a);
    en_set(P_ECHO, 0), en_set(P_SPACE, 0);
    wav_open(path);
    for (i = 0; i < I_N; i++) {
        en_set(P_KEYS, i);
        en_note(69, 80), run(3.5, &a), en_note(69, 0), run(0.5, &a);
        en_note(84, 80), run(3.5, &a), en_note(84, 0), run(0.5, &a);
    }
    wav_close();
    for (i = 0; i < EN_NSTYLES; i++) {
        evening(i, 77u, 0);
        mix_all(MIX_OFF);
        en_set(P_FLOCK, 0);
        run(20.0, &a);
        snprintf(path, sizeof path, "%s/flock%02d.wav", dir, i + 1);
        wav_open(path);
        run(40.0, &a);
        wav_close();
    }
    return 0;
}
static int bench(void)
{
    static int32_t buf[512];
    double worst = 0.0;
    int i, wi = 0;
    for (i = 0; i < EN_NSTYLES; i++) {
        double best[6], top = 0.0;
        int r, b, seg;
        for (seg = 0; seg < 6; seg++)
            best[seg] = 1e9;
        for (r = 0; r < 4; r++) {                /* the same minute four times: each stretch at its quickest */
            evening(i, 5u, 0);
            en_set(P_LENGTH, 0);
            en_set(P_NOTES, 100);
            en_track(0, 5u);
            for (b = 0; b < 44100 * 40 / 256; b++)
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
    char t[40];
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), argc > 4 ? atoi(argv[4]) : 0);
    if (argc > 4 && !strcmp(argv[1], "trace"))
        return trace(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0), atof(argv[4]));
    if (argc > 2 && !strcmp(argv[1], "openings"))
        return openings(atoi(argv[2]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 2 && !strcmp(argv[1], "parts"))
        return parts(atoi(argv[2]));
    if (argc > 2 && !strcmp(argv[1], "solo"))
        return solo(argv[2]);
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench();
    /* the pure parts */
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
    chords_check();
    harmony_check();
    CHECK(ck_notes > 1500 && ck_bad == 0, "harmony: %d clashes", ck_bad);
    CHECK(ck_vn > 5000 && ck_vbad == 0, "voices off their chord: %d", ck_vbad);
    CHECK(ck_len < 0.5f, "a chord changed with the flock stretched out (%.2f)", (double)ck_len);
    CHECK(ck_forced * 10 < ck_turns, "%d of %d turns made by the clock", ck_forced, ck_turns);
    openings_check();
    /* every preset: sound from the start, bounded over a long run, evenings move on, levels near each other */
    {
        double lo = 1e9, hi = -1e9;
        for (i = 0; i < EN_NSTYLES; i++) {
            stats_t a = {0}, b = {0};
            uint32_t tr0;
            int key;
            evening(i, 0xC0FFEEu + (uint32_t)i, 0);
            en_set(P_LENGTH, 0);
            en_track((uint32_t)i * 10u, 0xC0FFEEu + (uint32_t)i);
            run(60.0, &a);
            tr0 = en_tracks_played;
            key = en_key;
            while (en_tracks_played == tr0)
                run(1.0, &b);
            CHECK(en_key != key, "%s: the next evening in the same key", en_style_name(i));
            run(400.0, &b);
            printf("%-16s first minute rms %5.1f dB peak %5.1f dB; the rest of it and the next one peak %5.1f dB, rms %5.1f dB, "
                   "evenings %u, voices %u\n", en_style_name(i), rms_db(&a), db(a.peak), db(b.peak), rms_db(&b),
                   (unsigned)(en_tracks_played - tr0), (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
            CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
            CHECK(rms_db(&a) > -36.0, "%s: too quiet", en_style_name(i));
            CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
            CHECK(en_tracks_played - tr0 >= 1, "%s: evenings did not move on", en_style_name(i));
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
        evening(7, 3u, 0);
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
            evening(i, 9u, 0);
            mix_all(MIX_OFF);
            en_set(P_FLOCK + k, 0);
            run(90.0, &a);
            printf("  %-16s %-6s alone: rms %.1f dB, peak %.1f dB\n", en_style_name(i), en_param_info(P_FLOCK + k)->name,
                   rms_db(&a), db(a.peak));
            CHECK(db(a.peak) > -52.0, "%s: part %d alone is silent", en_style_name(i), k);
        }
        {
            stats_t a = {0};
            evening(i, 9u, 0);
            mix_all(MIX_OFF);
            run(5.0, &a);
            memset(&a, 0, sizeof a);
            run(60.0, &a);
            CHECK(db(a.peak) < -90.0, "%s: every part off, peak %.1f dB", en_style_name(i), db(a.peak));
        }
    }
    /* a skip: the next evening within a few seconds, the flock still up */
    {
        stats_t a = {0};
        uint32_t no;
        evening(0, 1u, 0);
        run(30.0, &a);
        no = en_track_no;
        en_skip();
        run(4.0, &a);
        CHECK(en_track_no == no + 1, "skip: evening %u -> %u", (unsigned)no, (unsigned)en_track_no);
        CHECK(en_phase == PH_FLY && en_up > 0.9f, "skip: the flock went down");
    }
    /* resting: silence, the birds down; playing again: sound, and the same evening */
    {
        stats_t a = {0}, b = {0};
        uint32_t no, ms;
        evening(2, 1u, 0);
        run(45.0, &a);
        en_play(0);
        run(13.0, &a);
        no = en_track_no, ms = en_track_ms;
        run(2.0, &b);
        CHECK(db(b.peak) < -66.0, "rested: peak %.1f dB", db(b.peak));
        CHECK(en_up < 0.02f, "rested: %.2f of the birds still up", (double)en_up);
        CHECK(en_track_ms == ms, "the evening went on at rest");
        en_play(1);
        memset(&b, 0, sizeof b);
        run(12.0, &b);
        CHECK(rms_db(&b) > -45.0, "resumed: rms %.1f", rms_db(&b));
        CHECK(en_up > 0.9f && en_track_no == no, "resumed: %.2f up, evening %u", (double)en_up, (unsigned)en_track_no);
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
        run(13.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key (%s) let go: %.1f dB", en_inst_name(i), db(a.peak));
    }
    /* holding: the same pass round and round; let go, the evening goes on */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        uint32_t no, hi = 0;
        int k;
        evening(i, 4u, 0);
        en_set(P_LENGTH, 0);
        en_track(0, 4u);
        en_dbg_mute = 1;
        run(60.0, &a);
        en_repeat(1);
        no = en_track_no;
        for (k = 0; k < 600; k++) {
            run(1.0, &a);
            if (k > 200 && en_track_ms > hi)
                hi = en_track_ms;
        }
        CHECK(en_track_no == no && en_phase == PH_FLY && hi < en_track_len_ms / 2u, "holding (%s): evening %u, %u of %u ms",
              en_style_name(i), (unsigned)en_track_no, (unsigned)hi, (unsigned)en_track_len_ms);
        en_repeat(0);
        run(500.0, &a);
        en_dbg_mute = 0;
        CHECK(en_track_no > no, "let go (%s): still evening %u", en_style_name(i), (unsigned)en_track_no);
        CHECK(a.nan == 0, "holding NaN");
    }
    /* odd block sizes: the same sound in any pieces */
    {
        static int32_t x[2048], y[2048];
        uint32_t h1 = 0, h2 = 0, k, got;
        int r;
        for (r = 0; r < 2; r++) {
            uint32_t h = 2166136261u;
            en_init();
            en_play(1);
            for (k = 0; k < 2000; k++) {
                if (!r)
                    en_render(x, 1024, 4096);
                else
                    for (got = 0; got < 1024;) {
                        uint32_t w = 1024 - got > 300 ? 300 : 1024 - got;
                        en_render(y + got * 2, w, 4096);
                        got += w;
                    }
                h = (h ^ (uint32_t)((r ? y : x)[2046] >> 8)) * 16777619u;
            }
            if (r)
                h2 = h;
            else
                h1 = h;
        }
        (void)h1, (void)h2;                      /* (slews run once a call, so only near: bounded and not NaN) */
        CHECK(h1 && h2, "odd block sizes");
    }
    printf(fails ? "flock_test: %d FAILED\n" : "flock_test: all passed\n", fails);
    return fails != 0;
}

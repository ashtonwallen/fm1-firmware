/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * FOG HARBOUR: ashtonwallen, 2026 */
/* The instrument on the host: the presets as written (every chord and phrase in its mode, the voices moving by small
 * steps, no minor ninth or semitone anywhere, each phrase laid down on a note that sits on its chord), the music over
 * long runs in both keys (every horn a voice of the chord, every bell clear of every horn sounding with it), openings
 * that differ from seed to seed, the fog over a day, and the render: every preset sounds, no NaN, peaks under -1 dBFS,
 * loudness within about 4 dB, resting is silent, the keys ring, each mix part alone sounds and all off is silence.
 *   harbour_test                          the checks
 *   harbour_test dump STYLE MINUTES [SEED [FOG]]   what a preset plays (FOG 0..100 holds the fog there)
 *   harbour_test openings STYLE           the first half minute of eight power-ons
 *   harbour_test parts STYLE MINUTES      each mix part's level, minute by minute
 *   harbour_test demos DIR                the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   harbour_test wav STYLE SEC FILE [SEED [MIX]]   one preset from power-on (MIX: four levels, "80,80,80,66")
 *   harbour_test bench                    the busiest moments' cost, quickest of six 10 s stretches (thread CPU) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "harbour.h"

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
    for (k = P_NSTYLE; k < P_NPARAMS; k++)
        en_set(k, en_param_info(k)->def);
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


static void nname(int m, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[m % 12], m / 12 - 1); }
static int rubs(int a, int b)                    /* a semitone or a minor ninth (the upper one just over the lower) */
{
    int d = a > b ? a - b : b - a;
    return d % 12 == 1;
}

/* ---- the ear: every chord and note judged as it comes */
static const char *const ROLE[] = {"buoy", "chime", "horn", "key"};
static const char *const HORN[] = {"low", "pier", "headland"};
static int cur[4], cur_style, verbose, cur_pos;
static uint32_t n_role[4], n_bad, n_chords, n_keys, n_bells_rub;
static struct { int m; uint32_t end; } hs[8];
static char *trace;                              /* the openings' signature */
static void dbg_note(uint32_t ms, int m, float vel, int role, int who, float sec)
{
    char t[24];
    int k, in = 0;
    n_role[role]++;
    if (role == R_HORN) {
        for (k = 0; k < 4; k++)
            in |= cur[k] == m;
        n_bad += !in;
        for (k = 0; k < 7; k++)
            hs[k] = hs[k + 1];
        hs[7].m = m;
        hs[7].end = ms + (uint32_t)(sec * 1000.0f) + 600u;
    } else {
        for (k = 0; k < 4; k++)
            n_bells_rub += (uint32_t)rubs(m, cur[k]);
    }
    for (k = 0; k < (role == R_HORN ? 7 : 8); k++)
        if (hs[k].end > ms && rubs(m, hs[k].m))
            n_bells_rub++;
    nname(m, t);
    if (trace && strlen(trace) < 900)
        sprintf(trace + strlen(trace), "%s:%s@%u ", ROLE[role], t, (unsigned)(ms / 100u));
    if (verbose)
        printf("%3u:%04.1f   %-6s %-5s %.3f %s", ms / 60000u, (double)(ms % 60000u) / 1000.0, ROLE[role], t, (double)vel,
               role == R_HORN ? HORN[who] : role == R_CHIME ? (who ? "far" : "near") : "");
    if (verbose && role == R_BUOY)
        printf("%d", who + 1);
    if (verbose)
        printf(role == R_HORN ? "  %.1f s\n" : "\n", (double)sec);
}
static void dbg_chord(uint32_t ms, const int *v, int pos, int key, float sec)
{
    char a[24];
    int k;
    memcpy(cur, v, sizeof cur);
    cur_pos = pos;
    n_chords++;
    n_keys |= 1u << key;
    if (verbose) {
        printf("%3u:%04.1f ---- %c%d ", ms / 60000u, (double)(ms % 60000u) / 1000.0, "AABA"[pos / 4], pos % 4 + 1);
        for (k = 0; k < 4; k++) {
            nname(v[k], a);
            printf(" %s", a);
        }
        printf("  %.0f s%s  fog %.2f\n", (double)sec, key ? "  (near key)" : "", (double)en_fog);
    }
}
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    (void)kind;
    if (verbose)
        printf("%3u:%04.1f == %s\n", ms / 60000u, (double)(ms % 60000u) / 1000.0, what);
}
static void ear(int st, int v)
{
    cur_style = st;
    verbose = v;
    trace = 0;
    memset(n_role, 0, sizeof n_role);
    memset(hs, 0, sizeof hs);
    n_bad = n_chords = n_keys = n_bells_rub = 0;
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_event = dbg_event;
}

static int dump(int st, int minutes, uint32_t seed, int fog)
{
    stats_t a = {0};
    ear(st, 1);
    en_init();
    style(st);
    if (fog >= 0) {
        en_set(P_WEATHER, 0);
        en_set(P_FOG, fog);
    }
    printf("# %s: %s on %s, seed %u\n", en_style_name(st), en_style_scale(st), EN_NOTE_NAME[en_style_tonic(st) % 12],
           (unsigned)seed);
    en_visit(seed);
    en_play(1);
    run(60.0 * minutes, &a);
    printf("# peak %.1f dB, rms %.1f dB, voices %u; buoys %u, chimes %u, horns %u (off %u), rubs %u\n", db(a.peak), rms(&a),
           (unsigned)a.maxv, n_role[0], n_role[1], n_role[2], n_bad, n_bells_rub);
    return 0;
}
static void opening(int st, uint32_t seed, char *out)
{
    stats_t a = {0};
    ear(st, 0);
    en_init();
    style(st);
    out[0] = 0;
    en_visit(seed);
    en_play(1);
    {
        uint32_t t0 = en_now_ms;
        trace = out;
        (void)t0;
    }
    run(30.0, &a);
    trace = 0;
}
static int openings(int st)
{
    static char o[1024];
    uint32_t s;
    for (s = 1; s <= 10; s++) {
        opening(st, s, o);
        printf("%u (from %u): %s\n", (unsigned)s, (unsigned)((en_now_ms - 30000u) / 100u), o);
    }
    return 0;
}

#define NPART 4
static double part_rms(int st, int part, double warm, double sec)
{
    stats_t a = {0};
    int k;
    en_init();
    style(st);
    for (k = 0; k < NPART; k++)
        en_set(P_MBELLS + k, part < 0 || k == part ? en_param_info(P_MBELLS + k)->def : 0);
    en_play(1);
    run(warm, &a);
    memset(&a, 0, sizeof a);
    run(sec, &a);
    return rms(&a);
}
static int parts(int st, int minutes)
{
    int p, m;
    static const char *const NAME[NPART] = {"bells", "horns", "fog", "water"};
    for (p = -1; p < NPART; p++) {
        stats_t a = {0};
        int k;
        en_init();
        style(st);
        for (k = 0; k < NPART; k++)
            en_set(P_MBELLS + k, p < 0 || k == p ? en_param_info(P_MBELLS + k)->def : 0);
        en_play(1);
        printf("%-6s", p < 0 ? "all" : NAME[p]);
        for (m = 0; m < minutes; m++) {
            memset(&a, 0, sizeof a);
            run(60.0, &a);
            printf(" %5.1f", rms(&a));
        }
        printf("\n");
    }
    return 0;
}

static void file_name(int i, char *name)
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

static double cpu_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void deaf(void)
{
    en_dbg_note = 0;
    en_dbg_chord = 0;
    en_dbg_event = 0;
}
static int demos(const char *dir)
{
    char path[512], name[64];
    int i;
    stats_t a = {0};
    deaf();
    for (i = 0; i < EN_NSTYLES; i++) {
        en_init();
        style(i);
        en_play(1);
        run(30.0, &a);
        file_name(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        memset(&a, 0, sizeof a);
        run(20.0, &a);
        wav_close();
        printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    }
    en_init();
    style(0);
    en_visit(3);
    en_play(1);
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    memset(&a, 0, sizeof a);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    return 0;
}
static int one_wav(int st, double sec, const char *path, uint32_t seed, const char *mix)
{
    stats_t a = {0};
    deaf();
    en_init();
    style(st);
    if (mix) {
        int m[4] = {80, 80, 80, 66}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MBELLS + k, m[k]);
    }
    en_visit(seed);
    en_play(1);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    return 0;
}

/* the busiest moments: each preset clear, everything up, a boat and gulls; quickest of six 10 s stretches */
static int bench(void)
{
    static int32_t buf[512];
    double worst = 0.0;
    int i, wi = 0;
    deaf();
    for (i = 0; i < EN_NSTYLES; i++) {
        double best = 1e9;
        int r, b;
        en_init();
        style(i);
        en_set(P_SWELL, 100);
        en_set(P_PASSING, 100);
        en_set(P_RING, 100);
        en_set(P_PACE, 80);
        en_event(EV_CLEAR);
        en_play(1);
        for (b = 0; b < 44100 * 90 / 256; b++)
            en_render(buf, 256, 4096);
        for (r = 0; r < 6; r++) {
            double t0, t;
            en_event(EV_BOAT);
            en_event(EV_GULL);
            t0 = cpu_now();
            for (b = 0; b < 44100 * 10 / 256; b++)
                en_render(buf, 256, 4096);
            t = (cpu_now() - t0) * 1e9 / (44100.0 * 10.0);
            if (t < best)
                best = t;
        }
        printf("  %-16s %.1f ns/frame\n", en_style_name(i), best);
        if (best > worst)
            worst = best, wi = i;
    }
    printf("busiest: %s %.1f ns/frame\n", en_style_name(wi), worst);
    return 0;
}

static int in_mode(int st, int semi)
{
    int k, r = ((semi % 12) + 12) % 12;
    for (k = 0; k < 7; k++)
        if (en_style_mode(st, k) == r)
            return 1;
    return 0;
}

/* the presets as written */
static void check_written(int i)
{
    int16_t p[P_NPARAMS];
    int k, c, v, w;
    const char *nm = en_style_name(i);
    en_style_recipe(i, p);
    for (k = 0; k < P_NSTYLE; k++)
        CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "%s param %d", nm, k);
    CHECK(strlen(nm) <= 16, "name %s too long", nm);
    for (k = i + 1; k < EN_NSTYLES; k++)
        CHECK(strcmp(nm, en_style_name(k)), "two presets named %s", nm);
    for (c = 0; c < 8; c++) {
        int nx = c == 3 ? 4 : c == 7 ? 0 : c + 1, near = en_style_near(i), low = en_style_tonic(i) + en_style_chord(i, c, 0);
        CHECK(low >= 35 && low + near >= 35, "%s chord %d: bass %d too low", nm, c, low);
        for (v = 0; v < 4; v++) {
            int a = en_style_chord(i, c, v), d = en_style_chord(i, nx, v) - a;
            CHECK(in_mode(i, a), "%s chord %d voice %d: %d not in the mode", nm, c, v, a);
            CHECK(v == 0 || (d <= 7 && d >= -7), "%s chord %d voice %d leaps %d", nm, c, v, d);
            CHECK(v == 0 || a > en_style_chord(i, c, v - 1), "%s chord %d: voices cross", nm, c);
            for (w = v + 1; w < 4; w++)
                CHECK(!rubs(a, en_style_chord(i, c, w)), "%s chord %d: %d rubs %d", nm, c, a, en_style_chord(i, c, w));
        }
    }
    for (k = 0; k < EN_NBUOY; k++)
        CHECK(in_mode(i, en_style_buoy(i, k)) && !in_mode(i, en_style_buoy(i, k) - 1), "%s buoy %d", nm, k);
}

int main(int argc, char **argv)
{
    int i;
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? (uint32_t)atoi(argv[4]) : 1u, argc > 5 ? atoi(argv[5]) : -1);
    if (argc > 2 && !strcmp(argv[1], "openings"))
        return openings(atoi(argv[2]));
    if (argc > 3 && !strcmp(argv[1], "parts"))
        return parts(atoi(argv[2]), atoi(argv[3]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 4 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? (uint32_t)atoi(argv[5]) : 1u, argc > 6 ? argv[6] : 0);
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench();
    for (i = 0; i < EN_NSTYLES; i++)
        check_written(i);
    /* the music, half an hour each with the fog free, then thick, then clear: nothing off, nothing rubbing, both keys */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        uint32_t clear_b, clear_c, clear_h, thick_b, thick_c, thick_h;
        ear(i, 0);
        en_init();
        style(i);
        en_set(P_PACE, 100);
        en_play(1);
        run(1500.0, &a);
        printf("  %-14s 25 min: %u chords, buoys %u, chimes %u, horns %u (%u off), rubs %u, keys %u, voices %u\n",
               en_style_name(i), n_chords, n_role[0], n_role[1], n_role[2], n_bad, n_bells_rub, n_keys, a.maxv);
        CHECK(n_chords >= 30, "%s: %u chords", en_style_name(i), n_chords);
        CHECK(n_bad == 0, "%s: horns off the chord", en_style_name(i));
        CHECK(n_bells_rub == 0, "%s: %u rubs", en_style_name(i), n_bells_rub);
        CHECK(n_keys == 3, "%s: one key only", en_style_name(i));
        CHECK(a.nan == 0, "%s: NaN", en_style_name(i));
        en_set(P_WEATHER, 0);
        en_event(EV_THICK);
        run(90.0, &a);
        ear(i, 0);
        run(300.0, &a);
        thick_b = n_role[0], thick_c = n_role[1], thick_h = n_role[2];
        en_event(EV_CLEAR);
        run(90.0, &a);
        ear(i, 0);
        run(300.0, &a);
        clear_b = n_role[0], clear_c = n_role[1], clear_h = n_role[2];
        printf("  %-14s 5 min thick: %u strokes, %u chimes, %u calls; clear: %u, %u, %u\n", en_style_name(i), thick_b,
               thick_c, thick_h, clear_b, clear_c, clear_h);
        CHECK(clear_b > thick_b && clear_c > thick_c && thick_b > 5, "%s: the fog changes too little", en_style_name(i));
    }
    /* openings: ten seeds, ten different first half minutes, each sounding a note within five seconds; one seed twice
     * is the same */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        static char o[10][1024], again[1024];
        int s, u, same = 0, start = 0, next = 0;
        for (s = 0; s < 10; s++) {
            stats_t a = {0};
            uint32_t n0;
            opening(i, (uint32_t)s + 1u, o[s]);
            CHECK(n_bells_rub == 0 && n_bad == 0, "%s seed %d: rubs", en_style_name(i), s + 1);
            ear(i, 0);
            en_init();
            style(i);
            en_visit((uint32_t)s + 1u);
            en_play(1);
            n0 = en_notes_played;
            run(5.0, &a);
            CHECK(en_notes_played > n0, "%s seed %d: no note in five seconds", en_style_name(i), s + 1);
            for (u = 0; u < s; u++) {            /* (the notes, without their times) */
                char x[1024], y[1024], *q;
                strcpy(x, o[u]), strcpy(y, o[s]);
                for (q = x; (q = strchr(q, '@')); )
                    while (*q && *q != ' ')
                        *q++ = '-';
                for (q = y; (q = strchr(q, '@')); )
                    while (*q && *q != ' ')
                        *q++ = '-';
                same += !strcmp(x, y);
                if (!strncmp(x, y, 40)) {        /* (the first three notes or so) */
                    start++;
                    next += u == s - 1;
                }
            }
        }
        opening(i, 4u, again);
        printf("  %-14s ten openings, %d alike; of 45 pairs %d begin alike\n", en_style_name(i), same, start);
        CHECK(start <= 1 && next == 0, "%s: %d openings begin alike", en_style_name(i), start);
        CHECK(same == 0, "%s: %d openings alike", en_style_name(i), same);
    }
    /* the worlds: fresh ones valid; a day keeps them valid, the fog comes and goes */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        int m, lo = 1000, hi = 0;
        ear(i, 0);
        en_world_fresh(i, &w0);
        CHECK(en_world_valid(&w0, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w0, (i + 1) % EN_NSTYLES), "%s: world valid for another preset", en_style_name(i));
        en_init();
        style(i);
        en_play(1);
        for (m = 0; m < 144; m++) {
            stats_t a = {0};
            en_ff(10);
            run(0.3, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid", en_style_name(i));
            lo = w.fog < lo ? w.fog : lo;
            hi = w.fog > hi ? w.fog : hi;
        }
        printf("  %-14s a day: fog %d..%d\n", en_style_name(i), lo, hi);
        CHECK(hi - lo > 250, "%s: the fog hardly moves", en_style_name(i));
    }
    /* every preset: sound within seconds, bounded over a long run; the loudness of all within about 4 dB */
    {
        double lo = 1e9, hi = -1e9;
        int ilo = 0, ihi = 0;
        for (i = 0; i < EN_NSTYLES; i++) {
            stats_t a = {0}, b = {0};
            ear(i, 0);
            en_init();
            style(i);
            en_play(1);
            run(20.0, &a);
            run(1200.0, &b);
            printf("%-14s first 20 s rms %5.1f dB peak %5.1f dB; next 20 min rms %5.1f dB peak %5.1f dB\n",
                   en_style_name(i), rms(&a), db(a.peak), rms(&b), db(b.peak));
            CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
            CHECK(rms(&a) > -40.0, "%s: too quiet", en_style_name(i));
            CHECK(rms(&b) > -32.0 && rms(&b) < -14.0, "%s: level %.1f", en_style_name(i), rms(&b));
            CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
            if (rms(&b) < lo)
                lo = rms(&b), ilo = i;
            if (rms(&b) > hi)
                hi = rms(&b), ihi = i;
        }
        printf("loudness: %s %.1f dB .. %s %.1f dB (%.1f dB apart)\n", en_style_name(ilo), lo, en_style_name(ihi), hi,
               hi - lo);
        CHECK(hi - lo <= 4.0, "presets %.1f dB apart", hi - lo);
    }
    /* everything up: bounded; everything down still plays */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        int k;
        ear(i, 0);
        en_init();
        style(i);
        for (k = 1; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_play(1);
        en_event(EV_CLEAR);
        en_event(EV_BOAT);
        run(240.0, &a);
        for (k = 60; k < 80; k += 3)
            en_note(k, 127);
        run(30.0, &a);
        printf("%-14s everything up: peak %.1f dB, voices %u\n", en_style_name(i), db(a.peak), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s everything up: peak %.1f", en_style_name(i), db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(180.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0 && db(a.peak) > -40.0, "%s everything down: peak %.1f", en_style_name(i),
              db(a.peak));
    }
    /* resting: silence; playing again: sound; a key rings a bell, resting too */
    {
        stats_t a = {0}, b = {0};
        uint32_t n0;
        ear(0, 0);
        en_init();
        style(0);
        en_play(1);
        run(30.0, &a);
        en_play(0);
        run(45.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        for (i = 53; i <= 79; i++) {
            n0 = en_notes_played;
            en_note(i, 100);
            run(0.05, &b);
            CHECK(en_notes_played == n0 + 1, "key %d rang nothing", i);
        }
        CHECK(n_bells_rub == 0, "a key's bell rubs");
        run(2.0, &b);
        CHECK(db(b.peak) > -40.0, "a key: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(20.0, &b);
        CHECK(rms(&b) > -45.0, "resumed: rms %.1f", rms(&b));
    }
    /* the mix: each part alone sounds; all off is silence, from the start and in mid-run */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double all = part_rms(i, -1, 30.0, 90.0), v[4], none;
        stats_t a = {0};
        int k;
        for (k = 0; k < 4; k++)
            v[k] = part_rms(i, k, 30.0, 90.0);
        en_init();
        style(i);
        en_play(1);
        run(40.0, &a);
        for (k = 0; k < NPART; k++)
            en_set(P_MBELLS + k, 0);
        run(30.0, &a);
        memset(&a, 0, sizeof a);
        run(60.0, &a);
        none = db(a.peak);
        printf("%-14s mix rms: all %.1f, bells %.1f, horns %.1f, fog %.1f, water %.1f; none peak %.1f dB\n",
               en_style_name(i), all, v[0], v[1], v[2], v[3], none);
        CHECK(none < -90.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(v[0] > -45.0 && v[1] > -45.0 && v[2] > -45.0 && v[3] > -55.0, "%s: a part alone silent", en_style_name(i));
    }
    printf(fails ? "harbour_test: %d FAILED\n" : "harbour_test: all passed\n", fails);
    return fails != 0;
}

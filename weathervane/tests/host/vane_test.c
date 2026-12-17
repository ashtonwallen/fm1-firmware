/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WEATHERVANE: ashtonwallen, 2026 */
/* The instrument on the host: the stations' chords (each ring's neighbours share at least two notes, no tone a
 * semitone over its root), the worlds (fresh ones valid, a day of weather keeps them valid), the music over a whole
 * day of each station (every note a tone of the chord the wires are on; the whirr, the buoy, the bell and the creak
 * on its safe tones; never two voices a semitone or a minor ninth apart; the chord moving a step at a time, and
 * moving), and the render: sound within seconds, nothing NaN, peaks under -1 dBFS, a day's loudness within a few dB
 * from station to station, resting silent, the keys, the events, each mix part alone and all off. Then the cost.
 *   vane_test                           the checks
 *   vane_test dump STYLE MINUTES [DAY]  what a station plays: chords, notes, events, the weather every 30 s
 *   vane_test parts STYLE MINUTES       each mix part's level a minute
 *   vane_test demos DIR                 the demo clips: NN-<station>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   vane_test wav STYLE SEC FILE [MIX] [FF]   one station from power-on (MIX "80,80,80,64"; FF minutes first)
 *   vane_test bench                     the busiest station's cost, as AMB-1 Drift's Low Tide is timed */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "vane.h"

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

/* ---- the ear */
static int cur_n, cur_on;
static int16_t cur_t[5];
static unsigned cur_safe;
static int ear_verbose;
static uint32_t n_notes, bad_notes, bad_safe, n_chords, bad_steps, clashes, clash_checks, n_role[8];
static int last_sector = -1;
static const char *const ROLE[] = {"wire", "whirr", "buoy", "bell", "creak", "hum", "key"};
static int tone_of(float midi)                   /* the chord tone this is (-1: none) */
{
    int c = ((int)lroundf(midi * 100.0f) % 1200 + 1200) % 1200, k;
    for (k = 0; k < cur_n; k++) {
        int d = ((c - cur_t[k]) % 1200 + 1200) % 1200;
        if (d < 30 || d > 1170)
            return k;
    }
    return -1;
}
static void nname(float midi, char *b)
{
    int n = (int)lroundf(midi), d = (int)lroundf((midi - (float)n) * 100.0f);
    static const char *const N[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
    if (d > 4 || d < -4)
        sprintf(b, "%s%d%+d", N[(n % 12 + 12) % 12], n / 12 - 1, d);
    else
        sprintf(b, "%s%d", N[(n % 12 + 12) % 12], n / 12 - 1);
}
static void stamp(uint32_t ms) { printf("%3u:%04.1f  ", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0); }
static void dbg_note(uint32_t ms, float midi, float vel, int role)
{
    int t = tone_of(midi);
    n_notes++;
    n_role[role & 7]++;
    if (cur_on && t < 0)
        bad_notes++;
    if (cur_on && t >= 0 && (role == R_WHIRR || role == R_BUOY || role == R_BELL || role == R_CREAK) &&
        !(cur_safe >> t & 1u))
        bad_safe++;
    if (ear_verbose && (ear_verbose > 1 || role != R_CREAK)) {
        char b[16];
        nname(midi, b);
        stamp(ms);
        printf("%-7s %-6s %.2f%s\n", b, ROLE[role], (double)vel, t < 0 ? "  (OFF THE CHORD)" : "");
    }
}
static void dbg_chord(uint32_t ms, int sector, const int16_t *pcs, int n, unsigned safe)
{
    int k;
    if (last_sector >= 0) {
        int d = ((sector - last_sector) % 8 + 8) % 8;
        if (d != 1 && d != 7 && d != 0)
            bad_steps++;
    }
    last_sector = sector;
    cur_n = n;
    memcpy(cur_t, pcs, sizeof cur_t);
    cur_safe = safe;
    cur_on = 1;
    n_chords++;
    if (ear_verbose) {
        char t[24];
        stamp(ms);
        en_chord_text(t);
        printf("---- chord %-12s sector %s:", t, en_compass(sector * 45));
        for (k = 0; k < n; k++) {
            char b[16];
            nname((float)pcs[k] * 0.01f + 48.0f, b);
            b[strlen(b) - 1] = 0;
            printf(" %s%s", b, safe >> k & 1u ? "" : "*");
        }
        printf("\n");
    }
}
static void dbg_event(uint32_t ms, const char *what)
{
    if (ear_verbose) {
        stamp(ms);
        printf("==== %s\n", what);
    }
}
static int bad_iv(float a, float b)
{
    float iv = fabsf(a - b);
    return (iv > 0.7f && iv < 1.3f) || (iv > 12.7f && iv < 13.3f) || (iv > 24.7f && iv < 25.3f);
}
static void check_clash(void)
{
    float m[24];
    int r[24], n = en_dbg_sounding(m, r), a, b;
    clash_checks++;
    for (a = 0; a < n; a++)
        for (b = a + 1; b < n; b++)
            if (bad_iv(m[a], m[b])) {
                clashes++;
                if (ear_verbose) {
                    char x[16], y[16];
                    nname(m[a], x);
                    nname(m[b], y);
                    printf("        CLASH %s (%s) %s (%s)\n", x, ROLE[r[a]], y, ROLE[r[b]]);
                }
            }
}
static void ear(int v)
{
    ear_verbose = v;
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_event = dbg_event;
}
static void ear_reset(void)
{
    n_notes = bad_notes = bad_safe = n_chords = bad_steps = clashes = clash_checks = 0;
    memset(n_role, 0, sizeof n_role);
    last_sector = -1;
    cur_on = 0;
}

static void run(double sec, stats_t *s)
{
    static int32_t buf[512];
    uint32_t b, nb = (uint32_t)(sec * 44100.0 / 256.0), j;
    for (b = 0; b < nb; b++) {
        en_render(buf, 256, 4096);
        if ((b & 15u) == 0)
            check_clash();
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
static double now_cpu(void)
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void weather_line(void)
{
    char t[24];
    en_chord_text(t);
    printf("[%s %2.0f%%] wind %.2f F%d from %s (%3.0f), gust %.2f, rain %.2f, %.0f hPa (%+.1f/h), chord %s, "
           "wires %d, whirr %.2f\n",
           en_phase_name(en_phase, en_gale), (double)en_dp * 100.0, (double)en_wind, en_beaufort,
           en_compass((int)en_dir), (double)en_dir, (double)en_gust, (double)en_rain, (double)en_press,
           (double)en_trend, t, en_voices, (double)en_whirr);
}

static int dump(int st, int minutes, int day)
{
    stats_t a = {0};
    int m;
    ear(1);
    ear_reset();
    en_init();
    style(st);
    if (day >= 0)
        en_set(P_DAY, day);
    en_play(1);
    printf("# %s: %s on %s\n", en_style_name(st), en_style_mode(st), EN_NOTE_NAME[en_style_tonic(st)]);
    for (m = 0; m < minutes * 2; m++) {
        stats_t c = {0};
        run(30.0, &c);
        a.peak = c.peak > a.peak ? c.peak : a.peak;
        a.sum2 += c.sum2, a.n += c.n, a.nan += c.nan;
        printf("  %5.1f dB (ride %+4.1f) ", rms(&c), 20.0 * log10((double)en_dbg_ride()));
        weather_line();
    }
    printf("# peak %.1f dB, rms %.1f dB; %u notes (%u off the chord, %u off the safe tones), %u chords (%u not a "
           "step), %u clashes in %u checks; wires %u whirr %u buoy %u bell %u creak %u\n",
           db(a.peak), rms(&a), n_notes, bad_notes, bad_safe, n_chords, bad_steps, clashes, clash_checks,
           n_role[R_WIRE], n_role[R_WHIRR], n_role[R_BUOY], n_role[R_BELL], n_role[R_CREAK]);
    return 0;
}

static void mix_set(int mask)                    /* the mix: bit k on (its default), else off */
{
    int k;
    for (k = 0; k < 4; k++)
        en_set(P_MWIRES + k, (mask >> k & 1) ? en_param_info(P_MWIRES + k)->def : 0);
}
static int parts(int st, int minutes)
{
    int m, k;
    printf("# %s: rms a minute, dB: all / wires / buoy / station / weather\n", en_style_name(st));
    for (m = 0; m < minutes; m++) {
        double v[5];
        for (k = 0; k < 5; k++) {
            stats_t a = {0};
            en_init();
            style(st);
            mix_set(k ? 1 << (k - 1) : 15);
            en_play(1);
            if (m)
                en_ff(m);
            run(60.0, &a);
            v[k] = rms(&a);
        }
        printf("%3d  %6.1f %6.1f %6.1f %6.1f %6.1f   [%s]\n", m, v[0], v[1], v[2], v[3], v[4],
               en_phase_name(en_phase, en_gale));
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
static int demos(const char *dir)
{
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        en_init();
        style(i);
        en_play(1);
        en_ff(18 + 3 * i);                       /* (each into its day a way: a front coming, for most) */
        run(30.0, &a);
        file_name(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        memset(&a, 0, sizeof a);
        run(20.0, &a);
        wav_close();
        printf("%s (peak %.1f dB, rms %.1f dB) [%s]\n", path, db(a.peak), rms(&a), en_phase_name(en_phase, en_gale));
    }
    en_init();
    style(0);
    en_play(1);
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    memset(&a, 0, sizeof a);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    return 0;
}
static int one_wav(int st, double sec, const char *path, const char *mix, int ffm)
{
    stats_t a = {0};
    en_init();
    style(st);
    if (mix) {
        int m[4] = {80, 80, 80, 64}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MWIRES + k, m[k]);
    }
    en_play(1);
    if (ffm)
        en_ff(ffm);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    return 0;
}

/* the cost: a station in a gale with a gust, the teleprinter and rain going, timed as Low Tide is (thread CPU
 * clock, the quickest of six 10 s stretches) */
static double cost(int st)
{
    static int32_t buf[512];
    double best = 1e9;
    int r, b;
    en_dbg_note = 0;
    en_dbg_chord = 0;
    en_dbg_event = 0;
    en_init();
    style(st);
    en_set(P_FRONTS, 100);
    en_set(P_GUSTS, 100);
    en_set(P_WIND, 100);
    en_play(1);
    en_event(EV_FRONT);
    for (b = 0; b < 100; b++)
        en_render(buf, 256, 4096);
    en_ff(12);                                   /* into the gale */
    for (b = 0; b < 44100 * 5 / 256; b++)
        en_render(buf, 256, 4096);
    for (r = 0; r < 6; r++) {
        double t0, t;
        en_event(EV_GUST);
        en_event(EV_TELE);
        t0 = now_cpu();
        for (b = 0; b < 44100 * 10 / 256; b++)
            en_render(buf, 256, 4096);
        t = (now_cpu() - t0) * 1e9 / (44100.0 * 10.0);
        if (t < best)
            best = t;
    }
    return best;
}
static int bench(void)
{
    int i, wi = 0;
    double worst = 0.0;
    for (i = 0; i < EN_NSTYLES; i++) {
        double c = cost(i);
        printf("  %-16s %.1f ns/frame (in a gale, a gust, the teleprinter)\n", en_style_name(i), c);
        if (c > worst)
            worst = c, wi = i;
    }
    printf("WEATHERVANE busiest: %s %.1f ns/frame\n", en_style_name(wi), worst);
    return 0;
}

int main(int argc, char **argv)
{
    int i;
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : -1);
    if (argc > 3 && !strcmp(argv[1], "parts"))
        return parts(atoi(argv[2]), atoi(argv[3]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 4 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0, argc > 6 ? atoi(argv[6]) : 0);
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench();
    /* the stations: names, recipes, the rings */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS], a[5], b[5];
        int k, s, na, nb;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "name %s too long", en_style_name(i));
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two stations named %s", en_style_name(i));
        for (s = 0; s < 8; s++) {
            int shared = 0, x, y;
            na = en_style_ring(i, s, a);
            nb = en_style_ring(i, s + 1, b);
            for (x = 0; x < na; x++) {
                int iv = ((a[x] - a[0]) % 1200 + 1200) % 1200;
                CHECK(!(iv > 60 && iv < 140), "%s: sector %d: a tone a semitone over the root", en_style_name(i), s);
                for (y = 0; y < nb; y++) {
                    int d = ((a[x] - b[y]) % 1200 + 1200) % 1200;
                    if (d < 30 || d > 1170) {
                        shared++;
                        break;
                    }
                }
            }
            CHECK(shared >= 2, "%s: sectors %d and %d share %d notes", en_style_name(i), s, (s + 1) % 8, shared);
        }
    }
    /* the worlds: fresh ones valid (and only for their own station); a day and more keeps them valid */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        stats_t a = {0};
        int hr;
        en_world_fresh(i, &w0);
        CHECK(en_world_valid(&w0, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w0, (i + 1) % EN_NSTYLES), "%s: world valid for another station", en_style_name(i));
        ear(0);
        en_init();
        style(i);
        en_play(1);
        for (hr = 0; hr < 8; hr++) {
            en_ff(60);
            run(0.3, &a);
            CHECK(en_world_get(&w) == 0 && en_world_valid(&w, i), "%s: world invalid after %d h", en_style_name(i), hr);
        }
        CHECK(w.days >= 3 && w.fronts >= 3, "%s: 8 hours, %u days, %u fronts", en_style_name(i), w.days, w.fronts);
    }
    /* a whole day of each station (Day at its shortest, 30 minutes), heard: the music's rules, the weather's moves,
     * its loudness */
    {
        double lo = 1e9, hi = -1e9;
        for (i = 0; i < EN_NSTYLES; i++) {
            stats_t a = {0};
            uint32_t g0, p0, t0, k0, c0;
            ear(0);
            ear_reset();
            en_init();
            style(i);
            en_set(P_DAY, 0);
            en_play(1);
            {                                    /* (the station's own sector in first: not a step) */
                stats_t z = {0};
                run(0.05, &z);
                ear_reset();
            }
            g0 =en_n_gusts, p0 = en_n_pings, t0 = en_n_teles, k0 = en_n_ticks, c0 = en_n_creaks;
            run(31.0 * 60.0, &a);
            printf("  %-16s a day: rms %5.1f peak %5.1f dB; %u chords (%u not a step), %u notes (%u off, %u off safe), "
                   "%u clashes; wires %u whirr %u buoy %u bell %u; gusts %u ticks %u teleprinter %u creaks %u\n",
                   en_style_name(i), rms(&a), db(a.peak), n_chords, bad_steps, n_notes, bad_notes, bad_safe, clashes,
                   n_role[R_WIRE], n_role[R_WHIRR], n_role[R_BUOY], n_role[R_BELL], en_n_gusts - g0,
                   en_n_ticks - k0, en_n_teles - t0, en_n_creaks - c0);
            CHECK(a.nan == 0, "%s: NaN", en_style_name(i));
            CHECK(db(a.peak) < -1.0, "%s: peak %.1f dB", en_style_name(i), db(a.peak));
            CHECK(rms(&a) > -34.0 && rms(&a) < -16.0, "%s: level %.1f dB", en_style_name(i), rms(&a));
            CHECK(bad_notes == 0, "%s: %u notes off the chord", en_style_name(i), bad_notes);
            CHECK(bad_safe == 0, "%s: %u notes off the safe tones", en_style_name(i), bad_safe);
            CHECK(bad_steps == 0, "%s: the chord jumped", en_style_name(i));
            CHECK(clashes == 0, "%s: %u clashes", en_style_name(i), clashes);
            CHECK(n_chords >= 5, "%s: only %u chords in a day", en_style_name(i), n_chords);
            CHECK(n_role[R_WIRE] > 20 && n_role[R_BUOY] > 40 && n_role[R_WHIRR] > 5, "%s: a part missing",
                  en_style_name(i));
            CHECK(en_n_pings - p0 > 40 && en_n_teles - t0 >= 2 && en_n_ticks - k0 > 10, "%s: the station quiet",
                  en_style_name(i));
            if (rms(&a) < lo)
                lo = rms(&a);
            if (rms(&a) > hi)
                hi = rms(&a);
        }
        printf("  a day's loudness: %.1f .. %.1f dB (%.1f dB apart)\n", lo, hi, hi - lo);
        CHECK(hi - lo < 4.5, "stations' loudness %.1f dB apart", hi - lo);
    }
    /* every station: sound within seconds */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        ear(0);
        en_init();
        style(i);
        en_play(1);
        run(8.0, &a);
        CHECK(rms(&a) > -45.0, "%s: quiet at first (%.1f dB)", en_style_name(i), rms(&a));
    }
    /* everything up, every event: bounded; everything down: still plays */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        int k;
        ear(0);
        en_init();
        style(i);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_play(1);
        en_event(EV_FRONT);
        run(5.0, &a);
        en_ff(10);
        en_event(EV_GUST);
        en_event(EV_TELE);
        en_note(60, 127);
        en_note(67, 127);
        run(240.0, &a);
        en_note(60, 0);
        en_note(67, 0);
        printf("  %-16s everything up, in a gale: peak %.1f dB, rms %.1f dB\n", en_style_name(i), db(a.peak), rms(&a));
        CHECK(a.nan == 0 && db(a.peak) < -0.7, "%s everything up: peak %.1f", en_style_name(i), db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(180.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -60.0, "%s everything down still plays: %.1f", en_style_name(i), db(a.peak));
    }
    /* resting: silence; playing again: sound */
    {
        stats_t a = {0}, b = {0};
        ear(0);
        en_init();
        style(0);
        en_play(1);
        run(30.0, &a);
        en_play(0);
        run(30.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(20.0, &b);
        CHECK(rms(&b) > -50.0, "resumed: rms %.1f", rms(&b));
    }
    /* a key: a wire on the nearest chord tone while held, gone after */
    {
        stats_t a = {0};
        uint32_t n0;
        ear(0);
        ear_reset();
        en_init();
        style(5);
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        n0 = n_role[R_KEY];
        en_note(65, 100);
        run(3.0, &a);
        CHECK(n_role[R_KEY] == n0 + 1 && bad_notes == 0, "a key: no wire");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
        en_note(65, 0);
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key lifted: still %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double v[5];
        int k;
        for (k = 0; k < 5; k++) {
            stats_t a = {0};
            en_init();
            style(i);
            mix_set(k < 4 ? 1 << k : 0);
            en_play(1);
            en_ff(20);
            run(20.0, &a);
            memset(&a, 0, sizeof a);
            en_event(EV_TELE);
            run(60.0, &a);
            v[k] = rms(&a);
        }
        printf("  %-16s mix rms (a front coming): wires %.1f, buoy %.1f, station %.1f, weather %.1f, none %.1f dB\n",
               en_style_name(i), v[0], v[1], v[2], v[3], v[4]);
        CHECK(v[4] < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), v[4]);
        CHECK(v[0] > -45.0 && v[1] > -60.0 && v[2] > -75.0 && v[3] > -50.0, "%s: a part alone silent",
              en_style_name(i));
    }
    /* all off while it plays (a key held too): silence within seconds */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(0);
        en_play(1);
        en_note(62, 100);
        run(40.0, &a);
        for (k = 0; k < 4; k++)
            en_set(P_MWIRES + k, 0);
        run(12.0, &a);
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        en_note(62, 0);
        printf("  all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    /* the cost: the default station and the windiest, in a gale */
    printf("  render: %s %.1f ns/frame, %s %.1f ns/frame in a gale (AMB-1 Low Tide ~168: app/build/bench/run.sh)\n",
           en_style_name(0), cost(0), en_style_name(9), cost(9));
    printf(fails ? "vane_test: %d FAILED\n" : "vane_test: all passed\n", fails);
    return fails != 0;
}

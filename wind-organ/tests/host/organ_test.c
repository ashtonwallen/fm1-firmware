/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WIND ORGAN: ashtonwallen, 2026 */
/* The instrument on the host: the presets' sets and chords (no semitone in a set, every chord tone in its set), the
 * music over a long run (every pipe a wave blows a tone of the chord, every whistle a note of the set, never two
 * pipes a semitone or a minor ninth apart at once, the chord moving on, the wind's phrases), the worlds (fresh ones
 * valid, a day of weather), and the render: every preset makes sound, nothing is NaN, the peaks stay under -1 dBFS
 * over long runs, the presets' loudness within about 4 dB, resting is silent, the keys play, each mix part alone
 * sounds and all off is silence. Then the render's cost in ns a frame.
 *   organ_test                          the checks
 *   organ_test dump STYLE MINUTES [FF]  what a preset plays, wave by wave (FF: the world first runs FF hours)
 *   organ_test parts STYLE MINUTES      each mix part's level, minute by minute
 *   organ_test demos DIR                the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   organ_test wav STYLE SEC FILE [MIX] one preset from power-on (MIX: four levels, "80,68,62,80")
 *   organ_test bench                    the busiest moments' cost, quickest of six 10 s stretches (thread CPU) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "organ.h"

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

/* the pipes sounding together must never rub: a minor second or ninth (or a major seventh) between two at once */
static uint32_t rubs_bad, rub_checks;
static void check_rub(void)
{
    int c[EN_NMOUTH + EN_NWHIS], n = 0, a, b;
    for (a = 0; a < EN_NMOUTH; a++)
        if (en_mouth_amp[a] > 0.2f)
            c[n++] = en_mouth_cents[a];
    for (a = 0; a < EN_NWHIS; a++)
        if (en_whis_amp[a] > 0.2f)
            c[n++] = en_whis_cents[a];
    rub_checks++;
    for (a = 0; a < n; a++)
        for (b = a + 1; b < n; b++) {
            int d = ((c[a] - c[b]) % 1200 + 1200) % 1200;
            if ((d > 50 && d < 160) || (d > 1040 && d < 1150))
                rubs_bad++;
        }
}

static void run(double sec, stats_t *s)
{
    static int32_t buf[512];
    uint32_t b, nb = (uint32_t)(sec * 44100.0 / 256.0), j;
    for (b = 0; b < nb; b++) {
        en_render(buf, 256, 4096);
        if (en_voices > s->maxv)
            s->maxv = en_voices;
        if ((b & 15u) == 0)
            check_rub();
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

static void cname(int cents, char *b)            /* "F#4", "E4-14" */
{
    int n = (cents + 50) / 100, d = cents - n * 100;
    if (d > 4 || d < -4)
        sprintf(b, "%s%d%+d", EN_NOTE_NAME[n % 12], n / 12 - 1, d);
    else
        sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1);
}

/* ---- the ear: chords and breaths, judged as they come */
static const char *const ROLE[] = {"pipe", "DEEP", "wind", "key"};
static int16_t cur_t[4];
static int cur_n, cur_key, cur_style, verbose;
static uint32_t n_pipe, bad_pipe, n_mel, bad_mel, mel_first, bad_mel_first, n_chords, n_waves, n_sets, n_events;
static int phrase_next;
static int rel(int cents) { return ((cents - en_style_tonic(cur_style) * 100) % 1200 + 1200) % 1200; }
static int is_tone(int cents)
{
    int k, r = rel(cents);
    for (k = 0; k < cur_n; k++) {
        int d = r - cur_t[k];
        d = d < 0 ? -d : d;
        if (d < 30 || d > 1170)
            return 1;
    }
    return 0;
}
static int in_set(int cents)
{
    int k, r = rel(cents);
    for (k = 0; k < en_style_nset(cur_style); k++) {
        int d = r - (en_style_set(cur_style, k) + cur_key) % 1200;
        d = d < 0 ? -d : d;
        if (d < 30 || d > 1170)
            return 1;
    }
    return 0;
}
static void dbg_note(uint32_t ms, int cents, float vel, int role, int pipe)
{
    char t[24];
    int tone = is_tone(cents);
    if (role == R_PIPE || role == R_BASS) {
        n_pipe++;
        if (!tone)
            bad_pipe++;
    }
    if (role == R_MEL) {
        n_mel++;
        if (!in_set(cents))
            bad_mel++;
        if (phrase_next) {                       /* a phrase's first note: a chord tone */
            phrase_next = 0;
            mel_first++;
            if (!tone)
                bad_mel_first++;
        }
    }
    if (verbose) {
        cname(cents, t);
        printf("%3u:%04.1f      %-8s %.3f %-5s p%d%s\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, t,
               (double)vel, ROLE[role], pipe, tone ? "" : "  (passing)");
    }
}
static void dbg_chord(uint32_t ms, const int16_t *tones, int n, int key)
{
    char a[24];
    int k, t = en_style_tonic(cur_style) * 100 + 4800;
    memcpy(cur_t, tones, sizeof cur_t);
    cur_n = n;
    cur_key = key;
    n_chords++;
    if (verbose) {
        printf("%3u:%04.1f  ---- chord", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0);
        for (k = 0; k < n; k++) {
            cname(t + tones[k], a);
            a[strlen(a) - 1] = 0;
            printf(" %s", a);
        }
        printf("%s\n", key ? "  (near key)" : "");
    }
}
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    (void)kind;
    n_events++;
    if (!strncmp(what, "the wind ", 9))
        phrase_next = 1;
    if (!strncmp(what, "wave", 4))
        n_waves++;
    if (!strcmp(what, "wave (the set)"))
        n_sets++;
    if (verbose)
        printf("%3u:%04.1f  == %s%s\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, what,
               strncmp(what, "wave", 4) ? "" : "");
}
static void ear(int st, int v)
{
    cur_style = st;
    verbose = v;
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_event = dbg_event;
}
static void ear_reset(void)
{
    n_pipe = bad_pipe = n_mel = bad_mel = mel_first = bad_mel_first = n_chords = n_waves = n_sets = n_events = 0;
    rubs_bad = rub_checks = 0;
}

static void print_world(void)
{
    en_world_t w;
    en_world_get(&w);
    printf("# world: %u min, %u waves, sea %u (%s) heading %u, wind %u heading %u, tide %u min (level %.2f), key %u, "
           "path %u, blows %u, calms %u\n",
           (unsigned)w.minutes, (unsigned)w.waves, w.sea, en_sea_word((float)w.sea * 0.001f), w.sea_to, w.wind,
           w.wind_to, w.tide, (double)en_tide, w.key, w.path, w.blows, w.calms);
}

static int dump(int st, int minutes, int ff_h)
{
    stats_t a = {0};
    int m;
    ear(st, 1);
    en_init();
    style(st);
    if (ff_h)
        en_ff(ff_h * 60);
    en_play(1);
    run(0.05, &a);
    printf("# %s: %s on %s\n", en_style_name(st), en_style_scale(st), EN_NOTE_NAME[en_style_tonic(st) % 12]);
    print_world();
    for (m = 0; m < minutes; m++) {
        run(60.0, &a);
        print_world();
    }
    printf("# peak %.1f dB, rms %.1f dB, max voices %u; pipe breaths %u (off the chord %u), wind notes %u (off the set "
           "%u; phrase starts %u, off the chord %u), rubs %u\n",
           db(a.peak), rms(&a), (unsigned)a.maxv, n_pipe, bad_pipe, n_mel, bad_mel, mel_first, bad_mel_first, rubs_bad);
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
        en_set(P_MPIPES + k, part < 0 || k == part ? en_param_info(P_MPIPES + k)->def : 0);
    en_play(1);
    run(warm, &a);
    en_event(EV_GULL);
    memset(&a, 0, sizeof a);
    run(sec, &a);
    return rms(&a);
}

static int parts(int st, int minutes)
{
    int p, m;
    static const char *const NAME[NPART] = {"pipes", "waves", "wind", "air"};
    for (p = -1; p < NPART; p++) {
        stats_t a = {0};
        int k;
        en_init();
        style(st);
        for (k = 0; k < NPART; k++)
            en_set(P_MPIPES + k, p < 0 || k == p ? en_param_info(P_MPIPES + k)->def : 0);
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

static int demos(const char *dir)
{
    char path[512], name[64];
    int i;
    stats_t a = {0};
    ear(0, 0);
    en_dbg_note = 0;
    en_dbg_chord = 0;
    en_dbg_event = 0;
    for (i = 0; i < EN_NSTYLES; i++) {
        en_init();
        style(i);
        en_play(1);
        run(50.0, &a);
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
    en_play(1);
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    memset(&a, 0, sizeof a);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    return 0;
}

static int one_wav(int st, double sec, const char *path, const char *mix)
{
    stats_t a = {0};
    en_init();
    style(st);
    if (mix) {
        int m[4] = {80, 68, 62, 80}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MPIPES + k, m[k]);
    }
    en_play(1);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    return 0;
}

static double cpu_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
/* the busiest moments: each preset in a blow with everything up, the set rolling in; quickest of six 10 s stretches */
static int bench(void)
{
    static int32_t buf[512];
    double worst = 0.0;
    int i, wi = 0;
    en_dbg_note = 0;
    en_dbg_chord = 0;
    en_dbg_event = 0;
    for (i = 0; i < EN_NSTYLES; i++) {
        double best = 1e9;
        int r, b;
        en_init();
        style(i);
        en_set(P_REACH, 100);
        en_set(P_GULLS, 100);
        en_set(P_BREEZE, 100);
        en_set(P_SWELL, 100);
        en_event(EV_BLOW);
        en_play(1);
        for (b = 0; b < 44100 * 240 / 256; b++)  /* (four minutes: the blow up) */
            en_render(buf, 256, 4096);
        for (r = 0; r < 6; r++) {
            double t0, t;
            en_event(EV_SET);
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

int main(int argc, char **argv)
{
    int i;
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : 0);
    if (argc > 3 && !strcmp(argv[1], "parts"))
        return parts(atoi(argv[2]), atoi(argv[3]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 4 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0);
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench();
    /* the presets: knobs in range, names short and different, sets with no semitone */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k, n = en_style_nset(i), a, b;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "name %s too long", en_style_name(i));
        for (a = 0; a < n; a++)
            for (b = 0; b < n; b++) {
                int d = ((en_style_set(i, b) - en_style_set(i, a)) % 1200 + 1200) % 1200;
                CHECK(a == b || (d > 150 && d < 1050), "%s: a semitone in the set (%d, %d)", en_style_name(i), a, b);
            }
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two presets named %s", en_style_name(i));
    }
    /* the music, over a long run each (Pace up): every pipe a chord tone, every whistle in the set, a phrase's first
     * note a chord tone, no rubs, the chord moving on, both keys over a day's tide */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        en_world_t w;
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        en_set(P_PACE, 100);
        en_set(P_BREEZE, 70);
        en_play(1);
        run(1500.0, &a);
        en_world_get(&w);
        printf("  %-14s 25 min: %u waves (%u in sets), %u chords, %u breaths (%u off), %u wind notes (%u off the set, "
               "%u phrases, %u off), rubs %u/%u\n",
               en_style_name(i), n_waves, n_sets, n_chords, n_pipe, bad_pipe, n_mel, bad_mel, mel_first, bad_mel_first,
               rubs_bad, rub_checks);
        CHECK(n_waves > 120, "%s: %u waves", en_style_name(i), n_waves);
        CHECK(n_chords >= 15, "%s: %u chords in 25 min", en_style_name(i), n_chords);
        CHECK(bad_pipe == 0, "%s: pipes off the chord", en_style_name(i));
        CHECK(bad_mel == 0, "%s: whistles off the set", en_style_name(i));
        CHECK(bad_mel_first == 0, "%s: a phrase starting off the chord", en_style_name(i));
        CHECK(rubs_bad == 0, "%s: two pipes a semitone apart", en_style_name(i));
        CHECK(n_mel > 8, "%s: hardly any wind (%u)", en_style_name(i), n_mel);
        CHECK(a.nan == 0, "%s: NaN", en_style_name(i));
        /* the tide: both keys, no rubs across the change */
        ear_reset();
        en_ff(300);
        run(600.0, &a);
        en_ff(300);
        run(600.0, &a);
        CHECK(bad_pipe == 0 && rubs_bad == 0, "%s: after the tide: %u off, %u rubs", en_style_name(i), bad_pipe,
              rubs_bad);
    }
    /* the worlds: fresh ones valid; a day of weather keeps them valid and brings blows or calms */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        int hr, keys = 0, k0;
        ear(i, 0);
        en_world_fresh(i, &w0);
        CHECK(en_world_valid(&w0, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w0, (i + 1) % EN_NSTYLES), "%s: world valid for another preset", en_style_name(i));
        en_init();
        style(i);
        en_play(1);
        {
            stats_t a = {0};
            run(0.3, &a);
        }
        en_world_get(&w);
        k0 = w.key;
        for (hr = 0; hr < 24; hr++) {
            stats_t a = {0};
            en_ff(60);
            run(0.3, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid after %d h", en_style_name(i), hr);
            if (w.key != k0)
                keys++, k0 = w.key;
        }
        printf("  %-14s a day: %u blows, %u calms, %d key changes, sea %u wind %u\n", en_style_name(i), w.blows,
               w.calms, keys, w.sea, w.wind);
        CHECK(w.blows + w.calms >= 1, "%s: no weather in a day", en_style_name(i));
        CHECK(keys >= 2, "%s: the tide moved no key", en_style_name(i));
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
            run(60.0, &a);
            run(1200.0, &b);
            printf("%-14s first minute rms %5.1f dB peak %5.1f dB; next 20 min rms %5.1f dB peak %5.1f dB, voices %u\n",
                   en_style_name(i), rms(&a), db(a.peak), rms(&b), db(b.peak), (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
            CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
            CHECK(rms(&a) > -40.0, "%s: too quiet", en_style_name(i));
            CHECK(rms(&b) > -34.0 && rms(&b) < -14.0, "%s: level %.1f", en_style_name(i), rms(&b));
            CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
            if (rms(&b) < lo)
                lo = rms(&b), ilo = i;
            if (rms(&b) > hi)
                hi = rms(&b), ihi = i;
        }
        printf("loudness: %s %.1f dB .. %s %.1f dB (%.1f dB apart)\n", en_style_name(ilo), lo, en_style_name(ihi), hi,
               hi - lo);
        CHECK(hi - lo <= 4.5, "presets %.1f dB apart", hi - lo);
    }
    /* a blow, everything up: bounded; everything down still plays */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        int k;
        ear(i, 0);
        en_init();
        style(i);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_play(1);
        en_event(EV_BLOW);
        run(300.0, &a);
        en_event(EV_SET);
        en_note(62, 127);
        en_note(74, 127);
        run(60.0, &a);
        en_note(62, 0);
        en_note(74, 0);
        printf("%-14s everything up, a blow: peak %.1f dB, voices %u\n", en_style_name(i), db(a.peak), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s everything up: peak %.1f", en_style_name(i), db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        en_event(EV_CALM);
        memset(&a, 0, sizeof a);
        run(240.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -60.0, "%s everything down still plays: %.1f", en_style_name(i), db(a.peak));
    }
    /* resting: silence; playing again: sound */
    {
        stats_t a = {0}, b = {0};
        ear(0, 0);
        en_init();
        style(0);
        en_play(1);
        run(30.0, &a);
        en_play(0);
        run(40.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(20.0, &b);
        CHECK(rms(&b) > -50.0, "resumed: rms %.1f", rms(&b));
    }
    /* a key: the nearest pipe, while held, sighing away after */
    {
        stats_t a = {0};
        uint32_t n0;
        ear(5, 0);
        en_init();
        style(5);
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        n0 = en_notes_played;
        en_note(65, 100);
        run(3.0, &a);
        CHECK(en_notes_played == n0 + 1 && en_voices >= 1, "a key: no pipe");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
        en_note(65, 0);
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key lifted: still %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double all = part_rms(i, -1, 30.0, 60.0), p = part_rms(i, 0, 30.0, 60.0), w = part_rms(i, 1, 30.0, 60.0);
        double wi = part_rms(i, 2, 30.0, 60.0), ai = part_rms(i, 3, 30.0, 60.0), none;
        {
            stats_t a = {0};
            int k;
            en_init();
            style(i);
            for (k = 0; k < NPART; k++)
                en_set(P_MPIPES + k, 0);
            en_play(1);
            run(90.0, &a);
            none = rms(&a);
        }
        printf("%-14s mix rms: all %.1f, pipes %.1f, waves %.1f, wind %.1f, air %.1f, none %.1f dB\n",
               en_style_name(i), all, p, w, wi, ai, none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(p > -40.0 && w > -50.0 && wi > -60.0, "%s: a part alone silent", en_style_name(i));
        CHECK(ai > -95.0, "%s: air alone silent", en_style_name(i));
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
        for (k = 0; k < NPART; k++)
            en_set(P_MPIPES + k, 0);
        run(8.0, &a);
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        en_note(62, 0);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    printf(fails ? "organ_test: %d FAILED\n" : "organ_test: all passed\n", fails);
    return fails != 0;
}

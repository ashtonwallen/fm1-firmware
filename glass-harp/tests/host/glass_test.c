/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * GLASS HARP: ashtonwallen, 2026 */
/* The instrument on the host: the tables' tunings and chords (no semitones in a set, every chord's tones in its set,
 * none a minor ninth over its root), the worlds (fresh ones valid, a day of rain and sun keeps every glass in its
 * range and retunes some), the music (every chord glass a chord tone, every melody note's chord start a chord tone,
 * passages that end and begin), and the render: every table makes sound, nothing is NaN, the peaks stay under
 * -1 dBFS over long runs, resting is silent, the keys play, events sound, each mix part alone sounds and all off is
 * silence. Then the render's cost in ns a frame (the CPU check: compare with AMB-1's busiest piece).
 *   glass_test                          the checks
 *   glass_test dump STYLE MINUTES       what a table plays, chord by chord and note by note, with the events
 *   glass_test hours STYLE HOURS        a table's world over hours (fast): its glasses' notes, the weather
 *   glass_test demos DIR                the demo clips: NN-<table>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   glass_test wav STYLE SEC FILE [MIX] one table from power-on (MIX: four levels, "80,0,80,52") */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "glass.h"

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

/* the sounding glasses must never rub (a minor second or ninth between two rubbed at once) */
static uint32_t rubs_bad;
static void check_rub(void)
{
    int a, b, t = en_style_tonic(en_style_i) * 100;
    (void)t;
    for (a = 0; a < EN_NGLASS; a++)
        for (b = a + 1; b < EN_NGLASS; b++)
            if (en_rub[a] > 0.25f && en_rub[b] > 0.25f) {
                int d = ((en_cents[a] - en_cents[b]) % 1200 + 1200) % 1200;
                if ((d > 60 && d < 160) || (d > 1040 && d < 1140))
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
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void cname(int cents, char *b)            /* "F#4", "E4-14" */
{
    int n = (cents + 50) / 100, d = cents - n * 100;
    if (d > 4 || d < -4)
        sprintf(b, "%s%d%+d", EN_NOTE_NAME[n % 12], n / 12 - 1, d);
    else
        sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1);
}

/* ---- the ear: chords and notes, judged as they come */
static const char *const ROLE[] = {"chord", "bass", "MEL", "drop", "cascade", "key"};
static const char *const SEC[] = {"gap", "intro", "A", "A'", "end"};
static int16_t cur_t[3];
static int cur_on, cur_style, verbose;
static uint32_t n_chordnotes, bad_chordnotes, n_mel, mel_strong, bad_mel_strong, n_chords;
static uint32_t last_chord_ms;
static int is_tone(int cents)
{
    int k, rel = ((cents - en_style_tonic(cur_style) * 100) % 1200 + 1200) % 1200;
    for (k = 0; k < 3; k++) {
        int d = rel - cur_t[k];
        d = d < 0 ? -d : d;
        if (d < 30 || d > 1170)
            return 1;
    }
    return 0;
}
static void dbg_note(uint32_t ms, int cents, float vel, int role, int glass)
{
    char t[24];
    int tone = is_tone(cents);
    if (role == R_CHORD || role == R_BASS) {
        n_chordnotes++;
        if (!tone)
            bad_chordnotes++;
    }
    if (role == R_MEL) {
        n_mel++;
        if (ms - last_chord_ms < 200u) {         /* a note on the chord's start: a chord tone */
            mel_strong++;
            if (!tone)
                bad_mel_strong++;
        }
    }
    if (verbose && (verbose > 1 || role != R_DROP)) {
        cname(cents, t);
        printf("%3u:%04.1f  %-8s %.2f %-7s g%d%s\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, t, (double)vel,
               ROLE[role], glass, tone ? "" : "  (passing)");
    }
}
static void dbg_chord(uint32_t ms, const int16_t *tones, int section)
{
    char a[24], b[24], c[24];
    int t = en_style_tonic(cur_style) * 100 + 4800;
    memcpy(cur_t, tones, sizeof cur_t);
    cur_on = 1;
    n_chords++;
    last_chord_ms = ms;
    if (verbose) {
        cname(t + tones[0], a);
        cname(t + tones[1], b);
        cname(t + tones[2], c);
        a[strlen(a) - 1] = 0, b[strlen(b) - 1] = 0, c[strlen(c) - 1] = 0;
        printf("%3u:%04.1f  ---- chord %s %s %s  [%s]\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, a, b, c,
               SEC[section]);
    }
}
static uint32_t n_events, n_passages;
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    (void)kind;
    n_events++;
    if (!strncmp(what, "passage", 7))
        n_passages++;
    if (verbose)
        printf("%3u:%04.1f  ==== %s\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, what);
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
    n_chordnotes = bad_chordnotes = n_mel = mel_strong = bad_mel_strong = n_chords = n_events = n_passages = 0;
    rubs_bad = 0;
}

static void print_world(int st)
{
    en_world_t w;
    int i;
    char t[24];
    en_world_get(&w);
    printf("# world: %u min, rain %u, squalls %u, suns %u, passages %u |", (unsigned)w.minutes, w.rain, w.squalls,
           w.suns, w.passages);
    for (i = 0; i < w.nglass; i++) {
        cname(en_deg_cents(st, en_glass_deg(&w.g[i])), t);
        printf(" %s(%u%%)", t, (unsigned)(w.g[i].water * 100u / EN_WATER));
    }
    printf(" | leaks:");
    for (i = 0; i < w.nleak; i++)
        printf(" g%u", w.leak[i].target);
    printf("\n");
}

static int dump(int st, int minutes, int seed)   /* seed: the world first runs on seed x 5 hours, silently */
{
    stats_t a = {0};
    ear(st, 1);
    en_init();
    style(st);
    if (seed)
        en_ff(seed * 300);
    en_play(1);
    run(0.05, &a);
    printf("# %s: %s on %s\n", en_style_name(st), en_style_scale(st), EN_NOTE_NAME[en_style_tonic(st) % 12]);
    print_world(st);
    run(60.0 * minutes, &a);
    print_world(st);
    printf("# peak %.1f dB, rms %.1f dB, max voices %u; chord notes %u (off the chord %u), melody %u (on a chord's "
           "start %u, off it %u), rubs %u\n",
           db(a.peak), db(sqrt(a.sum2 / a.n)), (unsigned)a.maxv, n_chordnotes, bad_chordnotes, n_mel, mel_strong,
           bad_mel_strong, rubs_bad);
    return 0;
}

static int hours(int st, int h)
{
    int i;
    ear(st, 0);
    en_init();
    style(st);
    en_play(1);
    {
        stats_t a = {0};
        run(0.05, &a);
    }
    print_world(st);
    for (i = 0; i < h; i++) {
        stats_t a = {0};
        en_ff(60);
        run(0.05, &a);
        print_world(st);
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
        run(40.0, &a);
        file_name(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        memset(&a, 0, sizeof a);
        run(20.0, &a);
        wav_close();
        printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), db(sqrt(a.sum2 / a.n)));
    }
    en_init();
    style(0);
    en_play(1);
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    memset(&a, 0, sizeof a);
    wav_open(path);
    run(180.0, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), db(sqrt(a.sum2 / a.n)));
    return 0;
}

static int one_wav(int st, double sec, const char *path, const char *mix)
{
    stats_t a = {0};
    en_init();
    style(st);
    if (mix) {
        int m[4] = {80, 80, 80, 52}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MGLASS + k, m[k]);
    }
    en_play(1);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), db(sqrt(a.sum2 / a.n)));
    return 0;
}

static double rms_of(int st, int mixmask, double warm, double sec)   /* the mix: bit k on (default level) */
{
    stats_t a = {0};
    int k;
    en_init();
    style(st);
    for (k = 0; k < 4; k++)
        en_set(P_MGLASS + k, (mixmask >> k & 1) ? en_param_info(P_MGLASS + k)->def : 0);
    en_play(1);
    run(warm, &a);
    memset(&a, 0, sizeof a);
    run(sec, &a);
    return db(sqrt(a.sum2 / a.n));
}

int main(int argc, char **argv)
{
    int i;
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : 0);
    if (argc > 3 && !strcmp(argv[1], "hours"))
        return hours(atoi(argv[2]), atoi(argv[3]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 4 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0);
    /* the tunings and the chords */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k, n = en_style_nset(i), a, b;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "name %s too long", en_style_name(i));
        for (a = 0; a < n; a++)
            for (b = 0; b < n; b++) {
                int d = ((en_deg_cents(i, b) - en_deg_cents(i, a)) % 1200 + 1200) % 1200;
                CHECK(a == b || d > 150, "%s: a semitone in the set (%d, %d)", en_style_name(i), a, b);
            }
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two tables named %s", en_style_name(i));
    }
    /* every chord the fingers play, over many passages: its tones in the set, none a minor ninth over the root */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        en_set(P_PACE, 100);
        en_play(1);
        run(900.0, &a);
        printf("  %-16s 15 min fast: %u passages, %u chords, %u chord notes (%u off), %u melody notes (%u on a chord's "
               "start, %u off), rubs %u\n",
               en_style_name(i), n_passages, n_chords, n_chordnotes, bad_chordnotes, n_mel, mel_strong, bad_mel_strong,
               rubs_bad);
        CHECK(n_passages >= 3, "%s: %u passages in 15 min", en_style_name(i), n_passages);
        CHECK(bad_chordnotes == 0, "%s: chord glasses off the chord", en_style_name(i));
        CHECK(bad_mel_strong == 0, "%s: melody off the chord on a chord's start", en_style_name(i));
        CHECK(rubs_bad == 0, "%s: two glasses a semitone apart", en_style_name(i));
        CHECK(n_mel > 10, "%s: hardly any melody (%u)", en_style_name(i), n_mel);
    }
    {                                            /* the chords themselves: tones in the set, root's intervals */
        for (i = 0; i < EN_NSTYLES; i++) {
            int seen = 0;
            ear(i, 0);
            en_init();
            style(i);
            en_play(1);
            {
                stats_t a = {0};
                int c, d, n = en_style_nset(i), k;
                uint32_t c0 = 0;
                for (c = 0; c < 200 && seen < 40; c++) {
                    run(1.0, &a);
                    if (n_chords != c0) {
                        c0 = n_chords;
                        seen++;
                        for (k = 0; k < 3; k++) {
                            int in = 0, iv = ((cur_t[k] - cur_t[0]) % 1200 + 1200) % 1200;
                            for (d = 0; d < n; d++)
                                if ((en_deg_cents(i, d) - en_style_tonic(i) * 100) % 1200 == cur_t[k])
                                    in = 1;
                            CHECK(in, "%s: chord tone %d not in the set", en_style_name(i), cur_t[k]);
                            CHECK(!(iv > 60 && iv < 160), "%s: a minor ninth over the root", en_style_name(i));
                        }
                    }
                }
            }
        }
    }
    /* the worlds: fresh ones valid; a day keeps every glass in its range, retunes some, brings weather */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        int k, hr;
        uint32_t rt0;
        ear(i, 0);
        en_world_fresh(i, &w0);
        CHECK(en_world_valid(&w0, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w0, (i + 1) % EN_NSTYLES), "%s: world valid for another table", en_style_name(i));
        for (k = 0; k + 1 < w0.nglass; k++)
            CHECK(en_deg_cents(i, w0.g[k].hi) <= en_deg_cents(i, w0.g[k + 1].hi), "%s: glasses out of order",
                  en_style_name(i));
        en_init();
        style(i);
        en_play(1);
        rt0 = en_retunes;
        for (hr = 0; hr < 24; hr++) {
            stats_t a = {0};
            en_ff(60);
            run(0.3, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid after %d h", en_style_name(i), hr);
            for (k = 0; k < w.nglass; k++) {
                int d = en_glass_deg(&w.g[k]);
                CHECK(d >= w.g[k].lo && d <= w.g[k].hi, "%s: glass %d out of range", en_style_name(i), k);
            }
        }
        printf("  %-16s a day: %u retunes, %u squalls, %u sunbreaks, rain now %u\n", en_style_name(i),
               (unsigned)(en_retunes - rt0), w.squalls, w.suns, w.rain);
        CHECK(en_retunes - rt0 >= 3, "%s: nothing retuned in a day", en_style_name(i));
        CHECK(w.squalls + w.suns >= 2, "%s: no weather in a day", en_style_name(i));
    }
    /* every table: sound within seconds, bounded over a long run, nothing NaN */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, b = {0};
        uint32_t n0;
        ear(i, 0);
        en_init();
        style(i);
        en_play(1);
        run(60.0, &a);
        n0 = en_notes_played;
        run(540.0, &b);
        printf("%-16s first minute rms %5.1f dB peak %5.1f dB; next 9 min peak %5.1f dB, rms %5.1f dB, notes/min %4.1f, "
               "voices %u\n",
               en_style_name(i), db(sqrt(a.sum2 / a.n)), db(a.peak), db(b.peak), db(sqrt(b.sum2 / b.n)),
               (double)(en_notes_played - n0) / 9.0, (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(db(sqrt(a.sum2 / a.n)) > -40.0, "%s: too quiet", en_style_name(i));
        CHECK(db(sqrt(b.sum2 / b.n)) > -36.0 && db(sqrt(b.sum2 / b.n)) < -14.0, "%s: level %.1f", en_style_name(i),
              db(sqrt(b.sum2 / b.n)));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
    }
    /* events: each sounds; everything up stays bounded; everything down still plays */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        uint32_t n0;
        int k;
        ear(i, 0);
        en_init();
        style(i);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_play(1);
        run(5.0, &a);
        n0 = en_notes_played;
        en_event(EV_SQUALL);
        run(260.0, &a);
        CHECK(en_notes_played > n0 + 10, "%s: the squall silent", en_style_name(i));
        en_event(EV_SUN);
        en_event(EV_LEAK);
        run(180.0, &a);
        printf("%-16s everything up, every event: peak %.1f dB, voices %u\n", en_style_name(i), db(a.peak), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s everything up: peak %.1f", en_style_name(i), db(a.peak));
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
        ear(0, 0);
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
        CHECK(db(sqrt(b.sum2 / b.n)) > -50.0, "resumed: rms %.1f", db(sqrt(b.sum2 / b.n)));
    }
    /* a key: a finger round the nearest glass while held, lifted after */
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
        CHECK(en_notes_played == n0 + 1 && en_voices >= 1, "a key: no glass");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
        en_note(65, 0);
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key lifted: still %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds; all off is silence; the music stays without the rain */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double all = rms_of(i, 15, 30.0, 60.0), none = rms_of(i, 0, 30.0, 60.0), gl = rms_of(i, 1, 30.0, 60.0);
        double ri = rms_of(i, 2, 30.0, 60.0), sh = rms_of(i, 4, 30.0, 60.0), rn = rms_of(i, 8, 30.0, 60.0);
        printf("%-16s mix rms: all %.1f, glass %.1f, ring %.1f, shimmer %.1f, rain %.1f, none %.1f dB\n",
               en_style_name(i), all, gl, ri, sh, rn, none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(gl > -45.0 && sh > -60.0 && rn > -70.0, "%s: a part alone silent", en_style_name(i));
        CHECK(ri > -80.0, "%s: ring alone silent", en_style_name(i));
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
            en_set(P_MGLASS + k, 0);
        run(10.0, &a);              /* (the room rings away first) */
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        en_note(62, 0);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    /* the cost: ns a frame, each table as it is, then dense with every event going */
    {
        static int32_t buf[512];
        double worst = 0.0;
        int wi = 0, pass;
        en_dbg_note = 0;
        en_dbg_chord = 0;
        en_dbg_event = 0;
        for (pass = 0; pass < 2; pass++)
            for (i = 0; i < EN_NSTYLES; i++) {
                double t0, dt;
                int b, mv = 0;
                en_init();
                style(i);
                if (pass) {
                    en_set(P_FINGERS, 100);
                    en_set(P_DROPS, 100);
                    en_set(P_PACE, 100);
                    en_set(P_ROOM, 100);
                    en_set(P_MRAIN, 100);
                    en_set(P_MSHIM, 100);
                }
                en_play(1);
                for (b = 0; b < 3000; b++)
                    en_render(buf, 256, 4096);
                if (pass)
                    en_event(EV_SQUALL);
                t0 = now();
                for (b = 0; b < 12000; b++) {
                    en_render(buf, 256, 4096);
                    mv = en_voices > mv ? en_voices : mv;
                }
                dt = (now() - t0) / (12000.0 * 256.0) * 1e9;
                printf("  %-16s %s%.1f ns/frame, %d voices at most\n", en_style_name(i), pass ? "dense: " : "", dt, mv);
                if (dt > worst)
                    worst = dt, wi = i + pass * 100;
            }
        printf("render: busiest %s%s %.1f ns/frame (AMB-1 Low Tide ~168)\n", en_style_name(wi % 100),
               wi >= 100 ? " (dense)" : "", worst);
    }
    printf(fails ? "glass_test: %d FAILED\n" : "glass_test: all passed\n", fails);
    return fails != 0;
}

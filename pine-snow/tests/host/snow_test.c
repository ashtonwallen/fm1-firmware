/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * PINE SNOW: ashtonwallen, 2026 */
/* The place on the host: the presets (every chord note in the mode, no two a semitone or a minor ninth apart, the
 * set a pentatonic in the mode, enough bell and melody notes over every chord), the music (every bell and melody note
 * from the set and never a minor ninth over a chord tone, melody notes on a chord change chord tones, passages that
 * end and begin), the worlds (fresh ones valid, a day of weather keeps them valid and brings flurries and clearings,
 * the light moves), and the render: every preset makes sound at a steady level, nothing is NaN, the peaks stay
 * under -1 dBFS, resting is silent, the keys play, every event sounds, each mix part alone sounds and all off is
 * silence. Then the render's cost in ns a frame (the CPU check: compare with AMB-1's busiest piece).
 *   snow_test                          the checks
 *   snow_test dump STYLE MINUTES [SEED] what a preset plays, chord by chord and note by note, with the events
 *   snow_test hours STYLE HOURS        a preset's world over hours (fast): snowfall, light, events
 *   snow_test demos DIR                the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   snow_test wav STYLE SEC FILE [MIX] one preset from power-on (MIX: four levels, "80,80,72,72")
 *   snow_test stems                    each part's level alone, every preset */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "snow.h"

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
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static int pcb(int n) { return 1 << (n % 12); }

/* ---- the ear: chords and notes, judged as they come */
static const char *const ROLE[] = {"pad", "MEL", "bell", "key", "owl"};
static const char *const SEC[] = {"gap", "intro", "A", "A'", "end"};
static int cur_style, verbose;
static uint16_t cur_pcs;
static uint32_t n_bell, bad_bell, n_mel, bad_mel, mel_strong, bad_mel_strong, n_chords, n_owl, bad_owl;
static uint32_t last_chord_ms, n_passages, n_events;
static void dbg_note(uint32_t ms, int note, float vel, int role)
{
    char t[16];
    uint16_t set = en_style_set(cur_style);
    int fit = !(cur_pcs & pcb(note + 11)), tone = (cur_pcs & pcb(note)) != 0;
    if (role == R_BELL) {
        n_bell++;
        if (!fit || !(set & pcb(note)))
            bad_bell++;
    }
    if (role == R_MEL) {
        n_mel++;
        if (!fit || !(set & pcb(note)))
            bad_mel++;
        if (ms - last_chord_ms < 200u) {
            mel_strong++;
            if (!tone)
                bad_mel_strong++;
        }
    }
    if (role == R_OWL) {
        n_owl++;
        if (!tone)
            bad_owl++;
    }
    if (verbose && (verbose > 1 || role != R_PAD)) {
        nname(note, t);
        printf("%3u:%04.1f  %-5s %.2f %-5s%s\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, t, (double)vel,
               ROLE[role], tone ? "" : "  (not a chord tone)");
    }
}
static void dbg_chord(uint32_t ms, const uint8_t *c, int section)
{
    int k;
    cur_pcs = 0;
    for (k = 0; k < 4; k++)
        cur_pcs |= (uint16_t)pcb(c[k]);
    n_chords++;
    last_chord_ms = ms;
    if (verbose) {
        char a[4][8];
        for (k = 0; k < 4; k++)
            nname(c[k], a[k]);
        printf("%3u:%04.1f  ---- chord %s %s %s %s  (%s%s) [%s]\n", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0,
               a[0], a[1], a[2], a[3], EN_NOTE_NAME[en_chord_pc % 12], en_chord_q == 1 ? "m" : en_chord_q == 2 ? "sus" : "",
               SEC[section]);
    }
}
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    (void)kind;
    n_events++;
    if (!strncmp(what, "passage", 7))
        n_passages++;
    if (verbose)
        printf("%3u:%04.1f  ==== %s (snow %.2f, light %.2f, wind %.2f, %02u:%02u)\n", ms / 60000u,
               (double)(ms % 60000u / 100u) / 10.0, what, (double)en_snow, (double)en_light, (double)en_gust,
               en_tod / 60u, en_tod % 60u);
}
static void ear(int st, int v)
{
    cur_style = st;
    verbose = v;
    cur_pcs = 0;
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_event = dbg_event;
}
static void ear_reset(void)
{
    n_bell = bad_bell = n_mel = bad_mel = mel_strong = bad_mel_strong = n_chords = n_owl = bad_owl = 0;
    n_passages = n_events = 0;
}

static void print_world(void)
{
    en_world_t w;
    en_world_get(&w);
    printf("# world: %u min, snow %u (to %u), load %u, flurries %u, clears %u, slides %u, calls %u, passages %u, "
           "%02u:%02u light %.2f\n",
           (unsigned)w.minutes, w.snow, w.snow_to, w.load, w.flurries, w.clears, w.slides, w.calls, w.passages,
           en_tod / 60u, en_tod % 60u, (double)en_light);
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
    printf("# %s: %s\n", en_style_name(st), en_style_scale(st));
    print_world();
    run(60.0 * minutes, &a);
    print_world();
    printf("# peak %.1f dB, rms %.1f dB, max voices %u; bells %u (off %u), melody %u (on a change %u, off it %u, "
           "bad %u), owl %u (off %u)\n",
           db(a.peak), rms(&a), (unsigned)a.maxv, n_bell, bad_bell, n_mel, mel_strong, bad_mel_strong, bad_mel, n_owl,
           bad_owl);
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
    print_world();
    for (i = 0; i < h; i++) {
        stats_t a = {0};
        en_ff(60);
        run(1.1, &a);
        print_world();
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
    int i, t;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        en_init();
        style(i);
        en_play(1);
        run(45.0, &a);
        for (t = 0; t < 120 && !(en_section == SEC_A || en_section == SEC_B); t++)   /* (in a passage) */
            run(1.0, &a);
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
        int m[4] = {80, 80, 72, 72}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MPAD + k, m[k]);
    }
    en_play(1);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), rms(&a));
    return 0;
}

static double rms_of(int st, int mixmask, double warm, double sec)   /* the mix: bit k on (default level) */
{
    stats_t a = {0};
    int k;
    en_init();
    style(st);
    for (k = 0; k < 4; k++)
        en_set(P_MPAD + k, (mixmask >> k & 1) ? en_param_info(P_MPAD + k)->def : 0);
    en_play(1);
    run(warm, &a);
    memset(&a, 0, sizeof a);
    run(sec, &a);
    return rms(&a);
}

static int stems(void)
{
    int i;
    for (i = 0; i < EN_NSTYLES; i++)
        printf("%-12s all %5.1f  pad %5.1f  flakes %5.1f  forest %5.1f  snow %5.1f dB\n", en_style_name(i),
               rms_of(i, 15, 30.0, 240.0), rms_of(i, 1, 30.0, 240.0), rms_of(i, 2, 30.0, 240.0),
               rms_of(i, 4, 30.0, 240.0), rms_of(i, 8, 30.0, 240.0));
    return 0;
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
    if (argc > 1 && !strcmp(argv[1], "stems"))
        return stems();
    /* the presets: knobs in range, names, the chords and the sets */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k, a, b, path, n, cnt = 0;
        uint16_t mode = en_style_mode(i), set = en_style_set(i);
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "name %s too long", en_style_name(i));
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two presets named %s", en_style_name(i));
        for (n = 0; n < 12; n++)
            cnt += (mode >> n) & 1;
        CHECK(cnt == 7, "%s: a mode of %d notes", en_style_name(i), cnt);
        CHECK((set & ~mode) == 0, "%s: the set leaves the mode", en_style_name(i));
        for (cnt = 0, n = 0; n < 12; n++)
            cnt += (set >> n) & 1;
        CHECK(cnt == 5, "%s: a set of %d notes", en_style_name(i), cnt);
        for (path = 0; path < en_style_npath(i); path++)
            for (k = 0; k < 4; k++) {
                const uint8_t *c = en_style_chord(i, path, k);
                uint16_t pcs = 0;
                int fit = 0;
                for (a = 0; a < 4; a++) {
                    CHECK(mode & pcb(c[a]), "%s: chord %d.%d note %d out of the mode", en_style_name(i), path, k, c[a]);
                    CHECK(a == 0 || c[a] > c[a - 1], "%s: chord %d.%d not low to high", en_style_name(i), path, k);
                    for (b = a + 1; b < 4; b++)
                        CHECK(c[b] - c[a] != 1 && c[b] - c[a] != 13, "%s: chord %d.%d has a semitone or minor ninth",
                              en_style_name(i), path, k);
                    pcs |= (uint16_t)pcb(c[a]);
                }
                CHECK(c[0] >= 40 && c[3] <= 70, "%s: chord %d.%d out of the pad's register", en_style_name(i), path, k);
                for (n = 0; n < 12; n++)
                    if ((set & (1 << n)) && !(pcs & pcb(n + 11)))
                        fit++;
                CHECK(fit >= 3, "%s: chord %d.%d leaves %d notes of the set", en_style_name(i), path, k, fit);
                if (k > 0) {                     /* voice-led: no line leaps more than a seventh (the bass may) */
                    const uint8_t *pc = en_style_chord(i, path, k - 1);
                    for (a = 1; a < 4; a++)
                        CHECK(abs(c[a] - pc[a]) <= 7, "%s: chord %d.%d line %d leaps %d", en_style_name(i), path, k,
                              a, c[a] - pc[a]);
                }
            }
    }
    /* the music, 15 minutes of every preset (fast): bells and melody from the set, fitting the chord */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        en_set(P_PACE, 100);
        en_set(P_SONG, 100);
        en_play(1);
        run(900.0, &a);
        printf("  %-12s 15 min fast: %u passages, %u chords, %u bells (%u off), %u melody notes (%u on a change, %u "
               "off it, %u off the set)\n",
               en_style_name(i), n_passages, n_chords, n_bell, bad_bell, n_mel, mel_strong, bad_mel_strong, bad_mel);
        CHECK(n_passages >= 4, "%s: %u passages in 15 min", en_style_name(i), n_passages);
        CHECK(bad_bell == 0, "%s: bells off the chord", en_style_name(i));
        CHECK(bad_mel == 0 && bad_mel_strong == 0, "%s: melody off the chord", en_style_name(i));
        CHECK(n_mel > 10 && mel_strong > 2, "%s: hardly any melody (%u)", en_style_name(i), n_mel);
        CHECK(n_bell > 30, "%s: hardly any bells (%u)", en_style_name(i), n_bell);
    }
    /* the worlds: fresh ones valid; a day keeps them valid, brings weather, moves the light */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w0, w;
        int hr;
        float smin = 2.0f, smax = -1.0f, lmin = 2.0f, lmax = -1.0f;
        ear(i, 0);
        en_world_fresh(i, &w0);
        CHECK(en_world_valid(&w0, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w0, (i + 1) % EN_NSTYLES), "%s: world valid for another preset", en_style_name(i));
        en_init();
        style(i);
        en_play(1);
        for (hr = 0; hr < 24; hr++) {
            stats_t a = {0};
            en_ff(60);
            run(1.1, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid after %d h", en_style_name(i), hr);
            smin = en_snow < smin ? en_snow : smin;
            smax = en_snow > smax ? en_snow : smax;
            lmin = en_light < lmin ? en_light : lmin;
            lmax = en_light > lmax ? en_light : lmax;
        }
        printf("  %-12s a day: snow %.2f..%.2f, light %.2f..%.2f, %u flurries, %u clearings, load %u\n",
               en_style_name(i), (double)smin, (double)smax, (double)lmin, (double)lmax, w.flurries, w.clears, w.load);
        CHECK(smax - smin > 0.2f, "%s: the snowfall never changes", en_style_name(i));
        CHECK(w.flurries + w.clears >= 2, "%s: no weather in a day", en_style_name(i));
    }
    /* every preset: sound within seconds, a steady level, bounded, nothing NaN */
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
        printf("%-12s first minute rms %5.1f dB peak %5.1f dB; next 9 min peak %5.1f dB, rms %5.1f dB, notes/min %4.1f, "
               "voices %u\n",
               en_style_name(i), rms(&a), db(a.peak), db(b.peak), rms(&b), (double)(en_notes_played - n0) / 9.0,
               (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(rms(&a) > -42.0, "%s: too quiet", en_style_name(i));
        CHECK(rms(&b) > -36.0 && rms(&b) < -16.0, "%s: level %.1f", en_style_name(i), rms(&b));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
    }
    /* events: each sounds (the forest and the snow alone); everything up stays bounded; everything down still plays */
    {
        static const int EV[] = {EV_OWL, EV_RAVEN, EV_DEER, EV_SLIDE, EV_CREAK};
        static const char *const EVN[] = {"owl", "raven", "deer", "slide", "creak"};
        int e;
        for (e = 0; e < 5; e++) {
            stats_t a = {0}, b = {0};
            ear(6, 0);
            en_init();
            style(6);
            en_set(P_MPAD, 0);
            en_set(P_MFLAKE, 0);
            en_set(P_WIND, 0);
            en_set(P_MSNOW, EV[e] == EV_SLIDE ? 80 : 0);
            en_set(P_EVENTS, 0);
            en_play(1);
            run(20.0, &a);
            en_event(EV[e]);
            run(5.0, &b);
            printf("  event %-6s peak %5.1f dB over %5.1f dB before\n", EVN[e], db(b.peak), db(a.peak));
            CHECK(db(b.peak) > db(a.peak) + 6.0 && db(b.peak) > -50.0, "event %s silent", EVN[e]);
            CHECK(db(b.peak) < -10.0, "event %s too loud (%.1f dB)", EVN[e], db(b.peak));
        }
    }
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
        en_event(EV_FLURRY);
        en_event(EV_OWL);
        en_event(EV_DEER);
        en_event(EV_SLIDE);
        run(300.0, &a);
        CHECK(en_notes_played > n0 + 10, "%s: the flurry silent", en_style_name(i));
        en_event(EV_CLEAR);
        en_event(EV_RAVEN);
        en_event(EV_CREAK);
        run(200.0, &a);
        printf("%-12s everything up, every event: peak %.1f dB, voices %u\n", en_style_name(i), db(a.peak), a.maxv);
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
        CHECK(rms(&b) > -50.0, "resumed: rms %.1f", rms(&b));
    }
    /* a key: a bell at the nearest note of the set, even resting */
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
        CHECK(en_notes_played == n0 + 1, "a key: no bell");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
        en_note(65, 0);
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key: still %.1f dB after 20 s", db(a.peak));
    }
    /* the mix: each part alone sounds; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double all = rms_of(i, 15, 30.0, 90.0), none = rms_of(i, 0, 30.0, 60.0), pd = rms_of(i, 1, 30.0, 90.0);
        double fl = rms_of(i, 2, 30.0, 90.0), fo = rms_of(i, 4, 30.0, 90.0), sw = rms_of(i, 8, 30.0, 90.0);
        printf("%-12s mix rms: all %.1f, pad %.1f, flakes %.1f, forest %.1f, snow %.1f, none %.1f dB\n",
               en_style_name(i), all, pd, fl, fo, sw, none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(pd > -45.0 && fl > -65.0 && fo > -70.0 && sw > -75.0, "%s: a part alone silent", en_style_name(i));
    }
    /* all off while it plays (a key struck too): silence within seconds */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(0);
        en_play(1);
        run(40.0, &a);
        for (k = 0; k < 4; k++)
            en_set(P_MPAD + k, 0);
        en_note(62, 100);
        run(12.0, &a);              /* (the room and the bell ring away first) */
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    /* the cost: ns a frame, each preset as it is, then dense with every event going */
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
                    en_set(P_BELLS, 100);
                    en_set(P_SONG, 100);
                    en_set(P_PACE, 100);
                    en_set(P_WIND, 100);
                    en_set(P_ROOM, 100);
                }
                en_play(1);
                for (b = 0; b < 3000; b++)
                    en_render(buf, 256, 4096);
                if (pass) {
                    en_event(EV_FLURRY);
                    en_event(EV_OWL);
                    en_event(EV_RAVEN);
                    en_event(EV_CREAK);
                    en_event(EV_SLIDE);
                }
                t0 = now();
                for (b = 0; b < 12000; b++) {
                    en_render(buf, 256, 4096);
                    mv = en_voices > mv ? en_voices : mv;
                    if (pass && b % 1500 == 0) {
                        en_event(EV_DEER);
                        en_event(EV_SLIDE);
                        en_event(EV_CREAK);
                        en_event(EV_OWL);
                    }
                }
                dt = (now() - t0) / (12000.0 * 256.0) * 1e9;
                printf("  %-12s %s%.1f ns/frame, %d voices at most\n", en_style_name(i), pass ? "dense: " : "", dt, mv);
                if (dt > worst)
                    worst = dt, wi = i + pass * 100;
            }
        printf("render: busiest %s%s %.1f ns/frame (AMB-1 Low Tide ~168)\n", en_style_name(wi % 100),
               wi >= 100 ? " (dense)" : "", worst);
    }
    printf(fails ? "snow_test: %d FAILED\n" : "snow_test: all passed\n", fails);
    return fails != 0;
}

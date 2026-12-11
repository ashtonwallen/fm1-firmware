/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * BEEHIVE: ashtonwallen, 2026 */
/* The instrument on the host: the hives' chords (the hum's voicings: no minor second or ninth in them, no low
 * clusters; the melody sets: no semitone in them, none a semitone over a note of the hum), the worlds (fresh ones
 * valid; days and seasons pass, the colony grows and shrinks, things happen), the music (every flight, dance, piping
 * and chime note in the chord's set as it sounds, dances that come, foragers that fly), and the render: every hive
 * makes sound, nothing is NaN, the peaks stay under -1 dBFS over long runs, night still hums, resting is silent, the
 * keys plant, events sound, each mix part alone sounds and all off is silence. Then the render's cost in ns a frame
 * (the CPU check: compare with AMB-1's busiest piece).
 *   hive_test                           the checks
 *   hive_test dump STYLE MINUTES [H]    what a hive plays, chord by chord and note by note, with the events (H: the
 *                                       world first runs on H hours, silently)
 *   hive_test hours STYLE HOURS         a hive's world over hours (fast): its time, season, colony, weather, chord
 *   hive_test demos DIR                 the demo clips: NN-<hive>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   hive_test wav STYLE SEC FILE [MIX] [H]  one hive from power-on (MIX: four levels, "80,0,80,50"; H hours on) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "hive.h"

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

/* ---- the ear: chords and notes, judged as they come */
static const char *const ROLE[] = {"hum", "fly", "home", "DANCE", "pipe", "chime", "comb"};
static int cur_style, cur_chord, verbose;
static uint32_t n_notes, bad_notes, n_dance, n_fly, n_chords, n_pipe, n_chime, n_events;
static uint32_t clash;                           /* a flight a semitone over a sounding hum note or another flight */

static void check_clash(void)
{
    int a, b;
    for (a = 0; a < EN_NFLY; a++) {
        if (!en_fly[a].on || en_fly[a].lvl < 0.5f || en_fly[a].dir == 2 || en_fly[a].glide)
            continue;
        for (b = 0; b < EN_NFLY; b++)
            if (b != a && en_fly[b].on && en_fly[b].lvl > 0.5f && en_fly[b].dir != 2 && !en_fly[b].glide) {
                int d = ((en_fly[a].note - en_fly[b].note) % 12 + 12) % 12;
                if (d == 1)
                    clash++;
            }
        for (b = 0; b < EN_NHUM; b++)
            if (en_hum[b] > 0.3f) {
                int d = ((int)en_fly[a].note - (int)en_hum_note[b]) % 12;
                if (en_fly[a].note > en_hum_note[b] && (d + 12) % 12 == 1)
                    clash++;
            }
    }
}

static void cname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void tstamp(uint32_t ms) { printf("%3u:%04.1f  ", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0); }

static void dbg_note(uint32_t ms, int note, float vel, int role)
{
    char t[16];
    int ok = 1;
    if (role != R_HUM) {
        n_notes++;
        ok = (en_chord_mel(cur_style, cur_chord) >> (note % 12)) & 1u;
        if (!ok)
            bad_notes++;
    }
    if (role == R_DANCE)
        n_dance++;
    if (role == R_FLY || role == R_HOME)
        n_fly++;
    if (role == R_PIPE)
        n_pipe++;
    if (role == R_CHIME)
        n_chime++;
    if (verbose && role != R_HUM && (verbose > 1 || role >= R_DANCE)) {
        cname(note, t);
        tstamp(ms);
        printf("%-5s %.2f %s%s\n", t, (double)vel, ROLE[role], ok ? "" : "  (OFF THE SET)");
    }
}
static void dbg_chord(uint32_t ms, int chord, const uint8_t *hum, int nhum)
{
    char t[16];
    int i;
    cur_chord = chord;
    n_chords++;
    if (verbose) {
        tstamp(ms);
        printf("---- %s  (hum %d:", en_chord_name(cur_style, chord), nhum);
        for (i = 0; i < 6; i++) {
            cname(hum[i], t);
            printf(" %s", t);
        }
        printf(")  [%s]\n", en_species_name(en_flower_kind(cur_style, chord)));
    }
}
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    (void)kind;
    n_events++;
    if (verbose) {
        tstamp(ms);
        printf("==== %s\n", what);
    }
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
    n_notes = bad_notes = n_dance = n_fly = n_chords = n_pipe = n_chime = n_events = clash = 0;
}

static void run(double sec, stats_t *s)
{
    static int32_t buf[512];
    uint32_t b, nb = (uint32_t)(sec * 44100.0 / 256.0), j;
    for (b = 0; b < nb; b++) {
        en_render(buf, 256, 4096);
        cur_chord = en_chord;
        if (en_voices > s->maxv)
            s->maxv = en_voices;
        if ((b & 7u) == 0)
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
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void print_world(int st)
{
    en_world_t w;
    int tod;
    en_world_get(&w);
    tod = en_tod_minutes(w.hsec);
    printf("# %4u min | day %u %02d:%02d %-12s | colony %4u honey %4u | busy %.2f forage %.2f | rain %.2f cold %.2f | "
           "%s %-7s | swarms %u pipings %u dances %u planted %u\n",
           (unsigned)w.minutes, (unsigned)(w.hsec / EN_DAY_S), tod / 60, tod % 60,
           en_season_name((float)w.hsec / (float)(EN_DAY_S * EN_YEAR_DAYS)), w.pop, w.honey, (double)en_busy,
           (double)en_forage, (double)en_rain, (double)en_cold,
           en_mode == M_FORAGE ? "forage " : en_mode == M_INSIDE ? "inside " : en_mode == M_DANCE ? "dance  " :
           en_mode == M_RECRUIT ? "recruit" : "SWARM  ",
           en_chord_name(st, w.chord), w.swarms, w.pipings, w.dances, w.nplant);
}

static int dump(int st, int minutes, int hours_on)
{
    stats_t a = {0};
    int m;
    ear(st, 2);
    en_init();
    style(st);
    if (hours_on)
        en_ff(hours_on * 60);
    en_play(1);
    run(0.05, &a);
    printf("# %s: %s on %s\n", en_style_name(st), en_style_mode(st), EN_NOTE_NAME[en_style_key(st)]);
    print_world(st);
    for (m = 0; m < minutes; m++) {
        run(60.0, &a);
        if (m % 5 == 4)
            print_world(st);
    }
    print_world(st);
    printf("# peak %.1f dB, rms %.1f dB, max voices %u; notes %u (off the set %u), dances %u notes, flights %u, "
           "pipes %u, clashes %u\n",
           db(a.peak), db(sqrt(a.sum2 / a.n)), (unsigned)a.maxv, n_notes, bad_notes, n_dance, n_fly, n_pipe, clash);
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
    for (i = 0; i < h * 4; i++) {
        stats_t a = {0};
        en_ff(15);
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

static int one_wav(int st, double sec, const char *path, const char *mix, int hours_on)
{
    stats_t a = {0};
    en_init();
    style(st);
    if (mix && strcmp(mix, "-")) {
        int m[4] = {80, 80, 80, 50}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MHUM + k, m[k]);
    }
    if (hours_on)
        en_ff(hours_on * 60);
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
        en_set(P_MHUM + k, (mixmask >> k & 1) ? en_param_info(P_MHUM + k)->def : 0);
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
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0, argc > 6 ? atoi(argv[6]) : 0);
    /* the hives: names, knobs, and every chord's voicing and melody set */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k, c, d, a, b, maxmove = 0;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "name %s too long", en_style_name(i));
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two hives named %s", en_style_name(i));
        for (c = 0; c < EN_NCH; c++) {
            const uint8_t *v = en_chord_voices(i, c);
            uint16_t mel = en_chord_mel(i, c), hum = 0;
            int nm = 0;
            CHECK(strlen(en_chord_name(i, c)) <= 7, "%s: chord name %s", en_style_name(i), en_chord_name(i, c));
            for (a = 0; a < 6; a++) {
                hum |= (uint16_t)(1u << (v[a] % 12));
                CHECK(a == 0 || v[a] > v[0], "%s %s: the bass not lowest", en_style_name(i), en_chord_name(i, c));
                CHECK(v[a] >= 34 && v[a] <= 74, "%s %s: a hum note out of range", en_style_name(i),
                      en_chord_name(i, c));
                for (b = a + 1; b < 6; b++) {
                    int dd = abs((int)v[a] - (int)v[b]);
                    CHECK(dd % 12 != 1, "%s %s: a minor second/ninth in the hum (%d %d)", en_style_name(i),
                          en_chord_name(i, c), v[a], v[b]);
                    CHECK(dd != 0, "%s %s: a doubled note", en_style_name(i), en_chord_name(i, c));
                    CHECK(dd > 2 || (v[a] >= 55 && v[b] >= 55), "%s %s: a low cluster (%d %d)", en_style_name(i),
                          en_chord_name(i, c), v[a], v[b]);
                    CHECK(dd > 2 || (v[a] >= 55 && v[b] >= 55), "%s %s: a low second", en_style_name(i),
                          en_chord_name(i, c));
                }
            }
            for (a = 0; a < 12; a++) {
                if (!(mel >> a & 1u))
                    continue;
                nm++;
                CHECK(!(mel >> ((a + 1) % 12) & 1u), "%s %s: a semitone in the melody set", en_style_name(i),
                      en_chord_name(i, c));
                CHECK(!(hum >> ((a + 11) % 12) & 1u), "%s %s: melody note %s a semitone over the hum",
                      en_style_name(i), en_chord_name(i, c), EN_NOTE_NAME[a]);
            }
            CHECK(nm >= 4, "%s %s: a thin melody set", en_style_name(i), en_chord_name(i, c));
            CHECK((mel & hum) != 0, "%s %s: no chord tone in the melody set", en_style_name(i), en_chord_name(i, c));
            for (d = 0; d < EN_NCH; d++)
                for (a = 0; a < 6; a++) {
                    int mv = abs((int)v[a] - (int)en_chord_voices(i, d)[a]);
                    maxmove = mv > maxmove ? mv : maxmove;
                }
        }
        printf("  %-16s %s on %s: largest move of a hum voice between chords %d semitones\n", en_style_name(i),
               en_style_mode(i), EN_NOTE_NAME[en_style_key(i)], maxmove);
        CHECK(maxmove <= 12, "%s: a hum voice leaps %d", en_style_name(i), maxmove);
    }
    /* the music, 20 minutes of each hive (from its morning): every note in its chord's set, dances, flights */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        en_world_t w;
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        en_play(1);
        run(1200.0, &a);
        en_world_get(&w);
        printf("  %-16s 20 min: %u chords, %u notes (%u off the set), %u dance notes (%u dances), %u flights, "
               "%u pipes, clashes %u, voices %u\n",
               en_style_name(i), n_chords, n_notes, bad_notes, n_dance, w.dances, n_fly, n_pipe, clash, a.maxv);
        CHECK(bad_notes == 0, "%s: notes off the chord's set", en_style_name(i));
        CHECK(clash == 0, "%s: a flight a semitone over the hum or another", en_style_name(i));
        CHECK(w.dances >= 4, "%s: %u dances in 20 min", en_style_name(i), w.dances);
        CHECK(n_fly >= 40, "%s: %u flights in 20 min", en_style_name(i), n_fly);
        CHECK(n_chords >= 4, "%s: the harmony stands still (%u chords)", en_style_name(i), n_chords);
    }
    /* the worlds: fresh ones valid; a real day passes (15 hive days at the Day knob's middle): days and nights, the
     * colony changes, things happen; still valid */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        int hr, nights = 0, days = 0;
        float minb = 9.0f, maxb = 0.0f;
        ear(i, 0);
        en_world_fresh(i, &w0);
        CHECK(en_world_valid(&w0, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w0, (i + 1) % EN_NSTYLES), "%s: world valid for another hive", en_style_name(i));
        en_init();
        style(i);
        en_play(1);
        for (hr = 0; hr < 48; hr++) {
            stats_t a = {0};
            en_ff(30);
            run(0.3, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid after %d h", en_style_name(i), hr / 2);
            minb = en_busy < minb ? en_busy : minb;
            maxb = en_busy > maxb ? en_busy : maxb;
            if (en_light < 0.1f)
                nights++;
            else
                days++;
        }
        printf("  %-16s 24 h on: %s now, colony %u (from %u), swarms %u, pipings %u, busy %.2f..%.2f, %d of 48 "
               "half-hours at night\n",
               en_style_name(i), en_season_name(en_season), w.pop, w0.pop, w.swarms, w.pipings, (double)minb,
               (double)maxb, nights);
        CHECK(nights > 2 && days > 20, "%s: no day and night (%d nights)", en_style_name(i), nights);
        CHECK(maxb - minb > 0.25f, "%s: the hum never swells or settles", en_style_name(i));
        CHECK(w.hsec != w0.hsec, "%s: the time stands", en_style_name(i));
    }
    {                                            /* things happen: over three days with Events high, every hive */
        int tot = 0;
        for (i = 0; i < EN_NSTYLES; i++) {
            en_world_t w;
            ear(i, 0);
            en_init();
            style(i);
            en_set(P_EVENTS, 85);
            en_play(1);
            {
                stats_t a = {0};
                int d;
                for (d = 0; d < 6; d++) {
                    en_ff(12 * 60);
                    run(0.2, &a);
                }
            }
            en_world_get(&w);
            tot += w.swarms + w.pipings;
            CHECK(w.swarms + w.pipings >= 1, "%s: nothing in three days", en_style_name(i));
        }
        printf("  events high, three days each: %d swarms and pipings in all\n", tot);
    }
    /* every hive: sound within seconds, bounded over a long run, nothing NaN */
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
        CHECK(db(sqrt(b.sum2 / b.n)) > -34.0 && db(sqrt(b.sum2 / b.n)) < -14.0, "%s: level %.1f", en_style_name(i),
              db(sqrt(b.sum2 / b.n)));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
    }
    /* night: the hum murmurs on (quieter, but there), the comb sings now and then */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        int k;
        ear(i, 0);
        en_init();
        style(i);
        en_play(1);
        run(1.0, &a);
        for (k = 0; k < 96 && en_light > 0.05f; k++) {
            en_ff(1);
            run(0.1, &a);
        }
        run(30.0, &a);
        memset(&a, 0, sizeof a);
        run(60.0, &a);
        printf("%-16s at night: rms %.1f dB, mode %d\n", en_style_name(i), db(sqrt(a.sum2 / a.n)), en_mode);
        CHECK(en_mode == M_INSIDE, "%s: foraging at night", en_style_name(i));
        CHECK(db(sqrt(a.sum2 / a.n)) > -42.0, "%s: night silent (%.1f)", en_style_name(i), db(sqrt(a.sum2 / a.n)));
    }
    /* events: each sounds; everything up stays bounded; everything down still plays */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        uint32_t n0;
        int k;
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_play(1);
        run(5.0, &a);
        n0 = en_notes_played;
        en_event(EV_SWARM);
        run(100.0, &a);
        CHECK(en_notes_played > n0 + 20, "%s: the swarm silent", en_style_name(i));
        CHECK(n_pipe > 5, "%s: no piping in the swarm", en_style_name(i));
        en_event(EV_PIPE);
        run(30.0, &a);
        en_event(EV_RAIN);
        en_event(EV_COLD);
        run(180.0, &a);
        printf("%-16s everything up, every event: peak %.1f dB, voices %u, notes off the set %u\n", en_style_name(i),
               db(a.peak), a.maxv, bad_notes);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s everything up: peak %.1f", en_style_name(i), db(a.peak));
        CHECK(bad_notes == 0, "%s: events off the set", en_style_name(i));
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
        CHECK(db(sqrt(b.sum2 / b.n)) > -45.0, "resumed: rms %.1f", db(sqrt(b.sum2 / b.n)));
    }
    /* a key: a flower planted, its note chiming (in the set), a forager to it */
    {
        stats_t a = {0};
        en_world_t w;
        uint32_t f0;
        ear(5, 0);
        ear_reset();
        en_init();
        style(5);
        en_play(1);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        f0 = en_flights;
        en_note(65, 100);
        en_note(65, 0);
        run(4.0, &a);
        en_world_get(&w);
        CHECK(w.nplant == 1 && w.plant[0].life > 0, "a key: nothing planted");
        CHECK(n_chime == 1 && bad_notes == 0, "a key: the chime (%u, %u off)", n_chime, bad_notes);
        CHECK(en_flights > f0, "a key: no forager went");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double all = rms_of(i, 15, 30.0, 60.0), none = rms_of(i, 0, 30.0, 60.0), hu = rms_of(i, 1, 30.0, 60.0);
        double fl = rms_of(i, 2, 30.0, 120.0), da = rms_of(i, 4, 20.0, 120.0), ga = rms_of(i, 8, 30.0, 60.0);
        printf("%-16s mix rms: all %.1f, hum %.1f, flight %.1f, dance %.1f, garden %.1f, none %.1f dB\n",
               en_style_name(i), all, hu, fl, da, ga, none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(hu > -45.0 && fl > -60.0 && da > -70.0 && ga > -75.0, "%s: a part alone silent", en_style_name(i));
    }
    /* all off while it plays: silence within seconds */
    {
        stats_t a = {0};
        int k;
        en_init();
        style(0);
        en_play(1);
        run(40.0, &a);
        for (k = 0; k < 4; k++)
            en_set(P_MHUM + k, 0);
        run(10.0, &a);                           /* (the room rings away first) */
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    /* the cost: ns a frame, each hive as it is, then dense with a swarm going */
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
                    en_set(P_COLONY, 100);
                    en_set(P_FORAGERS, 100);
                    en_set(P_PACE, 100);
                    en_set(P_ROOM, 100);
                    en_set(P_MGARDEN, 100);
                }
                en_play(1);
                for (b = 0; b < 3000; b++)
                    en_render(buf, 256, 4096);
                if (pass)
                    en_event(EV_SWARM);
                t0 = now();
                for (b = 0; b < 6000; b++) {
                    en_render(buf, 256, 4096);
                    mv = en_voices > mv ? en_voices : mv;
                }
                dt = (now() - t0) / (6000.0 * 256.0) * 1e9;
                printf("  %-16s %s%.1f ns/frame, %d voices at most\n", en_style_name(i), pass ? "dense: " : "", dt, mv);
                if (dt > worst)
                    worst = dt, wi = i + pass * 100;
            }
        printf("render: busiest %s%s %.1f ns/frame (AMB-1 Low Tide ~168)\n", en_style_name(wi % 100),
               wi >= 100 ? " (dense)" : "", worst);
    }
    printf(fails ? "hive_test: %d FAILED\n" : "hive_test: all passed\n", fails);
    return fails != 0;
}

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CARAVAN: ashtonwallen, 2026 */
/* The instrument on the host: every oud and ney note is a note of the maqam playing (quarter tones included), the
 * drone holds the tonic and fifth, every stage of the day comes round and makes sound, the peaks stay under -1 dBFS
 * over long runs, a halt falls silent (no stuck notes), the keys play in the maqam, each mix part alone sounds and all
 * off leaves only the desert, the world stays valid over days. Then the render's cost in ns a frame.
 *   caravan_test                              the checks
 *   caravan_test dump STYLE MINUTES [HOUR]    what the band plays, note by note, with the events
 *   caravan_test wav STYLE SEC FILE [HOUR]    one route from HOUR (default: power-on's first light)
 *   caravan_test long STYLE MINUTES FILE      a long run: a line a minute (stage, clock, levels, notes), and a WAV
 *   caravan_test demos DIR                    one 20 s WAV per route, settled, and a 3 min 00-listen.wav
 *   caravan_test stages STYLE DIR             20 s of each stage (night, first light, walking, heat, oasis, camp, storm) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "caravan.h"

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
static double rms(const stats_t *s) { return s->n ? sqrt(s->sum2 / s->n) : 0.0; }
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static double cpu_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void cname(int cents, char *b)            /* "F#4", "E4-50" */
{
    int n = (cents + 50) / 100, d = cents - n * 100;
    if (d > 4 || d < -4)
        sprintf(b, "%s%d%+d", EN_NOTE_NAME[n % 12], n / 12 - 1, d);
    else
        sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1);
}

/* ---- the ear */
static const char *const ROLE[] = {"oud", "NEY", "drum", "drone", "bell", "key"};

static int cur_style, verbose;
static uint32_t n_mel, bad_mel, n_drone, bad_drone, n_drum, n_ney, n_oud, n_bell, n_key, bad_key, n_events;
static uint32_t ev_kind[8];
static void dbg_note(uint32_t ms, int cents, float vel, int role, int what)
{
    char b[16];
    if (role == R_OUD || role == R_NEY) {
        n_mel++;
        if (role == R_NEY)
            n_ney++;
        else
            n_oud++;
        if (!en_in_mode(cur_style, what, cents)) {
            bad_mel++;
            if (bad_mel < 6) {
                cname(cents, b);
                printf("  off-mode %s %s (maqam %s)\n", ROLE[role], b, en_style_maqam(cur_style, what));
            }
        }
    } else if (role == R_KEY) {
        n_key++;
        if (!en_in_mode(cur_style, what, cents))
            bad_key++;
    } else if (role == R_DRONE) {
        int rel = ((cents - en_style_tonic(cur_style, 0) * 100) % 1200 + 1200) % 1200;
        n_drone++;
        if (rel != 0 && rel != 700)
            bad_drone++;
    } else if (role == R_DRUM)
        n_drum++;
    else if (role == R_BELL)
        n_bell++;
    if (verbose && (verbose > 1 || role != R_DRUM)) {
        if (role == R_DRUM)
            printf("%8.2f  %-5s %s %.2f\n", ms / 1000.0, ROLE[role], EN_HIT_NAME[cents % 9], (double)vel);
        else {
            cname(cents, b);
            printf("%8.2f  %-5s %-7s %.2f\n", ms / 1000.0, ROLE[role], b, (double)vel);
        }
    }
}
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    n_events++;
    if (kind >= 0 && kind < 8)
        ev_kind[kind]++;
    if (verbose) {
        en_world_t w;
        en_world_get(&w);
        printf("%8.2f  ---- %s (%02d:%02d day %d)\n", ms / 1000.0, what, w.clock / 60, w.clock % 60, w.day);
    }
}
static void ear_reset(void)
{
    n_mel = bad_mel = n_drone = bad_drone = n_drum = n_ney = n_oud = n_bell = n_key = bad_key = n_events = 0;
    memset(ev_kind, 0, sizeof ev_kind);
}

static void at_hour(int st, int hour, int min)
{
    stats_t s = {0};
    cur_style = st;
    style(st);
    en_play(1);
    run(0.05, &s);
    if (hour >= 0)
        en_hour(hour * 60 + min);
    run(0.05, &s);
}

static int dump(int st, int minutes, int hour)
{
    stats_t s = {0};
    if (!verbose)
        verbose = 1;
    at_hour(st, hour >= 100 ? 9 : hour, 0);
    if (hour == 100)
        en_event(EV_OASIS);
    if (hour == 101)
        en_event(EV_STORM);
    printf("%s: %s / %s\n", en_style_name(st), en_style_maqam(st, 0), en_style_maqam(st, 1));
    run(minutes * 60.0, &s);
    printf("notes %u (oud %u ney %u) off-mode %u, drums %u, bells %u, peak %.1f dB rms %.1f dB\n", n_mel, n_oud, n_ney,
           bad_mel, n_drum, n_bell, db(s.peak), db(rms(&s)));
    return 0;
}

static int one_wav(int st, double sec, const char *path, int hour)
{
    stats_t s = {0};
    at_hour(st, hour >= 100 ? 9 : hour, 0);
    if (hour == 100)
        en_event(EV_OASIS);
    if (hour == 101)
        en_event(EV_STORM);
    wav_open(path);
    run(sec, &s);
    wav_close();
    printf("%s  peak %.1f dB  rms %.1f dB\n", path, db(s.peak), db(rms(&s)));
    return 0;
}

/* a long run: a line a minute: the caravan's clock and stage, the level, notes that minute */
static int long_run(int st, int minutes, const char *path)
{
    int m;
    stats_t all = {0};
    uint32_t last = 0;
    at_hour(st, -1, 0);
    if (path)
        wav_open(path);
    printf("min  clock  day stage        iqa       tempo  peak    rms   notes  oud ney\n");
    for (m = 0; m < minutes; m++) {
        stats_t s = {0};
        en_world_t w;
        uint32_t o0 = n_oud, n0 = n_ney;
        run(60.0, &s);
        en_world_get(&w);
        printf("%3d  %02d:%02d  %3d %-12s %-9s %5d %6.1f %6.1f  %5u %4u %3u\n", m + 1, w.clock / 60, w.clock % 60, w.day,
               EN_STAGE_NAME[en_stage], EN_IQA_NAME[en_iqa], en_tempo, db(s.peak), db(rms(&s)), n_mel - last,
               n_oud - o0, n_ney - n0);
        last = n_mel;
        if (s.peak > all.peak)
            all.peak = s.peak;
        all.sum2 += s.sum2;
        all.n += s.n;
        all.nan += s.nan;
    }
    wav_close();
    printf("all: peak %.1f dB rms %.1f dB, notes %u off-mode %u, events %u (storms %u oases %u)\n", db(all.peak),
           db(rms(&all)), n_mel, bad_mel, n_events, ev_kind[EV_STORM], ev_kind[EV_OASIS]);
    return 0;
}

static void file_name(int i, char *name)
{
    const char *s = en_style_name(i);
    int k = 0;
    for (; *s; s++)
        name[k++] = *s == ' ' ? '-' : *s;
    name[k] = 0;
}

static const int STAGE_HOUR[7][2] = {{23, 0}, {5, 30}, {9, 0}, {13, 0}, {9, 0}, {19, 40}, {10, 0}};
static const char *const STAGE_FILE[7] = {"night", "first-light", "walking", "heat", "oasis", "camp", "storm"};
static void to_stage(int st, int stage)
{
    stats_t s = {0};
    at_hour(st, STAGE_HOUR[stage][0], STAGE_HOUR[stage][1]);
    if (stage == ST_OASIS)
        en_event(EV_OASIS);
    if (stage == ST_STORM)
        en_event(EV_STORM);
    run(stage == ST_STORM ? 12.0 : 8.0, &s);     /* the band catches up */
}

static int stages(int st, const char *dir)
{
    int k;
    for (k = 0; k < 7; k++) {
        char path[512];
        stats_t s = {0};
        to_stage(st, k);
        snprintf(path, sizeof path, "%s/%s.wav", dir, STAGE_FILE[k]);
        wav_open(path);
        run(20.0, &s);
        wav_close();
        printf("%-12s %s  peak %.1f dB  rms %.1f dB\n", STAGE_FILE[k], EN_STAGE_NAME[en_stage], db(s.peak), db(rms(&s)));
    }
    return 0;
}

static int demos(const char *dir)
{
    int i;
    char path[512], name[64];
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t s = {0};
        to_stage(i, i % 3 == 0 ? ST_WALK : i % 3 == 1 ? ST_OASIS : ST_NIGHT);
        file_name(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.0, &s);
        wav_close();
        printf("%s  peak %.1f dB  rms %.1f dB\n", path, db(s.peak), db(rms(&s)));
    }
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    return one_wav(0, 180.0, path, -1);
}

static double rms_of(int st, int stage, int part)  /* one mix part alone (-1: all off), at a stage */
{
    stats_t s = {0};
    int k;
    to_stage(st, stage);
    for (k = P_MOUD; k <= P_MDRONE; k++)
        en_set(k, (k - P_MOUD) == part ? EN_MIX0 : 0);
    run(16.0, &s);
    for (k = P_MOUD; k <= P_MDRONE; k++)
        en_set(k, EN_MIX0);
    return rms(&s);
}

int main(int argc, char **argv)
{
    int i, k;
    en_init();
    en_dbg_note = dbg_note;
    en_dbg_event = dbg_event;
    if (argc >= 6 && !strcmp(argv[1], "dump"))
        verbose = 2;
    if (argc >= 4 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc >= 5 ? atoi(argv[4]) : -1);
    if (argc >= 5 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc >= 6 ? atoi(argv[5]) : -1);
    if (argc >= 4 && !strcmp(argv[1], "long"))
        return long_run(atoi(argv[2]), atoi(argv[3]), argc >= 5 ? argv[4] : 0);
    if (argc >= 3 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc >= 4 && !strcmp(argv[1], "stages"))
        return stages(atoi(argv[2]), argv[3]);
#ifdef EN_PROF
    if (argc >= 2 && !strcmp(argv[1], "prof")) {   /* ns a frame per part, at each stage */
        extern double en_prof[8];
        static const char *const PN[7] = {"oud", "ney", "drums", "drone", "desert", "room", "bus"};
        int stg;
        for (stg = 0; stg < 7; stg++) {
            stats_t s = {0};
            double t0, tot;
            to_stage(0, stg);
            memset(en_prof, 0, sizeof en_prof);
            t0 = now();
            run(30.0, &s);
            tot = (now() - t0) * 1e9 / (30.0 * 44100.0);
            printf("%-12s %6.1f ns:", EN_STAGE_NAME[stg], tot);
            for (k = 0; k < 7; k++)
                printf(" %s %.1f", PN[k], en_prof[k] * 1e9 / (30.0 * 44100.0));
            printf("\n");
        }
        return 0;
    }
#endif

    if (argc >= 4 && !strcmp(argv[1], "note")) {   /* note KEY FILE: one oud note from a key, alone, 3 s */
        stats_t s = {0};
        style(0);
        run(0.1, &s);
        wav_open(argv[3]);
        en_note(atoi(argv[2]), 110);
        run(1.5, &s);
        en_note(atoi(argv[2]), 0);
        run(1.5, &s);
        wav_close();
        printf("note %s: peak %.1f dB rms %.1f dB\n", argv[2], db(s.peak), db(rms(&s)));
        return 0;
    }
    if (argc >= 6 && !strcmp(argv[1], "solo")) {   /* solo STYLE STAGE PART FILE: one mix part alone (4: desert), 20 s */
        stats_t s = {0};
        int part = atoi(argv[4]);
        to_stage(atoi(argv[2]), atoi(argv[3]));
        for (k = P_MOUD; k <= P_MDRONE; k++)
            en_set(k, (k - P_MOUD) == part ? EN_MIX0 : 0);
        en_set(P_DESERT, part == 4 ? 60 : 0);
        run(1.0, &s);
        wav_open(argv[5]);
        run(20.0, &s);
        wav_close();
        printf("solo %d: peak %.1f dB rms %.1f dB\n", part, db(s.peak), db(rms(&s)));
        return 0;
    }
    if (argc >= 2 && !strcmp(argv[1], "bench")) {   /* ns a frame: every route at the oasis and camp, the worst */
        double worst = 0.0;
        int wi = 0, stg;
        for (i = 0; i < EN_NSTYLES; i++)
            for (stg = ST_WALK; stg <= ST_CAMP; stg++) {
                stats_t s = {0};
                double best = 1e9;
                int r;
                if (stg == ST_HEAT)
                    continue;
                to_stage(i, stg);
                run(10.0, &s);
                for (r = 0; r < 6; r++) {
                    double t0 = cpu_now(), t;
                    run(10.0, &s);
                    t = (cpu_now() - t0) * 1e9 / (10.0 * 44100.0);
                    if (t < best)
                        best = t;
                }
                if (best > worst) {
                    worst = best;
                    wi = i * 10 + stg;
                }
            }
        printf("CARAVAN busiest: %s at %s, %.1f ns/frame\n", en_style_name(wi / 10), EN_STAGE_NAME[wi % 10], worst);
        return 0;
    }

    /* the written music: bars, endings, ranges */
    CHECK(en_check_material() == 0, "the written music has faults");

    /* the maqamat: every degree in mode, the octave too; rest masks sensible */
    for (i = 0; i < EN_NSTYLES; i++)
        for (k = -14; k <= 21; k++) {
            CHECK(en_in_mode(i, 0, en_deg_cents(i, 0, k)), "%s degree %d not in mode", en_style_name(i), k);
            CHECK(en_in_mode(i, 1, en_deg_cents(i, 1, k)), "%s mode 1 degree %d", en_style_name(i), k);
            CHECK(en_deg_cents(i, 0, k + 7) - en_deg_cents(i, 0, k) == 1200, "%s octave", en_style_name(i));
        }
    /* fresh worlds are valid; names fit the screen */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w;
        en_world_fresh(i, &w);
        CHECK(en_world_valid(&w, i), "%s fresh world invalid", en_style_name(i));
        CHECK(strlen(en_style_name(i)) <= 16, "%s name too long", en_style_name(i));
    }

    /* every route, every stage: sound, in mode, under -1 dBFS */
    for (i = 0; i < EN_NSTYLES; i++) {
        int stg;
        for (stg = 0; stg < 7; stg++) {
            stats_t s = {0};
            ear_reset();
            to_stage(i, stg);
            CHECK(en_stage == stg, "%s: stage %d wanted, got %d", en_style_name(i), stg, en_stage);
            run(30.0, &s);
            CHECK(s.nan == 0, "%s %s: NaN", en_style_name(i), EN_STAGE_NAME[stg]);
            CHECK(db(s.peak) < -1.0, "%s %s: peak %.1f dB", en_style_name(i), EN_STAGE_NAME[stg], db(s.peak));
            CHECK(db(rms(&s)) > -42.0, "%s %s: too quiet (%.1f dB)", en_style_name(i), EN_STAGE_NAME[stg], db(rms(&s)));
            CHECK(bad_mel == 0, "%s %s: %u notes off the maqam", en_style_name(i), EN_STAGE_NAME[stg], bad_mel);
            CHECK(bad_drone == 0, "%s: drone off", en_style_name(i));
            if (stg == ST_WALK || stg == ST_OASIS)
                CHECK(n_drum > 10, "%s %s: no drums (%u)", en_style_name(i), EN_STAGE_NAME[stg], n_drum);
            if (stg == ST_NIGHT)
                CHECK(n_ney > 3 && n_drum == 0, "%s night: ney %u drums %u", en_style_name(i), n_ney, n_drum);
            if (stg == ST_DAWN)
                CHECK(n_oud > 3 && n_drum == 0, "%s first light: oud %u drums %u", en_style_name(i), n_oud, n_drum);
            if (stg == ST_OASIS)
                CHECK(n_oud > 10 && n_ney > 4, "%s oasis: oud %u ney %u", en_style_name(i), n_oud, n_ney);
            if (stg == ST_STORM)
                CHECK(n_oud == 0 && n_ney == 0, "%s storm: oud %u ney %u", en_style_name(i), n_oud, n_ney);
            printf("  %-15s %-12s peak %5.1f rms %5.1f  oud %3u ney %3u drums %3u\n", stg ? "" : en_style_name(i),
                   EN_STAGE_NAME[stg], db(s.peak), db(rms(&s)), n_oud, n_ney, n_drum);
        }
    }

    /* a long day (route 0, the day at 24 minutes): every stage comes round, the world stays valid, peaks hold */
    {
        stats_t s = {0};
        int seen = 0, m;
        en_world_t w;
        ear_reset();
        at_hour(0, 5, 40);
        en_set(P_DAY, 0);
        en_set(P_STORMS, 100);
        en_set(P_OASES, 80);
        for (m = 0; m < 60; m++) {
            run(60.0, &s);
            seen |= 1 << en_stage;
        }
        en_world_get(&w);
        CHECK(en_world_valid(&w, 0), "the world after an hour invalid");
        CHECK(seen == 0x7F, "stages seen in an hour of fast days: %x", seen);
        CHECK(db(s.peak) < -1.0, "a long run's peak %.1f dB", db(s.peak));
        CHECK(bad_mel == 0, "a long run: %u notes off the maqam", bad_mel);
        CHECK(w.day >= 3, "days: %d", w.day);
        CHECK(ev_kind[EV_STORM] >= 1 && ev_kind[EV_OASIS] >= 1, "storms %u oases %u", ev_kind[EV_STORM],
              ev_kind[EV_OASIS]);
        printf("an hour of 24-minute days: days %d, oases %u, storms %u, tunes %u, notes %u, peak %.1f rms %.1f\n",
               w.day, ev_kind[EV_OASIS], ev_kind[EV_STORM], w.tunes, n_mel, db(s.peak), db(rms(&s)));
    }

    /* days fast-forwarded: still valid */
    {
        en_world_t w;
        at_hour(3, 9, 0);
        en_ff(60 * 24 * 3);
        {
            stats_t s = {0};
            run(0.5, &s);
        }
        en_world_get(&w);
        CHECK(en_world_valid(&w, 3), "three days on: invalid");
        CHECK(w.minutes >= 60 * 24 * 3, "ff minutes %u", w.minutes);
    }

    /* a halt: everything falls quiet (no stuck notes) */
    {
        stats_t s = {0}, q = {0};
        to_stage(0, ST_OASIS);
        run(5.0, &s);
        en_play(0);
        run(14.0, &s);
        run(2.0, &q);
        CHECK(db(rms(&q)) < -60.0 || db(q.peak) < -48.0, "halted: still sounding (rms %.1f peak %.1f)", db(rms(&q)),
              db(q.peak));
        CHECK(en_voices == 0, "halted: %u oud voices on", en_voices);
        en_play(1);
    }

    /* the keys: in the maqam */
    {
        stats_t s = {0};
        ear_reset();
        to_stage(1, ST_NIGHT);
        for (k = 48; k < 72; k++) {
            en_note(k, 100);
            run(0.1, &s);
            en_note(k, 0);
        }
        CHECK(n_key == 24 && bad_key == 0, "keys %u, off the maqam %u", n_key, bad_key);
    }

    /* the mix: each part alone sounds (at the oasis; the drone at night); all off leaves the desert alone, soft */
    {
        static const char *const PART[4] = {"oud", "ney", "drums", "drone"};
        double all_off = rms_of(0, ST_OASIS, -1);
        for (k = 0; k < 4; k++) {
            int sg = k == 3 ? ST_NIGHT : ST_OASIS;
            double r = rms_of(0, sg, k), off = k == 3 ? rms_of(0, ST_NIGHT, -1) : all_off;
            CHECK(r > off * 1.5, "%s alone %.1f dB vs all off %.1f dB", PART[k], db(r), db(off));
            printf("  mix: %-6s alone %.1f dB\n", PART[k], db(r));
        }
        printf("  mix: all off %.1f dB (the desert)\n", db(all_off));
        CHECK(db(all_off) < -30.0, "all off: %.1f dB", db(all_off));
    }

    /* the render's cost: the oasis (everything playing) */
    {
        stats_t s = {0};
        double t0, t1;
        to_stage(0, ST_OASIS);
        t0 = now();
        run(60.0, &s);
        t1 = now();
        printf("render: %.1f ns a frame at the oasis\n", (t1 - t0) * 1e9 / (60.0 * 44100.0));
    }

    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}

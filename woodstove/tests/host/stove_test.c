/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WOODSTOVE: ashtonwallen, 2026 */
/* The place on the host: the tunes (every bar full, every strong beat and chord start on the chord, every note in the
 * mode or its chord), the presets (names, fresh worlds), the worlds over a day (storms come and go, the fire is fed,
 * the kettle boils), the music as it plays (every accompaniment note in its chord, every tune note in the scale or
 * the chord, pieces that end and begin), and the render: every preset makes sound, nothing is NaN, the peaks stay
 * under -1 dBFS over long runs, the presets' levels sit within a few dB, resting is silent, the keys play, events
 * sound, each mix part alone sounds and all off is silence. Then the render's cost in ns a frame.
 *   stove_test                          the checks
 *   stove_test dump STYLE MINUTES [SEED] what the player plays, bar by bar, note by note, and the world's events
 *   stove_test hours STYLE HOURS        a preset's world over hours (fast)
 *   stove_test demos DIR                the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   stove_test wav STYLE SEC FILE [MIX] one preset from power-on (MIX: four levels, "80,80,80,80")
 *   stove_test stems STYLE MINUTES      each mix part's level alone */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "stove.h"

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
static const char *nn(int n)
{
    static char b[4][8];
    static int k;
    k = (k + 1) & 3;
    sprintf(b[k], "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1);
    return b[k];
}

/* ---- the ear: the chords as they come, every note against them */
static const char *const ROLE[] = {"MEL", "bass", "acc", "key"};
#define NCH 8
static struct {
    uint32_t ms;
    int root;
    uint16_t pcs, scale;
} chq[NCH];
static int chq_n, verbose;
static uint32_t n_notes, n_mel, bad_acc, bad_mel, n_chords, n_pieces, n_feeds, n_settles, n_kettles, n_events;
static void dbg_chord(uint32_t ms, int root, uint16_t pcs, uint16_t scale, int section)
{
    int i;
    if (chq_n == NCH) {
        for (i = 1; i < NCH; i++)
            chq[i - 1] = chq[i];
        chq_n--;
    }
    chq[chq_n].ms = ms;
    chq[chq_n].root = root;
    chq[chq_n].pcs = pcs;
    chq[chq_n].scale = scale;
    chq_n++;
    n_chords++;
    if (verbose) {
        printf("%9.2f   chord %s%s [", ms / 1000.0, EN_NOTE_NAME[root], (pcs >> ((root + 3) % 12) & 1) ? "m" : "");
        for (i = 0; i < 12; i++)
            if (pcs >> ((root + i) % 12) & 1)
                printf(" %s", EN_NOTE_NAME[(root + i) % 12]);
        printf(" ] %s\n", section == 1 ? "intro" : section == 2 ? "A" : section == 3 ? "B" : section == 4 ? "close" : "");
    }
}
static void dbg_note(uint32_t ms, int note, float vel, int role, int instr)
{
    int i, c = -1, pcl = note % 12;
    n_notes++;
    for (i = 0; i < chq_n; i++)
        if (chq[i].ms <= ms + 15u)
            c = i;
    if (c >= 0 && role != R_KEY) {
        if (role == R_MEL) {
            n_mel++;
            if (!((chq[c].pcs | chq[c].scale) >> pcl & 1))
                bad_mel++, printf("  ! tune note %s off the scale at %.2f s\n", nn(note), ms / 1000.0);
        } else if (!(chq[c].pcs >> pcl & 1))
            bad_acc++, printf("  ! %s %s off the chord at %.2f s\n", ROLE[role], nn(note), ms / 1000.0);
    }
    if (verbose)
        printf("%9.2f %s %-4s %-4s %.2f%s\n", ms / 1000.0, instr ? "g" : "p", ROLE[role], nn(note), (double)vel,
               (c >= 0 && !(chq[c].pcs >> pcl & 1)) ? "  (passing)" : "");
}
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    n_events++;
    if (kind == EV_PIECE)
        n_pieces++;
    if (kind == EV_FEED)
        n_feeds++;
    if (kind == EV_SETTLE)
        n_settles++;
    if (kind == EV_KETTLE)
        n_kettles++;
    if (verbose)
        printf("%9.2f ** %s\n", ms / 1000.0, what);
}
static void ear_reset(int v)
{
    verbose = v;
    chq_n = 0;
    n_notes = n_mel = bad_acc = bad_mel = n_chords = n_pieces = n_feeds = n_settles = n_kettles = n_events = 0;
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_event = dbg_event;
}

static int dump(int st, int minutes, int seed)
{
    int m;
    stats_t a = {0};
    ear_reset(1);
    en_init();
    style(st);
    en_play(1);
    if (seed)                                    /* (later in the evening: the player's choices differ) */
        en_ff(seed * 37);
    printf("== %s (%s)\n", en_style_name(st), en_style_place(st));
    for (m = 0; m < minutes; m++)
        run(60.0, &a);
    printf("== %u pieces, %u notes, %u chords, accompaniment off the chord %u, tune off the scale %u\n", n_pieces,
           n_notes, n_chords, bad_acc, bad_mel);
    return 0;
}

static int hours(int st, int h)
{
    int i;
    en_world_t w;
    ear_reset(0);
    en_init();
    style(st);
    en_play(1);
    for (i = 0; i < h * 4; i++) {
        stats_t a = {0};
        en_ff(15);
        run(0.2, &a);
        en_world_get(&w);
        printf("%3d:%02d storm %4u (arc %3u/%3u peak %4u, storms %u)  fuel %4u heat %4u feeds %u  kettles %u\n",
               w.minutes / 60, w.minutes % 60, w.storm, w.arc_at, w.arc_len, w.peak, w.storms, w.fuel, w.heat, w.feeds,
               w.kettles);
    }
    return 0;
}

static void file_name(int i, char *name)
{
    const char *s = en_style_name(i);
    int k = 0;
    for (; *s; s++)
        name[k++] = (*s == ' ' || *s == '/' || *s == '\'') ? '-' : *s;
    name[k] = 0;
}

/* settled: the evening going, a piece under way */
static void settle_in(void)
{
    stats_t a = {0};
    int k;
    run(10.0, &a);
    for (k = 0; k < 240 && (en_section == SEC_GAP || en_section == SEC_INTRO); k++)
        run(0.5, &a);
    run(1.0, &a);
}

static int demos(const char *dir)
{
    int i;
    char path[512], name[64];
    stats_t a = {0};
    ear_reset(0);
    for (i = 0; i < EN_NSTYLES; i++) {
        en_init();
        style(i);
        en_play(1);
        settle_in();
        file_name(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        memset(&a, 0, sizeof a);
        run(20.0, &a);
        wav_close();
        printf("%s: rms %.1f dB, peak %.1f dB\n", path, rms(&a), db(a.peak));
    }
    en_init();
    style(0);
    en_play(1);
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    wav_open(path);
    memset(&a, 0, sizeof a);
    run(180.0, &a);
    wav_close();
    printf("%s: rms %.1f dB, peak %.1f dB\n", path, rms(&a), db(a.peak));
    return 0;
}

static void set_mix(const char *mix)
{
    int v[4] = {EN_MIX0, EN_MIX0, EN_MIX0, EN_MIX0}, k;
    if (mix)
        sscanf(mix, "%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3]);
    for (k = 0; k < 4; k++)
        en_set(P_MFIRE + k, v[k]);
}
static int one_wav(int st, double sec, const char *path, const char *mix)
{
    stats_t a = {0};
    ear_reset(0);
    en_init();
    style(st);
    set_mix(mix);
    en_play(1);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s: rms %.1f dB, peak %.1f dB\n", path, rms(&a), db(a.peak));
    return 0;
}

static double rms_of(int st, int mask, double warm, double sec)   /* the mix: bit k on (its default level) */
{
    stats_t a = {0};
    int k;
    ear_reset(0);
    en_init();
    style(st);
    for (k = 0; k < 4; k++)
        en_set(P_MFIRE + k, (mask >> k & 1) ? en_param_info(P_MFIRE + k)->def : 0);
    en_play(1);
    run(warm, &a);
    memset(&a, 0, sizeof a);
    run(sec, &a);
    return rms(&a);
}
static int stems(int st, int minutes)
{
    printf("%-16s all %.1f, fire %.1f, music %.1f, storm %.1f, room %.1f dB\n", en_style_name(st),
           rms_of(st, 15, 10.0, 60.0 * minutes), rms_of(st, 1, 10.0, 60.0 * minutes), rms_of(st, 2, 10.0, 60.0 * minutes),
           rms_of(st, 4, 10.0, 60.0 * minutes), rms_of(st, 8, 10.0, 60.0 * minutes));
    return 0;
}

int main(int argc, char **argv)
{
    int i;
    if (argc >= 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), argc > 3 ? atoi(argv[3]) : 5, argc > 4 ? atoi(argv[4]) : 0);
    if (argc >= 4 && !strcmp(argv[1], "hours"))
        return hours(atoi(argv[2]), atoi(argv[3]));
    if (argc >= 3 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc >= 5 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0);
    if (argc >= 4 && !strcmp(argv[1], "stems"))
        return stems(atoi(argv[2]), atoi(argv[3]));
    en_init();
    /* the tunes */
    for (i = 0; i < en_ntunes(); i++) {
        char why[96];
        int bad = en_tune_check(i, why);
        CHECK(!bad, "tune %s: %s", en_tune_name(i), why);
    }
    printf("%d tunes checked\n", en_ntunes());
    /* the presets: names, fresh worlds */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w;
        int k;
        CHECK(strlen(en_style_name(i)) <= 16, "%s: name too long", en_style_name(i));
        for (k = 0; k < i; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "%s: named twice", en_style_name(i));
        en_world_fresh(i, &w);
        CHECK(en_world_valid(&w, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w, (i + 1) % EN_NSTYLES), "%s: world valid for another preset", en_style_name(i));
    }
    /* a day of each world: storms come and go, the fire is fed, the kettle's turn comes */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        int hr;
        uint16_t lo = 1000, hi = 0;
        ear_reset(0);
        en_init();
        style(i);
        en_play(1);
        {
            stats_t a = {0};
            run(0.5, &a);
        }
        en_world_get(&w0);
        for (hr = 0; hr < 24 * 4; hr++) {
            stats_t a = {0};
            en_ff(15);
            run(0.1, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid after %d min", en_style_name(i), hr * 15);
            if (w.storm < lo)
                lo = w.storm;
            if (w.storm > hi)
                hi = w.storm;
        }
        printf("  %-16s a day: storm %u..%u, %u new storms, %u feeds\n", en_style_name(i), lo, hi,
               w.storms - w0.storms, w.feeds - w0.feeds);
        CHECK(w.storms > w0.storms, "%s: no new storm in a day", en_style_name(i));
        CHECK(w.feeds >= w0.feeds + 8, "%s: the fire fed only %u times in a day", en_style_name(i), w.feeds - w0.feeds);
        CHECK(hi > lo + 150, "%s: the storm never changes", en_style_name(i));
    }
    /* every preset: sound within seconds; 20 minutes of it: the music in its chords, pieces that end and begin,
     * events, peaks bounded, nothing NaN; levels near each other */
    {
        double lv[EN_NSTYLES], lmin = 0.0, lmax = -200.0;
        for (i = 0; i < EN_NSTYLES; i++) {
            stats_t a = {0}, b = {0};
            ear_reset(0);
            en_init();
            style(i);
            en_play(1);
            run(30.0, &a);
            run(1200.0, &b);
            lv[i] = rms(&b);
            printf("%-16s first 30 s rms %5.1f dB; 20 min rms %5.1f peak %5.1f dB, %u pieces, %u notes (%u tune), "
                   "%u feeds, %u settles, %u kettles, voices %u\n",
                   en_style_name(i), rms(&a), rms(&b), db(b.peak), n_pieces, n_notes, n_mel, n_feeds, n_settles,
                   n_kettles, b.maxv);
            CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
            CHECK(rms(&a) > -45.0, "%s: too quiet at first", en_style_name(i));
            CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
            CHECK(n_pieces >= 4, "%s: %u pieces in 20 minutes", en_style_name(i), n_pieces);
            CHECK(bad_acc == 0, "%s: accompaniment off the chord (%u)", en_style_name(i), bad_acc);
            CHECK(bad_mel == 0, "%s: tune off the scale (%u)", en_style_name(i), bad_mel);
            lmin = lv[i] < lmin ? lv[i] : lmin;
            lmax = lv[i] > lmax ? lv[i] : lmax;
        }
        printf("levels: %.1f .. %.1f dB (spread %.1f)\n", lmin, lmax, lmax - lmin);
        CHECK(lmax - lmin <= 4.0, "the presets' levels spread %.1f dB", lmax - lmin);
        CHECK(lmax < -14.0 && lmin > -36.0, "levels out of range");
    }
    /* events: each sounds; everything up stays bounded; everything down still plays */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        stats_t a = {0};
        int k;
        ear_reset(0);
        en_init();
        style(i);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_play(1);
        run(5.0, &a);
        en_event(EV_FEED);
        en_event(EV_KETTLE);
        en_event(EV_GUST);
        run(40.0, &a);
        en_event(EV_SETTLE);
        run(200.0, &a);
        printf("%-16s everything up, every event: peak %.1f dB, voices %u, events %u\n", en_style_name(i), db(a.peak),
               a.maxv, n_events);
        CHECK(n_feeds >= 1 && n_kettles >= 1 && n_settles >= 1, "%s: an event missing", en_style_name(i));
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s everything up: peak %.1f", en_style_name(i), db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(180.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -60.0, "%s everything down still plays: %.1f", en_style_name(i), db(a.peak));
    }
    /* every tune on both instruments in a few keys: the ear on every note */
    {
        int t, ins;
        uint32_t ba = 0, bm = 0;
        for (t = 0; t < en_ntunes(); t++)
            for (ins = 0; ins < 2; ins++) {
                stats_t a = {0};
                ear_reset(0);
                en_init();
                style(0);
                en_force_tune(t, ins, (t * 5 + ins * 7) % 12);
                en_set(P_PAUSE, 0);
                en_play(1);
                run(150.0, &a);
                ba += bad_acc;
                bm += bad_mel;
                CHECK(n_pieces >= 1 && n_mel > 20, "%s on %s: %u pieces, %u tune notes", en_tune_name(t),
                      ins ? "guitar" : "piano", n_pieces, n_mel);
                CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s: peak", en_tune_name(t));
            }
        en_force_tune(-1, -1, -1);
        printf("every tune on both: %u accompaniment notes off the chord, %u tune notes off the scale\n", ba, bm);
        CHECK(ba == 0 && bm == 0, "notes off");
    }
    /* resting: silence; playing again: sound */
    {
        stats_t a = {0}, b = {0};
        ear_reset(0);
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
    /* a key: the instrument next door while held, let go after */
    {
        stats_t a = {0};
        uint32_t n0;
        ear_reset(0);
        en_init();
        style(5);
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        n0 = en_notes_played;
        en_note(65, 100);
        run(3.0, &a);
        CHECK(en_notes_played == n0 + 1 && en_voices >= 1, "a key: no note");
        CHECK(db(a.peak) > -45.0, "a key: peak %.1f dB", db(a.peak));
        en_note(65, 0);
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key lifted: still %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double all = rms_of(i, 15, 20.0, 120.0), none = rms_of(i, 0, 20.0, 60.0), fi = rms_of(i, 1, 20.0, 120.0);
        double mu = rms_of(i, 2, 20.0, 120.0), sto = rms_of(i, 4, 20.0, 120.0), ro = rms_of(i, 8, 20.0, 120.0);
        printf("%-16s mix rms: all %.1f, fire %.1f, music %.1f, storm %.1f, room %.1f, none %.1f dB\n", en_style_name(i),
               all, fi, mu, sto, ro, none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(fi > -55.0 && mu > -50.0 && sto > -60.0 && ro > -80.0, "%s: a part alone silent", en_style_name(i));
    }
    /* all off while it plays (a key held too): silence within seconds */
    {
        stats_t a = {0};
        int k;
        ear_reset(0);
        en_init();
        style(0);
        en_play(1);
        en_note(62, 100);
        run(40.0, &a);
        for (k = 0; k < 4; k++)
            en_set(P_MFIRE + k, 0);
        run(10.0, &a);
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        en_note(62, 0);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    /* the cost: ns a frame, each preset as it is, then dense (fire, storm, kettle up; a feed and a gust) */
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
                    en_set(P_FIRE, 100);
                    en_set(P_STORM, 100);
                    en_set(P_PAUSE, 0);
                    en_set(P_TEMPO, 100);
                }
                en_play(1);
                for (b = 0; b < 3000; b++)
                    en_render(buf, 256, 4096);
                if (pass) {
                    en_event(EV_FEED);
                    en_event(EV_GUST);
                    en_event(EV_KETTLE);
                }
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
    printf(fails ? "stove_test: %d FAILED\n" : "stove_test: all passed\n", fails);
    return fails != 0;
}

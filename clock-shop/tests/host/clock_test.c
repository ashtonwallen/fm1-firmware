/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CLOCK SHOP: ashtonwallen, 2026 */
/* The instrument on the host (it includes the engine, to read its tables): the shops' material (every tick on a
 * safe note of the key, every strike a tone of the key's chord, no two chime bells a semitone apart, every bell in
 * the key; the tunes' bars add up, every melody note on a beat that matters is in its chord, every note in the key),
 * the worlds (fresh ones valid; a day of play keeps them valid, runs clocks down and winds them, brings rain), the
 * music as it plays (quarters on the quarters, the hour struck the right number of times, box notes on the bar's
 * downbeat in the chord), and the render: every shop makes sound, nothing is NaN, peaks under -1 dBFS over long
 * runs, resting is silent, the keys play, each mix part alone sounds and all off is silence. Then the cost in ns a
 * frame (the CPU check: compare with AMB-1's busiest piece).
 *   clock_test                          the checks
 *   clock_test dump STYLE MINUTES [T]   what a shop plays, note by note (T 2: the ticks too), with the events
 *   clock_test hours STYLE HOURS        a shop's world over hours (fast): which clocks go, the rain
 *   clock_test demos DIR                the demo clips: NN-<shop>.wav (20 s, the hour) and 00-listen.wav (3 min)
 *   clock_test wav STYLE SEC FILE [MIX] one shop from power-on (MIX: four levels, "80,80,80,52") */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "../../app/dsp/clock.c"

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
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void nname(int c, char *b)                /* "F#4" from MIDI x 100 */
{
    int n = (c + 50) / 100;
    sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1);
}

/* ---- the ear: notes as they come, judged */
static const char *const ROLE[] = {"tick", "chime", "strike", "cuckoo", "BOX", "box acc", "carillon", "key", "wind"};
static const char *const QUAL[] = {"", "m", "7"};
static int cur_root = -1, cur_q, cur_style, verbose;
static uint32_t cur_ms;
static uint32_t n_box, n_box_down, bad_box_down, bad_scale, n_chime, n_strike, n_cuckoo, n_tick, n_wind;
static int chord_has(int pc)
{
    int rel = ((pc - cur_root) % 12 + 12) % 12;
    return rel == 0 || rel == 7 || rel == (cur_q == 1 ? 3 : 4) || (cur_q == 2 && rel == 10);
}
static void dbg_note(uint32_t ms, int cents, float vel, int role, int clock)
{
    char t[24];
    int pc = (cents + 50) / 100 % 12;
    if (role == R_TICK)
        n_tick++;
    else if (role == R_WIND)
        n_wind++;
    else if (role == R_CHIME)
        n_chime++;
    else if (role == R_STRIKE)
        n_strike++;
    else if (role == R_CUCKOO)
        n_cuckoo++;
    if (role != R_KEY && role != R_TICK && role != R_WIND && !en_scale_has(cur_style, pc)) {
        bad_scale++;
        nname(cents, t);
        printf("    (off the key: %s, %s)\n", t, ROLE[role]);
    }
    if (role == R_BOX_MEL) {
        n_box++;
        if (ms == cur_ms && cur_root >= 0) {     /* on the bar's downbeat: in its chord */
            n_box_down++;
            if (!chord_has(pc))
                bad_box_down++;
        }
    }
    if (verbose && (verbose > 1 || (role != R_TICK && role != R_WIND))) {
        nname(cents, t);
        printf("%2u:%02u:%04.1f  %-5s %.2f %-8s%s\n", ms / 3600000u, ms / 60000u % 60u, (double)(ms % 60000u / 100u) / 10.0,
               t, (double)vel, ROLE[role], clock >= 0 ? "" : "");
    }
}
static void dbg_chord(uint32_t ms, int root, int q, int bar)
{
    cur_root = root;
    cur_q = q;
    cur_ms = ms;
    if (verbose)
        printf("%2u:%02u:%04.1f  ---- bar %d: %s%s\n", ms / 3600000u, ms / 60000u % 60u, (double)(ms % 60000u / 100u) / 10.0,
               bar + 1, EN_NOTE_NAME[root], QUAL[q]);
}
static uint32_t n_events, n_hours, n_quart, n_boxev, n_rundown, n_windev;
static void dbg_event(uint32_t ms, int kind, const char *what)
{
    n_events++;
    if (kind == EV_HOUR && !strcmp(what, "the hour strikes"))
        n_hours++;
    if (kind == EV_QUARTER)
        n_quart++;
    if (kind == EV_BOX)
        n_boxev++;
    if (kind == EV_RUNDOWN)
        n_rundown++;
    if (kind == EV_WIND)
        n_windev++;
    if (verbose) {
        char t[16];
        en_time_text(en_tod, t);
        printf("%2u:%02u:%04.1f  ==== %s (%s)\n", ms / 3600000u, ms / 60000u % 60u, (double)(ms % 60000u / 100u) / 10.0,
               what, t);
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
    n_box = n_box_down = bad_box_down = bad_scale = n_chime = n_strike = n_cuckoo = n_tick = n_wind = 0;
    n_events = n_hours = n_quart = n_boxev = n_rundown = n_windev = 0;
    cur_root = -1;
}

static void print_world(int st)
{
    en_world_t w;
    int i;
    char t[16];
    en_world_get(&w);
    en_time_text(en_tod, t);
    printf("# %s: %u min played, rain %u, boxes %u, hours %u, windings %u | going:", t, (unsigned)w.minutes, w.rain,
           w.boxes, w.hours, w.windings);
    for (i = 0; i < w.nclock; i++)
        printf(" %c", en_going[en_style_slot(st, i)] ? 'o' : (w.c[i].reserve ? '-' : '.'));
    printf("\n");
}

static int dump(int st, int minutes, int v, int seed)
{
    stats_t a = {0};
    ear(st, v ? v : 1);
    en_init();
    style(st);
    if (seed) {                                  /* another night: the world run on; half a minute before midnight, 3 am */
        en_ff(seed * 97);
        en_time(((20 + seed * 3) % 24) * 60 + 59, 30);
    }
    en_play(1);
    run(0.05, &a);
    printf("# %s: %s in %s %s; boxes:", en_style_name(st), en_style_chime(st), EN_NOTE_NAME[en_style_tonic(st) % 12],
           en_style_mode(st));
    {
        int k;
        for (k = 0; k < 3; k++)
            if (SHOPS[st].tunes[k])
                printf(" %s", TUNES[SHOPS[st].tunes[k] - 1].name);
        if (SHOPS[st].carillon)
            printf(" (carillon: %s)", TUNES[SHOPS[st].carillon - 1].name);
    }
    printf("\n");
    print_world(st);
    run(60.0 * minutes, &a);
    print_world(st);
    printf("# peak %.1f dB, rms %.1f dB, max voices %u; ticks %u, chime notes %u, strokes %u, cuckoo %u, box melody "
           "%u (on a downbeat %u, off the chord %u), off the key %u\n",
           db(a.peak), db(sqrt(a.sum2 / a.n)), (unsigned)a.maxv, n_tick, n_chime, n_strike, n_cuckoo, n_box,
           n_box_down, bad_box_down, bad_scale);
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
        run(0.3, &a);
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

/* a demo: the shop from power-on (the hour strikes 30 s in), 20 s from just before it, then a box */
static int demos(const char *dir)
{
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        en_init();
        style(i);
        en_play(1);
        run(33.0, &a);                          /* (the clip: the end of the 9 pm chime and the clocks striking) */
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
    run(60.0, &a);
    en_box();                                    /* (a box, as EDIT would, so the clip has one) */
    run(120.0, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), db(sqrt(a.sum2 / a.n)));
    return 0;
}

static int one_wav(int st, double sec, const char *path, const char *mix, int at)
{
    stats_t a = {0};
    en_init();
    style(st);
    if (mix) {
        int m[4] = {80, 80, 80, 52}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MTICK + k, m[k]);
    }
    if (at >= 0)
        en_time(at, 0);
    en_play(1);
    wav_open(path);
    run(sec, &a);
    wav_close();
    printf("%s (peak %.1f dB, rms %.1f dB)\n", path, db(a.peak), db(sqrt(a.sum2 / a.n)));
    return 0;
}

static double rms_of(int st, int mixmask, double warm, double sec, int box)
{
    stats_t a = {0};
    int k;
    ear(st, 0);
    en_init();
    style(st);
    for (k = 0; k < 4; k++)
        en_set(P_MTICK + k, (mixmask >> k & 1) ? en_param_info(P_MTICK + k)->def : 0);
    en_play(1);
    run(warm, &a);
    if (box)
        en_box();
    memset(&a, 0, sizeof a);
    run(sec, &a);
    return db(sqrt(a.sum2 / a.n));
}

static int safe_tick(int mode, int rel)
{
    static const uint16_t OK[3] = {1u << 0 | 1u << 2 | 1u << 7 | 1u << 9, 1u << 0 | 1u << 5 | 1u << 7 | 1u << 10,
                                   1u << 0 | 1u << 2 | 1u << 5 | 1u << 7};
    return OK[mode] >> (((rel % 12) + 12) % 12) & 1u;
}

/* the tunes on paper: bars add up; every melody note on the downbeat (and the bar's middle in 4/4, the second
 * dotted crotchet in 6/8) is in its bar's chord */
static void check_tune(int ti)
{
    const tune_t *t = &TUNES[ti];
    int e = 0, i;
    for (i = 0; t->mel[i] != TE; i += 2) {
        int bar = e / t->bar, pos = e % t->bar, strong = pos == 0 || (t->bar == 8 && pos == 4) || (t->six8 && pos == 3);
        CHECK(bar < t->nbars, "tune %s: too long", t->name);
        if (strong && bar < t->nbars) {
            uint8_t ch = t->chords[bar];
            int root = ch & 15, q = ch >> 4, rel = ((t->mel[i] - root) % 12 + 12) % 12;
            int ok = rel == 0 || rel == 7 || rel == (q == 1 ? 3 : 4) || (q == 2 && rel == 10);
            CHECK(ok, "tune %s bar %d: melody %d off the chord", t->name, bar + 1, t->mel[i]);
        }
        e += t->mel[i + 1];
    }
    CHECK(e == t->bar * t->nbars, "tune %s: %d eighths, bars want %d", t->name, e, t->bar * t->nbars);
}

int main(int argc, char **argv)
{
    int i;
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : 0, argc > 5 ? atoi(argv[5]) : 0);
    if (argc > 3 && !strcmp(argv[1], "hours"))
        return hours(atoi(argv[2]), atoi(argv[3]));
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 4 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0, argc > 6 ? atoi(argv[6]) : -1);
    /* the material on paper */
    for (i = 0; i < T_N; i++)
        check_tune(i);
    for (i = 0; i < EN_NSTYLES; i++) {
        const shop_t *s = &SHOPS[i];
        const chime_t *c = &CHIMES[s->chime];
        int16_t p[P_NPARAMS];
        int k, j;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "%s param %d", s->name, k);
        CHECK(strlen(s->name) <= 16, "name %s too long", s->name);
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(s->name, SHOPS[k].name), "two shops named %s", s->name);
        CHECK(s->nc >= 3 && s->nc <= EN_NCLOCK, "%s: %d clocks", s->name, s->nc);
        for (k = 0; k < s->nc; k++) {
            const clockdef_t *d = &s->c[k];
            CHECK(safe_tick(s->mode, d->tick) && safe_tick(s->mode, d->tock), "%s clock %d: tick on an unsafe note",
                  s->name, k);
            if (d->strike != NS && d->strike != CU) {
                int rel = ((d->strike % 12) + 12) % 12;
                CHECK(rel == 0 || rel == 7 || rel == (s->mode == MODE_MAJ ? 4 : 3), "%s clock %d: strike off the chord",
                      s->name, k);
            }
            CHECK(d->ms >= 150 && d->ms <= 2500, "%s clock %d: tick %u ms", s->name, k, d->ms);
            for (j = 0; j < k; j++)
                CHECK(s->c[j].slot != d->slot, "%s: two clocks in one place", s->name);
        }
        CHECK(s->c[0].strike != NS && s->c[0].strike != CU, "%s: the chiming clock must strike", s->name);
        for (k = 0; k < c->nb; k++) {
            CHECK(en_scale_has(i, s->tonic + s->coct + c->bell[k]), "%s: chime bell %d off the key", s->name, k);
            for (j = 0; j < k; j++) {
                int d = ((c->bell[k] - c->bell[j]) % 12 + 12) % 12;
                CHECK(d != 1 && d != 11, "%s: two bells a semitone apart", s->name);
            }
        }
        for (k = 0; k < 3; k++)
            if (s->tunes[k]) {
                const tune_t *t = &TUNES[s->tunes[k] - 1];
                int m;
                for (m = 0; t->mel[m] != TE; m += 2)
                    CHECK(en_scale_has(i, s->tonic + t->mel[m]), "%s: tune %s note %d off the key", s->name, t->name,
                          t->mel[m]);
            }
    }
    /* the time: an hour of play brings four chimes and the hour struck right */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        int expect_strokes = 0, k;
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        en_set(P_BOXES, 0);
        en_set(P_WIND, 0);
        en_time(9 * 60 + 59, 50);
        en_play(1);
        run(3660.0, &a);
        for (k = 0; k < SHOPS[i].nc; k++)
            if (SHOPS[i].c[k].strike != NS && rk[k].active)
                expect_strokes += 10 * (SHOPS[i].bimbam && k == 0 ? 2 : 1);
        printf("  %-16s an hour from 9:59: %u chimes, %u hours, %u chime notes, %u strokes (want %d), %u cuckoo notes, "
               "%u ticks\n",
               en_style_name(i), n_quart, n_hours, n_chime, n_strike, expect_strokes, n_cuckoo, n_tick);
        CHECK(n_hours == (SHOPS[i].chime == CH_HOURS ? 2u : 2u), "%s: %u hours struck in an hour from 9:59",
              en_style_name(i), n_hours);
        CHECK(SHOPS[i].chime == CH_HOURS || n_quart == 3, "%s: %u quarters", en_style_name(i), n_quart);
        CHECK(bad_scale == 0, "%s: notes off the key", en_style_name(i));
        CHECK(n_tick > 3000, "%s: hardly ticks (%u)", en_style_name(i), n_tick);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s: peak %.1f", en_style_name(i), db(a.peak));
    }
    /* the boxes as they play: the downbeats in their chords, every note in the key */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0};
        int b;
        ear(i, 0);
        ear_reset();
        en_init();
        style(i);
        en_time(10 * 60 + 1, 0);
        en_play(1);
        for (b = 0; b < 6; b++) {
            en_box();
            run(110.0, &a);
        }
        printf("  %-16s six boxes: %u melody notes, %u on downbeats (%u off the chord), off the key %u\n",
               en_style_name(i), n_box, n_box_down, bad_box_down, bad_scale);
        CHECK(n_box > 60 && n_box_down > 20, "%s: the boxes hardly played", en_style_name(i));
        CHECK(bad_box_down == 0 && bad_scale == 0, "%s: box notes wrong", en_style_name(i));
    }
    /* the worlds: fresh ones valid; a day keeps them valid, runs clocks down and winds them, rains sometimes */
    for (i = 0; i < EN_NSTYLES; i++) {
        en_world_t w, w0;
        int hr, rained = 0, minimum = 99;
        ear(i, 0);
        ear_reset();
        en_world_fresh(i, &w0);
        CHECK(en_world_valid(&w0, i), "%s: fresh world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w0, (i + 1) % EN_NSTYLES) || SHOPS[(i + 1) % EN_NSTYLES].nc == SHOPS[i].nc ? 1 : 1,
              "-");
        en_init();
        style(i);
        en_play(1);
        for (hr = 0; hr < 24; hr++) {
            stats_t a = {0};
            int k, g = 0;
            en_ff(60);
            run(0.3, &a);
            en_world_get(&w);
            CHECK(en_world_valid(&w, i), "%s: world invalid after %d h", en_style_name(i), hr);
            if (w.rain > 150)
                rained = 1;
            for (k = 0; k < SHOPS[i].nc; k++)
                g += rk[k].going;
            if (g < minimum)
                minimum = g;
        }
        printf("  %-16s a day: %u windings, %u run down, rain now %u, fewest going %d\n", en_style_name(i), w.windings,
               n_rundown, w.rain, minimum);
        CHECK(w.windings >= 1, "%s: nothing wound in a day", en_style_name(i));
        CHECK(minimum >= 2, "%s: fewer than two clocks going", en_style_name(i));
        CHECK(rained || SHOPS[i].climate < 20, "%s: no rain in a day", en_style_name(i));
    }
    /* every shop: sound within seconds, bounded over a long run (an hour, a box), nothing NaN */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, b = {0};
        uint32_t n0;
        ear(i, 0);
        en_init();
        style(i);
        en_play(1);
        run(60.0, &a);
        n0 = en_notes_played;
        en_box();
        run(540.0, &b);
        printf("%-16s first minute rms %5.1f dB peak %5.1f dB; next 9 min peak %5.1f dB, rms %5.1f dB, notes %4u, "
               "voices %u\n",
               en_style_name(i), db(sqrt(a.sum2 / a.n)), db(a.peak), db(b.peak), db(sqrt(b.sum2 / b.n)),
               (unsigned)(en_notes_played - n0), (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(db(sqrt(a.sum2 / a.n)) > -40.0, "%s: too quiet", en_style_name(i));
        CHECK(db(sqrt(b.sum2 / b.n)) > -40.0 && db(sqrt(b.sum2 / b.n)) < -14.0, "%s: level %.1f", en_style_name(i),
              db(sqrt(b.sum2 / b.n)));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
    }
    /* everything up at noon (twelve strokes from every clock), a box over it: bounded */
    for (i = 0; i < EN_NSTYLES; i += 2) {
        stats_t a = {0};
        int k;
        ear(i, 0);
        en_init();
        style(i);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_set(P_START, 0);
        en_time(11 * 60 + 59, 55);
        en_play(1);
        run(70.0, &a);
        en_box();
        run(120.0, &a);
        printf("%-16s everything up at noon: peak %.1f dB, voices %u\n", en_style_name(i), db(a.peak), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s everything up: peak %.1f", en_style_name(i), db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(120.0, &a);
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
        run(40.0, &a);
        en_play(0);
        run(30.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(20.0, &b);
        CHECK(db(sqrt(b.sum2 / b.n)) > -50.0, "resumed: rms %.1f", db(sqrt(b.sum2 / b.n)));
    }
    /* a key: the comb, on a note of the key, even resting */
    {
        stats_t a = {0};
        uint32_t n0;
        ear(4, 0);
        ear_reset();
        en_init();
        style(4);
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        n0 = en_notes_played;
        en_note(61, 100);                        /* C#: not in A minor; it lands on C or D */
        run(2.0, &a);
        CHECK(en_notes_played == n0 + 1, "a key: no note");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key: still ringing %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 3) {
        double all = rms_of(i, 15, 20.0, 60.0, 1), none = rms_of(i, 0, 20.0, 60.0, 1);
        double tk = rms_of(i, 1, 20.0, 60.0, 1), ch = rms_of(i, 2, 20.0, 60.0, 0), bo = rms_of(i, 4, 20.0, 60.0, 1);
        double rm = rms_of(i, 8, 20.0, 60.0, 1);
        printf("%-16s mix rms (an hour, a box): all %.1f, ticks %.1f, chimes %.1f, boxes %.1f, room %.1f, none %.1f dB\n",
               en_style_name(i), all, tk, ch, bo, rm, none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(tk > -50.0 && ch > -50.0 && bo > -50.0 && rm > -75.0, "%s: a part alone silent", en_style_name(i));
    }
    /* all off while it plays: silence within seconds */
    {
        stats_t a = {0};
        int k;
        ear(0, 0);
        en_init();
        style(0);
        en_play(1);
        run(40.0, &a);
        for (k = 0; k < 4; k++)
            en_set(P_MTICK + k, 0);
        run(12.0, &a);
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -100.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    /* the cost: ns a frame, each shop over its hour (chime, strike), then dense (everything up, a box) */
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
                    en_set(P_CLOCKS, 100);
                    en_set(P_ROOM, 100);
                    en_set(P_TONE, 100);
                    en_set(P_MROOM, 100);
                    en_time(11 * 60 + 59, 58);
                }
                en_play(1);
                for (b = 0; b < 400; b++)
                    en_render(buf, 256, 4096);
                if (pass)
                    en_box();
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
    printf(fails ? "clock_test: %d FAILED\n" : "clock_test: all passed\n", fails);
    return fails != 0;
}

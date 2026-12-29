/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WHEAT FIELD: ashtonwallen, 2026 */
/* The instrument on the host: the presets' chords (no minor second or ninth in one, small steps from each to the
 * next, every line ending on a chord tone), the music over whole days (every tone in its chord, no rubs between what
 * rings and what comes, the chords and the keys moving on, the sweep heard where the front is), the worlds, and the
 * render: every preset sounds, nothing is NaN, peaks under -1 dBFS, the presets' loudness within about 4 dB, resting
 * is silent, the keys play, each mix part alone sounds and all off is silence.
 *   field_test                          the checks
 *   field_test dump STYLE MINUTES [HOUR] [SEED]   what a preset plays, gust by gust (from HOUR of its day)
 *   field_test parts STYLE MINUTES [HOUR]   each mix part's level, minute by minute
 *   field_test demos DIR                the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   field_test wav STYLE SEC FILE [MIX] [HOUR]   one preset from power-on (MIX: four levels, "80,80,64,64")
 *   field_test bench                    the busiest moments' cost, quickest of six 10 s stretches (thread CPU) */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include "field.h"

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
    double peak, sum2, sl, sr;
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

/* what sounds together must never rub: a minor second or a minor ninth between two at once */
static uint32_t rubs_bad, rub_checks;
static int verbose;
static void check_rub(void)
{
    int a, b;
    rub_checks++;
    for (a = 0; a < EN_NV; a++)
        for (b = 0; b < EN_NV; b++)
            if (en_v_amp[a] > 0.18f && en_v_amp[b] > 0.18f && en_v_note[a] > en_v_note[b] &&
                (en_v_note[a] - en_v_note[b]) % 12 == 1) {
                rubs_bad++;
                if (verbose)
                    printf("RUB %d %d\n", en_v_note[a], en_v_note[b]);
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
            if (j & 1)
                s->sr += v * v;
            else
                s->sl += v * v;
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

/* ---- the ear */
static uint32_t cur_pcs, prev_pcs, n_chord, n_line, off, n_changes, n_gusts, n_thunder, n_birds, steps_seen, off_side;
static uint32_t keys_seen;
static int cur_bass;
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void dbg_note(uint32_t ms, int note, float vel, int role, float x)
{
    char t[16];
    (void)ms;
    nname(note, t);
    if (role == R_CHORD) {
        n_chord++;
        if (!(cur_pcs >> (note % 12) & 1u))
            off++;
    } else if (role == R_LINE) {
        n_line++;
    }
    if (role != R_KEY) {                         /* (a front is just passing where it sounds) */
        int k, near = 0;
        for (k = 0; k < EN_NG; k++) {
            float u = en_front[k].t - (en_front[k].dir * x + 1.0f) * 0.5f * en_front[k].cross;
            near |= en_front[k].size > 0.0f && u > -0.3f && u < 0.5f;
        }
        off_side += !near;
    }
    if (verbose)
        printf(role == R_LINE ? "  [%s %+.1f %.3f]" : "  %s %+.1f %.3f", t, (double)x, (double)vel);
}
static void dbg_chord(uint32_t ms, int root, int q, int bass, uint32_t pcs, int step)
{
    char t[16];
    (void)ms;
    prev_pcs = cur_pcs;
    cur_pcs = pcs;
    cur_bass = bass;
    n_changes++;
    steps_seen |= 1u << (step >> 1);
    keys_seen |= 1u << (((bass % 12) + 12) % 12);
    nname(bass, t);
    if (verbose)
        printf("\n%d.%d ---- %s%s over %s", (step >> 3) + 1, (step >> 1 & 3) + 1, EN_NOTE_NAME[root], en_chord_kind(q, 0), t);
}
static void dbg_event(uint32_t ms, int kind, const char *what, float v)
{
    en_world_t w;
    if (kind == EV_GUST)
        n_gusts++;
    if (kind == EV_THUNDER)
        n_thunder++;
    if (kind == EV_BIRD)
        n_birds++;
    if (!verbose)
        return;
    en_world_get(&w);
    printf("\n%3u:%04.1f %02u:%02u w%.2f %s %.2f:", ms / 60000u, (double)(ms % 60000u / 100u) / 10.0, w.clock / 3600u,
           w.clock / 60u % 60u, (double)en_wind, what, (double)v);
}
static void ear(int v)
{
    verbose = v;
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_event = dbg_event;
    n_chord = n_line = off = n_changes = n_gusts = n_thunder = n_birds = steps_seen = keys_seen = off_side = 0;
    rubs_bad = rub_checks = 0;
}
static void seed(int st, int s)                  /* another run of a preset's world */
{
    static en_world_t w;
    stats_t a = {0};
    if (!s)
        return;
    en_world_fresh(st, &w);
    w.rng = en_hash(w.rng, (uint32_t)s);
    en_world_put(&w);
    run(0.5 * s, &a);                            /* (the engine's own dice moved on too) */
}

static int dump(int st, int minutes, int hour, int s)
{
    stats_t a = {0};
    int m;
    ear(1);
    en_init();
    style(st);
    seed(st, s);
    if (hour >= 0)
        en_hour(hour);
    en_play(1);
    printf("# %s: %s on %s", en_style_name(st), en_style_scale(st), EN_NOTE_NAME[en_style_tonic(st) % 12]);
    for (m = 0; m < minutes; m++)
        run(60.0, &a);
    printf("\n# peak %.1f dB, rms %.1f dB, max voices %u; %u gusts, %u chord notes (%u off), %u line notes, rubs %u\n",
           db(a.peak), rms(&a), (unsigned)a.maxv, n_gusts, n_chord, off, n_line, rubs_bad);
    return 0;
}

#define NPART 4
static void solo(int part)
{
    int k;
    for (k = 0; k < NPART; k++)
        en_set(P_MFIELD + k, part < 0 || k == part ? en_param_info(P_MFIELD + k)->def : 0);
}
static double part_rms(int st, int part, int hour, double warm, double sec)
{
    stats_t a = {0};
    en_init();
    style(st);
    solo(part);
    en_hour(hour);
    en_play(1);
    run(warm, &a);
    memset(&a, 0, sizeof a);
    run(sec, &a);
    return rms(&a);
}
static int parts(int st, int minutes, int hour)
{
    int p, m;
    static const char *const NAME[NPART] = {"field", "ground", "wind", "night"};
    for (p = -1; p < NPART; p++) {
        stats_t a = {0};
        en_init();
        style(st);
        solo(p);
        if (hour >= 0)
            en_hour(hour);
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
static int one_wav(int st, double sec, const char *path, const char *mix, int hour)
{
    stats_t a = {0};
    en_init();
    style(st);
    if (mix) {
        int m[4] = {80, 80, 64, 64}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MFIELD + k, m[k]);
    }
    if (hour >= 0)
        en_hour(hour);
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
/* the busiest moments: each preset at full wind, gusts as close as they come, at night, thunder rolling */
static int bench(void)
{
    static int32_t buf[512];
    double worst = 0.0;
    int i, wi = 0;
    for (i = 0; i < EN_NSTYLES; i++) {
        double best = 1e9;
        int r, b, mv = 0;
        en_init();
        style(i);
        en_set(P_WIND, 100);
        en_set(P_GUSTS, 100);
        en_set(P_STORMS, 100);
        en_hold(1);
        en_hour(22);
        en_play(1);
        for (b = 0; b < 44100 * 60 / 256; b++)
            en_render(buf, 256, 4096);
        for (r = 0; r < 6; r++) {
            double t0, t;
            en_event(EV_GUST);
            en_event(EV_THUNDER);
            t0 = cpu_now();
            for (b = 0; b < 44100 * 10 / 256; b++) {
                en_render(buf, 256, 4096);
                mv = en_voices > mv ? en_voices : mv;
            }
            t = (cpu_now() - t0) * 1e9 / (44100.0 * 10.0);
            if (t < best)
                best = t;
        }
        printf("  %-16s %.1f ns/frame (%d voices)\n", en_style_name(i), best, mv);
        if (best > worst)
            worst = best, wi = i;
    }
    printf("busiest: %s %.1f ns/frame\n", en_style_name(wi), worst);
    return 0;
}

static void check_chords(int i)
{
    int k, j, m, v[8][5], b[8], l[8][6], root[8];
    static const int NEXT[10][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {3, 4}, {7, 0}, {7, 4}};
    for (k = 0; k < 8; k++) {
        int a[12], n = 0;
        uint32_t pcs = 0;
        root[k] = en_style_chord(i, k, &b[k], v[k], l[k]);
        a[n++] = b[k];
        for (j = 0; j < 5; j++) {
            a[n++] = v[k][j];
            pcs |= 1u << ((v[k][j] + 24) % 12);
            CHECK(!j || v[k][j] > v[k][j - 1], "%s chord %d: tones out of order", en_style_name(i), k);
        }
        pcs |= 1u << ((b[k] + 24) % 12);
        CHECK(pcs >> ((root[k] + 24) % 12) & 1u, "%s chord %d: no root", en_style_name(i), k);
        for (j = 0; j < 6; j++)
            if (l[k][j] != 99)
                a[n++] = l[k][j];
        for (j = 0; j < n; j++)
            for (m = 0; m < n; m++)
                CHECK(a[j] <= a[m] || (a[j] - a[m]) % 12 != 1, "%s chord %d: %d rubs %d", en_style_name(i), k, a[j], a[m]);
        for (j = 0; j < 2; j++) {
            int e = -1;
            for (m = 0; m < 3; m++)
                if (l[k][j * 3 + m] != 99)
                    e = l[k][j * 3 + m];
            CHECK(e > 0 && (pcs >> (e % 12) & 1u), "%s chord %d: a line ending off it", en_style_name(i), k);
        }
    }
    for (k = 0; k < 10; k++)
        for (j = 0; j < 5; j++)
            CHECK(abs(v[NEXT[k][0]][j] - v[NEXT[k][1]][j]) <= 3, "%s: chord %d to %d leaps", en_style_name(i),
                  NEXT[k][0], NEXT[k][1]);
}

/* one preset's long checks, in a process of its own */
static double *level;
static int preset(int i)
{
    /* whole days, short ones (22 minutes): every tone in its chord, no rubs, every chord heard, the keys moving,
     * birds in the morning; and nothing sounding where no front is */
    {
        stats_t a = {0};
        en_world_t w;
        ear(0);
        en_init();
        style(i);
        en_set(P_DAY, 0);
        en_set(P_GUSTS, 70);
        en_play(1);
        run(2700.0, &a);
        en_world_get(&w);
        printf("  %-16s 45 min: %u gusts, %u chords, %u tones (%u off), %u line notes, %u birds, %u thunder, rubs %u/%u, "
               "%u out of the front, key %u, days %u, voices %u\n",
               en_style_name(i), n_gusts, n_changes, n_chord, off, n_line, n_birds, n_thunder, rubs_bad, rub_checks, off_side,
               w.key, w.days, a.maxv);
        CHECK(n_gusts > 120, "%s: %u gusts", en_style_name(i), n_gusts);
        CHECK(off == 0, "%s: tones off the chord", en_style_name(i));
        CHECK(rubs_bad == 0, "%s: rubs", en_style_name(i));
        CHECK(off_side == 0, "%s: %u notes away from the front", en_style_name(i), off_side);
        CHECK(steps_seen == 0xFFFFu, "%s: chords unheard (%x)", en_style_name(i), steps_seen);
        CHECK(w.days >= 1 && w.key != 0, "%s: no new key", en_style_name(i));
        CHECK(n_birds > 2, "%s: %u birds", en_style_name(i), n_birds);
        CHECK(a.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(en_world_valid(&w, i), "%s: world invalid", en_style_name(i));
        CHECK(!en_world_valid(&w, (i + 1) % EN_NSTYLES), "%s: world valid for another preset", en_style_name(i));
    }
    /* sound within seconds, bounded; the loudness over a whole day */
    {
        stats_t a = {0}, b = {0};
        en_init();
        style(i);
        en_play(1);
        run(30.0, &a);
        run((double)en_day_minutes(50) * 60.0, &b);
        printf("  %-16s first half minute rms %5.1f dB peak %5.1f dB; a day rms %5.1f dB peak %5.1f dB, voices %u\n",
               en_style_name(i), rms(&a), db(a.peak), rms(&b), db(b.peak), (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(rms(&a) > -40.0, "%s: too quiet", en_style_name(i));
        CHECK(rms(&b) > -30.0 && rms(&b) < -14.0, "%s: level %.1f", en_style_name(i), rms(&b));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
        level[i] = rms(&b);
    }
    /* everything up, then everything down: bounded, and it still plays */
    if (i % 3 == 0) {
        stats_t a = {0};
        int k;
        en_init();
        style(i);
        for (k = 0; k < P_NPARAMS; k++)
            en_set(k, en_param_info(k)->hi);
        en_set(P_DAY, 0);
        en_play(1);
        run(400.0, &a);
        en_event(EV_GUST);
        en_event(EV_THUNDER);
        en_note(62, 127);
        en_note(74, 127);
        run(60.0, &a);
        en_note(62, 0);
        en_note(74, 0);
        printf("%-16s everything up: peak %.1f dB, voices %u\n", en_style_name(i), db(a.peak), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "%s everything up: peak %.1f", en_style_name(i), db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(240.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        CHECK(db(a.peak) > -50.0, "%s everything down still plays: %.1f", en_style_name(i), db(a.peak));
    }
    return fails;
}

#define NPROC 6
int main(int argc, char **argv)
{
    int i;
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : -1, argc > 5 ? atoi(argv[5]) : 0);
    if (argc > 3 && !strcmp(argv[1], "parts"))
        return parts(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : -1);
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 4 && !strcmp(argv[1], "wav"))
        return one_wav(atoi(argv[2]), atof(argv[3]), argv[4], argc > 5 ? argv[5] : 0, argc > 6 ? atoi(argv[6]) : -1);
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench();
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "style %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "name %s too long", en_style_name(i));
        for (k = i + 1; k < EN_NSTYLES; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two presets named %s", en_style_name(i));
        check_chords(i);
    }
    /* the long checks, a few presets at a time */
    level = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    for (i = 0; i < EN_NSTYLES; i++) {
        int st;
        fflush(stdout);
        if (i >= NPROC) {
            wait(&st);
            fails += st != 0;
        }
        if (fork() == 0) {
            int bad = preset(i) != 0;
            fflush(stdout);
            _exit(bad);
        }
    }
    for (i = 0; i < EN_NSTYLES && i < NPROC; i++) {
        int st;
        wait(&st);
        fails += st != 0;
    }
    {
        double lo = 1e9, hi = -1e9;
        for (i = 0; i < EN_NSTYLES; i++) {
            lo = level[i] < lo ? level[i] : lo;
            hi = level[i] > hi ? level[i] : hi;
        }
        printf("loudness over a day: %.1f .. %.1f dB (%.1f dB apart)\n", lo, hi, hi - lo);
        CHECK(hi - lo <= 4.0, "presets %.1f dB apart", hi - lo);
    }
    /* the sweep: the wind alone, a gust from the left is louder on the left first, then on the right */
    {
        stats_t a = {0}, b = {0};
        float d;
        int k;
        en_init();
        style(3);
        solo(2);
        en_set(P_GUSTS, 0);
        en_play(1);
        for (k = 0; k < 600 && (en_wind < 0.1f || en_front[0].size + en_front[1].size + en_front[2].size <= 0.0f); k++)
            run(0.05, &a);
        d = en_front[0].dir;
        memset(&a, 0, sizeof a);
        run(2.5, &a);
        run(2.5, &b);
        memset(&b, 0, sizeof b);
        run(2.5, &b);
        printf("the sweep (%s): L over R %.1f dB, then %.1f dB\n", d > 0.0f ? ">" : "<", 10 * log10(a.sl / a.sr),
               10 * log10(b.sl / b.sr));
        CHECK((double)d * (10 * log10(a.sl / a.sr) - 10 * log10(b.sl / b.sr)) > 6.0, "the gust does not cross the field");
    }
    /* resting: silence; playing again: sound */
    {
        stats_t a = {0}, b = {0};
        en_init();
        style(0);
        en_play(1);
        run(30.0, &a);
        en_play(0);
        run(45.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -70.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(20.0, &b);
        CHECK(rms(&b) > -45.0, "resumed: rms %.1f", rms(&b));
    }
    /* a key: the nearest stand, while held, dying away after */
    {
        stats_t a = {0};
        uint32_t n0;
        en_init();
        style(5);
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        n0 = en_notes_played;
        en_note(65, 100);
        run(3.0, &a);
        CHECK(en_notes_played == n0 + 1 && en_voices >= 1, "a key: no stand");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
        en_note(65, 0);
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key lifted: still %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds, by day and by night; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double day[5], ngt[5], none;
        int k;
        stats_t a = {0};
        for (k = 0; k < 5; k++) {
            day[k] = part_rms(i, k - 1, 14, 20.0, 90.0);
            ngt[k] = part_rms(i, k - 1, 23, 20.0, 90.0);
        }
        en_init();
        style(i);
        for (k = 0; k < NPART; k++)
            en_set(P_MFIELD + k, 0);
        en_play(1);
        run(60.0, &a);
        none = rms(&a);
        printf("%-16s day: all %.1f, field %.1f, ground %.1f, wind %.1f, night %.1f; night: all %.1f, field %.1f, ground "
               "%.1f, wind %.1f, night %.1f; none %.1f dB\n", en_style_name(i), day[0], day[1], day[2], day[3], day[4],
               ngt[0], ngt[1], ngt[2], ngt[3], ngt[4], none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(day[1] > -35.0 && day[2] > -45.0 && day[3] > -55.0 && ngt[4] > -65.0, "%s: a part alone silent", en_style_name(i));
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
            en_set(P_MFIELD + k, 0);
        run(30.0, &a);
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        en_note(62, 0);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -90.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    printf(fails ? "field_test: %d FAILED\n" : "field_test: all passed\n", fails);
    return fails != 0;
}

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOT CANYON: ashtonwallen, 2026 */
/* The instrument on the host: the presets' chords (no minor second or ninth in one, small steps from each to the next,
 * every line ending on a chord tone), the music over whole days (every note in its chord, nothing rubbing, the bends
 * waking from the top down, every place and every key reached), power-ons that open differently, the worlds, and the
 * render: every preset sounds, nothing is NaN, peaks under -1 dBFS, the presets' loudness within about 4 dB, resting is
 * silent, the keys play, each mix part alone sounds and all off is silence.
 *   canyon_test                          the checks
 *   canyon_test dump STYLE MINUTES [HOUR] [SEED] [FAST]   what a preset plays, gust by gust (from HOUR of its day;
 *                                        FAST: short days, close gusts)
 *   canyon_test parts STYLE MINUTES [HOUR]   each mix part's level, minute by minute
 *   canyon_test openings STYLE           eight power-ons: the hour, the place, the first notes
 *   canyon_test demos DIR                the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   canyon_test wav STYLE SEC FILE [MIX] [HOUR]   one preset from power-on (MIX: four levels, "80,80,60,80")
 *   canyon_test bench                    the busiest moments' cost, quickest of six 10 s stretches (thread CPU) */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include "canyon.h"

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
static uint32_t wav_n, wav_len;                  /* (wav_len: the demo clip's frames, faded in and out; 0 as it is) */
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
    int a, b, n = 0, note[EN_NB + EN_NV];
    for (a = 0; a < EN_NB; a++)
        if (en_b_amp[a] > 0.16f)
            note[n++] = en_b_note[a];
    for (a = 0; a < EN_NV; a++)
        if (en_v_amp[a] > 0.16f)
            note[n++] = en_v_note[a];
    rub_checks++;
    for (a = 0; a < n; a++)
        for (b = 0; b < n; b++)
            if (note[a] > note[b] && (note[a] - note[b]) % 12 == 1) {
                rubs_bad++;
                if (verbose)
                    printf("RUB %d %d\n", note[a], note[b]);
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
                uint32_t at = wav_n + (j >> 1), left = wav_len > at ? wav_len - at : 0u;
                double g = !wav_len ? 1.0 : (at < 4410u ? at / 4410.0 : 1.0) * (left < 44100u ? left / 44100.0 : 1.0);
                int16_t x = (int16_t)(v * g * 32767.0);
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
static uint32_t cur_pcs, n_bend, n_line, off, n_changes, n_gusts, n_kind[4], n_sand, n_owl, places_seen, keys_seen, upside;
static uint32_t gust_ms, woke[EN_NB];
static int last_kind;
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void dbg_note(uint32_t ms, int note, float vel, int role, int which)
{
    char t[16];
    nname(note, t);
    if (role == R_BEND) {
        n_bend++;
        woke[which] = ms;
        if (last_kind == G_AIR && which < EN_NB - 1 && woke[which + 1] > ms)
            upside++;
    }
    if (role == R_LINE)
        n_line++;
    if (role == R_BEND || role == R_OWL)
        off += !(cur_pcs >> (note % 12) & 1u);
    if (verbose)
        printf(role == R_LINE ? "  [%s +%.1f]" : role == R_OWL ? " (owl %s +%.1f)" : role == R_KEY ? " (key %s +%.1f)" : "  %s +%.1f/%.2f", t,
               (double)(ms - gust_ms) / 1000.0, (double)vel);
}
static void dbg_chord(uint32_t ms, int root, int q, int bass, uint32_t pcs, int place)
{
    char t[16];
    (void)ms;
    cur_pcs = pcs;
    n_changes++;
    places_seen |= 1u << ((place & 7) + 8 * ((place >> 4) & 3));
    keys_seen |= 1u << bass % 12;
    nname(bass, t);
    if (verbose)
        printf("\n%d.%d ---- %s%s over %s", (place >> 4) + 1, (place & 7) + 1, EN_NOTE_NAME[root], en_chord_kind(q, 0), t);
}
static void dbg_event(uint32_t ms, int kind, const char *what, float v)
{
    en_world_t w;
    if (kind == EV_GUST) {
        last_kind = what[0] == 'g' ? G_AIR : what[0] == 'd' ? G_DRAUGHT : what[0] == 'n' ? G_NIGHT : G_BACK;
        n_gusts++;
        n_kind[last_kind]++;
        gust_ms = ms;
    }
    if (kind == EV_SAND)
        n_sand++;
    if (kind == EV_OWL)
        n_owl++;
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
    n_bend = n_line = off = n_changes = n_gusts = n_sand = n_owl = places_seen = keys_seen = upside = 0;
    memset(n_kind, 0, sizeof n_kind);
    rubs_bad = rub_checks = 0;
}

static int dump(int st, int minutes, int hour, int s, int fast)
{
    stats_t a = {0};
    int m;
    ear(1);
    en_init();
    style(st);
    if (s)
        en_visit((uint32_t)s, 0);
    if (hour >= 0)
        en_hour(hour);
    if (fast) {
        en_set(P_DAY, 0);
        en_set(P_GUSTS, 100);
    }
    en_play(1);
    printf("# %s: %s on %s", en_style_name(st), en_style_scale(st), EN_NOTE_NAME[en_style_tonic(st) % 12]);
    for (m = 0; m < minutes; m++)
        run(60.0, &a);
    printf("\n# peak %.1f dB, rms %.1f dB, max voices %u; %u gusts, %u bends (%u off), %u line notes, rubs %u\n",
           db(a.peak), rms(&a), (unsigned)a.maxv, n_gusts, n_bend, off, n_line, rubs_bad);
    return 0;
}
static int openings(int st)
{
    int s;
    for (s = 1; s <= 8; s++) {
        stats_t a = {0};
        printf("\n== seed %d", s);
        ear(1);
        en_init();
        style(st);
        en_visit((uint32_t)s * 7919u, 0);
        en_play(1);
        run(20.0, &a);
        printf("\n   rms %.1f dB", rms(&a));
    }
    printf("\n");
    return 0;
}

#define NPART 4
static void solo(int part)                       /* -1 all; canyon, deep or wind alone (with the echo); 3 all of them dry */
{
    int k;
    for (k = 0; k < 3; k++)
        en_set(P_MCANYON + k, part < 0 || part == 3 || k == part ? en_param_info(P_MCANYON + k)->def : 0);
    en_set(P_MECHO, part == 3 ? 0 : en_param_info(P_MECHO)->def);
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
    static const char *const NAME[NPART] = {"canyon", "deep", "wind", "dry"};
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
    int i, k;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        en_init();
        style(i);
        en_play(1);
        run(36.0, &a);
        for (k = 0; k < 600; k++) {              /* (from the start of a gust) */
            int g, fresh = 0;
            for (g = 0; g < EN_NG; g++)
                fresh |= en_gusts[g].size > 0.0f && en_gusts[g].t < 0.06f;
            if (fresh)
                break;
            run(0.05, &a);
        }
        file_name(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        wav_len = 44100u * 20u / 256u * 256u;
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
    wav_len = 44100u * 180u / 256u * 256u;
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
        int m[4] = {80, 80, 60, 80}, k;
        sscanf(mix, "%d,%d,%d,%d", &m[0], &m[1], &m[2], &m[3]);
        for (k = 0; k < 4; k++)
            en_set(P_MCANYON + k, m[k]);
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
/* the busiest moments: each preset in a gale at dusk, gusts as close as they come, sand running, keys held */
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
        en_set(P_SAND, 100);
        en_hold(1);
        en_hour(19);
        en_play(1);
        for (b = 0; b < 44100 * 60 / 256; b++)
            en_render(buf, 256, 4096);
        for (r = 0; r < 6; r++) {
            double t0, t;
            en_event(EV_GUST);
            en_event(EV_SAND);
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
    int k, j, m, h;
    en_chord_t c[EN_NC];
    for (k = 0; k < EN_NC; k++) {
        int a[20], n = 0;
        uint32_t pcs;
        en_style_chord(i, k, &c[k]);
        a[n++] = c[k].bass;
        pcs = 1u << ((c[k].bass + 24) % 12);
        for (j = 0; j < EN_NB; j++) {
            a[n++] = c[k].v[j];
            pcs |= 1u << ((c[k].v[j] + 24) % 12);
            CHECK(!j || c[k].v[j] > c[k].v[j - 1], "%s place %d: bends out of order", en_style_name(i), k);
            CHECK(abs(c[k].v[j] - c[k].bass - 12) != 1, "%s place %d: a bend rubs the drone's octave", en_style_name(i), k);
        }
        CHECK(pcs >> ((c[k].root + 24) % 12) & 1u, "%s place %d: no root", en_style_name(i), k);
        for (h = 0; h < 2; h++) {
            int e = -1;
            for (j = 0; j < 4 && c[k].l[h][j] != 99; j++) {
                a[n++] = e = c[k].l[h][j];
                CHECK(c[k].d[h][j] > 0, "%s place %d: a note with no length", en_style_name(i), k);
            }
            CHECK(j >= 2, "%s place %d: no line", en_style_name(i), k);
            CHECK(e > 0 && (pcs >> (e % 12) & 1u), "%s place %d: a line ending off the chord", en_style_name(i), k);
        }
        for (j = 0; j < n; j++)
            for (m = 0; m < n; m++)
                CHECK(a[j] <= a[m] || (a[j] - a[m]) % 12 != 1, "%s place %d: %d rubs %d", en_style_name(i), k, a[j], a[m]);
    }
    for (k = 0; k < EN_NC; k++)
        for (j = 0; j < EN_NB; j++)
            CHECK(abs(c[k].v[j] - c[(k + 1) % EN_NC].v[j]) <= (j < 2 ? 5 : 3), "%s: place %d to the next, bend %d leaps",
                  en_style_name(i), k, j);
}

/* one preset's long checks, in a process of its own */
static double *level;
static int preset(int i)
{
    /* whole days, short ones (22 minutes): every note in its chord, nothing rubbing, the chord from the top down, every
     * place heard, the keys moving, draughts at midday, one note at a time by night, an owl, sand */
    {
        stats_t a = {0};
        en_world_t w;
        ear(0);
        en_init();
        style(i);
        en_set(P_DAY, 0);
        en_set(P_GUSTS, 100);
        en_play(1);
        run(5400.0, &a);
        en_world_get(&w);
        printf("  %-16s 90 min: %u gusts (%u down, %u draughts, %u by night, %u back), %u chords, %u bends (%u off), %u line notes, "
               "%u sand, %u owls, rubs %u/%u, %u upside down, days %u, voices %u\n",
               en_style_name(i), n_gusts, n_kind[0], n_kind[1], n_kind[2], n_kind[3], n_changes, n_bend, off, n_line, n_sand, n_owl,
               rubs_bad, rub_checks, upside, w.days, a.maxv);
        CHECK(n_gusts > 250, "%s: %u gusts", en_style_name(i), n_gusts);
        CHECK(n_kind[1] > 5 && n_kind[2] > 10, "%s: the day's kinds of air", en_style_name(i));
        CHECK(off == 0, "%s: notes off the chord", en_style_name(i));
        CHECK(rubs_bad == 0, "%s: rubs", en_style_name(i));
        CHECK(upside * 20u < n_bend, "%s: %u bends woke before the one above", en_style_name(i), upside);
        CHECK((places_seen & 0xFFFFu) == 0xFFFFu, "%s: places unlit (%x)", en_style_name(i), places_seen);
        CHECK(w.days >= 3, "%s: %u nights", en_style_name(i), w.days);
        CHECK(n_owl > 2 && n_line > 100, "%s: %u owls, %u line notes", en_style_name(i), n_owl, n_line);
        CHECK(n_sand < 60, "%s: %u falls of sand", en_style_name(i), n_sand);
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
        CHECK(rms(&a) > -36.0, "%s: too quiet at first", en_style_name(i));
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
        en_set(P_LIGHT, 1);
        en_set(P_DAY, 0);
        en_play(1);
        run(400.0, &a);
        en_event(EV_GUST);
        en_event(EV_SAND);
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

#define NPROC 4
int main(int argc, char **argv)
{
    int i;
    if (argc > 3 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), atoi(argv[3]), argc > 4 ? atoi(argv[4]) : -1, argc > 5 ? atoi(argv[5]) : 0, argc > 6);
    if (argc > 2 && !strcmp(argv[1], "openings"))
        return openings(atoi(argv[2]));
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
    /* a strong gust by itself: the first bends speak first, the deepest last, and they empty in that order */
    {
        stats_t a = {0};
        float top[EN_NB] = {0};
        double up[EN_NB] = {0}, dn[EN_NB] = {0};
        int k, t;
        en_init();
        style(0);
        en_set(P_GUSTS, 0);
        en_set(P_LIGHT, 4);
        en_hour(9);
        en_play(1);
        run(1.0, &a);
        ear(0);
        en_event(EV_GUST);
        for (t = 0; t < 400; t++) {
            run(0.05, &a);
            if (n_gusts > 1)
                break;
            for (k = 0; k < EN_NB; k++) {
                if (en_b_amp[k] > 0.3f && !up[k])
                    up[k] = t * 0.05;
                if (en_b_amp[k] > 0.3f)
                    dn[k] = t * 0.05;
                top[k] = en_b_amp[k] > top[k] ? en_b_amp[k] : top[k];
            }
        }
        printf("a strong gust, mouth to deep end:");
        for (k = EN_NB - 1; k >= 0; k--)
            printf(" %.1f-%.1fs (%.2f)", up[k], dn[k], (double)top[k]);
        printf("\n");
        for (k = 1; k < EN_NB; k++)
            CHECK(top[k] < 0.3f || top[k - 1] < 0.3f || (up[k] < up[k - 1] && dn[k] < dn[k - 1]), "bend %d out of turn", k);
        CHECK(top[0] > 0.3f && top[5] > 0.3f, "the whole canyon does not sound");
    }
    /* power-ons open differently, never in the night or at midday, and sound at once */
    {
        int k, places = 0, hours = 0;
        for (k = 1; k <= 12; k++) {
            stats_t a = {0};
            en_world_t w;
            en_init();
            style(k % EN_NSTYLES);
            en_visit((uint32_t)k * 2654435761u, 0);
            en_play(1);
            run(12.0, &a);
            en_world_get(&w);
            places |= 1 << w.place;
            hours |= 1 << (w.clock / 3600u);
            CHECK(en_night((float)w.clock / 3600.0f) < 0.5f && en_noon((float)w.clock / 3600.0f) < 0.5f, "opening %d at %u h", k, w.clock / 3600u);
            CHECK(rms(&a) > -38.0, "opening %d: %.1f dB", k, rms(&a));
        }
        CHECK(places & (places - 1) && hours & (hours - 1), "openings alike (%x, %x)", places, hours);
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
    /* a key: the nearest hollow, while held, dying away after */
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
        CHECK(en_notes_played == n0 + 1 && en_voices >= 1, "a key: no note");
        CHECK(db(a.peak) > -40.0, "a key: peak %.1f dB", db(a.peak));
        en_note(65, 0);
        run(20.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "a key lifted: still %.1f dB", db(a.peak));
    }
    /* the mix: each part alone sounds, in the evening and by night; dry is drier; all off is silence */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        double eve[5], ngt[5], none;
        int k;
        stats_t a = {0};
        for (k = 0; k < 5; k++) {
            eve[k] = part_rms(i, k - 1, 18, 20.0, 90.0);
            ngt[k] = part_rms(i, k - 1, 23, 20.0, 90.0);
        }
        en_init();
        style(i);
        for (k = 0; k < NPART; k++)
            en_set(P_MCANYON + k, 0);
        en_play(1);
        run(60.0, &a);
        none = rms(&a);
        printf("%-16s evening: all %.1f, canyon %.1f, deep %.1f, wind %.1f, dry %.1f; night: all %.1f, canyon %.1f, deep "
               "%.1f, wind %.1f, dry %.1f; none %.1f dB\n", en_style_name(i), eve[0], eve[1], eve[2], eve[3], eve[4],
               ngt[0], ngt[1], ngt[2], ngt[3], ngt[4], none);
        CHECK(none < -100.0, "%s: all off still sounds (%.1f)", en_style_name(i), none);
        CHECK(eve[1] > -35.0 && eve[2] > -35.0 && eve[3] > -50.0 && ngt[2] > -40.0, "%s: a part alone silent", en_style_name(i));
        CHECK(eve[4] < eve[0] - 0.4, "%s: dry is not drier", en_style_name(i));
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
            en_set(P_MCANYON + k, 0);
        run(30.0, &a);
        memset(&a, 0, sizeof a);
        run(15.0, &a);
        en_note(62, 0);
        printf("all off mid-run: peak %.1f dB\n", db(a.peak));
        CHECK(db(a.peak) < -90.0, "all off mid-run still sounds (%.1f dB)", db(a.peak));
    }
    printf(fails ? "canyon_test: %d FAILED\n" : "canyon_test: all passed\n", fails);
    return fails != 0;
}

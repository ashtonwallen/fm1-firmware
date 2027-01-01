/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CAMPFIRE RADIO: ashtonwallen, 2026 */
/* The instrument on the host: the written music (every bar full, the songs against their chords), the titles, the
 * presets' recipes; and the render: every preset makes sound, nothing is NaN, the peaks stay under -1 dBFS over long
 * runs, pieces move on, a skip works, resting is silent, the keys play along, repeat holds, each mix part off silences
 * just that part, the fire is off until it is turned up and never clicks, the order does not repeat. The playing is
 * read against its chords, and the parts against each other.
 *   campfire_test                       the checks
 *   campfire_test dump PRESET SEED BARS [FIRST]   what a piece plays, every part on one grid, bar by bar
 *   campfire_test lines PRESET SEED SECTIONS      one piece's sections (of IABRGHKE), a line a bar
 *   campfire_test demos DIR             the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min)
 *   campfire_test wav PRESET SEED SEC FILE [START]  a clip of one piece. SOLO=l|r|b|p in the environment: one part
 *   campfire_test voice WHAT GUITAR NOTE VEL SEC FILE   one sound alone (en_dbg_play). EDGE, TONE: those knobs
 *   campfire_test fire LEVEL SEC FILE   the fire alone
 *   campfire_test tunes | theory | levels | bench */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "campfire.h"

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
}

typedef struct {
    double peak, sum2;
    uint32_t n, nan, maxv;
} stats_t;

static FILE *wav;
static uint32_t wav_n;
static uint32_t lev_n, lev_hot;                  /* blocks rendered; those the leveller turned down by over 2 dB */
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

static int master = 4096;                        /* the output level */
static double wav_g = 1.0;                       /* the clips' fades */
static double wav_dg;
static void run(double sec, stats_t *s)
{
    static int32_t buf[512];
    uint32_t b, nb = (uint32_t)(sec * 44100.0 / 256.0), j;
    for (b = 0; b < nb; b++) {
        en_render(buf, 256, (uint32_t)master);
        lev_n++, lev_hot += en_dbg_level() > 0.78f;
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
                int16_t x = (int16_t)lrint(v * wav_g * 32767.0);
                fwrite(&x, 2, 1, wav);
                if (j & 1)
                    wav_g += wav_dg, wav_g = wav_g > 1.0 ? 1.0 : wav_g < 0.0 ? 0.0 : wav_g;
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
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

/* ---- the ear: a bar's notes kept, then printed on one grid, and read against the chord and each other */
typedef struct { int tick, lane, note, dur, x; float vel; } nt_t;
static nt_t nt[512];
static int nnt, cur_bar = -1, printing, first_bar, secn, sib;
static int ch_root, ch_minor;
static uint16_t ch_pcs_, ch_sc;
static long n_all[L_N], n_out[L_N], n_ct[L_N], n_clash, n_bars, n_orn[6];
static int lo_n[L_N], hi_n[L_N];
static const char *const LANE[L_N] = {"lead", "answ", "riff", "thumb", "chop", "bass", "cala", "drum", "clap", "shak", "kit", "keys"};
static const char *const DRN[] = {"O", "D", "d", "K", "b", "t", "t'", "r", "S", "X", "x", "h", "ho", "s"};
static const char ORN[] = {' ', '^', 'v', '_', '*', '/'};
static void nname(int n, char *b) { sprintf(b, "%s%u", EN_NOTE_NAME[(unsigned)n % 12u], (unsigned)(n & 127) / 12u - 1u); }
static int pitched(int l) { return l <= L_BASS; }
static const char *only;                         /* "lines": these sections, one line a bar */
static void line_bar(void)
{
    static const int SHOW[4] = {L_LEAD, L_ANS, L_RIFF, L_BASS};
    char cn[16];
    int i, j, k;
    en_chord_name(ch_root, ch_minor, cn);
    printf("%c%d %-3s", secn, sib + 1, cn);
    for (k = 0; k < (getenv("NOBASS") ? 2 : 4); k++) {
        int any = 0;
        for (i = 0; i < nnt; i++)
            any |= nt[i].lane == SHOW[k];
        if (!any)
            continue;
        printf("  %s", k == 0 ? "LEAD" : LANE[SHOW[k]]);
        for (j = 0; j < 48; j++)
            for (i = 0; i < nnt; i++)
                if (nt[i].lane == SHOW[k] && nt[i].tick == j) {
                    nname(nt[i].note, cn);
                    printf(" %d:%.1s%s", j / 4, nt[i].x ? &ORN[nt[i].x] : "", cn);
                }
    }
    printf("\n");
}
static void end_bar(void)
{
    int i, j, l;
    char cn[16];
    if (cur_bar < 0)
        return;
    n_bars++;
    for (i = 0; i < nnt; i++) {
        if (!pitched(nt[i].lane))
            continue;
        l = nt[i].lane;
        n_all[l]++;
        n_orn[l == L_CHOP ? 0 : nt[i].x]++;
        lo_n[l] = !lo_n[l] || nt[i].note < lo_n[l] ? nt[i].note : lo_n[l];
        hi_n[l] = nt[i].note > hi_n[l] ? nt[i].note : hi_n[l];
        n_out[l] += !(ch_sc >> (nt[i].note % 12) & 1u);
        n_ct[l] += ch_pcs_ >> (nt[i].note % 12) & 1u;
        for (j = 0; j < i; j++) {                /* two long notes a semitone (or a minor ninth) apart */
            int a = nt[i].tick > nt[j].tick ? nt[i].tick : nt[j].tick, d = abs(nt[i].note - nt[j].note);
            int e1 = nt[i].tick + nt[i].dur, e2 = nt[j].tick + nt[j].dur, e = e1 < e2 ? e1 : e2;
            if (pitched(nt[j].lane) && (d == 1 || d == 13) && e - a >= 8) {
                n_clash++;
                if (printing && cur_bar >= first_bar) {
                    char a1[16], b1[16];
                    nname(nt[i].note, a1), nname(nt[j].note, b1);
                    printf("   ! %s %s against %s %s at %d\n", LANE[l], a1, LANE[nt[j].lane], b1, a);
                }
            }
        }
    }
    if (only && strchr(only, secn))
        line_bar();
    if (printing && cur_bar >= first_bar) {
        en_chord_name(ch_root, ch_minor, cn);
        printf("bar %d  %c%d  %s\n", cur_bar, secn, sib + 1, cn);
        for (l = 0; l < L_N; l++) {
            char cell[24][40];
            int any = 0, half = 0, w, ns, k;
            for (i = 0; i < nnt; i++)
                half |= nt[i].lane == l && nt[i].tick % 4;
            w = half ? 2 : 4, ns = 48 / w;
            memset(cell, 0, sizeof cell);
            for (i = 0; i < nnt; i++)
                if (nt[i].lane == l) {
                    char b[16];
                    k = nt[i].tick / w;
                    any = 1;
                    if (pitched(l)) {
                        b[0] = ORN[nt[i].x];
                        nname(nt[i].note, b + (nt[i].x ? 1 : 0));
                    } else
                        sprintf(b, "%s", DRN[nt[i].note]);
                    if (l == L_CHOP) {
                        if (!cell[k][0])
                            strcpy(cell[k], nt[i].x ? "x" : "chord");
                    } else if (strlen(cell[k]) + strlen(b) < 30) {
                        if (cell[k][0])
                            strcat(cell[k], "+");
                        strcat(cell[k], b);
                    }
                }
            if (!any)
                continue;
            printf("  %-5s|", LANE[l]);
            for (i = 0; i < ns; i++)
                printf("%-*s%s", half ? 5 : 6, cell[i][0] ? cell[i] : ".", i % (ns / 4) == ns / 4 - 1 ? "|" : "");
            printf("\n");
        }
    }
    nnt = 0;
}
static void dbg_bar(int bar, int root, int minor, uint16_t pcs, uint16_t scale, int section, int ib)
{
    end_bar();
    cur_bar = bar;
    secn = section, sib = ib;
    ch_root = root, ch_minor = minor, ch_pcs_ = pcs, ch_sc = scale;
}
static void dbg_note(int bar, int tick, int lane, int note, float vel, int dur, int x)
{
    (void)bar;
    if (nnt < 512)
        nt[nnt].tick = tick, nt[nnt].lane = lane, nt[nnt].note = note, nt[nnt].vel = vel, nt[nnt].dur = dur, nt[nnt++].x = x;
}
static void start(int st, uint32_t seed)
{
    en_init();
    style(st);
    en_play(1);
    en_track(0, seed);
}
static void ear_on(void) { en_dbg_note = dbg_note, en_dbg_bar = dbg_bar, cur_bar = -1, nnt = 0; }
static int dump(int st, uint32_t seed, int bars, int first)
{
    stats_t s = {0};
    uint32_t t0;
    start(st, seed);
    run(0.1, &s);
    ear_on();
    printing = 1, first_bar = first;
    printf("%s, seed %u: \"%s\" in %s, %d beats a minute, %u s\n", en_style_name(st), seed, en_tune_title(en_tune),
           EN_NOTE_NAME[en_key], en_bpm, en_track_len_ms / 1000u);
    for (t0 = en_tracks_played; cur_bar < bars && en_tracks_played == t0 && en_phase != PH_GAP;)
        run(0.1, &s);
    end_bar();
    return 0;
}

static void tunes(void)
{
    static const char *const P[3] = {"the verse", "told again", "the answer"};
    int t, p, i, n;
    for (t = 0; t < en_ntunes(); t++)
        for (p = 0; p < 3; p++) {
            int on, du, se, lo = 99, hi = -99, last = 0, leap = 0;
            uint16_t pcs;
            n = en_tune_note(t, p, 0, &on, &du, &se, &pcs);
            printf("%-22s %-10s %3d notes:", en_tune_title(t), P[p], n);
            for (i = 0; i < n; i++) {
                en_tune_note(t, p, i, &on, &du, &se, &pcs);
                lo = se < lo ? se : lo, hi = se > hi ? se : hi;
                if (i && abs(se - last) > leap)
                    leap = abs(se - last);
                last = se;
                if (du >= 12 && !(pcs >> ((se + 24) % 12) & 1u))   /* a beat or more, outside its chord */
                    printf(" [bar %d tick %d: %+d]", on / 48 + 1, on % 48, se);
            }
            printf("  range %d..%d, widest leap %d\n", lo, hi, leap);
        }
}
static void theory(void)
{
    stats_t s = {0};
    int i, k, l;
    for (i = 0; i < EN_NSTYLES; i++)
        for (k = 0; k < 3; k++) {
            start(i, 100u + (uint32_t)k * 77u);
            run(0.1, &s);
            ear_on();
            run(150.0, &s);
            end_bar();
            cur_bar = -1;
        }
    for (l = 0; l < L_N; l++)
        if (n_all[l]) {
            char a[16], b[16];
            nname(lo_n[l], a), nname(hi_n[l], b);
            printf("%-6s %6ld notes, %.1f%% on the chord, %ld outside the key, %s to %s\n", LANE[l], n_all[l],
                   100.0 * (double)n_ct[l] / (double)n_all[l], n_out[l], a, b);
        }
    printf("%ld bars, %ld long semitone clashes; hammered %ld, pulled %ld, slurred %ld, bent %ld, slid %ld\n", n_bars, n_clash, n_orn[1],
           n_orn[2], n_orn[3], n_orn[4], n_orn[5]);
}

static void style_file(int i, char *name)        /* a file name: spaces to dashes */
{
    const char *s = en_style_name(i);
    for (; *s; s++)
        *name++ = (char)(*s == ' ' ? '-' : *s);
    *name = 0;
}
/* a clip: sec seconds, faded in and out over f */
static void clip(double sec, double f, stats_t *s)
{
    wav_g = 0.0, wav_dg = 1.0 / (0.03 * 44100.0);
    run(sec - f, s);
    wav_dg = -1.0 / (f * 44100.0);
    run(f, s);
}
static int demos(const char *dir)
{
    char path[512], nm[64];
    stats_t s = {0};
    int i;
    static const struct { int st; uint32_t seed; double at, sec; } LIST[] = {
        {0, 11, 0.0, 46.0}, {1, 5, 18.0, 36.0}, {4, 9, 22.0, 30.0}, {7, 4, 40.0, 34.0}, {12, 6, 30.0, 34.0}};
    sprintf(path, "%s/00-listen.wav", dir);
    wav_open(path);
    if (!wav)
        return 1;
    for (i = 0; i < (int)(sizeof LIST / sizeof LIST[0]); i++) {
        FILE *w = wav;
        wav = 0;
        start(LIST[i].st, LIST[i].seed);
        run(LIST[i].at, &s);
        wav = w;
        clip(LIST[i].sec, 1.5, &s);
    }
    wav_close();
    for (i = 0; i < EN_NSTYLES; i++) {
        style_file(i, nm);
        sprintf(path, "%s/%02d-%s.wav", dir, i + 1, nm);
        start(i, 21u + (uint32_t)i);
        run(28.0, &s);
        wav_open(path);
        if (!wav)
            return 1;
        clip(20.0, 1.0, &s);
        wav_close();
    }
    return 0;
}
static void solo(void)
{
    const char *e = getenv("SOLO");
    if (!e)
        return;
    en_set(P_LEAD, strchr(e, 'l') ? 30 : 0);
    en_set(P_RHY, strchr(e, 'r') ? 30 : 0);
    en_set(P_BASS, strchr(e, 'b') ? 30 : 0);
    en_set(P_PERC, strchr(e, 'p') ? 30 : 0);
}
static void levels(void)
{
    int i, k;
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t s = {0};
        double part[4];
        for (k = 0; k < 3; k++) {
            start(i, 7u + (uint32_t)k * 13u);
            run(60.0, &s);
        }
        printf("%4.1f%% of the time the leveller holds it down  ", 100.0 * lev_hot / lev_n), lev_n = lev_hot = 0;
        for (k = 0; k < 4; k++) {
            stats_t t = {0}, w = {0};
            int j;
            start(i, 20u);
            for (j = 0; j < 4; j++)
                en_set(P_LEAD + j, j == k ? 30 : 0);
            run(28.0, &w);
            run(40.0, &t);
            part[k] = rms(&t);
        }
        printf("%-16s rms %6.1f dB  peak %6.2f dBFS  voices %2u   lead %6.1f rhythm %6.1f bass %6.1f drums %6.1f\n",
               en_style_name(i), rms(&s), db(s.peak), s.maxv, part[0], part[1], part[2], part[3]);
    }
}
static double cost(int st, double skip)          /* the quickest of six ten-second stretches, % of real time */
{
    stats_t s = {0};
    double best = 1e9;
    int i;
    start(st, 3u);
    run(skip, &s);
    for (i = 0; i < 6; i++) {
        double t = now();
        run(10.0, &s);
        t = now() - t;
        best = t < best ? t : best;
    }
    return best * 10.0;
}
static void bench(void)
{
    int i;
    for (i = 0; i < EN_NSTYLES; i++)
        printf("%-16s %.3f%% of real time\n", en_style_name(i), cost(i, 40.0));
}

int main(int argc, char **argv)
{
    int i, k;
    if (argc > 4 && !strcmp(argv[1], "dump"))
        return dump(atoi(argv[2]), (uint32_t)atoi(argv[3]), atoi(argv[4]), argc > 5 ? atoi(argv[5]) : 0);
    if (argc > 4 && !strcmp(argv[1], "lines")) {
        stats_t s = {0};
        start(atoi(argv[2]), (uint32_t)atoi(argv[3]));
        run(0.1, &s);
        ear_on();
        only = argv[4];
        printf("## %s %s: %s in %s %d, %us\n", en_style_name(atoi(argv[2])), argv[3], en_tune_title(en_tune), EN_NOTE_NAME[en_key],
               en_bpm, en_track_len_ms / 1000u);
        for (k = (int)en_tracks_played; (int)en_tracks_played == k && en_phase != PH_GAP;)
            run(0.1, &s);
        end_bar();
        return 0;
    }
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 5 && !strcmp(argv[1], "wav")) {
        stats_t s = {0};
        start(atoi(argv[2]), (uint32_t)atoi(argv[3]));
        solo();
        if (argc > 6)
            run(atof(argv[6]), &s);
        wav_open(argv[5]);
        memset(&s, 0, sizeof s);
        run(atof(argv[4]), &s);
        wav_close();
        printf("%s: rms %.1f dB, peak %.2f dBFS\n", argv[5], rms(&s), db(s.peak));
        return 0;
    }
    if (argc > 7 && !strcmp(argv[1], "voice")) {
        stats_t s = {0};
        en_init();
        en_play(0);
        en_set(P_ROOM, 0);
        en_set(P_EDGE, getenv("EDGE") ? atoi(getenv("EDGE")) : 40);
        en_set(P_TONE, getenv("TONE") ? atoi(getenv("TONE")) : 50);
        run(0.1, &s);
        wav_open(argv[7]);
        en_dbg_play(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), (float)atof(argv[5]), (float)atof(argv[6]));
        run(atof(argv[6]) + 0.6, &s);
        wav_close();
        return 0;
    }
    if (argc > 4 && !strcmp(argv[1], "fire")) {
        stats_t s = {0};
        start(0, 1u);
        for (k = P_LEAD; k <= P_PERC; k++)
            en_set(k, 0);
        en_set(P_FIRE, atoi(argv[2]));
        run(2.0, &s);
        wav_open(argv[4]);
        memset(&s, 0, sizeof s);
        run(atof(argv[3]), &s);
        wav_close();
        printf("the fire at %s: rms %.1f dB, peak %.1f dBFS\n", argv[2], rms(&s), db(s.peak));
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "tunes"))
        return tunes(), 0;
    if (argc > 1 && !strcmp(argv[1], "theory"))
        return theory(), 0;
    if (argc > 1 && !strcmp(argv[1], "levels"))
        return levels(), 0;
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench(), 0;

    k = en_check_tunes();                        /* the written music */
    CHECK(k == 0, "%d badly written lines", k);
    for (i = 0; i < en_ntunes(); i++) {
        CHECK(strlen(en_tune_title(i)) <= 22, "title too long: %s", en_tune_title(i));
        for (k = 0; k < i; k++)
            CHECK(strcmp(en_tune_title(i), en_tune_title(k)), "title twice: %s", en_tune_title(i));
    }
    for (i = 0; i < EN_NSTYLES; i++) {           /* the recipes: in range */
        int16_t p[P_NPARAMS];
        CHECK(strlen(en_style_name(i)) <= 16, "name too long: %s", en_style_name(i));
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "%s: %s %d", en_style_name(i),
                  en_param_info(k)->name, p[k]);
    }
    {                                            /* every preset: sound, no NaN, a safe peak, levels alike */
        double lo = 99.0, hi = -99.0;
        for (i = 0; i < EN_NSTYLES; i++) {
            stats_t s = {0};
            start(i, 1u);
            run(100.0, &s);
            CHECK(!s.nan, "%s: NaN", en_style_name(i));
            CHECK(s.peak < 0.891, "%s: peak %.2f dBFS", en_style_name(i), db(s.peak));
            CHECK(rms(&s) > -32.0, "%s: quiet, %.1f dB", en_style_name(i), rms(&s));
            lo = rms(&s) < lo ? rms(&s) : lo, hi = rms(&s) > hi ? rms(&s) : hi;
        }
        printf("levels: %.1f to %.1f dB\n", lo, hi);
        CHECK(hi - lo < 4.0, "the presets are %.1f dB apart", hi - lo);
    }
    for (i = 0; i < EN_NSTYLES; i++) {           /* Edge: heard on every preset, the acoustic ones too, and not much louder */
        stats_t a = {0}, b = {0};
        start(i, 5u);
        en_set(P_EDGE, 0);
        run(20.0, &a);
        start(i, 5u);
        en_set(P_EDGE, 100);
        run(20.0, &b);
        CHECK(fabs(a.sum2 - b.sum2) > 1e-3 * a.sum2, "%s: Edge does nothing", en_style_name(i));
        CHECK(fabs(rms(&a) - rms(&b)) < 6.0 && !b.nan && b.peak < 0.891, "%s: Edge takes it from %.1f to %.1f dB", en_style_name(i),
              rms(&a), rms(&b));
    }
    {                                            /* the output turned up full: still clean */
        stats_t s = {0};
        start(13, 2u);
        for (k = P_LEAD; k <= P_PERC; k++)
            en_set(k, 36);
        en_set(P_FIRE, 100);
        run(90.0, &s);
        CHECK(s.peak < 1.0 && !s.nan, "every part up: peak %.2f", db(s.peak));
    }
    {                                            /* pieces end and move on; a skip is quick; repeat holds */
        stats_t s = {0}, q = {0};
        uint32_t n0, t0;
        start(0, 5u);
        en_set(P_LENGTH, 0);
        en_track(0, 5u);
        run(0.2, &s);
        t0 = en_tracks_played;
        run((double)en_track_len_ms / 1000.0 + 8.0, &s);
        CHECK(en_tracks_played == t0 + 1, "the next piece: %u begun", en_tracks_played - t0);
        CHECK(en_track_no == 2, "piece %u", en_track_no);
        en_skip();
        run(4.0, &s);
        CHECK(en_track_no == 3, "a skip: piece %u", en_track_no);
        en_repeat(1);
        run((double)en_track_len_ms / 1000.0 + 60.0, &s);
        CHECK(en_track_no == 3, "repeat: piece %u", en_track_no);
        en_repeat(0);
        en_play(0);                              /* resting: silent, and the keys still play */
        run(6.0, &s);
        run(2.0, &q);
        CHECK(q.peak < 0.002, "resting: %.1f dB", db(q.peak));
        n0 = en_notes_played;
        memset(&q, 0, sizeof q);
        en_note(64, 100);
        run(0.5, &q);
        CHECK(en_notes_played == n0 + 1 && q.peak > 0.02, "a key: %.1f dB", db(q.peak));
        en_note(64, 0);
        run(3.0, &s);
        memset(&q, 0, sizeof q);
        run(1.0, &q);
        CHECK(q.peak < 0.002, "a key let go: %.1f dB", db(q.peak));
        en_play(1);
        memset(&q, 0, sizeof q);
        run(8.0, &q);
        CHECK(q.peak > 0.05, "playing again");
    }
    for (k = 0; k < 4; k++) {                    /* a mix part off: gone, its sends too, and the others still there */
        stats_t s = {0}, t = {0};
        int j;
        start(2, 8u);
        en_set(P_LEAD + k, 0);
        run(40.0, &s);
        for (j = 0; j < 4; j++)
            CHECK(j == k ? en_part_peak[j] < 1e-4f : en_part_peak[j] > 1e-5f, "part %d off: part %d at %.5f", k, j,
                  (double)en_part_peak[j]);
        start(2, 8u);
        for (j = 0; j < 4; j++)
            en_set(P_LEAD + j, 0);
        run(2.0, &s);
        run(20.0, &t);
        CHECK(t.peak < 1e-4, "all off: %.1f dB", db(t.peak));
    }
    {                                            /* the fire: off by itself, soft when on, and no clicks in it */
        static int32_t b[512];
        stats_t s = {0};
        double pk = 0.0, e = 0.0, worst = 0.0;
        CHECK(en_param_info(P_FIRE)->def == 0, "the fire is on by itself");
        start(0, 4u);
        for (k = P_LEAD; k <= P_PERC; k++)
            en_set(k, 0);
        en_set(P_FIRE, 50);
        run(3.0, &s);
        for (i = 0; i < 60 * 172; i++) {
            double p = 0.0;
            en_render(b, 256, 4096);
            for (k = 0; k < 512; k++) {
                double v = (double)b[k] / 8388608.0;
                e += v * v, p = fabs(v) > p ? fabs(v) : p;
            }
            pk = p > pk ? p : pk;
        }
        e = sqrt(e / (60.0 * 172.0 * 512.0));
        worst = db(pk) - db(e);
        printf("fire at 50: %.1f dB, its loudest moment %.1f dB over that\n", db(e), worst);
        CHECK(db(e) < -36.0 && db(e) > -60.0, "the fire at 50: %.1f dB", db(e));
        CHECK(worst < 22.0, "the fire clicks: %.1f dB over its level", worst);
    }
    {                                            /* eight power-ons of each preset: no two alike */
        for (i = 0; i < EN_NSTYLES; i++) {
            uint32_t h[8];
            int j;
            for (k = 0; k < 8; k++) {
                stats_t s = {0};
                start(i, en_track_rand(0x43465231u, (uint32_t)k + 1u));
                run(0.5, &s);
                h[k] = en_track_seed;
                for (j = 0; j < k; j++)
                    CHECK(h[j] != h[k], "%s: power-ons %d and %d alike", en_style_name(i), j, k);
            }
        }
    }
    {                                            /* a preset's songs: none twice before all have been heard */
        int seen[32] = {0};
        stats_t s = {0};
        start(0, 77u);
        for (k = 0; k < 3; k++) {
            run(1.0, &s);
            CHECK(!seen[en_tune], "a song came round early: %s", en_tune_title(en_tune));
            seen[en_tune] = 1;
            en_skip();
            run(3.0, &s);
        }
    }
    printf(fails ? "%d FAILED\n" : "campfire: all checks passed\n", fails);
    return fails ? 1 : 0;
}

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * ROCKSTEADY RADIO: ashtonwallen, 2026 */
/* The instrument on the host: the written music (every bar full, the lines against their chords), the titles, the
 * presets' recipes; and the render: every preset makes sound, nothing is NaN, the peaks stay under -1 dBFS over long
 * runs, pieces move on, a skip works, resting is silent, the keys play along, repeat holds, each mix part off silences
 * just that part, the order does not repeat. The playing is read against its chords, and the parts against each other.
 *   steady_test                         the checks
 *   steady_test dump PRESET SEED BARS [FIRST]   what a piece plays, every part on one grid, bar by bar
 *   steady_test lines PRESET SEED [SECTIONS]    one piece (or its sections of JIATBSE), a line a bar
 *   steady_test forms                   every preset's first pieces: song, key, form, who leads
 *   steady_test demos DIR               the demo clips: NN-<preset>.wav (20 s, settled) and 00-listen.wav (3 min from power-on)
 *   steady_test wav PRESET SEED SEC FILE [START]  a clip of one piece. SOLO=l|c|b|d in the environment: those parts only
 *   steady_test voice WHAT NOTE VEL SEC FILE    one sound alone (en_dbg_play)
 *   steady_test songs | theory | levels | bench */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "steady.h"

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
static struct { int tick, root, type; uint16_t pcs, sc; } chs[8];
static int nchs;
static long n_all[L_N + 1], n_out[L_N + 1], n_ct[L_N + 1], n_clash, n_bars, n_ev, most_ev;
static int lo_n[L_N + 1], hi_n[L_N + 1];
static const char *const LANE[L_N] = {"bass", "dbl", "chop", "piano", "bub", "organ", "sax", "bone", "vox", "kick", "stick", "hat", "fill", "keys"};
static const char *const DRN[] = {"x", "t", "T", "K", "h", "o", "s", "C"};
static void nname(int n, char *b) { sprintf(b, "%s%u", EN_NOTE_NAME[(unsigned)n % 12u], (unsigned)(n & 127) / 12u - 1u); }
static int pitched(int l) { return l <= L_VOX || l == L_N; }
static const char *only;                         /* "lines": these sections, one line a bar */
static void line_bar(void)
{
    static const int SHOW[5] = {L_ORGAN, L_SAX, L_BONE, L_VOX, L_BASS};
    char cn[16];
    int i, j, k;
    printf("%c%d", secn, sib + 1);
    for (i = 0; i < nchs; i++) {
        en_chord_name(chs[i].root, chs[i].type, cn);
        printf("%s%s", i ? "-" : " ", cn);
    }
    for (k = 0; k < 5; k++) {
        int last = -1, any = 0;
        for (i = 0; i < nnt; i++)
            any |= nt[i].lane == SHOW[k];
        if (!any)
            continue;
        printf("  %s:", LANE[SHOW[k]]);
        for (j = 0; j < 48; j++)
            for (i = 0; i < nnt; i++)
                if (nt[i].lane == SHOW[k] && nt[i].tick == j) {
                    nname(nt[i].note, cn);
                    if (last == j)
                        printf("/%s", cn);
                    else
                        printf(" %d:%s", j, cn);
                    last = j;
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
    most_ev = nnt > most_ev ? nnt : most_ev;
    for (i = 0; i < nnt; i++) {
        int c = 0;
        if (!pitched(nt[i].lane))
            continue;
        for (j = 1; j < nchs; j++)
            if (nt[i].tick >= chs[j].tick || (chs[j].tick - nt[i].tick <= 6 && nt[i].tick + nt[i].dur > chs[j].tick + 3))
                c = j;                           /* (pushed ahead of a change: the next chord's) */
        l = nt[i].lane;
        if (getenv("HIGH") && ((l == L_SAX && nt[i].note > 77) || (l == L_BONE && nt[i].note > 72)))
            printf("   ^ %s in %s %c%d: %s %d\n", en_song_title(en_song), EN_NOTE_NAME[en_key], secn, sib + 1, LANE[l], nt[i].note);
        n_all[l]++;
        lo_n[l] = !lo_n[l] || nt[i].note < lo_n[l] ? nt[i].note : lo_n[l];
        hi_n[l] = nt[i].note > hi_n[l] ? nt[i].note : hi_n[l];
        n_out[l] += !(chs[c].sc >> (nt[i].note % 12) & 1u);
        n_ct[l] += chs[c].pcs >> (nt[i].note % 12) & 1u;
        for (j = 0; j < i; j++) {                /* two long notes a semitone (or a minor ninth) apart */
            int a = nt[i].tick > nt[j].tick ? nt[i].tick : nt[j].tick, d = abs(nt[i].note - nt[j].note);
            int e1 = nt[i].tick + nt[i].dur, e2 = nt[j].tick + nt[j].dur, e = e1 < e2 ? e1 : e2;
            if (pitched(nt[j].lane) && (d == 1 || d == 13) && e - a >= 9) {
                n_clash++;
                if (getenv("CLASH")) {
                    char a1[16], b1[16];
                    nname(nt[i].note, a1), nname(nt[j].note, b1);
                    printf("   ! %s %c%d: %s %s against %s %s at %d\n", en_song_title(en_song), secn, sib + 1, LANE[l % L_N], a1, LANE[nt[j].lane % L_N], b1, a);
                }
            }
        }
    }
    if (only && strchr(only, secn))
        line_bar();
    if (printing && cur_bar >= first_bar) {
        printf("bar %d  %c%d %s ", cur_bar, secn, sib + 1, en_lead_name(en_who));
        for (i = 0; i < nchs; i++) {
            en_chord_name(chs[i].root, chs[i].type, cn);
            printf(" %s", cn);
        }
        printf("\n");
        for (l = 0; l < L_N; l++) {
            char cell[16][40];
            int any = 0;
            memset(cell, 0, sizeof cell);
            for (i = 0; i < nnt; i++)
                if (nt[i].lane == l) {
                    char b[16];
                    int k = nt[i].tick / 3;
                    any = 1;
                    if (pitched(l))
                        nname(nt[i].note, b);
                    else
                        sprintf(b, "%s", DRN[nt[i].note]);
                    if (strlen(cell[k]) + strlen(b) < 30) {
                        if (cell[k][0])
                            strcat(cell[k], "/");
                        strcat(cell[k], b);
                    }
                }
            if (!any)
                continue;
            printf("  %-5s|", LANE[l]);
            for (i = 0; i < 16; i++)
                printf("%-7s%s", cell[i][0] ? cell[i] : ".", i % 4 == 3 ? "|" : "");
            printf("\n");
        }
    }
    nnt = 0;
}
static void dbg_chord(int bar, int tick, int root, int type, uint16_t pcs, uint16_t scale, int section, int ib)
{
    if (bar != cur_bar) {
        end_bar();
        cur_bar = bar;
        nchs = 0;
    }
    secn = section, sib = ib;
    if (nchs < 8)
        chs[nchs].tick = tick, chs[nchs].root = root, chs[nchs].type = type, chs[nchs].pcs = pcs, chs[nchs++].sc = scale;
}
static void dbg_note(int bar, int tick, int lane, int note, float vel, int dur, int x)
{
    (void)bar;
    n_ev++;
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
static int dump(int st, uint32_t seed, int bars, int first)
{
    stats_t s = {0};
    uint32_t t0;
    en_dbg_note = dbg_note, en_dbg_chord = dbg_chord;
    printing = 1, first_bar = first;
    start(st, seed);
    run(0.1, &s);
    t0 = en_tracks_played;
    printf("%s, seed %u: \"%s\" in %s%s, %d beats a minute, %u s\n", en_style_name(st), seed, en_song_title(en_song),
           EN_NOTE_NAME[en_key], en_minor ? " minor" : "", en_bpm, en_track_len_ms / 1000u);
    while (cur_bar < first + bars && en_tracks_played == t0)
        run(0.1, &s);
    return 0;
}

static const char *const LINE[LN_N] = {"intro", "intro bass", "verse", "verse, again", "verse bass", "answers", "chorus", "chorus bass", "behind", "solo 1", "solo 2"};
static int is_bass(int l) { return l == LN_INB || l == LN_BA || l == LN_BB; }
/* the written lines against their chords: notes on a strong beat (or a quarter and longer) outside them, and the ranges */
static int songs(int show)
{
    int t, p, i, n, far = 0;
    for (t = 0; t < en_nsongs(); t++) {
        int blo = 99, bhi = -99, k;
        for (p = 0; p < LN_N; p++) {
            int on, du, se, lo = 99, hi = -99, bad = 0;
            uint16_t pcs;
            n = en_song_note(t, p, 0, &on, &du, &se, &pcs);
            if (show)
                printf("%-22s %-12s %3d notes:", en_song_title(t), LINE[p], n);
            for (i = 0; i < n; i++) {
                en_song_note(t, p, i, &on, &du, &se, &pcs);
                lo = se < lo ? se : lo, hi = se > hi ? se : hi;
                if (!(pcs >> ((se + 36) % 12) & 1u) && (on % 24 == 0 || du >= 12)) {
                    bad++;
                    if (show)
                        printf(" [bar %d tick %d: %s]", on / 48 + 1, on % 48, EN_NOTE_NAME[(se + 36) % 12]);
                }
            }
            if (is_bass(p))
                blo = lo < blo ? lo : blo, bhi = hi > bhi ? hi : bhi;
            far += bad;
            CHECK(bad <= 2, "%s, %s: %d strong notes outside the chord", en_song_title(t), LINE[p], bad);
            CHECK(hi - lo <= 20, "%s, %s: too wide (%d)", en_song_title(t), LINE[p], hi - lo);
            if (show)
                printf("  range %d..%d\n", lo, hi);
        }
        for (k = 0; k < 3; k++) {                /* the bass in each of its keys: a low E or over, and not too high */
            int o = 28 - blo + ((en_song_key(t, k) - 28 + blo) % 12 + 12) % 12;
            if (show)
                printf("   in %s: bass %d..%d\n", EN_NOTE_NAME[en_song_key(t, k)], o + blo, o + bhi);
            CHECK(o + blo <= 35 && o + bhi <= 53, "%s in %s: the bass runs %d..%d", en_song_title(t), EN_NOTE_NAME[en_song_key(t, k)], o + blo, o + bhi);
        }
    }
    return far;
}
static void theory(void)
{
    stats_t s = {0};
    int i, k, l;
    en_dbg_note = dbg_note, en_dbg_chord = dbg_chord;
    for (i = 0; i < EN_NSTYLES; i++)
        for (k = 0; k < 3; k++) {
            start(i, 100u + (uint32_t)k * 77u);
            run(170.0, &s);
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
    printf("%ld bars, %ld long semitone clashes, at most %ld notes a bar\n", n_bars, n_clash, most_ev);
}
static void forms(void)
{
    int i, k;
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t s = {0};
        printf("%s\n", en_style_name(i));
        start(i, 9u);
        for (k = 0; k < 6; k++) {
            char last = 0;
            uint32_t n0;
            run(0.1, &s);
            n0 = en_tracks_played;
            printf("  %-22s %s%-6s %3u s  ", en_song_title(en_song), EN_NOTE_NAME[en_key], en_minor ? " minor" : "", en_track_len_ms / 1000u);
            while (en_tracks_played == n0 && en_phase != PH_GAP) {
                if ((char)en_section != last)
                    printf(" %c:%.5s", last = (char)en_section, en_lead_name(en_who));
                run(1.0, &s);
            }
            printf("\n");
            while (en_phase == PH_GAP)
                run(0.1, &s);
        }
    }
}

static void style_file(int i, char *name)        /* a file name: spaces to dashes, no apostrophes */
{
    const char *s = en_style_name(i);
    for (; *s; s++)
        if (*s != '\'')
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
    sprintf(path, "%s/00-listen.wav", dir);
    wav_open(path);
    if (!wav)
        return 1;
    start(0, 11u);
    clip(180.0, 2.0, &s);
    wav_close();
    for (i = 0; i < EN_NSTYLES; i++) {
        style_file(i, nm);
        sprintf(path, "%s/%02d-%s.wav", dir, i + 1, nm);
        start(i, 21u + (uint32_t)i);
        run(0.5, &s);
        while (en_section != 'A' && en_section != 'B')
            run(0.05, &s);
        run(4.0 * 240.0 / en_bpm, &s);           /* (from the middle of the first verse into what follows it) */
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
    en_set(P_MLEAD, strchr(e, 'l') ? 30 : 0);
    en_set(P_MCHOP, strchr(e, 'c') ? 30 : 0);
    en_set(P_MBASS, strchr(e, 'b') ? 30 : 0);
    en_set(P_MDRUM, strchr(e, 'd') ? 30 : 0);
}
static void levels(void)
{
    int i, k, only_ = getenv("PRESET") ? atoi(getenv("PRESET")) : -1;
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t s = {0};
        double part[4];
        if (only_ >= 0 && i != only_)
            continue;
        lev_n = lev_hot = 0;
        for (k = 0; k < 4; k++) {
            start(i, 7u + (uint32_t)k * 13u);
            run(75.0, &s);
        }
        printf("%-16s rms %6.1f dB  peak %6.2f dBFS  held down %4.1f%%  voices %2u", en_style_name(i), rms(&s), db(s.peak),
               100.0 * lev_hot / lev_n, s.maxv);
        for (k = 0; k < 4; k++) {
            stats_t t = {0}, w = {0};
            int j;
            start(i, 20u);
            for (j = 0; j < 4; j++)
                en_set(P_MLEAD + j, j == k ? 30 : 0);
            en_set(P_ROOM, 0), en_set(P_SPRING, 0);
            run(20.0, &w);
            run(50.0, &t);
            part[k] = rms(&t);
        }
        printf("   lead %6.1f chops %6.1f bass %6.1f drums %6.1f\n", part[0], part[1], part[2], part[3]);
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
    if (argc > 3 && !strcmp(argv[1], "lines")) {
        stats_t s = {0};
        en_dbg_note = dbg_note, en_dbg_chord = dbg_chord;
        only = argc > 4 ? argv[4] : "JIATBSE";
        if (getenv("SONG"))
            en_force_song = atoi(getenv("SONG"));
        start(atoi(argv[2]), (uint32_t)atoi(argv[3]));
        run(0.2, &s);
        printf("## %s %s: %s in %s%s %d, %us\n", en_style_name(atoi(argv[2])), argv[3], en_song_title(en_song), EN_NOTE_NAME[en_key],
               en_minor ? " minor" : "", en_bpm, en_track_len_ms / 1000u);
        for (k = (int)en_tracks_played; (int)en_tracks_played == k && en_phase != PH_GAP;)
            run(0.1, &s);
        end_bar();
        return 0;
    }
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 5 && !strcmp(argv[1], "wav")) {
        stats_t s = {0};
        if (getenv("SONG"))
            en_force_song = atoi(getenv("SONG"));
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
    if (argc > 6 && !strcmp(argv[1], "voice")) {
        stats_t s = {0};
        en_init();
        en_play(0);
        en_set(P_ROOM, 0), en_set(P_SPRING, 0);
        run(0.1, &s);
        wav_open(argv[6]);
        en_dbg_play(atoi(argv[2]), atoi(argv[3]), (float)atof(argv[4]), (float)atof(argv[5]));
        run(atof(argv[5]) + 0.6, &s);
        wav_close();
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "songs"))
        return k = en_check_songs(), printf("%d badly written, %d strong notes outside\n", k, songs(1)), 0;
    if (argc > 1 && !strcmp(argv[1], "theory"))
        return theory(), 0;
    if (argc > 1 && !strcmp(argv[1], "forms"))
        return forms(), 0;
    if (argc > 1 && !strcmp(argv[1], "levels"))
        return levels(), 0;
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench(), 0;

    k = en_check_songs();                        /* the written music */
    CHECK(k == 0, "%d badly written lines", k);
    songs(0);
    for (i = 0; i < en_nsongs(); i++) {
        CHECK(strlen(en_song_title(i)) <= 22, "title too long: %s", en_song_title(i));
        for (k = 0; k < i; k++)
            CHECK(strcmp(en_song_title(i), en_song_title(k)), "title twice: %s", en_song_title(i));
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
    {                                            /* the output turned up full: still clean */
        stats_t s = {0};
        start(10, 2u);
        for (k = P_MLEAD; k <= P_MDRUM; k++)
            en_set(k, 36);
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
        start(1, 8u);
        en_set(P_MLEAD + k, 0);
        run(40.0, &s);
        for (j = 0; j < 4; j++)
            CHECK(j == k ? en_part_peak[j] < 1e-4f : en_part_peak[j] > 1e-5f, "part %d off: part %d at %.5f", k, j,
                  (double)en_part_peak[j]);
        start(1, 8u);
        for (j = 0; j < 4; j++)
            en_set(P_MLEAD + j, 0);
        run(2.0, &s);
        run(20.0, &t);
        CHECK(t.peak < 1e-4, "all off: %.1f dB", db(t.peak));
    }
    for (k = 1; k < 4; k++) {                    /* Lead: the one asked for has every tune */
        stats_t s = {0};
        long a[3], want = k - 1;
        memset(n_all, 0, sizeof n_all);
        en_dbg_note = dbg_note, en_dbg_chord = dbg_chord;
        start(0, 31u);
        en_set(P_LEAD, k);
        en_set(P_ANS, 0), en_set(P_BUB, 0);
        run(1.0, &s);
        while (en_section != 'B') {
            run(1.0, &s);
            CHECK(en_who == want, "Lead %d: %s", k, en_lead_name(en_who));
        }
        a[0] = n_all[L_ORGAN], a[1] = n_all[L_SAX], a[2] = n_all[L_BONE];
        for (i = 0; i < 3; i++)
            CHECK(i == want ? a[i] > 10 : a[i] == 0, "Lead %d: %ld notes by %s", k, a[i], en_lead_name(i));
        cur_bar = -1, nnt = 0;
        en_dbg_note = 0, en_dbg_chord = 0;
    }
    {                                            /* eight power-ons of each preset: no two alike */
        for (i = 0; i < EN_NSTYLES; i++) {
            uint32_t h[8];
            int j;
            for (k = 0; k < 8; k++) {
                stats_t s = {0};
                start(i, en_track_rand(0x524B5331u, (uint32_t)k + 1u));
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
        for (k = 0; k < 6; k++) {
            run(1.0, &s);
            CHECK(!seen[en_song], "a song came round early: %s", en_song_title(en_song));
            seen[en_song] = 1;
            en_skip();
            run(3.0, &s);
        }
    }
    {                                            /* the playing against its chords, every preset */
        static const int TUNE[3] = {L_ORGAN, L_SAX, L_BONE};
        memset(n_all, 0, sizeof n_all), memset(n_out, 0, sizeof n_out), memset(n_ct, 0, sizeof n_ct);
        n_bars = n_clash = most_ev = 0;
        theory();
        CHECK(n_out[L_BASS] == 0 || n_out[L_BASS] < n_all[L_BASS] / 50, "the bass: %ld notes outside the key", n_out[L_BASS]);
        CHECK(n_ct[L_CHOP] == n_all[L_CHOP] && n_ct[L_BUB] == n_all[L_BUB], "the chops or the bubble off the chord");
        for (i = 0; i < 3; i++)
            CHECK(n_ct[TUNE[i]] * 100 > n_all[TUNE[i]] * 70, "%s: %ld of %ld on the chord", LANE[TUNE[i]], n_ct[TUNE[i]], n_all[TUNE[i]]);
        CHECK(n_clash * 40 < n_bars, "%ld semitone clashes in %ld bars", n_clash, n_bars);
        CHECK(most_ev < 220, "%ld notes in a bar", most_ev);   /* (the queue holds 256) */
    }
    printf(fails ? "%d FAILED\n" : "steady: all checks passed\n", fails);
    return fails ? 1 : 0;
}

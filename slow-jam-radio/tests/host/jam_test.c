/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW JAM RADIO: ashtonwallen, 2027 */
/* The instrument on the host (jam.c is built into this file, so that one voice can be played by itself): the written
 * material (every bar adds up, nothing grinds on a strong beat) and the render (every preset makes sound, nothing is
 * NaN, the peaks stay under -1 dBFS over long runs, songs move on, each part of the mix goes off, a skip works, resting
 * is silent, the keys play along, repeat holds).
 *   jam_test                        the checks
 *   jam_test songs                  the written songs: ranges, and long notes that rub against their chord
 *   jam_test dump PRESET SEED [D [T]]   what a song plays, bar by bar (the drums with D = 1; song T)
 *   jam_test demos DIR              the demo clips: NN-<Preset>.wav (20 s) and 00-listen.wav (3 min)
 *   jam_test wav PRESET SEED SEC FILE [PART [FROM]]   a song (PART 0..3: that part of the mix alone, -1 all; FROM seconds in)
 *   jam_test levels [SEC]           each preset's loudness, and each part's
 *   jam_test voice WHAT FILE        one voice by itself: talk saw round ooh clean wah nylon glass tine dark warm strings
 *                                   oohs sub synth bround kit0..kit4
 *   jam_test bench                  the render's cost, ns a frame */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "../../app/dsp/jam.c"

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

static void t_style(int i)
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
static int master = 4096;
static void run(double sec, stats_t *s)
{
    static int32_t buf[512];
    uint32_t b, nb = (uint32_t)(sec * 44100.0 / 256.0), j;
    for (b = 0; b < nb; b++) {
        en_render(buf, 256, (uint32_t)master);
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

/* ---- the dump: what each bar plays */
static const char *const ROLE[R_N] = {"lead", "  bk", "gtr", "keys", "pad", "bass", "drums", "TUNE(keys)"};
static char rl[R_N][1024], head[512];
static int d_bar = -1, show_drums;
static void nname(int n, char *b) { sprintf(b, "%s%d", EN_NOTE_NAME[n % 12], n / 12 - 1); }
static void flush_bar(void)
{
    int i;
    if (d_bar >= 0) {
        printf("%3d %s\n", d_bar + 1, head);
        for (i = 0; i < R_N; i++)
            if (rl[i][0] && (i != R_DRUM || show_drums))
                printf("      %-5s%s\n", ROLE[i], rl[i]);
    }
    for (i = 0; i < R_N; i++)
        rl[i][0] = 0;
    head[0] = 0;
}
static void newbar(int bar)
{
    if (bar != d_bar) {
        flush_bar();
        d_bar = bar;
    }
}
static void app(char *to, size_t cap, const char *t)
{
    if (strlen(to) + strlen(t) < cap - 1)
        strcat(to, t);
}
static void dbg_note(int bar, int tick, int note, float vel, int role, int len)
{
    char t[64], nn[24];
    (void)vel;
    newbar(bar);
    if (role == R_DRUM) {
        sprintf(t, " %c%d", note, tick / 6);
    } else {
        nname(note, nn);
        sprintf(t, " %s@%.3g/%.3g", nn, tick / 6.0, len / 6.0);
    }
    app(rl[role], sizeof rl[role], t);
}
static void dbg_chord(int bar, int tick, const char *name, const int *n, int root, int bass)
{
    char t[96], nn[24];
    int i;
    newbar(bar);
    sprintf(t, "  [%s%s%s%s @%d:", EN_NOTE_NAME[root], name, bass != root ? "/" : "", bass != root ? EN_NOTE_NAME[bass] : "", tick / 6);
    app(head, sizeof head, t);
    for (i = 0; i < 4; i++) {
        nname(n[i], nn);
        sprintf(t, " %s", nn);
        app(head, sizeof head, t);
    }
    app(head, sizeof head, "]");
}
static void dbg_mark(int bar, int sec, int secbar, const char *what)
{
    char t[64];
    (void)secbar;
    newbar(bar);
    sprintf(t, "<%s%s%s> ", en_section_name(sec), what[0] ? ": " : "", what);
    app(head, sizeof head, t);
}
static int dump(int st, uint32_t seed)
{
    stats_t a = {0};
    uint32_t tp0;
    en_dbg_fast = 1;
    en_dbg_note = dbg_note;
    en_dbg_chord = dbg_chord;
    en_dbg_mark = dbg_mark;
    en_init();
    t_style(st);
    en_track(0, seed);
    en_play(1);
    run(0.02, &a);
    printf("# %s: '%s', %s %s, %d bpm, %d sections\n# %s\n", en_style_name(st), en_title(en_tune), EN_NOTE_NAME[en_key],
           en_mode_name(en_mode), en_bpm, en_nsec, en_plan_text());
    tp0 = en_tracks_played;
    while (en_tracks_played == tp0)
        run(0.25, &a);
    flush_bar();
    printf("# peak %.1f dB, max voices %u\n", db(a.peak), (unsigned)a.maxv);
    return 0;
}

/* ---- read for clashes: what sounds together (tune, guitar, keys, chord) */
typedef struct {
    int t, e, n, role;
} cn_t;
static cn_t cn[512];
static int cn_n, cl_bar = -1, cl_bad, cl_notes, cl_say, cl_lo = 200, cl_hi;
static uint16_t cl_pcs[8];
static int cl_at[8], cl_nc;
static char cl_what[64];
static void cl_close(void)
{
    int i, j;
    for (i = 0; i < cn_n; i++) {
        const cn_t *a = &cn[i];
        int c = cl_nc - 1, beat = en_nstep == 12 ? 18 : 24;
        if (a->role != R_LEAD && a->role != R_GTR && a->role != R_TUNEK)
            continue;
        cl_notes++;
        while (c > 0 && cl_at[c] > a->t)
            c--;
        if (a->e - a->t >= beat && a->t % beat == 0 && !(cl_pcs[c] >> (a->n % 12) & 1) && (cl_pcs[c] >> ((a->n + 11) % 12) & 1)) {
            if (cl_say)
                printf("   %s bar %d tick %d: %s %s%d a semitone over the chord\n", cl_what, cl_bar + 1, a->t, ROLE[a->role], EN_NOTE_NAME[a->n % 12], a->n / 12 - 1);
            cl_bad++;
        }
        for (j = 0; j < cn_n; j++) {
            const cn_t *b = &cn[j];
            int o = (a->e < b->e ? a->e : b->e) - (a->t > b->t ? a->t : b->t), d = abs(a->n - b->n);
            if (j == i || b->role == R_BASS || b->role == R_DRUM || b->role == R_PAD || o < 12 || d != 1 || (b->role == a->role && a->role == R_LEAD))
                continue;
            if (cl_say)
                printf("   %s bar %d tick %d: %s %s%d against %s %s%d for %d\n", cl_what, cl_bar + 1, a->t, ROLE[a->role], EN_NOTE_NAME[a->n % 12], a->n / 12 - 1,
                       ROLE[b->role], EN_NOTE_NAME[b->n % 12], b->n / 12 - 1, o);
            if (a->t % beat == 0 && o >= beat)
                cl_bad++;
        }
    }
    cn_n = cl_nc = 0;
}
static void cl_note(int bar, int tick, int note, float vel, int role, int len)
{
    (void)vel;
    if (bar != cl_bar) {
        cl_close();
        cl_bar = bar;
    }
    if (role == R_LEAD) {
        cl_lo = note < cl_lo ? note : cl_lo;
        cl_hi = note > cl_hi ? note : cl_hi;
    }
    if (cn_n < 512 && role != R_DRUM)
        cn[cn_n].t = tick, cn[cn_n].e = tick + len, cn[cn_n].n = note, cn[cn_n++].role = role;
}
static void cl_chord(int bar, int tick, const char *name, const int *n, int root, int bass)
{
    int i;
    (void)name, (void)bass;
    if (bar != cl_bar) {
        cl_close();
        cl_bar = bar;
    }
    if (cl_nc < 8) {
        cl_at[cl_nc] = tick;
        cl_pcs[cl_nc] = (uint16_t)(1u << root);
        for (i = 0; i < 4; i++)
            cl_pcs[cl_nc] |= (uint16_t)(1u << (n[i] % 12));
        cl_nc++;
    }
}

static void fname(int i, char *name)
{
    const char *sn_ = en_style_name(i);
    int j = 0, k;
    for (k = 0; sn_[k] && j < 63; k++)
        if (sn_[k] != '\'')
            name[j++] = sn_[k] == ' ' ? '-' : sn_[k];
    name[j] = 0;
}
#define DEMO_SEED 0x534A0000u
static int demos(const char *dir)
{
    char path[512], name[64];
    int i;
    stats_t a = {0};
    for (i = 0; i < EN_NSTYLES; i++) {
        en_init();
        t_style(i);
        en_force_tune(STYLES[i].songs[0]);       /* each preset's own song, from the end of the build into the chorus */
        en_track(0, DEMO_SEED + (uint32_t)i * 7919u);
        en_play(1);
        run(0.02, &a);
        while (en_section != S_BUILD || en_bar < 2)
            run(0.1, &a);
        fname(i, name);
        snprintf(path, sizeof path, "%s/%02d-%s.wav", dir, i + 1, name);
        wav_open(path);
        run(20.01, &a);
        wav_close();
        printf("%s (%s, %s)\n", path, en_title(en_tune), en_plan_text());
    }
    en_force_tune(-1);
    snprintf(path, sizeof path, "%s/00-listen.wav", dir);
    en_init();
    t_style(0);
    en_force_tune(STYLES[0].songs[0]);
    en_track(0, 0x534A5247u);
    en_play(1);
    wav_open(path);
    run(180.01, &a);
    wav_close();
    printf("%s (%s, %s; peak %.1f dB)\n", path, en_title(en_tune), en_plan_text(), db(a.peak));
    return 0;
}

static double cpu(void)
{
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static int bench(void)
{
    double worst = 0.0;
    int k, r;
    for (k = 0; k < EN_NSTYLES; k++) {
        double best = 1e9;
        stats_t a = {0};
        en_init();
        t_style(k);
        en_force_form(3);
        en_play(1);
        run(0.1, &a);
        while (en_section != S_CHORUS)           /* its fullest part */
            run(0.5, &a);
        for (r = 0; r < 5; r++) {                /* the quickest of a few stretches: the machine's other work left out */
            static int32_t buf[512];
            int b, nb = 44100 * 5 / 256;
            double t0 = cpu(), ns;
            for (b = 0; b < nb; b++)
                en_render(buf, 256, 4096);
            ns = (cpu() - t0) / ((double)nb * 256.0) * 1e9;
            if (ns < best)
                best = ns;
        }
        printf("%-16s %.1f ns/frame\n", en_style_name(k), best);
        if (best > worst)
            worst = best;
    }
    en_force_form(-1);
    printf("SLOW JAM RADIO, busiest: %.1f ns/frame\n", worst);
    return 0;
}

/* ---- one voice alone */
static int voice(const char *what, const char *path)
{
    static const char *const LD[] = {"talk", "saw", "round", "ooh"}, *const GT[] = {"clean", "wah", "nylon"}, *const EP[] = {"glass", "tine", "dark"};
    static const char *const PD[] = {"warm", "strings", "oohs"}, *const BS[] = {"sub", "synth", "bround"};
    static const int8_t TUNE[] = {67, 72, 74, 76, 74, 72, 69, 67}, CH[4] = {55, 59, 62, 67}, LICK[] = {64, 67, 69, 72, 76, 74, 72, 69};
    static const float LEN[] = {0.4f, 0.4f, 0.4f, 1.6f, 0.3f, 0.3f, 0.6f, 2.0f};
    stats_t a = {0};
    int i, k;
    en_init();
    t_style(0);
    en_set(P_ECHO, 0), en_set(P_ROOM, 0);
    run(0.05, &a);
    quiet();
    wav_open(path);
    for (i = 0; i < 4; i++)
        if (!strcmp(what, LD[i])) {
            for (k = 0; k < 8; k++) {
                lead_on(0, i, TUNE[k] - (i == 0 ? 5 : 0), 0.5f + 0.05f * (float)k, (int32_t)(LEN[k] * 44100.0f), k == 1 || k == 3 ? LF_SLIDE : 0, k * 3);
                run(LEN[k], &a);
            }
            run(0.5, &a);
        }
    for (i = 0; i < 3; i++) {
        if (!strcmp(what, GT[i])) {
            gtr_kind = i;
            for (k = 0; k < 8; k++) {
                gtr_on(0, LICK[k], 0.5f + 0.06f * (float)k, (int32_t)(0.3f * 44100.0f), k == 4);
                run(k == 7 ? 2.0 : 0.3, &a);
            }
        }
        if (!strcmp(what, EP[i])) {
            static const float V[4] = {0.35f, 0.55f, 0.75f, 0.95f};
            ep_i = i;
            for (k = 0; k < 4; k++) {            /* single notes, soft to hard, then the chord */
                key_on(60, V[k], 44100, 0);
                run(1.2, &a);
            }
            for (k = 0; k < 4; k++)
                key_on(CH[k], 0.55f, 44100 * 2, 0);
            run(3.0, &a);
        }
        if (!strcmp(what, PD[i])) {
            pad_i = i;
            for (k = 0; k < 4; k++)
                pad_on(CH[k], 0.8f, 0);
            run(3.0, &a);
            pads_lift(0);
            run(1.5, &a);
        }
        if (!strcmp(what, BS[i])) {
            static const int8_t B[] = {33, 33, 38, 31, 36, 29}, SL[] = {0, 0, 1, 0, 1, 0};
            bass_i = i;
            for (k = 0; k < 6; k++) {
                bass_on(B[k], 0.85f, (int32_t)(0.82f * 44100.0f), SL[k]);
                run(0.8, &a);
            }
        }
    }
    if (!strncmp(what, "kit", 3)) {
        static const char C[] = "KSKScgxoxxtshlw";
        kit_i = atoi(what + 3);
        for (k = 0; C[k]; k++) {
            drum_on(C[k], 0.9f, 8000);
            run(C[k] == 'w' ? 2.5 : 0.7, &a);
        }
    }
    wav_close();
    printf("%-8s peak %6.1f rms %6.1f\n", what, db(a.peak), rms(&a));
    return 0;
}

int main(int argc, char **argv)
{
    int i;
    char t[32];
    if (argc > 3 && !strcmp(argv[1], "dump")) {
        if (argc > 5)
            en_force_tune(atoi(argv[5]));
        show_drums = argc > 4 && atoi(argv[4]);
        return dump(atoi(argv[2]), (uint32_t)strtoul(argv[3], 0, 0));
    }
    if (argc > 2 && !strcmp(argv[1], "demos"))
        return demos(argv[2]);
    if (argc > 1 && !strcmp(argv[1], "bench"))
        return bench();
    if (argc > 3 && !strcmp(argv[1], "voice"))
        return voice(argv[2], argv[3]);
    if (argc > 5 && !strcmp(argv[1], "wav")) {
        stats_t a = {0};
        int k, solo = argc > 6 ? atoi(argv[6]) : -1;
        en_init();
        t_style(atoi(argv[2]));
        for (k = 0; k < 4 && solo >= 0; k++)
            if (k != solo)
                en_set(P_MLEAD + k, MIX_OFF);
        en_track(0, (uint32_t)strtoul(argv[3], 0, 0));
        en_play(1);
        if (argc > 7)
            run(atof(argv[7]), &a);
        memset(&a, 0, sizeof a);
        wav_open(argv[5]);
        run(atof(argv[4]), &a);
        wav_close();
        printf("%s: peak %.1f dB rms %.1f dB\n", en_plan_text(), db(a.peak), rms(&a));
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "levels")) {
        double sec = argc > 2 ? atof(argv[2]) : 420.0;
        int only = argc > 3 ? atoi(argv[3]) : -1;
        for (i = 0; i < EN_NSTYLES; i++) {
            int k;
            stats_t a = {0};
            if (only >= 0 && i % 4 != only)
                continue;
            en_init();
            t_style(i);
            en_track(0, 77u);
            en_play(1);
            en_dbg_gr = en_dbg_n = 0.0;
            run(sec, &a);
            printf("%-16s all %6.1f peak %5.1f held %4.1f |", en_style_name(i), rms(&a), db(a.peak), db(en_dbg_gr / en_dbg_n));
            for (k = 0; k < 4; k++) {            /* each part by itself */
                stats_t s = {0};
                int q_;
                en_init();
                t_style(i);
                for (q_ = 0; q_ < 4; q_++)
                    if (q_ != k)
                        en_set(P_MLEAD + q_, MIX_OFF);
                en_track(0, 77u);
                en_play(1);
                run(sec, &s);
                printf(" %s %6.1f", en_param_info(P_MLEAD + k)->name, rms(&s));
            }
            printf("\n");
            fflush(stdout);
        }
        return 0;
    }
    cl_say = argc > 1 && !strcmp(argv[1], "songs");
    /* the written material */
    i = en_check_tunes(cl_say);
    CHECK(i == 0, "%d faults in the written bars", i);
    en_dbg_fast = 1;
    en_dbg_note = cl_note;
    en_dbg_chord = cl_chord;
    for (i = 0; i < en_ntunes(); i++) {
        stats_t a = {0};
        uint32_t tp;
        en_force_tune(i);
        en_force_form(9);                        /* (every section, the last chorus among them) */
        en_init();
        t_style(0);
        en_track(0, 3u);
        en_play(1);
        run(0.02, &a);
        cl_bar = -1, cn_n = cl_nc = 0;
        cl_lo = 200, cl_hi = 0;
        snprintf(cl_what, sizeof cl_what, "%s (%s %s)", en_title(i), EN_NOTE_NAME[en_key], en_mode_name(en_mode));
        tp = en_tracks_played;
        while (en_tracks_played == tp)
            run(0.5, &a);
        cl_close();
        CHECK(cl_lo >= 48 && cl_hi <= 84, "%s: the tune goes from %d to %d", en_title(i), cl_lo, cl_hi);
        CHECK(strlen(en_title(i)) <= 20, "title %s too long", en_title(i));
    }
    en_force_tune(-1);
    en_force_form(-1);
    en_dbg_note = 0;
    en_dbg_chord = 0;
    en_dbg_fast = 0;
    printf("the songs: %d notes read, %d clashes on a strong beat, %d events lost\n", cl_notes, cl_bad, en_dbg_lost);
    CHECK(cl_bad == 0, "%d clashes on a strong beat (jam_test songs)", cl_bad);
    CHECK(en_dbg_lost == 0, "%d events had no room", en_dbg_lost);
    if (cl_say)
        return fails != 0;
    /* the recipes */
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        int k;
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "preset %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 15, "preset name %s too long", en_style_name(i));
    }
    for (i = 0; i < P_NPARAMS; i++) {
        en_param_text(i, en_param_info(i)->hi, t);
        CHECK(strlen(t) > 0 && strlen(t) < 12, "param %d's text", i);
    }
    /* every preset: sound within seconds, bounded over a long run, songs move on */
    for (i = 0; i < EN_NSTYLES; i++) {
        stats_t a = {0}, b = {0};
        uint32_t tr0;
        en_init();
        t_style(i);
        en_set(P_LENGTH, 0);
        en_track((uint32_t)i * 10u, 0xC0FFEEu + (uint32_t)i);
        en_play(1);
        run(60.0, &a);
        tr0 = en_tracks_played;
        run(480.0, &b);
        printf("%-16s first minute rms %5.1f dB peak %5.1f dB; next 8 min peak %5.1f dB, rms %5.1f dB, songs %u, "
               "voices %u\n",
               en_style_name(i), rms(&a), db(a.peak), db(b.peak), rms(&b), (unsigned)(en_tracks_played - tr0),
               (unsigned)(a.maxv > b.maxv ? a.maxv : b.maxv));
        CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", en_style_name(i));
        CHECK(rms(&a) > -32.0, "%s: too quiet", en_style_name(i));
        CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: peaks over -1 dBFS", en_style_name(i));
        CHECK(en_tracks_played - tr0 >= 2, "%s: songs did not move on", en_style_name(i));
    }
    /* the mix: every part is heard alone, and with all four off there is nothing */
    for (i = 0; i < 5; i++) {
        stats_t a = {0};
        int k;
        en_init();
        t_style(0);
        for (k = 0; k < 4; k++)
            if (k != i)
                en_set(P_MLEAD + k, MIX_OFF);
        en_play(1);
        run(2.0, &a);
        memset(&a, 0, sizeof a);
        run(60.0, &a);
        printf("mix, %s alone: rms %.1f dB\n", i < 4 ? en_param_info(P_MLEAD + i)->name : "nothing", rms(&a));
        CHECK(i < 4 ? rms(&a) > -45.0 : db(a.peak) < -90.0, "mix %d: %.1f", i, rms(&a));
    }
    /* the extremes: everything up, then down */
    {
        stats_t a = {0};
        int k;
        en_init();
        t_style(2);
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->hi);
        for (k = P_MLEAD; k <= P_MDRUMS; k++)
            en_set(k, 6);
        en_play(1);
        run(300.0, &a);
        printf("everything up: peak %.1f dB rms %.1f dB\n", db(a.peak), rms(&a));
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything up: peak %.1f", db(a.peak));
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        memset(&a, 0, sizeof a);
        run(120.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything down");
        printf("everything down: peak %.1f dB\n", db(a.peak));
    }
    /* a skip: the next song within a few seconds */
    {
        stats_t a = {0};
        uint32_t no;
        en_init();
        t_style(0);
        en_play(1);
        run(20.0, &a);
        no = en_track_no;
        en_skip();
        run(4.0, &a);
        CHECK(en_track_no == no + 1, "skip: song %u -> %u", (unsigned)no, (unsigned)en_track_no);
        memset(&a, 0, sizeof a);
        run(10.0, &a);
        CHECK(rms(&a) > -45.0, "after a skip: %.1f dB", rms(&a));
    }
    /* resting: silence within a few seconds; the keys still play */
    {
        stats_t a = {0}, b = {0};
        en_init();
        t_style(3);
        en_play(1);
        run(30.0, &a);
        en_play(0);
        run(8.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -60.0, "resting: %.1f dB", db(b.peak));
        for (i = 0; i < 4; i++) {                /* each of the keys' sounds */
            en_set(P_KEYS, i);
            en_note(60, 100);
            memset(&b, 0, sizeof b);
            run(0.5, &b);
            CHECK(db(b.peak) > -40.0, "the keys while resting, sound %d: %.1f dB", i, db(b.peak));
            en_note(60, 0);
            run(1.0, &b);
        }
        en_play(1);
        memset(&b, 0, sizeof b);
        run(12.0, &b);
        CHECK(rms(&b) > -45.0, "playing again: %.1f dB", rms(&b));
    }
    /* repeat: the song goes on past its length */
    {
        stats_t a = {0};
        uint32_t no;
        en_init();
        t_style(2);
        en_set(P_LENGTH, 0);
        en_play(1);
        run(5.0, &a);
        no = en_track_no;
        en_repeat(1);
        run(400.0, &a);
        CHECK(en_track_no == no, "repeat: song %u -> %u", (unsigned)no, (unsigned)en_track_no);
        en_repeat(0);
        run(240.0, &a);
        CHECK(en_track_no > no, "repeat off: on to the next");
    }
    printf(fails ? "%d FAILED\n" : "all engine checks passed\n", fails);
    return fails ? 1 : 0;
}

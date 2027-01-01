/* SPDX-License-Identifier: MPL-2.0
 * ONE LONG NOTE: ashtonwallen, 2026 */
/* The checks (part of note_test.c). */
#include "material.h"

/* ---- what is written */
static int in_colour(int m, int h)
{
    return has(m, h) || (m == MO_PENT && h == 18) || (m == MO_MED && h == 16);
}
static int apart(int a, int b)                   /* held together: a whole tone apart or more, and a simple ratio */
{
    int lo = a < b ? a : b, hi = a < b ? b : a;
    return lo == hi || hi * 9 >= lo * 10;
}
static void written_check(void)
{
    static const char *const MN[MO_N] = {"pent", "fifths", "triad", "seventh", "high", "minor"};
    int i, k, j, m, r;
    for (i = 0; i < NTUNE; i++) {
        m = TUNES[i].mode;
        for (k = 0; k < 4; k++) {
            const phr_t *p = &TUNES[i].p[k];
            int sum = 0, last = p->h[p->n - 1];
            CHECK(p->n >= 3 && p->n <= 7, "tune %d phrase %d: %d notes", i, k, p->n);
            for (j = 0; j < p->n; j++) {
                int h = p->h[j];
                sum += p->d[j];
                CHECK(in_colour(m, h), "tune %d phrase %d: %d is not in %s", i, k, h, MN[m]);
                CHECK(p->d[j] >= 1, "tune %d phrase %d: a note with no length", i, k);
                CHECK(h != 11 || p->d[j] <= 3, "tune %d phrase %d: a long 11", i, k);
                CHECK(apart(h, p->under) || p->d[j] <= 2, "tune %d phrase %d: %d against %d held", i, k, h, p->under);
                CHECK(apart(h, duet_of(h)), "a duet's %d and %d", h, duet_of(h));
                if (j)
                    CHECK(h * 8 <= p->h[j - 1] * 13 && p->h[j - 1] * 8 <= h * 13, "tune %d phrase %d: a leap from %d to %d",
                          i, k, p->h[j - 1], h);
            }
            CHECK(last != 7 && last != 11, "tune %d phrase %d ends on %d", i, k, last);
            CHECK(p->d[p->n - 1] >= 6, "tune %d phrase %d: its last note is short", i, k);
            CHECK(sum >= 12 && sum <= 21, "tune %d phrase %d: %d half beats", i, k, sum);
        }
    }
    for (m = 0; m < MO_N; m++) {
        for (r = 0; r < NROW; r++) {
            for (j = 0; j < 7 && LIGHTS[m][r][j]; j++)
                CHECK(in_colour(m, LIGHTS[m][r][j]), "lights %s %d: %d", MN[m], r, LIGHTS[m][r][j]);
            CHECK(j >= 3, "lights %s %d: only %d", MN[m], r, j);
            for (j = 0; j < 6 && PAIRS[m][r][j][0]; j++) {
                int a = PAIRS[m][r][j][0], b = PAIRS[m][r][j][1];
                CHECK(in_colour(m, a) && in_colour(m, b) && a < b && apart(a, b), "pairs %s %d: %d and %d", MN[m], r, a, b);
            }
            CHECK(j >= 3, "pairs %s %d: only %d", MN[m], r, j);
        }
        for (r = 0; r < NWIDE; r++)
            for (j = 0; j < 3; j++) {
                CHECK(in_colour(m, WIDES[m][r][j]), "wide %s %d: %d", MN[m], r, WIDES[m][r][j]);
                CHECK(!j || apart(WIDES[m][r][j - 1], WIDES[m][r][j]), "wide %s %d", MN[m], r);
            }
        for (r = 0; r < NCELL; r++)
            for (j = 0; j < 5 && CELLS[m][r][j]; j++)
                CHECK(in_colour(m, CELLS[m][r][j]) || CELLS[m][r][j] == 16, "cell %s %d: %d", MN[m], r, CELLS[m][r][j]);
        for (r = 0; r < (int)(sizeof CASC / sizeof CASC[0]); r++) {
            int n = 0;
            for (j = 0; CASC[r][j]; j++)
                n += has(m, CASC[r][j]);
            CHECK(n >= 4, "cascade %d has %d notes in %s", r, n, MN[m]);
        }
    }
    for (r = 0; r < NROUTE; r++)                 /* every step of every round, both ways: an overtone in common */
        for (k = 0; k < ROUTES[r].n; k++) {
            const uint8_t *a = ROUTES[r].r[k], *b = ROUTES[r].r[(k + 1) % ROUTES[r].n];
            int h, ok = 0;
            for (h = 4; h <= 12; h++) {
                int num = h * a[0] * b[1], den = a[1] * b[0];
                ok |= num % den == 0 && num / den <= 12 && num / den >= 3;
            }
            CHECK(ok, "round %d step %d: nothing in common", r, k);
        }
}

/* ---- the turns, as they come */
static int t_n, t_hi;
static void ck_turn(float f0, float f1, int h, int h2)
{
    double c = 1200.0 * log2((double)f1 * h2 / ((double)f0 * h));
    t_n++;
    t_hi = h > t_hi ? h : t_hi;
    CHECK(fabs(c) < 0.5, "a turn from %.2f to %.2f: its shared overtone is %.2f cents off", (double)f0, (double)f1, c);
    CHECK(h >= 4 && h <= 12 && h2 >= 3 && h2 <= 12, "a turn by %d -> %d", h, h2);
    CHECK(f1 > f0 * 0.6f && f1 < f0 * 1.6f, "a turn from %.1f to %.1f", (double)f0, (double)f1);
}
static uint32_t op_h;
static void op_note(char s, char k, int h, float t, float len, float v)
{
    (void)v, (void)len;
    op_h = (op_h ^ (uint32_t)(h + k * 64 + s * 8192 + (int)(t * 2.0f) % 64 * 1048576)) * 16777619u;
}

/* half-second levels: how far down the quietest goes, how much they and the brightness move */
typedef struct {
    double lo, hi, blo, bhi;
} mv_t;
static void move(double sec, mv_t *m, stats_t *tot)
{
    static int32_t buf[512];
    int w, b, j, nw = (int)(sec * 2.0);
    m->lo = m->blo = 1e9;
    m->hi = m->bhi = -1e9;
    for (w = 0; w < nw; w++) {
        double e = 0.0, d = 0.0, pl = 0.0, l, br;
        for (b = 0; b < 86; b++) {
            en_render(buf, 256, 4096);
            for (j = 0; j < 512; j += 2) {
                double v = (double)buf[j] / 8388608.0, r = (double)buf[j + 1] / 8388608.0;
                e += v * v + r * r;
                d += (v - pl) * (v - pl);
                pl = v;
                tot->peak = fabs(v) > tot->peak ? fabs(v) : tot->peak;
                tot->peak = fabs(r) > tot->peak ? fabs(r) : tot->peak;
                tot->nan += v != v;
                tot->sum2 += v * v + r * r;
                tot->n += 2;
            }
        }
        l = 10.0 * log10(e / (86.0 * 512.0) + 1e-12);
        br = 10.0 * log10(d / (e + 1e-12) + 1e-12);
        m->lo = l < m->lo ? l : m->lo;
        m->hi = l > m->hi ? l : m->hi;
        m->blo = br < m->blo ? br : m->blo;
        m->bhi = br > m->bhi ? br : m->bhi;
    }
}

static double preset_check(int i)                /* returns its level over a long run */
{
    stats_t a = {0}, b = {0}, c = {0};
    mv_t m1, m2;
    uint32_t t0, h[8];
    const char *n = en_style_name(i);
    int k, j;
    start(i, 0xC0FFEEu + (uint32_t)i, 0, 0);
    run(4.0, &a);
    run(56.0, &a);
    CHECK(rms_db(&a) > -34.0, "%s: a quiet first minute (%.1f dB)", n, rms_db(&a));
    t_n = 0;
    en_dbg_turn = ck_turn;
    t0 = en_turns;
    move(1560.0, &m1, &b);
    printf("%-16s first minute rms %5.1f dB; 26 min: rms %5.1f dB, peak %5.1f dB, quietest half second %5.1f dB, turns %u\n", n,
           rms_db(&a), rms_db(&b), db(b.peak), m1.lo, (unsigned)(en_turns - t0));
    CHECK(a.nan == 0 && b.nan == 0, "%s: NaN", n);
    CHECK(db(a.peak) < -1.0 && db(b.peak) < -1.0, "%s: a peak of %.1f dB", n, db(b.peak));
    CHECK(en_turns - t0 >= 3, "%s: only %u turns", n, (unsigned)(en_turns - t0));
    CHECK(m1.lo > -42.0, "%s: the note stopped (%.1f dB)", n, m1.lo);
    /* the ground alone never stands still */
    start(i, 3u, 0, 2);
    mix_all(MIX_OFF);
    en_set(P_GROUND, 0);
    run(8.0, &c);
    move(60.0, &m2, &c);
    printf("%-16s ground alone: level moves %.1f dB, brightness %.1f dB, quietest %.1f dB\n", n, m2.hi - m2.lo, m2.bhi - m2.blo,
           m2.lo);
    CHECK(m2.hi - m2.lo > 1.5 && m2.bhi - m2.blo > 1.5, "%s: the ground stands still", n);
    CHECK(m2.lo > -44.0, "%s: the ground alone stops (%.1f dB)", n, m2.lo);
    /* eight power-ons: each its own, each heard at once */
    for (k = 0; k < 8; k++) {
        stats_t o = {0};
        start(i, 1000u + (uint32_t)k * 7u, 1, 2);
        op_h = 2166136261u;
        en_dbg_note = op_note;
        run(4.0, &o);
        op_h = (op_h ^ (uint32_t)(en_f0 * 100.0f)) * 16777619u;
        h[k] = op_h;
        CHECK(db(o.peak) > -30.0, "%s seed %d: opens too quietly (%.1f dB)", n, k, db(o.peak));
        for (j = 0; j < k; j++)
            CHECK(h[k] != h[j], "%s: power-ons %d and %d open the same", n, j, k);
    }
    /* each part alone sounds; all off is silent, the room too */
    for (k = P_GROUND; k < P_ROOM; k++) {
        stats_t o = {0};
        int none = k == P_SHIM && i == 7;        /* (No Wolves Here has no shimmer of its own) */
        start(i, 9u, 1, 2);
        mix_all(MIX_OFF);
        en_set(k, 0);
        run(90.0, &o);
        CHECK(none || db(o.peak) > -48.0, "%s: %s alone is silent (%.1f dB)", n, en_param_info(k)->name, db(o.peak));
    }
    {
        stats_t o = {0};
        start(i, 9u, 1, 2);
        run(5.0, &o);
        mix_all(MIX_OFF);
        run(30.0, &o);
        memset(&o, 0, sizeof o);
        run(20.0, &o);
        CHECK(db(o.peak) < -84.0, "%s: every part off, peak %.1f dB", n, db(o.peak));
    }
    return rms_db(&b);
}

static int checks(void)
{
    int i, k;
    char t[40];
    double lo = 1e9, hi = -1e9;
    setvbuf(stdout, 0, _IOLBF, 0);
    for (i = 0; i < EN_NSTYLES; i++) {
        int16_t p[P_NPARAMS];
        const char *a = en_dbg_arc(i);
        en_style_recipe(i, p);
        for (k = 0; k < P_NSTYLE; k++)
            CHECK(p[k] >= en_param_info(k)->lo && p[k] <= en_param_info(k)->hi, "preset %d param %d", i, k);
        CHECK(strlen(en_style_name(i)) <= 16, "preset name %s too long", en_style_name(i));
        CHECK(strlen(a) == 12 && strspn(a, "glphsSwc") == 12, "preset %d: arc %s", i, a);
        for (k = 0; k < i; k++)
            CHECK(strcmp(en_style_name(i), en_style_name(k)), "two presets named %s", en_style_name(i));
    }
    for (i = 0; i < P_NPARAMS; i++) {
        const en_param_t *p = en_param_info(i);
        int v;
        for (v = p->lo; v <= p->hi; v++) {
            en_param_text(i, v, t);
            CHECK(strlen(t) > 0 && strlen(t) < 12, "param %d value %d: '%s'", i, v, t);
        }
    }
    CHECK(en_mix_gain(MIX_OFF) == 0.0f && fabs((double)en_mix_gain(0) - 1.0) < 1e-3 && en_mix_gain(6) > 1.9f, "mix gains");
    written_check();
    printf("written material: %s\n", fails ? "see above" : "ok");
    /* the presets, four at a time */
    for (i = 0; i < EN_NSTYLES; i += 4) {
        int fd[4][2], n = EN_NSTYLES - i < 4 ? EN_NSTYLES - i : 4;
        fflush(stdout);
        for (k = 0; k < n; k++) {
            if (pipe(fd[k]))
                return 2;
            if (fork() == 0) {
                double r[2];
                fails = 0;
                r[0] = preset_check(i + k);
                r[1] = fails;
                fflush(stdout);
                _exit(write(fd[k][1], r, sizeof r) != (ssize_t)sizeof r);
            }
            close(fd[k][1]);
        }
        for (k = 0; k < n; k++) {
            double r[2];
            if (read(fd[k][0], r, sizeof r) != (ssize_t)sizeof r) {
                CHECK(0, "%s: the check died", en_style_name(i + k));
                continue;
            }
            fails += (int)r[1];
            lo = r[0] < lo ? r[0] : lo;
            hi = r[0] > hi ? r[0] : hi;
            close(fd[k][0]);
        }
        while (wait(0) > 0)
            ;
    }
    printf("presets' levels within %.1f dB\n", hi - lo);
    CHECK(hi - lo < 4.0, "presets %.1f dB apart", hi - lo);
    /* everything up (the mix at +6 dB too), then down */
    for (i = 0; i < 2; i++) {
        stats_t a = {0};
        start(i ? 11 : 9, 3u, 1, 0);
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->hi);
        mix_all(6);
        for (k = 0; k < 4; k++)                  /* a chord on the keys as well */
            en_key(4 + k * 2, 127);
        run(300.0, &a);
        printf("everything up: peak %.1f dB rms %.1f dB partials %u\n", db(a.peak), rms_db(&a), a.maxv);
        CHECK(a.nan == 0 && db(a.peak) < -1.0, "everything up: peak %.1f", db(a.peak));
        for (k = 0; k < 4; k++)
            en_key(4 + k * 2, 0);
        for (k = 0; k < P_NSTYLE; k++)
            en_set(k, en_param_info(k)->lo);
        mix_all(0);
        memset(&a, 0, sizeof a);
        run(120.0, &a);
        CHECK(a.nan == 0 && db(a.peak) < -1.0 && db(a.peak) > -40.0, "everything down: %.1f", db(a.peak));
    }
    /* the next ground when asked: under way at once, done within a minute; holding holds */
    {
        stats_t a = {0};
        uint32_t t0;
        float f;
        start(0, 1u, 0, 2);
        run(30.0, &a);
        f = en_f0;
        t0 = en_turns;
        en_turn();
        run(3.0, &a);
        CHECK(en_scene == SC_TURN, "a turn asked for has not begun");
        run(55.0, &a);
        CHECK(en_turns == t0 + 1 && fabs((double)(en_f0 - f)) > 1.0, "a turn asked for: %u done, %.1f -> %.1f Hz",
              (unsigned)(en_turns - t0), (double)f, (double)en_f0);
        start(3, 1u, 0, 0);
        en_hold(1);
        t0 = en_turns;
        run(1200.0, &a);
        CHECK(en_turns == t0, "held, and it turned");
        en_hold(0);
        run(240.0, &a);
        CHECK(en_turns > t0, "let go, and it did not turn");
    }
    /* resting: silence; playing again: sound. A change of preset: another ground in a couple of seconds */
    {
        stats_t a = {0}, b = {0};
        start(10, 1u, 1, 2);
        run(25.0, &a);
        en_play(0);
        run(9.0, &a);
        run(2.0, &b);
        CHECK(db(b.peak) < -66.0, "rested: peak %.1f dB", db(b.peak));
        en_play(1);
        memset(&b, 0, sizeof b);
        run(8.0, &b);
        CHECK(rms_db(&b) > -34.0, "resumed: rms %.1f", rms_db(&b));
        style(5);
        run(3.5, &b);
        CHECK(en_f0 > 80.0f, "another preset: still on %.1f Hz", (double)en_f0);
    }
    /* the keys, alone: each harmonic sounds and goes */
    for (i = 1; i <= 16; i += 3) {
        stats_t a = {0};
        en_init();
        en_play(0);
        run(3.0, &a);
        memset(&a, 0, sizeof a);
        en_key(i, 100);
        run(0.8, &a);
        en_key(i, 0);
        CHECK(db(a.peak) > -38.0, "key %d: peak %.1f dB", i, db(a.peak));
        run(14.0, &a);
        memset(&a, 0, sizeof a);
        run(1.0, &a);
        CHECK(db(a.peak) < -60.0, "key %d let go: %.1f dB", i, db(a.peak));
    }
    printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * HIGHLIFE VERANDA: ashtonwallen, 2026 */
/* HIGHLIFE VERANDA's players (part of highlife.c): the piece planned (its tune, key, groove, sections), then each bar
 * composed a little ahead into events. Every bar is 48 ticks: sixteen steps of three, or twelve of four. */
#define BAR 48
typedef struct {
    int16_t t, du;                               /* ticks from the start */
    int8_t d, a, o;                              /* the digit (8: home, -1: a rest), its # b + -, octaves */
} tok_t;
static struct {
    int nn;
    uint8_t ch[8][2];                            /* each bar's chords, by halves */
    struct { int16_t t, du; int8_t n; } n[96];   /* the tune: semitones over its "1" */
} sec;
#define MAXS 40
static struct {
    int style, kind, six, ns, st;                /* steps a bar, ticks a step */
    const tune_t *tn;
    const groove_t *gr;
    int ti, key, home;
    int fam, off;                                /* the picking guitar's shapes, and the capo on them */
    int one_l, one_h, lb, hb, sb, mb;            /* the tune's "1" on the lead guitar and the horns; the ladders' feet */
    float spt;                                   /* samples a tick */
    char seq[MAXS];
    int nseq, is, ib, bar, ended;
    int na, nb_, ng;                             /* how many As, Bs and choruses so far */
    const phr_t *m, *m2, *top, *cad;             /* this chorus's phrases, and its form */
    const char *form, *riff[2];
    int ans[2], last;                            /* the section's answers; the last phrase note */
    int ngap, swap, intro;
    uint32_t used[6];                            /* what this piece has played: phrases, high ones, closes, forms, riffs, answers */
} pc;
static uint32_t bag[EN_NSTYLES];                 /* which of a preset's tunes have been played */
static uint8_t bag_last[EN_NSTYLES], bag_key[EN_NSTYLES];

static uint16_t rot(uint16_t iv, int r)          /* intervals on a root: pitch classes */
{
    uint32_t m = (uint32_t)iv << ((r % 12 + 12) % 12);
    return (uint16_t)((m | m >> 12) & 0xFFFu);
}
static uint16_t ch_pcs(int c) { return rot(CH[c].iv, pc.key + CH[c].root); }
static uint16_t ch_scale(int c)                  /* the key's scale with the chord's altered note in */
{
    uint16_t sc = 0xAB5u;
    if (CH[c].in >= 0)
        sc = (uint16_t)((sc | 1u << CH[c].in) & ~(1u << CH[c].out));
    return rot(sc, pc.key);
}
static int lad(int c, int k, int foot)           /* the ladder: the chord's own notes upward from foot */
{
    uint16_t m = rot(CH[c].tri, pc.key + CH[c].root);
    int p = foot;
    for (;; p++)
        if ((m >> (p % 12) & 1u) && !k--)
            return p;
}
static int foot(int p, int lo)                   /* a pitch class into the octave from lo */
{
    return lo + ((p - lo) % 12 + 12) % 12;
}
static int nextto(int c, int p, int dir)         /* the scale's note beside p */
{
    uint16_t sc = ch_scale(c);
    do
        p += dir;
    while (!(sc >> (p % 12) & 1u));
    return p;
}
static int under(int c, int p)                   /* the second voice: the chord's next note down, or a third in passing */
{
    uint16_t m = ch_pcs(c);
    int q_;
    if (m >> (p % 12) & 1u)
        for (q_ = p - 3; q_ >= p - 9; q_--)
            if (m >> (q_ % 12) & 1u)
                return q_;
    return nextto(c, nextto(c, p, -1), -1);
}

static int parse_chord(const char **s)
{
    const char *p = *s;
    char t[6];
    int n = 0, i;
    while (*p == ' ')
        p++;
    while (*p && *p != ' ' && *p != '|') {
        if (n < 5)
            t[n++] = *p;
        p++;
    }
    t[n] = 0;
    *s = p;
    for (i = 0; i < C_N; i++) {
        int k = 0;
        while (CH[i].tok[k] && CH[i].tok[k] == t[k])
            k++;
        if (!CH[i].tok[k] && !t[k])
            return i;
    }
    return -1;
}
static int read_chords(const char *s)            /* eight bars of chords into sec: 0 if all is well */
{
    int b = 0, bad = 0;
    while (*s && b < 8) {
        int c = parse_chord(&s), c2;
        bad |= c < 0;
        c2 = c;
        while (*s == ' ')
            s++;
        if (*s && *s != '|')
            c2 = parse_chord(&s), bad |= c2 < 0;
        sec.ch[b][0] = (uint8_t)(c < 0 ? 0 : c);
        sec.ch[b][1] = (uint8_t)(c2 < 0 ? 0 : c2);
        b++;
        if (*s == '|')
            s++;
    }
    return bad | (b != 8 || *s ? 2 : 0);
}
/* a written line into tokens; *err: 0 if every bar is full and every token known */
static int read_line(const char *s, int six, tok_t *o, int max, int len, int *err)
{
    int n = 0, b = 0, t = 0, bad = 0;
    const int E = six ? 4 : 6;
    while (*s) {
        int d, a = 0, oc = 0, du;
        if (*s == ' ') {
            s++;
            continue;
        }
        if (*s == '|') {
            b++, s++;
            bad |= t != b * BAR ? 4 : 0;
            continue;
        }
        if (*s == '#' || *s == 'b')
            a = *s++ == '#' ? 1 : -1;
        if (*s == 'r')
            d = -1, s++;
        else if (*s == 'R')
            d = 8, s++;
        else {
            d = *s++ - '0';
            if (d < 0 || d > 7) {
                bad |= 8;
                break;
            }
            if (*s == ',' || *s == '\'')
                oc = *s++ == ',' ? -1 : 1;
            else if (*s == '+' || *s == '-')
                a = *s++ == '+' ? 1 : -1;
        }
        du = *s == 's' ? E / 2 : *s == 'e' ? E : *s == 'q' ? 2 * E : *s == 'h' ? 4 * E : *s == 'w' ? 8 * E : 0;
        if (!du) {
            bad |= 16;
            break;
        }
        if (*++s == '.')
            du += du / 2, s++;
        if (n < max) {
            o[n].t = (int16_t)t, o[n].du = (int16_t)du, o[n].d = (int8_t)d, o[n].a = (int8_t)a, o[n].o = (int8_t)oc;
            n++;
        } else
            bad |= 32;
        t += du;
    }
    *err = bad | (t != len ? 64 : 0);
    return n;
}
static int read_tune(const tune_t *t, int b)     /* a tune (or its chorus) into sec */
{
    static const int8_t DEG[7] = {0, 2, 4, 5, 7, 9, 11};
    static tok_t tk[120];
    int bad = read_chords(b ? t->chb : t->cha), n, i, e;
    n = read_line(b ? t->b : t->a, t->six, tk, NA(tk), 8 * BAR, &e);
    sec.nn = 0;
    for (i = 0; i < n; i++)
        if (tk[i].d >= 1 && sec.nn < NA(sec.n)) {
            sec.n[sec.nn].t = tk[i].t, sec.n[sec.nn].du = tk[i].du;
            sec.n[sec.nn++].n = (int8_t)(DEG[tk[i].d - 1] + tk[i].a + 12 * tk[i].o);
        }
    return bad | e;
}

/* the chord under a note: the one sounding as it starts, or, pushed ahead of a change and held over it, the next */
static int chord_at(int t, int du)
{
    int b = (t / 24 + 1) * 24;
    if (b - t <= (pc.six ? 8 : 6) && t + du > b + 3)
        t = b;
    return t >= 8 * BAR ? pc.home : sec.ch[t / BAR][t % BAR >= 24];
}

/* the bar's time: samples from its start to a tick, every second sixteenth leaning late (Sway) */
static float bar_rit;
static int32_t at_tick(float t)
{
    float s = pf(P_SWAY);
    if (pc.six) {                                /* (in twelve-eight the beat's third eighth) */
        float b = fm_floorf(t * (1.0f / 12.0f)) * 12.0f, u = t - b;
        t = b + (u < 8.0f ? u * (8.0f + s) * 0.125f : 8.0f + s + (u - 8.0f) * (4.0f - s) * 0.25f);
    } else {
        float b = fm_floorf(t * (1.0f / 6.0f)) * 6.0f, u = t - b;
        t = b + (u < 3.0f ? u * (3.0f + s) * (1.0f / 3.0f) : 3.0f + s + (u - 3.0f) * (3.0f - s) * (1.0f / 3.0f));
    }
    return (int32_t)((t + bar_rit * t * t * (1.0f / (2.0f * (float)BAR))) * pc.spt);
}
static int32_t hum(float ms) { return (int32_t)((frand() * 2.0f - 1.0f) * ms * 44.1f); }
static int32_t ms_s(float ms) { return (int32_t)(ms * 44.1f); }
static float loud(float x)                       /* loudness: x 0..1 the music's level here, Dynamics how far it goes */
{
    float d = pf(P_DYN), lo = 0.42f - 0.22f * d, hi = lo + 0.2f + 0.45f * d;
    return fm_clampf(lo + (hi - lo) * x, 0.05f, 1.0f) * (0.95f + 0.1f * frand());
}
static void dbg(int t, int lane, int note, float vel, int du, int x)
{
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.bar, t, lane, note, vel, du, x);
#else
    (void)t, (void)lane, (void)note, (void)vel, (void)du, (void)x;
#endif
}
static int len_ms(int32_t g) { return (int)((float)g * (1000.0f / EN_SR)); }

/* ------------------------------------------------------------ guitars --- */
static void guitar(int t, float du, int chan, int note, float vel, int lane, int tone, int from, float pan, int x, int32_t ex,
                   int ring)
{
    int32_t a = at_tick((float)t), g = at_tick((float)t + du) - a;
    ev_t *e = sched(E_STR, a + ex);
    dbg(t, lane, note, vel, (int)du, x);
    if (!e)
        return;
    e->gate = ring ? -1 : g < 1400 ? 1400 : g;
    e->note = (uint8_t)note, e->vel = vel, e->chan = (uint8_t)chan, e->tone = (uint8_t)tone;
    e->from = (int8_t)from, e->pan = pan, e->lane = (uint8_t)lane, e->x = (uint8_t)x, e->lms = (uint16_t)len_ms(g);
}
static void pick_bar(int b, float x)             /* thumb and fingers, each on its string of the chord's shape */
{
    const char *th = pc.gr->th + ((b ^ pc.swap) & 1) * pc.ns, *fi = pc.gr->fi + ((b ^ pc.swap) & 1) * pc.ns;
    int i, steel = !guitar_t, set = pc.six ? 2 : fi[0] == 'c';
    if ((b & 3) == 3 && pc.gr != &GROOVES[G_RING] && pc.gr != &GROOVES[G_POLISH] && pc.gr != &GROOVES[G_SWAY] &&
        pc.gr != &GROOVES[G_SWEET] && trand() < 0.55f)
        fi = TURN[set][tirand(3)];
    for (i = 0; i < pc.ns; i++) {
        int t = i * pc.st, c = chord_at(b * BAR + t, pc.st), s, n;
        const uint8_t *sh = SHAPE[pc.fam][c];
        if (th[i] != '.') {
            s = th[i] == 't';
            n = sh[s] + pc.off;
            guitar(t, (float)(pc.st * 4), s, n, loud(x) * (i == 0 ? 0.62f : 0.55f), L_PICK, TN_PICK, 0, -0.42f, s, hum(2.0f), steel);
        }
        if (fi[i] != '.') {
            s = fi[i] - 'a' + 2;
            n = sh[s] + pc.off;
            guitar(t, (float)(pc.st * 4), s > 4 ? 4 : s, n, loud(x) * (fi[i] >= 'c' ? 0.74f : 0.62f), L_PICK, TN_PICK, 0, -0.42f, s,
                   hum(2.5f), steel);
        }
    }
}
static void mute_bar(int b, float x)             /* the chop: three strings stopped by the palm, down then up */
{
    const char *mu = pc.gr->mu + (b & 1) * pc.ns;
    int i, k;
    for (i = 0; i < pc.ns; i++)
        if (mu[i] != '.') {
            int t = i * pc.st, c = chord_at(b * BAR + t, pc.st);
            for (k = 0; k < 3; k++)
                guitar(t, (float)pc.st * 0.9f, 10 + k, lad(c, k, pc.mb), loud(x) * (k == 2 ? 0.66f : 0.55f),
                       L_MUTE, mu[i] == 'o' ? TN_OPEN : TN_MUTE, 0, 0.58f, k, ms_s(2.0f + 4.0f * (float)(i & 1 ? 2 - k : k)) + hum(2.0f), 0);
            for (k = 1; k < 3 && ev_n >= 3; k++)
                evq[ev_n - k].lane = L_N;        /* (one mark on the cloth for the three) */
        }
}
/* a note of a lead line, with what sounds under it. who 0: the lead guitar, 1: the other one, answering */
static void lead(int t, int du, int c, int p, int h, float vel, int who, int slide)
{
    float lv = (float)par[P_LEAD] * (1.0f / 60.0f), pan = who ? -0.20f : 0.34f;
    int ch = who ? 8 : 6, from = 0, q_ = 0;
    int32_t ex = ms_s(6.0f) + hum(3.0f);
    if (lv <= 0.0f)
        return;
    while (p > 91)
        p -= 12;
    if (h)
        q_ = under(c, p);
    if (h == 2)
        q_ = under(c, q_);
    if (slide && trand() < pf(P_SLIDE) * 0.5f)
        from = -(p - nextto(c, p, -1));          /* (in from the scale's note below) */
    vel = fm_clampf(vel * (0.6f + 0.4f * lv), 0.05f, 1.0f);
    guitar(t, (float)du * 0.94f, ch, p, vel * lv / (0.6f + 0.4f * lv), L_LEAD, TN_LEAD, from, pan, who * 2, ex, 0);
    if (h)
        guitar(t, (float)du * 0.94f, ch + 1, q_, vel * 0.72f * lv / (0.6f + 0.4f * lv), L_LEAD, TN_LEAD, from, pan, who * 2 + 1,
               ex - ms_s(4.0f), 0);
}
static void tune_guitar(int b, int h, float x, int vary)
{
    int i;
    for (i = 0; i < sec.nn; i++) {
        int t = sec.n[i].t, du = sec.n[i].du, p, c, on = t - b * BAR, nx;
        if (on < 0 || on >= BAR)
            continue;
        p = pc.one_l + sec.n[i].n;
        c = chord_at(t, du);
        /* the second time round a third is sometimes filled in by step, as a player would */
        nx = i + 1 < sec.nn && sec.n[i + 1].t == t + du ? sec.n[i + 1].n - sec.n[i].n : 0;
        if (vary && !pc.six && du == 12 && (nx == 3 || nx == 4 || nx == -3 || nx == -4) && trand() < 0.4f) {
            int m = nextto(chord_at(t + 6, 6), p, nx > 0 ? 1 : -1);
            lead(on + 6, 6, chord_at(t + 6, 6), m, 0, loud(x) * 0.8f, 0, 0);
            du = 6;
        }
        lead(on, du, c, p, h && du >= (pc.six ? 4 : 3) ? h : 0, loud(x) * (on % 12 == 0 ? 1.0f : 0.92f), 0, du >= 12);
    }
}
static int home_near(int p)
{
    int h = (pc.key + CH[pc.home].root) % 12, k;
    for (k = 0; k < 7; k++) {
        if ((p - k) % 12 == h)
            return p - k;
        if ((p + k) % 12 == h)
            return p + k;
    }
    return p;
}
/* a phrase of the ladder: the tokens from tick t0 to t1 of it, played from tick at of this bar. on_horn: a horn has it */
static void phrase(const char *s, int h, int t0, int t1, int at, int len, int who, float x, int horn)
{
    static tok_t tk[48];
    int e, n = read_line(s, pc.six, tk, NA(tk), len, &e), i;
    for (i = 0; i < n; i++) {
        int on = tk[i].t - t0 + at, du = tk[i].du, t = pc.ib * BAR + on, c, p;
        float v;
        if (tk[i].d < 0 || tk[i].t < t0 || tk[i].t >= t1)
            continue;
        c = chord_at(t, du);
        if (tk[i].d == 8)
            p = home_near(pc.last), c = pc.home;
        else {
            p = lad(c, tk[i].d, !horn ? pc.lb : h ? pc.hb : pc.sb);
            if (tk[i].a)
                p = nextto(c, p, tk[i].a);
        }
        pc.last = p;
        v = loud(x) * (on % 12 == 0 ? 1.0f : 0.9f);
        if (!horn)
            lead(on, du, c, p, h && du >= (pc.six ? 4 : 6) ? h : 0, v, who, du >= 12);
        else {
            int k, q_ = p, nv = h ? sty(pc.style)->nhorn : 1;
            for (k = 0; k < nv; k++) {
                int32_t a = at_tick((float)on), g = at_tick((float)on + (float)du * (du <= 6 ? 0.72f : 0.88f)) - a;
                ev_t *ev = sched(E_HORN, a + ms_s(8.0f) + hum(3.0f));
                dbg(on, L_HORN, q_, v, du, k);
                if (ev) {
                    ev->chan = (uint8_t)(h ? k : 1), ev->note = (uint8_t)q_, ev->vel = v * (k ? 0.8f : 1.0f), ev->gate = g;
                    ev->lane = L_HORN, ev->x = (uint8_t)k, ev->lms = (uint16_t)len_ms(g);
                }
                q_ = under(c, q_);
            }
        }
    }
}
static void answer(int b, float x, int who)      /* in the tune's gap at the end of a bar, half a bar */
{
    int i, e = 0, t;
    if (par[P_ANS] <= 0)
        return;
    for (i = 0; i < sec.nn; i++)
        if (sec.n[i].t >= b * BAR && sec.n[i].t < (b + 1) * BAR)
            e = sec.n[i].t + sec.n[i].du - b * BAR;
    if (e > 24)
        return;
    for (t = e ? 24 : 0; t < BAR; t += 24) {
        const char *s = pc.six ? ANS6[pc.ans[pc.ngap & 1]] : ANS4[pc.ans[pc.ngap & 1]];
        if (trand() < 0.3f + 0.9f * pf(P_ANS))
            phrase(s, 1, 0, 24, t, 24, who, x, 0);
        pc.ngap++;
    }
}

/* --------------------------------------------------------------- bass --- */
static int bass_root(int c) { return 31 + (pc.key + CH[c].root - 7 + 24) % 12; }   /* G1 .. F#2 */
static void bass_bar(int b, float x)
{
    const char *s = (b & 3) == 3 ? pc.gr->bt : pc.gr->bs + (b & 1) * pc.ns;
    int i, k;
    for (i = 0; i < pc.ns; i++) {
        int t = i * pc.st, c = chord_at(b * BAR + t, pc.st), r = bass_root(c), p, du = 1;
        int32_t a, g;
        ev_t *e;
        float v;
        uint16_t m = ch_scale(c);
        if (s[i] == '.' || s[i] == '-')
            continue;
        for (k = i + 1; k < pc.ns && s[k] == '-'; k++)
            du++;
        switch (s[i]) {
        case '3': p = r + (CH[c].tri & 0x10u ? 4 : 3); break;
        case '5': p = r + 7; break;
        case '6': p = r + (m >> ((r + 9) % 12) & 1u ? 9 : 10); break;
        case '8': p = r + 12; break;
        case 'n': {
            int nx = chord_at((b + 1) * BAR, 1), rn = bass_root(nx);
            p = rn == r ? r + 7 : nextto(c, rn, rn < r ? 1 : -1);
            break;
        }
        default: p = r; break;
        }
        if (p > 50)
            p -= 12;
        v = loud(x) * (s[i] == '1' ? 1.0f : 0.88f);
        a = at_tick((float)t), g = at_tick((float)t + (float)(du * pc.st) * 0.9f) - a;
        dbg(t, L_BASS, p, v, du * pc.st, 0);
        if (!(e = sched(E_BASS, a + ms_s(3.0f) + hum(2.0f))))
            return;
        e->note = (uint8_t)p, e->vel = v, e->gate = g, e->lane = L_BASS, e->lms = (uint16_t)len_ms(g);
    }
}

/* --------------------------------------------------------- percussion --- */
static void hit(int t, int d, int lane, float v, int32_t ex)
{
    ev_t *e = sched(E_DRUM, at_tick((float)t) + ex);
    dbg(t, lane, d, v, 3, d);
    if (!e)
        return;
    e->note = (uint8_t)d, e->vel = fm_clampf(v, 0.0f, 1.0f), e->lane = (uint8_t)lane, e->x = (uint8_t)d, e->lms = 90;
}
enum { Y_PICK = 1, Y_MUTE = 2, Y_BASS = 4, Y_BELL = 8, Y_SHAK = 16, Y_CONG = 32, Y_KIT = 64, Y_ORG = 128 };
static void perc_bar(int b, int y, float x, int fill)
{
    int turn = !pc.six && b == 3 && pc.kind != KD_PALM && trand() < 0.5f;
    const groove_t *g = pc.gr;
    int i, o = (b & 1) * pc.ns, tm = sty(pc.style)->time;
    const char *co = fill ? (pc.six ? "..oo.soOsoOO" : "m.m.s.oom.osOsOO") : turn ? "m.m.s.oo..s.o.OO" : g->co + o;
    for (i = 0; i < pc.ns; i++) {
        int t = i * pc.st, beat = t % 12 == 0;
        char c;
        if ((y & Y_BELL) && (c = g->be[o + i]) != '.')
            hit(t, tm == 2 ? (c == 'L' ? D_BELL_L : D_BELL_H) : tm ? D_BOTTLE : D_CLAVE, L_BELL,
                loud(x) * (i == 0 ? 1.0f : 0.84f) * (tm == 2 ? 0.8f : 1.0f), hum(1.5f));
        if ((y & Y_SHAK) && (c = g->sh[o + i]) != '.')
            hit(t, D_SHAKER, L_SHAKER, loud(x) * (c == 'x' ? 0.95f : 0.52f), ms_s(1.0f) + hum(2.5f));
        if ((y & Y_CONG) && (c = co[i]) != '.')
            hit(t, c == 'O' ? D_CONGA_L : c == 'o' ? D_CONGA_H : c == 's' ? D_SLAP : D_MUTE, L_DRUM,
                loud(x) * (c == 'm' ? 0.6f : c == 's' ? 0.85f : 0.9f), ms_s(4.0f) + hum(3.0f));
        if (y & Y_KIT) {
            if (g->ki && g->ki[o + i] != '.')
                hit(t, D_KICK, L_DRUM, loud(x) * 0.8f, hum(1.5f));
            if (g->ha && (c = g->ha[o + i]) != '.')
                hit(t, c == 'o' ? D_OPEN : D_HAT, L_SHAKER, loud(x) * (beat ? 0.6f : 0.75f), hum(1.5f));
            if (g->st && g->st[o + i] != '.')
                hit(t, D_STICK, L_DRUM, loud(x) * 0.8f, hum(2.0f));
            if (fill && i >= pc.ns - 3 && pc.kind != KD_MODAL)
                hit(t, D_SNARE, L_DRUM, loud(x) * (0.45f + 0.18f * (float)(i - pc.ns + 3)), hum(2.0f));
        }
    }
}

/* ------------------------------------------------------ horns and organ --- */
static void tune_horns(int b, int nv, float x)
{
    int i, k;
    for (i = 0; i < sec.nn; i++) {
        int t = sec.n[i].t, du = sec.n[i].du, on = t - b * BAR, c, p;
        int32_t late = ms_s(8.0f) + hum(3.0f);
        float v;
        if (on < 0 || on >= BAR)
            continue;
        c = chord_at(t, du);
        p = pc.one_h + sec.n[i].n;
        v = loud(x) * (on % 12 == 0 ? 1.0f : 0.92f);
        for (k = 0; k < nv; k++) {
            int32_t a = at_tick((float)on), g = at_tick((float)on + (float)du * (du <= 6 ? 0.78f : 0.92f)) - a;
            ev_t *e = sched(E_HORN, a + late + ms_s(2.0f * (float)k));
            dbg(on, L_HORN, p, v, du, k);
            if (e) {
                e->chan = (uint8_t)k, e->note = (uint8_t)p, e->vel = v * (k == 0 ? 1.0f : 0.78f), e->gate = g;
                e->lane = L_HORN, e->x = (uint8_t)k, e->lms = (uint16_t)len_ms(g);
            }
            p = under(c, p);
        }
    }
}
static void organ_chord(int t, int c, float du, float v)
{
    int k;
    for (k = 1; k <= 3; k++) {
        int p = lad(c, k, 50);
        int32_t a = at_tick((float)t), g = at_tick((float)t + du) - a;
        ev_t *e = sched(E_ORGAN, a + ms_s(3.0f));
        dbg(t, L_ORGAN, p, v, (int)du, k);
        if (!e)
            return;
        e->note = (uint8_t)p, e->vel = v, e->gate = g, e->lane = L_ORGAN, e->x = (uint8_t)k, e->lms = (uint16_t)len_ms(g);
    }
}
static void organ_bar(int b, int hold, float x)
{
    const char *s = pc.gr->og;
    int i;
    if (hold || !s || s[0] == 'h') {
        int c0 = sec.ch[b][0], c1 = sec.ch[b][1];
        organ_chord(0, c0, c0 == c1 ? 47.0f : 23.5f, loud(x) * 0.62f);
        if (c1 != c0)
            organ_chord(24, c1, 23.5f, loud(x) * 0.6f);
        return;
    }
    for (i = 0; i < pc.ns; i++)
        if (s[(b & 1) * pc.ns + i] != '.')
            organ_chord(i * pc.st, chord_at(b * BAR + i * pc.st, pc.st), (float)pc.st * 0.8f, loud(x) * 0.85f);
}

/* -------------------------------------------------------- the close --- */
/* the last bar: everyone on the bell's own figure, then the home chord left to ring (palm-wine: one rolled chord) */
static void last_bar(void)
{
    static const int8_t H4[5] = {0, 9, 18, 30, 36}, H6[4] = {0, 8, 20, 36};
    const int8_t *h = pc.six ? H6 : H4;
    static const int8_t P2[2] = {0, 24};
    int nh = pc.six ? 4 : 5, i, k, full = par[P_FULL], palm = pc.kind == KD_PALM, p0 = 0;
    if (palm) {
        h = P2, nh = sec.ch[7][0] != pc.home ? 2 : 1;   /* (the V7 first, where the tune's last bar holds one) */
        p0 = nh == 2 ? 24 : 0;
    }
    for (i = 0; i < nh; i++) {
        int t = h[i], p, last = i == nh - 1, c = last ? pc.home : i == nh - 2 ? C_V7 : chord_at(7 * BAR + t, 3);
        const uint8_t *sh;
        float v = loud(0.8f) * (last ? 1.0f : 0.9f), du = last ? 36.0f : palm ? 22.0f : 5.0f;
        int32_t a = at_tick((float)t), g;
        ev_t *e;
        if (pc.home != C_I && c == C_V7 && i == nh - 2)
            c = C_V;
        sh = SHAPE[pc.fam][c];
        for (k = 0; k < 5; k++)
            guitar(t, du, k, sh[k] + pc.off, v * 0.7f, L_PICK, TN_PICK, 0, -0.42f, k,
                   ms_s((float)k * (palm ? 46.0f : 9.0f)), last);
        g = at_tick((float)t + du) - a;
        if ((e = sched(E_BASS, a)))
            e->note = (uint8_t)bass_root(c), e->vel = v, e->gate = last ? g * 2 : g, e->lane = L_BASS, e->lms = (uint16_t)len_ms(g);
        dbg(t, L_BASS, bass_root(c), v, (int)du, 0);
        if (palm)
            continue;
        lead(t, last ? 46 : 5, c, lad(c, 3, pc.lb), 1, v * 0.9f, 0, 0);
        hit(t, sty(pc.style)->time == 2 ? D_BELL_H : sty(pc.style)->time ? D_BOTTLE : D_CLAVE, L_BELL, v, 0);
        hit(t, last ? D_CONGA_L : D_SLAP, L_DRUM, v, 0);
        if (last)
            hit(t, D_KICK, L_DRUM, v, 0), hit(t, D_OPEN, L_SHAKER, v, 0);
        for (k = 0, p = foot(pc.key + CH[pc.home].root, 70); !(ch_pcs(c) >> (p % 12) & 1u); p--)
            ;                                    /* the horns: the home note on top, the chord's nearest under it before */
        for (; k < sty(pc.style)->nhorn; k++, p = under(c, p)) {
            if (!(e = sched(E_HORN, a + ms_s(4.0f))))
                break;
            g = at_tick((float)t + (last ? 20.0f : 5.0f)) - a;
            dbg(t, L_HORN, p, v, (int)du, k);
            e->chan = (uint8_t)k, e->note = (uint8_t)p, e->vel = v * (k ? 0.85f : 1.0f), e->gate = g, e->lane = L_HORN;
            e->x = (uint8_t)k, e->lms = (uint16_t)len_ms(g);
        }
        if (sty(pc.style)->organ && full >= 30)
            organ_chord(t, c, last ? 40.0f : 5.0f, v * 0.7f);
    }
    if (palm)                                    /* and its top three strings again, high */
        for (k = 0; k < 3; k++)
            guitar(p0 ? 36 : 24, 12.0f, 6 + k, lad(pc.home, 2 + k, pc.lb), loud(0.45f) * 0.8f, L_LEAD, TN_LEAD, 0, 0.3f, k & 1,
                   ms_s(90.0f * (float)k), 1);
}

/* ------------------------------------------------------------ planning --- */
static void tempo_set(void)
{
    en_bpm = (uint8_t)par[P_TEMPO];
    pc.spt = EN_SR * 60.0f / ((float)par[P_TEMPO] * 12.0f);
}
/* who plays in bar b of this section: the group gathers, thins for the break, and comes back. Fullness says how many:
 * a palm-wine group is guitar, bottle and bass until it is turned well up */
static int layers(int k, int b)
{
    int f = par[P_FULL], palm = pc.kind == KD_PALM, y = Y_PICK, n = pc.is, org = sty(pc.style)->organ;
    if (k == 'I') {                              /* who starts: the guitar; the bell and shaker; or nearly everyone */
        static const uint8_t AT[3][5] = {{0, 2, 4, 4, 6}, {2, 0, 4, 0, 4}, {0, 0, 2, 2, 4}};   /* pick bell bass shaker congas */
        const uint8_t *at = AT[pc.intro];
        return (b >= at[0] ? Y_PICK : 0) | (b >= at[2] ? Y_BASS : 0) |
               (b >= at[1] + (palm && !pc.intro ? 2 : 0) && f >= 20 * palm ? Y_BELL : 0) |
               (b >= at[3] && f >= (palm ? 65 : 15) ? Y_SHAK : 0) |
               (b >= at[4] && !palm && f >= 30 ? Y_CONG : 0);
    }
    y |= Y_BASS | (f >= 20 * palm ? Y_BELL : 0);
    if (f >= (palm ? 65 : 15))
        y |= Y_SHAK;
    if (f >= (palm ? 80 : 30))
        y |= Y_CONG;
    if (!palm && f >= 10)
        y |= Y_KIT;
    if (!palm && f >= 25 && n >= 2)
        y |= Y_MUTE;
    if (org && f >= 30 && (pc.kind == KD_MODAL || n >= 3 || k == 'B' || k == 'H'))
        y |= Y_ORG;
    if (k == 'K') {
        y &= ~(Y_MUTE | Y_ORG | Y_KIT);
        if (b < 4)
            y &= ~(Y_BASS | (palm ? Y_SHAK | Y_CONG : 0));
    }
    return y;
}
static int fresh(int w, int n)                   /* one of n (up to 24) this piece hasn't had, all of them before any again */
{
    uint32_t *u = &pc.used[w], all = (1u << n) - 1u;
    int k = tirand(n);
    if ((*u & all) == all)
        *u = (*u & 0xF8000000u) | 1u << (*u >> 27);      /* (not the one just played) */
    while (*u >> k & 1u)
        k = (k + 1) % n;
    *u = (*u & 0x07FFFFFFu) | 1u << k | (uint32_t)k << 27;
    return k;
}
static void sec_open(void)                       /* the section now: its chords and tune read, its phrases chosen */
{
    int k = pc.seq[pc.is], six = pc.six, n;
    read_tune(pc.tn, k == 'B');
    pc.na += k == 'A', pc.nb_ += k == 'B', pc.ng += k == 'G' || k == 'H';
    if (k == 'G' || k == 'H') {
        int a, b, two = sec.ch[7][0] != pc.home;
        n = six ? NA(MOT6) : NA(MOT4);
        a = fresh(0, n), b = fresh(0, n);
        pc.m = six ? &MOT6[a] : &MOT4[a];
        pc.m2 = six ? &MOT6[b] : &MOT4[b];
        a = fresh(1, six ? NA(TOP6) : NA(TOP4));
        pc.top = six ? &TOP6[a] : &TOP4[a];
        if (two)
            a = fresh(2, six ? NA(CADB6) : NA(CADB4)), pc.cad = six ? &CADB6[a] : &CADB4[a];
        else
            a = fresh(2, six ? NA(CAD6) : NA(CAD4)), pc.cad = six ? &CAD6[a] : &CAD4[a];
        pc.form = CHORUS[fresh(3, NA(CHORUS))];
        n = six ? NA(RIFF6) : NA(RIFF4);
        a = fresh(4, n), b = fresh(4, n);
        pc.riff[0] = six ? RIFF6[a] : RIFF4[a];
        pc.riff[1] = six ? RIFF6[b] : RIFF4[b];
    }
    n = six ? NA(ANS6) : NA(ANS4);
    pc.ans[0] = fresh(5, n);
    pc.ans[1] = fresh(5, n);
    pc.ngap = 0;
    pc.swap = k == 'G' || k == 'B';
    pc.last = pc.lb + 8;
}
static void plan(void)
{
    /* guitar choruses (G), the break (K) and the horns or the guitars trading (H), and back to the tune */
    static const char *const GRP[4] = {"GHAB", "KGAB", "GKHB", "HGAB"};
    float bar_s = pc.spt * (float)BAR / EN_SR;
    int want = (int)((float)LEN_MIN[clampi(par[P_LENGTH], 0, 4)] * 60.0f / bar_s), bars = 32 + 12, n = 4, g = tirand(4), k;
    pc.seq[0] = 'I', pc.seq[1] = 'A', pc.seq[2] = 'A', pc.seq[3] = 'B';
    for (; bars + 32 <= want + 8 && n + 4 <= MAXS - 4; g = (g + 1 + tirand(3)) % 4)
        for (k = 0; k < 4; k++)
            pc.seq[n++] = GRP[g][k], bars += 8;
    if (n == 4 || bars + 8 <= want + 4) {        /* room for one or two more */
        pc.seq[n++] = 'G', bars += 8;
        if (bars + 8 <= want + 4)
            k = pc.seq[n - 4] == 'H' || pc.seq[n - 3] == 'H', pc.seq[n] = k ? 'K' : 'H', n++, bars += 8;
    }
    pc.seq[n++] = 'A', pc.seq[n++] = 'E';
    pc.nseq = n;
    en_track_len_ms = (uint32_t)((float)bars * bar_s * 1000.0f + 1500.0f);
}
static void band_init(void)
{
    __builtin_memset(bag, 0, sizeof bag);
    __builtin_memset(bag_last, 255, sizeof bag_last);
    __builtin_memset(bag_key, 255, sizeof bag_key);
}
static int low_foot(int lo, int hi)              /* the fifth from lo, or where that is over hi, the root */
{
    int p = foot(pc.key + 7, lo);
    return p > hi ? foot(pc.key, lo) : p;
}
static void new_piece(void)
{
    const style_t *s = sty(style_i);
    int i, n = 0, k, hi = -99;
    en_track_no++;
    en_track_seed = en_track_rand(en_seed_base, en_track_no);
    trng = en_track_seed ^ ((uint32_t)style_i * 0x9E3779B1u) ^ 0x5bd1e995u;   /* each preset its own piece from a seed */
    if (!trng)
        trng = 1u;
    __builtin_memset(&pc, 0, sizeof pc);
    pc.style = style_i;
    pc.kind = s->kind;
    guitar_t = s->gt;
    /* the tune: one of the preset's not yet played, all before any comes round again */
    while (n < 6 && s->tune[n] != T_NONE)
        n++;
    if ((bag[style_i] & ((1u << n) - 1u)) == (1u << n) - 1u)
        bag[style_i] = 0;
    k = tirand(n);
    for (i = 0; i < n && ((bag[style_i] >> k & 1u) || k == bag_last[style_i]); i++)
        k = (k + 1) % n;
    bag[style_i] |= 1u << k;
    bag_last[style_i] = (uint8_t)k;
    pc.ti = s->tune[k];
#ifdef EN_HOST
    if (en_force_tune >= 0)
        pc.ti = en_force_tune;
#endif
    pc.tn = &TUNES[pc.ti];
    pc.six = pc.tn->six;
    pc.home = pc.tn->home;
    pc.ns = pc.six ? 12 : 16;
    pc.st = BAR / pc.ns;
    k = tirand(3);
    if (s->key[k] == bag_key[style_i])
        k = (k + 1) % 3;
    pc.key = s->key[k];
    bag_key[style_i] = (uint8_t)pc.key;
    k = s->grv[tirand(2)];
    if (pc.six && k < G_CIRCLE)
        k = G_CIRCLE;
    if (pc.six && (pc.ti == T_GOAT || pc.ti == T_RIVER) && par[P_TEMPO] < 110)
        k = G_RING;                              /* (the gentle ones over the sparser pattern) */
    pc.gr = &GROOVES[k];
    /* the picking guitar: a C shape or a G shape, whichever wants the lower capo */
    pc.fam = pc.key >= 6 && pc.key <= 10;
    pc.off = pc.fam ? pc.key - 7 : pc.key > 10 ? pc.key - 12 : pc.key;
    for (i = 0; i < 2; i++) {
        read_tune(pc.tn, i);
        for (k = 0; k < sec.nn; k++)
            hi = sec.n[k].n > hi ? sec.n[k].n : hi;
    }
    pc.one_l = foot(pc.key, 77 - hi);            /* the tune's top note, F5 to E6 on the guitar, A#4 to A5 on the horns */
    pc.one_h = foot(pc.key, 70 - hi);
    pc.lb = low_foot(60, 67);                    /* the ladders' feet: the lead guitar's, the horns' riffs', the saxophone's */
    pc.hb = low_foot(57, 63);
    pc.sb = low_foot(52, 58);
    pc.mb = foot(pc.key + 7, 54);
    pc.intro = tirand(pc.kind == KD_PALM ? 2 : 3);
    tempo_set();
    plan();
    en_key = (uint8_t)pc.key;
    en_tune = (uint8_t)pc.ti;
    en_six = (uint8_t)pc.six;
    en_cloth = s->cloth;
    sec_open();
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_section = 'I';
    en_tracks_played++;
}

static void chord_ev(int t, int c)
{
    ev_t *e;
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(pc.bar, t, (pc.key + CH[c].root) % 12, c, ch_pcs(c), ch_scale(c), pc.seq[pc.is], pc.ib);
#endif
    if (!(e = sched(E_CHORD, at_tick((float)t) - ms_s(3.0f))))
        return;
    e->pcs = ch_pcs(c);
    e->root = (uint8_t)((pc.key + CH[c].root) % 12);
    e->ctype = (uint8_t)c;
    e->x = t == 0;
}

/* the next bar, all of it: its length in samples */
static float compose(void)
{
    const style_t *s = sty(pc.style);
    int k = pc.seq[pc.is], ib = pc.ib, b = ib, y, horns = s->nhorn > 0, fill, u;
    float x, len, prog = (float)pc.is / (float)(pc.nseq > 1 ? pc.nseq - 1 : 1);
    ev_t *e;
    bar_rit = 0.0f;
    if (k == 'E') {                              /* the close: the tune's last two bars, its seventh again, the last bar */
        static const uint8_t EB[4] = {6, 7, 6, 7};
        b = EB[ib];
        if (ib == 2 && pc.kind == KD_PALM)
            bar_rit = 0.14f;
        else if (ib == 3 && pc.kind == KD_PALM)
            bar_rit = 0.2f;
        pc.ib = b;
    }
    en_section = (uint8_t)k;
    en_phase = (uint8_t)(k == 'I' ? PH_INTRO : k == 'E' ? PH_END : PH_BODY);
    len = (float)at_tick((float)BAR - 0.01f);
    if ((e = sched(E_BAR, 0)))
        e->lms = (uint16_t)len_ms((int32_t)len);
    chord_ev(0, sec.ch[b][0]);
    if (sec.ch[b][1] != sec.ch[b][0])
        chord_ev(24, sec.ch[b][1]);
    if (k == 'E' && ib == 3) {
        last_bar();
        pc.ended = 1;
        pc.bar++;
        return len;
    }
    y = layers(k, b);
    fill = k != 'E' && ib == 7 && k != 'I';
    x = (k == 'I' ? 0.42f : k == 'A' ? 0.52f : k == 'B' ? 0.62f : k == 'K' ? 0.45f : 0.64f) + 0.16f * prog;
    if (y & Y_PICK)
        pick_bar(b, x * (k == 'I' || k == 'K' ? 1.25f : 0.9f));
    if (y & Y_MUTE)
        mute_bar(b, x);
    if (y & Y_BASS)
        bass_bar(b, x + (k == 'K' ? 0.2f : 0.0f));
    perc_bar(b, y, x, fill);
    if (y & Y_ORG)
        organ_bar(b, k == 'B' || k == 'H', x);
    switch (k) {
    case 'A':
    case 'B':
    case 'E':
        if (horns)
            tune_horns(b, k == 'A' && pc.na == 1 && s->nhorn > 2 ? 2 : s->nhorn, x);
        else
            tune_guitar(b, k == 'B' ? 1 : pc.na == 1 ? 0 : pc.na == 3 ? 2 : 1, x, pc.na > 1 || k == 'B');
        if (k != 'E' && !(k == 'A' && pc.na == 1 && ib < 4))
            answer(b, x * 0.8f, !horns);
        break;
    case 'G':
    case 'H':
        u = ib / 2;
        if (k == 'H' && horns && pc.kind == KD_BAND) {   /* the horns' own riffs, the guitar between them */
            phrase(pc.riff[u == 2], 1, (ib & 1) * BAR, (ib & 1) * BAR + BAR, 0, 2 * BAR, 0, x, 1);
            if (ib & 1)
                phrase(pc.six ? ANS6[pc.ans[u & 1]] : ANS4[pc.ans[u & 1]], 1, 0, 24, 24, 24, 0, x * 0.85f, 0);
        } else {
            const phr_t *p = pc.form[u] == 'm' ? pc.m : pc.form[u] == 'n' ? pc.m2 : pc.form[u] == 't' ? pc.top : pc.cad;
            int solo = k == 'H' && horns;        /* (a saxophone's turn) */
            phrase(p->s, solo ? 0 : p->h, (ib & 1) * BAR, (ib & 1) * BAR + BAR, 0, 2 * BAR, k == 'H' && !solo ? u & 1 : 0, x, solo);
            if (k == 'G' && pc.kind == KD_BAND && !(pc.ng & 1) && u != 3)   /* riffs behind the second chorus */
                phrase(pc.riff[0], 1, (ib & 1) * BAR, (ib & 1) * BAR + BAR, 0, 2 * BAR, 0, x * 0.55f, 1);
        }
        break;
    case 'K':
        if (ib >= 4 && (ib & 1) && par[P_ANS] > 0)   /* the lead guitar and the drums, by turns */
            phrase(pc.six ? ANS6[pc.ans[ib >> 1 & 1]] : ANS4[pc.ans[ib >> 1 & 1]], 1, 0, 24, ib == 7 ? 0 : 24, 24, 0, x, 0);
        break;
    default: break;
    }
    pc.ib = ib + 1;
    pc.bar++;
    if (pc.ib >= 8 || (k == 'E' && pc.ib >= 4)) {
        pc.ib = 0;
        pc.is++;
        if (en_repeat_on && pc.seq[pc.is] == 'E')   /* repeat: back to the tune, no close */
            pc.is = 1;
        sec_open();
    }
    return len;
}

/* --------------------------------------------------------- the written music, read --- */
#ifdef EN_HOST
#include <stdio.h>
static int line_check(const char *what, int i, const char *s, int six, int len, int ladder)
{
    static tok_t tk[120];
    int e, n = read_line(s, six, tk, NA(tk), len, &e), k;
    for (k = 0; k < n && ladder; k++)
        if (tk[k].o)
            e |= 256;                            /* (an octave mark means nothing on a ladder) */
    if (e)
        printf("bad %s %d (%d): %s\n", what, i, e, s);
    return e != 0;
}
static int strip_check(int g, const char *what, const char *s, int want)
{
    int n = 0;
    while (s && s[n])
        n++;
    if (s && n != want) {
        printf("groove %d %s: %d steps, not %d\n", g, what, n, want);
        return 1;
    }
    return 0;
}
int en_check_tunes(void)
{
    int i, k, bad = 0;
    for (i = 0; i < T_NTUNES; i++)
        for (k = 0; k < 2; k++) {
            int e = read_tune(&TUNES[i], k);
            if (e)
                printf("bad tune %s %c (%d)\n", TUNES[i].title, 'A' + k, e), bad++;
        }
#define LINES(a, six, len, f) for (i = 0; i < NA(a); i++) bad += line_check(#a, i, a[i] f, six, len, 1)
    LINES(MOT4, 0, 96, .s); LINES(TOP4, 0, 96, .s); LINES(CAD4, 0, 96, .s); LINES(CADB4, 0, 96, .s);
    LINES(MOT6, 1, 96, .s); LINES(TOP6, 1, 96, .s); LINES(CAD6, 1, 96, .s); LINES(CADB6, 1, 96, .s);
    LINES(ANS4, 0, 24, ); LINES(ANS6, 1, 24, ); LINES(RIFF4, 0, 96, ); LINES(RIFF6, 1, 96, );
#undef LINES
    for (i = 0; i < 9; i++)
        bad += strip_check(100 + i, "turn", TURN[i / 3][i % 3], i < 6 ? 16 : 12);
    for (i = 0; i < G_N; i++) {
        const groove_t *g = &GROOVES[i];
        int n = i == G_CIRCLE || i == G_RING ? 24 : 32;
        bad += strip_check(i, "th", g->th, n) + strip_check(i, "fi", g->fi, n) + strip_check(i, "mu", g->mu, n);
        bad += strip_check(i, "bs", g->bs, n) + strip_check(i, "bt", g->bt, n / 2) + strip_check(i, "be", g->be, n);
        bad += strip_check(i, "sh", g->sh, n) + strip_check(i, "co", g->co, n) + strip_check(i, "ki", g->ki, n);
        bad += strip_check(i, "ha", g->ha, n) + strip_check(i, "st", g->st, n) + strip_check(i, "og", g->og, n);
    }
    return bad;
}
/* a tune's notes, for the tests: n's start and length in ticks and its semitones over the home; how many there are */
int en_tune_note(int t, int part, int n, int *on, int *du, int *semi, uint16_t *pcs)
{
    pc.six = TUNES[t].six, pc.home = TUNES[t].home, pc.key = 0;
    read_tune(&TUNES[t], part);
    if (n < sec.nn) {
        *on = sec.n[n].t, *du = sec.n[n].du, *semi = sec.n[n].n;
        *pcs = rot(CH[chord_at(*on, *du)].iv, CH[chord_at(*on, *du)].root);
    }
    return sec.nn;
}
#endif

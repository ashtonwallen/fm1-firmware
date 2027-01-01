/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * ROCKSTEADY RADIO: ashtonwallen, 2026 */
/* ROCKSTEADY RADIO's players (part of steady.c): the piece planned (its song, key, form, who leads each part), then each
 * bar composed a little ahead into events. Every bar is 48 ticks: sixteen steps of three. */
#define BAR 48
typedef struct {
    int16_t t, du;                               /* ticks from the start */
    int8_t d, a, o;                              /* the degree (-1: a rest), its sharp or flat, octaves */
} tok_t;
typedef struct { int16_t t, du; int8_t n; } nt_t;   /* a written note: semitones over the key */
typedef struct { int n; nt_t v[96]; } line_t;
static struct {
    int bars;
    uint8_t ch[8][2];                            /* each bar's chords, by halves */
    line_t tune, bass, ans, beh;                 /* the tune, the bass, the answers, what goes on behind */
} sec;
#define MAXS 24
static struct {
    int style, si, key, home, ended, picked, pick, endk;
    const song_t *sg;
    int dr, cp, bb;                              /* the drums', chops' and bubble's patterns */
    int one[LD_N], onea, oneh, oneb, onev;       /* where the key's "1" lies: for each leader, the organ's and horns'
                                                  * answers, the bass, the voices */
    int solo1[LD_N];                             /* and for the solo playing */
    float spt;                                   /* samples a tick */
    char seq[MAXS];
    uint8_t who[MAXS];
    int nseq, is, ib, bar;
    int na, nb_, ns;                             /* verses, choruses and solos so far */
    int fill, bagk;
} pc;
static uint32_t bag[EN_NSTYLES];                 /* which of a preset's songs have been played */
static uint8_t bag_last[EN_NSTYLES], bag_key[EN_NSTYLES];

/* ------------------------------------------------------- notes and chords --- */
static uint16_t rot(uint16_t iv, int r)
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
static int lad(int c, int k, int foot)           /* the chord's own notes upward from foot: the kth */
{
    uint16_t m = rot(CH[c].tri, pc.key + CH[c].root);
    int p = foot;
    for (;; p++)
        if ((m >> (p % 12) & 1u) && !k--)
            return p;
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
static int read_chords(const char *s, int bars)  /* so many bars of chords into sec: 0 if all is well */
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
    return bad | (b != bars || *s ? 2 : 0);
}
/* a written line into notes; 0 if every bar is full and every token known */
static int read_line(const char *s, line_t *o, int len)
{
    static const int8_t DEG[8] = {0, 0, 2, 4, 5, 7, 9, 11};
    int b = 0, t = 0, bad = 0;
    o->n = 0;
    while (s && *s) {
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
        else {
            d = *s++ - '0';
            if (d < 1 || d > 7) {
                bad |= 8;
                break;
            }
            if (*s == ',' || *s == '\'')
                oc = *s++ == ',' ? -1 : 1;
        }
        du = *s == 's' ? 3 : *s == 't' ? 4 : *s == 'e' ? 6 : *s == 'T' ? 8 : *s == 'q' ? 12 : *s == 'h' ? 24 : *s == 'w' ? 48 : 0;
        if (!du) {
            bad |= 16;
            break;
        }
        if (*++s == '.')
            du += du / 2, s++;
        if (d > 0) {
            if (o->n < NA(o->v)) {
                o->v[o->n].t = (int16_t)t, o->v[o->n].du = (int16_t)du;
                o->v[o->n++].n = (int8_t)(DEG[d] + a + 12 * oc);
            } else
                bad |= 32;
        }
        t += du;
    }
    return bad | (t != len ? 64 : 0);
}
/* where the key's "1" lies for an instrument: so that the lines it plays sit on average nearest to its best note, mid, and
 * nothing goes over top or under bottom */
static struct { int lo, hi, sum, n; } span;
static void span_add(const char *s)
{
    static line_t l;
    int i;
    read_line(s, &l, 8 * BAR);
    for (i = 0; i < l.n; i++) {
        int p = l.v[i].n;
        span.lo = !span.n || p < span.lo ? p : span.lo;
        span.hi = !span.n || p > span.hi ? p : span.hi;
        span.sum += p * l.v[i].du;
        span.n += l.v[i].du;
    }
}
static int fit(int mid, int bottom, int top)
{
    int p = mid + 6 - (span.n ? (span.sum + 1200 * span.n) / span.n - 1200 : 0);
    p -= ((p - pc.key) % 12 + 12) % 12;
    if (p + span.hi > top)
        p -= 12;
    if (p + span.lo < bottom)
        p += 12;
    return p;
}
static int fit_lead(int who)                     /* (a tenor ends at F5, a trombone is happiest under Bb4; two horns sit higher) */
{
    return who == LD_ORGAN ? fit(72, 54, 86) : who == LD_BONE ? fit(58, 40, 71) : who == LD_SAX ? fit(65, 46, 77) : fit(67, 50, 77);
}

/* the chord under a note: the one sounding as it starts, or, pushed ahead of a change and held over it, the next */
static int chord_at(int t, int du)
{
    int b = (t / 24 + 1) * 24;
    if (b - t <= 6 && t + du > b + 3)
        t = b;
    return t >= sec.bars * BAR ? pc.home : sec.ch[t / BAR][t % BAR >= 24];
}

/* the bar's time: samples from its start to a tick, every second sixteenth leaning late (Swing) */
static float bar_rit;
static int32_t at_tick(float t)
{
    float s = pf(P_SWING), b = fm_floorf(t * (1.0f / 6.0f)) * 6.0f, u = t - b;
    t = b + (u < 3.0f ? u * (3.0f + s) * (1.0f / 3.0f) : 3.0f + s + (u - 3.0f) * (3.0f - s) * (1.0f / 3.0f));
    return (int32_t)((t + bar_rit * t * t * (1.0f / (2.0f * (float)BAR))) * pc.spt);
}
static int32_t ms_s(float ms) { return (int32_t)(ms * 44.1f); }
static float loud(float x)                       /* loudness: x 0..1 the music's level here, Dynamics how far it goes */
{
    float d = pf(P_DYN), lo = 0.46f - 0.20f * d, hi = lo + 0.2f + 0.40f * d;
    return fm_clampf(lo + (hi - lo) * x, 0.05f, 1.0f) * (0.97f + 0.06f * frand());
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
/* each player's own place against the beat, always the same: the bass and the horns sit back a little */
enum { LATE_BASS = 7, LATE_DBL = 9, LATE_PIANO = 5, LATE_BUB = 4, LATE_ORGAN = 8, LATE_HORN = 13, LATE_STICK = 3, LATE_VOX = 10 };
static ev_t *note(int type, float t, float du, int chan, int n, float vel, int lane, int x, float late)
{
    int32_t a = at_tick(t), g = at_tick(t + du) - a;
    ev_t *e = sched(type, a + ms_s(late));
    dbg((int)t, lane, n, vel, (int)du, x);
    if (!e)
        return 0;
    e->gate = g < 600 ? 600 : g;
    e->note = (uint8_t)n, e->vel = fm_clampf(vel, 0.0f, 1.0f), e->chan = (uint8_t)chan, e->lane = (uint8_t)lane, e->x = (uint8_t)x;
    e->lms = (uint16_t)((float)e->gate * (1000.0f / EN_SR));
    return e;
}

/* ------------------------------------------------------------- the chops --- */
static void chop(int t, int c, float v, float ms, int ring)
{
    int k, comp = sty(pc.style)->comp;
    float du = ms * 44.1f / pc.spt;
    for (k = 0; k < 3 && (comp & 1); k++) {
        ev_t *e = note(E_CHOP, (float)t, du, k, lad(c, k, 58), v * (k == 2 ? 1.0f : 0.88f), k ? L_N : L_CHOP, k, 3.5f * (float)k);
        if (e)
            e->pan = -0.28f;
        if (e && ring)
            e->gate = (int32_t)(EN_SR * 2.4f);
    }
    for (k = 0; k < 3 && (comp & 2); k++)
        note(E_PIANO, (float)t, ring ? 40.0f : du * 1.15f, 0, lad(c, k, comp == 2 ? 60 : 64), v * (comp == 2 ? 0.95f : 0.80f), k ? L_N : L_PIANO, k,
             (float)LATE_PIANO);
}
static void chop_bar(int b, float x)
{
    const char *s = CHOPS[pc.cp] + (b & 1) * 16;
    int i;
    for (i = 0; i < 16; i++)
        if (s[i] != '.')
            chop(i * 3, sec.ch[b][i >= 8], loud(x) * (s[i] == 'x' ? 0.90f : 0.52f), s[i] == 'x' ? 92.0f : 60.0f, 0);
}
/* the organ's bubble: the left hand, then the right with the chops, then the left again */
static void bubble(int b, int pat, float x, float lv)
{
    const char *s = BUBS[pat] + (b & 1) * 16;
    float bl = pf(P_BUB) * lv * (1.0f / 0.6f);
    int i, k;
    if (par[P_BUB] <= 0)
        return;
    for (i = 0; i < 16; i++) {
        int c = sec.ch[b][i >= 8], t = i * 3;
        float v = loud(x) * bl;
        if (s[i] == 'R')
            for (k = 0; k < 3; k++)
                note(E_ORGAN, (float)t, 3.2f, 1, lad(c, k, 59), v * 0.50f, k ? L_N : L_BUB, k, (float)LATE_BUB);
        else if (s[i] == 'L' || s[i] == 'l')
            for (k = 0; k < 2; k++)
                note(E_ORGAN, (float)t, 2.6f, 1, lad(c, k, 47), v * (s[i] == 'L' ? 0.46f : 0.28f), k ? L_N : L_BUB, k, (float)LATE_BUB);
        else if (s[i] == 'H' && (i == 0 || sec.ch[b][1] != sec.ch[b][0]))
            for (k = 0; k < 3; k++)
                note(E_ORGAN, (float)t, sec.ch[b][1] != sec.ch[b][0] ? 23.0f : 46.5f, 1, lad(c, k, 55), v * 0.34f, k ? L_N : L_BUB, k, (float)LATE_BUB);
    }
}

/* ---------------------------------------------------- the bass and its double --- */
static void bass_bar(int b, float x)
{
    const line_t *l = &sec.bass;
    int i;
    for (i = 0; i < l->n; i++) {
        int on = l->v[i].t - b * BAR, du = l->v[i].du, p = pc.oneb + l->v[i].n;
        float v;
        if (on < 0 || on >= BAR)
            continue;
        v = loud(x) * (on % 24 == 0 ? 1.0f : on % 12 == 0 ? 0.94f : 0.86f);
        note(E_BASS, (float)on, (float)du * (du <= 6 ? 0.80f : 0.90f), 0, p, v, L_BASS, 0, (float)LATE_BASS);
        if (par[P_DBL] > 0) {
            ev_t *e = note(E_MUTE, (float)on, fm_minf((float)du * 0.8f, 9.0f), 3, p + 12, v * (0.25f + 0.75f * pf(P_DBL)), L_DBL, 0, (float)LATE_DBL);
            if (e)
                e->pan = -0.18f;
        }
    }
}

/* ---------------------------------------------------------------- the kit --- */
static void hit(int t, int d, int lane, float v, float late)
{
    ev_t *e = sched(E_DRUM, at_tick((float)t) + ms_s(late));
    dbg(t, lane, d, v, 3, d);
    if (!e)
        return;
    e->note = (uint8_t)d, e->vel = fm_clampf(v, 0.0f, 1.0f), e->lane = (uint8_t)lane, e->x = (uint8_t)d, e->lms = 90;
}
static void strike(int t, char c, float v)       /* a fill's stroke */
{
    if (c == 'x')
        hit(t, D_STICK, L_STICK, v * 0.9f, (float)LATE_STICK), hit(t, D_KICK, L_KICK, v * 0.9f, 1.0f);
    else if (c != '.')
        hit(t, c == 's' || c == 'S' ? D_SNARE : c == 't' ? D_TOM_H : D_TOM_L, L_FILL, v * (c == 's' ? 0.50f : c == 't' ? 0.75f : 0.85f), 2.0f);
}
static void drum_bar(int b, float x, int fill, int bare)
{
    int i, o = (b & 1) * 16;
    const char *f = fill >= 0 ? FILLS[fill] : 0;
    for (i = 0; i < 16; i++) {
        int t = i * 3;
        char c = DRUMS[pc.dr].ha[o + i];
        if (c != '.' && !(f && i >= 12))
            hit(t, c == 'O' && !bare ? D_OPEN : D_HAT, L_HAT, loud(x) * (c == 'x' ? 0.40f : 0.66f), 0.0f);
        if (f) {
            strike(t, f[i], loud(x));
            continue;
        }
        if (DRUMS[pc.dr].ki[o + i] != '.' && !bare)
            hit(t, D_KICK, L_KICK, loud(x) * (i % 8 == 4 ? 0.95f : 0.60f), 1.0f);
        c = DRUMS[pc.dr].st[o + i];
        if (c != '.' && !(bare && c == 'o'))
            hit(t, D_STICK, L_STICK, loud(x) * (c == 'x' ? 0.92f : 0.38f), (float)LATE_STICK);
    }
}

/* ---------------------------------------------------- the tune, and behind it --- */
static void horn(int i, int on, int du, int p, float v)
{
    note(E_HORN, (float)on, (float)du * (du <= 4 ? 0.86f : du <= 6 ? 0.90f : 0.94f), i, p, v, i == H_SAX ? L_SAX : L_BONE, i, (float)LATE_HORN + 3.0f * (float)i);
}
/* a bar of a written line by someone. one: where its "1" lies; harm: a second voice under it */
static void play_line(const line_t *l, int b, int who, int one, int harm, float x)
{
    int i;
    for (i = 0; i < l->n; i++) {
        int t = l->v[i].t, du = l->v[i].du, on = t - b * BAR, c, p, first;
        float v;
        if (on < 0 || on >= BAR)
            continue;
        c = chord_at(t, du);
        p = one + l->v[i].n;
        first = !i || l->v[i - 1].t + l->v[i - 1].du < t;
        v = loud(x) * (du >= 18 ? 1.0f : on % 12 == 0 ? 0.95f : 0.87f) * (first ? 1.03f : 1.0f);
        if (who == LD_ORGAN) {
            note(E_ORGAN, (float)on, (float)du * (du <= 6 ? 0.82f : 0.93f), 0, p, v * 0.78f, L_ORGAN, 0, (float)LATE_ORGAN);
            if (harm && du >= 4)
                note(E_ORGAN, (float)on, (float)du * (du <= 6 ? 0.82f : 0.93f), 0, under(c, p), v * 0.52f, L_ORGAN, 1, (float)LATE_ORGAN);
        } else if (who == LD_PAIR) {             /* the verse in octaves, the chorus in harmony */
            int lo = harm ? under(c, p) : p - 12;
            while (lo > 71)                      /* (too high for a trombone: the next note of the chord down) */
                lo = under(c, lo);
            horn(H_SAX, on, du, p, v * 0.92f);
            horn(H_BONE, on, du, lo, v * (harm ? 0.72f : 0.80f));
        } else
            horn(who == LD_SAX ? H_SAX : H_BONE, on, du, p, v);
    }
}
static void behind(int b, int who, float x)      /* long notes behind a chorus: the voices, or the horns, or the organ */
{
    const line_t *l = &sec.beh;
    int i, k, vox = par[P_VOX] > 0, both = vox && pc.nb_ > 1;
    for (i = 0; i < l->n; i++) {
        int t = l->v[i].t, du = l->v[i].du, on = t - b * BAR, c, p, r;
        if (on < 0 || on >= BAR)
            continue;
        c = chord_at(t, du);
        if (vox)
            for (k = 0, p = pc.onev + l->v[i].n; k < 3; k++, p = under(c, p)) {
                ev_t *e = note(E_VOX, (float)on, (float)du * 0.97f, k, p, (0.30f + 0.55f * pf(P_VOX)) * (0.75f + 0.35f * x) * (k ? 0.85f : 1.0f), k ? L_N : L_VOX, k,
                               (float)LATE_VOX);
                if (e)
                    e->root = (uint8_t)(pc.nb_ > 1 || du < 24);   /* ("oo" the first time, "ah" after) */
            }
        if (vox && !both)
            continue;
        if (who == LD_ORGAN) {
            p = pc.oneh + l->v[i].n;
            while (p > 67)
                p -= 12;
            horn(H_SAX, on, du, p, loud(x) * 0.50f);
            r = under(c, p);
            horn(H_BONE, on, du, r, loud(x) * 0.46f);
        } else
            for (k = 0, p = pc.onea + l->v[i].n - (pc.onea + l->v[i].n > 72 ? 12 : 0); k < 2; k++, p = under(c, p))
                note(E_ORGAN, (float)on, (float)du * 0.95f, 1, p, loud(x) * 0.36f, L_ORGAN, 2 + k, (float)LATE_ORGAN);
    }
}
static void answers(int b, int who, float x)     /* the others, in the tune's gaps */
{
    int i, any = 0;
    for (i = 0; i < sec.ans.n; i++)
        any |= sec.ans.v[i].t >= b * BAR && sec.ans.v[i].t < (b + 1) * BAR;
    if (!any || trand() >= pf(P_ANS) * 1.3f)
        return;
    if (who == LD_ORGAN)
        play_line(&sec.ans, b, LD_PAIR, pc.oneh, 1, x * 0.8f);
    else
        play_line(&sec.ans, b, LD_ORGAN, pc.onea, 1, x * 0.8f);
}

/* ------------------------------------------------------------ the ending --- */
/* the last bar: everyone on the home chord, left to ring; or two short ones first */
static void last_bar(int who)
{
    int n = pc.endk ? 3 : 1, i, k, c = pc.home == C_I && (pc.endk ^ (pc.si & 1)) ? C_I6 : pc.home, p;
    for (i = 0; i < n; i++) {
        int last = i == n - 1, t = i * 12;
        float v = loud(0.75f) * (last ? 1.0f : 0.85f), du = last ? 44.0f : 5.0f;
        chop(t, c, v * 0.95f, last ? 1500.0f : 90.0f, last);
        p = pc.oneb + CH[pc.home].root;
        while (p > 40)
            p -= 12;
        note(E_BASS, (float)t, last ? 60.0f : 6.0f, 0, p, v, L_BASS, 0, (float)LATE_BASS);
        for (k = 0; k < 3; k++)
            note(E_ORGAN, (float)t, du, 1, lad(c, k, 57), v * 0.45f, k ? L_N : L_ORGAN, k, (float)LATE_ORGAN);
        if (c == C_I6 && last)
            note(E_ORGAN, 12.0f + (float)t, du - 12.0f, 1, 62 + (pc.key + 7) % 12, v * 0.30f, L_ORGAN, 3, (float)LATE_ORGAN);
        hit(t, D_KICK, L_KICK, v, 1.0f);
        hit(t, D_STICK, L_STICK, v * (last ? 0.5f : 0.9f), (float)LATE_STICK);
        if (last)
            hit(t, D_CRASH, L_HAT, v * 0.7f, 0.0f);
        p = pc.oneh + CH[pc.home].root;
        while (p > 72)
            p -= 12;
        while (p < 61)
            p += 12;
        if (who != LD_BONE)
            horn(H_SAX, t, (int)(last ? 30.0f : 5.0f), p, v * 0.85f);
        horn(H_BONE, t, (int)(last ? 30.0f : 5.0f), under(c, p), v * 0.8f);
        if (last && par[P_VOX] > 0)
            for (k = 0, p = 63 + ((pc.key + CH[pc.home].root - 63) % 12 + 12) % 12; k < 3; k++, p = under(c, p)) {
                ev_t *e = note(E_VOX, (float)t, 36.0f, k, p, 0.3f + 0.5f * pf(P_VOX), k ? L_N : L_VOX, k, (float)LATE_VOX);
                if (e)
                    e->root = 1;
            }
    }
}

/* ------------------------------------------------------------ planning --- */
static void tempo_set(void)
{
    en_bpm = (uint8_t)par[P_TEMPO];
    pc.spt = EN_SR * 60.0f / ((float)par[P_TEMPO] * 12.0f);
}
static int sec_bars(int k) { return k == 'I' || k == 'J' || k == 'T' || k == 'E' ? 4 : 8; }
static int leader(void) { return par[P_LEAD] > 0 ? par[P_LEAD] - 1 : pc.who[pc.is]; }
static void sec_open(void)                       /* the section now: its chords and lines read */
{
    int k = pc.seq[pc.is];
    const song_t *s = pc.sg;
    sec.bars = sec_bars(k);
    sec.ans.n = sec.beh.n = sec.tune.n = 0;
    pc.na += k == 'A', pc.nb_ += k == 'B', pc.ns += k == 'S';
    if (k == 'I' || k == 'J' || k == 'T') {
        read_chords(s->chi, 4);
        read_line(s->bi, &sec.bass, 4 * BAR);
        if (k != 'J')
            read_line(s->in, &sec.tune, 4 * BAR);
    } else if (k == 'B') {
        read_chords(s->chb, 8);
        read_line(s->bb, &sec.bass, 8 * BAR);
        read_line(s->b, &sec.tune, 8 * BAR);
        read_line(s->pb, &sec.beh, 8 * BAR);
    } else {
        sec.bars = 8;
        read_chords(s->cha, 8);
        read_line(s->ba, &sec.bass, 8 * BAR);
        if (k == 'S') {                          /* the first solo is the soloist's own; a second takes the other one */
            int two = (pc.who[pc.is] == LD_ORGAN) ^ (pc.ns > 1), w;
            const char *l = two ? s->s2 : s->s1;
            read_line(l, &sec.tune, 8 * BAR);
            span.n = span.sum = 0;
            span_add(l);
            for (w = 0; w < LD_N; w++)
                pc.solo1[w] = fit_lead(w);
        } else {
            read_line(pc.na == 2 || k == 'E' ? s->a2 : s->a, &sec.tune, 8 * BAR);
            read_line(s->ha, &sec.ans, 8 * BAR);
        }
    }
}
static int pick_who(const uint8_t two[2], int r, int n, int not_)
{
    int w = two[(r + n) & 1];
    return w == not_ ? two[(r + n + 1) & 1] : w;
}
static void plan(void)
{
    /* the songs' forms: A a verse, B the chorus, S a solo, T the intro's figure again. Which one: as near the length asked
     * for as it comes, with a choice where several do */
    static const char *const FORM[] = {
        "IABAB", "IABSB", "IAABB", "IABASB", "IABTASB", "JIABASB", "IAABSAB", "IABASAB", "IABTABSB", "JIABASAB", "IABTASAB",
        "IAABTSAB", "IABASBAB", "JIABTABSB", "IABTABSAB", "IABASTBAB", "IAABSABSB", "JIABTABSAB", "IABTASBTAB", "IABASBTASB",
        "IABTASABSAB", "JIABASBTASAB", "IABTASABTSAB", "IABASBTABSAB", "JIAABSABTASAB", "IABTASABSABTAB",
    };
    const style_t *s = sty(pc.style);
    float bar_s = pc.spt * (float)BAR / EN_SR;
    int want = (int)((float)LEN_MIN[clampi(par[P_LENGTH], 0, 3)] * 60.0f / bar_s + 0.5f), i, k, n = 0, best = 999, bars, pick, na = 0, nb = 0, ns = 0;
    int rv = tirand(2), rc = tirand(2), rs = tirand(2), prev = 255;
    const char *f;
    for (i = 0; i < NA(FORM); i++) {
        for (k = 0, bars = 4; FORM[i][k]; k++)
            bars += sec_bars(FORM[i][k]);
        bars = bars > want ? bars - want : want - bars;
        if (bars < best)
            best = bars, n = 0;
        n += bars <= best + 4;
    }
    for (i = n = 0; i < NA(FORM); i++) {         /* (everything within four bars of the best) */
        for (k = 0, bars = 4; FORM[i][k]; k++)
            bars += sec_bars(FORM[i][k]);
        n += (bars > want ? bars - want : want - bars) <= best + 4;
    }
    pick = tirand(n);
    for (i = 0; i < NA(FORM) - 1; i++) {
        for (k = 0, bars = 4; FORM[i][k]; k++)
            bars += sec_bars(FORM[i][k]);
        if ((bars > want ? bars - want : want - bars) <= best + 4 && !pick--)
            break;
    }
    f = FORM[i];
    for (k = 0, bars = 4; f[k]; k++) {
        int w = f[k] == 'B' ? pick_who(s->ch, rc, nb++, 255) : f[k] == 'S' ? pick_who(s->so, rs, ns++, prev) : f[k] == 'A' ? pick_who(s->vs, rv, na++, 255)
                                                                                                                         : s->ch[rc];
        pc.seq[k] = f[k];
        pc.who[k] = (uint8_t)w;
        prev = w;
        bars += sec_bars(f[k]);
    }
    pc.seq[k] = 'E';
    pc.who[k] = (uint8_t)pick_who(s->ch, rc, nb - 1, 255);
    pc.nseq = k + 1;
    en_track_len_ms = (uint32_t)((float)bars * bar_s * 1000.0f + 800.0f);
}
static void band_init(void)
{
    __builtin_memset(bag, 0, sizeof bag);
    __builtin_memset(bag_last, 255, sizeof bag_last);
    __builtin_memset(bag_key, 255, sizeof bag_key);
}
static int bass_one(const song_t *s)             /* the bass: as low as its lowest note allows (a low E) */
{
    static line_t l;
    const char *const L[3] = {s->ba, s->bb, s->bi};
    int i, k, lo = 99, p;
    for (k = 0; k < 3; k++) {
        read_line(L[k], &l, 8 * BAR);
        for (i = 0; i < l.n; i++)
            lo = l.v[i].n < lo ? l.v[i].n : lo;
    }
    p = 28 - lo;
    return p + ((pc.key - p) % 12 + 12) % 12;
}
static void song_set(const song_t *g)            /* where everyone plays it, in this key */
{
    int w;
    span.n = span.sum = 0;
    span_add(g->in), span_add(g->a), span_add(g->a2), span_add(g->b);
    for (w = 0; w < LD_N; w++)
        pc.one[w] = fit_lead(w);
    span.n = span.sum = 0;
    span_add(g->ha);
    pc.onea = fit(73, 55, 84);
    pc.oneh = fit(65, 50, 75);
    span.n = span.sum = 0;
    span_add(g->pb);
    pc.onev = fit(68, 57, 75);
    pc.oneb = bass_one(g);
}
static void new_piece(void)
{
    const style_t *s = sty(style_i);
    int i, n = 0, k;
    en_track_no++;
    en_track_seed = en_track_rand(en_seed_base, en_track_no);
    trng = en_track_seed ^ ((uint32_t)style_i * 0x9E3779B1u) ^ 0x5bd1e995u;   /* each preset its own piece from a seed */
    if (!trng)
        trng = 1u;
    __builtin_memset(&pc, 0, sizeof pc);
    pc.style = style_i;
    /* the song: one of the preset's not yet played, all before any comes round again */
    while (n < 6 && s->song[n] != T_NONE)
        n++;
    if ((bag[style_i] & ((1u << n) - 1u)) == (1u << n) - 1u)
        bag[style_i] = 0;
    k = tirand(n);
    for (i = 0; i < n && ((bag[style_i] >> k & 1u) || k == bag_last[style_i]); i++)
        k = (k + 1) % n;
    bag[style_i] |= 1u << k;
    bag_last[style_i] = (uint8_t)k;
    pc.bagk = (uint8_t)k;
    pc.si = s->song[k];
#ifdef EN_HOST
    if (en_force_song >= 0)
        pc.si = en_force_song;
#endif
    pc.sg = &SONGS[pc.si];
    pc.home = pc.sg->home;
    k = tirand(3);
    if (pc.sg->key[k] == bag_key[style_i])
        k = (k + 1) % 3;
    pc.key = pc.sg->key[k];
    bag_key[style_i] = (uint8_t)pc.key;
    pc.dr = s->dr[tirand(2)];
    pc.cp = s->cp[tirand(2)];
    pc.bb = s->bb[tirand(2)];
    pc.pick = tirand(3);
    pc.picked = tirand(3) == 0;                  /* (two pieces in three start with a beat of drums) */
    pc.endk = tirand(2);
    pc.fill = tirand(NFILL);
    song_set(pc.sg);
    organ_table(s->reg);
    tempo_set();
    plan();
    en_key = (uint8_t)((pc.key + CH[pc.home].root) % 12);
    en_minor = (uint8_t)(pc.home != C_I);
    en_song = (uint8_t)pc.si;
    en_paint = s->paint;
    sec_open();
    en_who = (uint8_t)leader();
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_section = (uint8_t)pc.seq[0];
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
    int k = pc.seq[pc.is], ib = pc.ib, b = ib, who = leader(), end, fill = -1;
    float x, len, prog = (float)pc.is / (float)(pc.nseq > 1 ? pc.nseq - 1 : 1);
    ev_t *e;
    bar_rit = 0.0f;
    if (!pc.picked) {                            /* a beat of drums to start it */
        int i;
        pc.picked = 1;
        for (i = 0; i < 4; i++)
            if ((e = sched(E_DRUM, at_tick((float)(i * 3))))) {
                char c = PICKUPS[pc.pick][i];
                e->note = c == 't' ? D_TOM_H : c == 'T' ? D_TOM_L : D_SNARE;
                e->vel = c == '.' ? 0.0f : loud(0.5f) * (c == 's' ? 0.55f : 0.85f), e->lane = L_FILL, e->x = e->note, e->lms = 90;
            }
        return (float)at_tick(12.0f);
    }
    if (k == 'E') {                              /* the ending: the verse's last two bars, its seventh again, the last bar */
        static const uint8_t EB[4] = {6, 7, 6, 7};
        b = EB[ib];
        if (ib == 2 && pc.endk == 0)
            bar_rit = 0.10f;
    }
    en_section = (uint8_t)k;
    en_who = (uint8_t)who;
    en_phase = (uint8_t)(k == 'I' || k == 'J' ? PH_INTRO : k == 'E' ? PH_END : PH_BODY);
    len = (float)at_tick((float)BAR - 0.01f);
    if ((e = sched(E_BAR, 0)))
        e->lms = (uint16_t)(len * (1000.0f / EN_SR));
    if (k == 'E' && ib == 3) {
        chord_ev(0, pc.home);
        last_bar(who);
        pc.ended = 1;
        pc.bar++;
        return len;
    }
    chord_ev(0, sec.ch[b][0]);
    if (sec.ch[b][1] != sec.ch[b][0])
        chord_ev(24, sec.ch[b][1]);
    end = ib == sec_bars(k) - 1;
    if (end && k != 'E' && !(k == 'J') && pc.seq[pc.is + 1] != 'E')
        fill = pc.fill = (pc.fill + 1 + tirand(NFILL - 2)) % NFILL;
    x = (k == 'J' ? 0.40f : k == 'I' || k == 'T' ? 0.50f : k == 'A' ? 0.48f : k == 'B' ? 0.64f : k == 'E' ? 0.55f : 0.58f) + 0.18f * prog;
    if (pc.is && ib == 0 && k == 'B')            /* a cymbal as the chorus opens */
        hit(0, D_CRASH, L_HAT, loud(x) * 0.55f, 0.0f);
    bass_bar(b, x + 0.06f);
    drum_bar(b, x, fill, k == 'J' && ib < 2);
    if (k != 'J' || ib >= 2)
        chop_bar(b, x * (k == 'J' ? 0.7f : 1.0f));
    if (k != 'J')
        bubble(b, k == 'S' && pc.bb == BB_HOLD ? BB_LIGHT : pc.bb, x, k == 'B' ? 1.08f : 1.0f);
    switch (k) {
    case 'I':
    case 'T': play_line(&sec.tune, b, who, pc.one[who], k == 'T' || who == LD_PAIR, x); break;
    case 'A':
        play_line(&sec.tune, b, who, pc.one[who], who == LD_ORGAN && pc.na > 2, x);
        answers(b, who, x);
        break;
    case 'B':
        play_line(&sec.tune, b, who, pc.one[who], who != LD_ORGAN || pc.nb_ > 1, x);
        behind(b, who, x);
        break;
    case 'S': play_line(&sec.tune, b, who, pc.solo1[who], 0, x + 0.10f); break;
    case 'E':
        play_line(&sec.tune, b, who, pc.one[who], 1, x);
        if (ib == 1)
            answers(b, who, x);
        break;
    default: break;
    }
    pc.ib = ib + 1;
    pc.bar++;
    if (pc.ib >= sec_bars(k)) {
        pc.ib = 0;
        pc.is++;
        if (en_repeat_on && pc.seq[pc.is] == 'E')   /* repeat: back to the first verse, no ending */
            for (pc.is = 0; pc.seq[pc.is] != 'A'; pc.is++)
                ;
        sec_open();
    }
    return len;
}

/* --------------------------------------------------------- the written music, read --- */
#ifdef EN_HOST
#include <stdio.h>
static int slen(const char *s)
{
    int n = 0;
    while (s && s[n])
        n++;
    return n;
}
static const char *song_line(const song_t *s, int l)
{
    const char *const L[LN_N] = {s->in, s->bi, s->a, s->a2, s->ba, s->ha, s->b, s->bb, s->pb, s->s1, s->s2};
    return L[l];
}
int en_check_songs(void)
{
    static const char *const LNM[LN_N] = {"in", "bi", "a", "a2", "ba", "ha", "b", "bb", "pb", "s1", "s2"};
    static line_t l;
    int i, k, bad = 0;
    for (i = 0; i < T_NSONGS; i++) {
        const song_t *s = &SONGS[i];
        int e = read_chords(s->chi, 4) | read_chords(s->cha, 8) << 4 | read_chords(s->chb, 8) << 8;
        if (e)
            printf("bad chords: %s (%x)\n", s->title, e), bad++;
        for (k = 0; k < LN_N; k++)
            if ((e = read_line(song_line(s, k), &l, k <= LN_INB ? 4 * BAR : 8 * BAR)))
                printf("bad line: %s %s (%d), after %d notes\n", s->title, LNM[k], e, l.n), bad++;
    }
    for (i = 0; i < DR_N; i++)
        if (slen(DRUMS[i].ki) != 32 || slen(DRUMS[i].st) != 32 || slen(DRUMS[i].ha) != 32)
            printf("bad drums %d\n", i), bad++;
    for (i = 0; i < CP_N; i++)
        if (slen(CHOPS[i]) != 32)
            printf("bad chops %d\n", i), bad++;
    for (i = 0; i < BB_N; i++)
        if (slen(BUBS[i]) != 32)
            printf("bad bubble %d\n", i), bad++;
    for (i = 0; i < NFILL; i++)
        if (slen(FILLS[i]) != 16)
            printf("bad fill %d\n", i), bad++;
    return bad;
}
int en_song_note(int s, int line, int n, int *on, int *du, int *semi, uint16_t *pcs)
{
    static line_t l;
    const song_t *g = &SONGS[s];
    pc.home = g->home, pc.key = 0;
    sec.bars = line <= LN_INB ? 4 : 8;
    read_chords(line <= LN_INB ? g->chi : line == LN_B || line == LN_BB || line == LN_PB ? g->chb : g->cha, sec.bars);
    read_line(song_line(g, line), &l, sec.bars * BAR);
    if (n < l.n) {
        int c = chord_at(l.v[n].t, l.v[n].du);
        *on = l.v[n].t, *du = l.v[n].du, *semi = l.v[n].n;
        *pcs = rot((uint16_t)(CH[c].iv | (c == C_V || CH[c].iv == 0x089 ? 0x400 : 0)), CH[c].root);   /* (a seventh is at home there) */
    }
    return l.n;
}
int en_song_key(int s, int k) { return SONGS[s].key[k % 3]; }
int en_song_minor(int s) { return SONGS[s].home != C_I; }
#endif

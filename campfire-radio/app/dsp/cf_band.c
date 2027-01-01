/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CAMPFIRE RADIO: ashtonwallen, 2026 */
/* CAMPFIRE RADIO's players (part of campfire.c): the piece planned (its song, key, rhythm, sections), then each bar
 * composed a little ahead into events. Every bar is 48 ticks: four beats of three steps, four ticks a step. */
#define BAR 48
#define STEP 4
typedef struct {
    int16_t t;                                   /* ticks from the start */
    uint8_t du;                                  /* ticks */
    int8_t n;                                    /* semitones over the "1"; REST */
    char o;                                      /* how the finger gets there: 0 ^ v _ * / */
} tok_t;
#define REST (-99)
#define MAXS 40
static struct {
    int style, ti, key, one, slow;               /* one: a single guitar has the tune as well */
    const song_t *sg;
    const groove_t *gr;
    uint16_t scale, pent;                        /* the song's notes, as intervals over the home */
    int low, one_r, one_l, one_b, cb;            /* the low string; the "1" of the riff, the tune, the bass; the chops */
    float spt;                                   /* samples a tick */
    char seq[MAXS];
    int nseq, is, ib, bar, ended;
    int na, nb_, ng;                             /* how many As, Bs and solos so far */
    int ans[2], ngap, intro, twice;              /* twice: the tune in octaves, on two guitars */
    uint32_t used[4];                            /* what this piece has played: low solos, high ones, answers */
} pc;
static tok_t mel[120], rif[3][40], bas[3][28];   /* the lead's section; the riff, its turn, the neighbour's; the bass's */
static int nmel, nrif[3], nbas[3];
static uint32_t bag[EN_NSTYLES];                 /* which of a preset's songs have been played */
static uint8_t bag_last[EN_NSTYLES], bag_key[EN_NSTYLES];

static int foot(int p, int lo)                   /* a pitch class into the octave from lo */
{
    return lo + ((p - lo) % 12 + 12) % 12;
}
static int in_set(uint16_t m, int n) { return m >> ((n % 12 + 12) % 12) & 1; }
static int beside(uint16_t m, int n, int dir)    /* the set's note next to n (intervals over the home) */
{
    do
        n += dir;
    while (!in_set(m, n));
    return n;
}
static uint16_t song_scale(const song_t *s) { return s->maj ? 0x6B5u : s->low6 ? 0x5ADu : 0x6ADu; }
static int root_at(const song_t *s, const char *u, int b)   /* the bar's chord: its root over the home */
{
    return u && u[b / 2 & 3] == 'x' ? s->x[b & 1] : 0;
}
static int third_of(uint16_t scale, int r) { return in_set(scale, r + 4) && !(r == 0 && !in_set(scale, 4)) ? 4 : 3; }
static uint16_t triad(uint16_t scale, int r)     /* intervals over the home */
{
    return (uint16_t)(1u << r % 12 | 1u << (r + third_of(scale, r)) % 12 | 1u << (r + 7) % 12);
}
static uint16_t to_pcs(uint16_t iv)
{
    uint32_t m = (uint32_t)iv << pc.key;
    return (uint16_t)((m | m >> 12) & 0xFFFu);
}

/* a written line into tokens, from tick t0; *err: 0 if every bar is full and every mark known */
static int read_line(const char *s, int maj, int low6, tok_t *o, int max, int t0, int len, int *err)
{
    static const int8_t DEG[2][7] = {{0, 2, 3, 5, 7, 9, 10}, {0, 2, 4, 5, 7, 9, 10}};
    int n = 0, b = 0, t = 0, bad = 0;
    while (*s) {
        int d = REST, a = 0, du;
        char orn = 0;
        if (*s == ' ') {
            s++;
            continue;
        }
        if (*s == '|') {
            b++, s++;
            bad |= t != b * BAR ? 4 : 0;
            continue;
        }
        if (*s == '^' || *s == 'v' || *s == '_' || *s == '*' || *s == '/')
            orn = *s++;
        if (*s == '#' || *s == 'b')
            a = *s++ == '#' ? 1 : -1;
        if (*s == 'r')
            s++;
        else {
            d = *s++ - '1';
            if (d < 0 || d > 6) {
                bad |= 8;
                break;
            }
            d = DEG[maj][d] + a - (low6 && d == 5);
            if (*s == ',' || *s == '\'')
                d += *s++ == ',' ? -12 : 12;
        }
        du = *s == 's' ? 2 : *s == 'e' ? 4 : *s == 'q' ? 8 : *s == 'h' ? 16 : *s == 'w' ? 32 : 0;
        if (!du) {
            bad |= 16;
            break;
        }
        if (*++s == '.')
            du += du / 2, s++;
        if (orn == '_' && (!n || o[n - 1].n == REST || o[n - 1].n == d))
            bad |= 128;                          /* (nothing to move the finger from) */
        if (n < max) {
            o[n].t = (int16_t)(t0 + t), o[n].du = (uint8_t)du, o[n].n = (int8_t)d, o[n].o = orn;
            n++;
        } else
            bad |= 32;
        t += du;
    }
    *err = bad | (t != len ? 64 : 0);
    return n;
}

/* the bar's time: samples from its start to a tick. Lope: each beat's second and third notes come early, so that the
 * three are neither even nor four-square */
static float bar_rit;
static int32_t at_tick(float t)
{
    float s = pf(P_LOPE), b = fm_floorf(t * (1.0f / 12.0f)) * 12.0f, u = t - b, m1 = 4.0f - 0.95f * s, m2 = 8.0f - 1.05f * s;
    if (u < 4.0f)
        u *= m1 * 0.25f;
    else if (u < 8.0f)
        u = m1 + (u - 4.0f) * (m2 - m1) * 0.25f;
    else
        u = m2 + (u - 8.0f) * (12.0f - m2) * 0.25f;
    t = b + u;
    return (int32_t)((t + bar_rit * t * t * (1.0f / (2.0f * (float)BAR))) * pc.spt);
}
static int32_t hum(float ms) { return (int32_t)((frand() * 2.0f - 1.0f) * ms * 44.1f); }
static int32_t ms_s(float ms) { return (int32_t)(ms * 44.1f); }
static float loud(float x)                       /* loudness: x 0..1 the music's level here, Dynamics how far it goes */
{
    float d = pf(P_DYN), lo = 0.46f - 0.22f * d, hi = lo + 0.2f + 0.42f * d;
    return fm_clampf(lo + (hi - lo) * x, 0.05f, 1.0f) * (0.95f + 0.1f * frand());
}
static float accent(int on)                      /* the beat, the note before it, the one in the middle */
{
    return on % 24 == 0 ? 1.0f : on % 12 == 0 ? 0.95f : on % 12 == 8 ? 0.88f : 0.82f;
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

/* who plays: the first so many of the preset's own list */
static int has(char c)
{
    const char *w = sty(pc.style)->who;
    int i, n = par[P_FULL];
    for (i = 0; w[i] && i < n; i++)
        if (w[i] == c)
            return i + 1;
    return 0;
}

/* ------------------------------------------------------------ guitars --- */
/* a note on a string, and how the finger gets to it. rel: the note's place over the home, for the finger's other one */
static void string_note(int t, int du, int ch, int note, int rel, float vel, int lane, int tone, char o, int32_t ex, float ring)
{
    int32_t a = at_tick((float)t) + ex, g = at_tick((float)t + (float)du * ring) + ex - a;
    int kind = ORN_NONE, type = E_STR, from = 0, near = 0;
    float ms = 0.0f, bend = pf(P_BEND);
    ev_t *e;
    if ((o == '*' || o == '/') && (bend <= 0.0f || trand() > 0.35f + 1.3f * bend))
        o = bend > 0.0f && o == '*' ? '^' : 0;   /* (with fewer bends, some are hammered instead) */
    if (o == '_')
        type = E_SLUR, kind = ORN_SLUR;
    else if (o == '^' && bend > 0.0f)
        near = rel - beside(in_set(pc.pent, rel) ? pc.pent : pc.scale, rel, -1), kind = ORN_HAMMER;
    else if (o == 'v' && bend > 0.0f)
        near = rel - beside(in_set(pc.pent, rel) ? pc.pent : pc.scale, rel, 1), kind = ORN_PULL;
    else if (o == '*')
        from = clampi(rel - beside(pc.scale, rel, -1), 1, 2), ms = 130.0f, kind = ORN_BEND;
    else if (o == '/')
        from = clampi(rel - beside(pc.pent, rel, -1), 1, 3), ms = 75.0f, kind = ORN_SLIDE;
    dbg(t, lane, note, vel, du, kind);
    if (g < 1300)
        g = 1300;
    if (!(e = sched(type, a)))
        return;
    e->gate = g, e->note = (uint8_t)note, e->vel = vel, e->chan = (uint8_t)ch, e->tone = (uint8_t)tone;
    e->from = (int8_t)from, e->ms = ms, e->lane = (uint8_t)lane, e->x = (uint8_t)(type == E_SLUR), e->lms = (uint16_t)len_ms(g);
    if (near) {                                  /* the small note first, then the finger down (or off) */
        int32_t late = ms_s(52.0f);
        if (late > g / 3)
            late = g / 3;
        e->note = (uint8_t)(note - near), e->vel = vel * 0.92f;
        if (!(e = sched(E_SLUR, a + late)))
            return;
        e->gate = g - late, e->note = (uint8_t)note, e->vel = vel, e->chan = (uint8_t)ch, e->lane = L_N;
    }
}
static int tune_rests(int b, int half)           /* nothing in the lead's line sounds in this half of the bar */
{
    int i, t0 = b * BAR + half * 24, t1 = t0 + 24;
    for (i = 0; i < nmel; i++)
        if (mel[i].n != REST && mel[i].t < t1 && mel[i].t + (mel[i].t < t0 ? clampi(mel[i].du, 0, 30) : mel[i].du) > t0)
            return 0;
    return 1;
}
/* the riff guitar: the thumb on the low string, the fingers' riff over it. gaps: one guitar has the tune as well, so
 * the thumb keeps a softer pulse going and the fingers put the riff's busier half where the tune rests */
static void riff_note(const tok_t *k, int on, int first, float x, float v)
{
    static int ch = 3;
    char o = first && k->o == '_' ? 0 : k->o;
    if (o != '_')
        ch = k->n < -2 ? 2 : k->n < 4 ? 3 : k->n < 9 ? 4 : 5;
    string_note(on, k->du, ch, pc.one_r + k->n, k->n, loud(x) * accent(on) * (o == '_' ? 0.74f : 0.86f) * v, L_RIFF, TN_FING, o, hum(2.0f),
                1.7f);
}
static void riff_bar(int b, int u, int r, float x, int gaps)
{
    const char *th = pc.sg->th + (b & 1) * 12;
    int i, h, n[2] = {0, 0}, lo = pc.low + r, ring_to, t0 = (b & 1) * BAR;
    if (lo - 12 >= 40 && r)
        lo -= 12;
    for (i = 0; i < 12; i++)
        if (th[i] != '.') {
            int t = i * STEP, k, clash = 0;
            for (k = 0; k < nrif[u] && !gaps; k++)   /* (where the riff itself is on that note) */
                clash |= rif[u][k].t == t0 + t && rif[u][k].n != REST && pc.one_r + rif[u][k].n <= lo + 2;
            if (clash)
                continue;
            for (ring_to = i + 1; ring_to < 12 && (th[ring_to] == '.' || (th[ring_to] == 'h') != (th[i] == 'h')); ring_to++)
                ;
            string_note(t, (ring_to - i) * STEP, th[i] == 'h', lo + (th[i] == 'h' ? 12 : 0), 0,
                        loud(x) * (th[i] == 'L' ? 0.70f : th[i] == 'h' ? 0.52f : 0.50f) * (i % 6 ? 0.9f : 1.0f), L_THUMB, TN_THUMB, 0,
                        hum(2.0f), 1.05f);
        }
    for (i = 0; i < nrif[u]; i++) {
        int on = rif[u][i].t - t0;
        if (on < 0 || on >= BAR || rif[u][i].n == REST)
            continue;
        if (gaps)
            n[on / 24]++;
        else
            riff_note(&rif[u][i], on, 0, x, 1.0f);
    }
    if (!gaps)
        return;
    for (i = 1; i < 4; i += 2)                   /* the pulse: the octave on two, the fifth on four */
        if (th[i * 3] == '.')
            string_note(i * 12, 12, 1, lo + (i == 1 ? 12 : 7), 0, loud(x) * 0.34f, L_THUMB, TN_THUMB, 0, hum(2.0f), 1.0f);
    h = n[1] > n[0];
    for (i = 0; i < nrif[u]; i++) {
        int on = rif[u][i].t - t0 - h * 24, k;
        if (on >= 0 && on < 24 && rif[u][i].n != REST)
            for (k = 0; k < 2; k++)
                if (tune_rests(b, k) && (k || !tune_rests(b, 1)))   /* (in an empty bar, its second half) */
                    riff_note(&rif[u][i], on + k * 24, on == 0, x, 0.85f);
    }
}
/* the tune or a solo, on the lead guitar; twice: the second guitar with it, an octave down */
static void lead_bar(int b, float x)
{
    int i, ch = 6;
    for (i = 0; i < nmel; i++) {
        const tok_t *k = &mel[i];
        int on = k->t - b * BAR, p = pc.one_l + k->n;
        char o = k->o;
        float v;
        int32_t ex = ms_s(5.0f) + hum(3.0f);
        if (on < 0 || on >= BAR || k->n == REST)
            continue;
        if (!o && k->du >= 12 && !(i && mel[i - 1].n == k->n) && trand() < 0.22f * pf(P_BEND))   /* a long note leant into */
            o = in_set(pc.pent, k->n) && beside(pc.scale, k->n, -1) == k->n - 2 ? '*' : '^';
        v = loud(x) * accent(on) * (o == '_' ? 0.82f : 1.0f);
        if (o != '_' && i && mel[i - 1].n != REST && (k->n - mel[i - 1].n > 4 || mel[i - 1].n - k->n > 4))
            ch ^= 1;                             /* (over to the next string) */
        string_note(on, k->du, ch, p, k->n, v, L_LEAD, TN_LEAD, o, ex, 0.96f);
        if (pc.twice)
            string_note(on, k->du, ch + 2, p - 12, k->n, v * 0.72f, L_ANS, TN_LEAD, o, ex + ms_s(4.0f), 0.96f);
    }
}
static void answer(int b, int half, float x, int who)   /* a short phrase in a rest */
{
    static tok_t tk[16];
    const char *const *l = pc.sg->maj ? ANS_MAJ : ANS_MIN;
    int e, n = read_line(l[pc.ans[pc.ngap++ & 1]], pc.sg->maj, pc.sg->low6, tk, NA(tk), 0, 24, &e), i, ch = who ? 8 : 6;
    for (i = 0; i < n; i++)
        if (tk[i].n != REST)
            string_note(half * 24 + tk[i].t, tk[i].du, ch, pc.one_l + tk[i].n, tk[i].n, loud(x) * accent(tk[i].t) * (tk[i].o == '_' ? 0.8f : 0.95f),
                        who ? L_ANS : L_LEAD, TN_LEAD, tk[i].o, ms_s(6.0f) + hum(3.0f), 0.95f);
    (void)b;
}
static void chop_bar(int b, int r, float x)      /* the second guitar: scratches, and a short chord */
{
    const char *s = pc.sg->ch + (b & 1) * 12;
    uint16_t m = triad(pc.scale, r);
    int i, k, n[3], p = pc.cb - 1;
    for (k = 0; k < 3; k++)
        p = beside(m, p - pc.key + 120, 1) + pc.key - 120, n[k] = p;
    for (i = 0; i < 12; i++)
        if (s[i] != '.') {
            int up = i & 1, o = s[i] == 'o';
            for (k = 0; k < 3; k++) {
                int j = up ? 2 - k : k;
                float v = loud(x) * (o ? 0.62f : 0.5f) * (k == 2 ? 1.0f : 0.85f);
                ev_t *e;
                int32_t a = at_tick((float)(i * STEP)) + ms_s(2.0f + 4.5f * (float)k) + hum(1.5f), g = ms_s(o ? 120.0f : 45.0f);
                dbg(i * STEP, L_CHOP, n[j], v, STEP, o ? 0 : 1);
                if (!(e = sched(E_STR, a)))
                    return;
                e->chan = (uint8_t)(10 + j), e->note = (uint8_t)n[j], e->vel = v, e->gate = g, e->tone = o ? TN_CHORD : TN_MUTE;
                e->lane = k ? L_N : L_CHOP, e->x = (uint8_t)!o, e->lms = (uint16_t)len_ms(g);
            }
        }
}

/* --------------------------------------------------------------- bass --- */
static void bass_note(int t, int du, int p, float v)
{
    int32_t a = at_tick((float)t), g = at_tick((float)t + (float)du * 0.93f) - a;
    ev_t *e;
    while (p < 28)
        p += 12;
    dbg(t, L_BASS, p, v, du, 0);
    if (!(e = sched(E_BASS, a + ms_s(2.0f) + hum(1.5f))))
        return;
    e->note = (uint8_t)p, e->vel = v, e->gate = g, e->lane = L_BASS, e->lms = (uint16_t)len_ms(g);
}
static void bass_bar(int b, int u, float x)
{
    int i;
    for (i = 0; i < nbas[u]; i++) {
        int on = bas[u][i].t - (b & 1) * BAR;
        if (on >= 0 && on < BAR && bas[u][i].n != REST)
            bass_note(on, bas[u][i].du, pc.one_b + bas[u][i].n, loud(x) * accent(on));
    }
}

/* --------------------------------------------------------------- drums --- */
static void hit(int t, int d, int lane, float v, int32_t ex)
{
    ev_t *e = sched(E_DRUM, at_tick((float)t) + ex);
    dbg(t, lane, d, v, 3, 0);
    if (!e)
        return;
    e->note = (uint8_t)d, e->vel = fm_clampf(v, 0.0f, 1.0f), e->lane = (uint8_t)lane, e->lms = 90;
}
enum { Y_RIFF = 1, Y_SEC = 2, Y_BASS = 4, Y_CALA = 8, Y_DRUM = 16, Y_CLAP = 32, Y_SHAK = 64, Y_KIT = 128 };
static void drum_bar(int b, int y, float x, int fill)
{
    const groove_t *g = pc.gr;
    int i, o = (b & 1) * 12;
    for (i = 0; i < 12; i++) {
        int t = i * STEP;
        char c;
        if ((y & Y_CALA) && (c = fill ? g->fl[i] : g->ca[o + i]) != '.')
            hit(t, c == 'O' || c == 'o' ? D_FIST : i % 3 == 1 ? D_TAP2 : D_TAP, L_CALA,
                loud(x) * (c == 'O' ? 0.95f : c == 'o' ? 0.62f : c == 'T' ? 0.85f : 0.5f), hum(1.5f));
        if ((y & Y_DRUM) && (c = fill ? g->fh[i] : g->hd[o + i]) != '.')
            hit(t, c == 'D' ? D_LOW : c == 'd' ? D_HIGH : D_SLAP, L_DRUM,
                loud(x) * accent(t) * (c == 'd' ? 0.72f : c == 's' ? 0.80f : 0.92f), ms_s(2.0f) + hum(2.0f));
        if ((y & Y_CLAP) && (c = g->cl[o + i]) != '.')
            hit(t, D_CLAP, L_CLAP, c == 'X' ? 0.40f + 0.45f * loud(x) : 0.24f + 0.20f * loud(x), hum(1.5f));
        if ((y & Y_SHAK) && (c = g->sh[o + i]) != '.')
            hit(t, D_SHAKER, L_SHAK, loud(x) * (c == 'x' ? 0.85f : 0.45f), hum(2.0f));
        if (y & Y_KIT) {
            if (g->ki[o + i] != '.')
                hit(t, D_KICK, L_KIT, loud(x) * 0.9f, hum(1.0f));
            if ((c = g->sn[o + i]) != '.')
                hit(t, c == 's' ? D_SNARE : D_RIM, L_KIT, loud(x) * 0.85f, hum(1.5f));
            if ((c = g->ha[o + i]) != '.')
                hit(t, c == 'o' ? D_OPEN : D_HAT, L_KIT, loud(x) * accent(t) * 0.62f, hum(1.5f));
        }
    }
}

/* ------------------------------------------------------------ planning --- */
static void tempo_set(void)
{
    en_bpm = (uint8_t)par[P_TEMPO];
    pc.spt = EN_SR * 60.0f / ((float)par[P_TEMPO] * 12.0f);
}
static int sec_bars(int k) { return k == 'E' || k == 'R' || (k == 'I' && pc.slow) ? 4 : 8; }
/* who plays in bar b of this section */
static int layers(int k, int b)
{
    static const char WHO[7] = {'r', 'b', 'c', 'd', 'h', 's', 'k'};
    static const uint8_t Y[7] = {Y_RIFF, Y_BASS, Y_CALA, Y_DRUM, Y_CLAP, Y_SHAK, Y_KIT};
    int y = Y_RIFF, i, late = sec_bars(k) == 4 ? 1 : 2;
    for (i = 1; i < 7; i++) {
        int p = has(WHO[i]);
        if (!p)
            continue;
        if (k == 'I') {
            /* who starts: the riff, the others one after another; the hands or a drum, then the riff; the riff alone,
             * then everyone */
            int at = pc.intro == 2 ? 2 * late : pc.intro == 1 && p == 2 + (sty(pc.style)->who[1] == 'l') ? 0 : clampi(p - 1, 1, 3) * late;
            if (b < at)
                continue;
        }
        if (k == 'K' && ((Y[i] & (Y_BASS | Y_KIT)) || ((Y[i] & Y_CALA) && (has('h') || has('d')))))
            continue;                            /* the break: the riff, hands and the hand drum */
        if (Y[i] == Y_CLAP && p > 3 && !(k == 'B' || k == 'R' || k == 'K' || (k == 'A' && pc.na > 2) || (k == 'H')))
            continue;                            /* (the hands come and go, where there are many players) */
        y |= Y[i];
    }
    if (k == 'I' && pc.intro == 1 && b < late && y != Y_RIFF)
        y &= ~Y_RIFF;
    if (has('g') && k != 'I' && k != 'K' && !(k == 'A' && pc.na == 1 && b < 4))
        y |= Y_SEC;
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
static void mel_add(const char *s, int b, int bars)   /* a written line into the lead's, from bar b */
{
    int e;
    nmel += read_line(s, pc.sg->maj, pc.sg->low6, mel + nmel, NA(mel) - nmel, b * BAR, bars * BAR, &e);
}
static int reach(const char *const *l, int n)    /* a high one the neck has the frets for: nothing over D6 or so */
{
    int k, i, j, far;
    for (j = 0; j < n; j++) {
        k = fresh(1, n);
        for (i = far = 0; l[k][i]; i++)
            far |= l[k][i] == '5' && l[k][i + 1] == '\'';
        if (!far || pc.one_l + 19 <= 86)
            break;
    }
    return k;
}
static const char *solo(int high)                /* four bars of a solo */
{
    if (pc.sg->maj)
        return high ? HIGH_MAJ[reach(HIGH_MAJ, NA(HIGH_MAJ))] : LOW_MAJ[fresh(0, NA(LOW_MAJ))];
    if (pc.slow)
        return SLOW_MIN[fresh(0, NA(SLOW_MIN))];
    return high ? HIGH_MIN[reach(HIGH_MIN, NA(HIGH_MIN))] : LOW_MIN[fresh(0, NA(LOW_MIN))];
}
static void sec_open(void)                       /* the section now: what the lead will play in it */
{
    int k = pc.seq[pc.is];
    pc.na += k == 'A', pc.nb_ += k == 'B', pc.ng += k == 'G' || k == 'H';
    nmel = 0;
    if (k == 'A')
        mel_add(pc.na & 1 ? pc.sg->a : pc.sg->a2, 0, 8);
    else if (k == 'B')
        mel_add(pc.sg->b, 0, 8);
    else if (k == 'G' || k == 'H') {
        mel_add(solo(k == 'H'), 0, 4);
        mel_add(solo(k == 'H'), 4, 4);
    } else if (k == 'K')
        mel_add(solo(0), 4, 4);
    pc.twice = has('g') && has('l') && (k == 'B' || (k == 'A' && pc.na > 2));
    pc.ans[0] = fresh(2, NA(ANS_MIN));           /* (as many of each) */
    pc.ans[1] = fresh(2, NA(ANS_MIN));
    pc.ngap = 0;
}
static void plan(void)
{
    /* solos, the riff alone (R), the break (K), and back to the tune */
    static const char *const GRP[4] = {"GHAB", "KGAB", "RGHB", "GRAB"};
    float bar_s = pc.spt * (float)BAR / EN_SR;
    int want = (int)((float)LEN_MIN[clampi(par[P_LENGTH], 0, 4)] * 60.0f / bar_s), bars, n = 0, g = tirand(4), k, i, len;
    pc.seq[n++] = 'I', pc.seq[n++] = 'A';
    bars = sec_bars('I') + 8 + 8 + 4;            /* (with the last verse and the close) */
    if (bars + 20 <= want + 4)
        pc.seq[n++] = 'R', pc.seq[n++] = 'A', bars += 12;
    if (bars + 8 <= want + 4)
        pc.seq[n++] = 'B', bars += 8;
    for (i = 0; i < 9 && n + 4 <= MAXS - 4; i++, g = (g + 1 + tirand(3)) % 4) {
        for (k = 0, len = 0; k < 4; k++)
            len += sec_bars(GRP[g][k]);
        if (bars + len > want + 4)
            break;
        for (k = 0; k < 4; k++)
            pc.seq[n++] = GRP[g][k];
        bars += len;
    }
    if (bars + 8 <= want + 5) {                  /* room for one or two more */
        pc.seq[n++] = 'G', bars += 8;
        if (bars + 8 <= want + 5)
            pc.seq[n++] = 'H', bars += 8;
    } else if (pc.seq[n - 1] == 'A')
        pc.seq[n++] = 'R', bars += 4;
    k = pc.seq[n - 1];                           /* (ending on the verse, or the answering tune) */
    pc.seq[n++] = k != 'B' && !tirand(3) ? 'B' : 'A';
    pc.seq[n++] = 'E';
    pc.nseq = n;
    en_track_len_ms = (uint32_t)((float)bars * bar_s * 1000.0f + 1600.0f);
}
static void band_init(void)
{
    __builtin_memset(bag, 0, sizeof bag);
    __builtin_memset(bag_last, 255, sizeof bag_last);
    __builtin_memset(bag_key, 255, sizeof bag_key);
}
static void song_read(const song_t *s)           /* the riffs and the bass */
{
    const char *const r[3] = {s->ra, s->ra2, s->rx}, *const b[3] = {s->ba, s->ba2, s->bx};
    int i, e;
    for (i = 0; i < 3; i++) {
        nrif[i] = read_line(r[i], s->maj, s->low6, rif[i], NA(rif[i]), 0, 2 * BAR, &e);
        nbas[i] = read_line(b[i], s->maj, s->low6, bas[i], NA(bas[i]), 0, 2 * BAR, &e);
    }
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
    guitar_t = s->gt;
    /* the song: one of the preset's not yet played, all before any comes round again */
    while (n < 4 && s->song[n] != S_NONE)
        n++;
    if ((bag[style_i] & ((1u << n) - 1u)) == (1u << n) - 1u)
        bag[style_i] = 0;
    k = tirand(n);
    for (i = 0; i < n && ((bag[style_i] >> k & 1u) || k == bag_last[style_i]); i++)
        k = (k + 1) % n;
    bag[style_i] |= 1u << k;
    bag_last[style_i] = (uint8_t)k;
    pc.ti = s->song[k];
#ifdef EN_HOST
    if (en_force_tune >= 0)
        pc.ti = en_force_tune;
#endif
    pc.sg = &SONGS[pc.ti];
    pc.scale = song_scale(pc.sg);
    pc.pent = pc.sg->maj ? 0x295u : 0x4A9u;
    k = tirand(3);
    if (s->key[k] == bag_key[style_i])
        k = (k + 1) % 3;
    pc.key = s->key[k];
    bag_key[style_i] = (uint8_t)pc.key;
    k = s->grv[tirand(2)];
    pc.gr = &GROOVES[k];
    pc.slow = k == G_SLOW;
    song_read(pc.sg);
    pc.low = foot(pc.key, 38);                   /* the low string, D2 up; the riff's "1" an octave over it */
    pc.one_r = pc.low + 12;
    pc.one_l = pc.one_r + 12;                    /* the tune and the solos clear of it, an octave higher */
    pc.one_b = foot(pc.key, 32);
    pc.cb = 57;
    pc.intro = tirand(3);
    pc.one = !has('l');
    tempo_set();
    plan();
    en_key = (uint8_t)pc.key;
    en_major = pc.sg->maj;
    en_tune = (uint8_t)pc.ti;
    en_look = s->look;
    sec_open();
    en_track_ms = 0;
    pstart = en_now_ms;
    en_phase = PH_INTRO;
    en_section = 'I';
    en_tracks_played++;
}

/* the last bar: everyone on the one, left to ring */
static void last_bar(void)
{
    static const int8_t R[4] = {0, 7, 12, 19};
    int k, roll = pc.slow || !has('b');
    float v = loud(0.7f);
    for (k = 0; k < 4; k++) {
        ev_t *e = sched(E_STR, ms_s((float)k * (roll ? 42.0f : 11.0f)));
        int p = pc.low + R[k];
        dbg(0, k ? L_RIFF : L_THUMB, p, v * 0.7f, BAR, 0);
        if (e)
            e->chan = (uint8_t)(k ? k + 1 : 0), e->note = (uint8_t)p, e->vel = v * 0.72f, e->gate = -1, e->tone = k ? TN_FING : TN_THUMB,
            e->lane = k ? L_RIFF : L_THUMB, e->lms = 1600;
    }
    string_note(0, BAR, 6, pc.one_l, 0, v * 0.9f, L_LEAD, TN_LEAD, 0, ms_s(roll ? 170.0f : 6.0f), 1.0f);
    if (has('b'))
        bass_note(0, BAR, pc.one_b, v);
    if (has('c'))
        hit(0, D_FIST, L_CALA, v, 0);
    if (has('d'))
        hit(0, D_LOW, L_DRUM, v, 0);
    if (has('h') && !roll)
        hit(0, D_CLAP, L_CLAP, 0.6f, 0);
    if (has('k'))
        hit(0, D_KICK, L_KIT, v, 0), hit(0, D_OPEN, L_KIT, v * 0.8f, 0);
}

/* the next bar, all of it: its length in samples */
static float compose(void)
{
    int k = pc.seq[pc.is], b = pc.ib, n = sec_bars(k), y, r, u, i, gaps, fill;
    float x, len, prog = (float)pc.is / (float)(pc.nseq > 1 ? pc.nseq - 1 : 1);
    const char *un = k == 'A' ? pc.sg->ua : k == 'B' ? pc.sg->ub : 0;
    uint16_t tri;
    ev_t *e;
    bar_rit = k == 'E' && pc.slow ? (b == 1 ? 0.06f : b == 2 ? 0.20f : 0.0f) : 0.0f;
    en_section = (uint8_t)k;
    en_phase = (uint8_t)(k == 'I' ? PH_INTRO : k == 'E' ? PH_END : PH_BODY);
    len = (float)at_tick((float)BAR - 0.01f);
    pc.one = !has('l');
    r = root_at(pc.sg, un, b);
    tri = triad(pc.scale, r);
#ifdef EN_HOST
    if (en_dbg_bar)
        en_dbg_bar(pc.bar, (pc.key + r) % 12, third_of(pc.scale, r) == 3, to_pcs(tri), to_pcs(pc.scale), k, b);
#endif
    if ((e = sched(E_BAR, 0)))
        e->pcs = to_pcs(tri), e->note = (uint8_t)((pc.key + r) % 12), e->x = third_of(pc.scale, r) == 3;
    if (k == 'E' && b == 3) {
        last_bar();
        pc.ended = 1;
        pc.bar++;
        return len;
    }
    y = layers(k, b);
    fill = b == 7 && k != 'I' && pc.is + 1 < pc.nseq;
    x = (k == 'I' ? 0.40f : k == 'A' ? 0.50f : k == 'B' ? 0.60f : k == 'K' ? 0.42f : k == 'R' ? 0.50f : k == 'E' ? 0.56f : 0.62f) + 0.18f * prog;
    u = un && un[b / 2] == 'x' ? 2 : b / 2 == n / 2 - 1;   /* (the turn: the last two bars) */
    if (k == 'E' && b == 2) {                    /* the riff's turn once more, everyone on it */
        for (i = 0; i < nrif[1]; i++) {
            const tok_t *t = &rif[1][i];
            int on = t->t - BAR, p;
            if (on < 0 || t->n == REST)
                continue;
            string_note(on, t->du, t->o == '_' || t->n < 4 ? 3 : 4, pc.one_r + t->n, t->n, loud(x) * accent(on), L_RIFF, TN_FING, t->o, 0, 1.2f);
            if (!pc.one)
                string_note(on, t->du, 6, pc.one_l + t->n, t->n, loud(x) * accent(on) * 0.9f, L_LEAD, TN_LEAD, t->o,
                            ms_s(4.0f), 0.96f);
            p = pc.one_b + t->n;
            if (has('b'))
                bass_note(on, t->du, p > 50 ? p - 12 : p, loud(x) * accent(on));
        }
        drum_bar(b, y & ~(Y_KIT | Y_SHAK), x, 1);
    } else {
        gaps = pc.one && par[P_LEAD] > 0 && (k == 'A' || k == 'B' || k == 'G' || k == 'H' || (k == 'K' && b >= 4));
        if (y & Y_RIFF)
            riff_bar(b, u, r, x * (k == 'I' || k == 'R' || k == 'K' ? 1.25f : 0.92f), gaps);
        if (nmel)
            lead_bar(b, x + (pc.one ? 0.0f : 0.06f));
        if (y & Y_BASS)
            bass_bar(b, u, x);
        if ((y & Y_SEC) && !pc.twice)
            chop_bar(b, r, x);
        drum_bar(b, y, x, fill);
        if (!r && !pc.one && par[P_ANS] > 0 && k != 'I' && k != 'E') {
            int g = (y & Y_SEC) != 0;
            for (i = 0; i < 2; i++)
                if ((k == 'R' || k == 'K' ? i && (b & 1) && (g || k == 'R') : g) && tune_rests(b, i) &&
                    !(k == 'K' && b == 3) && trand() < 0.25f + 0.95f * pf(P_ANS))
                    answer(b, i, x * 0.9f, g);
        }
    }
    pc.ib = b + 1;
    pc.bar++;
    if (pc.ib >= n) {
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
static int line_check(const char *what, const char *part, const char *s, int maj, int low6, int bars, int half)
{
    static tok_t tk[130];
    int e, n = read_line(s, maj, low6, tk, NA(tk), 0, half ? 24 : bars * BAR, &e);
    (void)n;
    if (e)
        printf("bad %s, %s (%d): %s\n", what, part, e, s);
    return e != 0;
}
static int strip_check(const char *what, const char *part, const char *s, int want, const char *known)
{
    int n = 0, bad = 0, k;
    for (; s && s[n]; n++) {
        for (k = 0; known[k] && known[k] != s[n]; k++)
            ;
        bad |= !known[k];
    }
    if (!s || n != want || bad)
        printf("bad %s, %s: %d steps, not %d: %s\n", what, part, n, want, s ? s : "(none)"), bad = 1;
    return bad;
}
int en_check_tunes(void)
{
    int i, bad = 0;
    char nm[24];
    for (i = 0; i < S_N; i++) {
        const song_t *s = &SONGS[i];
#define L(f, n) bad += line_check(s->title, #f, s->f, s->maj, s->low6, n, 0)
        L(ra, 2); L(ra2, 2); L(rx, 2); L(ba, 2); L(ba2, 2); L(bx, 2); L(a, 8); L(a2, 8); L(b, 8);
#undef L
        bad += strip_check(s->title, "th", s->th, 24, ".Llh") + strip_check(s->title, "ch", s->ch, 24, ".xo");
        bad += strip_check(s->title, "ua", s->ua, 4, "1x") + strip_check(s->title, "ub", s->ub, 4, "1x");
    }
#define LINES(a, maj, n, half) for (i = 0; i < NA(a); i++) put_u(nm, (uint32_t)i), bad += line_check(#a, nm, a[i], maj, 0, n, half)
    LINES(LOW_MIN, 0, 4, 0); LINES(HIGH_MIN, 0, 4, 0); LINES(SLOW_MIN, 0, 4, 0); LINES(LOW_MAJ, 1, 4, 0); LINES(HIGH_MAJ, 1, 4, 0);
    LINES(ANS_MIN, 0, 0, 1); LINES(ANS_MAJ, 1, 0, 1);
#undef LINES
    for (i = 0; i < G_N; i++) {
        const groove_t *g = &GROOVES[i];
        put_s(put_u(put_s(nm, "rhythm "), (uint32_t)i), "");
        bad += strip_check(nm, "ca", g->ca, 24, ".OoTt") + strip_check(nm, "hd", g->hd, 24, ".Dds") + strip_check(nm, "cl", g->cl, 24, ".Xx");
        bad += strip_check(nm, "sh", g->sh, 24, ".xo") + strip_check(nm, "ki", g->ki, 24, ".x") + strip_check(nm, "sn", g->sn, 24, ".sr");
        bad += strip_check(nm, "ha", g->ha, 24, ".xo") + strip_check(nm, "fl", g->fl, 12, ".OoTt") + strip_check(nm, "fh", g->fh, 12, ".Dds");
    }
    return bad;
}
/* a song's notes, for the tests: n's start and length in ticks and its semitones over the home; how many there are.
 * part 0 the verse, 1 told again, 2 the answering tune */
int en_tune_note(int t, int part, int n, int *on, int *du, int *semi, uint16_t *pcs)
{
    const song_t *s = &SONGS[t];
    int i, k = 0;
    pc.sg = s, pc.key = 0, pc.scale = song_scale(s);
    nmel = 0;
    mel_add(part == 0 ? s->a : part == 1 ? s->a2 : s->b, 0, 8);
    for (i = 0; i < nmel; i++)
        if (mel[i].n != REST && k++ == n) {
            *on = mel[i].t, *du = mel[i].du, *semi = mel[i].n;
            *pcs = triad(pc.scale, root_at(s, part == 2 ? s->ub : s->ua, mel[i].t / BAR));
        }
    return k;
}
#endif

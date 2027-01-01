/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SPACE-AGE LOUNGE: ashtonwallen, 2027 */
/* The arranger (included by space.c): it reads a written tune, decides who plays what in each of its sections and
 * schedules the piece a bar at a time. Everything is in ticks, twelve a quarter note. */

enum { H_ONE, H_OCT, H_THIRD, H_SIX, H_BLOCK };
#define REST 127
typedef struct {
    uint8_t t, len;
    int8_t n;                                    /* semitones over middle C, in C; REST */
} nt_t;
/* chords: how each is voiced, which notes a tune over it is harmonized with, and its scale */
typedef struct {
    const char *n;
    uint8_t v[4], b[4];
    uint16_t scale;
} qual_t;
#define SC7(a, b, c, d, e, f, g) (1u << a | 1u << b | 1u << c | 1u << d | 1u << e | 1u << f | 1u << g)
enum { Q_M7, Q_MM7, Q_M7B5, Q_MI7, Q_MI6, Q_6, Q_9SUS, Q_9, Q_13, Q_7S11, Q_7S5, Q_7B9, Q_DIM, Q_N };
static const qual_t QUAL[Q_N] = {
    {"M7", {4, 7, 11, 2}, {0, 4, 7, 11}, SC7(0, 2, 4, 6, 7, 9, 11)},
    {"mM7", {3, 7, 11, 2}, {0, 3, 7, 11}, SC7(0, 2, 3, 5, 7, 9, 11)},
    {"m7b5", {3, 6, 10, 0}, {0, 3, 6, 10}, SC7(0, 2, 3, 5, 6, 8, 10)},
    {"m7", {3, 7, 10, 2}, {0, 3, 7, 10}, SC7(0, 2, 3, 5, 7, 9, 10)},
    {"m6", {3, 7, 9, 2}, {0, 3, 7, 9}, SC7(0, 2, 3, 5, 7, 9, 11)},
    {"6", {4, 7, 9, 2}, {0, 4, 7, 9}, SC7(0, 2, 4, 5, 7, 9, 11)},
    {"9sus", {5, 7, 10, 2}, {2, 5, 7, 10}, SC7(0, 2, 4, 5, 7, 9, 10)},
    {"9", {4, 7, 10, 2}, {2, 4, 7, 10}, SC7(0, 2, 4, 5, 7, 9, 10)},
    {"13", {4, 9, 10, 2}, {2, 4, 9, 10}, SC7(0, 2, 4, 5, 7, 9, 10)},
    {"7#11", {4, 6, 10, 2}, {2, 4, 6, 10}, SC7(0, 2, 4, 6, 7, 9, 10)},
    {"7#5", {4, 8, 10, 2}, {0, 4, 8, 10}, 1u << 0 | 1u << 2 | 1u << 4 | 1u << 6 | 1u << 8 | 1u << 10},
    {"7b9", {4, 7, 10, 1}, {1, 4, 7, 10}, 1u << 0 | 1u << 1 | 1u << 3 | 1u << 4 | 1u << 6 | 1u << 7 | 1u << 9 | 1u << 10},
    {"dim", {0, 3, 6, 9}, {0, 3, 6, 9}, 1u << 0 | 1u << 2 | 1u << 3 | 1u << 5 | 1u << 6 | 1u << 8 | 1u << 9 | 1u << 11},
};
typedef struct {
    uint8_t root, bass, q;                       /* pitch classes, in C */
    const char *s;
} ch_t;

/* a section: who has the tune and how it is harmonized, who answers, what the rest do */
typedef struct {
    uint8_t k;                                   /* its letter in the plan */
    uint8_t bars, mel, harm, ans, aharm;
    uint8_t dbl;                                 /* the strings double the tune */
    uint8_t str, cho, comp, perc, bass;          /* 0 none; comp: 1 light, 2 full, 3 notes one by one */
    uint8_t flip, trade;                         /* the sides changed over; two players take turns */
    uint8_t lv;                                  /* how loud, % */
} sec_t;
static const char *const PLANS[] = {
    "IAZBZTE", "IAZBZVBZTE", "IAZBZVZKBZTE", "IAZBZVVBZKBZTE", "IAZBZVVBZKAZBZTE", "IAZBZVVBZKAZBZVVKBZTE",
};
#define NPLAN (int)(sizeof PLANS / sizeof PLANS[0])

static struct {
    const tune_t *t;
    const style_t *st;
    const rhythm_t *r;
    uint8_t rhythm, tb, half;                    /* ticks in a bar; where its second chord comes */
    int T;                                       /* the key: semitones over C */
    uint8_t lead, ans, brg, solo[2];
    int8_t oct[2][I_N];                          /* each player's octave, in the tune and in the answers */
    sec_t sec[EN_MAXSEC];
    int nsec, si, sb, bar, nbars, tail;
    uint8_t pad[4], cho[4], comp[4];             /* where the chords' voices are */
    int npad;
    int8_t side;                                 /* the tune's side now */
    uint8_t gls;                                 /* the harp's last direction */
} pc;
static int last_tune, last_key;

static int iabs(int v) { return v < 0 ? -v : v; }
static int md12(int v) { return (v % 12 + 12) % 12; }

/* ---------------------------------------------------------- reading --- */
static const char *bar_at(const char *s, int i)
{
    while (i > 0 && *s)
        if (*s++ == '|')
            i--;
    return s;
}
static int len_of(char c)
{
    switch (c) {
    case 's': return 3;
    case 't': return 4;
    case 'e': return 6;
    case 'r': return 8;
    case 'i': return 9;
    case 'q': return 12;
    case 'j': return 18;
    case 'h': return 24;
    case 'k': return 36;
    case 'w': return 48;
    default: return 0;
    }
}
#define NBAR 16
static int read_bar(const char *line, int bar, nt_t *o)   /* the notes of a bar; -1: not well written */
{
    static const int8_t LET[7] = {9, 11, 0, 2, 4, 5, 7};
    const char *s = bar_at(line, bar);
    int n = 0, t = 0;
    while (*s && *s != '|') {
        int oc = 0, v = REST, l;
        if (*s == ' ') {
            s++;
            continue;
        }
        while (*s == '^' || *s == 'v')
            oc += *s++ == '^' ? 12 : -12;
        if (*s == '-') {
            s++;
        } else {
            if (*s < 'a' || *s > 'g')
                return -1;
            v = LET[*s++ - 'a'] + oc;
            if (*s == '#')
                v++, s++;
            else if (*s == 'b')
                v--, s++;
        }
        while (*s == 'v')                        /* (an octave down may follow the letter) */
            v -= 12, s++;
        l = len_of(*s);
        if (!l || n >= NBAR)
            return -1;
        s++;
        o[n].t = (uint8_t)t;
        o[n].len = (uint8_t)l;
        o[n++].n = (int8_t)v;
        t += l;
    }
    return n;
}
static int bar_ticks(const char *line, int bar)
{
    nt_t o[NBAR];
    int n = read_bar(line, bar, o);
    return n <= 0 ? -1 : o[n - 1].t + o[n - 1].len;
}
static int root_of(const char **sp)
{
    static const int8_t LET[7] = {9, 11, 0, 2, 4, 5, 7};
    const char *s = *sp;
    int r;
    if (*s < 'A' || *s > 'G')
        return -1;
    r = LET[*s++ - 'A'];
    if (*s == '#')
        r++, s++;
    else if (*s == 'b')
        r--, s++;
    *sp = s;
    return md12(r);
}
static int read_chord(const char *line, int bar, int half, ch_t *c)   /* 0: not a chord we know */
{
    const char *s = line, *e;
    int r, k;
    while (bar > 0 && *s)
        if (*s++ == ' ')
            bar--;
    if (half) {
        e = s;
        while (*e && *e != ' ' && *e != ',')
            e++;
        if (*e == ',')
            s = e + 1;
    }
    c->s = s;
    r = root_of(&s);
    if (r < 0)
        return 0;
    c->root = c->bass = (uint8_t)r;
    for (k = 0; k < Q_N; k++) {
        const char *q_ = QUAL[k].n;
        e = s;
        while (*q_ && *q_ == *e)
            q_++, e++;
        if (!*q_ && (*e == 0 || *e == ' ' || *e == ',' || *e == '@'))
            break;
    }
    if (k == Q_N)
        return 0;
    c->q = (uint8_t)k;
    if (*e == '@') {
        e++;
        r = root_of(&e);
        if (r < 0)
            return 0;
        c->bass = (uint8_t)r;
    }
    return 1;
}
static uint16_t rot(uint16_t m, int r)           /* a set of pitch classes moved up r */
{
    r = md12(r);
    return (uint16_t)((m << r | m >> (12 - r)) & 0xFFFu);
}
static uint16_t ch_scale(const ch_t *c)
{
    if (c->q == Q_M7 && c->root == 0)            /* at home: the plain scale */
        return SC7(0, 2, 4, 5, 7, 9, 11);
    return rot(QUAL[c->q].scale, c->root);
}
static uint16_t ch_set(const ch_t *c)            /* its notes: what can be held over it */
{
    uint16_t m = 0;
    int i;
    for (i = 0; i < 4; i++)
        m |= (uint16_t)(1u << QUAL[c->q].v[i] | 1u << QUAL[c->q].b[i]);
    return rot(m, c->root);
}
static int in_set(uint16_t m, int n) { return m >> md12(n) & 1; }

/* ------------------------------------------------------ harmonizing --- */
/* the note a sixth (or a third) under n: along the scale when it moves, a chord's note when it stays */
static int under(const ch_t *c, int n, int six, int len)
{
    static const int8_t S6[4] = {9, 8, 7, 10}, S3[4] = {4, 3, 5, 6};
    uint16_t sc = ch_scale(c), set = ch_set(c);
    const int8_t *p = six ? S6 : S3;
    int i;
    if (len >= 12)
        for (i = 0; i < 4; i++)
            if (in_set(set, n - p[i]))
                return n - p[i];
    for (i = 0; i < 4; i++)
        if (in_set(sc, n - p[i]))
            return n - p[i];
    return n - p[0];
}
static int harmonize(const ch_t *c, int n, int harm, int len, int *o)   /* notes, the tune's first */
{
    int k = 0, i, d;
    o[k++] = n;
    if (harm == H_OCT) {
        o[k++] = n - 12;
    } else if (harm == H_THIRD || harm == H_SIX) {
        o[k++] = under(c, n, harm == H_SIX, len);
    } else if (harm == H_BLOCK) {                /* three notes close under it */
        uint16_t set = 0;
        int rel = md12(n - c->root), own;
        for (i = 0; i < 4; i++)
            set |= (uint16_t)(1u << QUAL[c->q].b[i]);
        if ((c->q == Q_M7 || c->q == Q_MM7) && rel == 0)
            set = (uint16_t)((set & ~(1u << 11)) | 1u << 9);   /* the root on top: a sixth chord, no rub */
        own = set >> rel & 1;
        if (!own && len < 12 && !(rel == 2 || (rel == 9 && c->q >= Q_9))) {   /* in passing: a diminished chord */
            o[k++] = n - 3;
            o[k++] = n - 6;
            o[k++] = n - 9;
        } else {
            for (d = own ? 2 : 3; d < 13 && k < 4; d++)
                if (set >> md12(rel - d) & 1)
                    o[k++] = n - d;
        }
    }
    return k;
}
/* a chord's four voices, close or with the second dropped an octave, as near as can be to where they were; av: pitch
 * classes the tune is holding, not to be rubbed by a semitone */
static void voice4(const ch_t *c, uint16_t av, int lo, int hi, int drop, const uint8_t *was, int target, uint8_t *out)
{
    int p[4], i, j, top, best = 1 << 20, T = pc.T;
    for (i = 0; i < 4; i++) {
        int x = md12(c->root + QUAL[c->q].v[i]);
        if (in_set(av, x + 1) || in_set(av, x - 1)) {   /* it would rub: another of the chord's notes */
            static const int8_t ALT[5] = {9, 7, 2, 0, 4};
            for (j = 0; j < 5; j++) {
                int y = md12(c->root + ALT[j]), dup = 0, m;
                for (m = 0; m < 4; m++) {
                    int z = md12(y - c->root - QUAL[c->q].v[m]);
                    dup |= m != i && (z < 2 || z == 11);
                }
                if (!dup && in_set(ch_scale(c), y) && !in_set(av, y + 1) && !in_set(av, y - 1)) {
                    x = y;
                    break;
                }
            }
        }
        p[i] = md12(x + T);
    }
    for (top = lo + 9; top <= hi; top++)
        for (i = 0; i < 4; i++) {
            int v[4], d, used = 1 << i, cost = 0, n = 1;
            if (md12(top) != p[i])
                continue;
            v[0] = top;
            for (d = 1; d < 12 && n < 4; d++)
                for (j = 0; j < 4; j++)
                    if (!(used >> j & 1) && md12(top - d) == p[j]) {
                        used |= 1 << j;
                        v[n++] = top - d;
                        break;
                    }
            while (n < 4)
                v[n] = v[n - 1] - 12, n++;
            if (drop) {
                d = v[1] - 12;
                v[1] = v[2], v[2] = v[3], v[3] = d;
            }
            if (v[3] < lo || v[0] - v[1] == 1)
                continue;
            for (j = 0; j < 4; j++)
                cost += was[j] ? iabs(v[j] - was[j]) * 2 : 0;
            cost += iabs(top - target) * (was[0] ? 1 : 3);
            if (cost < best) {
                best = cost;
                for (j = 0; j < 4; j++)
                    out[j] = (uint8_t)v[j];
            }
        }
}

/* ---------------------------------------------------------- the piece --- */
static void tempo_set(void)
{
    int b = pc.t ? pc.t->bpm : 92;
    if (pc.t && pc.rhythm != pc.t->rhythm)
        b = RHY[pc.rhythm].bpm;
    en_bpm = (uint8_t)((b * par[P_TEMPO] + 50) / 100);
}
static int has(int f) { return pc.st->band & f; }
static int plan_bars(const char *p)
{
    int n = 0;
    for (; *p; p++)
        n += *p == 'I' ? 4 : *p == 'K' ? 2 : *p == 'T' ? 4 : *p == 'E' ? 2 : 8;
    return n;
}
/* how a player likes the tune harmonized: simply, and with everyone in */
static int harm_of(int inst, int rich)
{
    switch (inst) {
    case I_VIBES: return rich ? H_BLOCK : H_THIRD;
    case I_MARIMBA: return rich ? H_SIX : H_OCT;
    case I_CELESTA: return rich ? H_SIX : H_ONE;
    case I_XYLO: return rich ? H_THIRD : H_ONE;
    case I_PIANO: return rich ? H_BLOCK : H_OCT;
    case I_STRINGS: return rich ? H_BLOCK : H_SIX;
    case I_CHOIR: return rich ? H_SIX : H_OCT;
    default: return H_ONE;
    }
}
static void plan_sections(void)
{
    const char *p = PLANS[0];
    int i, a = 0, z = 0, b = 0, v = 0, k = 0, flow, strs = has(B_STR), chos = has(B_CHO), lat = pc.rhythm == G_CHACHA || pc.rhythm == G_BOUNCE;
    int want = LEN_MIN[par[P_LENGTH] & 3] * 60, bd = 1 << 20;
    float bs = (float)pc.tb / 12.0f * 60.0f / (float)en_bpm;
    for (i = 0; i < NPLAN; i++) {                /* the plan that comes nearest to the length asked for */
        int d = iabs((int)((float)plan_bars(PLANS[i]) * bs) - want);
        if (d < bd)
            bd = d, p = PLANS[i];
    }
    flow = pc.rhythm == G_BALLAD || pc.rhythm == G_LAGOON || pc.rhythm == G_BOLERO;
    pc.nbars = plan_bars(p);
    for (i = 0; p[i] && i < EN_MAXSEC; i++) {
        sec_t *c = &pc.sec[i];
        int last = p[i + 1] == 'T' || (p[i + 1] && p[i + 2] == 'T');   /* the last chorus */
        *c = (sec_t){0};
        c->k = (uint8_t)p[i];
        c->bars = 8;
        c->mel = pc.lead;
        c->ans = pc.ans;
        c->comp = 1;
        c->perc = 1;
        c->bass = 1;
        c->lv = 88;
        switch (p[i]) {
        case 'I':
            c->bars = 4;
            c->mel = pc.ans == I_STRINGS ? pc.lead : pc.ans;
            c->flip = 1;
            c->lv = 80;
            c->str = 0;
            c->cho = (uint8_t)(chos && flow);
            en_form[i] = S_INTRO;
            break;
        case 'A':
            a++;
            c->str = (uint8_t)(strs && pc.lead != I_STRINGS && (a > 1 || flow));
            c->cho = (uint8_t)(chos && pc.lead != I_CHOIR && (a > 1 || pc.lead == I_THEREMIN));
            c->harm = (uint8_t)(pc.lead == I_STRINGS || pc.lead == I_CHOIR || pc.lead == I_PIANO ? harm_of(pc.lead, 0) : H_ONE);
            c->comp = (uint8_t)(has(B_ARP) && flow ? 3 : 1);
            if (a > 1) {                         /* after the key change: the second chair's turn */
                c->mel = pc.brg;
                c->harm = (uint8_t)harm_of(pc.brg, 0);
                c->ans = pc.lead == I_CHOIR || pc.lead == I_THEREMIN ? pc.ans : pc.lead;
                c->perc = 2;
                c->lv = 92;
            }
            en_form[i] = S_A;
            break;
        case 'Z':
            z++;
            c->harm = (uint8_t)harm_of(pc.lead, last || z == 2);
            c->str = (uint8_t)(strs && pc.lead != I_STRINGS);
            c->cho = (uint8_t)(chos && pc.lead != I_CHOIR && (z > 1 || flow));
            c->perc = 2;
            c->comp = (uint8_t)(flow && has(B_ARP) ? 3 : lat || last ? 2 : 1);
            c->bass = 2;
            c->lv = 94;
            if (z == 1 && strs && pc.lead != I_STRINGS) {
                c->ans = I_STRINGS;
                c->aharm = H_SIX;
            }
            if (z == 1)                          /* the first time round, no more than it needs */
                c->harm = (uint8_t)harm_of(pc.lead, 0), c->perc = (uint8_t)(flow ? 1 : 2);
            if (z == 3 && !last) {               /* the two chairs change places */
                c->mel = pc.ans == I_STRINGS || pc.ans == I_PIANO ? pc.brg : pc.ans;
                c->harm = (uint8_t)harm_of(c->mel, 0);
                c->ans = pc.lead;
                c->flip = 1;
            }
            if (last) {
                c->lv = 104;
                if (strs && pc.lead != I_STRINGS && pc.lead != I_THEREMIN) {
                    c->dbl = 1;
                    c->str = 0;
                }
            }
            en_form[i] = S_A;
            break;
        case 'B':
            b++;
            c->mel = b == 1 || pc.brg != I_STRINGS ? pc.brg : I_STRINGS;
            if (b == 2 && !last && pc.solo[1] != pc.brg)
                c->mel = pc.solo[1];
            c->harm = (uint8_t)harm_of(c->mel, last);
            c->ans = c->mel == pc.lead ? pc.ans : pc.lead == I_STRINGS || pc.lead == I_CHOIR || pc.lead == I_THEREMIN ? pc.ans : pc.lead;
            if (c->ans == I_STRINGS && c->mel == I_STRINGS)
                c->ans = I_VIBES;
            c->str = (uint8_t)(strs && c->mel != I_STRINGS);
            c->cho = (uint8_t)(chos && c->mel != I_CHOIR);
            c->comp = (uint8_t)(has(B_ARP) ? 3 : 2);
            c->perc = (uint8_t)(last && !flow ? 2 : 1);
            c->bass = 2;
            c->flip = 1;
            c->lv = (uint8_t)(last ? 100 : 92);
            en_form[i] = S_B;
            break;
        case 'V':
            c->mel = pc.solo[v & 1];
            c->trade = (uint8_t)(has(B_PING) || (v > 0 && pc.solo[0] != pc.solo[1] && lat));
            c->str = (uint8_t)(strs && (v & 1));
            c->cho = (uint8_t)(chos && (v & 1) && flow);
            c->ans = I_N;
            c->comp = 2;
            c->perc = (uint8_t)(flow && !(v & 1) ? 1 : 2);
            c->bass = 2;
            c->flip = (uint8_t)(v & 1);
            c->lv = 92;
            v++;
            en_form[i] = S_SOLO;
            break;
        case 'K':
            k++;
            c->bars = 2;
            c->mel = strs ? I_STRINGS : chos ? I_CHOIR : pc.ans;
            c->harm = (uint8_t)harm_of(c->mel, 0);
            c->cho = (uint8_t)(chos && c->mel != I_CHOIR);
            c->perc = 1;
            c->comp = 1;
            c->lv = 96;
            en_form[i] = S_KEY;
            break;
        case 'T':
            c->bars = 4;
            c->str = (uint8_t)(strs && pc.lead != I_STRINGS);
            c->cho = (uint8_t)(chos && pc.lead != I_CHOIR);
            c->harm = (uint8_t)harm_of(pc.lead, 0);
            c->comp = (uint8_t)(flow && has(B_ARP) ? 3 : 1);
            c->lv = 92;
            en_form[i] = S_TAG;
            break;
        default:
            c->bars = 2;
            c->str = (uint8_t)strs;
            c->cho = (uint8_t)chos;
            en_form[i] = S_END;
            break;
        }
        if (pc.lead == I_THEREMIN && c->perc == 2)
            c->perc = 1;
        if (pc.rhythm == G_BALLAD && c->k != 'V' && c->perc == 2 && !last)
            c->perc = 1;
    }
    pc.nsec = i;
    en_nsec = (uint8_t)i;
}
#ifdef EN_HOST
static int force_tune = -1;
void en_force_tune(int t) { force_tune = t; }
#endif

static void range_of(const char *line, int *lo, int *hi)
{
    nt_t o[NBAR];
    int b, i, n, bars = 1;
    const char *s;
    for (s = line; *s; s++)
        bars += *s == '|';
    for (b = 0; b < bars; b++) {
        n = read_bar(line, b, o);
        for (i = 0; i < n; i++)
            if (o[i].n != REST) {
                *lo = o[i].n < *lo ? o[i].n : *lo;
                *hi = o[i].n > *hi ? o[i].n : *hi;
            }
    }
}
static int8_t octave_for(int inst, int lo, int hi)   /* where an instrument plays a line that reaches from lo to hi */
{
    int o = 0;
    switch (inst) {
    case I_CELESTA: o = hi + 12 <= 100 ? 12 : 0; break;
    case I_XYLO: o = hi + 12 <= 98 ? 12 : 0; break;
    case I_STRINGS: o = hi + 12 <= 89 ? 12 : 0; break;
    case I_CHOIR: o = hi > 77 ? -12 : lo < 56 && hi + 12 <= 82 ? 12 : 0; break;
    case I_MARIMBA: o = lo - 12 >= 53 && hi > 82 ? -12 : 0; break;
    default: break;
    }
    return (int8_t)o;
}
static void octaves(void)
{
    int i, lo = 99, hi = -99, la = 99, ha = -99;
    range_of(pc.t->mA, &lo, &hi);
    range_of(pc.t->mB, &lo, &hi);
    range_of(pc.t->aA, &la, &ha);
    range_of(pc.t->aB, &la, &ha);
    for (i = 0; i < I_N; i++) {
        pc.oct[0][i] = octave_for(i, 60 + pc.T + lo, 60 + pc.T + hi);
        pc.oct[1][i] = octave_for(i, 60 + pc.T + la, 60 + pc.T + ha);
    }
}

static void new_piece(void)
{
    const style_t *st = sty(style_i);
    int n = 0, i, lo = 99, hi = -99, k, tries;
    uint8_t ord[NT];
    en_track_no++;
    trng = en_track_rand(en_seed_base, en_track_no);
    /* the tune: the preset's list, shuffled afresh each time round */
    while (n < NT && st->tunes[n][0] != XX)
        n++;
    {
        uint32_t round = (en_track_no - 1u) / (uint32_t)n, pos = (en_track_no - 1u) % (uint32_t)n;
        uint32_t h = en_track_rand(en_seed_base ^ 0x5EEDu, round + 1u);
        for (i = 0; i < n; i++)
            ord[i] = (uint8_t)i;
        for (i = n - 1; i > 0; i--) {
            int j = (int)((xs(&h) >> 8) % (uint32_t)(i + 1));
            uint8_t t = ord[i];
            ord[i] = ord[j];
            ord[j] = t;
        }
        k = ord[pos];
        if (st->tunes[k][0] == last_tune)
            k = ord[(pos + 1u) % (uint32_t)n];
    }
    i = st->tunes[k][0];
    pc.rhythm = st->tunes[k][1] == XX ? TUNES[i].rhythm : st->tunes[k][1];
#ifdef EN_HOST
    if (force_tune >= 0) {
        i = force_tune;
        pc.rhythm = TUNES[i].rhythm;
    }
#endif
    last_tune = i;
    pc.t = &TUNES[i];
    pc.st = st;
    pc.r = &RHY[pc.rhythm];
    pc.tb = (uint8_t)(pc.r->beats * 12);
    pc.half = 24;
    en_tune = (uint8_t)i;
    en_minor = pc.t->minor;
    en_rhythm = pc.rhythm;
    /* the key: where the tune sits well, not the last one's */
    range_of(pc.t->mA, &lo, &hi);
    range_of(pc.t->mB, &lo, &hi);
    for (tries = 0; tries < 12; tries++) {
        k = tirand(10) - 5;
        if (60 + hi + k <= 80 && 60 + hi + k >= 74 && md12(k) != last_key)
            break;
    }
    if (tries == 12)
        k = 78 - 60 - hi;
    pc.T = k;
    last_key = md12(k);
    en_key = (uint8_t)md12(k);
    tempo_set();
    /* the chairs; now and then the first two change places for a whole piece */
    pc.lead = st->lead;
    pc.ans = st->ans;
    pc.brg = st->brg;
    pc.solo[0] = st->solo[0];
    pc.solo[1] = st->solo[1];
    if (pc.lead != I_THEREMIN && pc.lead != I_CHOIR && pc.lead != I_STRINGS && pc.ans != I_STRINGS && pc.ans != I_PIANO && tirand(4) == 0) {
        uint8_t t = pc.lead;
        pc.lead = pc.ans;
        pc.ans = t;
    }
    if (tirand(3) == 0) {
        uint8_t t = pc.solo[0];
        pc.solo[0] = pc.solo[1];
        pc.solo[1] = t;
    }
    octaves();
    plan_sections();
    for (i = 0; i < 4; i++)
        pc.pad[i] = pc.cho[i] = pc.comp[i] = 0;
    pc.si = pc.sb = pc.bar = 0;
    pc.tail = 0;
    pc.side = -1;
    pc.gls = 0;
    en_phase = PH_BODY;
    en_section = en_form[0];
    en_sec = 0;
    en_bar = 0;
    en_nbar = pc.sec[0].bars;
    en_tracks_played++;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_track_len_ms = (uint32_t)((float)(pc.nbars * pc.r->beats) * 60000.0f / (float)en_bpm) + 2500u;
    sec_g[0] = sec_g[1] = 0.9f;
}
#ifdef EN_HOST
const char *en_plan_text(void)
{
    static const char *const IN[I_N + 1] = {"vibes", "marimba", "celesta", "xylo", "theremin", "strings", "choir", "piano", "pizz", "-"};
    static const char *const HN[5] = {"", "/8", "/3", "/6", "/4"};
    static char t[900];
    char *b = t;
    int i;
    b = put_s(b, pc.r->name);
    for (i = 0; i < pc.nsec; i++) {
        const sec_t *c = &pc.sec[i];
        *b++ = ' ', *b++ = '|', *b++ = ' ';
        *b++ = (char)c->k;
        *b++ = ' ';
        b = put_s(b, IN[c->mel]);
        b = put_s(b, HN[c->harm]);
        b = put_s(b, c->dbl ? "+strings" : "");
        *b++ = '>';
        b = put_s(b, IN[c->ans]);
        b = put_s(b, c->trade ? " trade" : "");
        b = put_s(b, c->str ? " S" : "");
        b = put_s(b, c->cho ? " C" : "");
    }
    *b = 0;
    return t;
}
#endif

/* -------------------------------------------------------- one bar --- */
static float bar_spt, bar_rit;                   /* samples a tick, how much the bar slows to its end */
static int32_t at(int t)                         /* a tick of the bar, in samples: swung, and slowing */
{
    float x = (float)t;
    if (pc.r->swing) {
        int r = t % 12;
        x += r == 6 ? 2.0f : r == 3 || r == 9 ? 1.0f : 0.0f;
    }
    return (int32_t)((x + bar_rit * x * x / (2.0f * (float)pc.tb)) * bar_spt);
}
static void dbg(int tick, int note, float vel, int role, int len)
{
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.bar, tick, note, vel, role, len);
#else
    (void)tick, (void)note, (void)vel, (void)role, (void)len;
#endif
}
#define MS(x) ((int32_t)((x) * 0.001f * EN_SR))

/* one written note, for whoever plays it. o: its notes, the tune's first; t, len: ticks; rest: the line pauses after */
static void play(int inst, const int *o, int k, int t, int len, int rest, float vel, float pan, int oct, int ans, int role)
{
    int i, T = 60 + pc.T + oct;
    int32_t w = at(t), l = at(t + len) - w;
    ev_t *e;
    for (i = 0; i < k; i++)
        dbg(t, o[i] + T, vel, role, len);
    switch (inst) {
    case I_THEREMIN:
        e = ev_new(E_THER, w);
        if (e) {
            e->note = (uint8_t)(o[0] + T);
            e->vel = vel;
            e->pan = -0.1f;
            e->gate = l + (rest ? -MS(60) : MS(30));
        }
        break;
    case I_STRINGS: case I_CHOIR: {
        /* the tune on the first two desks, its harmony on the next; in full chords a desk each, the cellos an octave under */
        static const uint8_t TWO[4] = {0, 0, 1, 1}, FOUR[4] = {0, 1, 2, 3};
        int s0 = inst == I_STRINGS ? 0 : CH0, ns = ans ? 2 : 4, slow = l > MS(520);
        for (i = 0; i < ns; i++) {
            int j = k > 2 ? FOUR[i] : ans ? i : TWO[i];
            int n = (j < k ? o[j] : o[0]) + T;
            e = ev_new(E_SEAT, w);
            if (!e)
                break;
            e->inst = (uint8_t)(s0 + i);
            e->note = (uint8_t)n;
            e->vel = vel * (j ? 0.66f : 0.92f);
            e->gate = l + (rest ? -MS(30) : MS(60));
            e->pan = inst == I_CHOIR ? (slow ? 0.13f : 0.055f) : slow ? 0.10f : 0.045f;   /* (the bow's attack) */
            e->x = len >= 24 ? 0.22f : 0.05f;
            e->ans = (uint8_t)(i == 0 ? (pan > 0.0f ? 2 : 1) : 0);
        }
        break;
    }
    case I_PIZZ:
        e = ev_new(E_PLUCK, w);
        if (e) {
            e->inst = PK_PIZZ;
            e->note = (uint8_t)(o[0] + T);
            e->vel = vel;
            e->pan = pan;
            e->grp = GR_STR;
            e->ans = 1;
        }
        break;
    default:
        if ((inst == I_MARIMBA || inst == I_XYLO) && len >= 18 && l > MS(430)) {   /* wood does not ring: a roll */
            int32_t step = MS(66);
            e = ev_new(E_NOTE, w);
            if (e) {
                e->inst = (uint8_t)inst;
                e->note = (uint8_t)(o[0] + T);
                e->note2 = (uint8_t)((k > 1 ? o[1] : o[0]) + T);
                e->vel = vel * 0.60f;
                e->pan = pan;
                e->grp = GR_LEAD;
                e->x = (float)step;
                i = (int)(l / step) - 1;
                e->left = (uint8_t)(i < 1 ? 1 : i > 60 ? 60 : i);
                e->ans = (uint8_t)ans;
            }
            e = ev_new(E_NOTE, w);               /* and the stroke that starts it */
            if (e) {
                e->inst = (uint8_t)inst;
                e->note = (uint8_t)((k > 1 ? o[1] : o[0] - 12) + T);
                e->vel = vel * 0.55f;
                e->pan = pan;
                e->grp = GR_LEAD;
                e->left = 0;
                e->ans = (uint8_t)ans;
            }
            break;
        }
        for (i = 0; i < k; i++) {
            e = ev_new(E_NOTE, w);
            if (!e)
                break;
            e->inst = (uint8_t)inst;
            e->note = (uint8_t)(o[i] + T);
            e->vel = vel * (i == 0 ? 1.0f : k > 2 ? 0.58f : 0.70f);
            e->pan = pan;
            e->grp = GR_LEAD;
            e->gate = l + (rest ? MS(700) : inst == I_PIANO ? MS(20) : MS(90));
            e->ans = (uint8_t)ans;
        }
        break;
    }
}
/* a bar of a written line */
static uint16_t held_pcs[2];                     /* what the tune holds in each half of the bar (pitch classes, in C) */
static int line_bar(const char *line, int bar, int inst, int harm, float pan, float lv, int ans, const ch_t *c, int role)
{
    nt_t o[NBAR];
    int n = read_bar(line, bar, o), i, any = 0;
    int oct = pc.oct[ans ? 1 : 0][inst < I_N ? inst : 0];
    for (i = 0; i < n; i++) {
        int k, x[5], t = o[i].t, rest, beat;
        float v;
        if (o[i].n == REST)
            continue;
        any = 1;
        k = harmonize(&c[t >= pc.half], o[i].n, harm, o[i].len, x);
        rest = i + 1 >= n || o[i + 1].n == REST;
        if (i + 1 >= n) {                        /* does the line go on over the bar line? */
            nt_t p[NBAR];
            int m = bar + 1 < 8 && *bar_at(line, bar + 1) ? read_bar(line, bar + 1, p) : 0;
            rest = !(m > 0 && p[0].n != REST);
        }
        beat = t % 12 == 0;
        v = lv * (t == 0 ? 0.80f : t % 24 == 0 ? 0.77f : beat ? 0.72f : 0.65f);
        v += (float)(o[i].n - 10) * 0.006f;      /* a line leans into its high notes */
        if (o[i].len >= 18 && !beat)             /* a long note ahead of the beat: leant on */
            v += 0.08f;
        if (rest && o[i].len <= 12)
            v -= 0.05f;
        if (inst == I_PIANO && k > 2 && x[0] - 12 + 60 + pc.T > 50)
            x[k++] = x[0] - 12;                  /* block chords with the tune an octave under as well */
        play(inst, x, k, t, o[i].len, rest, fm_clampf(v, 0.1f, 1.0f), pan, oct, ans, role);
        for (k = role != R_MEL || o[i].len < 9 ? 0 : k > 4 ? 4 : k; k > 0; k--) {
            uint16_t m = (uint16_t)(1u << md12(x[k - 1]));
            held_pcs[t >= pc.half] |= m;
            if (t < pc.half && t + o[i].len > pc.half)
                held_pcs[1] |= m;
        }
    }
    return any;
}
static int silent_bar(const char *line, int bar)
{
    nt_t o[NBAR];
    int n = read_bar(line, bar, o), i;
    for (i = 0; i < n; i++)
        if (o[i].n != REST)
            return 0;
    return 1;
}

/* the strings' chords, from the second desk down; the first joins the top unless it has the answer */
static void pad_bar(const ch_t *c, int two, int answering, float lv, int split)
{
    int h, i;
    for (h = 0; h <= two; h++) {
        uint8_t v[4] = {0, 0, 0, 0};
        int t = h ? pc.half : 0, len = two ? (h ? pc.tb - pc.half : pc.half) : pc.tb;
        voice4(&c[h], held_pcs[h], 50, 74, 1, pc.pad, 67, v);
        if (!v[0])
            continue;
        for (i = answering ? 1 : 0; i < 5; i++) {
            int s = i ? i - 1 : 0;
            ev_t *e;
            if (answering && i == 1)             /* (its desk answers with the first) */
                continue;
            e = ev_new(E_SEAT, at(t));
            if (!e)
                break;
            e->inst = (uint8_t)i;
            e->note = v[s];
            e->vel = lv * (i == 0 ? 0.50f : 0.60f);
            e->gate = at(t + len) - at(t) + MS(90);
            e->pan = 0.20f;
            e->x = 0.18f;
        }
        if (!split)
            for (i = 0; i < 4; i++)
                dbg(t, v[i], lv, R_STR, len);
        for (i = 0; i < 4; i++)
            pc.pad[i] = v[i];
    }
}
static void choir_bar(const ch_t *c, int two, float lv)
{
    int h, i;
    for (h = 0; h <= two; h++) {
        uint8_t v[4] = {0, 0, 0, 0};
        int t = h ? pc.half : 0, len = two ? (h ? pc.tb - pc.half : pc.half) : pc.tb;
        voice4(&c[h], held_pcs[h], 53, 75, 0, pc.cho, 70, v);
        if (!v[0])
            continue;
        for (i = 0; i < 4; i++) {
            ev_t *e = ev_new(E_SEAT, at(t) + MS(12));
            dbg(t, v[i], lv, R_CHO, len);
            pc.cho[i] = v[i];
            if (!e)
                continue;
            e->inst = (uint8_t)(CH0 + i);
            e->note = v[i];
            e->vel = lv * 0.72f;
            e->gate = at(t + len) - at(t) + MS(120);
            e->pan = 0.30f;
            e->x = 0.20f;
        }
    }
}
static void cello_bar(const ch_t *c, int two, float lv)   /* under the strings' own tune: the root, or the fifth */
{
    int h;
    for (h = 0; h <= two; h++) {
        int t = h ? pc.half : 0, len = two ? (h ? pc.tb - pc.half : pc.half) : pc.tb, n = 43 + md12(c[h].bass + pc.T - 7);
        ev_t *e = ev_new(E_SEAT, at(t));
        dbg(t, n, lv, R_STR, len);
        if (!e)
            return;
        e->inst = 4;
        e->note = (uint8_t)n;
        e->vel = lv * 0.55f;
        e->gate = at(t + len) - at(t) + MS(90);
        e->pan = 0.16f;
        e->x = 0.12f;
    }
}

static void strike_comp(int inst, int32_t w, int note, float vel, int32_t gate, float pan)
{
    ev_t *e = ev_new(inst == I_PIANO ? E_NOTE : E_PLUCK, w);
    if (!e)
        return;
    e->inst = (uint8_t)(inst == I_PIANO ? I_PIANO : PK_GTR);
    e->note = (uint8_t)note;
    e->vel = vel;
    e->gate = gate;
    e->pan = pan;
    e->grp = GR_RHY;
}
static void comp_bar(const ch_t *c, int two, int mode, int busy, float lv)
{
    int inst = has(B_GTR) ? I_N : I_PIANO, steps = pc.tb / pc.r->div, h, i, k;
    const char *p = pc.r->comp[mode - 1] + (pc.bar & 1 ? steps : 0);
    float pan = inst == I_PIANO ? 0.42f : -0.50f;
    lv *= inst == I_PIANO ? 0.56f : 0.80f;       /* (behind the tune) */
    uint8_t v[2][4];
    for (h = 0; h <= two; h++) {
        v[h][0] = 0;
        voice4(&c[h], held_pcs[h], inst == I_PIANO ? 50 : 47, inst == I_PIANO ? 69 : 66, 0, pc.comp, inst == I_PIANO ? 64 : 62, v[h]);
        if (!v[h][0])
            return;
        for (i = 0; i < 4; i++)
            pc.comp[i] = v[h][i];
    }
    if (busy == I_PIANO && inst == I_PIANO && mode != 3)
        return;                                  /* his hands are full */
    for (i = 0; i < steps; i++) {
        int t = i * pc.r->div, hit = p[i], gt;
        h = two && t >= pc.half;
        if (two && t == pc.half && hit == '.') {  /* a new chord is always heard */
            for (k = i + 1; k < steps && p[k] == '.'; k++)
                ;
            if (k == steps)
                hit = 'c';
        }
        if (hit == '.' || !hit)
            continue;
        for (k = i + 1; k < steps && p[k] == '.'; k++)
            ;
        gt = (k - i) * pc.r->div;
        gt = gt > 15 ? 15 : gt;
        if (hit == 'C' || hit == 'c') {
            float a = lv * (hit == 'C' ? 0.47f : 0.34f);
            int32_t g = hit == 'C' ? (int32_t)((float)gt * bar_spt * 0.85f) : (int32_t)(4.5f * bar_spt);
            for (k = 3; k >= 0; k--) {           /* a guitar's strings a little after one another */
                if (inst == I_PIANO && k == 0 && mode == 1)
                    continue;
                strike_comp(inst, at(t) + (inst == I_PIANO ? 0 : MS(5) * (3 - k)), v[h][k], a * (k == 0 ? 0.85f : 0.95f), g, pan);
                dbg(t, v[h][k], a, R_COMP, gt);
            }
        } else if (hit >= '1' && hit <= '5') {
            int j = hit - '1', n = j < 4 ? v[h][3 - j] : v[h][3] + 12;
            float a = lv * (t == 0 ? 0.50f : t % 12 ? 0.36f : 0.42f);
            strike_comp(inst, at(t), n, a, (int32_t)(16.0f * bar_spt), pan);
            dbg(t, n, a, R_COMP, gt);
        }
    }
}
static int low(int pcl)                          /* a pitch class on the bass: E1 to Eb2 */
{
    return 28 + md12(pcl - 4);
}
static void bass_note(int t, int n, float v, int len)
{
    ev_t *e = ev_new(E_BASS, at(t));
    while (n > 47)
        n -= 12;
    while (n < 28)
        n += 12;
    dbg(t, n, v, R_BASS, len);
    if (!e)
        return;
    e->note = (uint8_t)n;
    e->vel = v;
    e->gate = (int32_t)((float)len * bar_spt * 0.94f);
}
static void bass_bar(const ch_t *c, int two, const ch_t *nx, int mode, float lv)
{
    int steps = pc.tb / pc.r->div, i, k, prev = 0;
    const char *p = pc.r->bass[mode - 1] + (pc.bar & 1 ? steps : 0);
    for (i = 0; i < steps; i++) {
        int t = i * pc.r->div, hit = p[i], h = two && t >= pc.half, n, r, fifth;
        int start = h && t == pc.half;
        if (start && hit == '.')
            hit = 'R';
        if (hit == '.' || !hit)
            continue;
        if (start)
            hit = 'R';
        for (k = i + 1; k < steps && p[k] == '.' && !(two && k * pc.r->div == pc.half); k++)
            ;
        r = low(c[h].bass + pc.T);
        fifth = c[h].q == Q_DIM || c[h].q == Q_M7B5 ? 6 : c[h].q == Q_7S5 ? 8 : 7;
        if (c[h].bass != c[h].root)              /* a pedal stays where it is */
            fifth = 12;
        switch (hit) {
        case '5': n = r + fifth; if (n > 43) n -= 12; if (n < 28) n += 12; break;
        case '8': n = r + 12; break;
        case '3': n = c[h].bass != c[h].root ? r : r + (QUAL[c[h].q].v[0] == 3 || c[h].q == Q_DIM ? 3 : c[h].q == Q_9SUS ? 5 : 4); break;
        case 'a': {                              /* a step into the next root, from the side it comes from */
            int to = low(nx->bass + pc.T);
            if (prev && iabs(to + 12 - prev) < iabs(to - prev) && to + 12 <= 45)
                to += 12;
            n = prev > to ? to + 1 : to - 1;
            if (md12(n) == md12(prev) || n < 28)
                n = to + (n < 28 ? 1 : 2 * (to - n));
            break;
        }
        default: n = r; break;
        }
        bass_note(t, n, lv * (t == 0 ? 0.80f : hit == 'a' ? 0.60f : 0.70f), (k - i) * pc.r->div);
        prev = n;
    }
}
static void perc_hit(int t, int row, int ch, float v)
{
    static const struct {
        char r;
        int8_t ms;                               /* each player's own place, a hair before or behind the beat */
        float v;
    } P[12] = {{'b', -2, 0.80f}, {'c', 2, 0.80f}, {'m', 0, 0.75f}, {'s', -4, 0.80f}, {'g', 0, 0.85f}, {'w', 0, 0.80f},
               {'r', 4, 0.90f}, {'k', 0, 0.70f}, {'y', -2, 0.80f}, {'f', 0, 0.80f}, {'C', 0, 0.80f}, {0, 0, 0.0f}};
    ev_t *e;
    int i, soft = ch == 'b' || ch == 't' || ch == 'x' || ch == 'h' || ch == 'o' || ch == 'r' || ch == 'w' || ch == 'k';
    for (i = 0; P[i].r && P[i].r != row; i++)
        ;
    v *= P[i].v * (ch == 't' ? 0.55f : ch == 'x' ? 0.62f : soft ? 0.82f : 1.0f) * (t == 0 ? 1.0f : t % 12 == 0 ? 0.95f : t % 6 == 0 ? 0.88f : 0.76f);
    e = ev_new(E_PERC, at(t) + MS(P[i].ms + 4));
    dbg(t, ch, v, R_PERC, row);
    if (!e)
        return;
    e->inst = (uint8_t)row;
    e->note = (uint8_t)ch;
    e->vel = v;
}
static void perc_bar(int lvl, int fill, float lv)
{
    int i, j, steps = pc.tb / pc.r->div, off = pc.bar & 1 ? steps : 0;
    const char *f = fill ? pc.r->fill[pc.bar >> 3 & 1] : 0;
    int fr = 0;
    if (f)
        for (i = 0; f[i]; i++)
            if (f[i] != '.')
                fr = f[i] == 'S' ? 'r' : 'b';
    for (i = 0; i < 12 && pc.r->row[i]; i++) {
        const char *p = pc.r->row[i];
        if ((p[1] == '2' && lvl < 2) || (p[1] == 'l' && lvl > 1))
            continue;
        if (p[0] == fr)
            continue;
        for (j = 0; j < steps; j++)
            if (p[2 + off + j] != '.')
                perc_hit(j * pc.r->div, p[0], p[2 + off + j], lv);
    }
    if (f)
        for (j = 0; j < steps && f[j]; j++)
            if (f[j] != '.')
                perc_hit(j * pc.r->div, fr, f[j], lv * (0.82f + 0.2f * (float)j / (float)steps));
}

/* ------------------------------------------------------- the harp, a little celesta --- */
static void gliss(int t0, int t1, int lo, int hi, const ch_t *c, float vel)   /* over the chord's whole scale */
{
    uint16_t m = rot(ch_scale(c), pc.T);
    int up = hi > lo, n, k = 0, a = up ? lo : hi, b = up ? hi : lo;
    int32_t w = at(t0), l = at(t1) - w;
    ev_t *e;
    while (!(m >> (lo % 12) & 1))
        lo += up ? 1 : -1;
    for (n = a; n < b; n++)
        k += m >> (n % 12) & 1;
    if (k < 2)
        return;
    if (l / k < MS(24))
        l = MS(24) * k;
    pc.gls ^= 1;
    e = ev_new(E_GLISS, w);
    if (!e)
        return;
    e->mask = m;
    e->note = (uint8_t)lo;
    e->note2 = (uint8_t)hi;
    e->vel = vel;
    e->x = (float)(l / k);
    e->pan = pc.gls ? -0.75f : 0.75f;            /* across the room, the other way each time */
    e->gate = (int32_t)((pc.gls ? 1500.0f : -1500.0f) / (float)k);
    dbg(t0, lo, vel, R_HARP, t1 - t0);
}
static void harp_roll(const ch_t *c, int t, float vel)   /* a chord, from the bottom up */
{
    int i, n = 48 + md12(c->root + pc.T), k = 0;
    uint16_t m = rot(ch_set(c), pc.T);
    for (i = n; i < 88 && k < 7; i++)
        if (i == n || (m >> (i % 12) & 1 && i > n + 4)) {
            ev_t *e = ev_new(E_PLUCK, at(t) + MS(34) * k);
            dbg(t, i, vel, R_HARP, 24);
            if (e) {
                e->inst = PK_HARP;
                e->note = (uint8_t)i;
                e->vel = vel * (0.8f + 0.03f * (float)k);
                e->pan = 0.55f - 0.16f * (float)k;
                e->grp = GR_STR;
            }
            k++;
        }
}
static void twinkle(const ch_t *c, int t, int step, float pan, float vel)   /* three notes of the chord, high up */
{
    int i, k = 0, n;
    uint16_t m = rot(ch_set(c), pc.T);
    for (n = 84 + tirand(3), i = 0; k < 3 && i < 24; i++, n++)
        if (m >> (n % 12) & 1) {
            ev_t *e = ev_new(E_NOTE, at(t) + (int32_t)((float)(step * k) * bar_spt));
            dbg(t + step * k, n, vel, R_HARP, step);
            if (e) {
                e->inst = I_CELESTA;
                e->note = (uint8_t)n;
                e->vel = vel * (k == 2 ? 1.0f : 0.8f);
                e->gate = MS(1400);
                e->pan = pan;
                e->grp = GR_STR;
            }
            k++;
            n++;
        }
}

/* ------------------------------------------------------------ the end --- */
static void finish(const ch_t *c, float lv)      /* the last chord: rung, or two dry strokes and out */
{
    int dry = pc.rhythm == G_CHACHA || pc.rhythm == G_BOUNCE, i, k, x[5], top;
    uint8_t v[4] = {0, 0, 0, 0};
    top = md12(c->root + (c->q == Q_M7 ? 7 : 0));
    k = harmonize(c, 12 + top, H_BLOCK, 48, x);
    for (held_pcs[0] = 0, i = 0; i < k; i++)     /* (the others keep off its notes' neighbours) */
        held_pcs[0] |= (uint16_t)(1u << md12(x[i]));
    held_pcs[1] = held_pcs[0];
    voice4(c, held_pcs[0], 50, 72, 0, pc.comp, 64, v);
    if (dry) {
        static const uint8_t CHA[3] = {0, 6, 12};
        int cha = pc.rhythm == G_CHACHA, n = cha ? 3 : 1, j;
        for (j = 0; j < n; j++) {
            int t = CHA[j];
            for (i = 0; i < 4; i++) {
                strike_comp(has(B_GTR) ? I_N : I_PIANO, at(t), v[i], 0.55f * lv, MS(110), has(B_GTR) ? -0.5f : 0.42f);
                dbg(t, v[i], lv, R_COMP, 5);
            }
            bass_note(t, low(c->root + pc.T), 0.8f * lv, 5);
            for (i = 0; i < 2; i++) {
                ev_t *e = ev_new(E_NOTE, at(t));
                if (e) {
                    e->inst = I_VIBES;
                    e->note = (uint8_t)(x[i] + 60 + pc.T);
                    e->vel = 0.6f * lv;
                    e->gate = MS(120);
                    e->pan = j & 1 ? 0.5f : -0.5f;
                    e->grp = GR_LEAD;
                }
                dbg(t, x[i] + 60 + pc.T, lv, R_MEL, 5);
            }
            if (cha)
                perc_hit(t, 'b', j == 1 ? 'b' : 'B', 0.9f * lv);
        }
        if (!cha)
            perc_hit(0, 'r', 'S', 0.8f * lv);
        {                                        /* and one more, high, from the other side */
            int t = cha ? 30 : 24, n1 = 72 + 12 + top + pc.T;
            ev_t *e;
            while (n1 > 98)
                n1 -= 12;
            e = ev_new(E_NOTE, at(t));
            if (e) {
                e->inst = pc.lead == I_XYLO || pc.ans == I_XYLO || has(B_PING) ? I_XYLO : I_CELESTA;
                e->note = (uint8_t)n1;
                e->vel = 0.55f * lv;
                e->gate = MS(900);
                e->pan = 0.7f;
                e->grp = GR_LEAD;
            }
            dbg(t, n1, lv, R_ANS, 12);
        }
        return;
    }
    bass_note(0, low(c->root + pc.T), 0.75f * lv, 2 * pc.tb);
    for (i = 3; i >= 0; i--) {
        strike_comp(has(B_GTR) ? I_N : I_PIANO, MS(26) * (3 - i), v[i], 0.45f * lv, MS(4000), has(B_GTR) ? -0.5f : 0.42f);
        dbg(0, v[i], lv, R_COMP, pc.tb);
    }
    for (i = k - 1; i >= 0; i--) {               /* the vibraphone, from the bottom of the chord */
        ev_t *e = ev_new(E_NOTE, MS(30) * (k - 1 - i) + MS(40));
        if (e) {
            e->inst = I_VIBES;
            e->note = (uint8_t)(x[i] + 60 + pc.T);
            e->vel = (i ? 0.44f : 0.60f) * lv;
            e->gate = MS(5000);
            e->pan = -0.35f;
            e->grp = GR_LEAD;
        }
        dbg(0, x[i] + 60 + pc.T, lv, R_MEL, pc.tb);
    }
    if (has(B_STR))
        pad_bar(c, 0, 0, 0.9f * lv, 0);
    if (has(B_CHO))
        choir_bar(c, 0, 0.9f * lv);
    if (has(B_HARP) && par[P_SPARKLE] >= 10)
        gliss(6, pc.tb - 6, 52, 91, c, 0.34f * lv);
    if (par[P_SPARKLE] >= 20)
        twinkle(c, pc.tb - (pc.tb > 40 ? 12 : 6), 6, 0.5f, 0.42f * lv);
    perc_hit(0, 'f', 'f', 0.9f * lv);
}

/* ---------------------------------------------------------- the bar --- */
static const char *ch_line(const sec_t *c, int b, int *bar)   /* where a section's bar is written: its chords ... */
{
    *bar = b;
    switch (c->k) {
    case 'I': return pc.t->chI;
    case 'B': return pc.t->chB;
    case 'K': return pc.t->minor ? "Dm7b5 G7b9" : "Dm7 G7#5";
    case 'T': *bar = b & 1; return pc.t->chT;
    case 'E': *bar = 0; return pc.t->fin;
    case 'Z': if (b >= 6) { *bar = b - 6; return pc.t->chZ; } return pc.t->chA;
    default: return pc.t->chA;
    }
}
static const char *mel_line(const sec_t *c, int b, int *bar)  /* ... its tune ... */
{
    static const char *const MK[2][2] = {{"fq aq ^cq ^eq|^ebh ^gh", "fq abq ^cq ^dq|^fh ^dh"},
                                         {"fq aq ^cq|^ebh ^gq", "fq abq ^cq|^fh ^dq"}};
    *bar = b;
    switch (c->k) {
    case 'I': return pc.t->mI;
    case 'B': return pc.t->mB;
    case 'V': return pc.t->mV;
    case 'K': return MK[pc.tb == 36][pc.t->minor];
    case 'T': *bar = b & 1; return pc.t->mT;
    case 'Z': if (b >= 6) { *bar = b - 6; return pc.t->mZ; } return pc.t->mA;
    case 'A': return pc.t->mA;
    default: return "-w";
    }
}
static const char *ans_line(const sec_t *c, int b, int *bar)  /* ... and its answers */
{
    *bar = b;
    switch (c->k) {
    case 'B': return pc.t->aB;
    case 'T': *bar = b & 1; return pc.t->aT;
    case 'Z': if (b >= 6) { *bar = b - 6; return pc.t->aZ; } return pc.t->aA;
    case 'A': return pc.t->aA;
    default: return "-w";
    }
}
static void chords_at(int si, int b, ch_t *c)    /* a bar's two chords */
{
    int k;
    const char *l = ch_line(&pc.sec[si], b, &k);
    if (!read_chord(l, k, 0, &c[0]))
        (void)read_chord("C6", 0, 0, &c[0]);
    if (!read_chord(l, k, 1, &c[1]))
        c[1] = c[0];
}
static void compose(void)
{
    const sec_t *c;
    ch_t h[2], nx[2];
    int b, k, two, mel, ans, answering = 0, spark = par[P_SPARKLE], legato, closing, harm, sung = 0;
    float lv, pm, pa;
    const char *ml, *al;
    if (pc.si >= pc.nsec) {                      /* the last chord rings */
        en_phase = PH_END;
        ring_left = (int)(EN_SR * 0.5f);
        return;
    }
    tempo_set();
    c = &pc.sec[pc.si];
    b = pc.sb;
    if (c->k == 'K' && b == 0) {                 /* up a semitone, or a minor third where there is room */
        int lo = 99, hi = -99, up;
        range_of(pc.t->mA, &lo, &hi);
        range_of(pc.t->mB, &lo, &hi);
        up = 60 + hi + pc.T + 3 <= 82 && tirand(2) ? 3 : 1;
        pc.T += up;
        en_key = (uint8_t)md12(pc.T);
        last_key = en_key;
        octaves();
    }
    en_section = en_form[pc.si];
    en_sec = (uint8_t)pc.si;
    en_bar = (uint8_t)b;
    en_nbar = c->bars;
    lv = (float)c->lv * 0.01f;
    legato = !(pc.rhythm == G_CHACHA || pc.rhythm == G_BOUNCE);
    closing = c->k == 'T' && b >= 2;
    bar_spt = 60.0f / (float)en_bpm / 12.0f * EN_SR;
    bar_rit = closing && legato ? (b == 2 ? 0.05f : 0.16f) : 0.0f;
    if (closing && legato && b == 3)
        bar_spt *= 1.05f;
    chords_at(pc.si, b, h);
    two = h[1].s != h[0].s;
    if (b + 1 < c->bars)
        chords_at(pc.si, b + 1, nx);
    else if (pc.si + 1 < pc.nsec)
        chords_at(pc.si + 1, 0, nx);
    else
        nx[0] = h[0];
    en_chord_pcs = rot(ch_set(&h[0]), pc.T);
#ifdef EN_HOST
    if (en_dbg_mark && b == 0)
        en_dbg_mark(pc.bar, en_section, b, "");
    if (en_dbg_chord)
        for (k = 0; k <= two; k++)
            en_dbg_chord(pc.bar, k ? pc.half : 0, md12(h[k].root + pc.T), md12(h[k].bass + pc.T), rot(ch_set(&h[k]), pc.T),
                         rot(ch_scale(&h[k]), pc.T), h[k].s);
#endif
    if (b == 0) {                                /* how loud the sections behind the tune are, and the brushes */
        ev_t *e;
        for (k = 0; k < 2; k++)
            if ((e = ev_new(E_SEC, 0))) {
                e->inst = (uint8_t)k;
                e->vel = lv * (k == 0 ? (c->mel == I_STRINGS ? 1.65f : c->dbl ? 1.20f : 0.92f) : c->mel == I_CHOIR ? 1.60f : 0.85f);
            }
        if ((e = ev_new(E_SWEEP, 0))) {
            e->vel = c->k == 'E' || !c->perc ? 0.0f : pc.r->sweep * 4.0f;
            e->x = (float)en_bpm / 60.0f / (pc.r->beats == 3 ? 3.0f : 2.0f) / EN_SR;
        }
    }
    held_pcs[0] = held_pcs[1] = 0;
    if (c->k == 'E') {
        if (b == 0)
            finish(&h[0], lv);
    } else {
        mel = c->mel;
        ans = c->ans;
        harm = c->harm;
        if (par[P_CHOIR] == 0) {                 /* no singers: somebody else has their part */
            if (mel == I_CHOIR)
                mel = I_VIBES;
            if (ans == I_CHOIR)
                ans = I_VIBES;
        }
        /* the sides: the tune a little to one, the answer well to the other */
        pc.side = (int8_t)(c->flip ? 1 : -1);
        pm = 0.34f;
        pa = 0.80f;
        if (has(B_PING) && c->k != 'T') {        /* the tune itself goes from ear to ear */
            pc.side = (int8_t)((b >> 1 & 1) ^ c->flip ? 1 : -1);
            pm = 0.72f;
        }
        if (c->trade) {                          /* two players take turns, two bars each */
            if (b >> 1 & 1)
                mel = mel == pc.solo[0] ? pc.solo[1] : pc.solo[0];
            pc.side = (int8_t)(b >> 1 & 1 ? 1 : -1);
            pm = 0.66f;
        }
        if (c->k == 'T' && b >= 2) {             /* the tag again, from the other ear */
            pc.side = (int8_t)-pc.side;
            pm = 0.72f;
            lv *= 0.84f;
            if (ans != I_STRINGS && ans < I_N) {
                mel = ans;
                harm = harm_of(mel, 0);
            }
        }
        if (mel == I_THEREMIN)
            pm = 0.12f;
        ml = mel_line(c, b, &k);
        if (c->k == 'B' && mel == I_PIANO && harm == H_ONE)
            harm = H_OCT;
        sung = line_bar(ml, k, mel, harm, pm * (float)pc.side, lv, 0, h, R_MEL);
        if (c->dbl)                              /* the strings with it, in sixths, an octave up if they can */
            line_bar(ml, k, I_STRINGS, harm == H_BLOCK ? H_OCT : H_SIX, 0.0f, lv * 0.82f, 0, h, R_STR);
        al = ans_line(c, b, &k);
        if (ans < I_N && !(c->dbl && ans == I_STRINGS) && !silent_bar(al, k)) {
            answering = 1;
            line_bar(al, k, ans, c->aharm, -pa * (float)pc.side, lv * 0.86f, 1, h, R_ANS);
        }
        if (!two)                                /* (one chord all bar: it keeps off all the tune holds) */
            held_pcs[0] |= held_pcs[1];
        if (c->str)
            pad_bar(h, two, answering && ans == I_STRINGS, lv, 0);
        else if (has(B_STR) && (mel == I_STRINGS || c->dbl))
            cello_bar(h, two, lv);
        if (c->cho && par[P_CHOIR])
            choir_bar(h, two, lv);
        if (c->comp)
            comp_bar(h, two, c->comp, mel, lv);
        if (c->bass)
            bass_bar(h, two, &nx[0], c->bass, lv);
        if (c->perc && !(closing && legato && b == 3))
            perc_bar(c->perc, b == c->bars - 1 && c->bars == 8, pc.rhythm == G_BEGUINE ? lv * 0.76f : lv);
        /* the harp and the celesta's small notes, as Sparkle allows */
        if (has(B_HARP)) {
            int nk = pc.si + 1 < pc.nsec ? pc.sec[pc.si + 1].k : 0, last = b == c->bars - 1;
            if (c->k == 'K' && b == 1 && spark >= 10)
                gliss(pc.tb - 24, pc.tb, 55, 91, &h[1], 0.36f * lv);
            else if (c->k == 'I' && last && spark >= 20)
                gliss(pc.tb == 36 ? 12 : 18, pc.tb, 52, 88, &h[1], 0.32f * lv);
            else if (c->k == 'Z' && last && nk == 'B' && spark >= 35 && !answering)
                gliss(pc.tb - 18, pc.tb, 55, 86, &nx[0], 0.30f * lv);
            else if (c->k == 'V' && last && spark >= 45)
                gliss(pc.tb - 12, pc.tb, 86, 60, &h[1], 0.28f * lv);
            if (b == 0 && c->k != 'I' && spark >= 30 && legato)
                harp_roll(&h[0], 0, 0.38f * lv);
            else if (b == 4 && (c->k == 'B' || c->k == 'Z') && spark >= 60)
                harp_roll(&h[0], 0, 0.34f * lv);
        }
        if (spark >= 55 && legato && mel != I_CELESTA && ans != I_CELESTA && !answering && sung && (b & 3) == 3 && c->k != 'V')
            twinkle(&h[1], pc.tb - 18, 4, 0.62f * (float)-pc.side, 0.34f * lv);
        if (c->k == 'K' && b == 0) {             /* a cymbal under the key change */
            ev_t *e = ev_new(E_PERC, 0);
            if (e) {
                e->inst = e->note = 'C';
                e->vel = 0.8f * lv;
                e->gate = (int32_t)(1.9f * (float)pc.tb * bar_spt);
            }
        }
    }
    bar_left += ((float)pc.tb + bar_rit * (float)pc.tb * 0.5f) * bar_spt;
    if (c->k == 'E' && !legato)
        bar_left = fm_minf(bar_left, 1.4f * EN_SR);
    pc.bar++;
    if (++pc.sb >= c->bars || (c->k == 'E' && !legato)) {
        pc.sb = 0;
        pc.si++;
        if (en_repeat_on && pc.si < pc.nsec && pc.sec[pc.si].k == 'T')   /* Repeat: round again from the tune */
            pc.si = 1;
    }
}

#ifdef EN_HOST
int en_check_tunes(int verbose)                  /* every bar adds up, every chord is known */
{
    int bad = 0, i, j, b;
    for (i = 0; i < T_N; i++) {
        const tune_t *t = &TUNES[i];
        int tb = RHY[t->rhythm].beats * 12;
        const struct {
            const char *what, *s;
            int bars;
        } L[] = {{"mI", t->mI, 4}, {"mA", t->mA, 8}, {"aA", t->aA, 8}, {"mZ", t->mZ, 2}, {"aZ", t->aZ, 2}, {"mB", t->mB, 8},
                 {"aB", t->aB, 8}, {"mV", t->mV, 8}, {"mT", t->mT, 2}, {"aT", t->aT, 2}};
        const struct {
            const char *what, *s;
            int bars;
        } C[] = {{"chI", t->chI, 4}, {"chA", t->chA, 8}, {"chZ", t->chZ, 2}, {"chB", t->chB, 8}, {"chT", t->chT, 2}, {"fin", t->fin, 1}};
        for (j = 0; j < (int)(sizeof L / sizeof L[0]); j++) {
            const char *s;
            int n = 1;
            for (s = L[j].s; *s; s++)
                n += *s == '|';
            if (n != L[j].bars) {
                bad++;
                if (verbose)
                    __builtin_printf("%s %s: %d bars, not %d\n", t->name, L[j].what, n, L[j].bars);
            }
            for (b = 0; b < n; b++)
                if (bar_ticks(L[j].s, b) != tb) {
                    bad++;
                    if (verbose)
                        __builtin_printf("%s %s bar %d: %d ticks, not %d\n", t->name, L[j].what, b + 1, bar_ticks(L[j].s, b), tb);
                }
        }
        for (j = 0; j < (int)(sizeof C / sizeof C[0]); j++) {
            const char *s;
            int n = 1;
            ch_t c;
            for (s = C[j].s; *s; s++)
                n += *s == ' ';
            if (n != C[j].bars) {
                bad++;
                if (verbose)
                    __builtin_printf("%s %s: %d bars, not %d\n", t->name, C[j].what, n, C[j].bars);
            }
            for (b = 0; b < n; b++)
                if (!read_chord(C[j].s, b, 0, &c) || !read_chord(C[j].s, b, 1, &c)) {
                    bad++;
                    if (verbose)
                        __builtin_printf("%s %s bar %d: not a chord\n", t->name, C[j].what, b + 1);
                }
        }
    }
    for (i = 0; i < G_N; i++) {                  /* the rhythms' rows are two bars long */
        int steps = RHY[i].beats * 12 / RHY[i].div, n;
        for (j = 0; j < 12 && RHY[i].row[j]; j++) {
            for (n = 0; RHY[i].row[j][n]; n++)
                ;
            if (n != 2 * steps + 2) {
                bad++;
                if (verbose)
                    __builtin_printf("%s row %c: %d steps\n", RHY[i].name, RHY[i].row[j][0], n - 2);
            }
        }
        for (j = 0; j < 7; j++) {
            const char *s = j < 2 ? RHY[i].fill[j] : j < 4 ? RHY[i].bass[j - 2] : RHY[i].comp[j - 4];
            for (n = 0; s[n]; n++)
                ;
            if (n != (j < 2 ? steps : 2 * steps)) {
                bad++;
                if (verbose)
                    __builtin_printf("%s pattern %d: %d steps\n", RHY[i].name, j, n);
            }
        }
    }
    return bad;
}
#endif

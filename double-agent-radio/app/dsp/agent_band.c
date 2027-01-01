/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * DOUBLE AGENT RADIO: ashtonwallen, 2027 */
/* The arranger (included by agent.c): it takes a written theme and a plan (agent_tunes.c), fits the plan to the length
 * asked for, and writes the players' parts a bar at a time into the schedule. Its reading of the written lines and its
 * checks began as LONG STRAIGHT ROAD's. */

/* ------------------------------------------------------------- reading --- */
static int rd_note(const char **s)               /* "f#4", "bb3" -> a MIDI note */
{
    static const int8_t PC[7] = {9, 11, 0, 2, 4, 5, 7};
    const char *p = *s;
    int n = (*p >= 'a' && *p <= 'g') ? PC[*p - 'a'] : 0;
    p++;
    if (*p == '#')
        n++, p++;
    else if (*p == 'b')
        n--, p++;
    if (*p >= '0' && *p <= '9')
        n += 12 * (*p++ - '0' + 1);
    *s = p;
    return n;
}
static int rd_shape(const char *s, uint8_t *out, int max, int tr)   /* "a2 e3" -> notes; how many */
{
    int n = 0;
    while (*s && n < max) {
        out[n++] = (uint8_t)(rd_note(&s) + tr);
        while (*s == ' ')
            s++;
    }
    return n;
}
static uint16_t mode_mask(char m)                /* a scale, as semitones over its root */
{
    switch (m) {
    case 'i': return 0xAB5u;                     /* 0 2 4 5 7 9 11 */
    case 'l': return 0xAD5u;                     /* 0 2 4 6 7 9 11 */
    case 'm': return 0x6B5u;                     /* 0 2 4 5 7 9 10 */
    case 'u': return 0x6D5u;                     /* 0 2 4 6 7 9 10 */
    case 'd': return 0x6ADu;                     /* 0 2 3 5 7 9 10 */
    case 'j': return 0xAADu;                     /* 0 2 3 5 7 9 11 */
    case 'h': return 0x9ADu;                     /* 0 2 3 5 7 8 11 */
    case 'o': return 0x56Bu;                     /* 0 1 3 5 6 8 10 */
    case 'x': return 0xB6Du;                     /* 0 2 3 5 6 8 9 11 */
    case 'p': return 0x5B3u;                     /* 0 1 4 5 7 8 10 */
    default: return 0x5ADu;                      /* 0 2 3 5 7 8 10 */
    }
}
static uint16_t rot12(uint16_t m, int r)         /* a mask over r, as pitch classes */
{
    uint32_t x = (uint32_t)m << ((r % 12 + 12) % 12);
    return (uint16_t)((x | x >> 12) & 0xFFFu);
}
static int slen(const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}

/* a line: its notes, in steps from its start, and how long it is */
#define MEL_N 64
typedef struct {
    uint8_t at, len, note, orn;
} mn_t;
typedef struct {
    mn_t n[MEL_N];
    int k, len;
} mel_t;
static void mel_read(mel_t *m, const char *s)
{
    int at = 0;
    m->k = 0;
    while (*s) {
        int nt = -1, hold = 0, len = 0, times_ = 0, orn = 0;
        if (*s == '|' || *s == ' ') {
            s++;
            continue;
        }
        if (*s == '-')
            s++;
        else if (*s == '=')
            hold = 1, s++;
        else
            nt = rd_note(&s);
        if (*s == 39)
            s++;
        if (*s == '~')
            orn = 1, s++;
        if (*s == ':')
            s++;
        while (*s >= '0' && *s <= '9')
            len = len * 10 + (*s++ - '0');
        if (*s == 'x')
            for (s++; *s >= '0' && *s <= '9'; s++)
                times_ = times_ * 10 + (*s - '0');
        if (times_ < 1)
            times_ = 1;
        while (times_--) {
            if (hold && m->k) {
                m->n[m->k - 1].len = (uint8_t)(m->n[m->k - 1].len + len);
            } else if (nt >= 0 && m->k < MEL_N) {
                m->n[m->k].at = (uint8_t)at;
                m->n[m->k].len = (uint8_t)len;
                m->n[m->k].orn = (uint8_t)orn;
                m->n[m->k++].note = (uint8_t)nt;
            }
            at += len;
        }
    }
    m->len = at;
}

/* --------------------------------------------------------------- tune --- */
typedef struct {
    int ix, root, bass, third, fifth;            /* which one; its pitch classes */
    uint16_t pcs, scale;
    uint8_t k[6], p[4];                          /* the keyboards' shape, the held chord */
} chord_t;
static struct {
    const song_t *S;
    const plan_t *P;
    const groove_t *G;
    int tr, barn, split;                         /* how far up or down it is played; steps in a bar; where a bar's second chord comes */
    float sw;                                    /* how much it swings: 1 is triplets */
    chord_t ch[NCH];
    uint8_t part_of[EN_MAXSC];                   /* each part's place in the plan */
    int8_t oct[W_N];                             /* each player's octave for this tune */
    int part, bar, gbar;                         /* which part, which bar of it, the bar of the tune */
    int bars_done, bars_all, last_chord, fill, up_done, told, kind;
    uint8_t cast[3], keys[2];
    uint8_t st_v[4];                             /* what the strings hold */
    uint8_t br_on, kon;
} pc;
static mel_t m_tune, m_ans, m_line, m_riff;
static int tune_on, tune_who, two_on, ans_who, line_on, riff_on, kinst;
static int last_song = -1, last_plan = -1, force_song = -1, force_plan = -1;
static float ph_at, ph_step = 0.25f, bar_all = 1.0f;   /* (the phrase, for the screen) */
static float base_step = 5000.0f;

static void chords_read(void)
{
    int i, k;
    for (i = 0; i < NCH && pc.S->ch[i].suf; i++) {
        const schord_t *c = &pc.S->ch[i];
        chord_t *o = &pc.ch[i];
        const char *p = c->root;
        uint16_t m = mode_mask(c->mode);
        o->ix = i;
        o->root = (rd_note(&p) + pc.tr + 24) % 12;
        p = c->bass;
        o->bass = (rd_note(&p) + pc.tr + 24) % 12;
        o->scale = rot12(m, o->root);
        o->third = (o->root + ((m >> 4 & 1u) ? 4 : 3)) % 12;
        o->fifth = (o->root + ((m >> 7 & 1u) ? 7 : 6)) % 12;
        rd_shape(c->keys, o->k, 6, pc.tr);
        rd_shape(c->pad, o->p, 4, pc.tr);
        o->pcs = (uint16_t)(1u << o->root);
        for (k = 0; k < 6; k++)
            o->pcs |= (uint16_t)(1u << o->k[k] % 12);
        for (k = 0; k < 4; k++)
            o->pcs |= (uint16_t)(1u << o->p[k] % 12);
    }
}
static void chord_name(const chord_t *c, const char *suf, char *buf) { put_s(put_s(buf, EN_NOTE_NAME[c->root]), suf); }

static void octaves(void)                        /* where each player has this tune: the octave its two halves sit best in */
{
    static const uint8_t MID[W_N] = {0, 53, 69, 73, 67, 73, 70, 77, 57}, LO[W_N] = {0, 40, 55, 53, 47, 48, 55, 60, 43}, HI[W_N] = {0, 69, 86, 89, 86, 88, 84, 91, 69};
    int w, i, lo = 127, hi = 0, t;
    for (t = T_A; t <= T_B; t++) {
        mel_read(&m_tune, pc.S->tune[t]);
        for (i = 0; i < m_tune.k; i++) {
            int n = m_tune.n[i].note + pc.tr;
            lo = n < lo ? n : lo;
            hi = n > hi ? n : hi;
        }
    }
    for (w = 1; w < W_N; w++) {
        int best = 9999, o;
        for (o = -24; o <= 24; o += 12) {
            int m = (lo + hi) / 2 + o - MID[w], c = (m < 0 ? -m : m) + 6 * ((lo + o < LO[w] ? LO[w] - lo - o : 0) + (hi + o > HI[w] ? hi + o - HI[w] : 0));
            if (c < best)
                best = c, pc.oct[w] = (int8_t)o;
        }
    }
}

/* the plan fitted to about the length asked for: a short tune loses the parts marked X_CUT, the ones marked X_OPT come in
 * while there is room, then parts go round twice */
static void fit(int want)
{
    const part_t *p = pc.P->p;
    int i, n = 0, sum = 0, pass, left;
    uint8_t len[PARTS];
    while (n < PARTS && p[n].bars)
        n++;
    for (i = 0; i < n; i++) {
        len[i] = p[i].fl & X_OPT ? 0 : p[i].bars;
        sum += len[i];
    }
    for (i = n - 2; i > 0 && sum > want + 3; i--)
        if (len[i] && (p[i].fl & X_CUT)) {
            sum -= len[i];
            len[i] = 0;
        }
    for (i = 0; i < n; i++)
        if (!len[i] && (p[i].fl & (X_OPT | X_CUT)) && sum + p[i].bars <= want + 4) {
            len[i] = p[i].bars;
            sum += p[i].bars;
        }
    for (pass = 0; pass < 4; pass++)             /* 8 more bars at a time: the tune's own parts first, twice at most before three times */
        for (i = 1; i < n - 1; i++) {
            int top = p[i].bars < 8 || p[i].sec == S_LAST ? 0 : pass == 0 ? (p[i].sec == S_THEME || p[i].sec == S_SOLO ? 16 : 0) : pass < 3 ? 16 : 24;
            if (len[i] && !(p[i].fl & (X_UP | X_STOP)) && len[i] + 8 <= top && sum + 8 <= want + 4) {
                len[i] = (uint8_t)(len[i] + 8);
                sum += 8;
            }
        }
    for (i = left = 0; i < n && left < EN_MAXSC; i++)
        if (len[i]) {
            pc.part_of[left] = (uint8_t)i;
            en_sckind[left] = p[i].sec;
            en_scforce[left] = p[i].force;
            en_sclen[left++] = len[i];
        }
    en_nsc = (uint8_t)left;
    pc.bars_all = sum;
}

static float bar_ms(void) { return 60000.0f / (float)en_bpm * (float)pc.S->beats; }
static int tempo_now(void)
{
    int t = ((int)pc.S->bpm * par[P_TEMPO] + 50) / 100;
    return t < 40 ? 40 : t > 230 ? 230 : t;
}
static void set_tempo(void)
{
    en_bpm = (uint8_t)tempo_now();
    base_step = step_len = EN_SR * 60.0f / ((float)en_bpm * 4.0f);
    times();
}
static void new_song(void)
{
    const style_t *y = sty(style_i);
    int ns = 0, np = 0, i, plan, song;
    uint8_t ok[PL_N];
    en_track_no = en_track_no + 1u;
    trng = en_track_rand(en_seed_base, en_track_no);
    while (ns < 6 && y->song[ns] != XX)
        ns++;
    i = tirand(ns);
    if (ns > 1 && y->song[i] == last_song)       /* never the same tune twice running */
        i = (i + 1 + tirand(ns - 1)) % ns;
    song = force_song >= 0 ? force_song : y->song[i];
    pc.S = &SONGS[song];
    pc.G = &GROOVE[pc.S->groove];
    pc.kind = pc.S->kind;
    for (i = 0; i < 4; i++)                      /* the preset's plans that suit it, or any that do */
        if (y->plan[i] != XX && (PLANS[y->plan[i]].kinds >> pc.kind & 1))
            ok[np++] = y->plan[i];
    if (!np)
        for (i = 0; i < PL_N; i++)
            if (PLANS[i].kinds >> pc.kind & 1)
                ok[np++] = (uint8_t)i;
    i = tirand(np);
    if (np > 1 && ok[i] == last_plan)
        i = (i + 1 + tirand(np - 1)) % np;
    plan = force_plan >= 0 ? force_plan : ok[i];
    last_song = song;
    last_plan = plan;
    pc.P = &PLANS[plan];
    pc.barn = 4 * pc.S->beats;
    pc.split = pc.S->beats == 5 ? 12 : pc.S->beats == 4 ? 8 : 99;
    pc.sw = (float)pc.S->swing * 0.01f;
    pc.tr = tirand(5) - 2;                       /* up to a tone up or down */
    for (i = 0; i < 3; i++)
        pc.cast[i] = y->cast[i];
    pc.keys[0] = y->keys[0], pc.keys[1] = y->keys[1];
    chords_read();
    octaves();
    trimg = fm_db2lin((float)y->trim * 0.1f);
    set_tempo();
    fit((int)((float)LEN_MIN[par[P_LENGTH]] * 60000.0f * (0.96f + 0.02f * (float)tirand(5)) / bar_ms()));
    pc.part = pc.bar = pc.gbar = pc.bars_done = 0;
    pc.last_chord = -1;
    pc.fill = tirand(NFILL * NFILL3);
    pc.up_done = -1;
    pc.told = 0;
    for (i = 0; i < 4; i++)
        pc.st_v[i] = 0;
    pc.br_on = pc.kon = 0;
    en_song = (uint8_t)song;
    en_kind = (uint8_t)pc.kind;
    en_key = (uint8_t)((pc.S->key + pc.tr + 12) % 12);
    en_minor = pc.S->minor;
    en_beats_bar = pc.S->beats;
    en_phase = PH_BODY;
    en_section = S_INTRO;
    en_who = W_NONE;
    en_sc = 0;
    en_pos = 0;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_track_len_ms = (uint32_t)((float)pc.bars_all * bar_ms()) + 6500u;
    beat_x = 0.0f;
    jump = 0;
    en_tracks_played++;
}

/* --------------------------------------------------------------- a bar --- */
static part_t un;                                /* the part playing, as the Players knob leaves it */
static int hb;                                   /* this bar's place in the tune's eight */
static int un_last, un_stop;                     /* bars left of the part; this bar stops after its first beat */
static const part_t *un_next;
static const chord_t *r0, *r1;                   /* this bar's two as they are written */
static const chord_t *c0, *c1, *c2;              /* this bar's chord, its second one (or the same), the next bar's */

/* the chord behind a tune gives way to it: a held note that would rub against one the tune stays on, a semitone (and any
 * number of octaves) away, moves over: under the tune down to the scale's next note, over it onto the tune's own */
static chord_t cw[2];
static void give(uint8_t *v, int n, int nt, uint16_t sc)
{
    int k;
    for (k = 0; k < n; k++) {
        int x = v[k], d = nt - x;
        if (d > 0 && d % 12 == 1)
            v[k] = (uint8_t)(sc >> ((x + 10) % 12) & 1u ? x - 2 : sc >> ((x + 11) % 12) & 1u ? x - 1 : x);
        else if (d < 0 && d % 12 == -1)
            v[k] = (uint8_t)(x - 1);
    }
}
static const chord_t *give_way(int h, const chord_t *c, int b8, int from, int to)
{
    int i, lo = b8 * pc.barn;
    cw[h] = *c;
    for (i = 0; i < m_tune.k; i++) {
        int a = m_tune.n[i].at - lo, b = a + m_tune.n[i].len;
        a = a < from ? from : a;
        b = b > to ? to : b;
        if (b - a >= 3) {
            int nt = m_tune.n[i].note + pc.tr + pc.oct[tune_who];
            give(cw[h].k + 2, 4, nt, c->scale);   /* (not its two lowest) */
            give(cw[h].p, 4, nt, c->scale);
        }
    }
    return &cw[h];
}
static int32_t at(float step)                    /* a step's place in the bar: the swing bends each beat's middle later */
{
    int b = (int)step >> 2;
    float r = step - (float)(b * 4), m = 2.0f + 0.6667f * pc.sw;
    r = r < 2.0f ? r * m * 0.5f : m + (r - 2.0f) * (4.0f - m) * 0.5f;
    return (int32_t)(((float)(b * 4) + r) * step_len);
}
static int32_t span(int s, float len) { return at((float)s + len) - at((float)s); }
static int tune_at(int s)                        /* what the tune plays at a step of this bar, 0 nothing */
{
    int i, a = s + (hb * pc.barn);
    for (i = 0; tune_on && i < m_tune.k; i++)
        if (m_tune.n[i].at <= a && a < m_tune.n[i].at + m_tune.n[i].len)
            return m_tune.n[i].note + pc.tr + pc.oct[tune_who];
    return 0;
}
static const chord_t *ch_at(int s) { return s < pc.split ? c0 : c1; }
static const chord_t *nx_at(int s) { return s < pc.split && c1 != c0 ? c1 : c2; }
static void note_dbg(int step, int note, float vel, int role, int len)
{
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.gbar, step, note, vel, role, len);
#else
    (void)step, (void)note, (void)vel, (void)role, (void)len;
#endif
}
static void drum(int step, int c, float v)
{
    ev_t *e = ev_new(E_DRUM, at((float)step));
    if (!e)
        return;
    e->a = (uint8_t)c;
    e->vel = v * (0.96f + 0.08f * frand());
    note_dbg(step, c, v, R_DRUM, 1);
}
static int above(int pc_, int n) { return n + ((pc_ - n) % 12 + 12) % 12; }   /* the pitch class at n or over it */
static int who_is(int l) { return l == NOB ? W_NONE : pc.cast[l - 1]; }

static void part_plan(void)                      /* a part begins, or its next eight bars */
{
    static const int8_t INST[W_N] = {-1, -1, -1, KI_VIB, KI_CIM, KI_HPS, -1, -1, -1};
    const song_t *S = pc.S;
    int rnd = pc.bar >> 3, cap = par[P_PLAYERS], l;
    un = pc.P->p[pc.part_of[pc.part]];
    un_next = pc.part + 1 < en_nsc ? &pc.P->p[pc.part_of[pc.part + 1]] : 0;
    if ((un.fl & X_UP) && pc.up_done != pc.part) {
        pc.up_done = pc.part;
        pc.tr += 1;
        en_key = (uint8_t)((en_key + 1) % 12);
        chords_read();
        pc.last_chord = -1;
    }
    if (rnd & 1) {                               /* the second time round: somebody else has it, or it is in two parts */
        if (un.force == 4) {
            un.fl ^= X_TWO;
        } else if (un.sec == S_SOLO && un.tune == T_B) {   /* (a solo on the middle part goes on into the theme) */
            un.harm = H_A;
            un.tune = T_A;
        } else if (un.who == L1 || un.who == L2) {
            un.who = un.who == L1 ? L2 : L1;
            un.fl ^= X_ANS;
        } else if (un.who == L3) {
            un.who = L1;
        }
    }
    if (un.tune == T_A && un.who != NOB && un.sec != S_INTRO) {   /* told again, by one of them: in their own way */
        if (un.sec == S_SOLO || (un.sec == S_THEME && ((rnd & 1) || pc.told > 2))) {
            un.tune = T_AGAIN;
            un.fl &= (uint16_t)~X_ANS;
        }
        pc.told++;
    }
    /* the Players knob: only so many of them ever come in */
    if (cap < 4) {
        un.br = un.br > 2 ? 2 : un.br;
        un.dr = un.dr > 2 ? 2 : un.dr;
        un.fl &= (uint16_t)~X_CRASH;
    }
    if (cap < 3) {
        un.br = 0;
        un.st = un.st > 1 ? 1 : un.st;
        un.bo = un.bo > 1 ? 1 : un.bo;
        un.fl &= (uint16_t)~X_SWELL;
    }
    if (cap < 2) {
        un.st = 0;
        un.dr = un.dr > 1 ? 1 : un.dr;
        un.ke = un.ke > 2 ? 2 : un.ke;
        un.rf = un.rf == 2 ? 0 : un.rf;
    }
    if (cap < 1) {
        un.dr = un.bo = 0;
        un.ke = un.ke > 1 ? 1 : un.ke;
        un.bs = un.bs == 3 ? 0 : un.bs > 1 ? 1 : un.bs;
        un.fl &= (uint16_t)~(X_ANS | X_TWO | X_FILL | X_SNAP);
    }
    tune_who = who_is(un.who);
    if (cap < 1 && (tune_who == W_STRINGS || tune_who == W_BRASS))   /* (and those two are a crowd) */
        tune_who = pc.cast[0] == tune_who ? pc.cast[1] : pc.cast[0];
    tune_on = tune_who != W_NONE;
    two_on = (un.fl & X_TWO) != 0;
    /* whoever has the tune isn't also behind it */
    if (tune_who == W_STRINGS && un.st > 1)
        un.st = 1;
    if (tune_who == W_BRASS)
        un.br = 0;
    kinst = pc.keys[un.harm == H_B];
    if (tune_on && INST[tune_who] == kinst)
        kinst = pc.keys[un.harm != H_B];
    if (tune_on && INST[tune_who] == kinst)
        kinst = kinst == KI_VIB ? KI_HPS : KI_VIB;
    line_on = un.st == 3;
    riff_on = un.rf == 1 && un.harm == H_R;
    ans_who = W_NONE;
    if ((un.fl & X_ANS) && tune_on && un.harm == H_A) {
        for (l = L1; l <= L3 && ans_who == W_NONE; l++)
            if (who_is(l) != tune_who && who_is(l) != W_BRASS && who_is(l) != W_STRINGS)
                ans_who = who_is(l);
        if (ans_who == W_NONE)
            ans_who = tune_who == W_VIBES ? W_GTR : W_VIBES;
    }
    if (tune_on)
        mel_read(&m_tune, S->tune[un.tune]);
    if (ans_who != W_NONE)
        mel_read(&m_ans, S->tune[T_ANS]);
    if (line_on)
        mel_read(&m_line, S->tune[T_LINE]);
    if (un.harm == H_R)
        mel_read(&m_riff, S->tune[T_RIFF]);
}

static char row(const char *f, int b8, int s) { return f[(b8 * pc.barn + s) % slen(f)]; }
static void drums_bar(int b8)
{
    const groove_t *G = pc.G;
    int s, N = pc.barn, d = un.dr;
    const char *f = 0;
    float lvl = d == 1 ? 0.82f : d == 2 ? 0.90f : 1.0f, bl = un.bo == 1 ? 0.68f : 0.88f;
    char x;
    if (un_stop) {
        if (d >= 2) {
            drum(0, 'K', 0.90f);
            drum(0, d == 3 ? 'S' : 'B', 0.84f);
            drum(0, 'D', 0.60f);
        }
        return;
    }
    if ((un.fl & X_SWELL) && un_last == 1) {     /* a cymbal rolled up into the next part */
        ev_t *e = ev_new(E_DRUM, at((float)(N / 2)));
        if (e) {
            e->a = 'W';
            e->vel = 0.42f;
            e->gate = (int32_t)((float)(N / 2) * step_len);
            note_dbg(N / 2, 'W', 0.42f, R_DRUM, N / 2);
        }
    }
    if ((d >= 2 || un.bo) && (un.fl & X_FILL) && un_last == 1)
        f = N == 12 ? FILL3[(pc.fill + pc.part) % NFILL3] : N == 20 ? FILL5[(pc.fill + pc.part) % NFILL3] : FILL[(pc.fill + pc.part) % NFILL];
    for (s = 0; s < N; s++) {
        if (f && f[s] != '-') {                  /* the fill takes over from its first stroke */
            for (; s < N; s++) {
                x = f[s];
                if (x == '.')
                    continue;
                if (x == 'S' || x == 's')
                    drum(s, d == 3 ? 'S' : 'B', (x == 's' ? 0.40f : 0.72f) * lvl);
                else if (x == 'T')
                    drum(s, 'T', 0.80f * lvl);
                else
                    drum(s, x == 'h' ? 'H' : x == 'l' ? 'L' : x, x == 'h' || x == 'l' ? 0.48f : 0.78f);
            }
            return;
        }
        if (d >= 2 && (x = row(G->kick, b8, s)) != '.')
            drum(s, 'K', (x == 'X' ? 0.90f : x == 'x' ? 0.66f : 0.36f) * lvl);
        if (d && d < 3 && (x = row(G->brush, b8, s)) != '.' && (d > 1 || x == 'w'))   /* (brushes, or sticks) */
            drum(s, x, x == 'B' ? 0.68f : x == 'b' ? 0.46f : 0.62f);
        if (d == 3 && (x = row(G->stick, b8, s)) != '.')
            drum(s, x == 's' ? 'S' : x == 'r' ? 'R' : x, x == 'S' ? 0.74f : x == 's' ? 0.26f : x == 'R' ? 0.78f : 0.42f);
        if (d && (x = row(G->ride, b8, s)) != '.')
            drum(s, x == 'P' ? 'P' : 'D', (x == 'd' ? 0.40f : 0.62f) * lvl);
        if (d >= 2 && row(G->hat, b8, s) == 'h')
            drum(s, 'h', 0.62f * lvl);
        if (un.bo && (x = row(G->bongo, b8, s)) != '.')
            drum(s, x == 'h' ? 'H' : x == 'l' ? 'L' : x == 'S' ? 's' : x, (x == 'H' || x == 'L' ? 0.80f : x == 'S' ? 0.70f : x == 't' ? 0.44f : 0.50f) * bl);
        if (d >= 2 && (x = row(G->small, b8, s)) != '.')
            drum(s, 'q', (x == 'Q' ? 0.72f : 0.44f) * lvl);
        if ((un.fl & X_SNAP) && row(G->snap, b8, s) == 'n')
            drum(s, 'n', 0.66f);
    }
}

/* a bass figure's note over a chord */
static int fig_note(char x, const chord_t *c, const chord_t *nx, int lo)
{
    int r = above(c->bass, lo), n;
    switch (x) {
    case '5':
        n = above(c->fifth, lo);
        return n;
    case 'F': return above(c->fifth, r);
    case '8': return r + 12;
    case '3': return above(c->third, r);
    case '6': return above((c->root + ((c->scale >> ((c->root + 9) % 12) & 1u) ? 9 : 8)) % 12, r);
    case '7': return above((c->root + ((c->scale >> ((c->root + 10) % 12) & 1u) ? 10 : 11)) % 12, r);
    case 'a': case 'A':
        n = above(nx->bass, lo);
        n = x == 'a' ? n - 1 : n + 1;
        return n < lo ? n + 2 : n;               /* (below the neck: from the other side) */
    default: return r;
    }
}
static void figure(const char *f, int b8, int lo, int type, int role, float v0, float gmax)
{
    int s, n = slen(f), N = pc.barn;
    for (s = 0; s < N; s++) {
        char x = f[(b8 * N + s) % n];
        int k, len = 1, turn = (s == pc.split && c1 != c0) || (s == 0 && role == R_BASS);
        ev_t *e;
        float v;
        if ((x == '.' && !(turn && s)) || (un_stop && s))
            continue;
        if (turn)                                /* (a new chord begins on its own bass note) */
            x = '1';
        for (k = 1; s + k < N && f[(b8 * N + s + k) % n] == '.' && !(s + k == pc.split && c1 != c0); k++)
            len++;
        if (un_stop)
            len = 4;
        if (!(e = ev_new(type, at((float)s))))
            return;
        v = v0 * (s == 0 ? 1.0f : s % 8 == 0 ? 0.95f : s % 4 == 0 ? 0.90f : 0.78f);
        e->note[0] = (uint8_t)fig_note(x, ch_at(s), nx_at(s), lo);
        e->vel = v;
        e->gate = span(s, fm_minf((float)len * (type == E_BASS ? 0.96f : 0.92f), gmax));
        note_dbg(s, e->note[0], v, role, len);
    }
}

static void key(int32_t when, int s, int note, float v, int32_t gate, int len)
{
    ev_t *e = ev_new(E_KEY, when);
    if (!e)
        return;
    e->a = (uint8_t)kinst;
    e->note[0] = (uint8_t)note;
    e->vel = v;
    e->gate = gate;
    note_dbg(s, note, v, R_KEYS, len);
}
static void keys_bar(int b8)                     /* the keyboard behind the tune */
{
    const char *f;
    int s, k, N = pc.barn;
    float lv = un.ke == 1 ? 0.84f : un.ke == 2 ? 0.92f : 1.0f;
    ev_t *e;
    for (s = 0; s < N; s += pc.split < N ? pc.split : N) {   /* the harmony moves: stop what isn't in it */
        if (!pc.kon || (s && c1 == c0))
            continue;
        if ((e = ev_new(E_KSTOP, at((float)s))) != 0)
            for (e->pcs = 0, k = 0; k < 6; k++)
                e->pcs |= (uint16_t)(1u << ch_at(s)->k[k] % 12);
    }
    pc.kon = un.ke != 0;
    if (!un.ke)
        return;
    f = pc.G->keys[kinst][un.ke - 1];
    for (s = 0; s < N; s++) {
        char x = row(f, b8, s);
        const chord_t *c = ch_at(s);
        int len = 1, turn = s == pc.split && c1 != c0;
        float v = (s == 0 ? 0.74f : s % 8 == 0 ? 0.68f : s % 4 == 0 ? 0.64f : 0.55f) * (0.97f + 0.06f * frand()) * lv;
        if (un_stop) {                           /* one chord, and wait */
            if (s)
                break;
            x = 'C';
        }
        if (x == '.' && !(turn && kinst == KI_VIB))
            continue;
        if (x == '.')
            x = 'C';
        for (k = 1; s + k < N && row(f, b8, s + k) == '.'; k++)
            len++;
        if (x >= '0' && x <= '5') {
            int nt = (s < pc.split ? r0 : r1)->k[x - '0'], t = tune_at(s);
            if (t && ((t - nt) % 12 == 1 || (nt - t) % 12 == 1))
                nt = c->k[x - '0'];
            key(at((float)s), s, nt, v * (kinst == KI_VIB ? 0.82f : 1.0f), kinst == KI_HPS ? span(s, fm_minf((float)len * 0.96f, 7.0f)) : 0, len);
        } else if (x == 'T') {                   /* the upper ones in a tremolo */
            if (!(e = ev_new(E_TREM, at((float)s))))
                return;
            e->note[0] = c->k[2], e->note[1] = c->k[4], e->note[2] = c->k[3], e->note[3] = c->k[5];
            e->b = 4;
            e->vel = 0.46f * lv;
            e->gate = span(s, turn || (s < pc.split && s + len > pc.split && c1 != c0) ? (float)(pc.split - s) : (float)len) - (int32_t)(0.06f * EN_SR);
            note_dbg(s, c->k[2], e->vel, R_KEYS, len);
            note_dbg(s, c->k[4], e->vel, R_KEYS, len);
        } else {
            int from = x == 'd' ? 4 : x == 'r' ? 0 : 2;
            int32_t gate = un_stop ? span(s, 5.0f) : x == 'c' ? span(s, 1.6f) : kinst == KI_HPS ? span(s, (float)len * 0.96f) : 0;
            for (k = from; k < 6; k++)           /* (never quite together: a few milliseconds, or a slow roll) */
                if (k == from || c->k[k] != c->k[k - 1])
                    key(at((float)s) + (int32_t)((float)(k - from) * (x == 'r' ? 0.045f : kinst == KI_HPS ? 0.006f : 0.003f) * EN_SR), s, c->k[k],
                    v * (kinst == KI_VIB ? 0.70f : x == 'c' ? 0.74f : 0.80f) * (k == 5 ? 1.0f : 0.88f), gate, len);
        }
    }
}

static void riff_bar(int b8)                     /* the theme's own riff, on the low guitar, and the bass with it: four bars, going round */
{
    int i, lo = (b8 & 3) * pc.barn, hi = lo + pc.barn, t;
    for (i = 0; i < m_riff.k; i++) {
        const mn_t *n = &m_riff.n[i];
        int s = n->at - lo;
        if (n->at < lo || n->at >= hi)
            continue;
        for (t = 0; t < (un.bs == 3 ? 2 : 1); t++) {
            ev_t *e = ev_new(t ? E_BASS : E_FIG, at((float)s));
            int nt = n->note + pc.tr;
            if (!e)
                return;
            if (t)
                nt = nt - 12 >= 28 ? nt - 12 : nt;
            e->note[0] = (uint8_t)nt;
            e->vel = (s == 0 ? 0.90f : s % 8 == 0 ? 0.85f : 0.78f) * (un.force ? 1.0f : 0.92f) * (t ? 0.92f : 1.0f);
            e->gate = span(s, (float)n->len * (n->len >= 8 ? 1.0f : 0.94f));
            note_dbg(s, nt, e->vel, t ? R_BASS : R_RIFF, n->len);
        }
    }
}

#define HOLD 0x7FFFFFF
static void strings_bar(int b8)                  /* the held chord: low and hushed, or an octave up */
{
    static const float VS[5] = {0.0f, 0.34f, 0.36f, 0.26f, 0.30f};
    int k, h, lv = un.st, up;
    ev_t *e;
    if (!lv || un_stop) {
        if (pc.st_v[0] && (e = ev_new(E_SECOFF, un_stop ? span(0, 3.0f) : 0)) != 0) {
            e->b = 0, e->note[1] = 4;
            e->vel = un_stop ? 0.10f : 0.45f;
        }
        if (!lv || !pc.st_v[0]) {
            for (k = 0; k < 4; k++)
                pc.st_v[k] = 0;
            return;
        }
        for (k = 0; k < 4; k++)
            pc.st_v[k] = 0;
        return;
    }
    up = lv == 2 ? 12 : 0;
    for (h = 0; h < 2; h++) {
        const chord_t *c = h ? c1 : c0;
        int s = h ? pc.split : 0;
        if (h && c1 == c0)
            break;
        for (k = 0; k < 4; k++) {
            int nt = c->p[k] + up;
            if (pc.st_v[k] == nt && (b8 & 7))    /* (it is held already) */
                continue;
            if (!(e = ev_new(E_SEC, at((float)s))))
                return;
            e->b = (uint8_t)k;
            e->note[0] = (uint8_t)nt;
            e->note[1] = un.force >= 3 ? 12 : 30;   /* how fast they begin, in hundredths */
            e->note[2] = un.fl & X_SHIVER ? 1 : 0;
            e->vel = VS[lv] * (k == 3 ? 1.06f : 0.95f);
            e->gate = HOLD;
            note_dbg(s, nt, e->vel, R_STRINGS, pc.barn);
            pc.st_v[k] = (uint8_t)nt;
        }
    }
}
static void brass_bar(int b8)
{
    const char *f;
    int s, k, N = pc.barn, dn;
    ev_t *e;
    if (!un.br) {
        if (pc.br_on)
            ev_new(E_BROFF, 0);
        pc.br_on = 0;
        return;
    }
    f = pc.G->brass[un.br - 1];
    pc.br_on = 1;
    for (s = 0; s < N; s++) {
        char x = row(f, b8, s);
        const chord_t *c = ch_at(s);
        int how, len = 1;
        float v, g;
        if (un_stop) {
            if (s)
                return;
            x = un.br > 1 ? 'S' : 'x';
        }
        if (x == '.')
            continue;
        if (x == 'x') {
            ev_new(E_BROFF, at((float)s));
            continue;
        }
        for (k = 1; s + k < N && row(f, b8, s + k) == '.'; k++)
            len++;
        if (s + len == N)                        /* (it may go on over the bar line, if the chord does) */
            for (k = 0; c2->ix == c->ix && k < N && row(f, b8 + 1, k) == '.'; k++)
                len++;
        how = x == '-' ? BR_HOLD : x == 's' || x == 'S' ? BR_STAB : x == 'a' ? BR_LEAN : x == '<' ? BR_SWELL : BR_FALL;
        v = x == 'S' || x == 'F' ? 0.92f : x == 's' ? 0.68f : x == 'f' ? 0.74f : x == 'a' ? 0.66f : x == '<' ? 0.80f : 0.40f;
        v *= un.br == 1 ? 0.84f : 1.0f;
        g = how == BR_STAB ? 1.5f : how == BR_FALL ? fm_minf((float)len, 4.0f) : (float)len;
        dn = c->p[0] >= 57 ? 12 : 0;
        for (k = 0; k < 4; k++) {
            if (!(e = ev_new(E_BRASS, at((float)s))))
                return;
            e->a = (uint8_t)how;
            e->b = (uint8_t)k;
            e->note[0] = (uint8_t)(c->p[k] - dn);
            e->vel = v * (k == 3 ? 1.06f : 0.94f);
            e->gate = span(s, g);
            note_dbg(s, e->note[0], e->vel, R_BRASS, (int)g);
        }
    }
}

static int harmony(int note, const chord_t *c)   /* the second voice: the chord tone a third or more below */
{
    int n;
    for (n = note - 3; n > note - 10; n--)
        if (c->pcs >> (n % 12) & 1u)
            return n;
    return note - 12;
}
static int neighbour(int note, const chord_t *c) /* how far up the scale's next note is */
{
    int i = 1;
    while (i < 3 && !(c->scale >> ((note + i) % 12) & 1u))
        i++;
    return i;
}
/* a line's notes in this bar, to whoever plays it */
static void line_bar(const mel_t *m, int b8, int who, int lane, int oct, float lv, int two, int role)
{
    int i, lo = b8 * pc.barn, hi = lo + pc.barn;
    for (i = 0; i < m->k; i++) {
        const mn_t *n = &m->n[i];
        int s = n->at - lo, leg, nt = n->note + pc.tr + oct;
        float v;
        int32_t g;
        ev_t *e;
        if (n->at < lo || n->at >= hi)
            continue;
        leg = i + 1 < m->k && m->n[i + 1].at == n->at + n->len && m->n[i + 1].note != n->note;
        v = (0.74f + (s == 0 ? 0.06f : 0.0f) + (n->len >= 8 ? 0.06f : n->len <= 2 ? -0.05f : 0.0f)) * lv;
        v *= b8 == 4 || b8 == 5 ? 1.05f : 1.0f;  /* (the phrase leans on its third quarter) */
        g = (int32_t)((float)span(s, (float)n->len) * (leg ? 1.0f : n->len >= 8 ? 0.93f : 0.80f));
        if (!(e = ev_new(E_LEAD, at((float)s))))
            return;
        e->a = (uint8_t)who;
        e->b = (uint8_t)lane;
        e->note[0] = (uint8_t)nt;
        e->vel = v;
        e->gate = g;
        if (n->orn && (who == W_FLUTE || who == W_TRUMPET))
            e->pcs = (uint16_t)neighbour(nt, ch_at(s));
        note_dbg(s, nt, v, role, n->len);
        if ((two || (!lane && (who == W_BRASS || who == W_STRINGS))) && (e = ev_new(E_LEAD, at((float)s))) != 0) {
            e->a = (uint8_t)who;
            e->b = 1;                            /* (a section alone plays it in octaves) */
            e->note[0] = (uint8_t)(who == W_BRASS ? nt + 12 : two ? harmony(nt, ch_at(s)) : nt - 12);
            e->vel = v * (who == W_BRASS ? 0.62f : 0.80f);
            e->gate = g;
            note_dbg(s, e->note[0], v, R_SECOND, n->len);
        }
    }
}
/* the same, bowed behind the one who has it: the top voice, and one an octave under it */
static void behind(const mel_t *m, int b8, int oct, float lv)
{
    int i, lo = b8 * pc.barn, hi = lo + pc.barn, k;
    for (i = 0; i < m->k; i++) {
        const mn_t *n = &m->n[i];
        int s = n->at - lo, nt = n->note + pc.tr + oct;
        if (n->at < lo || n->at >= hi)
            continue;
        for (k = 0; k < 2; k++) {
            ev_t *e = ev_new(E_SEC, at((float)s));
            if (!e)
                return;
            e->b = (uint8_t)(4 + k);
            e->note[0] = (uint8_t)(k ? nt - 12 : nt);
            e->note[1] = 7;
            e->vel = lv * (k ? 0.80f : 1.0f);
            e->gate = span(s, (float)n->len * 0.99f);
            note_dbg(s, e->note[0], e->vel, R_STRINGS, n->len);
        }
    }
}

/* the last chord: the low guitar's root, the keyboard slowly across it, and the others under that */
static void last_chord(void)
{
    const chord_t *c = &pc.ch[pc.S->last];
    int k, cap = par[P_PLAYERS];
    ev_t *e;
    un.fl = 0;
    un_stop = 0;
    c0 = c1 = c2 = c;
    if ((e = ev_new(E_KSTOP, 0)) != 0)
        for (e->pcs = 0, k = 0; k < 6; k++)
            e->pcs |= (uint16_t)(1u << c->k[k] % 12);
    kinst = pc.keys[0];
    for (k = 1; k < 6; k++)
        key((int32_t)((0.10f + 0.085f * (float)k) * EN_SR), 0, c->k[k], 0.50f + 0.03f * (float)k, kinst == KI_HPS ? (int32_t)(4.5f * EN_SR) : 0, 32);
    if ((e = ev_new(E_FIG, 0)) != 0) {
        e->note[0] = (uint8_t)above(c->root, 40);
        e->vel = 0.76f;
        e->gate = (int32_t)(5.0f * EN_SR);
        note_dbg(0, e->note[0], e->vel, R_RIFF, 32);
    }
    if (cap > 0 && (e = ev_new(E_BASS, 0)) != 0) {
        e->note[0] = (uint8_t)above(c->root, 28);
        e->vel = 0.70f;
        e->gate = (int32_t)(3.0f * EN_SR);
        note_dbg(0, e->note[0], e->vel, R_BASS, 32);
    }
    for (k = 0; k < 4 && cap > 1; k++)
        if ((e = ev_new(E_SEC, 0)) != 0) {
            e->b = (uint8_t)k;
            e->note[0] = c->p[k];
            e->note[1] = 25;
            e->vel = 0.28f;
            e->gate = (int32_t)(3.6f * EN_SR);
            note_dbg(0, c->p[k], e->vel, R_STRINGS, 32);
        }
    if (pc.br_on)
        ev_new(E_BROFF, 0);
    for (k = 0; k < 4; k++)
        pc.st_v[k] = 0;
    pc.br_on = pc.kon = 0;
}

static const chord_t *harm_at(int h, int bar, int half, int *ci)   /* "." is the chord before it */
{
    const char *s = pc.S->harm[h];
    int i = (bar & 7) * 2 + half;
    while (i > 0 && s[i] == '.')
        i--;
    *ci = s[i] - '0';
    return &pc.ch[*ci];
}
static void compose(void)                        /* the next bar */
{
    int ci, cj, ck, b8, len, plen;
    if (tempo_now() != en_bpm) {                 /* Tempo turned: from this bar */
        set_tempo();
        en_track_len_ms = en_track_ms + (uint32_t)((float)(pc.bars_all - pc.bars_done - pc.bar) * bar_ms()) + 6500u;
    }
    step_len = base_step;
    len = pc.part < en_nsc ? en_sclen[pc.part] : 0;
    if (pc.bar >= len && en_hold_on && pc.part < en_nsc)   /* held: it goes round */
        pc.bar = len >= 16 && pc.bar < 16 ? 8 : 0;
    if (jump && pc.gbar > 0)
        pc.bar = len;
    jump = 0;
    if (pc.bar >= len) {                         /* on to the next part */
        pc.bars_done += len;
        pc.part++;
        pc.bar = 0;
    }
    beat_x = 0.0f;
    if (pc.part >= en_nsc) {                     /* the end */
        en_phase = PH_END;
        en_section = S_END;
        en_sc = (uint8_t)(en_nsc ? en_nsc - 1 : 0);
        en_pos = 65535u;
        en_phrase_pos = 1.0f;
#ifdef EN_HOST
        if (en_dbg_mark)
            en_dbg_mark(pc.gbar, pc.part, S_END, 0, "end");
#endif
        last_chord();
        ring_left = (int)(EN_SR * 6.5f);
        return;
    }
    len = en_sclen[pc.part];
    if ((pc.bar & 7) == 0) {
        part_plan();
        en_sc = (uint8_t)pc.part;
        en_section = un.sec;
        en_who = (uint8_t)tune_who;
#ifdef EN_HOST
        if (en_dbg_mark)
            en_dbg_mark(pc.gbar, pc.part, en_section, pc.bar >> 3, pc.P->name);
#endif
    }
    un_last = len - pc.bar;                      /* 1: this is the part's last bar */
    un_stop = (un.fl & X_STOP) && un_last == 1 && !en_hold_on;
    /* four bars of the theme: its second half, which comes home; but the first half if it is the beginning */
    b8 = pc.bar & 7;
    hb = b8;
    if (len == 4 && pc.part > 1)
        hb += 4;
    plen = pc.barn == 12 ? 8 : 4;                /* the picture's phrase: four bars, or a waltz's eight */
    if (b8 % plen == 0)
        en_phrase++;
    ph_at = (float)(b8 % plen) / (float)plen;
    ph_step = 1.0f / (float)plen;
    if (un.sec == S_LAST && pc.part == en_nsc - 1 && un_last <= 2)   /* it slows down to its end */
        step_len = base_step * (un_last == 2 ? 1.05f : 1.14f);
    en_pos = (uint16_t)((uint32_t)(pc.bars_done + pc.bar) * 65535u / (uint32_t)pc.bars_all);
    c0 = harm_at(un.harm, hb, 0, &ci);
    c1 = harm_at(un.harm, hb, 1, &cj);
    if (b8 == 7 || un_last == 1)
        c2 = un_next ? harm_at(un_next->harm, un_next->bars == 4 && pc.part > 0 ? 4 : 0, 0, &ck) : &pc.ch[pc.S->last];
    else
        c2 = harm_at(un.harm, hb + 1, 0, &ck);
    {
        int h;
        for (h = 0; h < 2; h++) {
            const chord_t *c = h ? c1 : c0;
            int cx = h ? cj : ci;
            ev_t *e;
            if (cx == pc.last_chord && (h || b8))
                continue;
            pc.last_chord = cx;
            if ((e = ev_new(E_CHORD, at((float)(h ? pc.split : 0)))) != 0)
                e->pcs = c->pcs;
#ifdef EN_HOST
            if (en_dbg_chord) {
                char nm[20];
                chord_name(c, pc.S->ch[cx].suf, nm);
                en_dbg_chord(pc.gbar, h ? pc.split : 0, nm, c->root, c->pcs);
            }
#endif
        }
    }
    r0 = c0, r1 = c1;
    if (tune_on) {
        int one = c1 == c0;
        c0 = give_way(0, c0, hb, 0, one ? pc.barn : pc.split);
        c1 = one ? c0 : give_way(1, c1, hb, pc.split, pc.barn);
    }
    if (pc.bar == 0 && (un.fl & X_CRASH))
        drum(0, 'C', un.force == 4 ? 0.52f : 0.34f);
    else if (b8 == 4 && un.dr == 3)
        drum(0, 'C', 0.26f);
    /* the tune first, so nothing can crowd it out of the schedule */
    if (tune_on)
        line_bar(&m_tune, hb, tune_who, 0, pc.oct[tune_who], un.force == 4 ? 1.06f : un.force == 0 ? 0.94f : 1.0f, two_on, R_LEAD);
    if (ans_who != W_NONE)
        line_bar(&m_ans, hb, ans_who, 1, pc.oct[ans_who], 0.66f, 0, R_SECOND);
    if (riff_on)
        riff_bar(hb);
    else if (un.rf == 2)
        figure(pc.G->chug, hb, 40, E_FIG, R_RIFF, un.force == 4 ? 0.62f : 0.52f, 1.4f);
    if (un.bs && !(un.bs == 3 && riff_on))
        figure(pc.G->bass[un.bs == 1 ? 0 : 1], hb, 28, E_BASS, R_BASS, un.force == 4 ? 0.90f : 0.80f, 16.0f);
    keys_bar(hb);
    strings_bar(b8);
    if (line_on)
        behind(&m_line, hb, 0, 0.50f);
    else if (un.st == 4)
        behind(&m_tune, hb, pc.oct[W_STRINGS], 0.50f);
    brass_bar(hb);
    drums_bar(hb);
    pc.bar++;
    pc.gbar++;
    bar_all = step_len * (float)pc.barn;
    bar_left += bar_all;
}

/* ----------------------------------------------------------- the checks --- */
#ifdef EN_HOST
#include <stdio.h>
#include <string.h>
void en_force(int song, int plan) { force_song = song, force_plan = plan; }
int en_nplans(void) { return PL_N; }
const char *en_plan_name(int m) { return PLANS[(unsigned)m < PL_N ? m : 0].name; }
int en_plan_kind(int m) { return PLANS[(unsigned)m < PL_N ? m : 0].kinds; }
int en_song_kind(int s) { return SONGS[(unsigned)s < (unsigned)SONG_N ? s : 0].kind; }
static int harm_i(const char *h, int bar, int half)
{
    int i = (bar & 7) * 2 + half;
    while (i > 0 && h[i] == '.')
        i--;
    return h[i] - '0';
}
static uint16_t shape_pcs(const schord_t *c)
{
    uint8_t a[8];
    uint16_t m = 0;
    int n, i;
    n = rd_shape(c->keys, a, 8, 0);
    for (i = 0; i < n; i++)
        m |= (uint16_t)(1u << a[i] % 12);
    n = rd_shape(c->pad, a, 8, 0);
    for (i = 0; i < n; i++)
        m |= (uint16_t)(1u << a[i] % 12);
    return m;
}
/* kind: 0 a tune, 1 the line under it or the answers, 2 the low guitar's riff */
static int line_check(int si, const char *nm, const char *s, const char *harm, int kind, int verbose)
{
    const song_t *S = &SONGS[si];
    int bad = 0, bar = 0, at_ = 0, last = -1, lo = 127, hi = 0, N = 4 * S->beats, split = S->beats == 5 ? 12 : S->beats == 4 ? 8 : 99, lead_to = -1;
    while (1) {
        int nt = -1, len = 0, rest = 0, hold = 0, rep = 0, half = at_ >= split, ci = harm_i(harm, bar, half), root, passing = 0;
        const schord_t *c = &S->ch[ci];
        const char *rp = c->root;
        uint16_t sc, pcs = shape_pcs(c);
        root = (rd_note(&rp) + 12) % 12;
        sc = rot12(mode_mask(c->mode), root);
        if (*s == '|' || !*s) {
            if (at_ != N) {
                printf("FAULT %s %s bar %d: %d steps\n", S->name, nm, bar + 1, at_);
                bad++;
            }
            at_ = 0;
            bar++;
            if (!*s)
                break;
            s++;
            continue;
        }
        if (*s == '-')
            rest = 1, s++;
        else if (*s == '=')
            hold = 1, s++;
        else
            nt = rd_note(&s);
        if (*s == 39)
            passing = 1, s++;
        if (*s == '~')
            s++;
        if (*s != ':') {
            printf("FAULT %s %s bar %d: no length at '%s'\n", S->name, nm, bar + 1, s);
            return bad + 1;
        }
        s++;
        while (*s >= '0' && *s <= '9')
            len = len * 10 + (*s++ - '0');
        if (*s == 'x')
            for (s++; *s >= '0' && *s <= '9'; s++)
                rep = rep * 10 + (*s - '0');
        if (*s == ' ')
            s++;
        if (lead_to >= 0) {                      /* (the note before was outside: it has to go on by a semitone) */
            if (nt < 0 || (nt != lead_to + 1 && nt != lead_to - 1))
                printf("FAULT %s %s bar %d: a passing note that doesn't pass\n", S->name, nm, bar + 1), bad++;
            lead_to = -1;
        }
        if (hold && last >= 0 && !(sc >> (last % 12) & 1u))   /* (a note held into another chord has to fit there too) */
            printf("FAULT %s %s bar %d: %s held into %s%s\n", S->name, nm, bar + 1, EN_NOTE_NAME[last % 12], EN_NOTE_NAME[root], c->suf), bad++;
        if (nt >= 0 && last >= 0 && half == 0 && at_ + len > split && harm_i(harm, bar, 1) != ci) {
            const schord_t *d = &S->ch[harm_i(harm, bar, 1)];
            const char *dp = d->root;
            if (!(rot12(mode_mask(d->mode), rd_note(&dp) + 12) >> (nt % 12) & 1u))
                printf("FAULT %s %s bar %d: %s goes on into the second chord\n", S->name, nm, bar + 1, EN_NOTE_NAME[nt % 12]), bad++;
        }
        if (nt >= 0) {
            const char *nq = *s == '|' ? s + 1 : s;  /* (a leaning note, a beat long, that goes on by a step is fine) */
            int iv = ((nt - root) % 12 + 12) % 12, after = *nq >= 'a' && *nq <= 'g' ? rd_note(&nq) - nt : 99, leans = after >= -2 && after <= 2 && after;
            int strong = at_ % (N == 12 ? 12 : 8) == 0 && len >= 4 && !leans, long_ = len >= 8, in = pcs >> (nt % 12) & 1u;
            lo = nt < lo ? nt : lo;
            hi = nt > hi ? nt : hi;
            if (passing) {
                lead_to = nt;
                if (len > 4)
                    printf("FAULT %s %s bar %d: a long passing note\n", S->name, nm, bar + 1), bad++;
            } else if (!(sc >> (nt % 12) & 1u)) {
                printf("FAULT %s %s bar %d: %s%d outside the scale of %s%s\n", S->name, nm, bar + 1, EN_NOTE_NAME[nt % 12], nt / 12 - 1,
                       EN_NOTE_NAME[root], c->suf);
                bad++;
            }
            if (!passing && !in && iv == 5 && (c->mode == 'i' || c->mode == 'm' || c->mode == 'p') && (strong || long_)) {
                printf("FAULT %s %s bar %d: the fourth held over %s%s\n", S->name, nm, bar + 1, EN_NOTE_NAME[root], c->suf);
                bad++;
            }
            if (!passing && !in && (iv == 8 || iv == 1) && (strong || long_)) {
                printf("FAULT %s %s bar %d: a flat %s held over %s%s\n", S->name, nm, bar + 1, iv == 8 ? "sixth" : "second", EN_NOTE_NAME[root], c->suf);
                bad++;
            }
            if (kind == 2 && at_ == 0) {         /* the riff's bars begin on the chord's root, or its bass */
                const char *bp = c->bass;
                if (iv != 0 && (rd_note(&bp) + 12) % 12 != nt % 12) {
                    printf("FAULT %s %s bar %d: begins on %s over %s%s\n", S->name, nm, bar + 1, EN_NOTE_NAME[nt % 12], EN_NOTE_NAME[root], c->suf);
                    bad++;
                }
            }
            if (last >= 0 && (nt - last > 12 || last - nt > 12)) {
                printf("FAULT %s %s bar %d: a leap of %d\n", S->name, nm, bar + 1, nt - last);
                bad++;
            }
            last = nt;
        }
        if (rest)
            last = -1;
        at_ += len * (rep ? rep : 1);
    }
    if (kind == 2 ? bar != 4 : bar != 8) {
        printf("FAULT %s %s: %d bars\n", S->name, nm, bar);
        bad++;
    }
    if (kind == 2) {                             /* (the riff goes round: its harmony has to, too) */
        int i;
        for (i = 8; i < 16; i++)
            if (harm[i] != harm[i - 8])
                printf("FAULT %s %s: four bars against %s\n", S->name, nm, harm), bad++;
    }
    if (kind == 0 && (lo < 60 || hi > 83 || hi - lo > 20))
        printf("FAULT %s %s: range %d..%d\n", S->name, nm, lo, hi), bad++;
    if (kind == 2 && (lo < 40 || hi > 64))
        printf("FAULT %s %s: range %d..%d\n", S->name, nm, lo, hi), bad++;
    if (verbose)
        printf("  %-26s %-8s %s%d .. %s%d\n", S->name, nm, EN_NOTE_NAME[lo % 12], lo / 12 - 1, EN_NOTE_NAME[hi % 12], hi / 12 - 1);
    return bad;
}
static int row_check(const char *nm, const char *who, const char *f, int n, const char *ok)
{
    int bad = 0, i;
    if (!f || !f[0] || strlen(f) % (size_t)n || strlen(f) > (size_t)(8 * n))
        printf("FAULT %s: %s has %d steps\n", nm, who, f ? (int)strlen(f) : 0), bad++;
    for (i = 0; f && f[i]; i++)
        if (!strchr(ok, f[i]))
            printf("FAULT %s: '%c' in %s\n", nm, f[i], who), bad++;
    return bad;
}
int en_check_songs(int verbose)
{
    static const char *const TN[T_N] = {"theme", "middle", "line", "answers", "riff", "theme again"};
    static const uint8_t TH[T_N] = {H_A, H_B, H_A, H_A, H_R, H_A}, TK[T_N] = {0, 0, 1, 1, 2, 0};
    int i, j, k, n, bad = 0;
    for (i = 0; i < SONG_N; i++) {
        const song_t *S = &SONGS[i];
        const groove_t *G = &GROOVE[S->groove];
        int nch = 0, wrong = 0;
        while (nch < NCH && S->ch[nch].suf)
            nch++;
        for (k = 0; k < H_N; k++) {
            if (strlen(S->harm[k]) != 16 || S->harm[k][0] == '.')
                printf("FAULT %s harmony %d\n", S->name, k), wrong++;
            for (j = 0; S->harm[k][j]; j++)
                if (S->harm[k][j] != '.' && S->harm[k][j] - '0' >= nch)
                    printf("FAULT %s harmony %d: no chord\n", S->name, k), wrong++;
        }
        if (S->last >= nch)
            printf("FAULT %s: no last chord\n", S->name), wrong++;
        bad += wrong;
        if (wrong)
            continue;
        for (k = 0; k < T_N; k++)
            bad += line_check(i, TN[k], S->tune[k], S->harm[TH[k]], TK[k], verbose);
        for (k = 0; k < nch; k++) {
            const schord_t *c = &S->ch[k];
            const char *rp = c->root;
            int root = (rd_note(&rp) + 12) % 12, m;
            uint16_t sc = rot12(mode_mask(c->mode), root), have = shape_pcs(c);
            uint8_t a[8];
            for (m = 0; m < 2; m++) {
                int want = m ? 4 : 6, prev = 0;
                n = rd_shape(m ? c->pad : c->keys, a, 8, 0);
                if (n != want)
                    printf("FAULT %s %s%s: %d notes\n", S->name, EN_NOTE_NAME[root], c->suf, n), bad++;
                for (j = 0; j < n; j++) {
                    if (!(sc >> (a[j] % 12) & 1u))
                        printf("FAULT %s %s%s: note %d outside\n", S->name, EN_NOTE_NAME[root], c->suf, j), bad++;
                    if (a[j] <= prev)
                        printf("FAULT %s %s%s: note %d not higher\n", S->name, EN_NOTE_NAME[root], c->suf, j), bad++;
                    prev = a[j];
                }
            }
            if (!(have >> ((root + ((mode_mask(c->mode) >> 4 & 1u) ? 4 : 3)) % 12) & 1u))
                printf("FAULT %s %s%s: no third\n", S->name, EN_NOTE_NAME[root], c->suf), bad++;
        }
        n = 4 * S->beats;
        for (k = 0; k < 9; k++)
            bad += row_check(S->name, "a keyboard", G->keys[k / 3][k % 3], n, ".012345cCdrT");
        bad += row_check(S->name, "the bass", G->bass[0], n, ".135678FaA") + row_check(S->name, "the bass", G->bass[1], n, ".135678FaA");
        bad += row_check(S->name, "the guitar", G->chug, n, ".135678FaA");
        for (k = 0; k < 3; k++)
            bad += row_check(S->name, "the brass", G->brass[k], n, ".sSafF-<x");
        bad += row_check(S->name, "the kick", G->kick, n, ".Xxo") + row_check(S->name, "the brushes", G->brush, n, ".Bbw");
        bad += row_check(S->name, "the sticks", G->stick, n, ".SsRr") + row_check(S->name, "the ride", G->ride, n, ".DdP");
        bad += row_check(S->name, "the hat", G->hat, n, ".h") + row_check(S->name, "the bongos", G->bongo, n, ".HhLlSt");
        bad += row_check(S->name, "the shaker", G->small, n, ".qQ") + row_check(S->name, "the snaps", G->snap, n, ".n");
    }
    for (i = 0; i < PL_N; i++)                   /* a plan: four or eight bars, a riff only on its own harmony, one player at each end */
        for (k = 0; k < PARTS && PLANS[i].p[k].bars; k++) {
            const part_t *p = &PLANS[i].p[k];
            if ((p->bars != 4 && p->bars != 8) || (p->rf == 1 && p->harm != H_R) || (p->harm != H_R && p->who == NOB && p->sec != S_INTRO) || (p->bs == 3 && p->rf != 1) ||
                (p->who != NOB && p->harm != (p->tune == T_B ? H_B : H_A)))
                printf("FAULT plan %s, part %d\n", PLANS[i].name, k + 1), bad++;
        }
    return bad;
}
#endif

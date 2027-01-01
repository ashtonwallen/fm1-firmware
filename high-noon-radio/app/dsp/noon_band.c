/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * HIGH NOON RADIO: ashtonwallen, 2026 */
/* The arranger (included by noon.c): it takes a written theme and a plan (noon_tunes.c), fits the plan to the length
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
static int rd_shape(const char *s, uint8_t *out, int max, int tr)   /* "x a2 e3" -> notes, 0 for a string not played; how many */
{
    int n = 0;
    while (*s && n < max) {
        if (*s == 'x') {
            out[n++] = 0;
            s++;
        } else {
            out[n++] = (uint8_t)(rd_note(&s) + tr);
        }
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
    case 'd': return 0x6ADu;                     /* 0 2 3 5 7 9 10 */
    case 'h': return 0x9ADu;                     /* 0 2 3 5 7 8 11 */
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
#define MEL_N 52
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
    int root, bass, third;                       /* pitch classes */
    uint16_t pcs, scale;
    uint8_t g[6], lowest;
} chord_t;
static struct {
    const song_t *S;
    const plan_t *P;
    int tr, barn;                                /* how far up or down it is played; steps in a bar: 16, or 12 in a waltz */
    chord_t ch[NCH];
    uint8_t part_of[EN_MAXSC];                   /* each part's place in the plan */
    int8_t oct[W_N];                             /* each player's octave for this tune */
    int part, bar, gbar;                         /* which part, which bar of it, the bar of the tune */
    int bars_done, bars_all, last_chord, fill, up_done, told, picked, kind;
    uint8_t cast[3];
    uint8_t ch_v[4], st_v[4], pad_n[2];          /* what the choir and the strings hold */
} pc;
static mel_t m_tune, m_ans, m_line, m_riff;
static int tune_on, tune_who, two_on, ans_who, line_on, riff_on;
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
        o->root = (rd_note(&p) + pc.tr + 24) % 12;
        p = c->bass;
        o->bass = (rd_note(&p) + pc.tr + 24) % 12;
        o->scale = rot12(mode_mask(c->mode), o->root);
        o->third = (o->root + ((mode_mask(c->mode) >> 4 & 1u) ? 4 : 3)) % 12;
        rd_shape(c->gtr, o->g, 6, pc.tr);
        o->pcs = (uint16_t)(1u << o->root);
        o->lowest = 6;
        for (k = 5; k >= 0; k--)
            if (o->g[k]) {
                o->pcs |= (uint16_t)(1u << o->g[k] % 12);
                o->lowest = (uint8_t)k;
            }
        if (o->g[o->lowest] % 12 != o->bass && o->lowest < 3)   /* (an open fifth under the root: the bass string is the root's) */
            o->lowest++;
    }
}
static void chord_name(const chord_t *c, const char *suf, char *buf) { put_s(put_s(buf, EN_NOTE_NAME[c->root]), suf); }

static void octaves(void)                        /* where each player has this tune: the octave its two halves sit best in */
{
    static const uint8_t MID[W_N] = {0, 58, 83, 70, 72, 71, 69, 78, 67}, LO[W_N] = {0, 43, 71, 55, 58, 57, 55, 62, 52}, HI[W_N] = {0, 72, 96, 86, 88, 85, 83, 96, 82};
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
            int m = (lo + hi) / 2 + o - MID[w], c = (m < 0 ? -m : m) + 12 * ((lo + o < LO[w] ? LO[w] - lo - o : 0) + (hi + o > HI[w] ? hi + o - HI[w] : 0));
            if (c <= best)                       /* (between two as good, the higher) */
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

static float bar_ms(void) { return 60000.0f / (float)en_bpm * (pc.barn == 12 ? 3.0f : 4.0f); }
static int tempo_now(void)
{
    int t = ((int)pc.S->bpm * par[P_TEMPO] + 50) / 100;
    return t < 40 ? 40 : t > 180 ? 180 : t;
}
static void set_tempo(void)
{
    en_bpm = (uint8_t)tempo_now();
    beat_steps = 4;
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
    pc.barn = pc.kind == KD_WALTZ ? 12 : 16;
    pc.tr = tirand(5) - 2;                       /* a capo up to two frets, or tuned down as far */
    for (i = 0; i < 3; i++)
        pc.cast[i] = y->cast[i];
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
    pc.picked = 0;
    for (i = 0; i < 4; i++)
        pc.ch_v[i] = pc.st_v[i] = 0;
    pc.pad_n[0] = pc.pad_n[1] = 0;
    en_song = (uint8_t)song;
    en_kind = (uint8_t)pc.kind;
    en_key = (uint8_t)((pc.S->key + pc.tr + 12) % 12);
    en_minor = pc.S->minor;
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
static const beat_t *bt;
static int un_last, un_stop;                     /* bars left of the part; this bar stops after its first beat */
static const part_t *un_next;

static int32_t at(float step) { return (int32_t)(step * step_len); }
static void note_dbg(int step, int note, float vel, int role, int len)
{
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.gbar, step, note, vel, role, len);
#else
    (void)step, (void)note, (void)vel, (void)role, (void)len;
#endif
}
static void drum(float step, int c, int note, float v)
{
    ev_t *e = ev_new(E_DRUM, at(step));
    if (!e)
        return;
    e->a = (uint8_t)c;
    e->note[0] = (uint8_t)note;
    e->vel = v;
    note_dbg((int)step, c, v, R_DRUM, 1);
}
static float hit_v(char x) { return x == 'X' ? 0.90f : x == 'x' ? 0.58f : x == 'o' ? 0.30f : 0.0f; }
static int near(int pc_, int mid)                /* the pitch class nearest to mid */
{
    int n = mid - 6 + ((pc_ - (mid - 6)) % 12 + 12) % 12;
    return n;
}
static int who_is(int l) { return l == NOB ? W_NONE : pc.cast[l - 1]; }

static void part_plan(void)                      /* a part begins, or its next eight bars */
{
    const song_t *S = pc.S;
    int rnd = pc.bar >> 3, cap = par[P_PLAYERS], l;
    un = pc.P->p[pc.part_of[pc.part]];
    un_next = pc.part + 1 < en_nsc ? &pc.P->p[pc.part_of[pc.part + 1]] : 0;
    if ((un.fl & X_UP) && pc.up_done != pc.part) {
        pc.up_done = pc.part;
        pc.tr += 2;
        en_key = (uint8_t)((en_key + 2) % 12);
        chords_read();
        pc.last_chord = -1;
    }
    if (rnd & 1) {                               /* the second time round: somebody else has it, or it is in two parts */
        if (un.force == 4) {
            un.fl ^= X_TWO;
        } else if (un.sec == S_SOLO && un.tune == T_B) {   /* (a solo on the middle part goes on into the theme) */
            un.harm = H_A;
            un.tune = T_A;
        } else if (un.sec == S_SOLO && un.who == L3) {
            un.who = L1;
        } else if (un.who == L1 || un.who == L2) {
            un.who = un.who == L1 ? L2 : L1;
            un.fl ^= X_ANS;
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
        un.ch = un.ch > 2 ? 2 : un.ch;
        un.dr = un.dr > 2 ? 2 : un.dr;
        un.be = un.be > 1 ? 1 : un.be;
        un.fl &= (uint16_t)~X_CRASH;
    }
    if (cap < 3) {
        un.ch = 0;
        un.st = un.st > 2 ? 2 : un.st;
        un.fl &= (uint16_t)~X_SWELL;
    }
    if (cap < 2) {
        un.st = un.st > 1 ? 1 : 0;
        un.dr = un.dr > 1 ? 1 : un.dr;
        un.ny = un.ny > 2 ? 2 : un.ny;
        un.rf = un.rf == 2 ? 0 : un.rf;
    }
    if (cap < 1) {
        un.st = un.dr = un.be = 0;
        un.bs = un.bs > 1 ? 1 : un.bs;
        un.fl &= (uint16_t)~(X_ANS | X_TWO | X_FILL);
    }
    bt = &BEAT[S->bt];
    tune_who = un.fl & X_BELL ? W_NONE : who_is(un.who);
    tune_on = tune_who != W_NONE || (un.fl & X_BELL);
    two_on = (un.fl & X_TWO) != 0;
    /* whoever has the tune isn't also behind it */
    if (tune_who == W_CHOIR && un.ch) {
        two_on = un.ch == 3 || two_on;
        un.ch = un.ch > 2 ? 2 : un.ch;
    }
    if (tune_who == W_STRINGS && un.st > 2)
        un.st = 2, two_on = 1;
    if (tune_who == W_NYLON && un.ny == 1 && un.rf != 1)
        un.ny = 2;
    line_on = un.st == 3;
    riff_on = un.rf == 1 && un.harm == H_R;
    ans_who = W_NONE;
    if ((un.fl & X_ANS) && tune_who != W_NONE && un.harm == H_A) {
        for (l = L1; l <= L3 && ans_who == W_NONE; l++)
            if (who_is(l) != tune_who && who_is(l) != W_CHOIR && who_is(l) != W_STRINGS)
                ans_who = who_is(l);
        if (ans_who == W_NONE)
            ans_who = tune_who == W_NYLON ? W_GTR : W_NYLON;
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

static void drums_bar(int b8, const chord_t *c)
{
    int s, N = pc.barn, d = un.dr, kl, sl, wl, tl, pos, nr = near(c->bass, 45), nf = near((c->bass + 7) % 12, 46);
    const char *f = 0;
    float lvl = d == 1 ? 0.52f : d == 2 ? 0.80f : 1.0f;
    int sn_ = bt->brush || d == 1 ? 'B' : 'S';
    if (un_stop) {
        if (d >= 2) {
            drum(0, 'K', 0, 0.90f);
            drum(0, 'S', 0, 0.80f);
            drum(0, 'T', nr, 0.85f);
        }
        return;
    }
    if ((un.fl & X_SWELL) && un_last == 1) {     /* the cymbal and the timpani rolled up into the next part */
        ev_t *e = ev_new(E_DRUM, at((float)(N / 2)));
        float st_ = step_len > 7000.0f ? 0.34f : 0.5f, x;
        if (e) {
            e->a = 'W';
            e->vel = 0.50f;
            e->gate = at((float)(N / 2));
            note_dbg(N / 2, 'W', 0.5f, R_DRUM, N / 2);
        }
        if (par[P_PLAYERS] >= 3 && un.force >= 2)
            for (x = (float)(N / 2); x < (float)N - 0.1f; x += st_)
                drum(x, 'T', nr, 0.14f + 0.50f * (x - (float)(N / 2)) / (float)(N / 2));
    }
    if (d && (un.fl & X_FILL) && un_last == 1)
        f = N == 12 ? FILL3[(pc.fill + pc.part) % NFILL3] : FILL[(pc.fill + pc.part) % NFILL];
    else if (d >= 2 && b8 == 3)
        f = (N == 12 ? TURN3 : TURN)[(pc.fill + pc.gbar / 8) % NTURN];
    if (!d)
        return;
    kl = slen(bt->k), sl = slen(bt->s), wl = slen(bt->w), tl = slen(bt->t);
    for (s = 0; s < N; s++) {
        float v;
        char w;
        pos = b8 * N + s;
        if (f && f[s] != '-') {                  /* the fill takes over from its first stroke */
            for (; s < N; s++) {
                w = f[s];
                if (w == 'S' || w == 's')
                    drum((float)s, sn_, 0, (w == 's' ? 0.36f : 0.70f) * (0.5f + 0.5f * lvl));
                else if (w == '1' || w == '5')
                    drum((float)s, d == 1 ? sn_ : 'T', w == '1' ? nr : nf, (d == 1 ? 0.45f : 0.66f) * lvl);
            }
            return;
        }
        v = hit_v(bt->k[pos % kl]);
        if (v > 0.0f && d >= 2)
            drum((float)s, 'K', 0, v * lvl);
        v = hit_v(bt->s[pos % sl]);
        if (v > 0.0f)
            drum((float)s, sn_, 0, v * lvl);
        w = bt->w[pos % wl];
        if (w != '.' && (w != 'J' || un.force >= 1))
            drum((float)s, w, w == 'J' ? near(c->root, 41) : 0, (s % 8 == 0 ? 0.62f : 0.48f) * (d == 1 ? 0.80f : 1.0f) * ((w == 'h' || w == 'l') && pc.kind == KD_RIDE ? 0.62f : 1.0f));
        w = bt->t[pos % tl];
        if ((w == '1' || w == '5') && (d == 3 || (d == 2 && s == 0 && (b8 & 3) == 0)))
            drum((float)s, 'T', w == '1' ? nr : nf, (s == 0 ? 0.80f : 0.58f) * lvl);
    }
}

/* a figure's note over a chord: 1 the root, 5 the fifth under it (or over, if that is too low), 8 the octave, 3 the
 * third, a a step toward the next chord's root */
static int fig_note(char x, const chord_t *c, const chord_t *nx, int lo)
{
    int r = lo + ((c->bass - lo) % 12 + 12) % 12, n;
    switch (x) {
    case '5':
        n = r - 5;
        return n >= lo ? n : r + 7;
    case '8': return r + 12;
    case '3': return r + ((c->third - c->root) % 12 + 12) % 12;
    case 'a':
        n = lo + ((nx->bass - lo) % 12 + 12) % 12;
        if (n == r)
            return r - 5 >= lo ? r - 5 : r + 7;
        if (n > r) {                             /* from below, by the chord's own scale, unless that is where it stands */
            for (n--; !(c->scale >> n % 12 & 1u); n--)
                ;
            return n == r ? r + 7 : n;
        }
        for (n++; !(c->scale >> n % 12 & 1u); n++)
            ;
        return n == r ? r - 5 >= lo ? r - 5 : r + 7 : n;
    default: return r;
    }
}
static void figure(const char *f, int b8, const chord_t *c, const chord_t *nx, int lo, int type, int role, float v0, float gmax)
{
    int s, n = slen(f), N = pc.barn;
    for (s = 0; s < N; s++) {
        char x = f[(b8 * N + s) % n];
        int k, len = 1;
        ev_t *e;
        float v;
        if (x == '.' || (un_stop && s))
            continue;
        for (k = 1; f[(b8 * N + s + k) % n] == '.' && k < 32; k++)
            len++;
        if (un_stop)
            len = 4;
        if (!(e = ev_new(type, at((float)s))))
            return;
        v = v0 * (s == 0 ? 1.0f : s % 8 == 0 ? 0.94f : s % 4 == 0 ? 0.88f : 0.76f);
        e->note[0] = (uint8_t)fig_note(x, c, nx, lo);
        e->vel = v;
        e->gate = (int32_t)(fm_minf((float)len * 0.92f, gmax) * step_len);
        note_dbg(s, e->note[0], v, role, len);
    }
}

static void nylon_bar(int b8, const chord_t *c, int changed)
{
    const char *f;
    int n, s, k, full = un.ny == 3;
    ev_t *e;
    float lv = tune_who == W_NYLON ? 0.84f : 1.0f;
    if (!un.ny) {
        if (pc.picked && (e = ev_new(E_NSTOP, 0)) != 0)
            e->a = 1;                            /* the strings ring out */
        pc.picked = 0;
        return;
    }
    f = NFIG[pc.S->ny[un.ny - 1]];
    n = slen(f);
    if (changed && pc.picked && (e = ev_new(E_NSTOP, 0)) != 0)
        for (k = 0; k < 6; k++)
            e->note[k] = c->g[k];
    pc.picked = 1;
    for (s = 0; s < pc.barn; s++) {
        char x = f[(b8 * pc.barn + s) % n];
        float v = (s == 0 ? 0.78f : s % 8 == 0 ? 0.72f : s % 4 == 0 ? 0.66f : 0.56f) * (0.97f + 0.06f * frand()) * lv;
        int st_ = -1, i;
        if (un_stop) {                           /* one chord, and wait */
            if (s)
                break;
            x = un.ny == 1 ? 'x' : 'D';
        }
        if (x == '.')
            continue;
        if (x >= '0' && x <= '5')
            st_ = x - '0';
        else if (x == 'b' || x == 'v')
            st_ = c->lowest + (x == 'v');
        if (st_ >= 0) {
            for (i = 0; i < 6 && !c->g[st_]; i++)
                st_ = (st_ + 1) % 6;
            if (!(e = ev_new(E_PLUCK, at((float)s))))
                return;
            e->a = (uint8_t)st_;
            e->note[0] = c->g[st_];
            e->vel = v * (un.ny == 1 ? 0.92f : 1.0f);
            e->gate = x == 'v' || (x == 'b' && un.ny > 1) ? at(4.0f) : 0;
            note_dbg(s, c->g[st_], v, R_NYLON, 2);
        } else {                                 /* a stroke; R is four quick ones */
            int r, nr = x == 'R' ? 4 : 1;
            for (r = 0; r < nr; r++) {
                int up = x == 'u' || (x == 'R' && (r & 1));
                if (!(e = ev_new(E_STRUM, at((float)s) + (int32_t)((float)r * 0.056f * EN_SR))))
                    return;
                for (k = 0; k < 6; k++)
                    e->note[k] = c->g[k];
                e->a = (uint8_t)((up ? 1 : 0) | (up || x == 'c' ? 2 : 0));
                e->b = x == 'x' ? 130 : x == 'D' ? 45 : x == 'c' ? 28 : 34;
                e->vel = v * (x == 'D' ? 0.96f : x == 'R' ? 0.62f + 0.10f * (float)r : x == 'c' ? 0.66f : x == 'x' ? 0.80f : 0.70f) * (full ? 1.0f : 0.84f);
                e->gate = x == 'c' ? at(pc.barn == 12 ? 2.6f : 2.0f) : un_stop ? at(5.0f) : 0;
                note_dbg(s, c->g[c->lowest], e->vel, R_NYLON, 2);
            }
        }
    }
}

static void riff_bar(int b8)                     /* the theme's own figure, on the low guitar: four bars, going round */
{
    int i, lo = (b8 & 3) * pc.barn, hi = lo + pc.barn;
    for (i = 0; i < m_riff.k; i++) {
        const mn_t *n = &m_riff.n[i];
        int s = n->at - lo;
        ev_t *e;
        if (n->at < lo || n->at >= hi || !(e = ev_new(E_FIG, at((float)s))))
            continue;
        e->note[0] = (uint8_t)(n->note + pc.tr);
        e->vel = (s == 0 ? 0.90f : s % 8 == 0 ? 0.84f : 0.76f) * (un.force ? 1.0f : 0.94f);
        e->gate = (int32_t)((float)n->len * step_len * (n->len >= 8 ? 1.0f : 0.96f));
        note_dbg(s, e->note[0], e->vel, R_RIFF, n->len);
    }
}

/* three notes close together over the low one, moving as little as they can from the chord before */
static void voicing(const chord_t *c, uint8_t *was, int mid, int lowmid)
{
    uint8_t v[4], best[4] = {0, 0, 0, 0};
    int fifth = (c->root + 7) % 12, top = c->pcs >> ((c->root + 10) % 12) & 1u ? (c->root + 10) % 12 : c->root, b, k, bc = 99999;
    uint16_t set = (uint16_t)(1u << c->third | 1u << fifth | 1u << top);
    for (b = mid - 10; b <= mid + 4; b++) {
        int n = b, cost = 0, m;
        if (!(set >> b % 12 & 1u))
            continue;
        for (k = 1; k < 4; n++)
            if (set >> n % 12 & 1u)
                v[k++] = (uint8_t)n;
        m = v[1] + v[2] + v[3] - 3 * mid;
        cost = m < 0 ? -m : m;
        for (k = 1; k < 4; k++)
            if (was[k])
                cost += 2 * (v[k] > was[k] ? v[k] - was[k] : was[k] - v[k]);
        if (cost < bc)
            for (bc = cost, k = 1; k < 4; k++)
                best[k] = v[k];
    }
    best[0] = (uint8_t)near(c->bass, lowmid);
    for (k = 0; k < 4; k++)
        was[k] = best[k];
}
#define HOLD 0x7FFFFFF
static void pad(int strings, const chord_t *c, int b8, int lv, int changed)
{
    static const float VS[5] = {0.0f, 0.34f, 0.46f, 0.40f, 0.44f}, VC[4] = {0.0f, 0.36f, 0.56f, 0.50f};
    static const char *const SHOUT[2] = {"A.......a...a...", "A...a...A......."};   /* the choir's "ah" in a ride or a march */
    uint8_t *was = strings ? pc.st_v : pc.ch_v;
    int k, s, n0 = was[1] != 0, nv = (lv == (strings ? 1 : 3) || (strings && lv == 4)) ? 3 : 4, stab = !strings && lv == 2 && (pc.kind == KD_RIDE || pc.kind == KD_MARCH) && un.who != NOB + 0 && un.force >= 3;
    float v = strings ? VS[lv] : VC[lv];
    ev_t *e;
    if (!lv) {
        if (n0 && (e = ev_new(E_SECOFF, 0)) != 0) {
            e->a = (uint8_t)strings, e->b = 0, e->note[1] = 4;
            e->vel = 0.45f;
        }
        for (k = 0; k < 4; k++)
            was[k] = 0;
        pc.pad_n[strings] = 0;
        return;
    }
    if (changed || !n0 || nv != pc.pad_n[strings])
        voicing(c, was, strings ? (lv == 1 ? 60 : 68) : 63, strings ? 45 : 48);
    else if (!stab && !un_stop)
        return;
    if (nv < pc.pad_n[strings] && (e = ev_new(E_SECOFF, 0)) != 0) {   /* (the tune above is the top voice now) */
        e->a = (uint8_t)strings, e->b = 3, e->note[1] = 4;
        e->vel = 0.25f;
    }
    pc.pad_n[strings] = (uint8_t)nv;
    for (s = 0; s < pc.barn; s++) {
        const char *f = SHOUT[b8 & 1];
        int len = 1;
        if (stab && !un_stop ? f[s] == '.' : s > 0)
            continue;
        for (k = 1; stab && s + k < pc.barn && f[s + k] == '.'; k++)
            len++;
        for (k = 0; k < nv; k++) {
            if (!(e = ev_new(E_SEC, at((float)s))))
                return;
            e->a = (uint8_t)strings;
            e->b = (uint8_t)k;
            e->note[0] = was[k];
            e->note[1] = strings ? (un.force >= 3 ? 9 : 22) : stab ? 4 : 14;   /* how fast they begin, in hundredths */
            e->note[2] = strings && (un.fl & X_SHIVER) ? 1 : 0;
            e->vel = v * (k == 0 ? 1.05f : 0.95f) * (stab && f[s] == 'a' ? 0.82f : 1.0f);
            e->gate = un_stop ? at(4.0f) : stab ? at((float)len * 0.86f) : HOLD;
            note_dbg(s, was[k], e->vel, strings ? R_STRINGS : R_CHOIR, stab ? len : pc.barn);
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
static void line_bar(const mel_t *m, int b8, const chord_t *c, int who, int lane, int oct, float lv, int two, int role)
{
    int i, lo = b8 * pc.barn, hi = lo + pc.barn;
    for (i = 0; i < m->k; i++) {
        const mn_t *n = &m->n[i];
        int s = n->at - lo, leg, nt = n->note + pc.tr + oct;
        float v, g;
        ev_t *e;
        if (n->at < lo || n->at >= hi)
            continue;
        leg = i + 1 < m->k && m->n[i + 1].at == n->at + n->len && m->n[i + 1].note != n->note;
        v = (0.74f + (s == 0 ? 0.06f : 0.0f) + (n->len >= 8 ? 0.06f : n->len <= 2 ? -0.05f : 0.0f)) * lv;
        v *= b8 == 4 || b8 == 5 ? 1.05f : 1.0f;  /* (the phrase leans on its third quarter) */
        g = (float)n->len * step_len * (leg ? 1.0f : n->len >= 8 ? 0.93f : 0.84f);
        if (!(e = ev_new(E_LEAD, at((float)s))))
            return;
        e->a = (uint8_t)who;
        e->b = (uint8_t)lane;
        e->note[0] = (uint8_t)nt;
        e->vel = v;
        e->gate = (int32_t)g;
        if (n->orn && who != W_GTR && who != W_NYLON)
            e->pcs = (uint16_t)neighbour(nt, c);
        note_dbg(s, nt, v, role, n->len);
        if ((two || (!lane && (who == W_CHOIR || who == W_STRINGS))) && (e = ev_new(E_LEAD, at((float)s))) != 0) {
            e->a = (uint8_t)who;
            e->b = 1;                            /* (a section alone has the men, or the cellos, an octave below) */
            e->note[0] = (uint8_t)(two ? harmony(nt, c) : nt - 12);
            e->vel = v * 0.80f;
            e->gate = (int32_t)g;
            note_dbg(s, e->note[0], v, R_SECOND, n->len);
        }
    }
}
/* the same, sung or bowed behind the one who has it: the top voice, and one under it */
static void behind(const mel_t *m, int b8, const chord_t *c, int strings, int oct, float lv, int under)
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
            e->a = (uint8_t)strings;
            e->b = (uint8_t)(4 + k);
            e->note[0] = (uint8_t)(k ? under ? nt - 12 : harmony(nt, c) : nt);
            e->note[1] = 6;
            e->vel = lv * (k ? 0.74f : 1.0f);
            e->gate = (int32_t)((float)n->len * step_len * (n->len >= 8 ? 0.97f : 0.92f));
            note_dbg(s, e->note[0], e->vel, strings ? R_STRINGS : R_CHOIR, n->len);
        }
    }
}

static void bell(int step, int note, float v)
{
    ev_t *e = ev_new(E_BELL, at((float)step));
    if (!e)
        return;
    e->note[0] = (uint8_t)note;
    e->vel = v;
    note_dbg(step, note, v, R_BELL, 8);
}
static void bells_bar(int b8, const chord_t *c)
{
    static const uint8_t RING[4] = {0, 7, 12, 7};  /* over the root: a slow peal */
    int r = near(c->root, 64);
    if (un.fl & X_BELL) {                        /* the theme's long notes, struck */
        int i, lo = b8 * pc.barn;
        for (i = 0; i < m_tune.k; i++)
            if (m_tune.n[i].at >= lo && m_tune.n[i].at < lo + pc.barn && m_tune.n[i].len >= 4)
                bell(m_tune.n[i].at - lo, m_tune.n[i].note + pc.tr - (m_tune.n[i].note > 76 ? 12 : 0), m_tune.n[i].len >= 8 ? 0.70f : 0.52f);
        return;
    }
    if (un.be == 1 && (b8 & 3) == 0)
        bell(0, r, 0.62f);
    if (un.be == 2) {
        int iv = RING[b8 & 3], n = r + iv;
        if (iv == 7 && !(c->pcs >> (n % 12) & 1u))
            n = r + 12;
        bell(0, n > 77 ? n - 12 : n, 0.66f);
        if ((b8 & 3) == 3)
            bell(pc.barn / 2 + (pc.barn == 12 ? 2 : 0), r, 0.54f);
    }
}

/* the last chord: the guitar's, slowly across the strings, with the low string, a bell far off */
static void last_chord(void)
{
    const chord_t *c = &pc.ch[0];                /* (every theme's first chord is its home) */
    int k;
    ev_t *e;
    if ((e = ev_new(E_STRUM, 0)) != 0) {
        for (k = 0; k < 6; k++)
            e->note[k] = c->g[k];
        e->vel = 0.60f;
        e->b = 250;
        note_dbg(0, c->g[c->lowest], 0.6f, R_NYLON, 32);
    }
    if ((e = ev_new(E_FIG, at(0.0f))) != 0) {
        e->note[0] = (uint8_t)fig_note('1', c, c, 38);
        e->vel = 0.74f;
        e->gate = (int32_t)(5.0f * EN_SR);
        note_dbg(0, e->note[0], e->vel, R_RIFF, 32);
    }
    if (pc.kind == KD_TROT)
        drum(0, 'J', near(c->root, 41), 0.55f);
    else if (par[P_PLAYERS] > 0)
        bell(pc.barn / 2, near(c->root, 64), 0.40f);
    pad(0, c, 0, 0, 0);
    pad(1, c, 0, 0, 0);
}

static void compose(void)                        /* the next bar */
{
    const chord_t *c, *nx;
    int ci, changed, b8, len, hb, plen;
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
    if (len == 4 && pc.part > 0)
        hb += 4;
    plen = pc.barn == 12 ? 8 : 4;                /* the picture's phrase: four bars, or a waltz's eight */
    if (b8 % plen == 0)
        en_phrase++;
    ph_at = (float)(b8 % plen) / (float)plen;
    ph_step = 1.0f / (float)plen;
    if (un.sec == S_LAST && pc.part == en_nsc - 1 && un_last <= 2)   /* it slows down to its end */
        step_len = base_step * (un_last == 2 ? 1.05f : 1.14f);
    en_pos = (uint16_t)((uint32_t)(pc.bars_done + pc.bar) * 65535u / (uint32_t)pc.bars_all);
    ci = pc.S->harm[un.harm][hb] - '0';
    c = &pc.ch[ci];
    nx = b8 == 7 || un_last == 1 ? &pc.ch[un_next ? pc.S->harm[un_next->harm][un_next->bars == 4 ? 4 : 0] - '0' : 0] : &pc.ch[pc.S->harm[un.harm][(hb + 1) & 7] - '0'];
    changed = ci != pc.last_chord;
    pc.last_chord = ci;
    if (changed || b8 == 0) {
        ev_t *e = ev_new(E_CHORD, 0);
        if (e)
            e->pcs = c->pcs;
#ifdef EN_HOST
        if (en_dbg_chord) {
            char nm[16];
            chord_name(c, pc.S->ch[ci].suf, nm);
            en_dbg_chord(pc.gbar, 0, nm, c->root, c->pcs);
        }
#endif
    }
    if (pc.bar == 0 && (un.fl & X_CRASH))
        drum(0, 'C', 0, un.force == 4 ? 0.62f : 0.42f);
    else if (b8 == 4 && un.dr == 3)
        drum(0, 'C', 0, 0.36f);
    /* the tune first, so nothing can crowd it out of the schedule */
    if (tune_who != W_NONE)
        line_bar(&m_tune, hb, c, tune_who, 0, pc.oct[tune_who], un.force == 4 ? 1.06f : un.force == 0 ? 0.94f : 1.0f, two_on, R_LEAD);
    if (ans_who != W_NONE)
        line_bar(&m_ans, hb, c, ans_who, 1, pc.oct[ans_who], 0.66f, 0, R_SECOND);
    if (un.bs)
        figure(BFIG[pc.S->ba[un.bs - 1]], hb, c, nx, 28, E_BASS, R_BASS, un.force == 4 ? 0.92f : 0.80f, 16.0f);
    if (riff_on)
        riff_bar(hb);
    else if (un.rf == 2)
        figure(PFIG[pc.S->pf], hb, c, nx, 40, E_FIG, R_RIFF, un.force == 4 ? 0.66f : 0.54f, 1.5f);
    nylon_bar(hb, c, changed);
    pad(1, c, hb, un.st, changed);
    pad(0, c, hb, un.ch, changed);
    if (line_on)
        behind(&m_line, hb, c, 1, tune_who == W_WHISTLE || tune_who == W_VOICE ? 0 : 12, 0.56f, 1);
    else if (un.st == 4)
        behind(&m_tune, hb, c, 1, tune_who == W_WHISTLE ? 0 : 12, 0.62f, 1);
    if (un.ch == 3)
        behind(&m_tune, hb, c, 0, pc.oct[W_CHOIR], 0.74f, 0);
    bells_bar(hb, c);
    drums_bar(hb, c);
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
/* kind: 0 a tune, 1 the line under it or the answers, 2 the low guitar's figure */
static int line_check(int si, const char *nm, const char *s, const char *harm, int kind, int verbose)
{
    const song_t *S = &SONGS[si];
    int bad = 0, bar = 0, at_ = 0, last = -1, lo = 127, hi = 0, N = S->kind == KD_WALTZ ? 12 : 16;
    while (1) {
        int nt = -1, len = 0, rest = 0, hold = 0, rep = 0, ci = harm[bar & 7] - '0', root;
        const schord_t *c = &S->ch[ci];
        const char *rp = c->root;
        uint16_t sc;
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
        if (hold && last >= 0) {                 /* (a note held into another chord has to fit there too) */
            int iv = ((last - root) % 12 + 12) % 12;
            if (!(sc >> (last % 12) & 1u) || (iv == 5 && (c->mode == 'i' || c->mode == 'm')))
                printf("FAULT %s %s bar %d: %s held into %s\n", S->name, nm, bar + 1, EN_NOTE_NAME[last % 12], c->suf), bad++;
        }
        if (nt >= 0) {
            const char *nq = *s == '|' ? s + 1 : s;  /* (a leaning note, a beat long, that goes on by a step is fine) */
            int iv = ((nt - root) % 12 + 12) % 12, after = *nq >= 'a' && *nq <= 'g' ? rd_note(&nq) - nt : 99, leans = after >= -2 && after <= 2 && after;
            int strong = at_ % (N == 12 ? 12 : 8) == 0 && len >= 4 && !leans, long_ = len >= 8;
            lo = nt < lo ? nt : lo;
            hi = nt > hi ? nt : hi;
            if (!(sc >> (nt % 12) & 1u)) {
                printf("FAULT %s %s bar %d: %s%d outside the scale of %s%s\n", S->name, nm, bar + 1, EN_NOTE_NAME[nt % 12], nt / 12 - 1,
                       EN_NOTE_NAME[root], c->suf);
                bad++;
            }
            if (iv == 5 && (c->mode == 'i' || c->mode == 'm' || c->mode == 'p') && (strong || long_)) {
                printf("FAULT %s %s bar %d: the fourth held over %s%s\n", S->name, nm, bar + 1, EN_NOTE_NAME[root], c->suf);
                bad++;
            }
            if ((iv == 8 || iv == 1) && (strong || long_)) {
                printf("FAULT %s %s bar %d: a flat %s held over %s%s\n", S->name, nm, bar + 1, iv == 8 ? "sixth" : "second", EN_NOTE_NAME[root], c->suf);
                bad++;
            }
            if (kind == 2 && at_ == 0 && iv != 0) {   /* the figure's bars begin on the chord's root */
                printf("FAULT %s %s bar %d: begins on %s over %s%s\n", S->name, nm, bar + 1, EN_NOTE_NAME[nt % 12], EN_NOTE_NAME[root], c->suf);
                bad++;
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
    if (kind == 2) {                             /* (the figure goes round: its harmony has to, too) */
        int i;
        for (i = 4; i < 8; i++)
            if (harm[i] != harm[i - 4])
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
int en_check_songs(int verbose)
{
    static const char *const TN[T_N] = {"theme", "bridge", "line", "answers", "figure", "theme again"};
    static const uint8_t TH[T_N] = {H_A, H_B, H_A, H_A, H_R, H_A}, TK[T_N] = {0, 0, 1, 1, 2, 0};
    int i, j, k, n, bad = 0;
    for (i = 0; i < SONG_N; i++) {
        const song_t *S = &SONGS[i];
        for (k = 0; k < T_N; k++)
            bad += line_check(i, TN[k], S->tune[k], S->harm[TH[k]], TK[k], verbose);
        for (k = 0; k < NCH && S->ch[k].suf; k++) {
            const schord_t *c = &S->ch[k];
            const char *rp = c->root;
            int root = (rd_note(&rp) + 12) % 12, prev = 0;
            uint16_t sc = rot12(mode_mask(c->mode), root), have = 0;
            uint8_t a[6];
            n = rd_shape(c->gtr, a, 6, 0);
            if (n != 6)
                printf("FAULT %s %s%s: %d strings\n", S->name, EN_NOTE_NAME[root], c->suf, n), bad++;
            for (j = 0; j < n; j++) {
                if (!a[j])
                    continue;
                have |= (uint16_t)(1u << a[j] % 12);
                if (!(sc >> (a[j] % 12) & 1u))
                    printf("FAULT %s %s%s: string %d outside\n", S->name, EN_NOTE_NAME[root], c->suf, j), bad++;
                if (a[j] <= prev)
                    printf("FAULT %s %s%s: string %d not higher\n", S->name, EN_NOTE_NAME[root], c->suf, j), bad++;
                prev = a[j];
            }
            if (!(have >> root & 1u) || !(have >> ((root + ((mode_mask(c->mode) >> 4 & 1u) ? 4 : 3)) % 12) & 1u))
                printf("FAULT %s %s%s: no root or third in the guitar\n", S->name, EN_NOTE_NAME[root], c->suf), bad++;
        }
        for (k = 0; k < H_N; k++) {
            if (strlen(S->harm[k]) != 8)
                printf("FAULT %s harmony %d\n", S->name, k), bad++;
            for (j = 0; j < 8; j++)
                if (S->harm[k][j] - '0' >= NCH || !S->ch[S->harm[k][j] - '0'].suf)
                    printf("FAULT %s harmony %d: no chord\n", S->name, k), bad++;
        }
        n = S->kind == KD_WALTZ ? 12 : 16;
        if (strlen(NFIG[S->ny[0]]) % n || strlen(NFIG[S->ny[1]]) % n || strlen(NFIG[S->ny[2]]) % n || strlen(BFIG[S->ba[0]]) % n ||
            strlen(BFIG[S->ba[1]]) % n || strlen(BEAT[S->bt].k) % n || strlen(BEAT[S->bt].s) % n || strlen(BEAT[S->bt].w) % n || strlen(BEAT[S->bt].t) % n ||
            (n == 16 && strlen(PFIG[S->pf]) % n))
            printf("FAULT %s: a figure of the other metre\n", S->name), bad++;
    }
    for (i = 0; i < PL_N; i++)                   /* a plan: four or eight bars, one player at each end, a figure only on its own harmony */
        for (k = 0; k < PARTS && PLANS[i].p[k].bars; k++) {
            const part_t *p = &PLANS[i].p[k];
            if ((p->bars != 4 && p->bars != 8) || (p->rf == 1 && p->harm != H_R) || (p->harm != H_R && p->who == NOB && !(p->fl & X_BELL) && p->sec != S_INTRO) ||
                (p->who != NOB && p->harm != (p->tune == T_B ? H_B : H_A)))
                printf("FAULT plan %s, part %d\n", PLANS[i].name, k + 1), bad++;
        }
    return bad;
}
#endif

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW FUZZ: ashtonwallen, 2026 */
/* The arranger (included by fuzz.c): it takes a written song and a plan (fuzz_songs.c), fits the plan to the length
 * asked for, and writes the players' parts a bar at a time into the schedule. Its reading of the written lines and
 * its checks began as LONG STRAIGHT ROAD's. */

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
static int rd_shape(const char *s, uint8_t *out, int max, int tr)   /* "e2 b2 e3" -> notes; how many */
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
    case 'd': return 0x6ADu;                     /* 0 2 3 5 7 9 10 */
    case 'n': return 0xAADu;                     /* 0 2 3 5 7 9 11 */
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
#define MEL_N 68
typedef struct {
    uint8_t at, len, note;
} mn_t;
typedef struct {
    mn_t n[MEL_N];
    int k, len;
} mel_t;
static void mel_read(mel_t *m, const char *s, int tr)
{
    int at = 0;
    m->k = 0;
    while (*s) {
        int nt = -1, hold = 0, len = 0, times_ = 0;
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
                m->n[m->k++].note = (uint8_t)(nt + tr);
            }
            at += len;
        }
    }
    m->len = at;
}

/* ---------------------------------------------------------------- song --- */
typedef struct {
    int root, bass;                              /* pitch classes */
    uint16_t pcs, scale;
    uint8_t g[6];
} chord_t;
static struct {
    const song_t *S;
    const plan_t *P;
    int tr, barn;                                /* the capo; steps in a bar: 16, or 12 in 6/8 */
    chord_t ch[NCH];
    uint8_t part_of[EN_MAXSC];                   /* each part's place in the plan */
    int part, bar, gbar;                         /* which part, which bar of it, the bar of the song */
    int bars_done, bars_all, last_chord, fill, wall_was, clean_was;
} pc;
static mel_t m_tune, m_bass;
static int tune_on, tune_who, harm_on, low_on;
static int last_song = -1, last_plan = -1, force_song = -1, force_plan = -1;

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
        rd_shape(c->gtr, o->g, 6, pc.tr);
        o->pcs = (uint16_t)(1u << o->root);
        for (k = 0; k < 6; k++)
            o->pcs |= (uint16_t)(1u << o->g[k] % 12);
    }
}
void en_chord_name(int song, int chord, int tr, char *buf)
{
    const song_t *S = &SONGS[(unsigned)song < (unsigned)SONG_N ? song : 0];
    const schord_t *c = &S->ch[(unsigned)chord < NCH && S->ch[chord].suf ? chord : 0];
    const char *p = c->root;
    int r = (rd_note(&p) + tr + 24) % 12, b;
    char *q_ = put_s(buf, EN_NOTE_NAME[r]);
    q_ = put_s(q_, c->suf);
    p = c->bass;
    b = (rd_note(&p) + tr + 24) % 12;
    if (b != r)
        put_s(put_s(q_, "/"), EN_NOTE_NAME[b]);
}

/* the plan fitted to about the length asked for: parts marked X_OPT come in while there is room, then the outro grows,
 * then everything else may go round twice; a short song loses its break and its second outro first */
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
    for (pass = 0; pass < 2 && sum > want + 6; pass++)
        for (i = n - 2; i > 1 && sum > want + 6; i--)
            if (len[i] && (pass ? p[i].sec == S_OUTRO && (p[i].fl & X_MORE) && len[i - 1] && p[i - 1].sec == S_OUTRO : p[i].sec == S_BREAK)) {
                sum -= len[i];
                len[i] = 0;
            }
    for (i = 0; i < n; i++)
        if (!len[i] && (p[i].fl & X_OPT) && sum + p[i].bars <= want + 4) {
            len[i] = p[i].bars;
            sum += p[i].bars;
        }
    for (pass = 0; pass < 6; pass++) {           /* 8 more bars at a time */
        int grew = 0;
        for (i = 1; i < n; i++) {
            int top = p[i].fl & X_MORE ? 16 + 8 * (pass >> 1) : pass < 1 || p[i].sec == S_INTRO ? 0 : pass < 4 ? 16 : 24;
            if (len[i] && len[i] + 8 <= top && sum + 8 <= want + 4) {
                len[i] = (uint8_t)(len[i] + 8);
                sum += 8;
                grew = 1;
            }
        }
        if (!grew && pass > 3)
            break;
    }
    for (i = left = 0; i < n && left < EN_MAXSC; i++)
        if (len[i]) {
            pc.part_of[left] = (uint8_t)i;
            en_sckind[left] = p[i].sec;
            en_scwall[left] = p[i].wall;
            en_sclen[left++] = len[i];
        }
    en_nsc = (uint8_t)left;
    pc.bars_all = sum;
}

static float bar_ms(void) { return 60000.0f / (float)en_bpm * (pc.barn == 12 ? 2.0f : 4.0f); }
static void set_tempo(void)
{
    en_bpm = (uint8_t)par[P_TEMPO];
    beat_steps = pc.barn == 12 ? 6 : 4;
    step_len = EN_SR * 60.0f / ((float)en_bpm * (float)beat_steps);
    times();
}
static void new_song(void)
{
    const style_t *y = sty(style_i);
    int ns = 0, np = 0, i, plan, song;
    en_track_no = en_track_no + 1u;
    trng = en_track_rand(en_seed_base, en_track_no);
    while (ns < 5 && y->song[ns] != XX)
        ns++;
    while (np < 4 && y->plan[np] != XX)
        np++;
    i = tirand(ns);
    if (ns > 1 && y->song[i] == last_song)       /* never the same song twice running */
        i = (i + 1 + tirand(ns - 1)) % ns;
    song = y->song[i];
    i = tirand(np);
    if (np > 1 && y->plan[i] == last_plan)
        i = (i + 1 + tirand(np - 1)) % np;
    plan = y->plan[i];
    if (force_song >= 0)
        song = force_song;
    if (force_plan >= 0)
        plan = force_plan;
    last_song = song;
    last_plan = plan;
    pc.S = &SONGS[song];
    pc.P = &PLANS[plan];
    pc.barn = pc.S->six ? 12 : 16;
    pc.tr = tirand(5) - 2;                       /* a capo up to two frets, or tuned down as far */
    chords_read();
    kit_i = y->kit;
    vowel_i = y->vowel;
    trimg = fm_db2lin((float)y->trim * 0.1f);
    dirty = 1;
    set_tempo();
    fit((int)((float)LEN_MIN[par[P_LENGTH]] * 60000.0f * (0.96f + 0.02f * (float)tirand(5)) / bar_ms()));
    pc.part = pc.bar = pc.gbar = pc.bars_done = 0;
    pc.last_chord = -1;
    pc.fill = tirand(NFILL);
    pc.wall_was = pc.clean_was = 0;
    en_song = (uint8_t)song;
    en_key = (uint8_t)((pc.S->key + pc.tr + 12) % 12);
    en_minor = pc.S->minor;
    en_chord = 0;
    en_chord_tr = (uint8_t)(pc.tr + 12);
    en_phase = PH_BODY;
    en_section = S_INTRO;
    en_sc = 0;
    en_pos = 0;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_track_len_ms = (uint32_t)((float)pc.bars_all * bar_ms()) + 7000u;
    beat_x = 0.0f;
    sw_ph = 0.0f;
    w_levt = w_lev = 0.0f;
    fbk.t = 0.0f;
    jump = 0;
    en_tracks_played++;
}

/* --------------------------------------------------------------- a bar --- */
static part_t un;                                /* the part playing, as Melody leaves it */
static const beat_t *bt;
static int un_last, un_next_wall;                /* the part's last bars; the wall after it */

static int32_t at(int step) { return (int32_t)((float)step * step_len); }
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
    ev_t *e = ev_new(E_DRUM, at(step) + (c == 'S' ? (int32_t)(0.008f * EN_SR) : 0));   /* (the snare sits a hair back) */
    if (!e)
        return;
    e->a = (uint8_t)c;
    e->vel = v;
    note_dbg(step, c, v, R_DRUM, 1);
}
static float hit_v(char x) { return x == 'X' ? 0.92f : x == 'x' ? 0.66f : x == 'o' ? 0.30f : 0.0f; }

static void feed(int on)                         /* the amp's own note: the key's root or fifth, up where it sings */
{
    ev_t *e = ev_new(E_FEED, 0);
    int n;
    if (!e)
        return;
    e->vel = on ? 0.55f : 0.0f;
    for (n = 76; on && n < 88; n++)
        if ((n + 24 - en_key) % 12 == 7)
            e->note[0] = (uint8_t)n;
}

static void part_plan(void)                      /* a part begins, or its next eight bars */
{
    const song_t *S = pc.S;
    int t = par[P_MELODY], tl = t == 0 ? 0 : t < 35 ? 1 : t < 78 ? 2 : 3, rnd = pc.bar >> 3, tune, hm;
    un = pc.P->p[pc.part_of[pc.part]];
    hm = un.harm;
    un_next_wall = pc.part + 1 < en_nsc ? en_scwall[pc.part + 1] : 0;
    bt = &BEAT[un.sec == S_CHORUS || un.sec == S_OUTRO || un.wall == 3 ? S->bc : S->bv];
    if (un.bs == BL_)
        mel_read(&m_bass, S->bass[hm == H_BREAK ? 0 : hm], pc.tr);
    /* whose tune, and how: Melody low leaves the verses empty, high fills the breaks and the plain outros */
    tune = un.tune;
    if (tl == 3 && un.who == NO && un.sec == S_OUTRO && !(un.fl & X_FEED))
        un.who = SL, tune = T_OUT;
    if (rnd) {                                   /* the second time round: in harmony, or the outro's other tune */
        if (un.sec == S_OUTRO && un.who == SL)
            tune = (rnd & 1) ? (tune == T_OUT ? T_OUT2 : T_OUT) : tune;
        if (rnd & 1)
            un.fl ^= X_HARM;
        if (un.sec == S_HOOK || (un.sec == S_VERSE && un.who == VO && tl < 3))
            un.who = (rnd & 1) ? NO : un.who;
    }
    if (tl == 0 || (tl == 1 && !(un.sec == S_CHORUS || un.sec == S_HOOK || (un.sec == S_OUTRO && !(pc.part & 1)))))
        un.who = NO;
    tune_who = un.who;
    tune_on = un.who != NO;
    harm_on = (un.fl & X_HARM) != 0;
    low_on = (un.fl & X_LOW) != 0;
    if (tune_on)
        mel_read(&m_tune, S->tune[tune], pc.tr);
    w_levt = un.wall == 3 ? 1.0f : un.wall == 2 ? 0.50f : un.wall == 1 ? 0.20f : w_levt;
    if (pc.bar == 0)
        feed(un.fl & X_FEED);
}

static void drums_bar(int b8)
{
    int s, N = pc.barn, kl, sl, hl, tl_, pos, soft = kit_i == KT_SOFT, d = un.dr;
    const char *f = 0;
    int lead_in = (un.fl & X_FILL) && un_last == 1;
    if (lead_in)
        f = N == 12 ? FILL6[(pc.fill + pc.part) % 3] : FILL[(pc.fill + pc.part) % NFILL];
    if (d == D0_ && !f)
        return;
    kl = slen(bt->k), sl = slen(bt->s), hl = slen(bt->h ? bt->h : "."), tl_ = bt->t ? slen(bt->t) : 1;
    for (s = 0; s < N; s++) {
        float v;
        char c;
        pos = b8 * N + s;
        if (f && f[s] != '-') {                  /* the fill takes over from its first stroke */
            for (; s < N; s++)
                if (f[s] != '.' && f[s] != '-') {
                    c = f[s];
                    drum(s, c == 's' ? 'S' : c, (c == 's' ? 0.40f : 0.72f) * (d == DC || un_next_wall == 3 ? 1.0f : 0.80f));
                }
            return;
        }
        if (d == D0_)
            continue;
        if (d == DL) {                           /* light: the kick on the one, the cymbal's quarters */
            if (s == 0)
                drum(s, 'K', 0.66f);
            if (s % (beat_steps == 6 ? 6 : 4) == 0 && !bt->t)
                drum(s, soft ? 't' : 'h', s ? 0.42f : 0.52f);
            if (bt->t && (c = bt->t[pos % tl_]) != '.')
                drum(s, c, s % 4 ? 0.40f : 0.54f);
            continue;
        }
        v = hit_v(bt->k[pos % kl]);
        if (v > 0.0f)
            drum(s, 'K', v);
        v = hit_v(bt->s[pos % sl]);
        if (v > 0.0f)
            drum(s, 'S', v * (d == DC ? 1.0f : 0.90f));
        if (bt->t && (c = bt->t[pos % tl_]) != '.')
            drum(s, c, (s % 4 ? 0.52f : 0.70f) * (d == DC ? 1.0f : 0.90f));
        if (bt->h && (c = bt->h[pos % hl]) != '.') {
            if (d == DC) {                       /* the cymbal ridden hard, so it washes */
                if (c == 'X')
                    drum(s, 'r', s ? 0.74f : 0.90f);
                else if (N == 12)
                    drum(s, 'r', 0.40f);
            } else {
                int open = b8 % 4 == 3 && s == N - 2 && un.wall >= 1;
                drum(s, soft && s & 2 ? 't' : open ? 'o' : 'h', c == 'X' ? 0.60f : 0.38f);
            }
        }
    }
}

static void bass_bar(int b8, const chord_t *c, int changed)
{
    int i, lo, hi;
    ev_t *e;
    if (un.bs == B0)
        return;
    if (un.bs == BR) {                           /* the root, long */
        int nt = 28 + (c->bass - 4 + 12) % 12;
        if (!changed && (b8 & 1))
            return;
        if ((e = ev_new(E_BASS, 0)) != 0) {
            e->note[0] = (uint8_t)nt;
            e->vel = 0.74f;
            e->gate = (int32_t)(step_len * (float)pc.barn * 1.9f);
            note_dbg(0, nt, e->vel, R_BASS, pc.barn * 2);
        }
        return;
    }
    lo = (b8 * pc.barn) % (m_bass.len ? m_bass.len : 1);
    hi = lo + pc.barn;
    for (i = 0; i < m_bass.k; i++) {
        const mn_t *n = &m_bass.n[i];
        int s = n->at - lo;
        if (n->at < lo || n->at >= hi)
            continue;
        if (!(e = ev_new(E_BASS, at(s))))
            return;
        e->note[0] = n->note;
        e->vel = (s == 0 ? 0.88f : s % (pc.barn / 2) == 0 ? 0.80f : 0.70f) * (un.wall == 3 ? 1.0f : 0.90f);
        e->gate = (int32_t)((float)n->len * step_len * 0.94f);
        note_dbg(s, n->note, e->vel, R_BASS, n->len);
    }
}

static void clean_bar(int b8, const chord_t *c, int changed)
{
    const char *f;
    int n, s, k;
    ev_t *e;
    if (!un.cl) {
        if (pc.clean_was && (e = ev_new(E_SILENCE, 0)) != 0)
            e->a = 1;                            /* the strings ring out */
        pc.clean_was = 0;
        return;
    }
    pc.clean_was = 1;
    f = ARP[un.cl == 2 ? pc.S->ab : pc.S->aa];
    n = slen(f);
    if (changed && (e = ev_new(E_SILENCE, 0)) != 0)
        for (k = 0; k < 6; k++)
            e->note[k] = c->g[k];
    for (s = 0; s < pc.barn; s++) {
        char x = f[(b8 * pc.barn + s) % n];
        float v = (s == 0 ? 0.72f : s % (pc.barn / 2) == 0 ? 0.66f : s % 4 == 0 ? 0.60f : 0.53f) * (0.97f + 0.06f * frand());
        int from, to;
        if (x == '.')
            continue;
        if (un.who == GT && tune_on)             /* under the guitar's own tune */
            v *= 0.82f;
        from = x == 'x' ? 0 : x == 'A' ? 4 : x == 'B' ? 2 : x - '0';
        to = x == 'x' ? 5 : x == 'A' || x == 'B' ? from + 1 : from;
        if (to > from)
            v *= x == 'x' ? 0.62f : 0.80f;
        for (k = from; k <= to; k++) {
            if (!(e = ev_new(E_CLEAN, at(s) + (x == 'x' ? (k - from) * 560 : 0))))
                return;
            e->a = (uint8_t)k;
            e->note[0] = c->g[k];
            e->vel = v;
            note_dbg(s, c->g[k], v, R_CLEAN, 2);
        }
    }
}

static void strum(const chord_t *c, int s, float vel, int fl)
{
    ev_t *e = ev_new(E_STRUM, at(s));
    int k;
    if (!e)
        return;
    for (k = 0; k < 6; k++)
        e->note[k] = c->g[k];
    e->vel = vel;
    e->a = (uint8_t)fl;
    note_dbg(s, c->g[fl & 2 ? 2 : 0], vel, R_WALL, fl);
}
static void wall_bar(int b8, const chord_t *c, int changed)
{
    const char *f;
    int s, n, N = pc.barn;
    ev_t *e;
    if (un.wall == 0) {
        if (pc.wall_was && (e = ev_new(E_WSTOP, 0)) != 0)
            e->vel = pc.wall_was >= 2 ? 0.22f : 0.5f;
        pc.wall_was = 0;
        if (un_last == 1 && un_next_wall == 3) { /* one soft chord, whose swell grows into the next part */
            w_levt = 0.40f;
            strum(c, N - beat_steps, 0.62f, 0);
        }
        return;
    }
    pc.wall_was = un.wall;
    if (un.wall == 1) {                          /* far off: a chord, and its swell */
        if (changed || !(b8 & 1))
            strum(c, 0, 0.62f, 0);
        if (un_last == 1 && un_next_wall == 3)
            strum(c, N - beat_steps, 0.80f, 0);
        return;
    }
    f = STRUM[un.wall == 3 ? pc.S->wf : pc.S->wm];
    n = slen(f);
    for (s = 0; s < N; s++) {
        char x = f[(b8 * N + s) % n];
        float v;
        if (x == '.')
            continue;
        v = x == 'D' ? (s == 0 ? 0.96f : 0.86f) : x == 'd' ? 0.66f : 0.54f;
        strum(c, s, v, x == 'u' || x == 'U' ? 3 : 0);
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
static void tune_bar(int b8, const chord_t *c)
{
    int i, lo = b8 * pc.barn, hi = lo + pc.barn, type = tune_who == GT ? E_TUNE : tune_who == VO ? E_VOX : E_SLIDE;
    for (i = 0; i < m_tune.k; i++) {
        const mn_t *n = &m_tune.n[i];
        int s = n->at - lo, leg;
        float v, g;
        ev_t *e;
        if (n->at < lo || n->at >= hi)
            continue;
        leg = i + 1 < m_tune.k && m_tune.n[i + 1].at == n->at + n->len;
        v = 0.76f + (s == 0 ? 0.06f : 0.0f) + (n->len >= 8 ? 0.06f : 0.0f);
        g = (float)n->len * step_len * (leg ? 1.0f : 0.90f);
        if (!(e = ev_new(type, at(s))))
            return;
        e->note[0] = (uint8_t)(n->note - (low_on ? 12 : 0));
        e->vel = type == E_TUNE && un.wall == 3 ? v * 1.2f : v;
        e->gate = (int32_t)g;
        note_dbg(s, e->note[0], v, R_LEAD, n->len);
        if (harm_on && type != E_TUNE && (e = ev_new(type, at(s))) != 0) {
            e->a = 1;
            e->note[0] = (uint8_t)harmony(n->note - (low_on ? 12 : 0), c);
            e->vel = v * 0.9f;
            e->gate = (int32_t)g;
            note_dbg(s, e->note[0], v, R_HARM, n->len);
        }
    }
}

/* the last chord: everyone on the one, and it rings */
static void last_chord(void)
{
    const chord_t *c = &pc.ch[0];
    int k, w = en_nsc ? en_scwall[en_nsc - 1] : 0, dr = en_nsc ? pc.P->p[pc.part_of[en_nsc - 1]].dr : 0;
    ev_t *e;
    if (w >= 1) {
        w_levt = w >= 2 ? 0.60f : 0.25f;
        strum(c, 0, 0.90f, 0);
        if ((e = ev_new(E_WSTOP, (int32_t)(4.2f * EN_SR))) != 0)
            e->vel = 1.4f;
    }
    for (k = 0; k < 6; k++)
        if ((e = ev_new(E_CLEAN, k * (w >= 2 ? 700 : 1700))) != 0) {
            e->a = (uint8_t)k;
            e->note[0] = c->g[k];
            e->vel = 0.52f + 0.02f * (float)k;
            note_dbg(0, c->g[k], e->vel, R_CLEAN, 2);
        }
    if ((e = ev_new(E_BASS, 0)) != 0) {
        e->note[0] = (uint8_t)(28 + (c->bass - 4 + 12) % 12);
        e->vel = 0.78f;
        e->gate = (int32_t)(4.0f * EN_SR);
        note_dbg(0, e->note[0], e->vel, R_BASS, 32);
    }
    if (dr != D0_) {
        drum(0, 'K', 0.84f);
        drum(0, 'c', 0.30f);
    }
    feed(0);
}

static void compose(void)                        /* the next bar */
{
    const chord_t *c;
    int ci, changed, b8, len, hb;
    if (par[P_TEMPO] != en_bpm) {                /* Tempo turned: from this bar */
        set_tempo();
        en_track_len_ms = en_track_ms + (uint32_t)((float)(pc.bars_all - pc.bars_done - pc.bar) * bar_ms()) + 7000u;
    }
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
    sw_ph = 0.0f;
    if (pc.part >= en_nsc) {                     /* the end */
        en_phase = PH_END;
        en_section = S_END;
        en_sc = (uint8_t)(en_nsc ? en_nsc - 1 : 0);
        en_pos = 65535u;
#ifdef EN_HOST
        if (en_dbg_mark)
            en_dbg_mark(pc.gbar, pc.part, S_END, 0, "end");
#endif
        last_chord();
        ring_left = (int)(EN_SR * 7.5f);
        return;
    }
    len = en_sclen[pc.part];
    if ((pc.bar & 7) == 0) {
        part_plan();
        en_sc = (uint8_t)pc.part;
        en_section = un.sec;
#ifdef EN_HOST
        if (en_dbg_mark)
            en_dbg_mark(pc.gbar, pc.part, en_section, pc.bar >> 3, pc.P->name);
#endif
    }
    un_last = len - pc.bar;                      /* 1: this is the part's last bar */
    /* four-bar starts take the second half of the harmony, which leads home; but two in a row are its halves in turn */
    b8 = pc.bar & 7;
    hb = b8;
    if (len == 4 && !(pc.part == 0 && en_nsc > 1 && en_sckind[1] == S_INTRO))
        hb += 4;
    en_pos = (uint16_t)((uint32_t)(pc.bars_done + pc.bar) * 65535u / (uint32_t)pc.bars_all);
    ci = pc.S->harm[un.harm][hb] - '0';
    c = &pc.ch[ci];
    changed = ci != pc.last_chord;
    pc.last_chord = ci;
    if (changed || b8 == 0) {
        ev_t *e = ev_new(E_CHORD, 0);
        if (e) {
            e->pcs = c->pcs;
            e->a = (uint8_t)ci;
        }
#ifdef EN_HOST
        if (en_dbg_chord) {
            char nm[16];
            en_chord_name(en_song, ci, pc.tr, nm);
            en_dbg_chord(pc.gbar, 0, nm, c->root, c->pcs);
        }
#endif
    }
    if (pc.bar == 0 && ((un.fl & X_CRASH) || (un.dr >= DB && pc.part && pc.P->p[pc.part_of[pc.part - 1]].dr < DB)))
        drum(0, 'c', un.dr == DC ? 0.66f : 0.34f);
    else if (b8 == 4 && un.dr == DC)
        drum(0, 'c', 0.42f);
    drums_bar(hb);
    bass_bar(hb, c, changed);
    clean_bar(hb, c, changed);
    wall_bar(hb, c, changed);
    if (tune_on)
        tune_bar(hb, c);
    pc.bar++;
    pc.gbar++;
    bar_left += step_len * (float)pc.barn;
}

/* ----------------------------------------------------------- the checks --- */
#ifdef EN_HOST
#include <stdio.h>
#include <string.h>
void en_force(int song, int plan) { force_song = song, force_plan = plan; }
int en_nplans(void) { return PL_N; }
const char *en_plan_name(int m) { return PLANS[(unsigned)m < PL_N ? m : 0].name; }
static int line_check(int si, const char *nm, const char *s, const char *harm, int bass, int verbose)
{
    const song_t *S = &SONGS[si];
    int bad = 0, bar = 0, at_ = 0, last = -1, lo = 127, hi = 0, N = S->six ? 12 : 16;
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
            if (!(sc >> (last % 12) & 1u) || (iv == 5 && (c->mode == 'i' || c->mode == 'm') && !strstr(c->suf, "sus")))
                printf("FAULT %s %s bar %d: %s held into %s\n", S->name, nm, bar + 1, EN_NOTE_NAME[last % 12], c->suf), bad++;
        }
        if (nt >= 0) {
            int iv = ((nt - root) % 12 + 12) % 12, strong = at_ % (N / 2) == 0 && len >= 4;
            lo = nt < lo ? nt : lo;
            hi = nt > hi ? nt : hi;
            if (!(sc >> (nt % 12) & 1u)) {
                printf("FAULT %s %s bar %d: %s%d outside the scale of %s%s\n", S->name, nm, bar + 1, EN_NOTE_NAME[nt % 12], nt / 12 - 1,
                       EN_NOTE_NAME[root], c->suf);
                bad++;
            }
            if (!bass && iv == 5 && (c->mode == 'i' || c->mode == 'm') && !strstr(c->suf, "sus") && (strong || len >= 8)) {
                printf("FAULT %s %s bar %d: the fourth held over %s%s\n", S->name, nm, bar + 1, EN_NOTE_NAME[root], c->suf);
                bad++;
            }
            if (!bass && iv == 8 && (strong || len >= 8)) {
                printf("FAULT %s %s bar %d: a flat sixth held over %s%s\n", S->name, nm, bar + 1, EN_NOTE_NAME[root], c->suf);
                bad++;
            }
            if (bass && at_ == 0) {              /* a bass line's bars begin on a note of the chord */
                const char *bp = c->bass;
                int bn = (rd_note(&bp) + 12) % 12, bv = ((nt - bn) % 12 + 12) % 12;
                if (!(bv == 0 || bv == 3 || bv == 4 || bv == 7 || bv == 10 || bv == 11 || (bv == 9 && strstr(c->suf, "6")))) {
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
            last = bass ? last : -1;
        at_ += len * (rep ? rep : 1);
    }
    if (bass ? bar != 2 && bar != 4 && bar != 8 : bar != 8) {
        printf("FAULT %s %s: %d bars\n", S->name, nm, bar);
        bad++;
    }
    if (bass && bar < 8) {                       /* (a shorter line goes round: the harmony has to, too) */
        int i;
        for (i = bar; i < 8; i++)
            if (harm[i] != harm[i % bar])
                printf("FAULT %s %s: %d bars against %s\n", S->name, nm, bar, harm), bad++;
    }
    if (bass && (lo < 28 || hi > 55))
        printf("FAULT %s %s: range %d..%d\n", S->name, nm, lo, hi), bad++;
    if (verbose)
        printf("  %-22s %-8s %s%d .. %s%d\n", S->name, nm, EN_NOTE_NAME[lo % 12], lo / 12 - 1, EN_NOTE_NAME[hi % 12], hi / 12 - 1);
    return bad;
}
int en_check_songs(int verbose)
{
    static const char *const TN[T_N] = {"verse", "chorus", "outro", "outro 2", "hook"}, *const BN[3] = {"bass v", "bass c", "bass o"};
    static const uint8_t TH[T_N] = {H_VERSE, H_CHORUS, H_OUTRO, H_OUTRO, H_VERSE};
    int i, j, k, n, bad = 0;
    for (i = 0; i < SONG_N; i++) {
        const song_t *S = &SONGS[i];
        for (k = 0; k < T_N; k++)
            bad += line_check(i, TN[k], S->tune[k], S->harm[TH[k]], 0, verbose);
        for (k = 0; k < 3; k++)
            bad += line_check(i, BN[k], S->bass[k], S->harm[k], 1, verbose);
        for (k = 0; k < NCH && S->ch[k].suf; k++) {
            const schord_t *c = &S->ch[k];
            const char *rp = c->root;
            int root = (rd_note(&rp) + 12) % 12;
            uint16_t sc = rot12(mode_mask(c->mode), root), have = 0;
            uint8_t a[6];
            n = rd_shape(c->gtr, a, 6, 0);
            if (n != 6)
                printf("FAULT %s %s%s: %d strings\n", S->name, EN_NOTE_NAME[root], c->suf, n), bad++;
            for (j = 0; j < n; j++) {
                have |= (uint16_t)(1u << a[j] % 12);
                if (!(sc >> (a[j] % 12) & 1u))
                    printf("FAULT %s %s%s: string %d outside\n", S->name, EN_NOTE_NAME[root], c->suf, j), bad++;
                if (j && a[j] <= a[j - 1])
                    printf("FAULT %s %s%s: string %d not higher\n", S->name, EN_NOTE_NAME[root], c->suf, j), bad++;
            }
            if (!(have >> root & 1u) && verbose)
                printf("  note: %s %s%s has no root in the guitars\n", S->name, EN_NOTE_NAME[root], c->suf);
        }
        for (k = 0; k < 4; k++) {
            if (strlen(S->harm[k]) != 8)
                printf("FAULT %s harmony %d\n", S->name, k), bad++;
            for (j = 0; j < 8; j++)
                if (S->harm[k][j] - '0' >= NCH || !S->ch[S->harm[k][j] - '0'].suf)
                    printf("FAULT %s harmony %d: no chord\n", S->name, k), bad++;
        }
        n = S->six ? 12 : 16;
        if (strlen(ARP[S->aa]) % n || strlen(ARP[S->ab]) % n || strlen(STRUM[S->wm]) % n || strlen(STRUM[S->wf]) % n || strlen(BEAT[S->bv].k) % n ||
            strlen(BEAT[S->bc].k) % n)
            printf("FAULT %s: a figure of the other metre\n", S->name), bad++;
    }
    return bad;
}
#endif

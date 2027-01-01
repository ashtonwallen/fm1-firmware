/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * STAKEOUT RADIO: ashtonwallen, 2027 */
/* The arranger (included by stake.c): it takes a written tune and a plan (stake_tunes.c), fits the plan to the length
 * asked for, and writes the players' parts a bar at a time into the schedule. Everybody reads the same sixteenths. */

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

/* the harmony: two chords to a bar, as roots and QUAL places */
typedef struct {
    uint8_t root[16], q[16];
    int bars;
} harm_t;
static int rd_qual(const char **s)               /* the longest name that fits */
{
    int i, k, best = -1, bl = 0;
    for (i = 0; i < QUAL_N; i++) {
        const char *a = QUAL[i].suf, *b = *s;
        for (k = 0; a[k] && a[k] == b[k]; k++)
            ;
        if (!a[k] && k > bl && (b[k] == '|' || b[k] == ' ' || !b[k]))
            best = i, bl = k;
    }
    *s += bl;
    return best;
}
static int harm_read(harm_t *h, const char *s, int tr)   /* "Gmaj9 F#m7|B7#9"; how many names it did not know */
{
    static const int8_t PC[7] = {9, 11, 0, 2, 4, 5, 7};
    int b = 0, half = 0, bad = 0;
    while (b < 8) {
        int r, q;
        if (*s == '|' || !*s) {
            if (half == 1)
                h->root[2 * b + 1] = h->root[2 * b], h->q[2 * b + 1] = h->q[2 * b];
            b++;
            half = 0;
            if (!*s)
                break;
            s++;
            continue;
        }
        if (*s == ' ') {
            s++;
            continue;
        }
        r = *s >= 'A' && *s <= 'G' ? PC[*s - 'A'] : 0;
        s++;
        if (*s == '#')
            r++, s++;
        else if (*s == 'b')
            r--, s++;
        q = rd_qual(&s);
        if (q < 0 || half > 1) {
            bad++;
            while (*s && *s != '|' && *s != ' ')
                s++;
            q = 0;
        }
        if (half < 2) {
            h->root[2 * b + half] = (uint8_t)((r + tr + 24) % 12);
            h->q[2 * b + half] = (uint8_t)q;
            half++;
        }
    }
    h->bars = b;
    return bad;
}

/* a line: its notes, in steps from its start, and how long it is */
#define MEL_N 124
enum { O_PLAIN, O_TURN, O_FALL, O_SHORT, O_DEAD };
typedef struct {
    uint8_t at, len, note, orn;
} mn_t;
typedef struct {
    mn_t n[MEL_N];
    int k, len;
} mel_t;
static void mel_read(mel_t *m, const char *s, int tr)
{
    const char *open = 0;
    int at = 0, times_ = 0;
    m->k = 0;
    while (*s) {
        int nt = -1, hold = 0, len = 0, orn = 0;
        if (*s == '|' || *s == ' ') {
            s++;
            continue;
        }
        if (*s == '(') {
            open = ++s;
            times_ = 0;
            continue;
        }
        if (*s == ')') {                         /* ( ... )3: three times over */
            if (!times_)
                times_ = s[1] - '0';
            if (--times_ > 0)
                s = open;
            else
                s += 2;
            continue;
        }
        if (*s == '-')
            s++;
        else if (*s == '=')
            hold = 1, s++;
        else if (*s == 'x')
            nt = m->k ? m->n[m->k - 1].note - tr : 40, orn = O_DEAD, s++;
        else
            nt = rd_note(&s);
        if (*s == ':')
            s++;
        while (*s >= '0' && *s <= '9')
            len = len * 10 + (*s++ - '0');
        if (*s == '~')
            orn = O_TURN, s++;
        else if (*s == '>')
            orn = O_FALL, s++;
        else if (*s == '\'')
            orn = O_SHORT, s++;
        if (hold && m->k) {
            m->n[m->k - 1].len = (uint8_t)(m->n[m->k - 1].len + len);
        } else if (nt >= 0 && m->k < MEL_N) {
            m->n[m->k].at = (uint8_t)at;
            m->n[m->k].len = (uint8_t)len;
            m->n[m->k].orn = (uint8_t)orn;
            m->n[m->k++].note = (uint8_t)(nt + tr);
        }
        at += len;
    }
    m->len = at;
}

/* --------------------------------------------------------------- tune --- */
static struct {
    const song_t *S;
    const plan_t *P;
    int tr;                                      /* how far up it is played */
    harm_t h[H_N];
    uint8_t part_of[EN_MAXSC];                   /* each part's place in the plan */
    int8_t oct[W_N];                             /* each player's octave for this tune */
    int part, bar, gbar;                         /* which part, which bar of it, the bar of the tune */
    int bars_done, bars_all, last_ch, fill, solos;
    uint8_t who[3];
    uint8_t gv[4], kv[4], sv[4], bv[4], ss[4];   /* what the guitar, the piano, the strings and the brass last held; the strings as played */
    uint8_t st_held;
} pc;
static mel_t m_tune, m_ans, m_line, m_bass;
static int tune_who, two_who, ans_who, line_on, riff_on;
static int last_song = -1, last_plan = -1, force_song = -1, force_plan = -1;
static float ph_at, ph_step = 0.25f, bar_all = 1.0f;   /* (the phrase, for the screen) */
static float base_step = 5000.0f;

static void octaves(void)                        /* where each player has this tune: the octave its two halves sit best in */
{
    static const uint8_t MID[W_N] = {0, 76, 74, 69, 76, 72}, LO[W_N] = {0, 60, 57, 55, 60, 58}, HI[W_N] = {0, 93, 91, 84, 88, 84};
    int w, i, lo = 127, hi = 0, top = 0, t;
    for (t = T_A; t <= T_SOLO + 1; t++) {
        mel_read(&m_tune, pc.S->tune[t > T_SOLO ? T_SOLO2 : t], pc.tr);
        if (t == T_SOLO)                         /* (the strings and the brass never have the solo) */
            top = hi;
        for (i = 0; i < m_tune.k; i++) {
            int n = m_tune.n[i].note;
            lo = n < lo ? n : lo;
            hi = n > hi ? n : hi;
        }
    }
    for (w = 1; w < W_N; w++) {
        int best = 9999, o, sec = w == W_STRINGS || w == W_BRASS, h_ = sec ? top : hi;
        for (o = -12; o <= 12; o += 12) {
            int m = (lo + h_) / 2 + o - MID[w], c = (m < 0 ? -m : m) + 12 * ((lo + o < LO[w] ? LO[w] - lo - o : 0) + (h_ + o > HI[w] ? h_ + o - HI[w] : 0));
            if (c <= best)                       /* (between two as good, the higher) */
                best = c, pc.oct[w] = (int8_t)o;
        }
    }
    if (pc.S->kind == KD_WAIT)                   /* (the flute waits in its low octave) */
        pc.oct[W_FLUTE] = (int8_t)(lo + pc.oct[W_FLUTE] - 12 >= 52 ? pc.oct[W_FLUTE] - 12 : pc.oct[W_FLUTE]);
}

/* the plan fitted to about the length asked for: a short tune loses the parts marked X_CUT, the ones marked X_OPT come in
 * while there is room, then parts go round twice */
static void fit(int want)
{
    const part_t *p = pc.P->p;
    int i, n = 0, sum = 0, pass, left, solo = 0;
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
    for (i = 0; i < n; i++)
        solo += p[i].sec == S_SOLO ? len[i] : 0;
    for (pass = 0; pass < 5; pass++)             /* more bars: the solo and the theme go round again first, twice at most before three times */
        for (i = 1; i < n - 1; i++) {
            int top = p[i].sec == S_LAST ? 0 : p[i].sec == S_SOLO ? (pass < 3 ? 16 : 24) : p[i].bars == 4 ? (pass == 1 ? 8 : 0) : pass == 1 && p[i].sec == S_THEME ? 16 : pass == 2 || pass == 3 ? 16 : pass == 4 ? 24 : 0;
            int add = p[i].bars == 4 ? 4 : 8;
            if (p[i].sec == S_SOLO && solo + add > (pass < 3 ? 16 : 32))
                continue;                        /* (two solos are written: in most tunes each is played once) */
            if (len[i] && len[i] + add <= top && sum + add <= want + 4) {
                len[i] = (uint8_t)(len[i] + add);
                solo += p[i].sec == S_SOLO ? add : 0;
                sum += add;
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

static float bar_ms(void) { return 240000.0f / (float)en_bpm; }
static int tempo_now(void)
{
    int t = ((int)pc.S->bpm * par[P_TEMPO] + 50) / 100;
    return t < 50 ? 50 : t > 160 ? 160 : t;
}
static void set_tempo(void)
{
    en_bpm = (uint8_t)tempo_now();
    base_step = step_len = EN_SR * 15.0f / (float)en_bpm;
    times();
}
/* who plays it: the preset's choice if it suits the tune, or else the tune's own; never the same one twice */
static void casting(const style_t *y)
{
    int i;
    for (i = 0; i < 2; i++) {
        int w = y->cast[i];
        pc.who[i] = w != W_NONE && (pc.S->can >> w & 1u) ? (uint8_t)w : pc.S->who[i];
    }
    if (pc.who[1] == pc.who[0])
        pc.who[1] = pc.S->who[1] != pc.who[0] ? pc.S->who[1] : pc.S->who[0];
    i = y->cast[2];
    pc.who[2] = i == W_FLUTE || i == W_KEYS || i == W_GTR ? (uint8_t)i : pc.S->who[2];
    if (pc.who[2] == pc.who[0])
        pc.who[2] = pc.who[0] == pc.S->who[2] ? (pc.who[0] == W_KEYS ? W_GTR : W_KEYS) : pc.S->who[2];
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
    for (i = 0; i < 4; i++)                      /* the preset's plans that suit it, or any that do */
        if (y->plan[i] != XX && (PLANS[y->plan[i]].kinds >> pc.S->kind & 1))
            ok[np++] = y->plan[i];
    if (!np)
        for (i = 0; i < PL_N; i++)
            if (PLANS[i].kinds >> pc.S->kind & 1)
                ok[np++] = (uint8_t)i;
    i = tirand(np);
    if (np > 1 && ok[i] == last_plan)
        i = (i + 1 + tirand(np - 1)) % np;
    plan = force_plan >= 0 ? force_plan : ok[i];
    last_song = song;
    last_plan = plan;
    pc.P = &PLANS[plan];
    pc.tr = tirand(3);                           /* as written, or up to two frets higher */
    casting(y);
    for (i = 0; i < H_N; i++)
        harm_read(&pc.h[i], pc.S->harm[i], pc.tr);
    octaves();
    trimg = fm_db2lin((float)y->trim * 0.1f);
    set_tempo();
    fit((int)((float)LEN_MIN[par[P_LENGTH]] * 60000.0f * (0.96f + 0.02f * (float)tirand(5)) / bar_ms()));
    pc.part = pc.bar = pc.gbar = pc.bars_done = 0;
    pc.last_ch = -1;
    pc.fill = tirand(NFILL * NTURN);
    pc.solos = tirand(2);                        /* (which of the two comes first) */
    pc.st_held = 0;
    for (i = 0; i < 4; i++)
        pc.gv[i] = pc.kv[i] = pc.sv[i] = pc.bv[i] = 0;
    bs_pick = (pc.S->fl & SF_PICK) != 0;
    gt.pedt = 0.3f;
    en_song = (uint8_t)song;
    en_kind = pc.S->kind;
    en_key = (uint8_t)((pc.S->key + pc.tr) % 12);
    en_minor = pc.S->minor;
    en_phase = PH_BODY;
    en_section = S_INTRO;
    en_who = W_NONE;
    en_sc = 0;
    en_pos = 0;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_track_len_ms = (uint32_t)((float)pc.bars_all * bar_ms()) + 5000u;
    beat_x = 0.0f;
    jump = 0;
    en_tracks_played++;
}

/* --------------------------------------------------------------- a bar --- */
static part_t un;                                /* the part playing, as the Players knob leaves it */
static int un_last, un_stop;                     /* bars left of the part; the step this bar stops at (16: it does not) */
static const part_t *un_next;
static const harm_t *hb_h;                       /* the harmony playing, and the chord after this bar */
static int hb_b, nx_root, nx_q;

static float swing_now(void) { return pf(P_SWING) * 0.33f * (pc.S->kind == KD_CHASE ? 0.5f : 1.0f); }
static int32_t at(float step)                    /* a step's sample; the sixteenths between the eighths come late with Swing */
{
    int s = (int)step;
    return (int32_t)((step + ((s & 1) ? swing_now() : 0.0f)) * step_len);
}
/* how far each player sits from the beat, always the same: milliseconds */
static int32_t lag(float ms) { return (int32_t)(ms * 0.001f * EN_SR); }
static void note_dbg(int step, int note, float vel, int role, int len)
{
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.gbar, step, note, vel, role, len);
#else
    (void)step, (void)note, (void)vel, (void)role, (void)len;
#endif
}
static float human(void) { return 0.97f + 0.06f * frand(); }
static int near(int pc_, int mid)                /* the pitch class nearest to mid */
{
    return mid - 6 + ((pc_ - (mid - 6)) % 12 + 12) % 12;
}
/* the chord under a step; on the last two sixteenths before a change the players are already on the next one */
static void chord_of(int step, int ahead, int *root, int *q)
{
    int h = step >> 3;
    if (ahead && (step & 7) >= 6)
        h++;
    if (h > 1)
        *root = nx_root, *q = nx_q;
    else
        *root = hb_h->root[2 * hb_b + h], *q = hb_h->q[2 * hb_b + h];
}
/* the nearest way to hold a chord from where the hand is: shapes of n notes over the root, the lowest between lo and hi */
static void shape(const uint8_t *sh, int ns, int root, int lo, int hi, uint8_t *v)
{
    int i, o, k, best = 99999, had = v[1] != 0;
    uint8_t out[4] = {0, 0, 0, 0};
    for (i = 0; i < ns; i++)
        for (o = 24; o < 84; o += 12) {
            const uint8_t *s = sh + 4 * i;
            int b = root + o + s[0], c = 0;
            if (b < lo || b > hi)
                continue;
            for (k = 0; k < 4; k++) {
                int n = s[k] == NO ? 0 : root + o + s[k], d = n && had && v[k] ? n - v[k] : n ? n - ((lo + hi) / 2 + 4 * k) : 0;
                c += d < 0 ? -d : d;
            }
            if (c < best) {
                best = c;
                for (k = 0; k < 4; k++)
                    out[k] = (uint8_t)(s[k] == NO ? 0 : root + o + s[k]);
            }
        }
    for (k = 0; k < 4; k++)
        v[k] = out[k];
}

static int soloist(int who)                      /* (a solo is for one player: never the strings or the brass) */
{
    static const uint8_t ALT[3] = {W_GTR, W_FLUTE, W_KEYS};
    int i;
    for (i = 0; (who == W_STRINGS || who == W_BRASS) && i < 5; i++) {
        who = i < 2 ? pc.who[i] : ALT[i - 2];
        who = who == pc.who[2] ? W_BRASS : who;
    }
    return who;
}
static void part_plan(void)                      /* a part begins, or its next eight bars */
{
    const song_t *S = pc.S;
    int rnd = pc.bar >> 3, cap = par[P_PLAYERS], mel;
    un = pc.P->p[pc.part_of[pc.part]];
    un_next = pc.part + 1 < en_nsc ? &pc.P->p[pc.part_of[pc.part + 1]] : 0;
    if (rnd & 1) {                               /* the second time round: somebody else has it */
        if (un.mel == M_SOLO)
            un.who = un.who == L3 ? L1 : L3;
        else if (un.who == L1 || un.who == L2)
            un.who = un.who == L1 ? L2 : L1;
        if (un.mel == M_A)
            un.fl ^= X_ANS;
        un.fl &= (uint8_t)~X_CRASH;
    }
    /* the Players knob: only so many of them ever come in */
    if (cap < 4)
        un.br = 0;
    if (cap < 3)
        un.st = 0;
    if (cap < 2)
        un.e = 0, un.co = 0, un.fl &= (uint8_t)~(X_TWO | X_ANS);
    if (cap < 1)
        un.v = 0, un.g = un.g > 1 ? 1 : un.g;
    mel = un.mel;
    tune_who = mel == M_NONE || mel == M_RIFF || un.who == NOB ? W_NONE : pc.who[un.who - 1];
    if ((tune_who == W_STRINGS && cap < 3) || (tune_who == W_BRASS && cap < 4))
        tune_who = pc.who[2];
    if (mel == M_SOLO)
        tune_who = soloist(tune_who);
    two_who = (un.fl & X_TWO) && tune_who != W_NONE ? pc.who[un.who == L1 ? 1 : 0] : W_NONE;
    if (two_who == tune_who)
        two_who = W_NONE;
    ans_who = mel == M_A && (un.fl & X_ANS) ? pc.who[un.who == L1 ? 1 : 0] : W_NONE;
    if (ans_who == tune_who || ans_who == W_STRINGS)
        ans_who = pc.who[2] != tune_who ? pc.who[2] : W_NONE;
    riff_on = mel == M_RIFF;
    line_on = un.st && mel != M_B && mel != M_RIFF && tune_who != W_STRINGS && two_who != W_STRINGS;
    if (tune_who != W_NONE)
        mel_read(&m_tune, S->tune[mel == M_B ? T_B : mel == M_SOLO ? (pc.solos++ & 1 ? T_SOLO2 : T_SOLO) : T_A], pc.tr);
    if (ans_who != W_NONE)
        mel_read(&m_ans, S->tune[T_ANS], pc.tr);
    if (line_on)
        mel_read(&m_line, S->tune[T_LINE], pc.tr);
    mel_read(&m_bass, S->tune[riff_on ? T_RIFF : mel == M_B ? T_BB : T_BA], pc.tr);
    hb_h = &pc.h[mel == M_B ? H_B : riff_on ? H_R : H_A];
}

static void drum(float step, int32_t late, int c, float v, int perc)
{
    ev_t *e = ev_new(E_DRUM, at(step) + late);
    if (!e)
        return;
    e->a = (uint8_t)c;
    e->b = (uint8_t)perc;
    e->vel = v * human();
    note_dbg((int)step, c, v, perc ? R_PERC : R_DRUM, 1);
}
static void drums_bar(int b8)
{
    const groove_t *G = &pc.S->g;
    int s, off = pc.gbar * 16, fill = (un.fl & X_FILL) && un_last == 1 && un.dr == 2, turn = !fill && un.dr == 2 && un.force >= 2 && b8 == 3 && en_sclen[pc.part] >= 8;
    int lk = slen(G->k), ls = slen(G->s), lh = slen(G->h), lc = slen(G->c), lp = slen(G->p);
    const char *F = fill ? FILL[pc.fill % NFILL] : turn ? TURN[pc.fill % NTURN] : 0;
    float lv = 0.86f + 0.035f * (float)un.force, slow = pc.S->kind == KD_SLOW || pc.S->kind == KD_LOVE ? 9.0f : pc.S->kind == KD_CHASE ? 2.0f : 5.0f;
    off = b8 * 16;                               /* (the two-bar groove stays with the phrase) */
    if (fill || turn)
        pc.fill++;
    if (pc.bar == 0 && (un.fl & X_CRASH) && un.dr)
        drum(0, 0, 'C', un.force == 4 ? 0.66f : 0.48f, 0);
    for (s = 0; s < 16; s++) {
        char k = G->k[(off + s) % lk], n = G->s[(off + s) % ls], h = G->h[(off + s) % lh], c = G->c[(off + s) % lc], p = G->p[(off + s) % lp];
        char f = F && F[s] != '-' ? F[s] : 0;
        if (s >= un_stop) {                      /* everybody has stopped: only a few strokes back in */
            if (un.dr == 2 && s >= 12 && (s == 12 || s >= 14))
                drum((float)s, lag(slow), s == 12 ? 'T' : s == 14 ? 'S' : 'g', s == 12 ? 0.50f : s == 14 ? 0.60f : 0.34f, 0);
            continue;
        }
        if (un.dr) {
            if (f) {
                if (f != '.')
                    drum((float)s, 0, f == 's' ? 'S' : f, (f == 'S' ? 0.72f : f == 's' ? 0.48f : f == 'g' ? 0.24f : f == 'o' ? 0.50f : 0.66f) * lv, 0);
                n = h = '.';
                if (f == 'K' || f == 'T' || f == 'U')
                    k = '.';
            }
            if (k != '.' && (un.dr == 2 || k == 'X'))
                drum((float)s, 0, 'K', (k == 'X' ? 0.94f : k == 'x' ? 0.76f : 0.48f) * lv * (un.dr == 2 ? 1.0f : 0.72f), 0);
            if (n == 'S' || n == 's')            /* lightly: the stick across the rim */
                drum((float)s, lag(slow), un.dr == 2 ? 'S' : 'X', (n == 'S' ? 0.88f : 0.60f) * lv * (un.dr == 2 ? 1.0f : 0.68f), 0);
            else if (n == 'g' && un.dr == 2)
                drum((float)s, lag(slow * 0.5f), 'g', 0.26f * lv, 0);
            if (h == 'o' && un.dr == 1)
                h = 'h';
            if (h != '.')
                drum((float)s, 0, h == 'o' ? 'o' : h == 'p' ? 'p' : 'h', (h == 'H' ? 0.58f : h == 'h' ? 0.43f : h == 'o' ? 0.52f : h == 'p' ? 0.46f : 0.27f) * lv, 0);
        }
        if (un.co) {
            float u = lv * (un.co == 2 ? 1.0f : 0.78f);
            if (c != '.')
                drum((float)s, lag(2.0f), c == 'C' ? 'c' : c == 'D' ? 'd' : c, (c == 'C' || c == 'D' ? 0.84f : c == 'L' ? 0.60f : c == 'm' ? 0.40f : 0.64f) * u, 1);
            if (p != '.') {
                int up = p < 'a';
                drum((float)s, lag(-1.0f), up ? p + 32 : p, (p == 'B' || p == 'b' ? (up ? 0.44f : 0.28f) : up ? 0.52f : 0.34f) * u, 1);
            }
        }
    }
}

static void guitar_bar(int b8)
{
    const groove_t *G = &pc.S->g;
    const char *g = G->g[un.g == 2 ? 1 : 0], *w = G->w;
    int s, off = b8 * 16, lg = slen(g), lw = slen(w);
    float lv = 0.90f + 0.03f * (float)un.force;
    if (!un.g)
        return;
    for (s = 0; s < 16; s++) {
        char c = g[(off + s) % lg], p = w[(off + s) % lw];
        ev_t *e;
        if (s >= un_stop)
            break;
        if (p != '.' && (e = ev_new(E_PED, at((float)s) - lag(4.0f))) != 0)
            e->vel = (float)(p - '0') * (1.0f / 9.0f);
        if (c == 'x' || c == 'X') {
            if ((e = ev_new(E_SCR, at((float)s))) != 0) {
                e->a = (uint8_t)(s & 1);
                e->vel = (c == 'X' ? 0.40f : 0.24f) * lv * human();
                note_dbg(s, 0, e->vel, R_GTR, 1);
            }
        } else if (c != '.') {
            int root, q, k, big = c < 'a', ring = (c | 32) == 'h', len = 1;
            chord_of(s, 1, &root, &q);
            shape(&QUAL[q].g[0][0], 3, root, 51, 66, pc.gv);
            while (ring && s + len < 16 && g[(off + s + len) % lg] == '.')
                len++;
            if ((e = ev_new(E_GTR, at((float)s))) != 0) {
                for (k = 0; k < 4; k++)
                    e->note[k] = pc.gv[k];
                e->a = (uint8_t)((s & 1) | (ring ? 2 : 0));
                e->vel = (big ? 0.82f : 0.62f) * lv * human();
                e->gate = (int32_t)(step_len * (ring ? (float)len * 0.94f : 0.62f));
                note_dbg(s, pc.gv[3] ? pc.gv[3] : pc.gv[2], e->vel, R_GTR, len);
            }
        }
    }
}

static void clav_bar(int b8)
{
    const char *g = pc.S->g.v[un.v == 2 ? 1 : 0];
    int s, off = b8 * 16, lg = slen(g);
    float lv = 0.90f + 0.03f * (float)un.force;
    if (!un.v)
        return;
    for (s = 0; s < 16; s++) {
        char c = g[(off + s) % lg];
        int root, q, r, len = 1, n = 0;
        ev_t *e;
        if (c == '.' || s >= un_stop)
            continue;
        chord_of(s, 1, &root, &q);
        r = near(root, 49);
        while (len < 3 && s + len < 16 && g[(off + s + len) % lg] == '.')
            len++;
        if (!(e = ev_new(E_CLAV, at((float)s) + lag(1.0f))))
            return;
        switch (c) {
        case 'c':
            e->note[0] = (uint8_t)near(root + QUAL[q].third, 64);
            e->note[1] = (uint8_t)near(root + QUAL[q].sev, 64);
            if (e->note[0] == e->note[1])
                e->note[1] = 0;
            n = e->note[0];
            break;
        case '3': n = r + QUAL[q].third; break;
        case '5': n = r + (QUAL[q].scale >> 7 & 1u ? 7 : 6); break;
        case '7': n = r + QUAL[q].sev; break;
        case '8': n = r + 12; break;
        case '9': n = r + 14; break;
        case '0': n = r + QUAL[q].sev - 12; break;
        default: n = r; break;
        }
        if (c != 'c')
            e->note[0] = (uint8_t)n;
        e->vel = (c == 'x' ? 0.30f : (s & 3) == 0 ? 0.80f : 0.68f) * lv * human();
        e->gate = (int32_t)(step_len * (c == 'x' ? 0.14f : len == 1 ? 0.66f : 1.25f));
        note_dbg(s, n, e->vel, R_CLAV, c == 'x' ? 0 : len);
    }
}

/* a chord held under the tune gives way to it: where the tune rests on the note just above one of the chord's (or that an
 * octave up), the hand takes one a little lower, the root for the ninth; v is the chord, o what is played */
static int tune_rubs(int step, int len, int note, int both)
{
    int i, a = hb_b * 16 + step, z = a + len, who;
    for (i = 0; tune_who != W_NONE && i < m_tune.k; i++) {
        const mn_t *n = &m_tune.n[i];
        int f = n->at > a ? n->at : a, t = n->at + n->len < z ? n->at + n->len : z;
        for (who = 0; t - f >= 3 && who < 2; who++) {
            int w = who ? two_who : tune_who, d = w == W_NONE ? 0 : n->note + pc.oct[w] - note;
            if (d == 1 || d == 13 || (both && d == -1))
                return 1;
        }
    }
    return 0;
}
static void give_way(int step, int len, int root, int q, const uint8_t *v, uint8_t *o)
{
    int k, j, c;
    for (k = 0; k < 4; k++)
        o[k] = v[k];
    for (k = 0; k < 4; k++)
        if (v[k] && tune_rubs(step, len, v[k], 0))
            for (c = v[k] - 2; c >= v[k] - 3; c--) {
                for (j = 0; j < 4 && o[j] != c; j++) {}
                if (j == 4 && (rot12(QUAL[q].scale, root) >> (c % 12) & 1u) && !tune_rubs(step, len, c, 1)) {
                    o[k] = (uint8_t)c;
                    break;
                }
            }
}

static void keys_bar(int b8)                     /* the electric piano behind the tune */
{
    uint8_t kn[4];
    const char *g = pc.S->g.e;
    int s, off = b8 * 16, lg = slen(g), two = hb_h->root[2 * hb_b] != hb_h->root[2 * hb_b + 1];
    float lv = (0.84f + 0.03f * (float)un.force) * (tune_who == W_KEYS ? 0.86f : 1.0f);
    if (!un.e)
        return;
    for (s = 0; s < 16; s++) {
        char c = g[(off + s) % lg];
        int root, q, k, len = 1, held;
        float v;
        ev_t *e;
        if (two && s == 8 && c == '.')
            c = 'h';
        if (c == '.' || s >= un_stop)
            continue;
        held = (c | 32) == 'h';
        chord_of(s, 1, &root, &q);
        shape(&QUAL[q].p[0][0], 2, root, 51, 66, pc.kv);
        while (s + len < 16 && g[(off + s + len) % lg] == '.' && !(two && s + len == 8))
            len++;
        give_way(s, held ? len : 1, root, q, pc.kv, kn);
        v = (c == 'H' || c == 'S' ? 0.60f : 0.50f) * lv * human();
        if (held && (pc.S->kind == KD_LOVE || pc.S->kind == KD_WAIT)) {   /* rolled, a little */
            for (k = 0; k < 4; k++)
                if ((e = ev_new(E_KEYS, at((float)s) + lag(5.0f + 14.0f * (float)k))) != 0) {
                    e->note[0] = kn[k];
                    e->vel = v;
                    e->gate = (int32_t)(step_len * (float)len * 0.97f);
                }
        } else if ((e = ev_new(E_KEYS, at((float)s) + lag(4.0f))) != 0) {
            for (k = 0; k < 4; k++)
                e->note[k] = kn[k];
            e->vel = v;
            e->gate = (int32_t)(step_len * (held ? (float)len * 0.97f : 0.80f));
        }
        for (k = 0; k < 4; k++)
            note_dbg(s, kn[k], v, R_KEYS, held ? len : 1);
    }
}

static void bass_bar(int b8)
{
    int i, lo = b8 * 16, hi = lo + 16;
    if (!un.ba)
        return;
    for (i = 0; i < m_bass.k; i++) {
        const mn_t *n = &m_bass.n[i];
        int s = n->at - lo;
        ev_t *e;
        if (n->at < lo || n->at >= hi || s >= (un_stop < 16 ? un_stop : 16))
            continue;
        if (!(e = ev_new(E_BASS, at((float)s) + lag(pc.S->kind == KD_CHASE ? 0.0f : 3.0f))))
            return;
        e->a = (uint8_t)(n->orn == O_DEAD ? BA_DEAD : n->orn == O_TURN ? BA_SLIDE : BA_PLAIN);
        e->note[0] = n->note;
        e->vel = (n->orn == O_DEAD ? 0.46f : s == 0 ? 0.90f : n->len == 1 ? 0.72f : 0.80f) * (0.92f + 0.025f * (float)un.force) * human();
        e->gate = (int32_t)(step_len * (n->orn == O_SHORT ? 0.50f * (float)n->len : n->len == 1 ? 0.86f : (float)n->len - 0.22f));
        note_dbg(s, n->note, e->vel, R_BASS, n->orn == O_DEAD ? 0 : n->len);
    }
}

static int neighbour(int note)                   /* how far up the scale's next note is */
{
    int i = 1, root, q;
    uint16_t sc;
    chord_of(0, 0, &root, &q);
    sc = rot12(QUAL[q].scale, root);
    while (i < 3 && !(sc >> ((note + i) % 12) & 1u))
        i++;
    return i;
}
/* a line's notes in this bar, to whoever plays it */
static void line_bar(const mel_t *m, int b8, int who, int lane, int oct, float lv, int role)
{
    static const float LAG[W_N] = {0.0f, 2.0f, 5.0f, 4.0f, -14.0f, 0.0f};
    int i, lo = b8 * 16, hi = lo + 16;
    for (i = 0; i < m->k; i++) {
        const mn_t *n = &m->n[i];
        int s = n->at - lo, leg, nt = n->note + oct, syn;
        float v, g;
        ev_t *e;
        if (n->at < lo || n->at >= hi)
            continue;
        leg = i + 1 < m->k && m->n[i + 1].at == n->at + n->len && m->n[i + 1].note != n->note;
        syn = (s & 1) && n->len >= 2;            /* (a long note off the beat is leaned on) */
        v = (0.74f + (s == 0 ? 0.05f : 0.0f) + (syn ? 0.06f : 0.0f) + (n->len >= 8 ? 0.05f : n->len == 1 ? -0.07f : 0.0f)) * lv;
        v *= b8 == 4 || b8 == 5 ? 1.05f : 1.0f;  /* (the phrase leans on its third quarter) */
        g = (float)n->len * step_len * (n->orn == O_SHORT ? 0.50f : leg ? (n->len == 1 ? 0.90f : 0.99f) : n->len >= 8 ? 0.93f : 0.82f);
        if (!(e = ev_new(E_LEAD, at((float)s) + lag(LAG[who]))))
            return;
        e->a = (uint8_t)who;
        e->b = (uint8_t)lane;
        e->note[0] = (uint8_t)nt;
        e->vel = v;
        e->gate = (int32_t)g;
        if (n->orn == O_TURN && who != W_GTR && who != W_KEYS)
            e->pcs = (uint16_t)neighbour(nt);
        else if (n->orn == O_FALL || (who == W_BRASS && n->len >= 4 && !leg && m->k > 1 && (b8 & 3) == 3))
            e->pcs = 9;
        note_dbg(s, nt, v, role, n->len);
    }
}

static void sec_note(int lane, int step, int note, float v, float gate, int att, int trem)
{
    ev_t *e = ev_new(E_SEC, at((float)step) - lag(12.0f));
    if (!e)
        return;
    e->b = (uint8_t)lane;
    e->note[0] = (uint8_t)note;
    e->note[1] = (uint8_t)att;
    e->note[2] = (uint8_t)trem;
    e->vel = v;
    e->gate = (int32_t)gate;
}
static void strings_bar(int b8)
{
    int i, k, h, lo = b8 * 16, hi = lo + 16, trem = (pc.S->fl & SF_TREM) != 0;
    ev_t *e;
    if (line_on)                                 /* one high line, and the same an octave below */
        for (i = 0; i < m_line.k; i++) {
            const mn_t *n = &m_line.n[i];
            int s = n->at - lo, run = n->len <= 2;
            float v = run ? 0.62f : 0.40f + 0.03f * (float)un.force, g = (float)n->len * step_len * (run ? 0.96f : 0.985f);
            if (n->at < lo || n->at >= hi)
                continue;
            sec_note(4, s, n->note, v, g, run ? 2 : 16, trem);
            sec_note(5, s, n->note - 12, v * 0.80f, g, run ? 2 : 18, trem);
            note_dbg(s, n->note, v, R_STRINGS, n->len);
        }
    if (riff_on && un.st)                        /* the riff, two and three octaves up */
        for (i = 0; i < m_bass.k; i++) {
            const mn_t *n = &m_bass.n[i];
            int s = n->at - lo;
            if (n->at < lo || n->at >= hi)
                continue;
            sec_note(4, s, n->note + 36, 0.56f, (float)n->len * step_len * 0.80f, 2, 0);
            sec_note(5, s, n->note + 24, 0.52f, (float)n->len * step_len * 0.80f, 2, 0);
            note_dbg(s, n->note + 36, 0.56f, R_STRINGS, n->len);
        }
    if ((un.st == 2 || (un.st && un.mel == M_B)) && !riff_on) {   /* and the chords */
        for (h = 0; h < 2; h++) {
            int root, q, id, same, two = hb_h->root[2 * hb_b] != hb_h->root[2 * hb_b + 1];
            uint8_t sn[4];
            chord_of(h * 8, 0, &root, &q);
            id = root * 32 + q;
            same = h == 0 ? (id == pc.last_ch && pc.st_held) : (hb_h->root[2 * hb_b] == root && hb_h->q[2 * hb_b] == q);
            if (h && same)
                continue;
            if (!same)
                shape(&QUAL[q].p[0][0], 2, root, 57, 69, pc.sv);
            give_way(h * 8, h || two ? 8 : 16, root, q, pc.sv, sn);
            for (k = 0; k < 4; k++) {
                if (same && sn[k] == pc.ss[k])
                    continue;
                pc.ss[k] = sn[k];
                sec_note(k, h * 8, sn[k], (0.25f + 0.025f * (float)un.force) * (k == 3 ? 1.15f : 1.0f), (float)0x7000000, un.force >= 3 ? 10 : 20, trem);
                note_dbg(h * 8, sn[k], 0.3f, R_STRINGS, h || two ? 8 : 16);
            }
            pc.st_held = 1;
        }
    } else if (pc.st_held) {
        if ((e = ev_new(E_SECOFF, 0)) != 0)
            e->b = 0, e->note[1] = 4, e->vel = 0.35f;
        pc.st_held = 0;
    }
}

static void brass_hit(int step, int root, int q, float v, float gate, int how)
{
    int k;
    ev_t *e = ev_new(E_BRASS, at((float)step));
    shape(&QUAL[q].g[0][0], 3, root, 55, 66, pc.bv);
    if (!e)
        return;
    for (k = 0; k < 4; k++)
        e->note[k] = pc.bv[k] ? pc.bv[k] : (uint8_t)(pc.bv[0] + 12);
    e->a = (uint8_t)how;
    e->vel = v * human();
    e->gate = (int32_t)gate;
    note_dbg(step, e->note[3], v, R_BRASS, (int)(gate / step_len + 0.5f));
}
static void brass_bar(int b8)
{
    const char *g = pc.S->hit[un.mel == M_B ? 1 : 0];
    int s, off = b8 * 17, i, lo = b8 * 16;       /* (each bar and its bar line) */
    float lv = 0.84f + 0.04f * (float)un.force;
    if (!un.br)
        return;
    if (riff_on) {                               /* the riff, in octaves */
        for (i = 0; i < m_bass.k; i++) {
            const mn_t *n = &m_bass.n[i];
            s = n->at - lo;
            if (n->at < lo || n->at >= lo + 16)
                continue;
            {
                ev_t *e = ev_new(E_BRASS, at((float)s));
                if (!e)
                    return;
                e->note[0] = (uint8_t)(n->note + 24);
                e->note[1] = (uint8_t)(n->note + 12);
                e->a = BR_STAB;
                e->vel = 0.66f * lv * human();
                e->gate = (int32_t)((float)n->len * step_len * 0.72f);
                note_dbg(s, n->note + 24, e->vel, R_BRASS, n->len);
            }
        }
        return;
    }
    if (tune_who == W_BRASS || two_who == W_BRASS)
        return;
    for (s = 0; s < 16; s++) {
        char c = g[off + s];
        int root, q, len = 1;
        if (c == '.' || (un.br == 1 && un.mel != M_B && (b8 & 3) == 1 && c == 'B' && un.force < 3))
            continue;
        while (s + len < 16 && g[off + s + len] == '.')
            len++;
        chord_of(s, 1, &root, &q);
        switch (c) {
        case 'F': brass_hit(s, root, q, 0.80f * lv, (float)(len < 4 ? len : 4) * step_len * 0.75f, BR_FALL); break;
        case 'W': brass_hit(s, root, q, 0.72f * lv, (float)len * step_len * 0.96f, BR_SWELL); break;
        case 'H': brass_hit(s, root, q, 0.66f * lv, (float)len * step_len * 0.90f, BR_HOLD); break;
        default: brass_hit(s, root, q, (c == 'B' ? 0.84f : 0.62f) * lv, step_len * 0.66f, BR_STAB); break;
        }
    }
}
static void riff_clav(int b8)                    /* the riff on the clavinet, an octave over the bass */
{
    int i, lo = b8 * 16;
    for (i = 0; i < m_bass.k; i++) {
        const mn_t *n = &m_bass.n[i];
        ev_t *e;
        if (n->at < lo || n->at >= lo + 16)
            continue;
        if (!(e = ev_new(E_CLAV, at((float)(n->at - lo)))))
            return;
        e->note[0] = (uint8_t)(n->note + 12);
        e->vel = 0.76f * human();
        e->gate = (int32_t)((float)n->len * step_len * 0.72f);
        note_dbg(n->at - lo, n->note + 12, e->vel, R_CLAV, n->len);
    }
}

/* the end: one stroke together; the love themes and the waiting ones let a soft chord ring */
static void last_chord(void)
{
    int root = pc.h[H_A].root[0], q = pc.h[H_A].q[0], k, soft = pc.S->kind == KD_LOVE || pc.S->kind == KD_WAIT, cap = par[P_PLAYERS];
    ev_t *e;
    if ((e = ev_new(E_SECOFF, 0)) != 0)
        e->b = 0, e->note[1] = 6, e->vel = 0.25f;
    shape(&QUAL[q].p[0][0], 2, root, 51, 66, pc.kv);
    for (k = 0; k < 4; k++)
        if ((e = ev_new(E_KEYS, lag(soft ? 30.0f * (float)k : 3.0f * (float)k))) != 0) {
            e->note[0] = pc.kv[k];
            e->vel = soft ? 0.46f : 0.56f;
            e->gate = (int32_t)((soft ? 3.4f : 1.6f) * EN_SR);
        }
    note_dbg(0, pc.kv[3], 0.5f, R_KEYS, 16);
    if ((e = ev_new(E_BASS, 0)) != 0) {
        k = near(root, 33);
        e->note[0] = (uint8_t)(k < 28 ? k + 12 : k);
        e->vel = soft ? 0.70f : 0.90f;
        e->gate = (int32_t)((soft ? 3.2f : 1.5f) * EN_SR);
        note_dbg(0, e->note[0], e->vel, R_BASS, 16);
    }
    drum(0, 0, 'K', soft ? 0.55f : 0.92f, 0);
    drum(0, 0, soft ? 'X' : 'C', soft ? 0.40f : 0.58f, 0);
    if (!soft || pc.S->kind == KD_LOVE) {
        shape(&QUAL[q].g[0][0], 3, root, 51, 66, pc.gv);
        if ((e = ev_new(E_PED, 0)) != 0)
            e->vel = 0.25f;
        if ((e = ev_new(E_GTR, lag(4.0f))) != 0) {
            for (k = 0; k < 4; k++)
                e->note[k] = pc.gv[k];
            e->a = 2;
            e->vel = soft ? 0.42f : 0.80f;
            e->gate = (int32_t)(1.4f * EN_SR);
        }
        if ((e = ev_new(E_PED, lag(160.0f))) != 0)
            e->vel = 0.95f;
        if ((e = ev_new(E_PED, lag(700.0f))) != 0)
            e->vel = 0.20f;
    }
    if (!soft && cap > 3)
        brass_hit(0, root, q, 0.86f, 0.34f * EN_SR, BR_FALL);
    if (cap > 2)
        for (k = 0; k < 2; k++)
            sec_note(4 + k, 0, near(root + 7, 79) - 12 * k, soft ? 0.34f : 0.40f, (soft ? 3.0f : 1.3f) * EN_SR, soft ? 20 : 5, pc.S->kind == KD_WAIT);
}

static void compose(void)                        /* the next bar */
{
    int len, b8, root, q, h;
    if (tempo_now() != en_bpm) {                 /* Tempo turned: from this bar */
        set_tempo();
        en_track_len_ms = en_track_ms + (uint32_t)((float)(pc.bars_all - pc.bars_done - pc.bar) * bar_ms()) + 5000u;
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
        ring_left = (int)(EN_SR * 4.6f);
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
    /* four bars of the theme at the end are its second half, which comes home; anywhere else the first */
    b8 = pc.bar & 7;
    if (pc.P->p[pc.part_of[pc.part]].bars == 4 && (riff_on || un.mel == M_NONE))
        b8 &= 3;
    else if (len == 4 && un.mel == M_A)
        b8 += 4;
    un_stop = (pc.S->fl & SF_STOP) && b8 == 7 && (un.mel == M_A || un.mel == M_SOLO) ? 8 : 16;
    if ((pc.bar & 3) == 0)
        en_phrase++;
    ph_at = (float)(pc.bar & 3) * 0.25f;
    ph_step = 0.25f;
    en_pos = (uint16_t)((uint32_t)(pc.bars_done + pc.bar) * 65535u / (uint32_t)pc.bars_all);
    hb_b = b8;
    if (un_last == 1 && !en_hold_on) {           /* what comes after this bar */
        const harm_t *nh = un_next ? &pc.h[un_next->mel == M_B ? H_B : un_next->mel == M_RIFF ? H_R : H_A] : &pc.h[H_A];
        int nb = un_next && un_next->sec == S_LAST && un_next->mel == M_A && un_next->bars == 4 ? 4 : 0;
        nx_root = nh->root[2 * nb], nx_q = nh->q[2 * nb];
    } else {
        int nb = (b8 + 1) % hb_h->bars;
        if (un_last == 1)
            nb = 0;
        nx_root = hb_h->root[2 * nb], nx_q = hb_h->q[2 * nb];
    }
    for (h = 0; h < 2; h++) {
        uint16_t pcs;
        int k;
        ev_t *e;
        chord_of(h * 8, 0, &root, &q);
        if (h == 0 ? (root * 32 + q == pc.last_ch && pc.bar != 0) : (hb_h->root[2 * b8] == root && hb_h->q[2 * b8] == q))
            continue;
        pcs = (uint16_t)(1u << root);
        for (k = 0; k < 4; k++)
            pcs |= (uint16_t)(1u << (root + QUAL[q].p[0][k]) % 12);
        if ((e = ev_new(E_CHORD, at((float)(h * 8)))) != 0)
            e->pcs = pcs;
#ifdef EN_HOST
        if (en_dbg_chord) {
            char nm[16];
            put_s(put_s(nm, EN_NOTE_NAME[root]), QUAL[q].suf);
            en_dbg_chord(pc.gbar, h * 8, nm, root, pcs, rot12(QUAL[q].scale, root));
        }
#endif
    }
    /* the tune first, so nothing can crowd it out of the schedule */
    if (tune_who != W_NONE)
        line_bar(&m_tune, b8, tune_who, 0, pc.oct[tune_who], 0.92f + 0.035f * (float)un.force, R_LEAD);
    if (two_who != W_NONE)
        line_bar(&m_tune, b8, two_who, 1, pc.oct[two_who], 0.70f, R_SECOND);
    if (ans_who != W_NONE)
        line_bar(&m_ans, b8, ans_who, 1, pc.oct[ans_who], 0.72f, R_SECOND);
    bass_bar(b8);
    drums_bar(b8);
    guitar_bar(b8);
    if (riff_on && un.v)
        riff_clav(b8);
    else
        clav_bar(b8);
    keys_bar(b8);
    strings_bar(b8);
    brass_bar(b8);
    chord_of(8, 0, &root, &q);
    pc.last_ch = root * 32 + q;
    pc.bar++;
    pc.gbar++;
    bar_all = step_len * 16.0f;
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
static int shown;
#define FAULT(...) do { printf("FAULT %s %s bar %d: ", S->name, nm, bar + 1); printf(__VA_ARGS__); printf("\n"); bad++; } while (0)
static void unfold(char *o, const char *s)       /* "(...)2" written out */
{
    while (*s) {
        if (*s == '(') {
            const char *e = strchr(s, ')');
            int n = e ? e[1] - '0' : 1, k = (int)(e - s) - 1;
            while (n-- > 0) {
                memcpy(o, s + 1, (size_t)k);
                o += k;
            }
            s = e + 2;
        } else {
            *o++ = *s++;
        }
    }
    *o = 0;
}
/* kind: 0 a tune, 1 the string line or the answers, 2 a riff, 3 a bass line */
static int line_check(const song_t *S, const char *nm, const char *src, const harm_t *H, int kind, int bars)
{
    static char buf[6000];
    const char *s = buf;
    int bad = 0, bar = 0, at_ = 0, last = -1, lo = 127, hi = 0, notes = 0;
    unfold(buf, src);
    while (1) {
        int nt = -1, len = 0, rest = 0, hold = 0, dead = 0, root, q, iv;
        uint16_t sc;
        if (*s == '|' || !*s) {
            if (!*s && at_ == 0 && bar == bars)  /* (a bar line at the very end) */
                break;
            if (at_ != 16)
                FAULT("%d steps", at_);
            at_ = 0;
            bar++;
            if (!*s)
                break;
            s++;
            continue;
        }
        if (bar >= bars) {
            FAULT("too many bars");
            break;
        }
        root = H->root[(2 * bar + (at_ >= 8)) & 15], q = H->q[(2 * bar + (at_ >= 8)) & 15];
        sc = rot12(QUAL[q].scale, root);
        if (*s == '-')
            rest = 1, s++;
        else if (*s == '=')
            hold = 1, s++;
        else if (*s == 'x')
            dead = 1, s++;
        else
            nt = rd_note(&s);
        if (*s != ':') {
            FAULT("no length at '%.12s'", s);
            return bad;
        }
        s++;
        while (*s >= '0' && *s <= '9')
            len = len * 10 + (*s++ - '0');
        if (*s == '~' || *s == '>' || *s == '\'')
            s++;
        if (*s == ' ')
            s++;
        if (!len)
            FAULT("a note of no length");
        if (hold && last >= 0) {                 /* (a note held into another chord has to fit there too) */
            iv = ((last - root) % 12 + 12) % 12;
            if (!(sc >> (last % 12) & 1u) || (iv == 5 && QUAL[q].third == 4 && len > 4))
                FAULT("%s held into %s%s", EN_NOTE_NAME[last % 12], EN_NOTE_NAME[root], QUAL[q].suf);
        }
        if (nt >= 0) {
            const char *nq = *s == '|' ? s + 1 : s;
            int after = *nq >= 'a' && *nq <= 'g' ? rd_note(&nq) - nt : 99, leans = after >= -2 && after <= 2 && after != 0;
            int strong = at_ % 8 == 0 && len >= 4 && !leans, long_ = len >= 6, pass = len <= 2 && (leans || (last >= 0 && nt - last <= 2 && last - nt <= 2));
            int push = (at_ % 8 >= 5 && at_ + len <= 16) || (kind == 2 && len <= 2 && QUAL[q].third == 3 && ((nt - root) % 12 + 12) % 12 == 6);   /* (on the way to the next chord; or the blue fifth of a riff) */
            iv = ((nt - root) % 12 + 12) % 12;
            notes++;
            lo = nt < lo ? nt : lo;
            hi = nt > hi ? nt : hi;
            if (kind != 2 && kind != 3 && !(sc >> (nt % 12) & 1u) && !pass)
                FAULT("%s%d outside %s%s (step %d)", EN_NOTE_NAME[nt % 12], nt / 12 - 1, EN_NOTE_NAME[root], QUAL[q].suf, at_);
            if ((kind == 2 || kind == 3) && !(sc >> (nt % 12) & 1u) && !pass && !push)
                FAULT("%s%d outside %s%s (step %d)", EN_NOTE_NAME[nt % 12], nt / 12 - 1, EN_NOTE_NAME[root], QUAL[q].suf, at_);
            if (kind < 2 && iv == 5 && QUAL[q].third == 4 && (strong || long_))
                FAULT("the fourth held over %s%s", EN_NOTE_NAME[root], QUAL[q].suf);
            if (kind < 2 && (iv == 8 || iv == 1) && (strong || long_))
                FAULT("a flat %s held over %s%s", iv == 8 ? "sixth" : "second", EN_NOTE_NAME[root], QUAL[q].suf);
            if (kind >= 2 && (at_ == 0 || (at_ == 8 && H->root[2 * bar] != H->root[2 * bar + 1])) && iv != 0)
                FAULT("begins on %s over %s%s", EN_NOTE_NAME[nt % 12], EN_NOTE_NAME[root], QUAL[q].suf);
            if (last >= 0 && (nt - last > 12 || last - nt > (kind == 3 && at_ == 0 ? 14 : 12)))
                FAULT("a leap of %d", nt - last);
            last = nt;
        }
        if (rest && kind != 1)
            last = -1;
        if (dead)
            notes++;
        at_ += len;
    }
    if (bar != bars)
        FAULT("%d bars, not %d", bar, bars);
    if (notes > MEL_N)
        FAULT("%d notes, too many", notes);
    bar = 0;
    if (notes && kind == 0 && (lo < 60 || hi > 88 || hi - lo > 24))
        FAULT("range %d..%d", lo, hi);
    if (notes && kind == 1 && (lo < 57 || hi > 88))
        FAULT("range %d..%d", lo, hi);
    if (notes && kind >= 2 && (lo < 28 || hi > 53))
        FAULT("range %d..%d", lo, hi);
    if (shown && notes)
        printf("  %-20s %-8s %s%d .. %s%d, %d notes\n", S->name, nm, EN_NOTE_NAME[lo % 12], lo / 12 - 1, EN_NOTE_NAME[hi % 12], hi / 12 - 1, notes);
    return bad;
}
static int fig_check(const song_t *S, const char *nm, const char *f, const char *ok)
{
    int bad = 0, bar = 0, n = (int)strlen(f), i;
    if (n != 16 && n != 32 && n != 64)
        FAULT("%d characters", n);
    for (i = 0; i < n; i++)
        if (f[i] != '.' && !strchr(ok, f[i]))
            FAULT("'%c'", f[i]);
    return bad;
}
int en_check_songs(int verbose)
{
    static const char *const TN[T_N] = {"theme", "bridge", "solo", "strings", "answers", "riff", "bass", "bass B", "solo 2"}, *const HN[H_N] = {"chords", "chords B", "chords R"};
    static const uint8_t TH[T_N] = {H_A, H_B, H_A, H_A, H_A, H_R, H_A, H_B, H_A}, TK[T_N] = {0, 0, 0, 1, 1, 2, 3, 3, 0};
    int i, j, k, bad = 0;
    shown = verbose;
    for (i = 0; i < SONG_N; i++) {
        const song_t *S = &SONGS[i];
        const groove_t *G = &S->g;
        harm_t H[H_N];
        for (k = 0; k < H_N; k++) {
            const char *nm = HN[k];
            int bar = 0;
            if ((j = harm_read(&H[k], S->harm[k], 0)) != 0)
                FAULT("%d chords it does not know", j);
            if (H[k].bars != (k == H_R ? 4 : 8))
                FAULT("%d bars", H[k].bars);
        }
        for (k = 0; k < T_N; k++)
            bad += line_check(S, TN[k], S->tune[k], &H[TH[k]], TK[k], k == T_RIFF ? 4 : 8);
        for (k = 0; k < 2; k++) {
            const char *nm = k ? "hits B" : "hits";
            int bar;
            for (bar = 0; bar < 8; bar++)
                if (strlen(S->hit[k]) != 135 || (bar < 7 && S->hit[k][bar * 17 + 16] != '|'))
                    FAULT("%d characters", (int)strlen(S->hit[k]));
            for (bar = 0, j = 0; S->hit[k][j]; j++)
                if (!strchr(".|BbFHW", S->hit[k][j]))
                    FAULT("'%c'", S->hit[k][j]);
        }
        bad += fig_check(S, "kick", G->k, "Xxo") + fig_check(S, "snare", G->s, "Ssg") + fig_check(S, "hats", G->h, "Hhiop") + fig_check(S, "congas", G->c, "CcDdLm");
        bad += fig_check(S, "shaker", G->p, "SsTtBb") + fig_check(S, "guitar 1", G->g[0], "CcHhXx") + fig_check(S, "guitar 2", G->g[1], "CcHhXx");
        bad += fig_check(S, "pedal", G->w, "0123456789") + fig_check(S, "clavinet 1", G->v[0], "0135789cx") + fig_check(S, "clavinet 2", G->v[1], "0135789cx") + fig_check(S, "piano", G->e, "HhSs");
        for (k = 0; k < 3; k++)
            if (!(S->can >> S->who[k] & 1u) || S->who[0] == S->who[1])
                printf("FAULT %s: who plays it\n", S->name), bad++;
    }
    for (i = 0; i < QUAL_N; i++)                 /* the shapes: in the scale, rising, with the third or what stands for it */
        for (k = 0; k < 5; k++) {
            const uint8_t *s = k < 3 ? QUAL[i].g[k] : QUAL[i].p[k - 3];
            int th = 0, prev = -1;
            for (j = 0; j < 4; j++) {
                if (s[j] == NO)
                    continue;
                if (!(QUAL[i].scale >> (s[j] % 12) & 1u) || s[j] <= prev)
                    printf("FAULT chord %s, shape %d, note %d\n", QUAL[i].suf, k, j), bad++;
                prev = s[j];
                th |= s[j] % 12 == QUAL[i].third || s[j] % 12 == 2;
            }
            if (!th)
                printf("FAULT chord %s, shape %d: no third\n", QUAL[i].suf, k), bad++;
        }
    for (i = 0; i < NFILL; i++)
        if (strlen(FILL[i]) != 16)
            printf("FAULT fill %d\n", i), bad++;
    for (i = 0; i < NTURN; i++)
        if (strlen(TURN[i]) != 16)
            printf("FAULT turn %d\n", i), bad++;
    for (i = 0; i < PL_N; i++)                   /* a plan: four or eight bars, a tune and somebody to play it */
        for (k = 0; k < PARTS && PLANS[i].p[k].bars; k++) {
            const part_t *p = &PLANS[i].p[k];
            if ((p->bars != 4 && p->bars != 8) || (p->mel == M_RIFF && p->bars != 4) || ((p->mel == M_NONE || p->mel == M_RIFF) != (p->who == NOB)))
                printf("FAULT plan %s, part %d\n", PLANS[i].name, k + 1), bad++;
        }
    return bad;
}
#endif

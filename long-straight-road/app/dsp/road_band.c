/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LONG STRAIGHT ROAD: ashtonwallen, 2026 */
/* The arranger (included by road.c): it takes a written piece and a plan (road_songs.c), stretches the plan to the
 * length asked for, and writes the players' parts a bar at a time into the schedule. Inside a part something small
 * moves every eight bars too: the tune plays and rests, the guitar's figure changes, the harmony moves and comes
 * home. */

/* ------------------------------------------------------------- reading --- */
static int rd_note(const char **s)               /* "f#4", "bb3" -> a MIDI note */
{
    static const int8_t PC[7] = {9, 11, 0, 2, 4, 5, 7};
    const char *p = *s;
    int n = PC[(*p - 'a') & 7 ? (*p - 'a') % 7 : 0];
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
    default: return 0x5ADu;                      /* 0 2 3 5 7 8 10 */
    }
}
static uint16_t rot12(uint16_t m, int r)         /* a mask over r, as pitch classes */
{
    uint32_t x = (uint32_t)m << ((r % 12 + 12) % 12);
    return (uint16_t)((x | x >> 12) & 0xFFFu);
}

/* a tune: its notes, in sixteenths from the start of its eight bars */
#define MEL_N 44
typedef struct {
    uint8_t at, len, note;
} mn_t;
typedef struct {
    mn_t n[MEL_N];
    int k;
} mel_t;
static void mel_read(mel_t *m, const char *s, int tr)
{
    int at = 0;
    m->k = 0;
    while (*s) {
        int nt = -1, hold = 0, len = 0;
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
        if (hold && m->k)
            m->n[m->k - 1].len = (uint8_t)(m->n[m->k - 1].len + len);
        else if (nt >= 0 && m->k < MEL_N) {
            m->n[m->k].at = (uint8_t)at;
            m->n[m->k].len = (uint8_t)len;
            m->n[m->k++].note = (uint8_t)(nt + tr);
        }
        at += len;
    }
}

/* --------------------------------------------------------------- piece --- */
typedef struct {
    int root, bass;                              /* pitch classes */
    uint16_t pcs, scale;
    uint8_t g[6], lo[4], hi[4];
} chord_t;
static struct {
    const song_t *S;
    const plan_t *P;
    int tr, half;                                /* moved from the written key; the beat: 0 motorik, 1 half, 2 none */
    chord_t ch[5];
    int nch;
    int part, unit, bar, gbar;                   /* which part, which eight bars of it, the bar of those; bars in all */
    int leads, tunes;                            /* how many times each home tune has been played */
    int last_chord, units_done, units_all, mv;
    uint8_t chime_was;
} pc;
static mel_t m_lead, m_tune;
static int lead_on_unit, tune_on_unit, harm_on, harm_from, cut_from, cut_at, long_notes, tune_low, tune_cut, tune_harm;
static int last_song = -1, last_plan = -1, force_song = -1, force_plan = -1;

static void chords_read(void)
{
    int i;
    for (pc.nch = 0; pc.nch < 5 && pc.S->ch[pc.nch].name; pc.nch++) {
        const schord_t *c = &pc.S->ch[pc.nch];
        chord_t *o = &pc.ch[pc.nch];
        const char *p = c->root;
        o->root = (rd_note(&p) + pc.tr + 24) % 12;
        p = c->bass;
        o->bass = (rd_note(&p) + pc.tr + 24) % 12;
        o->scale = rot12(mode_mask(c->mode), o->root);
        rd_shape(c->gtr, o->g, 6, pc.tr);
        rd_shape(c->lo, o->lo, 4, pc.tr);
        rd_shape(c->hi, o->hi, 4, pc.tr);
        o->pcs = (uint16_t)(1u << o->root);
        for (i = 0; i < 4; i++)
            o->pcs |= (uint16_t)(1u << o->hi[i] % 12 | 1u << o->lo[i] % 12);
    }
}
/* a degree of the chord's scale over a note (a pitch class placed at base): '1'..'9', a b c; o u below */
static int degree(char c, int base, uint16_t scale)
{
    int d, oct = 0, n = base;
    if (c == 'o')
        d = 5, oct = -12;
    else if (c == 'u')
        d = 7, oct = -12;
    else if (c >= '1' && c <= '9')
        d = c - '0';
    else
        d = c - 'a' + 10;
    while (d > 7)
        d -= 7, oct += 12;
    while (--d > 0)
        do
            n++;
        while (!(scale >> (n % 12) & 1u));
    return n + oct;
}

/* inside a part (moves): see below */
enum { MV_FIG, MV_ORGAN, MV_TAMB, MV_REST, MV_SEQ, MV_BASS, MV_N };
static void new_piece(void)
{
    const style_t *y = sty(style_i);
    int ns = 0, np = 0, i, fixed = 0, var = 0, want, plan, song, more;
    float f, acc = 0.0f;
    en_track_no = en_track_no + 1u;
    trng = en_track_rand(en_seed_base, en_track_no);
    while (ns < 5 && y->song[ns] != XX)
        ns++;
    while (np < 4 && y->plan[np] != XX)
        np++;
    i = tirand(ns);
    if (ns > 1 && y->song[i] == last_song)       /* never the same piece twice running */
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
    pc.half = plan == PL_HALF || plan == PL_HALF2 ? 1 : plan == PL_STILL || plan == PL_STILL2 ? 2 : 0;
    pc.tr = tirand(5) - 2;                       /* a capo up to two frets, or tuned down as far */
    chords_read();
    kit_i = y->kit;
    bass_i = y->bass;
    tune_i = y->tune;
    seq_w = y->seq == SQ_SAW ? W_SAW : W_PUL;
    trimg = fm_db2lin((float)y->trim * 0.1f);
    dirty = 1;
    /* the plan stretched to about the length asked for: the short parts (starts, ends, the bars before a lift) keep
     * theirs, the rest share what is left */
    for (en_nsc = 0; en_nsc < PARTS && pc.P->p[en_nsc].u; en_nsc++) {
        const part_t *p = &pc.P->p[en_nsc];
        if (p->sec == S_START || p->sec == S_OUT || (p->fl & X_PREP))
            fixed += p->u;
        else
            var += p->u;
    }
    want = (int)((float)LEN_MIN[par[P_LENGTH]] * (float)par[P_TEMPO] * (1.0f / 32.0f) * (0.92f + 0.03f * (float)tirand(6)) + 0.5f);
    f = (float)(want - fixed) / (float)(var ? var : 1);
    f = fm_clampf(f, 0.5f, 4.0f);
    more = f > 3.0f ? 4 : f > 2.2f ? 2 : 0;      /* (no part longer than four eights, unless Length asks for it) */
    pc.units_all = 0;
    for (i = 0; i < en_nsc; i++) {
        const part_t *p = &pc.P->p[i];
        int u = p->u;
        if (!(p->sec == S_START || p->sec == S_OUT || (p->fl & X_PREP))) {
            /* (never all the same length; the plain road a little shorter than the tunes) */
            acc += (float)p->u * f * (0.75f + 0.15f * (float)tirand(4)) * (p->sec == S_ROAD ? 0.88f : 1.08f);
            u = (int)(acc + 0.5f);
            if (u < 1)
                u = 1;
            if (u > (p->sec == S_OPEN ? 3 : 4) + more)
                u = (p->sec == S_OPEN ? 3 : 4) + more;
            acc = fm_minf(acc - (float)u, 1.5f);
        } else if (f > 2.6f && !(p->fl & X_PREP)) {
            u *= 2;
        }
        en_sckind[i] = p->sec;
        en_sclen[i] = (uint8_t)u;
        pc.units_all += u;
    }
    pc.part = pc.unit = pc.bar = pc.gbar = pc.units_done = 0;
    pc.leads = pc.tunes = 0;
    pc.last_chord = -1;
    pc.mv = tirand(MV_N);
    en_song = (uint8_t)song;
    en_key = (uint8_t)((pc.S->key + pc.tr + 12) % 12);
    en_minor = pc.S->minor;
    en_half = (uint8_t)pc.half;
    en_bpm = (uint8_t)par[P_TEMPO];
    en_phase = PH_BODY;
    en_section = S_START;
    en_sc = 0;
    en_pos = 0;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_track_len_ms = (uint32_t)((float)pc.units_all * 8.0f * 240000.0f / (float)par[P_TEMPO]) + 6000u;
    for (i = 0; i < NLY; i++)
        en_layer[i] = 0;
    lg[LY_ORGAN] = lg[LY_SEQ] = lg[LY_CHIME] = 0.0f;
    beat_x = 0.0f;
    jump = 0;
    step_len = EN_SR * 15.0f / (float)par[P_TEMPO];
    echo_time();
    rot_t = 0.75f;
    seq_cut = seq_cutt = 0.16f;
    org_open = org_opent = 0.3f;
    chop_t = 1.0f;
    en_tracks_played++;
}

/* ------------------------------------------------------- the eight bars --- */
/* what the players do for the next eight bars: the part's own instructions, thinned by Layers and Tunes, and the
 * small moves inside a long part */
static struct {
    part_t p;
    int hm;                                      /* the harmony: 0 home, 1 moving, 2 lifted */
    int dr, bs, ch, og, sq, ld, tn;
    int fig, bfig, qfig, last, prep, first;      /* last, first: of the part */
    int alt, tamb;                               /* the guitar's other figure; a tambourine on the beat */
} un;

/* inside a part each eight bars one more small thing happens: the guitar changes its figure or rests, the organ or
 * the sequencer slips in underneath, a tambourine joins, the bass takes its other pattern */
static int move_fits(int m, int i, int len)
{
    switch (m) {
    case MV_FIG: return un.ch == GA || un.ch == GB;
    case MV_ORGAN: return !un.og && par[P_LAYERS] >= 35;
    case MV_TAMB: return un.dr >= DB && !un.tamb && pc.half == 0;
    case MV_REST: return un.ch && (un.og || un.sq) && i < len - 1;
    case MV_SEQ: return !un.sq && par[P_LAYERS] >= 50;
    default: return un.bs == BP;
    }
}
static void moves(int u, int len)
{
    int i, k, m = pc.mv + pc.part * 2;
    for (i = 1; i <= u; i++) {
        if (i % 4 == 3)                          /* (the harmony moves in these) */
            continue;
        for (k = 0, m++; k < MV_N && !move_fits(m % MV_N, i, len); k++)
            m++;
        if (k == MV_N)
            return;
        k = m % MV_N;
        if (k == MV_ORGAN)                       /* these stay once they are in */
            un.og = OL;
        else if (k == MV_SEQ)
            un.sq = Q1;
        else if (k == MV_TAMB)
            un.tamb = 1;
        else if (i == u) {                       /* these are for the eight bars */
            if (k == MV_FIG)
                un.alt = 1;
            else if (k == MV_REST)
                un.ch = G0;
            else
                un.bs = BV;
        }
    }
}

static int tunes_level(void) { int t = par[P_TUNES]; return t == 0 ? 0 : t < 35 ? 1 : t < 78 ? 2 : 3; }

static void unit_plan(void)
{
    const part_t *p = &pc.P->p[pc.part];
    const song_t *S = pc.S;
    int u = pc.unit, tl = tunes_level(), len = en_sclen[pc.part], both, keep;
    un.p = *p;
    un.dr = p->dr, un.bs = p->bs, un.ch = p->ch, un.og = p->og, un.sq = p->sq, un.ld = p->ld, un.tn = p->tn;
    un.first = u == 0;
    un.last = u >= len - 1 && !en_hold_on;
    un.prep = (p->fl & X_PREP) && un.last;
    un.alt = un.tamb = 0;
    un.hm = p->hm == HM_HOME ? (u % 4 == 3) : p->hm == HM_MOVE ? 1 : p->hm == HM_LIFT ? 2 : un.ld == LN && !un.tn ? u >> 1 & 1 : u & 1;
    if (p->sec == S_ROAD || p->sec == S_TUNE || p->sec == S_OPEN)
        moves(u, len);
    /* Layers: with it low, only the players the plan leans on; with it high, the organ fills the gaps */
    if (par[P_LAYERS] < 50) {
        int room = par[P_LAYERS] < 25 ? 1 : 2, k;
        static const uint8_t ORDER[3][3] = {{0, 2, 1}, {1, 0, 2}, {2, 1, 0}};
        for (k = 0; k < 3; k++) {
            int w = ORDER[pc.P->lead % 3][k];
            int *l = w == 0 ? &un.ch : w == 1 ? &un.og : &un.sq;
            if (*l && room-- <= 0)
                *l = 0;
        }
    } else if (par[P_LAYERS] > 80 && p->sec != S_START && p->sec != S_OUT) {
        if (!un.og)
            un.og = OL;
        else if (!un.ch)
            un.ch = GA;
    }
    /* the two tunes: in turn when both are about; the lead's home tune returns a little different each time */
    both = un.tn && (un.ld == LN || un.ld == LL || un.ld == LH);
    lead_on_unit = tune_on_unit = harm_on = 0;
    harm_from = cut_from = long_notes = 0;
    tune_low = tune_harm = 0;
    cut_at = tune_cut = 128;
    if (un.ld == LN)
        lead_on_unit = tl >= 3 || (tl == 2 ? u % 2 == 0 : u % 4 == 0);
    else if (un.ld == LL)
        lead_on_unit = tl >= 2 ? u % 4 != 3 || tl == 3 : u % 2 == 0;
    else if (un.ld == LH)
        lead_on_unit = u % 4 != 2 || tl == 3;
    if (un.tn == TN)
        tune_on_unit = tl >= 3 ? u % 2 == 0 || un.hm != 1 : tl == 2 ? u % 2 == 0 : u % 4 == 0;
    else if (un.tn == TL)
        tune_on_unit = u % 4 != 3 || tl == 3;
    if (both) {
        int t = p->hm == HM_TWO ? u % 2 == 0 : u % 2 == 1;
        lead_on_unit = !t;
        tune_on_unit = t;
    }
    if (un.ld == LD)                             /* long notes, and a rest from them now and then */
        lead_on_unit = u % 4 != 3;
    if (tl == 0)
        lead_on_unit = tune_on_unit = 0;
    if (tune_on_unit && un.hm == 1)              /* (the tune has no line over the moving chords) */
        un.hm = 0;
    if (lead_on_unit && un.ld != LD) {
        mel_read(&m_lead, S->lead[un.hm], pc.tr);
        if (un.ld == LH) {
            harm_on = u % 2 == 1 || len < 2;
        } else {
            switch (un.hm == 0 ? pc.leads++ % 6 : 6) {
            case 1: harm_on = 1, harm_from = 64; break;   /* the second half in harmony */
            case 2: long_notes = 1; break;       /* only each bar's first note, held: the line from further off */
            case 3: cut_at = 64; break;          /* the first half: the rest of the band answers */
            case 4: harm_on = 1; break;
            case 5: cut_from = 64; break;        /* the second half only */
            default: break;
            }
        }
    }
    if (tune_on_unit) {
        mel_read(&m_tune, S->tune[un.hm == 2], pc.tr);
        if (un.hm == 2) {
            tune_harm = u & 1 && !lead_on_unit;  /* lifted, the second time: a guitar under it */
        } else {
            int k = pc.tunes++ & 3;
            if (k == 1)
                tune_low = 1;                    /* an octave down */
            else if (k == 3)
                tune_cut = 64;                   /* the first half only */
        }
    }
    /* the figures */
    un.fig = un.ch == GB ? S->fb : un.ch == GH ? S->fh : un.ch == GT ? (u & 1 ? S->fb : S->fa) : S->fa;
    if (un.alt)
        un.fig = un.ch == GA ? S->fb : S->fa;
    un.qfig = (un.sq == Q3 || (u % 4 >= 2)) ? S->qb : S->qa;
    un.bfig = un.bs == BL ? B_LONG : un.bs == BO ? B_LIFT : un.bs == BV ? S->bb : u % 4 == 3 ? S->bb : S->ba;
    if (un.bs == BP || un.bs == BV || un.bs == BO) {
        int slow = un.bfig == B_HALF || un.bfig == B_SONG || un.bfig == B_LONG || un.bfig == B_FIFTH;
        if (pc.half == 0 && slow)
            un.bfig = un.bs == BV ? B_TOP : B_PULSE;
        else if (pc.half == 1 && !slow)
            un.bfig = un.bs == BP ? B_HALF : B_SONG;
        else if (pc.half == 2)
            un.bfig = B_FIFTH;
    }
    if (pc.half && un.og == OR)
        un.og = OL;
    /* the layers in and out, each at its own pace; the filter and the swell pedal */
    keep = p->sec == S_START && pc.part == 0;
    lgt[LY_CHIME] = un.ch ? 1.0f : 0.0f;
    lgt[LY_ORGAN] = un.og ? 1.0f : 0.0f;
    lgt[LY_SEQ] = un.sq ? 1.0f : 0.0f;
    lgk[LY_CHIME] = 1.0f / (step_len * (keep ? 4.0f : 24.0f));
    lgk[LY_ORGAN] = 1.0f / (step_len * (keep ? 10.0f : un.p.sec == S_LIFT ? 4.0f : 30.0f));
    lgk[LY_SEQ] = 1.0f / (step_len * (keep ? 10.0f : 30.0f));
    seq_cutt = un.sq == Q3 ? 0.74f : un.sq == Q2 ? 0.34f + 0.30f * (float)(u + 1) / (float)len : un.sq == Q1 ? 0.18f : seq_cutt;
    org_opent = un.og == OH ? (p->sec == S_LIFT ? 0.85f : 0.58f) : un.og == OR ? 0.50f : 0.36f;
    rot_t = p->sec == S_LIFT ? 5.9f : 0.75f;
    en_layer[LY_DRUMS] = un.dr != D0;
    en_layer[LY_BASS] = un.bs != B0;
    en_layer[LY_CHIME] = un.ch != G0;
    en_layer[LY_ORGAN] = un.og != O0;
    en_layer[LY_SEQ] = un.sq != Q0;
    en_layer[LY_LEAD] = (uint8_t)lead_on_unit;
    en_layer[LY_TUNE] = (uint8_t)tune_on_unit;
    en_layer[LY_RIDE] = un.dr == DR;
}

/* --------------------------------------------------------------- a bar --- */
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
static int chord_at(int bar) { return pc.S->harm[un.hm][bar & 7] - '0'; }

static void drum(int step, int c, float v)
{
    ev_t *e = ev_new(E_DRUM, at(step));
    if (!e)
        return;
    e->a = (uint8_t)c;
    e->vel = v;
    note_dbg(step, c, v, R_DRUM, 1);
}
/* the beat. Motorik: the kick on every eighth the snare leaves free, the snare on two and four, the hats straight; at
 * most an open hat at the end of eight bars. Half speed: the snare on three */
static void drums_bar(void)
{
    static const char *const KICK[4] = {"x.x...x.x.x...x.", "x.x...x.x.....x.", "x.x.....x.x.....", "x.......x.....x."};
    static const char *const KICKH[2] = {"x.........x.....", "x.....x...x....."};
    int s, b = pc.bar, d = un.dr, turn = b == 7, lead_in = un.prep && b == 7, soft = kit_i == KT_SOFT;
    const char *k;
    if (d == D0)
        return;
    if (pc.half == 1) {
        k = KICKH[b & 1];
        for (s = 0; s < 16; s++) {
            if (d >= DB && k[s] == 'x')
                drum(s, 'K', s ? 0.78f : 0.95f);
            else if (d == DK && s == 0)
                drum(s, 'K', 0.85f);
            if (s == 8 && d >= DB)
                drum(s, 'S', 0.90f);
            if (d == DR) {
                if (!(s & 3))
                    drum(s, 'r', s & 7 ? 0.55f : 0.75f);
                if (s == 8)
                    drum(s, 'h', 0.45f);
            } else if (!(s & 1) && (d != DH || !(s & 3))) {
                drum(s, turn && s == 14 && d >= DB ? 'o' : 'h', !(s & 3) ? 0.62f : 0.34f);
            }
        }
        if (lead_in) {
            drum(12, 'S', 0.50f);
            drum(14, 'S', 0.68f);
        }
        return;
    }
    k = KICK[pc.part == 0 ? 2 : (pc.S->key + (soft ? 2 : 0)) % 3];
    for (s = 0; s < 16; s += 2) {
        if (d >= DB) {
            if (k[s] == 'x')
                drum(s, 'K', s == 0 ? 0.98f : s == 8 ? 0.94f : 0.80f);
            if (s == 4 || s == 12)
                drum(s, 'S', s == 4 ? 0.90f : 0.95f);
        } else if (d == DK && !(s & 3)) {
            drum(s, 'K', s ? 0.74f : 0.86f);
        }
        if (d == DR) {
            drum(s, 'r', !(s & 3) ? 0.82f : 0.50f);
            if (s == 4 || s == 12)
                drum(s, 'h', 0.45f);
        } else {
            int open = (turn && s == 14 && d >= DB && !lead_in) || (d == DO && (s == 6 || s == 14));
            drum(s, open ? 'o' : 'h', !(s & 3) ? 0.74f : open ? 0.52f : 0.50f);
        }
        if (d == DO || un.tamb || (soft && d >= DB))
            drum(s, 't', s == 4 || s == 12 ? 0.9f : 0.42f);
    }
    if (lead_in) {                               /* into a lift: a plain push on the snare */
        drum(10, 'S', 0.42f);
        drum(14, 'S', 0.66f);
        drum(15, 'S', 0.52f);
    }
}

static void bass_bar(const chord_t *c, const chord_t *nx)
{
    const char *f = BFIG[un.prep && pc.bar >= 4 ? B_LONG : un.bfig];
    int n = 0, s, base, pos;
    if (un.bs == B0)
        return;
    while (f[n])
        n++;
    base = 28 + (c->bass - 4 + 12) % 12;         /* E1 .. Eb2 */
    for (s = 0; s < 16; s++) {
        char x;
        int len = 1, nt;
        ev_t *e;
        pos = (pc.bar * 16 + s) % n;
        x = f[pos];
        if (x == '.' || x == '-')
            continue;
        while (s + len < 16 && f[(pos + len) % n] == '-')
            len++;
        if (len == 1)
            len = 2;
        nt = degree(x, base, c->scale);
        if (nx != c && !un.prep && pc.half == 0 && s >= 14 && un.bs != BO) {   /* the chord about to change: a step towards it */
            int nb = 28 + (nx->bass - 4 + 12) % 12;
            if (nb - base > 6)
                nb -= 12;
            else if (base - nb > 6)
                nb += 12;
            if (nb > base + 2)
                nt = degree('2', base, c->scale);
            else if (nb < base - 2)
                nt = degree('u', base, c->scale);
        }
        e = ev_new(E_BASS, at(s));
        if (!e)
            return;
        e->note[0] = (uint8_t)nt;
        e->vel = s == 0 ? 0.92f : !(s & 3) ? 0.80f : 0.70f;
        e->gate = (int32_t)((float)len * step_len * (len > 2 ? 0.96f : 0.80f));
        note_dbg(s, nt, e->vel, R_BASS, len);
    }
}

static void strum(const chord_t *c, int s, float vel, int from, float gapms)
{
    int k;
    for (k = from; k < 6; k++) {
        ev_t *e = ev_new(E_STRING, at(s) + (int32_t)((float)(k - from) * gapms * 0.001f * EN_SR));
        if (!e)
            return;
        e->a = (uint8_t)k;
        e->note[0] = c->g[k];
        e->vel = vel * (0.80f + 0.05f * (float)(k - from));
        note_dbg(s, c->g[k], e->vel, R_CHIME, 4);
    }
}
static void chime_bar(const chord_t *c, int changed)
{
    const char *f = FIG[un.fig];
    int n = 0, s, k;
    if (!un.ch) {
        if (pc.chime_was) {                      /* the guitar stops: the strings ring out */
            ev_t *e = ev_new(E_SILENCE, 0);
            if (e)
                e->a = 1;
        }
        pc.chime_was = 0;
        return;
    }
    pc.chime_was = 1;
    while (f[n])
        n++;
    if (changed) {
        ev_t *e = ev_new(E_SILENCE, 0);
        if (e)
            for (k = 0; k < 6; k++)
                e->note[k] = c->g[k];
    }
    for (s = 0; s < 16; s++) {
        char x = f[(pc.bar * 16 + s) % n];
        float v = (s == 0 ? 0.74f : !(s & 7) ? 0.68f : !(s & 3) ? 0.62f : 0.54f) * (0.55f + 0.45f * lg[LY_CHIME]);
        int a = -1, b = -1;
        ev_t *e;
        if (x == '.')
            continue;
        v *= 0.96f + 0.08f * frand();
        if (x == 'x') {
            strum(c, s, v * 0.66f, 1, 7.0f);
            continue;
        }
        if (x >= '0' && x <= '5')
            a = x - '0';
        else
            a = 'E' - x, b = a + 1, v *= 0.84f;  /* A: strings 4 and 5, B: 3 and 4, C: 2 and 3 */
        for (k = 0; k < 2; k++) {
            int st = k ? b : a;
            if (st < 0 || st > 5)
                continue;
            e = ev_new(E_STRING, at(s));
            if (!e)
                return;
            e->a = (uint8_t)st;
            e->note[0] = c->g[st];
            e->vel = v;
            note_dbg(s, c->g[st], v, R_CHIME, 2);
        }
    }
}

static void organ_bar(const chord_t *c, int changed)
{
    const uint8_t *nt = un.og == OH ? c->hi : c->lo;
    int s, k;
    static int was;
    if (!un.og) {
        if (lg[LY_ORGAN] < 0.06f) {
            ev_t *e = ev_new(E_ORGUP, 0);
            (void)e;
            was = 0;
            return;
        }
        nt = c->lo;                              /* (fading out, it still follows the chords) */
    }
    if (changed || pc.bar == 0 || was != un.og) {
        ev_t *e = ev_new(E_ORGAN, 0);
        if (e)
            for (k = 0; k < 4; k++) {
                e->note[k] = nt[k];
                note_dbg(0, nt[k], 0.5f, R_ORGAN, 16);
            }
    }
    was = un.og ? un.og : was;
    if (un.og == OR || (un.og == OL && pc.S->of != O_HOLD && pc.half == 0 && pc.unit % 2 == 1)) {
        const char *f = OFIG[un.og == OR && pc.S->of == O_HOLD ? O_PULSE : pc.S->of];
        for (s = 0; s < 16; s++) {
            ev_t *e = ev_new(E_CHOP, at(s));
            if (!e)
                return;
            e->vel = f[s] == 'x' ? 1.0f : 0.42f;
            if (f[s] != 'x' && s && f[s - 1] == 'x')
                e->vel = 0.66f;
        }
    } else {
        ev_t *e = ev_new(E_CHOP, 0);
        if (e)
            e->vel = 1.0f;
    }
}

static void seq_bar(const chord_t *c)
{
    const char *f = QFIG[un.qfig];
    int n = 0, s, base;
    if (!un.sq && lg[LY_SEQ] < 0.04f)
        return;
    while (f[n])
        n++;
    base = 45 + (c->root - 9 + 12) % 12;         /* A2 .. G#3 */
    for (s = 0; s < 16; s++) {
        int pos = (pc.bar * 16 + s) % n, nt;
        ev_t *e;
        if (f[pos] == '.')
            continue;
        nt = degree(f[pos], base, c->scale);
        e = ev_new(E_SEQ, at(s));
        if (!e)
            return;
        e->note[0] = (uint8_t)nt;
        e->vel = !(s & 7) ? 0.90f : !(s & 3) ? 0.78f : 0.66f;
        e->gate = (int32_t)(step_len * (n == 16 && f[1] != '.' ? 0.62f : 1.15f));
        note_dbg(s, nt, e->vel, R_SEQ, 1);
    }
}

static int harmony(int note, const chord_t *c)   /* the second guitar: the chord tone a third or more below */
{
    int n;
    for (n = note - 3; n > note - 10; n--)
        if (c->pcs >> (n % 12) & 1u)
            return n;
    return note - 12;
}
static void line_bar(const mel_t *m, int type, const chord_t *c)
{
    int i, lo = pc.bar * 16, hi = lo + 16, lead = type == E_LEAD;
    for (i = 0; i < m->k; i++) {
        const mn_t *n = &m->n[i];
        int s = n->at - lo, len = n->len, leg;
        float v;
        ev_t *e;
        if (n->at < lo || n->at >= hi)
            continue;
        if (!lead && n->at >= tune_cut)
            continue;
        if (lead && (n->at >= cut_at || n->at < cut_from || (long_notes && s)))
            continue;
        if (lead && long_notes)
            len = 15;
        if (lead && n->at + len > cut_at)
            len = cut_at - n->at;
        leg = i + 1 < m->k && m->n[i + 1].at == n->at + n->len;
        v = (lead ? 0.80f : 0.78f) + (s == 0 ? 0.08f : 0.0f) + (len >= 12 ? 0.05f : 0.0f) + ((int)n->note - 76) * 0.004f;
        e = ev_new(type, at(s));
        if (!e)
            return;
        e->note[0] = (uint8_t)(n->note - (!lead && tune_low ? 12 : 0));
        e->vel = v;
        e->gate = (int32_t)((float)len * step_len * (leg ? 1.0f : 0.90f)) - (leg && !lead ? (int32_t)(0.012f * EN_SR) : 0);
        note_dbg(s, e->note[0], v, lead ? R_LEAD : R_TUNE, len);
        if (((lead && harm_on && n->at >= harm_from) || (!lead && tune_harm)) && (e = ev_new(E_LEAD, at(s))) != 0) {
            e->a = 1;
            e->note[0] = (uint8_t)harmony(n->note, c);
            e->vel = v * 0.9f;
            e->gate = (int32_t)((float)len * step_len * (leg ? 1.0f : 0.90f));
            note_dbg(s, e->note[0], v, R_HARM, len);
        }
    }
}
static void drone_bar(const chord_t *c)          /* long notes: one each four bars, three bars long, from the chord */
{
    static const uint8_t PICK[8] = {3, 2, 3, 1, 2, 3, 0, 3};
    ev_t *e;
    int nt;
    if (pc.bar & 3)
        return;
    nt = c->hi[PICK[((pc.unit * 2) + (pc.bar >> 2)) & 7]];
    while (nt < 66)
        nt += 12;
    e = ev_new(E_LEAD, 0);
    if (!e)
        return;
    e->note[0] = (uint8_t)nt;
    e->vel = 0.66f;
    e->gate = (int32_t)(step_len * 46.0f);
    note_dbg(0, nt, e->vel, R_LEAD, 46);
}

/* the last chord: everyone on the one, and it rings */
static void last_chord(void)
{
    const chord_t *c = &pc.ch[0];
    ev_t *e;
    int k, chime = en_layer[LY_CHIME], organ = en_layer[LY_ORGAN], seq = en_layer[LY_SEQ];
    strum(c, 0, chime || (!organ && !seq) ? 0.62f : 0.42f, 0, pc.half ? 34.0f : 16.0f);
    if (organ || !chime) {
        lgt[LY_ORGAN] = 0.8f;
        lgk[LY_ORGAN] = 1.0f / (0.25f * EN_SR);
        org_opent = 0.34f;
        rot_t = 0.75f;
        e = ev_new(E_ORGAN, 0);
        if (e)
            for (k = 0; k < 4; k++)
                e->note[k] = c->lo[k];
        e = ev_new(E_ORGUP, (int32_t)(3.6f * EN_SR));
        (void)e;
    }
    e = ev_new(E_CHOP, 0);
    if (e)
        e->vel = 1.0f;
    e = ev_new(E_BASS, 0);
    if (e) {
        e->note[0] = (uint8_t)(28 + (c->bass - 4 + 12) % 12);
        e->vel = 0.85f;
        e->gate = (int32_t)(3.4f * EN_SR);
        note_dbg(0, e->note[0], e->vel, R_BASS, 32);
    }
    if (en_layer[LY_DRUMS] && pc.half != 2) {
        drum(0, 'K', 0.9f);
        drum(0, 'c', 0.34f);
    }
    lgt[LY_SEQ] = 0.0f;
    lgk[LY_SEQ] = 1.0f / (0.5f * EN_SR);
}

static void next_part(void)
{
    pc.units_done += pc.unit;
    pc.part++;
    pc.unit = 0;
}

static void compose(void)                        /* the next bar */
{
    const chord_t *c, *nx;
    int ci, ni, changed;
    if (par[P_TEMPO] != en_bpm) {                /* Tempo turned: from this bar */
        en_bpm = (uint8_t)par[P_TEMPO];
        step_len = EN_SR * 15.0f / (float)en_bpm;
        echo_time();
        en_track_len_ms = en_track_ms + (uint32_t)((float)(pc.units_all - pc.units_done - pc.unit) * 8.0f * 240000.0f / (float)en_bpm) + 6000u;
    }
    if (pc.bar == 8) {
        pc.bar = 0;
        pc.unit++;
        if (pc.unit >= en_sclen[pc.part] && !en_hold_on)
            next_part();
        else if (pc.unit >= en_sclen[pc.part])
            pc.unit = en_sclen[pc.part] > 1 ? pc.unit : pc.unit % 4;   /* held: it goes round */
    }
    if (jump) {                                  /* on to the next part */
        jump = 0;
        if (pc.gbar > 0) {
            pc.unit = en_sclen[pc.part];
            next_part();
            pc.bar = 0;
        }
    }
    beat_x = 0.0f;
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
        for (ci = 0; ci < NLY; ci++)
            en_layer[ci] = 0;
        ring_left = (int)(EN_SR * (pc.half ? 7.0f : 5.5f));
        return;
    }
    if (pc.bar == 0) {
        unit_plan();
        en_sc = (uint8_t)pc.part;
        en_section = pc.P->p[pc.part].sec;
#ifdef EN_HOST
        if (en_dbg_mark)
            en_dbg_mark(pc.gbar, pc.part, en_section, pc.unit, pc.P->name);
#endif
        if (un.first && (un.p.fl & X_CRASH))
            drum(0, 'c', 0.62f);
        else if (un.first && pc.part && un.dr >= DB && pc.P->p[pc.part - 1].dr < DB)
            drum(0, 'c', 0.34f);
    }
    {
        int done = pc.units_done + (pc.unit < en_sclen[pc.part] ? pc.unit : en_sclen[pc.part] - 1);
        en_pos = (uint16_t)((uint32_t)(done * 8 + pc.bar) * 65535u / (uint32_t)(pc.units_all * 8));
    }
    ci = chord_at(pc.bar);
    ni = pc.bar < 7 ? chord_at(pc.bar + 1) : ci;
    c = &pc.ch[ci];
    nx = &pc.ch[ni];
    changed = ci != pc.last_chord;
    pc.last_chord = ci;
    if (changed || pc.bar == 0) {
        ev_t *e = ev_new(E_CHORD, 0);
        if (e)
            e->pcs = c->pcs;
#ifdef EN_HOST
        if (en_dbg_chord)
            en_dbg_chord(pc.gbar, pc.S->ch[ci].name, c->root, c->pcs);
#endif
    }
    drums_bar();
    bass_bar(c, nx);
    chime_bar(c, changed);
    organ_bar(c, changed);
    seq_bar(c);
    if (lead_on_unit) {
        if (un.ld == LD)
            drone_bar(c);
        else
            line_bar(&m_lead, E_LEAD, c);
    }
    if (tune_on_unit)
        line_bar(&m_tune, E_TUNE, c);
    pc.bar++;
    pc.gbar++;
    bar_left += step_len * 16.0f;
}

/* ----------------------------------------------------------- the checks --- */
#ifdef EN_HOST
#include <stdio.h>
#include <string.h>
int en_map_now;
void en_force(int song, int map) { force_song = song, force_plan = map; }
int en_nmaps(void) { return PL_N; }
const char *en_map_name(int m) { return PLANS[(unsigned)m < PL_N ? m : 0].name; }
static int line_check(int si, const char *nm, const char *s, const char *harm, int verbose)
{
    const song_t *S = &SONGS[si];
    int bad = 0, bar = 0, at_ = 0, last = -1, lo = 127, hi = 0;
    while (1) {
        int nt = -1, len = 0, rest = 0, hold = 0, ci = harm[bar & 7] - '0';
        const schord_t *c = &S->ch[ci];
        const char *rp = c->root;
        uint16_t sc = rot12(mode_mask(c->mode), rd_note(&rp) % 12);
        int root = 0;
        rp = c->root;
        root = (rd_note(&rp) + 12) % 12;
        if (*s == '|' || !*s) {
            if (at_ != 16) {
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
            printf("FAULT %s %s bar %d: no length\n", S->name, nm, bar + 1);
            return bad + 1;
        }
        s++;
        while (*s >= '0' && *s <= '9')
            len = len * 10 + (*s++ - '0');
        if (*s == ' ')
            s++;
        if (nt >= 0) {
            int iv = ((nt - root) % 12 + 12) % 12, strong = (at_ & 7) == 0 && len >= 4;
            lo = nt < lo ? nt : lo;
            hi = nt > hi ? nt : hi;
            if (!(sc >> (nt % 12) & 1u)) {
                printf("FAULT %s %s bar %d: %s%d outside the scale of %s\n", S->name, nm, bar + 1, EN_NOTE_NAME[nt % 12], nt / 12 - 1, c->name);
                bad++;
            }
            if (iv == 5 && (c->mode == 'i' || c->mode == 'm') && (strong || len >= 8)) {
                printf("FAULT %s %s bar %d: the fourth held over %s\n", S->name, nm, bar + 1, c->name);
                bad++;
            }
            if (iv == 8 && len >= 8) {
                printf("FAULT %s %s bar %d: a flat sixth held over %s\n", S->name, nm, bar + 1, c->name);
                bad++;
            }
            if (last >= 0 && (nt - last > 12 || last - nt > 12)) {
                printf("FAULT %s %s bar %d: a leap of %d\n", S->name, nm, bar + 1, nt - last);
                bad++;
            }
            last = nt;
        }
        (void)rest, (void)hold;
        at_ += len;
    }
    if (bar != 8) {
        printf("FAULT %s %s: %d bars\n", S->name, nm, bar);
        bad++;
    }
    if (verbose)
        printf("  %-18s %-6s range %s%d .. %s%d\n", S->name, nm, EN_NOTE_NAME[lo % 12], lo / 12 - 1, EN_NOTE_NAME[hi % 12], hi / 12 - 1);
    return bad;
}
int en_check_songs(int verbose)
{
    int i, k, n, bad = 0;
    static const char *const LN_[3] = {"lead0", "lead1", "lead2"};
    for (i = 0; i < SONG_N; i++) {
        const song_t *S = &SONGS[i];
        for (k = 0; k < 3; k++)
            bad += line_check(i, LN_[k], S->lead[k], S->harm[k], verbose);
        bad += line_check(i, "tune0", S->tune[0], S->harm[0], verbose);
        bad += line_check(i, "tune2", S->tune[1], S->harm[2], verbose);
        for (k = 0; k < 5 && S->ch[k].name; k++) {
            const schord_t *c = &S->ch[k];
            const char *rp = c->root;
            int root = (rd_note(&rp) + 12) % 12, j;
            uint16_t sc = rot12(mode_mask(c->mode), root);
            uint8_t a[6];
            n = rd_shape(c->gtr, a, 6, 0);
            if (n != 6)
                printf("FAULT %s %s: %d strings\n", S->name, c->name, n), bad++;
            for (j = 0; j < n; j++) {
                if (!(sc >> (a[j] % 12) & 1u))
                    printf("FAULT %s %s: string %d outside\n", S->name, c->name, j), bad++;
                if (j && a[j] <= a[j - 1])
                    printf("FAULT %s %s: string %d not higher\n", S->name, c->name, j), bad++;
            }
            n = rd_shape(c->lo, a, 6, 0);
            for (j = 0; j < n; j++)
                if (!(sc >> (a[j] % 12) & 1u) || n != 4)
                    printf("FAULT %s %s: organ low %d\n", S->name, c->name, j), bad++;
            n = rd_shape(c->hi, a, 6, 0);
            for (j = 0; j < n; j++)
                if (!(sc >> (a[j] % 12) & 1u) || n != 4)
                    printf("FAULT %s %s: organ high %d\n", S->name, c->name, j), bad++;
        }
        for (k = 0; k < 3; k++) {
            int j;
            if (strlen(S->harm[k]) != 8)
                printf("FAULT %s harmony %d\n", S->name, k), bad++;
            for (j = 0; j < 8; j++)
                if (!S->ch[S->harm[k][j] - '0'].name)
                    printf("FAULT %s harmony %d: no chord\n", S->name, k), bad++;
        }
    }
    for (i = 0; i < F_N; i++)
        if (strlen(FIG[i]) % 16)
            printf("FAULT figure %d\n", i), bad++;
    for (i = 0; i < B_N; i++)
        if (strlen(BFIG[i]) % 16)
            printf("FAULT bass %d\n", i), bad++;
    for (i = 0; i < Q_N; i++)
        if (strlen(QFIG[i]) % 4)
            printf("FAULT sequence %d\n", i), bad++;
    return bad;
}
#endif

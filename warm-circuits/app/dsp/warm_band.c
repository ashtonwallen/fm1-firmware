/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WARM CIRCUITS: ashtonwallen, 2026 */
/* The arranger (included by warm.c): a piece's plan from its seed, then its bars one at a time into the schedule.
 * The notes are the written ones (warm_tunes.c); the seed picks the tune, the key, the sounds, the beat and the
 * order of the sections, never a pitch or a rhythm. */

static const int8_t SCALE[MODE_N][7] = {
    {0, 2, 4, 6, 7, 9, 11}, {0, 2, 3, 5, 7, 9, 10}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 11}, {0, 2, 4, 5, 7, 9, 10},
};

/* ------------------------------------------------------------ plans --- */
/* a section: what (I intro, A B the tune's parts, G the groove without the tune, K a break, U the way out), who has
 * the tune (0 nobody, 1 the first synth, 2 the second, 3 the first with bells over it, t the second, thinned, x the
 * first and then the second, f only the openings of its phrases), the second line, the arpeggio, the pads (1 soft,
 * 2 open), the bass (1 held, 2 its pattern), the drums (0..4), the bars, and m: always, o: when there's time */
#define NFORM 5
enum { M_THIN = 4, M_SWAP, M_OPEN };
static const char *const FORMS[NFORM][12] = {
    /* the pads first */
    {"I0101004m", "A1001118m", "A1102238m", "B2002238m", "A2112248m", "G0112248o", "B1102238o", "Kt001008m",
     "A3112248m", "B3112248o", "U2001128m", 0},
    /* the beat first */
    {"I0000022m", "G0001134m", "A1001238m", "B1102238m", "G0112248o", "A2102248m", "K0101008m", "B3112248o",
     "A3112248m", "G0101138o", "U1001118m", 0},
    /* the arpeggio first */
    {"I0010002m", "I0011114m", "A1011118m", "B1112238m", "A2112248m", "G0112248o", "Kt011008m", "B2102238o",
     "A3112248m", "G0012238o", "U2011118m", 0},
    /* the tune by itself first */
    {"It000004m", "A2001118m", "A1101228m", "B1102238m", "A2112248m", "K0101008o", "B3112238o", "G0112248o",
     "A3112248m", "U2001108m", 0},
    /* without a beat (or, with Beat up, a small one) */
    {"If001004m", "A1001008m", "B1101118m", "A2102118m", "G0111118o", "B2102128o", "Kt001008m", "A3112128m",
     "U1001108m", 0},
};
typedef struct {
    uint8_t kind, mel, ctr, arp, pad, bass, drum, bars, partb;
} sec_t;

static struct {
    const tune_t *t;
    const style_t *st;
    int T, CT;                                   /* the tonic of the melody and of the second line (MIDI) */
    int lead, second, arp, arp_pat, beat, form;
    int bass_pat[2];                             /* the A part's line, the B part's */
    int oct[2][2];                               /* octave shifts: [melody, second line][first synth, second] */
    int box_oct;                                 /* the bells' over the melody */
    int alone;                                   /* the second line's, when it plays without the tune */
    sec_t sec[EN_MAXSEC];
    int nsec, si, sb, bar, nbars, tail;
    int pads[4], npads, cb;                      /* the chord held, its bass degree */
    uint16_t pcs;
    int fill_last, filled;
} pc;
static int last_tune, last_key;

static int in_rng(int pcl, int lo) { return lo + ((pcl - lo) % 12 + 12) % 12; }   /* a pitch class in lo .. lo+11 */
static int iabs(int v) { return v < 0 ? -v : v; }

/* ---------------------------------------------------------- reading --- */
static const char *bar_at(const char *s, int i, char sep)   /* the i-th bar of a line */
{
    while (i > 0 && *s)
        if (*s++ == sep)
            i--;
    return s;
}
static const char *degree(const char *s, int mode, int *semi)   /* "b6", "4": semitones over the tonic */
{
    int acc = 0;
    if (*s == '#')
        acc = 1, s++;
    else if (*s == 'b')
        acc = -1, s++;
    if (*s < '1' || *s > '7')
        return 0;
    *semi = SCALE[mode][*s - '1'] + acc;
    return s + 1;
}
typedef struct {
    int8_t semi;                                 /* semitones over the tonic (127: a rest) */
    uint8_t at, len;
} mn_t;
#define MAXN 20
static int read_bar(const char *line, int bar, int mode, mn_t *o)   /* the notes of a bar; -1: not well written */
{
    const char *s = bar_at(line, bar, '|');
    int n = 0, at = 0;
    while (*s && *s != '|') {
        int semi = 127, len;
        if (*s == ' ') {
            s++;
            continue;
        }
        if (*s == '-') {
            s++;
        } else {
            s = degree(s, mode, &semi);
            if (!s)
                return -1;
            while (*s == '^' || *s == 'v')
                semi += *s++ == '^' ? 12 : -12;
        }
        switch (*s++) {
        case 's': len = 1; break;
        case 'e': len = 2; break;
        case 'i': len = 3; break;
        case 'q': len = 4; break;
        case 'j': len = 6; break;
        case 'h': len = 8; break;
        case 'k': len = 12; break;
        case 'w': len = 16; break;
        default: return -1;
        }
        if (n >= MAXN)
            return -1;
        o[n].semi = (int8_t)semi;
        o[n].at = (uint8_t)at;
        o[n].len = (uint8_t)len;
        at += len;
        if (semi != 127)
            n++;
    }
    o[n].at = (uint8_t)at;                       /* (the bar's length, for the check) */
    return n;
}
/* a chord: its bass (semitones over the tonic, and its degree) and the notes over it */
static int read_chord(const char *line, int i, int mode, int *bass, int *deg, int *up)
{
    const char *s = bar_at(line, i, ' ');
    int n = 0;
    *deg = *s >= '1' && *s <= '7' ? *s - '1' : 0;
    s = degree(s, mode, bass);
    if (!s || *s != ':')
        return 0;
    s++;
    while (*s && *s != ' ' && n < 4) {
        s = degree(s, mode, &up[n]);
        if (!s)
            return 0;
        n++;
    }
    return n;
}

/* --------------------------------------------------------- planning --- */
static void range_of(const char *line, int mode, int bars, int *lo, int *hi)
{
    mn_t m[MAXN + 1];
    int b, i, n;
    for (b = 0; b < bars; b++) {
        n = read_bar(line, b, mode, m);
        for (i = 0; i < n; i++) {
            if (m[i].semi < *lo)
                *lo = m[i].semi;
            if (m[i].semi > *hi)
                *hi = m[i].semi;
        }
    }
}

static void tempo_set(void)
{
    en_bpm = (uint8_t)par[P_TEMPO];
}

static sec_t sec_of(const char *s)
{
    sec_t c;
    c.kind = (uint8_t)s[0];
    c.mel = (uint8_t)(s[1] == 't' ? M_THIN : s[1] == 'x' ? M_SWAP : s[1] == 'f' ? M_OPEN : s[1] - '0');
    c.ctr = (uint8_t)(s[2] - '0');
    c.arp = (uint8_t)(s[3] - '0');
    c.pad = (uint8_t)(s[4] - '0');
    c.bass = (uint8_t)(s[5] - '0');
    c.drum = (uint8_t)(s[6] - '0');
    c.bars = (uint8_t)(s[7] - '0');
    c.partb = s[0] == 'B';
    return c;
}
static void sec_insert(int at, sec_t c)
{
    int i;
    if (pc.nsec >= EN_MAXSEC)
        return;
    for (i = pc.nsec; i > at; i--)
        pc.sec[i] = pc.sec[i - 1];
    pc.sec[at] = c;
    pc.nsec++;
}
static void plan_sections(void)
{
    static const char *const MORE[] = {"Gf011238", "Ax112248", "B1112248", "G0012248", "At102238", "Bx112248"};
    const char *const *F = FORMS[pc.form];
    int i, bars = 0, target, k = 0, k0 = tirand(3);
    target = (int)LEN_MIN[par[P_LENGTH]] * (int)en_bpm / pc.t->beats;
    pc.nsec = 0;
    for (i = 0; F[i]; i++)
        if (F[i][8] == 'm')
            bars += F[i][7] - '0';
    for (i = 0; F[i]; i++) {
        if (F[i][8] == 'o') {
            if (bars + 8 > target + 4)
                continue;
            bars += 8;
        }
        pc.sec[pc.nsec++] = sec_of(F[i]);
    }
    while (bars + 8 <= target + 3 && pc.nsec < EN_MAXSEC) {   /* a longer piece: round again, before the break or after */
        int brk = pc.nsec - 1;
        for (i = 0; i < pc.nsec; i++)
            if (pc.sec[i].kind == 'K')
                brk = i;
        i = (k / 3) & 1 ? pc.nsec - 1 : brk;
        sec_insert(i, sec_of(MORE[(k + k0) % 6]));
        bars += 8;
        k++;
    }
    for (i = k = 0; i < pc.nsec; i++) {          /* every other groove over the B part's chords; a tune not thrice */
        if (pc.sec[i].kind == 'G')
            pc.sec[i].partb = (uint8_t)(k++ & 1);
        if (i >= 2 && pc.sec[i].kind == 'A' && pc.sec[i - 1].kind == 'A' && pc.sec[i - 2].kind == 'A')
            pc.sec[i].kind = 'B', pc.sec[i].partb = 1;
    }
    pc.nbars = 2;
    for (i = 0; i < pc.nsec; i++) {
        static const char KINDS[] = "IABGKU";
        static const uint8_t SEC[] = {S_INTRO, S_TUNE, S_OTHER, S_GROOVE, S_BREAK, S_OUT};
        int j;
        for (j = 0; KINDS[j] != (char)pc.sec[i].kind && j < 5; j++)
            ;
        en_form[i] = SEC[j];
        pc.nbars += pc.sec[i].bars;
    }
    en_nsec = (uint8_t)pc.nsec;
}

#ifdef EN_HOST
static int force_tune = -1;
void en_force_tune(int t) { force_tune = t; }
#endif

static void new_piece(void)
{
    const style_t *st = sty(style_i);
    int n = 0, i, lo, hi, f, k;
    uint8_t ord[NT];
    en_track_no++;
    trng = en_track_rand(en_seed_base, en_track_no);
    /* the tune: the preset's list, shuffled afresh each time round */
    while (n < NT && st->tunes[n] != XX)
        n++;
    {
        uint32_t round = (en_track_no - 1u) / (uint32_t)n, pos = (en_track_no - 1u) % (uint32_t)n;
        uint32_t h = en_track_rand(en_seed_base ^ 0x5EEDu, round + 1u);
        for (i = 0; i < n; i++)
            ord[i] = st->tunes[i];
        for (i = n - 1; i > 0; i--) {
            int j = (int)((xs(&h) >> 8) % (uint32_t)(i + 1));
            uint8_t t = ord[i];
            ord[i] = ord[j];
            ord[j] = t;
        }
        i = ord[pos];
        if (i == last_tune)
            i = ord[(pos + 1u) % (uint32_t)n];
    }
#ifdef EN_HOST
    if (force_tune >= 0)
        i = force_tune;
#endif
    last_tune = i;
    pc.t = &TUNES[i];
    pc.st = st;
    en_tune = (uint8_t)i;
    en_mode = pc.t->mode;
    en_nstep = (uint8_t)(pc.t->beats * 4);
    do
        k = tirand(12);
    while (k == last_key);
    last_key = k;
    en_key = (uint8_t)k;
    tempo_set();
    /* the sounds: one pick of each, the two leads never the same */
    k = tirand(3);
    pc.lead = st->lead[k];
    pc.second = st->second[tirand(3)];
    if (pc.second == pc.lead)
        pc.second = pc.lead == L_BOX ? L_FLUTE : L_BOX;
    pc.arp = st->arp[tirand(2)];
    pad_i = st->pad[tirand(3) == 0];
    bass_i = st->bass[tirand(3) == 0];
    kit_i = st->kit;
    part_p[PT_MEL] = &PATCH[pc.lead];
    part_p[PT_CTR] = &PATCH[pc.second];
    part_p[PT_ARP] = &PATCH[pc.arp];
    if (pc.t->beats == 3) {
        pc.beat = last_tune == T_FERRY ? G_LILT : G_WALTZ;
        pc.arp_pat = tirand(NARP12);
    } else {
        pc.beat = st->beats[tirand(3)];
        pc.arp_pat = tirand(NARP);
        if (pc.arp_pat == NARP - 1 && en_bpm > 100)   /* sixteenths only when there's time for them */
            pc.arp_pat = 1;
    }
    k = tirand(3);
    pc.bass_pat[0] = BEATS[pc.beat].bass[k];
    pc.bass_pat[1] = BEATS[pc.beat].bass[(k + 1 + tirand(2)) % 3];
    /* the registers: the melody in the middle of the keyboard, the second line an octave under it */
    lo = 99, hi = -99;
    range_of(pc.t->mA, en_mode, 8, &lo, &hi);
    range_of(pc.t->mB, en_mode, 8, &lo, &hi);
    pc.T = in_rng(en_key, 60);
    if (pc.T + hi > 86)
        pc.T -= 12;
    for (i = 0; i < 2; i++) {
        int p = i ? pc.second : pc.lead;
        pc.oct[0][i] = PATCH[p].oct && pc.T + hi + 12 <= 97 ? 12 : 0;
    }
    pc.box_oct = pc.T + hi + 12 <= 98 ? 12 : 0;
    lo = 99, hi = -99;
    range_of(pc.t->cA, en_mode, 8, &lo, &hi);
    range_of(pc.t->cB, en_mode, 8, &lo, &hi);
    pc.CT = pc.T - 12;
    if (pc.CT + lo < 45)
        pc.CT += 12;
    pc.alone = pc.CT + lo < 55 ? 12 : 0;
    for (i = 0; i < 2; i++)
        pc.oct[1][i] = !PATCH[i ? pc.second : pc.lead].oct ? 0 : pc.CT + hi + 24 <= 98 ? 24 : 12;   /* bells: over it all */
    /* the plan */
    for (f = n = 0; f < NFORM; f++)
        n += st->forms >> f & 1;
    k = tirand(n);
    for (f = 0; f < NFORM; f++)
        if ((st->forms >> f & 1) && k-- == 0)
            pc.form = f;
    if (par[P_BEAT] == 0)                        /* no drums: nothing to open with a beat */
        pc.form = 4;
    plan_sections();
    k = 0;
    for (i = 0; i < pc.nsec; i++)                /* the arpeggio comes along in some pieces only */
        k |= pc.sec[i].arp;
    if (k && pc.form != 2 && tirand(100) >= st->arpch)
        for (i = 0; i < pc.nsec; i++) {
            if (pc.sec[i].arp && !pc.sec[i].mel)   /* (nobody left up there: the second line instead) */
                pc.sec[i].ctr = 1;
            pc.sec[i].arp = 0;
        }
    pc.si = pc.sb = pc.bar = 0;
    pc.tail = 0;
    pc.npads = 0;
    pc.pcs = 0;
    pc.fill_last = -1;
    pc.filled = 0;
    step_len = 60.0f / (float)en_bpm * 0.25f * EN_SR;
    step_pos = 0.0f;
    en_phase = PH_BODY;
    en_section = en_form[0];
    en_sec = 0;
    en_bar = 0;
    en_nbar = pc.sec[0].bars;
    en_tracks_played++;
    en_track_ms = 0;
    pstart = en_now_ms;
    en_track_len_ms = (uint32_t)((float)(pc.nbars * en_nstep) * step_len * (1000.0f / EN_SR)) + 4000u;
    pad_open = pad_open_t = 0.5f;
    echo_time();
}

#ifdef EN_HOST
const char *en_plan_text(void)
{
    static char b[200];
    char *s = b;
    int i;
    s = put_s(put_s(s, "lead "), PATCH[pc.lead].name);
    s = put_s(put_s(s, ", second "), PATCH[pc.second].name);
    s = put_s(put_s(s, ", arp "), PATCH[pc.arp].name);
    s = put_s(put_s(s, ", pads "), PADS[pad_i].name);
    s = put_s(put_s(s, ", bass "), BPATCH[bass_i].name);
    s = put_u(put_s(s, " #"), (uint32_t)pc.bass_pat[0]);
    s = put_u(put_s(s, "/"), (uint32_t)pc.bass_pat[1]);
    s = put_u(put_s(s, ", beat "), (uint32_t)pc.beat);
    s = put_u(put_s(s, ", plan "), (uint32_t)pc.form);
    *s++ = ' ';
    for (i = 0; i < pc.nsec; i++)
        *s++ = (char)pc.sec[i].kind;
    *s = 0;
    return b;
}
#endif

/* ----------------------------------------------------------- a bar --- */
static float bar_s, bar_sw;                      /* this bar's sixteenth in samples, its swing (0 straight) */
static int32_t at(int step) { return (int32_t)(((float)step + ((step & 1) ? bar_sw : 0.0f)) * bar_s); }

static void dbg(int step, int note, float vel, int role, int len)
{
#ifdef EN_HOST
    if (en_dbg_note)
        en_dbg_note(pc.bar, step, note, vel, role, len);
#else
    (void)step, (void)note, (void)vel, (void)role, (void)len;
#endif
}

static void drum(int step, int32_t ofs, int c, float v)
{
    ev_t *e;
    if (v <= 0.01f || !(e = ev_new(E_DRUM, at(step) + ofs)))
        return;
    e->note[0] = (uint8_t)c;
    e->vel = v;
}

/* the pads' chord from its four notes: the nearest to the one before, nothing low and close, nothing rubbing at the
 * bottom */
static void voice_pads(const int *up, int n)
{
    int best[4] = {0}, c[4], m, i, j, bc = 99999;
    for (m = 0; m < 1 << (2 * n); m++) {
        int cost = 0, s[4] = {0}, sum = 0;
        for (i = 0; i < n; i++) {
            int p = in_rng(en_key + up[i], 50) + 12 * (m >> (2 * i) & 3);
            if (p > 77)
                break;
            c[i] = p;
        }
        if (i < n)
            continue;
        for (i = 0; i < n; i++)
            s[i] = c[i];
        for (i = 1; i < n; i++)
            for (j = i; j > 0 && s[j] < s[j - 1]; j--) {
                int t = s[j];
                s[j] = s[j - 1];
                s[j - 1] = t;
            }
        for (i = 0; i < n; i++)
            sum += s[i];
        cost += iabs(sum - 62 * n) / 2;          /* in the middle of the keyboard */
        for (i = 1; i < n; i++) {
            int d = s[i] - s[i - 1];
            if (d == 0)
                cost += 50;
            if (d == 1)
                cost += 7 + (i == n - 1 ? 8 : 0);
            if (d == 2)
                cost += 1;
            if (d > 9)
                cost += 3 * (d - 9);
            if (s[i - 1] < 55 && d < 4)
                cost += 8;
        }
        if (s[n - 1] - s[0] < 8)
            cost += 8;
        if (pc.npads == n)
            for (i = 0; i < n; i++) {
                int d = iabs(s[i] - pc.pads[i]);
                cost += 3 * d + (d > 4 ? 4 * (d - 4) : 0);
            }
        if (cost < bc) {
            bc = cost;
            for (i = 0; i < n; i++)
                best[i] = s[i];
        }
    }
    for (i = 0; i < n; i++)
        pc.pads[i] = best[i];
    pc.npads = n;
}

static void melody_bar(const char *line, int bar, const sec_t *c, int ctr, int role, int extra)
{
    static const float ARC[8] = {0.0f, 0.02f, 0.04f, 0.0f, 0.03f, 0.07f, 0.04f, -0.03f};
    mn_t m[MAXN + 1];
    int i, n = read_bar(line, bar, en_mode, m), two, p, base, thin = !ctr && c->mel == M_THIN;
    float swell = ARC[bar & 7];
    two = c->mel == 2 || c->mel == M_THIN || (c->mel == M_SWAP && bar >= 4);   /* which synth has the tune ... */
    if (ctr)                                     /* ... and the second line: the other */
        two = c->mel ? !two : pc.si & 1;
    p = two ? pc.second : pc.lead;
    base = (ctr ? pc.CT : pc.T) + pc.oct[ctr][two];
    if (ctr && !c->mel && !PATCH[p].oct)
        base += pc.alone;
    for (i = 0; i < n; i++) {
        int s = m[i].at, len = m[i].len, note = base + m[i].semi, next = i + 1 < n ? m[i + 1].at : en_nstep, k;
        float v, L;
        ev_t *e;
        if (thin && (s & 3) && len < 4)
            continue;
        if (thin)                                /* (each note on to the next one kept) */
            for (k = i + 1; k < n && (m[k].at & 3) && m[k].len < 4; k++)
                len += m[k].len;
        v = 0.66f + swell + (s == 0 ? 0.09f : s == 8 ? 0.05f : (s & 3) == 0 ? 0.0f : (s & 1) ? -0.10f : -0.06f);
        v += 0.004f * (float)(m[i].semi - 7);
        if (ctr)
            v -= c->mel ? 0.13f : 0.03f;
        if (i == n - 1 && len >= 8)
            v -= 0.04f;
        if (n >= 6 && len <= 2)
            v -= 0.05f;
        L = (float)len;
        if (PATCH[p].s > 0.0f) {
            if (i + 1 < n && m[i + 1].semi == m[i].semi && next == s + len)
                L -= 0.35f + 0.1f * L;           /* the same key again: let go first */
            else if (!(PATCH[p].glide > 0.0f) || next > s + len)
                L *= 0.94f;
            else
                L += 0.05f;                      /* tied into the next note */
        } else {
            L = L * 1.5f + 1.0f;                 /* struck sounds ring over */
        }
        e = ev_new(E_LEAD, at(s) + 130 + (ctr ? 90 : 0));
        if (!e)
            return;
        e->part = ctr ? PT_CTR : PT_MEL;
        e->box = (uint8_t)(p + 1);
        e->note[0] = (uint8_t)note;
        e->note[1] = (uint8_t)((ctr ? pc.CT : pc.T) + m[i].semi);
        e->vel = v;
        e->pan = ctr ? 0.38f : -0.14f;
        e->gate = (int32_t)(L * bar_s) + (i == n - 1 ? extra : 0);
        dbg(s, note, v, role, len);
        if (!ctr && c->mel == 3 && !(s & 1) && (len >= 2)) {   /* the bells over it */
            e = ev_new(E_LEAD, at(s) + 130);
            if (!e)
                return;
            e->part = PT_MEL;
            e->box = (uint8_t)((pc.lead == L_BOX || pc.second == L_BOX ? L_GLASS : L_BOX) + 1);
            e->note[0] = (uint8_t)(pc.T + m[i].semi + (pc.lead == L_BOX ? 0 : pc.box_oct));
            e->note[1] = (uint8_t)(pc.T + m[i].semi);
            e->vel = v * 0.55f;
            e->pan = 0.20f;
            e->gate = (int32_t)((float)len * 1.6f * bar_s);
            dbg(s, e->note[0], e->vel, R_BOX, len);
        }
    }
}

static int busy_line(const char *line, int bar)
{
    mn_t m[MAXN + 1];
    return read_bar(line, bar, en_mode, m) >= 6;
}

static void arp_bar(void)
{
    const char *p = en_nstep == 12 ? ARPS12[pc.arp_pat] : ARPS[pc.arp_pat];
    int t[4], i, j, n = pc.npads, lo = PATCH[pc.arp].oct ? 71 : 64;
    if (n < 3)
        return;
    for (i = 0; i < n; i++)
        t[i] = in_rng(pc.pads[i], lo);
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && t[j] < t[j - 1]; j--) {
            int k = t[j];
            t[j] = t[j - 1];
            t[j - 1] = k;
        }
    for (i = 0; i < en_nstep; i++) {
        int k = p[i] - '0', note;
        ev_t *e;
        if (p[i] == '.')
            continue;
        note = t[k % n] + 12 * (k / n);
        e = ev_new(E_LEAD, at(i) + 40);
        if (!e)
            return;
        e->part = PT_ARP;
        e->box = (uint8_t)(pc.arp + 1);
        e->note[0] = e->note[1] = (uint8_t)note;
        e->vel = (i % 8 == 0 ? 0.42f : i % 4 == 0 ? 0.35f : 0.28f) + 0.02f * (float)k;
        e->pan = (k & 1) ? 0.62f : -0.62f;
        e->gate = (int32_t)(1.7f * bar_s);
        dbg(i, note, e->vel, R_ARP, 1);
    }
}

/* the bass: its pattern (two bars), on the chord's root */
static void bass_bar(const sec_t *c, int root, int deg, int nextroot, int b2)
{
    const char *p = BASSES[c->bass == 1 || par[P_BEAT] == 0 ? 0 : pc.bass_pat[c->partb]][b2 & 1];
    int i, n = en_nstep, r = in_rng(en_key + root, 29), nr = in_rng(en_key + nextroot, 29);
    for (i = 0; i < n; i++) {
        int note = r, len = 1, d;
        ev_t *e;
        if (p[i] == '_' || p[i] == '.')
            continue;
        while (i + len < n && p[i + len] == '_')
            len++;
        switch (p[i]) {
        case '5':
            d = SCALE[en_mode][(deg + 4) % 7] - SCALE[en_mode][deg];
            note = r + (d < 0 ? d + 12 : d);
            if (note > 45)
                note -= 12;
            break;
        case '8': note = r + 12; break;
        case 'a':                                /* the scale's step into the next root, from this one's side */
            if (nr == r) {
                d = SCALE[en_mode][(deg + 4) % 7] - SCALE[en_mode][deg];
                note = r + (d < 0 ? d + 12 : d);
                if (note > 45)
                    note -= 12;
            } else {
                for (note = nr > r ? nr - 1 : nr + 1; note != r; note += nr > r ? -1 : 1) {
                    for (d = 0; d < 7 && (en_key + SCALE[en_mode][d]) % 12 != note % 12; d++)
                        ;
                    if (d < 7)
                        break;
                }
            }
            break;
        default: break;
        }
        e = ev_new(E_BASS, at(i) + 60);
        if (!e)
            return;
        e->note[0] = (uint8_t)note;
        e->vel = (i == 0 ? 0.86f : i % 4 == 0 ? 0.76f : 0.68f) - (len == 1 ? 0.06f : 0.0f);
        e->gate = (int32_t)(((float)len - (p[(i + len) % n] == '.' ? 0.25f : 0.04f)) * bar_s);
        dbg(i, note, e->vel, R_BASS, len);
    }
}

static void drums_bar(const sec_t *c, int last, int nextkind)
{
    const beat_t *b = &BEATS[pc.beat];
    const char *kr, *sr, *hr, *pr;
    const fill_t *fl = 0;
    int want = par[P_BEAT], lvl = c->drum, row = pc.sb & 3, i, n = en_nstep, ghosts, ratch;
    float lag = b->lag * 44.1f, v = 0.84f + 0.0016f * (float)want;
    uint16_t pat[4] = {0, 0, 0, 0};
    if (want == 0)
        lvl = 0;
    else if (want < 25)
        lvl = lvl > 2 ? 2 : lvl;
    else if (want < 50)
        lvl = lvl > 3 ? 3 : lvl;
    else if (want > 85 && lvl >= 2)
        lvl = 4;
    ghosts = want >= 30;
    ratch = want >= 45;
    row = row == 3 ? 2 : row & 1;
    kr = b->k[row], sr = b->s[row], hr = b->h[row], pr = b->p[row];
    if (last && lvl >= 3) {                      /* the section's last bar: a fill, never the same twice running */
        int nf = n == 12 ? NFILL12 : NFILL, f;
        do
            f = tirand(nf);
        while (f == pc.fill_last);
        if (nextkind == 'K' && n == 16)
            f = 3;                               /* into a break: the drums just stop */
        pc.fill_last = f;
        fl = n == 12 ? &FILLS12[f] : &FILLS[f];
    }
    for (i = 0; i < n && lvl; i++) {
        char k = kr[i], s = sr[i], h = hr[i], p = pr[i];
        if (fl) {
            if (fl->k[i] != ' ')
                k = fl->k[i];
            if (fl->s[i] != ' ')
                s = fl->s[i];
            if (fl->h[i] != ' ')
                h = fl->h[i];
            if (fl->p[i] != ' ')
                p = fl->p[i];
        }
        if (i == 0 && pc.filled && lvl >= 3 && h != '.')
            h = 'o';                             /* after a fill, an open hat on the one */
        /* kick */
        if (lvl >= 2 && k != '.') {
            float a = k == 'X' ? 1.0f : k == 'x' ? 0.80f : 0.52f;
            drum(i, 0, 'K', a * v);
            pat[0] |= (uint16_t)(1u << i);
            dbg(i, 'K', a, R_DRUM, 1);
        }
        /* snare */
        if (lvl >= 2 && s != '.') {
            float a = s == 'X' ? 0.96f : s == 'x' ? 0.70f : s == 'c' ? 0.75f : s == 'G' ? 0.36f : 0.23f;
            int ghost = s == 'g' || s == 'G' || s == 'r';
            if (lvl == 2 && !ghost)
                drum(i, (int32_t)lag, 'C', 0.5f * v);   /* lightly: the rim instead */
            else if (s == 'c')
                drum(i, (int32_t)lag, 'C', a * v);
            else if (!ghost || (ghosts && lvl >= 3))
                drum(i, (int32_t)lag, 'S', a * v);
            if (s == 'r' && ratch && ghosts && lvl >= 3)
                drum(i, (int32_t)(lag + 0.5f * bar_s), 'S', 0.32f * v);
            if (!ghost || (ghosts && lvl >= 3)) {
                pat[1] |= (uint16_t)(1u << i);
                dbg(i, s == 'c' || lvl == 2 ? 'C' : 'S', a, R_DRUM, 1);
            }
        }
        /* hats */
        if (h != '.') {
            float a = h == 'X' ? 0.95f : h == 'x' ? 0.70f : h == 'o' ? 0.66f : h == '-' ? 0.38f : 0.50f;
            int r, hits = h == 'r' ? 2 : h == 't' ? 3 : 1;
            float span = h == 't' ? 2.0f : 1.0f;
            if (!ratch)
                hits = 1;
            if (lvl == 1)
                a *= 0.7f;
            for (r = 0; r < hits; r++)
                drum(i, (int32_t)(span * bar_s * (float)r / (float)hits) - 20, h == 'o' ? 'O' : 'H',
                     a * v * (r ? 0.72f + 0.08f * (float)r : 1.0f));
            pat[2] |= (uint16_t)(1u << i);
            dbg(i, h == 'o' ? 'O' : 'H', a, R_DRUM, hits);
        }
        /* the small percussion */
        if (p != '.' && (lvl >= 4 || b->perc || (fl && fl->p[i] == p))) {
            if (p == 'k') {
                drum(i, 0, 'C', 0.50f * v);
            } else if (p == 's') {
                drum(i, 0, 's', 0.55f * v);
            } else {
                ev_t *e = ev_new(E_BLIP, at(i));
                int o = KIT[kit_i].bf > 1.5f ? 84 : KIT[kit_i].bf < 0.8f ? 65 : 72;
                if (e) {
                    e->note[0] = (uint8_t)(in_rng(en_key + pc.cb, o) + (p == 'b' ? 12 : 0));
                    e->vel = 0.62f * v;
                    e->pan = p == 'b' ? 0.6f : -0.5f;
                }
            }
            pat[3] |= (uint16_t)(1u << i);
            dbg(i, p, 0.5f, R_DRUM, 1);
        }
    }
    pc.filled = fl != 0;
    for (i = 0; i < 4; i++)
        en_pat[i] = pat[i];
}

/* how long each pitch class (over the tonic) is held by a line, over the bars from..to: its long notes on the beat */
static void weigh(const char *line, int from, int to, int *w)
{
    mn_t m[MAXN + 1];
    for (; line && from <= to; from++) {
        int i, n = read_bar(line, from, en_mode, m);
        for (i = 0; i < n; i++)
            if (m[i].len >= 4 && !(m[i].at & 3))
                w[(m[i].semi + 24) % 12] += m[i].len;
    }
}
static int same_chord(const char *line, int i, int j)   /* written the same */
{
    const char *a = bar_at(line, i, ' '), *b = bar_at(line, j, ' ');
    while (*a && *a == *b && *a != ' ')
        a++, b++;
    return a != b && (!*a || *a == ' ') && (!*b || *b == ' ');
}
/* The pads make room for the tune: a chord note a semitone under a long note of a line that plays (a minor ninth, sour
 * when held) gives way to the line's own note, or to the one a tone below it. */
static void make_room(const char *line, int bar, const char *ml, const char *cl, int *up, int n)
{
    int w[12] = {0}, a = bar, b = bar, i, j, k;
    while (a > 0 && same_chord(line, a - 1, bar))
        a--;
    while (b < 7 && same_chord(line, b + 1, bar))
        b++;
    weigh(ml, a, b, w);
    weigh(cl, a, b, w);
    for (i = 0; i < n; i++) {
        int p = (up[i] + 24) % 12;
        if (w[(p + 1) % 12] < 4 || w[p] >= w[(p + 1) % 12])
            continue;
        for (k = 0; k < 2; k++) {
            int q = (p + (k ? 10 : 1)) % 12, ok = k ? w[(q + 1) % 12] == 0 : 1;
            for (j = 0; j < 7; j++)
                if (SCALE[en_mode][j] == q)
                    break;
            if (j == 7)
                ok = 0;
            for (j = 0; j < n; j++) {
                int d = ((up[j] + 24) % 12 - q + 12) % 12;
                if (j != i && (d == 0 || d == 1 || d == 11))
                    ok = 0;
            }
            if (ok) {
                up[i] = q;
                break;
            }
        }
    }
}
static void chord_bar(const char *line, int bar, int on, const char *ml, const char *cl)
{
    int up[4] = {0}, bass = 0, deg = 0, i, n = read_chord(line, bar, en_mode, &bass, &deg, up), was[4], wn = pc.npads, same;
    uint16_t m = 0;
    ev_t *e;
    make_room(line, bar, ml, cl, up, n);
    for (i = 0; i < n; i++)
        m |= (uint16_t)(1u << ((en_key + up[i]) % 12));
    m |= (uint16_t)(1u << ((en_key + bass) % 12));
    for (i = 0; i < 4; i++)
        was[i] = pc.pads[i];
    if (m != pc.pcs)
        voice_pads(up, n);
    pc.cb = bass;
    same = wn == pc.npads && m == pc.pcs;
    for (i = 0; same && i < n; i++)
        same = was[i] == pc.pads[i];
    pc.pcs = m;
    en_chord_pcs = m;
#ifdef EN_HOST
    if (en_dbg_chord)
        en_dbg_chord(pc.bar, en_key + bass, pc.pads, pc.npads);
#endif
    if (!on) {
        if (en_npad)
            ev_new(E_PADLIFT, 0);
        return;
    }
    if (same && en_npad)
        return;                                  /* the same chord: the keys stay down */
    e = ev_new(E_PADS, 0);
    if (!e)
        return;
    for (i = 0; i < n; i++)
        e->note[i] = (uint8_t)pc.pads[i];
    e->vel = 0.8f;
    for (i = 0; i < n; i++)
        dbg(0, pc.pads[i], 0.8f, R_PAD, en_nstep);
}

/* the next bar into the schedule (or the piece's end) */
static void compose(void)
{
    const sec_t *c;
    const char *ch, *ml, *cl;
    int b, last, closing, nextkind, root, deg, nroot, up[4], rest;
    if (pc.tail >= 2) {                          /* the last chord rings */
        en_phase = PH_END;
        ring_left = (int)(EN_SR * 1.2f);
        return;
    }
    tempo_set();
    echo_time();
    bar_s = 60.0f / (float)en_bpm * 0.25f * EN_SR;
    {
        float nat = BEATS[pc.beat].swing, k = (float)par[P_SWING];
        bar_sw = par[P_BEAT] == 0 ? 0.0f : k <= 50.0f ? nat * k * 0.02f : nat + (0.34f - nat) * (k - 50.0f) * 0.02f;
    }
    if (pc.si >= pc.nsec) {                      /* home: two bars of the last chord */
        en_section = S_END;
        en_bar = (uint8_t)pc.tail;
        en_nbar = 2;
        for (b = 0; b < 4; b++)
            en_pat[b] = 0;
        if (pc.tail == 0) {
            ev_t *e = ev_new(E_OPEN, 0);
            if (e)
                e->vel = 0.35f;
            (void)read_chord("1:3572", 0, en_mode, &root, &deg, up);
            chord_bar("1:3572", 0, 1, 0, 0);
        }
#ifdef EN_HOST
        if (en_dbg_mark)
            en_dbg_mark(pc.bar, S_END, pc.tail, "");
#endif
        bar_s *= 1.2f;
        pc.tail++;
        pc.bar++;
        step_len = bar_s;
        step_pos = 0.0f;
        bar_left += bar_s * (float)en_nstep;
        return;
    }
    c = &pc.sec[pc.si];
    b = pc.sb;
    last = b == c->bars - 1;
    rest = c->bars - b;
    closing = c->kind == 'U' && rest <= 2;
    nextkind = pc.si + 1 < pc.nsec ? pc.sec[pc.si + 1].kind : 'E';
    en_section = en_form[pc.si];
    en_sec = (uint8_t)pc.si;
    en_bar = (uint8_t)b;
    en_nbar = c->bars;
#ifdef EN_HOST
    if (en_dbg_mark && b == 0) {
        static char t[24];
        t[0] = (char)c->kind;
        t[1] = (char)('0' + c->mel), t[2] = (char)('0' + c->ctr), t[3] = (char)('0' + c->arp);
        t[4] = (char)('0' + c->pad), t[5] = (char)('0' + c->bass), t[6] = (char)('0' + c->drum), t[7] = 0;
        en_dbg_mark(pc.bar, en_section, b, t);
    }
#endif
    if (b == 0) {
        ev_t *e = ev_new(E_OPEN, 0);
        if (e)
            e->vel = c->pad >= 2 ? 0.95f : 0.62f;
    }
    if (closing)
        bar_s *= rest == 2 ? 1.05f : 1.13f;      /* it slows into the end */
    ch = closing ? pc.t->chE : c->partb ? pc.t->chB : pc.t->chA;
    if (closing)
        b = 2 - rest;
    (void)read_chord(ch, b, en_mode, &root, &deg, up);
    if (closing && rest == 1)
        nroot = 0;
    else if (!last)
        (void)read_chord(ch, b + 1, en_mode, &nroot, &(int){0}, up);
    else {
        const char *nx = nextkind == 'E' ? "1:3572" : pc.sec[pc.si + 1].partb ? pc.t->chB : pc.t->chA;
        (void)read_chord(nx, 0, en_mode, &nroot, &(int){0}, up);
    }
    ml = closing ? pc.t->mE : c->partb ? pc.t->mB : pc.t->mA;
    cl = c->partb ? pc.t->cB : pc.t->cA;
    chord_bar(ch, b, c->pad > 0, c->mel && !(c->mel == M_OPEN && (b & 3) >= 2) ? ml : 0, c->ctr && !closing ? cl : 0);
    if (c->bass)
        bass_bar(closing ? &(sec_t){.bass = 1} : c, root, deg, nroot, pc.sb);
    if (c->mel && !(c->mel == M_OPEN && (b & 3) >= 2))
        melody_bar(ml, b, c, 0, R_MEL, closing && rest == 1 ? (int)(bar_s * 16.0f) : 0);
    if (c->ctr && !closing)
        melody_bar(cl, b, c, 1, R_CTR, 0);
    if (c->arp && !closing && !(c->ctr && busy_line(cl, b)) && !(c->mel && busy_line(ml, b)))
        arp_bar();
    if (!closing)
        drums_bar(c, last, nextkind);
    else {
        int i;
        for (i = 0; i < 4; i++)
            en_pat[i] = 0;
        if (rest == 2 && par[P_BEAT] && c->drum >= 1) {   /* the last of the beat: a kick, a hat */
            drum(0, 0, 'K', 0.8f);
            drum(4, 0, 'H', 0.35f);
            en_pat[0] = 1;
            en_pat[2] = 16;
        }
    }
    step_len = bar_s;
    step_pos = 0.0f;
    bar_left += bar_s * (float)en_nstep;
    pc.bar++;
    if (++pc.sb >= c->bars) {
        pc.sb = 0;
        pc.si++;
        if (en_repeat_on && pc.si < pc.nsec && pc.sec[pc.si].kind == 'U')   /* Repeat: round again from the tune */
            for (pc.si = 0; pc.sec[pc.si].kind != 'A'; pc.si++)
                ;
    }
}

#ifdef EN_HOST
#include <stdio.h>
int en_check_tunes(int verbose)
{
    static mn_t m[MAXN + 1];
    int t, i, b, bad = 0, x, y, up[4];
    for (t = 0; t < T_N; t++) {
        const tune_t *u = &TUNES[t];
        const char *L[5] = {u->mA, u->cA, u->mB, u->cB, u->mE}, *C[3] = {u->chA, u->chB, u->chE};
        for (i = 0; i < 5; i++) {
            int nb = i == 4 ? 2 : 8, bars = 1;
            const char *s;
            for (s = L[i]; *s; s++)
                bars += *s == '|';
            if (bars != nb) {
                printf("%s line %d: %d bars\n", u->name, i, bars);
                bad++;
            }
            for (b = 0; b < nb; b++) {
                int n = read_bar(L[i], b, u->mode, m);
                if (n < 0 || m[n].at != u->beats * 4) {
                    printf("%s line %d bar %d: %d sixteenths\n", u->name, i, b + 1, n < 0 ? -1 : m[n].at);
                    bad++;
                }
            }
        }
        for (i = 0; i < 3; i++) {
            int nb = i == 2 ? 2 : 8, n = 1;
            const char *s;
            for (s = C[i]; *s; s++)
                n += *s == ' ';
            if (n != nb) {
                printf("%s chords %d: %d\n", u->name, i, n);
                bad++;
            }
            for (b = 0; b < nb; b++)
                if (read_chord(C[i], b, u->mode, &x, &y, up) < 3) {
                    printf("%s chords %d bar %d\n", u->name, i, b + 1);
                    bad++;
                }
        }
        if (verbose)
            printf("%-22s %s %d/4\n", u->name, MODE_NAME[u->mode], u->beats);
    }
    for (t = 0; t < G_N; t++)
        for (i = 0; i < 3; i++) {
            const char *R[4] = {BEATS[t].k[i], BEATS[t].s[i], BEATS[t].h[i], BEATS[t].p[i]};
            for (b = 0; b < 4; b++) {
                for (x = 0; R[b][x]; x++)
                    ;
                if (x != BEATS[t].steps) {
                    printf("beat %d row %d.%d: %d steps\n", t, i, b, x);
                    bad++;
                }
            }
        }
    for (t = 0; t < NFILL + NFILL12; t++) {
        const fill_t *f = t < NFILL ? &FILLS[t] : &FILLS12[t - NFILL];
        const char *R[4] = {f->k, f->s, f->h, f->p};
        for (b = 0; b < 4; b++) {
            for (x = 0; R[b][x]; x++)
                ;
            if (x != (t < NFILL ? 16 : 12)) {
                printf("fill %d row %d: %d steps\n", t, b, x);
                bad++;
            }
        }
    }
    for (t = 0; t < NA(BASSES); t++)
        for (i = 0; i < 2; i++) {
            for (x = 0; BASSES[t][i][x]; x++)
                ;
            if (x != (t >= 10 ? 12 : 16)) {
                printf("bass %d.%d: %d steps\n", t, i, x);
                bad++;
            }
        }
    return bad;
}
#endif

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW JAM RADIO: ashtonwallen, 2027 */
/* The arranger (included by jam.c): picks a song from the preset's list, a key where its tune sits well and an order of
 * sections that lasts about as long as Length says, and writes the players' parts a bar at a time. */

/* ------------------------------------------------------------- chords --- */
typedef struct {
    const char *name;
    int8_t v[4];                                 /* what the keys play: semitones over the root */
    uint16_t pcs;                                /* the chord's notes with its root, for the second voices and the lights */
} kind_t;
#define PC(a, b, c, d, e) (uint16_t)(1 << (a) % 12 | 1 << (b) % 12 | 1 << (c) % 12 | 1 << (d) % 12 | 1 << (e) % 12)
static const kind_t KINDS[] = {
    {"M9", {4, 7, 11, 14}, PC(0, 4, 7, 11, 14)},  {"M7", {0, 4, 7, 11}, PC(0, 4, 7, 11, 11)},  {"69", {4, 7, 9, 14}, PC(0, 4, 7, 9, 14)},
    {"a9", {0, 4, 7, 14}, PC(0, 4, 7, 14, 14)},   {"m9", {3, 7, 10, 14}, PC(0, 3, 7, 10, 14)}, {"m11", {3, 10, 14, 17}, PC(0, 3, 7, 10, 17)},
    {"m7", {0, 3, 7, 10}, PC(0, 3, 7, 10, 10)},   {"m6", {0, 3, 7, 9}, PC(0, 3, 7, 9, 9)},     {"h7", {0, 3, 6, 10}, PC(0, 3, 6, 10, 10)},
    {"13", {4, 10, 14, 21}, PC(0, 4, 10, 14, 21)}, {"9", {4, 7, 10, 14}, PC(0, 4, 7, 10, 14)}, {"7b9", {4, 7, 10, 13}, PC(0, 4, 7, 10, 13)},
    {"7#5", {4, 8, 10, 15}, PC(0, 4, 8, 10, 10)}, {"s13", {10, 14, 17, 21}, PC(0, 10, 14, 17, 21)}, {"s9", {7, 10, 14, 17}, PC(0, 7, 10, 14, 17)},
    {"o7", {0, 3, 6, 9}, PC(0, 3, 6, 9, 9)},
};
typedef struct {
    uint8_t root, bass;                          /* pitch classes, sounding */
    const kind_t *k;
    int8_t key;                                  /* semitones over the song's first key */
} chd_t;
static const int8_t DEG[MODE_N][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}};

static const song_t *sg = &SONGS[0];
static int tonic = 60;                           /* the tune's 1, the song's first key */
static int lifted;                               /* how far the last chorus has gone up */

static const char *bar_of(const char *s, int bar)   /* the bar'th stretch between | */
{
    while (bar > 0 && *s)
        if (*s++ == '|')
            bar--;
    return s;
}
static int degree(const char **p)                /* an accidental and a degree of the major scale: semitones */
{
    const char *s = *p;
    int acc = 0, d;
    if (*s == 'b')
        acc = -1, s++;
    else if (*s == '#')
        acc = 1, s++;
    if (*s < '1' || *s > '7')
        return -99;
    d = *s++ - '1';
    *p = s;
    return DEG[MODE_MAJ][d] + acc;
}
static int parse_bar(const char *line, int bar, int key, chd_t *out)   /* the bar's chords (up to 4): how many; 0: a fault */
{
    const char *s = bar_of(line, bar);
    int n = 0;
    while (*s && *s != '|' && n < 4) {
        int r = degree(&s), b, len = 0, i, hit = -1;
        if (r == -99)
            return 0;
        while (s[len] && s[len] != ' ' && s[len] != '|' && s[len] != '/')
            len++;
        for (i = 0; i < NA(KINDS); i++) {
            int k = 0;
            while (k < len && KINDS[i].name[k] == s[k])
                k++;
            if (k == len && !KINDS[i].name[k])
                hit = i;
        }
        if (hit < 0)
            return 0;
        s += len;
        b = r;
        if (*s == '/') {
            s++;
            b = degree(&s);
            if (b == -99)
                return 0;
        }
        out[n].root = (uint8_t)((tonic + key + r + 24) % 12);
        out[n].bass = (uint8_t)((tonic + key + b + 24) % 12);
        out[n].k = &KINDS[hit];
        out[n].key = (int8_t)key;
        n++;
        while (*s == ' ')
            s++;
    }
    return n;
}

/* ------------------------------------------------------------ the tunes --- */
typedef struct {
    int8_t n;                                    /* semitones over the tonic; -99 a rest */
    uint8_t at, len, fl;                         /* ticks; LF_* */
} nt_t;
#define MAXN 20
static int len_of(char c, int twelve)
{
    if (twelve)
        switch (c) {
        case 's': return 3; case 'e': return 6; case 'i': return 9; case 'q': return 12; case 'j': return 18;
        case 'h': return 24; case 'k': return 36; case 'w': return 72; default: return 0;
        }
    switch (c) {
    case 't': return 3; case 'x': return 4; case 's': return 6; case 'r': return 8; case 'e': return 12; case 'i': return 18;
    case 'q': return 24; case 'j': return 36; case 'h': return 48; case 'k': return 72; case 'w': return 96; default: return 0;
    }
}
static int parse_tune(const char *line, int bar, int mode, int twelve, nt_t *out, int *total)   /* a bar's notes, without its rests */
{
    const char *s = bar_of(line, bar);
    int n = 0, at = 0;
    while (*s && *s != '|') {
        int acc = 0, v = -99, fl = 0, len = 0, l;
        if (*s == ' ') {
            s++;
            continue;
        }
        if (*s == '<')
            fl |= LF_SLIDE, s++;
        if (*s == '>')
            fl |= LF_FALL, s++;
        if (*s == '-') {
            s++;
        } else {
            if (*s == 'b')
                acc = -1, s++;
            else if (*s == '#')
                acc = 1, s++;
            if (*s < '1' || *s > '7')
                return -1;
            /* an accidental is against the major scale for b3 b6 b7, and for #7 in minor */
            v = acc ? DEG[MODE_MAJ][*s - '1'] + (acc > 0 && mode != MODE_MAJ && *s == '7' ? 0 : acc) : DEG[mode][*s - '1'];
            s++;
            while (*s == '^' || *s == 'v')
                v += *s++ == '^' ? 12 : -12;
        }
        while ((l = len_of(*s, twelve)) > 0) {
            len += l;
            s++;
        }
        if (!len || (*s && *s != ' ' && *s != '|'))
            return -1;
        if (v != -99 && n < MAXN) {
            out[n].n = (int8_t)v;
            out[n].at = (uint8_t)at;
            out[n].len = (uint8_t)len;
            out[n].fl = (uint8_t)fl;
            n++;
        }
        at += len;
    }
    *total = at;
    return n;
}

/* -------------------------------------------------------------- the plan --- */
/* I opening, V verse, G the verse on the guitar, B build, C chorus, D bridge, L the last chorus (up a key when the song
 * and the seed say so), E the close */
static const char *const FORMS[] = {
    "IVBCCE", "IVBCDLE", "IVBCVBCE", "IVBCGBLE", "IVBCVBCDLE", "IVVBCDBCLE", "IVBCVBCDCLE", "IVBCGBCDCLE", "IVVBCVBCDBCLE",
    "IVVBCGBCDBCLE", "IVBCVBCGBCDBCLE", "IVVBCVBCGBCDBCLE", "IVVBCVBCGVBCDBCCLE",
};
static char form[EN_MAXSEC];
static int nsec, sec_i, bar_i, key_up_by, last_song, last_key, forced_song = -1, forced_form = -1;
static int ep_prev[4], have_prev, pushed, bass_prev, cho_no, ver_no;
static const beat_t *bt_v, *bt_c;

static int sec_bars(char c) { return c == 'I' || c == 'B' ? 4 : c == 'E' ? 2 : 8; }
static int sec_kind(char c)
{
    switch (c) {
    case 'I': return S_INTRO; case 'V': case 'G': return S_VERSE; case 'B': return S_BUILD;
    case 'C': case 'L': return S_CHORUS; case 'D': return S_BRIDGE; default: return S_OUT;
    }
}
static const char *sec_chords(char c)
{
    switch (c) {
    case 'I': return sg->hI; case 'V': case 'G': return sg->hV; case 'B': return sg->hB;
    case 'C': case 'L': return sg->hC; case 'D': return sg->hD; default: return sg->hE;
    }
}
static int sec_key(int s) { return form[s] == 'L' || form[s] == 'E' ? key_up_by : 0; }

/* the chords of bar b of section s; the bar before the last chorus turns to the new key's fifth halfway */
static int chords_at(int s, int b, chd_t *c)
{
    int n;
    if (s >= nsec)
        s = nsec - 1, b = 1;
    if (b >= sec_bars(form[s]) && s + 1 < nsec)
        b = 0, s++;
    n = parse_bar(sec_chords(form[s]), b, sec_key(s), c);
    if (key_up_by && b == sec_bars(form[s]) - 1 && s + 1 < nsec && form[s + 1] == 'L') {
        parse_bar("5s13", 0, key_up_by, &c[1]);
        n = 2;
    }
    return n;
}

static void tune_range(const song_t *s, int *lo, int *hi)
{
    const char *L[4] = {s->mV, s->mB, s->mC, s->mD};
    int i, b, k, n, tot;
    nt_t t[MAXN];
    *lo = 99, *hi = -99;
    for (i = 0; i < 4; i++)
        for (b = 0; b < (i == 1 ? 4 : 8); b++) {
            n = parse_tune(L[i], b, s->mode, s->twelve, t, &tot);
            for (k = 0; k < n; k++) {
                *lo = t[k].n < *lo ? t[k].n : *lo;
                *hi = t[k].n > *hi ? t[k].n : *hi;
            }
        }
}

static void room_for_song(const style_t *p)      /* the sounds */
{
    ep_i = p->ep;
    pad_i = p->pad;
    bass_i = p->bass;
    kit_i = p->kit;
    if (gtr_kind != p->gtr) {
        int i;
        for (i = 0; i < NGS; i++)
            gs[i].on = 0;
        gtr_kind = p->gtr;
    }
    trimg = fm_db2lin((float)p->trim * 0.1f);
}

static void new_song(void)
{
    const style_t *p = sty(style_i);
    int i, n = 0, lo, hi, best = 0, k, cand[6], nc = 0, want;
    float bar_s, err, be = 1e9f;
    en_track_no = en_track_no + 1;
    trng = en_track_rand(en_seed_base, en_track_no);
    rng = trng ^ 0x5BD1E995u;
    if (!rng)
        rng = 1u;
    /* which song: every one on the list before any comes again. The set's seed shuffles each round */
    while (n < NSONG && p->songs[n] != XX)
        n++;
    {
        uint32_t no = en_track_no - 1u, r = no / (uint32_t)n, s = en_track_rand(en_seed_base ^ 0x6C8E9CF5u, r), s2;
        int ord[NSONG], j, prev;
        for (i = 0; i < n; i++)
            ord[i] = i;
        for (i = n - 1; i > 0; i--) {
            j = (int)((xs(&s) >> 8) % (uint32_t)(i + 1));
            k = ord[i], ord[i] = ord[j], ord[j] = k;
        }
        if (r > 0) {                             /* the round before's last isn't this one's first */
            int o2[NSONG];
            s2 = en_track_rand(en_seed_base ^ 0x6C8E9CF5u, r - 1u);
            for (i = 0; i < n; i++)
                o2[i] = i;
            for (i = n - 1; i > 0; i--) {
                j = (int)((xs(&s2) >> 8) % (uint32_t)(i + 1));
                k = o2[i], o2[i] = o2[j], o2[j] = k;
            }
            prev = o2[n - 1];
            if (ord[0] == prev)
                ord[0] = ord[1], ord[1] = prev;
        }
        k = p->songs[ord[no % (uint32_t)n]];
        if (k == last_song)                      /* (a change of preset can still bring the same one round) */
            k = p->songs[ord[(no + 1u) % (uint32_t)n]];
    }
    if (forced_song >= 0)
        k = forced_song;
    en_tune = (uint8_t)k;
    last_song = k;
    sg = &SONGS[k];
    en_mode = sg->mode;
    en_nstep = sg->twelve ? 12 : 16;
    /* the key: where the tune sits well for what sings it */
    tune_range(sg, &lo, &hi);
    want = (p->lead == V_TALK ? 62 : 66) - (lo + hi) / 2;   /* its middle about F#4; a talkbox lower, where men sing */
    k = want - 3 + tirand(6);
    if (k + hi > 81)
        k = 81 - hi;
    if (k + lo < 50)
        k = 50 - lo;
    if (k % 12 == last_key)
        k += k + hi < 81 ? 1 : -1;
    tonic = k;
    last_key = k % 12;
    key_up_by = sg->lift && tirand(100) < 70 ? sg->lift : 0;
    /* the order of things: the closest to Length, or the next closest */
    tempo_set();
    bar_s = step_len * (float)en_nstep / EN_SR;
    for (i = 0; i < NA(FORMS); i++) {
        for (n = 0, k = 0; FORMS[i][k]; k++)
            n += sec_bars(FORMS[i][k]);
        err = fm_fabsf((float)n * bar_s - 60.0f * (float)LEN_MIN[par[P_LENGTH] % 5]);
        if (err < be)
            be = err, best = i;
    }
    for (i = 0; i < NA(FORMS); i++) {
        for (n = 0, k = 0; FORMS[i][k]; k++)
            n += sec_bars(FORMS[i][k]);
        err = fm_fabsf((float)n * bar_s - 60.0f * (float)LEN_MIN[par[P_LENGTH] % 5]);
        if (err < be + 14.0f && nc < 6)
            cand[nc++] = i;
    }
    best = nc ? cand[tirand(nc)] : best;
    if (forced_form >= 0)
        best = forced_form % NA(FORMS);
    for (nsec = 0, n = 0; FORMS[best][nsec]; nsec++) {
        form[nsec] = FORMS[best][nsec];
        en_form[nsec] = (uint8_t)sec_kind(form[nsec]);
        en_flen[nsec] = (uint8_t)sec_bars(form[nsec]);
        n += sec_bars(form[nsec]);
    }
    form[nsec] = 0;
    en_nsec = (uint8_t)nsec;
    en_track_len_ms = (uint32_t)((float)n * bar_s * 1000.0f) + 3000u;
    en_track_ms = 0;
    pstart = en_now_ms;
    bt_v = &BEATS[sg->twelve ? p->beat12[0] : p->beat[0]];
    bt_c = &BEATS[sg->twelve ? p->beat12[1] : p->beat[1]];
    room_for_song(p);
    sec_i = bar_i = 0;
    have_prev = pushed = 0;
    bass_prev = 33;
    cho_no = ver_no = 0;
    lifted = 0;
    en_key = (uint8_t)(tonic % 12);
    en_phase = PH_BODY;
    en_section = S_INTRO;
    en_sec = en_bar = en_step = 0;
    en_nbar = (uint8_t)sec_bars('I');
    en_mel_on = 0;
    pad_open = pad_open_t = 0.8f;
    step_pos = 0.0f;
    en_tracks_played++;
}

/* ------------------------------------------------------------- timing --- */
static float swing_now;
static int dbg_bar;                              /* bars since the song began (the dump) */
static int32_t at(int tick, float ms)            /* a tick's sample: the off sixteenths come late; triplets stay put */
{
    float t = (float)tick;
    if (!sg->twelve) {
        int e = tick % 12;
        if (!(tick % 2 == 0 && tick % 6 != 0))
            t += e <= 6 ? swing_now * (float)e : swing_now * (float)(12 - e);
    } else {
        int e = tick % 6;
        t += swing_now * 0.3f * (float)(e <= 3 ? e : 6 - e);
    }
    return (int32_t)(t * tick_len + ms * 44.1f);
}
static int32_t dur(float ticks) { return (int32_t)(ticks * tick_len); }
static float hum(void) { return (frand() - 0.5f) * 3.0f; }   /* ms either way */

/* ------------------------------------------------------------- the keys --- */
/* four notes as near as can be to the last four, in the middle of the keyboard, without mud at the bottom */
typedef struct {
    uint8_t note, at, len;
} av_t;
static av_t av[2 * MAXN];                        /* the bar's tune and answers: the keys keep out of their way */
static int nav;
static void voice_keys(const chd_t *c, int from, int to, int *out)
{
    int r, d, o, i, j, v[4], best[4] = {55, 59, 62, 66};
    float bc = 1e9f;
    const int8_t *kv_ = c->k->v;
    static const int8_t SIX[4] = {4, 7, 9, 14}, SEV[4] = {0, 3, 7, 10}, ALT[4] = {0, 4, 8, 10}, DOM[4] = {0, 4, 7, 10};
    for (i = 0; i < nav; i++) {                  /* the tune rests on the root: a sixth in place of the major seventh; on */
        int e = av[i].at + av[i].len, rel = (av[i].note - c->root + 120) % 12;   /* the minor third: the root for the ninth; and so on */
        if (av[i].at < to && e > from && av[i].len >= 18) {
            if (rel == 0 && (c->k->v[2] == 11 || c->k->v[3] == 11))
                kv_ = SIX;
            if (rel == 3 && c->k == &KINDS[4])
                kv_ = SEV;
            if (rel == 4 && c->k == &KINDS[12])
                kv_ = ALT;
            if (rel == 0 && c->k == &KINDS[11])
                kv_ = DOM;
        }
    }
    for (r = 0; r < 4; r++)
        for (d = 0; d < 2; d++)
            for (o = 48; o < 72; o += 6) {
                float cost = 0.0f, mean = 0.0f;
                int p = o;
                for (i = 0; i < 4; i++) {        /* stacked up from the r'th note */
                    int pc = (c->root + kv_[(r + i) & 3]) % 12;
                    while (p % 12 != pc)
                        p++;
                    v[i] = p;
                    p++;
                }
                if (d) {                         /* opened: the second from the top an octave down */
                    int t = v[2] - 12;
                    v[2] = v[1], v[1] = v[0], v[0] = t;
                }
                if (v[0] < 48 || v[3] > 77)
                    continue;
                for (i = 0; i < 4; i++)
                    mean += 0.25f * (float)v[i];
                cost += 0.8f * fm_fabsf(mean - 62.0f);
                if (have_prev)
                    for (i = 0; i < 4; i++)
                        cost += fm_fabsf((float)(v[i] - ep_prev[i]));
                if (v[3] - v[2] == 1)
                    cost += 7.0f;
                if (v[1] - v[0] < (v[0] < 57 ? 3 : 2))
                    cost += 7.0f;
                if (v[0] < 53)
                    cost += v[0] < 50 ? 6.0f : 2.0f;
                for (i = 0; i < nav; i++)
                    if (av[i].at < to && av[i].at + av[i].len > from && av[i].len >= 9)
                        for (j = 0; j < 4; j++) {
                            int x = v[j] - av[i].note;
                            if (x == 1 || x == -1)
                                cost += av[i].len >= 18 ? 40.0f : 7.0f;
                            else if (x > 1)
                                cost += 0.6f;
                        }
                if (cost < bc) {
                    bc = cost;
                    for (j = 0; j < 4; j++)
                        best[j] = v[j];
                }
            }
    for (i = 0; i < 4; i++)
        out[i] = ep_prev[i] = best[i];
    have_prev = 1;
}
#ifdef EN_HOST
#define DBG_NOTE(t, n, v, r, l) do { if (en_dbg_note) en_dbg_note(dbg_bar, t, n, v, r, l); } while (0)
#else
#define DBG_NOTE(t, n, v, r, l) do { } while (0)
#endif

static void keys_hit(const int *v, int from, int to, int tick, float vel, int len, int roll)
{
    int i;
    float ms = 2.0f + hum();
    for (i = from; i < to; i++) {
        ev_t *e = ev_new(E_KEY, at(tick, ms));
        if (!e)
            return;
        e->note[0] = (uint8_t)v[i];
        e->vel = vel * (i == 3 ? 1.06f : i == 0 ? 0.94f : 0.90f);   /* the top sings a little */
        e->gate = dur((float)len) - (int32_t)(ms * 44.1f);
        e->a = i == from;
        ms += roll ? 15.0f + 5.0f * (float)i + 4.0f * frand() : 2.5f * frand();
        DBG_NOTE(tick, v[i], e->vel, R_KEYS, len);
    }
}

typedef struct {                                 /* a bar's chords, each from its tick */
    chd_t c[5];                                  /* (the last: the next bar's first) */
    int n, v[5][4], at[5];
} harm_t;
static harm_t hm;
static int chord_ix(int tick)
{
    int i = hm.n - 1;
    while (i > 0 && hm.at[i] > tick)
        i--;
    return i;
}

static void write_keys(const char *pat, int steps, float vel, int last)   /* the hands' pattern on the bar's chords */
{
    int i, k, ticks = steps * 6, hits[16], nh = 0;
    char ch[16];
    for (i = 0; i < steps; i++) {
        char c = pat[i];
        int change = 0;
        for (k = 1; k < hm.n; k++)
            change |= hm.at[k] == i * 6;
        if (change && c != 'R' && c != 'C')
            c = 'C';
        if (i == 0 && pushed)
            c = '.';
        if (i == 0 && !pushed && c == '.')
            c = 'R';
        if (c == 'P' && last)
            c = 't';
        if (c != '.' && nh < 16)
            ch[nh] = c, hits[nh++] = i;
    }
    pushed = 0;
    for (i = 0; i < nh; i++) {
        int t = hits[i] * 6, end = i + 1 < nh ? hits[i + 1] * 6 : ticks, x = chord_ix(t), j;
        for (j = i + 1; j < nh && ch[j] == 't'; j++)   /* the top two notes are played over the held chord */
            end = j + 1 < nh ? hits[j + 1] * 6 : ticks;
        for (j = 1; j < hm.n; j++)
            if (hm.at[j] > t && hm.at[j] < end)
                end = hm.at[j];
        switch (ch[i]) {
        case 'R': keys_hit(hm.v[x], 0, 4, t, vel, end - t, 1); break;
        case 'C': keys_hit(hm.v[x], 0, 4, t, vel * 0.90f, end - t, 0); break;
        case 'c': keys_hit(hm.v[x], 1, 4, t, vel * 0.74f, 7, 0); break;
        case 't': keys_hit(hm.v[x], 2, 4, t, vel * 0.66f, hm.at[x + 1] - t, 0); break;
        case 'P':                                /* the next bar's chord, early, held over */
            keys_hit(hm.v[hm.n], 0, 4, t, vel * 0.92f, ticks - t + ticks / 2 - 4, 0);
            pushed = 1;
            break;
        default: break;
        }
    }
}

static void write_pad(float vel)
{
    int i, k;
    for (i = 0; i < hm.n; i++) {
        ev_t *e = ev_new(E_PAD, at(hm.at[i], -0.0f));
        if (!e)
            return;
        for (k = 0; k < 4; k++) {
            int n = hm.v[i][k];
            n += k == 0 ? 12 : 0;                /* the keys' lowest goes on top */
            e->note[k] = (uint8_t)n;
            DBG_NOTE(hm.at[i], n, vel, R_PAD, (i + 1 < hm.n ? hm.at[i + 1] : en_nstep * 6) - hm.at[i]);
        }
        e->vel = vel;
    }
}

/* ------------------------------------------------------------- the bass --- */
static int bass_near(int pc, int from)           /* the nearest of its notes the synth plays well (E1 to A2) */
{
    int n, best = 0, bd = 99;
    for (n = 28; n <= 45; n++)
        if (n % 12 == pc) {
            int d = n - from;
            d = (d < 0 ? -d : d) + (n > 40 ? 3 : 0) + (n < 30 ? 1 : 0);
            if (d < bd)
                bd = d, best = n;
        }
    return best;
}
static void write_bass(const char *pat, int steps, float vel, int last)
{
    int i, k, ticks = steps * 6, root = bass_prev, nx = 0, ix0 = -1;
    struct { int t, n, slide, end; } b[17];
    for (i = 0; i < steps; i++) {
        char c = pat[i];
        int ix = chord_ix(i * 6), change = ix != ix0, n, fifth, near_next;
        ix0 = ix;
        if (change) {
            root = bass_near(hm.c[ix].bass, bass_prev);
            if (c == '_' || c == '.' || c == 'a' || c == 'A' || c == 'o' || c == 'f')
                c = i ? 'r' : 'R';
            else if (c != 'r')
                c = 'R';
        }
        if (c == '_')
            continue;
        if (c == '.') {
            if (nx && b[nx - 1].end > i * 6)
                b[nx - 1].end = i * 6;
            continue;
        }
        fifth = root + ((hm.c[ix].k->pcs >> 6 & 1) && !(hm.c[ix].k->pcs >> 7 & 1) ? 6 : 7);
        if (fifth > 43)
            fifth -= 12;
        near_next = bass_near(hm.c[ix + 1 <= hm.n ? ix + 1 : hm.n].bass, root);
        n = root;
        switch (c) {
        case '5': case 'f': n = fifth; break;
        case '8': case 'o': n = root + 12 <= 50 ? root + 12 : root; break;
        case '7': n = root + 10 <= 46 ? root + 10 : root - 2; break;
        case 'a': case 'A':
            if (last || near_next == root)
                n = fifth;
            else
                n = near_next > root ? near_next - 1 : near_next + 1;
            if (n == root)
                n = near_next > root ? near_next - 2 < root ? fifth : near_next - 2 : fifth;
            break;
        default: break;
        }
        if (nx < 17) {
            b[nx].t = i * 6, b[nx].n = n, b[nx].slide = c >= 'a' && c <= 'z', b[nx].end = ticks;
            if (nx && b[nx - 1].end > i * 6)
                b[nx - 1].end = i * 6;
            nx++;
        }
        bass_prev = root;
    }
    for (k = 0; k < nx; k++) {
        int tied = k + 1 < nx && b[k + 1].slide && b[k + 1].t == b[k].end;
        ev_t *e = ev_new(E_BASS, at(b[k].t, 4.0f));
        if (!e)
            return;
        e->note[0] = (uint8_t)b[k].n;
        e->vel = vel * (b[k].t == 0 ? 1.0f : 0.88f);
        e->a = (uint8_t)b[k].slide;
        e->gate = at(b[k].end, 0.0f) - at(b[k].t, 0.0f) + (tied ? (int32_t)(0.02f * EN_SR) : -(int32_t)(0.022f * EN_SR));
        DBG_NOTE(b[k].t, b[k].n, e->vel, R_BASS, b[k].end - b[k].t);
    }
}

/* ------------------------------------------------------------ the drums --- */
static void hit(int c, int step, float vel, float ms)
{
    ev_t *e = ev_new(E_DRUM, at(step * 6, ms));
    if (!e)
        return;
    e->a = (uint8_t)c;
    e->vel = vel;
    e->gate = (int32_t)(step_len * (c == 't' ? 2.0f : 1.0f));
    DBG_NOTE(step * 6, c, vel, R_DRUM, 0);
}
static void write_drums(const beat_t *b, int var, const char *const *fill, int busy, int kick_on, int hats_on)
{
    int i, n = b->steps;
    for (i = 0; i < n; i++) {
        char k = b->k[var][i], s = b->s[var][i], h = b->h[var][i], p = b->p[var][i];
        float ac = i % (n == 12 ? 3 : 4) == 0 ? 1.0f : 0.90f;
        if (fill) {
            k = fill[0][i] == ' ' ? k : fill[0][i];
            s = fill[1][i] == ' ' ? s : fill[1][i];
            h = fill[2][i] == ' ' ? h : fill[2][i];
            p = fill[3][i] == ' ' ? p : fill[3][i];
        }
        if (!hats_on)
            h = '.';
        if (kick_on && (k == 'X' || (k == 'x' && busy >= 20) || (k == 'o' && busy >= 60)))
            hit('K', i, k == 'X' ? 0.95f : k == 'x' ? 0.78f : 0.55f, 0.0f);
        if (s == 'X')
            hit('S', i, 0.92f + 0.05f * frand(), b->lag);
        else if (s == 'g' && busy >= 55)
            hit('g', i, 0.26f + 0.06f * frand(), 2.0f);
        else if (s == 'c')
            hit('c', i, 0.88f + 0.06f * frand(), b->lag);
        if (h == 'x' && busy >= 22)
            hit('x', i, (0.70f + 0.06f * frand()) * ac, hum());
        else if (h == '-' && busy >= 42)
            hit('x', i, 0.36f + 0.06f * frand(), hum());
        else if (h == 'o' && busy >= 35)
            hit('o', i, 0.52f, hum());
        else if (h == 'r' || h == 't')
            hit(busy >= 52 ? h : 'x', i, busy >= 52 ? 0.50f : 0.45f, hum());
        if (p == 's' && busy >= 40)
            hit('s', i, (i % (n == 12 ? 3 : 4) == (n == 12 ? 0 : 2) ? 0.85f : 0.50f) + 0.08f * frand(), hum());
        else if ((p == 'h' || p == 'l') && busy >= 50)
            hit(p, i, 0.62f + 0.14f * frand(), hum());
    }
}

/* ----------------------------------------------------------- the melody --- */
/* a long note at the end of a phrase, the second time round: the singer turns it over, down the five-note scale to a
 * note of the chord. Adds its notes after i; how many there are then */
static int turn(nt_t *t, int n, int i)
{
    static const int8_t P5[2][5] = {{0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}};
    const int8_t *s = P5[sg->mode != MODE_MAJ];
    int unit = sg->twelve ? 3 : 4, v = t[i].n, k, d = -1, oct = 0, half, land, j;
    const chd_t *c;
    while (v < 0)
        v += 12, oct -= 12;
    while (v >= 12)
        v -= 12, oct += 12;
    for (k = 0; k < 5; k++)
        if (s[k] == v)
            d = k;
    if (d < 0 || n + 4 > MAXN)
        return n;
#define P5N(x) (s[((x) + 5) % 5] + oct + ((x) >= 5 ? 12 : (x) < 0 ? -12 : 0))
    half = t[i].len / 2 - (t[i].len / 2) % (sg->twelve ? 6 : 12);
    if (t[i].len - half - unit * 3 < (sg->twelve ? 6 : 12))
        return n;
    c = &hm.c[chord_ix(t[i].at + half)];
    land = P5N(d - 2);
    for (k = 0; k < 2 && !(c->k->pcs >> ((tonic + lifted + land - c->root + 120) % 12) & 1); k++)
        land = k ? t[i].n : P5N(d - 1);          /* (or the step above it, or back where it was) */
    for (j = n + 3; j > i + 4; j--)
        t[j] = t[j - 4];
    for (k = 0; k < 4; k++) {
        t[i + 1 + k].at = (uint8_t)(t[i].at + half + unit * k);
        t[i + 1 + k].len = (uint8_t)unit;
        t[i + 1 + k].fl = 0;
    }
    t[i + 1].n = (int8_t)P5N(d + 1);
    t[i + 2].n = t[i].n;
    t[i + 3].n = (int8_t)P5N(d - 1);
    t[i + 4].n = (int8_t)land;
    t[i + 4].len = (uint8_t)(t[i].len - half - unit * 3);
    t[i].len = (uint8_t)half;
    return n + 4;
#undef P5N
}

/* line: what is written; who: LD_*, or -1 the guitar, -2 the keys; again: how likely a long note is turned over, % */
static void write_tune(const char *line, int bar, int key, int who, float vel, int back, int half, int again)
{
    nt_t t[MAXN];
    int i, tot, n = parse_tune(line, bar, sg->mode, sg->twelve, t, &tot), ticks = en_nstep * 6, k;
    for (i = 0; i < n && again; i++)
        if (t[i].len >= (sg->twelve ? 18 : 24) && (i + 1 == n ? t[i].at + t[i].len <= ticks : t[i + 1].at > t[i].at + t[i].len) && tirand(100) < again) {
            n = turn(t, n, i);
            break;
        }
    for (i = 0; i < n; i++) {
        int note = tonic + key + t[i].n, end = t[i].at + t[i].len, tied = (i + 1 < n && t[i + 1].at == end) || end == ticks;
        int same = i + 1 < n && t[i + 1].at == end && t[i + 1].n == t[i].n;
        float v = vel, lag = who >= 0 ? 12.0f : 5.0f;
        int32_t g, w0;
        if (key_up_by && !sec_key(sec_i) && half && t[i].at >= ticks / 2)
            note += key_up_by;                   /* (the turn to the last chorus is in the new key) */
        v *= 0.90f + 0.10f * (float)(t[i].len >= 24) + 0.06f * (float)(t[i].at % (sg->twelve ? 18 : 24) == 0);
        v *= t[i].len < 8 ? 0.90f : 1.0f;
        w0 = at(t[i].at, lag + hum());
        g = at(end, lag) - w0;
        g = same ? (int32_t)((float)g * 0.82f) : tied ? g + (int32_t)(0.012f * EN_SR) : (int32_t)((float)g * 0.94f);
        if (who >= 0) {
            ev_t *e = ev_new(E_LEAD, w0);
            if (!e)
                return;
            e->a = LN_TUNE;
            e->b = (uint8_t)who;
            e->note[0] = (uint8_t)note;
            e->note[1] = t[i].fl;
            e->note[2] = (uint8_t)((bar * 5 + i * 3 + i * i + line[0]) & 7);
            e->vel = v;
            e->gate = g;
            DBG_NOTE(t[i].at, note, v, R_LEAD, t[i].len);
        } else if (who == -1) {
            ev_t *e = ev_new(E_GTR, w0);
            if (!e)
                return;
            e->note[0] = (uint8_t)note;
            e->note[1] = t[i].fl & LF_SLIDE;
            e->vel = v;
            e->gate = g + (int32_t)(tied ? 0.0f : 0.15f * EN_SR);
            DBG_NOTE(t[i].at, note, v, R_GTR, t[i].len);
        } else {
            ev_t *e = ev_new(E_KEY, w0);
            if (!e)
                return;
            while (note < 67)
                note += 12;
            e->note[0] = (uint8_t)note;
            e->vel = v;
            e->a = 1;
            e->gate = g + (int32_t)(0.10f * EN_SR);
            DBG_NOTE(t[i].at, note, v, R_TUNEK, t[i].len);
        }
        if (back && t[i].len >= 12 && who >= 0) {   /* two behind it, in the chord, under the tune */
            const chd_t *c = &hm.c[chord_ix(t[i].at)];
            int m = note - 3;
            for (k = 0; k < 2; k++) {
                ev_t *e;
                while (!(c->k->pcs >> ((m - c->root + 120) % 12) & 1))
                    m--;
                e = ev_new(E_LEAD, w0 + (int32_t)(0.008f * EN_SR * (float)(k + 1)));
                if (!e)
                    return;
                e->a = (uint8_t)(LN_B1 + k);
                e->b = LD_OOH;
                e->note[0] = (uint8_t)m;
                e->note[2] = 0;
                e->vel = v * 0.80f;
                e->gate = g;
                DBG_NOTE(t[i].at, m, e->vel, R_BACK, t[i].len);
                m -= 3;
            }
        }
    }
}

/* ---------------------------------------------------------- a bar of it --- */
static void gather(int s, int b)                 /* what will be sung and answered in bar b of section s */
{
    const style_t *p = sty(style_i);
    const char *L[2] = {0, 0};
    nt_t t[MAXN];
    int i, j, n, tot, half;
    nav = 0;
    if (s < nsec && b >= sec_bars(form[s]))
        b = 0, s++;
    if (s >= nsec)
        return;
    switch (form[s]) {
    case 'I': L[0] = sg->mI; break;
    case 'V': L[0] = sg->mV, L[1] = sg->aV; break;
    case 'G': L[0] = sg->mV; break;
    case 'B': L[0] = sg->mB; break;
    case 'C': case 'L': L[0] = sg->mC, L[1] = sg->aC; break;
    case 'D': L[0] = sg->mD; break;
    default: L[0] = sg->mE; break;
    }
    half = key_up_by && s + 1 < nsec && form[s + 1] == 'L' && b == sec_bars(form[s]) - 1;
    for (j = 0; j < 2; j++) {
        if (!L[j])
            continue;
        n = parse_tune(L[j], b, sg->mode, sg->twelve, t, &tot);
        for (i = 0; i < n; i++) {
            int note = tonic + sec_key(s) + t[i].n + (half && t[i].at >= en_nstep * 3 ? key_up_by : 0);
            while (form[s] == 'I' && p->intro == I_KEYS && note < 67)
                note += 12;
            av[nav].note = (uint8_t)note;
            av[nav].at = t[i].at;
            av[nav++].len = t[i].len;
        }
    }
}

static void compose(void)
{
    const style_t *p = sty(style_i);
    char f = form[sec_i];
    int kind = sec_kind(f), nb = sec_bars(f), b = bar_i, last = b == nb - 1, steps = sg->twelve ? 12 : 16, ticks = steps * 6;
    int i, k, key, busy, vi, fin = f == 'E' && last, second, to_last;
    const beat_t *bt = kind == S_CHORUS || kind == S_BUILD ? bt_c : bt_v;
    const char *fl[4];
    const char *cp, *bp;
    static const int8_t OFS[S_N] = {-12, -4, 0, 8, -14, -20, 0, 0};
    static const float KV[S_N] = {0.48f, 0.44f, 0.52f, 0.60f, 0.50f, 0.48f, 0, 0};
    static const float PV[S_N] = {0.50f, 0.34f, 0.62f, 0.80f, 0.78f, 0.60f, 0, 0};
    static const uint8_t HEAT[S_N] = {18, 38, 60, 88, 46, 24, 0, 0};
    if (f == 'E' && !b && en_repeat_on) {        /* Repeat: back to the first verse */
        sec_i = 1, bar_i = b = 0;
        cho_no = ver_no = 0;
        f = form[1], kind = sec_kind(f), nb = sec_bars(f), last = 0, fin = 0, bt = bt_v;
        en_track_ms = 0;
        pstart = en_now_ms;
    }
    tempo_set();
    swing_now = fm_clampf(bt->swing * (float)par[P_SWING] * 0.02f, 0.0f, 0.5f);
    key = sec_key(sec_i);
    to_last = sec_i + 1 < nsec && form[sec_i + 1] == 'L';
    if (!b) {
        cho_no += kind == S_CHORUS;
        ver_no += kind == S_VERSE;
    }
    second = (kind == S_VERSE && ver_no > 1) || (kind == S_CHORUS && cho_no > 1);
    en_section = (uint8_t)kind;
    en_sec = (uint8_t)sec_i;
    en_bar = (uint8_t)b;
    en_nbar = (uint8_t)nb;
    en_step = 0;
    step_pos = 0.0f;
    en_key = (uint8_t)((tonic + key) % 12);
    lifted = key;
    en_heat = (uint8_t)(HEAT[kind] + (second ? 8 : 0) + (kind == S_BUILD ? b * 5 : 0));
    dbg_bar = 0;
    for (i = 0; i < sec_i; i++)
        dbg_bar += sec_bars(form[i]);
    dbg_bar += b;
#ifdef EN_HOST
    if (!b && en_dbg_mark)
        en_dbg_mark(dbg_bar, kind, b, f == 'G' ? "guitar verse" : f == 'L' ? key ? "last chorus, up a key" : "last chorus" : "");
#endif
    /* the harmony */
    hm.n = chords_at(sec_i, b, hm.c);
    if (hm.n < 1)
        hm.n = 1;
    chords_at(sec_i, b + 1, &hm.c[hm.n]);
    for (i = 0; i < hm.n; i++)
        hm.at[i] = i * ticks / hm.n;
    hm.at[hm.n] = ticks;
    gather(sec_i, b);
    for (i = 0; i < hm.n; i++) {
        ev_t *e = ev_new(E_CHORD, at(hm.at[i], 0.0f));
        voice_keys(&hm.c[i], hm.at[i], hm.at[i + 1], hm.v[i]);
        if (e) {
            uint32_t m = hm.c[i].k->pcs, r = hm.c[i].root;
            e->pcs = (uint16_t)((m << r | m >> (12 - r)) & 0xFFFu);
        }
#ifdef EN_HOST
        if (en_dbg_chord)
            en_dbg_chord(dbg_bar, hm.at[i], hm.c[i].k->name, hm.v[i], hm.c[i].root, hm.c[i].bass);
#endif
    }
    {                                            /* (the next bar's, for a push; the look ahead is not kept) */
        int keep[4];
        for (i = 0; i < 4; i++)
            keep[i] = ep_prev[i];
        gather(sec_i, b + 1);
        voice_keys(&hm.c[hm.n], 0, ticks / 2, hm.v[hm.n]);
        for (i = 0; i < 4; i++)
            ep_prev[i] = keep[i];
    }
    vi = b & 1;
    /* the last bar: everyone lands, and it rings */
    if (fin) {
        pushed = 0;
        keys_hit(hm.v[0], 0, 4, 0, 0.56f, ticks * 2, 1);
        write_pad(0.6f);
        write_bass("R_______________", steps, 0.78f, 1);
        if (par[P_BEAT] > 0) {
            hit('K', 0, 0.85f, 0.0f);
            hit('W', 1, 0.50f, 0.0f);
        }
        write_tune(sg->mE, 1, key, p->lead, 0.62f, 1, 0, 0);
        en_phase = PH_END;
        ring_left = (int)((float)ticks * tick_len * 1.35f);
        bar_left = 0.0f;
        bar_i++;
        return;
    }
    /* the keys: a pattern for the verse, a fuller one for the chorus */
    i = bt->comp[kind == S_VERSE ? 0 : kind == S_CHORUS ? 1 : 2] % (sg->twelve ? NA(COMP12) : NA(COMP16));
    if (kind == S_INTRO || kind == S_OUT || kind == S_BRIDGE)
        i = 0;
    cp = sg->twelve ? COMP12[i][vi] : COMP16[i][vi];
    write_keys(cp, steps, KV[kind] + (second ? 0.04f : 0.0f), last);
    /* the pad: from the second verse, and under every build, chorus and bridge */
    if (kind != S_VERSE || second || b >= 4)
        write_pad(PV[kind]);
    else if (!b)
        ev_new(E_PADOFF, 0);
    pad_open_t = kind == S_CHORUS ? 1.45f : kind == S_BUILD ? 0.9f + 0.15f * (float)b : kind == S_BRIDGE ? 1.15f : 0.85f;
    /* the bass: not in the first two bars */
    if (kind != S_INTRO || b >= 2) {
        i = bt->bass[kind == S_VERSE ? 0 : kind == S_CHORUS ? 1 : 2] % (sg->twelve ? NA(BASS12) : NA(BASS16));
        if (kind == S_BRIDGE || kind == S_INTRO || kind == S_OUT)
            i = 0;
        bp = sg->twelve ? BASS12[i][vi] : BASS16[i][vi];
        write_bass(bp, steps, kind == S_CHORUS ? 0.88f : 0.80f, last);
    }
    /* the drums */
    busy = par[P_BEAT] + OFS[kind] + (second ? 5 : 0);
    if (par[P_BEAT] > 0) {
        const char *const *fp = 0;
        int var = b % 4 == 3 ? 2 : b & 1;
        if (last && kind != S_OUT && busy >= 25) {
            if (sg->twelve) {
                const fill_t *q = &FILLS12[tirand(NFILL12)];
                fl[0] = q->k, fl[1] = q->s, fl[2] = q->h, fl[3] = q->p;
            } else {
                const fill_t *q = &FILLS[tirand(NFILL)];
                fl[0] = q->k, fl[1] = q->s, fl[2] = q->h, fl[3] = q->p;
            }
            fp = fl;
        }
        if (kind == S_INTRO && b < 2) {          /* only the top of the beat to start with */
            write_drums(bt, 0, 0, busy, 0, 1);
        } else if (kind == S_BRIDGE && b < 4) {  /* the bridge: the kick on one, the backbeat, no hats */
            hit('K', 0, 0.90f, 0.0f);
            for (k = 0; k < steps; k++)
                if (bt->s[0][k] == 'X' || bt->s[0][k] == 'c')
                    hit(bt->s[0][k] == 'X' ? 'S' : 'c', k, 0.80f, bt->lag);
        } else {
            write_drums(bt, var, fp, busy, 1, kind != S_OUT);
        }
        if (last && (kind == S_BUILD || kind == S_BRIDGE || (kind == S_INTRO && !tirand(2))) && par[P_BEAT] >= 15)
            hit('w', steps / 2, 0.55f, 0.0f);
    }
    /* who sings */
    k = p->solo;
    switch (f) {
    case 'I': write_tune(sg->mI, b, key, p->intro == I_GTR ? -1 : p->intro == I_KEYS ? -2 : k, p->intro == I_KEYS ? 0.56f : 0.58f, 0, 0, 0); break;
    case 'V':
        write_tune(sg->mV, b, key, p->lead, second ? 0.70f : 0.64f, 0, 0, second ? 25 : 0);
        if (second || b >= 4)
            write_tune(sg->aV, b, key, -1, 0.56f, 0, 0, 0);
        break;
    case 'G': write_tune(sg->mV, b, key, -1, 0.74f, 0, 0, 25); break;
    case 'B': write_tune(sg->mB, b, key, p->lead, 0.70f + 0.03f * (float)b, b >= 2, to_last && last, 0); break;
    case 'C': case 'L':
        write_tune(sg->mC, b, key, p->lead, 0.84f, second || b >= 4, to_last && last, f == 'L' ? 35 : second ? 25 : 0);
        write_tune(sg->aC, b, key, -1, 0.60f, 0, to_last && last, 0);
        break;
    case 'D': write_tune(sg->mD, b, key, k, 0.72f, 0, to_last && last, 0); break;
    default: write_tune(sg->mE, b, key, p->lead, 0.62f, 0, 0, 0); break;
    }
    bar_left += (float)ticks * tick_len;
    if (++bar_i >= nb) {
        bar_i = 0;
        sec_i++;
    }
}

/* -------------------------------------------------------------- checks --- */
#ifdef EN_HOST
#include <stdio.h>
void en_force_tune(int t) { forced_song = t; }
void en_force_form(int f) { forced_form = f; }
int en_tune_pc(int semi) { return (tonic + lifted + semi + 120) % 12; }
const char *en_plan_text(void)
{
    static char t[240];
    const style_t *p = sty(style_i);
    static const char *const LN[3] = {"talkbox", "saw", "round"}, *const GN[3] = {"clean", "wah", "nylon"};
    snprintf(t, sizeof t, "%s%s | %s, bridge %s, %s guitar, %s keys, %s, %s bass, %s, beats %d/%d | lift %d | 1=%d", form, sg->twelve ? " 12/8" : "", LN[p->lead], LN[p->solo],
             GN[p->gtr], EPS[p->ep].name, PADS[p->pad].name, BASSES[p->bass].name, KIT[p->kit].name, (int)(bt_v - BEATS), (int)(bt_c - BEATS), key_up_by, tonic);
    return t;
}
static int count_bars(const char *s)
{
    int n = 1;
    while (*s)
        n += *s++ == '|';
    return n;
}
int en_check_tunes(int verbose)
{
    static const char *const PN[6] = {"opening", "verse", "build", "chorus", "bridge", "close"};
    static const uint8_t NB[6] = {4, 8, 4, 8, 8, 2};
    int s, i, j, b, k, n, tot, bad = 0, keep = tonic;
    nt_t t[MAXN];
    tonic = 60;
    for (s = 0; s < T_N; s++) {
        const song_t *g = &SONGS[s];
        const char *H[6] = {g->hI, g->hV, g->hB, g->hC, g->hD, g->hE}, *M[6] = {g->mI, g->mV, g->mB, g->mC, g->mD, g->mE};
        const char *A[6] = {0, g->aV, 0, g->aC, 0, 0};
        int ticks = g->twelve ? 72 : 96, lo, hi;
        for (i = 0; i < 6; i++) {
            if (count_bars(H[i]) != NB[i] || count_bars(M[i]) != NB[i] || (A[i] && count_bars(A[i]) != NB[i])) {
                printf("%s, %s: chords %d, tune %d, answers %d bars of %d\n", g->name, PN[i], count_bars(H[i]), count_bars(M[i]), A[i] ? count_bars(A[i]) : 0, NB[i]);
                bad++;
                continue;
            }
            for (b = 0; b < NB[i]; b++) {
                chd_t c[5];
                int nc = parse_bar(H[i], b, 0, c);
                if (nc < 1 || nc == 3) {
                    printf("%s, %s, bar %d: chords?\n", g->name, PN[i], b + 1);
                    bad++;
                    continue;
                }
                for (j = 0; j < 2; j++) {
                    const char *L = j ? A[i] : M[i];
                    if (!L)
                        continue;
                    n = parse_tune(L, b, g->mode, g->twelve, t, &tot);
                    if (n < 0 || tot != ticks) {
                        printf("%s, %s, bar %d%s: %d ticks of %d\n", g->name, PN[i], b + 1, j ? " (answer)" : "", n < 0 ? -1 : tot, ticks);
                        bad++;
                        continue;
                    }
                    for (k = 0; k < n; k++) {    /* long notes against the chord: a half step over a chord note grinds */
                        int ci = t[k].at * nc / ticks, pc = (60 + t[k].n + 24) % 12, rel = (pc - c[ci].root + 12) % 12, x;
                        if (t[k].len < (g->twelve ? 12 : 24))
                            continue;
                        for (x = 0; x < 4; x++)
                            if ((c[ci].k->v[x] + 1) % 12 == rel && !(c[ci].k->pcs >> rel & 1)) {
                                if (verbose)
                                    printf("%s, %s, bar %d%s: note %d (%d over the root) for %d ticks on %s\n", g->name, PN[i], b + 1, j ? " (answer)" : "", k + 1, rel, t[k].len, c[ci].k->name);
                                bad += verbose ? 0 : 0;
                            }
                    }
                }
            }
        }
        tune_range(g, &lo, &hi);
        if (verbose)
            printf("%-22s %s range %d..%d\n", g->name, g->twelve ? "12/8" : "4/4 ", lo, hi);
        if (hi - lo > 26) {
            printf("%s: too wide\n", g->name);
            bad++;
        }
    }
    for (i = 0; i < G_N; i++)
        for (j = 0; j < 3; j++) {
            const char *L[4] = {BEATS[i].k[j], BEATS[i].s[j], BEATS[i].h[j], BEATS[i].p[j]};
            for (k = 0; k < 4; k++) {
                for (n = 0; L[k][n]; n++)
                    ;
                if (n != BEATS[i].steps) {
                    printf("beat %d, line %d.%d: %d steps\n", i, k, j, n);
                    bad++;
                }
            }
        }
    for (i = 0; i < NFILL + NFILL12; i++) {
        const fill_t *q = i < NFILL ? &FILLS[i] : &FILLS12[i - NFILL];
        const char *L[4] = {q->k, q->s, q->h, q->p};
        for (k = 0; k < 4; k++) {
            for (n = 0; L[k][n]; n++)
                ;
            if (n != (i < NFILL ? 16 : 12)) {
                printf("fill %d, line %d: %d steps\n", i, k, n);
                bad++;
            }
        }
    }
    for (i = 0; i < NA(BASS16) + NA(BASS12) + NA(COMP16) + NA(COMP12); i++)
        for (j = 0; j < 2; j++) {
            int q = i, want = 16;
            const char *L;
            if (q < NA(BASS16)) L = BASS16[q][j];
            else if ((q -= NA(BASS16)) < NA(BASS12)) L = BASS12[q][j], want = 12;
            else if ((q -= NA(BASS12)) < NA(COMP16)) L = COMP16[q][j];
            else L = COMP12[q - NA(COMP16)][j], want = 12;
            for (n = 0; L[n]; n++)
                ;
            if (n != want) {
                printf("pattern %d.%d: %d steps\n", i, j, n);
                bad++;
            }
        }
    tonic = keep;
    return bad;
}
#endif

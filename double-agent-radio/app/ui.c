/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * DOUBLE AGENT RADIO: ashtonwallen, 2027 */
/* DOUBLE AGENT RADIO's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the next tune
 *   ARP            on to the tune's next part        REC    HOLD: this part goes round until it is let go
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Players (how many ever come in)
 *   HOME ENV GLO   the pages: Tune, Sound, Setup     FX     Mix (SELECT steps through all four)
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           play along: the guitar, vibraphone, cimbalom, harpsichord or flute
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  its first settings */
#include "fastmath.h"

enum { V_TUNE, V_SOUND, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Tune", "Sound", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_PLAYERS, P_TREM, P_SPRING},
    {P_TONE, P_ECHO, P_HALL, P_AGE},
    {P_WIDTH, P_LENGTH, P_KEYS, K_LEDS},
    {P_LEAD, P_KEYB, P_BAND, P_RHYTHM},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Players", "Tremolo", "Spring"},
    {"Tone", "Echo", "Hall", "Age"},
    {"Width", "Length", "Key sound", "Lights"},
    {"Lead", "Keys", "Band", "Rhythm"},
};

/* the screen's colours: black bars, off-white words, and each preset's own colour for the rest */
static uint16_t accent(void);
#define K_BG RGB(10, 10, 13)
#define K_PANEL RGB(40, 40, 48)
#define K_LINE RGB(62, 62, 72)
#define K_DIM RGB(160, 160, 170)
#define K_TEXT RGB(248, 244, 234)
#define K_ACC accent()
#define K_LOW RGB(255, 84, 64)                  /* the battery at one bar or none */

static struct {
    uint8_t view, arrived;
    uint32_t btn, keys, btn_used;
    uint32_t enc_t[NE];
    uint8_t enc_run[NE];
    uint32_t down_t[NB];
    uint32_t turn_t;
    uint8_t help;                      /* a button's card is up: the button + 1 */
    uint8_t reset_done;
    uint8_t dirty;                     /* the settings changed since the last save */
    uint32_t act_t, saved_t;           /* the last touch, the last save */
    uint32_t saved_track;              /* the tune the last save kept */
    char msg[2][28];
    uint32_t msg_until;
    int8_t touched;
    uint32_t touch_until;
    uint32_t frame;
    uint32_t sig[3];
    uint32_t keys_on;                  /* the keys sounding (played along), as MIDI notes, key bit */
    /* the picture */
    uint32_t draw_t, phrase, track, seed;        /* what it was cut to, and that shot's dice */
    float hv[NHITS], go, cut_t, brass, strings, mean, note;   /* each part's last stroke, fading; how far things have slid; since the cut */
    uint32_t count[NHITS];
    uint8_t hits[NHITS], shot, flip, turn;
} ui;

/* the screen reader: a message went to it this frame, so speak() leaves what it changed be */
static uint8_t sp_said;
static struct {
    uint8_t playing;
    uint32_t play_t;
} sp_tp;
static void msg_text(const char *a, const char *b, char *t)
{
    uint32_t i, k = 0;
    for (i = 0; i < 27u && a && a[i]; i++)
        t[k++] = a[i];
    if (b && b[0])
        t[k++] = ' ';
    for (i = 0; i < 27u && b && b[i]; i++)
        t[k++] = b[i];
    while (k && t[k - 1] == '.')
        k--;
    t[k] = 0;
}
static void say_as(const char *a, const char *b, uint32_t flags)
{
    uint32_t i;
    char t[64];
    for (i = 0; i < 27u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 27u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1400u;
    if (flags && ann_on()) {
        msg_text(a, b, t);
        ann_say(t, 0, flags);
        sp_said = 1;
    }
}
static void say(const char *a, const char *b) { say_as(a, b, ANN_NOW); }
static void warn(const char *a, const char *b) { say_as(a, b, ANN_NOW | ANN_KEEP); }
void ui_say(const char *a, const char *b) { say(a, b); }

static char *cat_s(char *b, const char *s)
{
    while ((*b = *s++))
        b++;
    return b;
}
static char *cat_u(char *b, uint32_t v)
{
    char t[12];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
        *b++ = t[--n];
    *b = 0;
    return b;
}
static char *cat_time(char *b, uint32_t ms)      /* "2:05" */
{
    uint32_t s = ms / 1000u;
    b = cat_u(b, s / 60u);
    *b++ = ':';
    *b++ = (char)('0' + s % 60u / 10u);
    *b++ = (char)('0' + s % 10u);
    *b = 0;
    return b;
}

static void mark_dirty(void)
{
    ui.dirty = 1;
    ui.act_t = plat_ms();
}
int ui_dirty(void) { return ui.dirty != 0; }

/* ------------------------------------------------------------ values --- */
static int knob_get(int k)
{
    if (k < P_NPARAMS)
        return proj.par[k];
    if (k == K_LEDS)
        return proj.leds;
    return 0;
}
static void knob_range(int k, int *lo, int *hi)
{
    if (k < P_NPARAMS) {
        *lo = en_param_info(k)->lo;
        *hi = en_param_info(k)->hi;
    } else {
        *lo = 0;
        *hi = k == K_LEDS ? 2 : 0;
    }
}
static void knob_text(int k, char *b)
{
    int v = knob_get(k);
    if (k < P_NPARAMS)
        en_param_text(k, v, b);
    else if (k == K_LEDS)
        cat_s(b, v == 2 ? "Keys" : v ? "On" : "Off");
    else
        b[0] = 0;
}
static void knob_set(int k, int v)
{
    int lo, hi;
    if (k == K_NONE)
        return;
    knob_range(k, &lo, &hi);
    v = v < lo ? lo : v > hi ? hi : v;
    if (v == knob_get(k))
        return;
    if (k < P_NPARAMS) {
        proj.par[k] = (int16_t)v;
        en_set(k, v);
    } else if (k == K_LEDS) {
        proj.leds = (uint8_t)v;
    }
    mark_dirty();
}

/* knob acceleration by speed (X0X's): a few clicks are one step each; a longer quick turn speeds up */
#ifdef PLAT_HOST
#define accel_off plat_host_exact            /* the simulator's "spin": exact steps */
#else
#define accel_off 0
#endif
static int32_t accel(int role, int32_t s, int range)
{
    uint32_t now = plat_ms(), dt = now - ui.enc_t[role], a = (uint32_t)(s < 0 ? -s : s), m;
    ui.enc_t[role] = now;
    if (!a)
        return s;
    if (a > 1)
        dt /= a;
    ui.enc_run[role] = (uint8_t)(dt < 60u ? (ui.enc_run[role] + a > 255u ? 255u : ui.enc_run[role] + a) : a);
    if (range <= 24 || accel_off || ui.enc_run[role] < 4u)
        return s;
    m = dt < 12u ? 8u : dt < 25u ? 5u : dt < 45u ? 3u : 1u;
    if (range < 100 && m > 3u)
        m = 3u;
    return s * (int32_t)m;
}

static void turn(int role, int k, int32_t e)
{
    int lo, hi;
    if (!e || k == K_NONE)
        return;
    knob_range(k, &lo, &hi);
    knob_set(k, knob_get(k) + accel(role, e, hi - lo));
}

/* ------------------------------------------------------------- actions --- */
static void sp_style(void);
static void start_playing(void)
{
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
}
static void set_style(int i)                    /* the preset playing kept as it is; preset i as it was left */
{
    project_style(i);
    project_apply();
    en_hold(0);
    en_skip();                                   /* on to a new tune */
    start_playing();
    say_as("PRESET", en_style_name(proj.style), 0);
    sp_style();
    mark_dirty();
}

static void keys_off(void)
{
    int k;
    for (k = 0; k < NKEYS; k++)
        if (ui.keys_on >> k & 1u)
            en_note(53 + k + (proj.oct - 2) * 12, 0);
    ui.keys_on = 0;
}

static void set_view(int v)
{
    ui.view = (uint8_t)v;
    ui.touched = -1;
}

static void button(int b)
{
    int v;
    for (v = 0; v < NVIEWS; v++)
        if (VIEW_BTN[v] == b) {
            set_view(v);
            return;
        }
    switch (b) {
    case B_EDIT:
        en_hold(0);
        en_skip();
        say("NEXT TUNE", 0);
        start_playing();
        break;
    case B_ARP:
        en_hold(0);
        en_on();
        say("NEXT PART", 0);
        start_playing();
        break;
    case B_PLAY:
        sp_tp.playing = !en_playing;
        sp_tp.play_t = plat_ms();
        if (en_playing) {
            en_play(0);
            say("PAUSED", 0);
        } else {
            en_play(1);
            say("PLAYING", 0);
        }
        break;
    case B_REC:
        say("HOLD", en_hold_on ? "OFF" : "ON");
        en_hold(!en_hold_on);
        break;
    case B_OCTDN: case B_OCTUP: {
        int o = proj.oct + (b == B_OCTUP ? 1 : -1);
        char t[8];
        if (o < 0 || o > 4) {
            warn("KEYS OCTAVE", o < 0 ? "LOWEST" : "HIGHEST");
            break;
        }
        keys_off();
        proj.oct = (uint8_t)o;
        mark_dirty();
        t[0] = o < 2 ? '-' : '+';
        t[1] = (char)('0' + (o < 2 ? 2 - o : o - 2));
        t[2] = 0;
        say("KEYS OCTAVE", o == 2 ? "0" : t);
        break;
    }
    case B_SAVE:
        if (project_save() == 0) {
            ui.dirty = 0;
            ui.saved_t = plat_ms();
            ui.saved_track = en_track_no;
            say("SAVED", 0);
        } else {
            warn("NOT SAVED", "FLASH ERROR");
        }
        break;
    default: break;
    }
}

/* MIDI in (USB and the TRS jack): notes play along */
static void midi_in(void)
{
    uint32_t pkt;
    while (plat_midi_in(&pkt, 0)) {
        uint32_t st = (pkt >> 8) & 0xF0u, n = (pkt >> 16) & 0x7Fu, v = pkt >> 24;
        if (st == 0x90u && v)
            en_note((int)n, (int)v);
        else if (st == 0x80u || st == 0x90u)
            en_note((int)n, 0);
    }
}

/* HELP CARDS (X0X's): hold one button alone for HELP_HOLD and a card says what it does. A key, a turn or
 * another button puts it away. PLAY acts on its press; SEL, and the buttons with no job, have no card */
#define HELP_LINES 4
#define HELP_HOLD 900u
#define RESET_HOLD 1500u
static int help_lines(int b, const char *l[HELP_LINES]);
static void help_tick(uint32_t btn, uint32_t keys)
{
    uint32_t now = plat_ms();
    int i;
    const char *l[HELP_LINES];
    if (ui.help) {
        uint32_t m = 1u << (ui.help - 1);
        if (btn != m || keys || (int32_t)(ui.turn_t - ui.down_t[ui.help - 1]) > 0)
            ui.help = 0;
        return;
    }
    if (!btn || (btn & (btn - 1u)) || keys)
        return;
    for (i = 0; i < NB; i++)
        if (btn == 1u << i && i != B_PLAY && help_lines(i, l) && !(ui.btn_used & btn) &&
            now - ui.down_t[i] >= HELP_HOLD && (int32_t)(ui.turn_t - ui.down_t[i]) <= 0) {
            ui.help = (uint8_t)(i + 1);
            ui.btn_used |= btn;
        }
}

static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), ch, i;
    int32_t e;
    ch = btn ^ ui.btn;
    ui.btn = btn;
    for (i = 0; i < NB; i++) {
        uint32_t m = 1u << i;
        if (!(ch & m))
            continue;
        if (btn & m) {
            ui.btn_used &= ~m;
            ui.down_t[i] = plat_ms();
            if (i == B_SAVE)
                ui.reset_done = 0;
            if (i == B_PLAY)
                button((int)i);
        } else if (!(ui.btn_used & m) && i != B_PLAY) {
            button((int)i);
        }
    }
    ch = keys ^ ui.keys;
    ui.keys = keys;
    for (i = 0; i < NKEYS; i++)
        if (ch >> i & 1u) {
            int note = 53 + (int)i + (proj.oct - 2) * 12;   /* key 0 is F3 */
            if (keys >> i & 1u) {
                en_note(note, 96);
                ui.keys_on |= 1u << i;
            } else if (ui.keys_on >> i & 1u) {
                en_note(note, 0);
                ui.keys_on &= ~(1u << i);
            }
        }
    midi_in();
    if ((e = plat_enc(EN_SELECT)) != 0) {        /* SELECT: the pages */
        int v = (int)ui.view + (e > 0 ? 1 : -1);
        if (v >= 0 && v < NVIEWS)
            set_view(v);
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: Players, from any page */
        char t[12];
        turn(EN_ALGO, P_PLAYERS, e);
        en_param_text(P_PLAYERS, proj.par[P_PLAYERS], t);
        if (ui.view == V_TUNE) {
            ui.touched = 1;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("PLAYERS", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_style(proj.style + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                       /* held: the preset back to its first settings (not saved) */
        ui.btn_used |= 1u << B_SAVE;
        ui.help = 0;
        project_style_reset();
        project_apply();
        say("RESET", en_style_name(proj.style));
        mark_dirty();
    }
    for (i = 0; i < 4; i++)
        if ((e = plat_enc(EN_K1 + (int)i)) != 0) {
            turn(EN_K1 + (int)i, VIEW_KNOB[ui.view][i], e);
            ui.touched = (int8_t)i;
            ui.touch_until = plat_ms() + 1200u;
            ui.turn_t = plat_ms();
        }
    if (btn || keys)
        ui.act_t = plat_ms();
    help_tick(btn, keys);
}

/* ------------------------------------------------------------- screen --- */
/* three bands: the header (28 px), the picture (144), the knobs (68) */
#define HDR_H 28
#define MAIN_Y 28
#define MAIN_H 144
#define KNB_Y 172
#define KNB_H 68

static uint32_t hash(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

static void cv_round(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
{
    static const uint8_t IN[7][6] = {{0}, {1}, {1, 0}, {2, 1, 0}, {2, 1, 0, 0}, {3, 2, 1, 0, 0}, {4, 2, 1, 1, 0, 0}};
    int32_t j;
    if (r > 6)
        r = 6;
    if (r > h / 2)
        r = h / 2;
    cv_rect(x, y + r, w, h - 2 * r, c);
    for (j = 0; j < r; j++) {
        int32_t d = IN[r][j];
        cv_rect(x + d, y + j, w - 2 * d, 1, c);
        cv_rect(x + d, y + h - 1 - j, w - 2 * d, 1, c);
    }
}

static void text_c(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(cx - text_w(f, s) / 2, y, f, s, c);
}

static uint16_t mix(uint16_t a, uint16_t b, int t)   /* t 0..16: a -> b */
{
    uint32_t r, g, bl, u = (uint32_t)(t < 0 ? 0 : t > 16 ? 16 : t);
    r = ((uint32_t)(a >> 11) * (16u - u) + (uint32_t)(b >> 11) * u) >> 4;
    g = ((uint32_t)((a >> 5) & 63u) * (16u - u) + (uint32_t)((b >> 5) & 63u) * u) >> 4;
    bl = ((uint32_t)(a & 31u) * (16u - u) + (uint32_t)(b & 31u) * u) >> 4;
    return (uint16_t)(r << 11 | g << 5 | bl);
}
static int q16(float x) { return x <= 0.0f ? 0 : x >= 1.0f ? 16 : (int)(x * 16.0f + 0.5f); }

/* anti-aliased drawing (X0X's): a pixel blended over the canvas, a disc */
static void px_blend(int32_t x, int32_t y, uint16_t c, uint32_t a)
{
    uint16_t *q;
    uint32_t bg;
    y += cv_oy;
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1 || !a)
        return;
    q = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    if (a >= 16u) {
        *q = swap16(c);
        return;
    }
    bg = swap16(*q);
    *q = swap16((uint32_t)(((((c >> 11) * a + (bg >> 11) * (16u - a)) >> 4) << 11) |
                           (((((c >> 5) & 63u) * a + ((bg >> 5) & 63u) * (16u - a)) >> 4) << 5) |
                           (((c & 31u) * a + (bg & 31u) * (16u - a)) >> 4)));
}
static void disc(float cx, float cy, float r, uint16_t c)
{
    int32_t x0 = (int32_t)fm_floorf(cx - r - 1.0f), x1 = (int32_t)(cx + r + 1.0f);
    int32_t y0 = (int32_t)fm_floorf(cy - r - 1.0f), y1 = (int32_t)(cy + r + 1.0f), x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, d = fm_sqrtf(dx * dx + dy * dy);
            px_blend(x, y, c, (uint32_t)(fm_clampf(r - d + 0.5f, 0.0f, 1.0f) * 16.0f + 0.5f));
        }
}
/* atan2 in turns, 0..1 from +x going clockwise on screen (y down) */
static float turns(float y, float x)
{
    float ax = fm_fabsf(x), ay = fm_fabsf(y), a = ax < ay ? ax / (ay + 1e-9f) : ay / (ax + 1e-9f), s = a * a, r;
    r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax)
        r = 1.57079637f - r;
    if (x < 0.0f)
        r = FM_PI - r;
    if (y < 0.0f)
        r = FM_TWO_PI - r;
    return r * (1.0f / FM_TWO_PI);
}

/* the knob ring (AMB-1's): a 270-degree track, the value filled, a round handle */
static void arc(int32_t cx, int32_t cy, int32_t r, float v, uint16_t track, uint16_t fill, uint16_t bg)
{
    const float th = 3.4f, a0 = 0.375f, sweep = 0.75f;
    float ro = (float)r, ri = ro - th, rm = ro - th * 0.5f, fx = (float)cx + 0.5f, fy = (float)cy + 0.5f;
    int32_t x, y;
    v = fm_clampf(v, 0.0f, 1.0f);
    for (y = -r - 1; y <= r + 1; y++)
        for (x = -r - 1; x <= r + 1; x++) {
            float dx = (float)x, dy = (float)y, d = fm_sqrtf(dx * dx + dy * dy), t, a;
            a = fm_clampf(ro + 0.5f - d, 0.0f, 1.0f) * fm_clampf(d - ri + 0.5f, 0.0f, 1.0f);
            if (a <= 0.0f)
                continue;
            t = turns(dy, dx) - a0;
            if (t < 0.0f)
                t += 1.0f;
            t /= sweep;
            if (t > 1.0f)
                continue;
            px_blend(cx + x, cy + y, t <= v ? fill : track, (uint32_t)(a * 16.0f + 0.5f));
        }
    {
        float e0 = a0 * FM_TWO_PI, e1 = (a0 + sweep) * FM_TWO_PI, ev = (a0 + sweep * v) * FM_TWO_PI;
        disc(fx + fm_cosf(e0) * rm - 0.5f, fy + fm_sinf(e0) * rm - 0.5f, th * 0.5f, v > 0.0f ? fill : track);
        disc(fx + fm_cosf(e1) * rm - 0.5f, fy + fm_sinf(e1) * rm - 0.5f, th * 0.5f, v >= 1.0f ? fill : track);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, th * 0.5f + 1.3f, bg);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, th * 0.5f + 0.6f, fill);
    }
}

static void caps(char *d, const char *s, int n)
{
    int i;
    for (i = 0; i < n - 1 && s[i]; i++)
        d[i] = (char)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i]);
    d[i] = 0;
}

/* the battery (plat_battery): 0 (low) .. 3 bars, 4 on USB power, -1 not read yet */
#ifdef PLAT_HOST
static int8_t batt_host = -2;
static int batt(void) { return batt_host > -2 ? batt_host : plat_battery(); }
#else
#define batt() plat_battery()
#endif
#define BATT_W 20
static void draw_batt(int32_t x, int b)
{
    static const int8_t BOLT[7][2] = {{10, 2}, {9, 2}, {8, 2}, {7, 5}, {9, 2}, {8, 2}, {7, 2}};
    uint16_t c = b <= 1 ? K_LOW : K_DIM;
    int i;
    cv_round(x, 9, 18, 10, 2, c);
    cv_rect(x + 1, 10, 16, 8, K_BG);
    cv_rect(x + 18, 12, 2, 4, c);
    if (b == 4) {
        for (i = 0; i < 7; i++)
            cv_rect(x + BOLT[i][0], 10 + i, BOLT[i][1], 1, K_TEXT);
        return;
    }
    for (i = 0; i < b && i < 3; i++)
        cv_rect(x + 2 + i * 5, 11, 4, 6, b <= 1 ? K_LOW : K_ACC);
}
static const char *batt_words(int b)
{
    static const char *const W[5] = {"Battery low", "Battery one third", "Battery two thirds", "Battery full",
                                     "On USB power"};
    return b >= 0 && b <= 4 ? W[b] : 0;
}


/* the header: the preset in a tag; on the right the battery, unsaved, the tempo, HOLD while it is on */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_bpm << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)en_hold_on << 17 | (uint32_t)ui.dirty << 18 |
                                                   (uint32_t)msg << 19),
                           (uint32_t)(batt() + 1)),
                      msg ? ui.msg_until : 0u);
    if (h == ui.sig[0])
        return;
    ui.sig[0] = h;
    cv_begin(240, HDR_H, K_BG);
    if (msg) {
        int32_t x = cv_text(10, 6, &FONT_B, ui.msg[0], K_TEXT);
        cv_text(x + 8, 6, &FONT_B, ui.msg[1], K_ACC);
    } else {
        int32_t x = 232, w;
        if (batt() >= 0) {
            x -= BATT_W;
            draw_batt(x, batt());
            x -= 8;
        }
        if (ui.dirty) {
            cv_round(x - 5, 12, 5, 5, 2, K_DIM);
            x -= 11;
        }
        cat_u(t, en_bpm);
        x -= text_w(&FONT_XS, "BPM");
        cv_text(x, 8, &FONT_XS, "BPM", K_DIM);
        x -= text_w(&FONT_S, t) + 3;
        cv_text(x, 6, &FONT_S, t, en_playing ? K_TEXT : K_DIM);
        if (!en_playing) {                       /* resting: two bars */
            x -= 14;
            cv_rect(x, 9, 3, 10, K_DIM);
            cv_rect(x + 5, 9, 3, 10, K_DIM);
        }
        if (en_hold_on) {
            x -= text_w(&FONT_XS, "HOLD") + 15;
            cv_round(x, 7, text_w(&FONT_XS, "HOLD") + 8, 15, 5, K_TEXT);
            cv_text(x + 4, 7, &FONT_XS, "HOLD", K_BG);
        }
        w = text_w(&FONT_B, en_style_name(proj.style)) + 12;
        if (4 + w < x - 2) {
            cv_round(4, 4, w, 20, 6, K_ACC);
            cv_text(10, 6, &FONT_B, en_style_name(proj.style), K_BG);
        } else {
            cv_text(6, 6, &FONT_S, en_style_name(proj.style), K_ACC);
        }
    }
    cv_blit(0, 0);
}

/* ---- the picture: a film's opening titles, 1960s: flat circles, stripes, beams, keyholes and stairs, cut to another with
 * each phrase of the tune (en_phrase). Everything in it moves with the band: the steps and the slices with the beat, a
 * ball as high as the tune's note, the bars as long as each part is loud, the beams wider as the brass swells. A tune
 * begins with its name and ends on a keyhole closing. Flat colours and spans, so it costs little. Over the bars: the
 * tune's title and time, its part, who plays the tune, its key; along the bottom its parts */
#define SC_H 131                                 /* the picture and its bars; under it the strip of parts */
#define SY 19                                    /* the picture: its first row, its height */
#define SH 93
typedef struct {
    uint32_t c[4], ink, paper, acc;              /* four flat colours, the dark, the light, the screen's accent */
} look_t;
static const look_t LOOK[NSTYLES] = {
    {{0x4A1648, 0xE8386E, 0xF58A2C, 0x8C44A8}, 0x160818, 0xFFE9D2, 0xFF7C9C},   /* Velvet Trapdoor */
    {{0x1F5A48, 0xE2401E, 0xF2B632, 0x2F9A88}, 0x0A1814, 0xFFF3D6, 0xF5BE40},   /* Bad Vermouth */
    {{0x1E2C3A, 0xC8202E, 0x6C90A8, 0xDADCC8}, 0x06090E, 0xF6F2E0, 0xF06468},   /* Cimbalom Alibi */
    {{0xF4C018, 0xE03A1C, 0xFFF4D8, 0xF0841A}, 0x1A1206, 0xFFFAE8, 0xF8CC30},   /* Fast Loafers */
    {{0xF2B4BE, 0x8A1C3E, 0xDDA63E, 0xFFF1DC}, 0x2A0A18, 0xFFF6EA, 0xF7B8C4},   /* Chandelier Bug */
    {{0x9CC8D8, 0x1C4068, 0xF2F7F4, 0x5A86A6}, 0x081422, 0xF6FBFA, 0xA6D6E6},   /* Cold Dossier */
    {{0xA4BE30, 0x56267E, 0xF07E22, 0xF8F0C8}, 0x180C26, 0xFFFBE0, 0xC4DC4C},   /* Five Left Shoes */
    {{0xC41E2C, 0xF78CA0, 0x5E0C1C, 0xFFEDE2}, 0x1C0408, 0xFFF4EC, 0xFF90A2},   /* Fake Carnation */
    {{0x0F4A50, 0x40B8AA, 0xF4A878, 0xFBEBC8}, 0x08181C, 0xFFF6E0, 0x70D6C8},   /* Polite Locksmith */
    {{0xF2EADC, 0xD8261C, 0x2260B4, 0xF0B428}, 0x181414, 0xFFFDF6, 0xFF7058},   /* Loaded Dice */
    {{0xF07C1C, 0x6A2C12, 0x2AAAA2, 0xFCE8BE}, 0x200C04, 0xFFF4DC, 0xFFA650},   /* Cufflink Camera */
    {{0x2A3A64, 0x8090DC, 0xF2E26C, 0xEE7664}, 0x0A0E1E, 0xF8F6EA, 0xACB8F6},   /* Umbrella Handoff */
    {{0x0E7450, 0xE8B83C, 0xFBF2DC, 0x064430}, 0x02160E, 0xFFFAEA, 0xF2C654},   /* Champagne Decoy */
};
static uint16_t rgb(uint32_t c) { return RGB(c >> 16 & 255u, c >> 8 & 255u, c & 255u); }
static uint16_t accent(void) { return rgb(LOOK[en_style_look(proj.style)].acc); }

enum { F_TITLE, F_CLOSE, F_DOTS, F_STRIPES, F_BEAMS, F_KEYHOLE, F_BLINDS, F_SLICES, F_STEPS, F_TILES, F_BARS, NSHOT };
#define FB(f) (1u << (f))
static const uint16_t SHOTS[KD_N] = {            /* the ones that suit each kind of tune */
    FB(F_KEYHOLE) | FB(F_STEPS) | FB(F_BEAMS) | FB(F_BLINDS) | FB(F_DOTS) | FB(F_SLICES),       /* sneaking */
    FB(F_TILES) | FB(F_DOTS) | FB(F_STRIPES) | FB(F_SLICES) | FB(F_BARS) | FB(F_BLINDS),        /* the casino */
    FB(F_BEAMS) | FB(F_KEYHOLE) | FB(F_BLINDS) | FB(F_SLICES) | FB(F_STRIPES),                  /* cold */
    FB(F_STRIPES) | FB(F_STEPS) | FB(F_BARS) | FB(F_BEAMS) | FB(F_TILES),                       /* an escape */
    FB(F_SLICES) | FB(F_BLINDS) | FB(F_DOTS) | FB(F_BARS) | FB(F_KEYHOLE),                      /* a bolero */
    FB(F_SLICES) | FB(F_DOTS) | FB(F_TILES) | FB(F_STRIPES) | FB(F_STEPS),                      /* a waltz */
};
static const uint8_t PACE[KD_N] = {16, 22, 7, 34, 11, 15};   /* how fast things slide, in pixels a second */
static void cut(void)
{
    uint32_t h = en_track_rand(en_track_no * 31u + 7u, en_phrase), set = SHOTS[en_kind % KD_N] & ~FB(ui.shot), i, n = 0;
    uint8_t list[NSHOT];
    for (i = 0; i < NSHOT; i++)
        if (set >> i & 1u)
            list[n++] = (uint8_t)i;
    ui.shot = en_sc == 0 && en_track_ms < 4000u ? F_TITLE : list[(h >> 8) % n];
    ui.flip = (uint8_t)(h >> 20 & 1u);
    ui.turn = (uint8_t)((ui.turn + 1u + (h >> 22 & 1u)) & 3u);   /* (another ground than the last) */
    ui.cut_t = 0.0f;
    ui.seed = h;
}

static void scene_tick(float dt)
{
    static const float FALL[NHITS] = {6.0f, 7.0f, 1.4f, 7.0f, 4.0f, 4.0f, 3.5f, 2.5f, 3.0f, 7.0f};
    int i;
    if (en_phrase != ui.phrase || en_track_no != ui.track) {
        ui.phrase = en_phrase;
        ui.track = en_track_no;
        cut();
    }
    if (en_phase != PH_BODY && ui.shot != F_CLOSE) {
        ui.shot = F_CLOSE;
        ui.cut_t = 0.0f;
    }
    for (i = 0; i < NHITS; i++) {
        uint8_t n = en_hits[i];
        ui.hv[i] *= fm_maxf(1.0f - dt * FALL[i], 0.0f);
        if (n != ui.hits[i]) {
            ui.hv[i] += (1.0f - ui.hv[i]) * 0.85f;
            ui.hits[i] = n;
            ui.count[i]++;
        }
    }
    ui.brass += (en_brass - ui.brass) * fm_minf(dt * 9.0f, 1.0f);
    ui.strings += (en_strings - ui.strings) * fm_minf(dt * 4.0f, 1.0f);
    if (en_who != W_NONE && en_lead_pitch > 20.0f) {
        ui.mean += (en_lead_pitch - ui.mean) * fm_minf(dt * (fm_fabsf(en_lead_pitch - ui.mean) > 9.0f ? 6.0f : 0.25f), 1.0f);
        ui.note += (fm_clampf(en_lead_pitch - ui.mean, -10.0f, 10.0f) - ui.note) * fm_minf(dt * 12.0f, 1.0f);
    }
    ui.cut_t += dt;
    if (en_playing) {
        ui.go += dt * (float)PACE[en_kind % KD_N];
        if (ui.go > 61440.0f)
            ui.go -= 61440.0f;
    }
}

static void hspan(int32_t y, int32_t x0, int32_t x1, uint16_t c)   /* a row of the picture from x0 up to x1 */
{
    uint16_t *p, v = (uint16_t)swap16(c);
    if (y < 0 || y >= SH)
        return;
    x0 = x0 < 0 ? 0 : x0;
    x1 = x1 > 240 ? 240 : x1;
    for (p = &cv_px[(uint32_t)(SY + y) * cv_w + (uint32_t)x0]; x0 < x1; x0++)
        *p++ = v;
}
static void box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    for (; h > 0; h--, y++)
        hspan(y, x, x + w, c);
}
static void fspan(int32_t y, float a, float b, uint16_t c)   /* the same between two pixels: its ends softened */
{
    int32_t ia, ib;
    if (b <= a || y < 0 || y >= SH)
        return;
    ia = (int32_t)fm_floorf(a) + 1, ib = (int32_t)fm_floorf(b);
    hspan(y, ia, ib, c);
    px_blend(ia - 1, SY + y, c, (uint32_t)(((float)ia - a) * 16.0f));
    px_blend(ib, SY + y, c, (uint32_t)((b - (float)ib) * 16.0f));
}
static float chord_w(float r, float d)           /* half a circle's width, d from its middle; 0 outside it */
{
    float w = r * r - d * d;
    return w > 0.0f ? fm_sqrtf(w) : 0.0f;
}
static void ball(float cx, float cy, float r, uint16_t c)
{
    int32_t y, y0 = (int32_t)fm_floorf(cy - r), y1 = (int32_t)(cy + r) + 1;
    for (y = y0 < 0 ? 0 : y0; y < y1 && y < SH; y++) {
        float w = chord_w(r, (float)y + 0.5f - cy);
        if (w > 0.0f)
            fspan(y, cx - w, cx + w, c);
    }
}
static float ease(float x)                       /* quick, then settling */
{
    x = 1.0f - fm_clampf(x, 0.0f, 1.0f);
    return 1.0f - x * x * x;
}
static float beat_now(void) { return (float)(en_beats & 4095u) + en_beat_pos; }
static uint32_t pick(uint32_t i) { return en_track_rand(ui.seed, i); }   /* the shot's own dice */

static uint32_t lum(uint16_t c) { return (c >> 11) * 4u + (c >> 5 & 63u) * 4u + (c & 31u); }
static uint16_t pop(const look_t *k, uint16_t ground) { return rgb(lum(ground) > 268u ? k->ink : k->paper); }   /* stands out on it */

static void shot_title(const look_t *k, const uint16_t *c)   /* the tune's name, a line at a time, beside a striped disc */
{
    char t[3][16], all[28];
    const char *s = en_title(en_song);
    int n = 0, i, len = 0;
    int32_t y;
    float in = ease(ui.cut_t * 1.6f), cx = 300.0f - 104.0f * in + 2.0f * ui.hv[HIT_BONGO], r = 47.0f + 3.0f * ui.hv[HIT_KICK], sl = ui.go * 0.5f;
    for (y = 0; y < SH; y++) {
        int32_t b = (int32_t)((float)y + sl) % 16;
        hspan(y, 0, 240, c[0]);
        fspan(y, cx - chord_w(r, (float)y - 46.0f), cx + chord_w(r, (float)y - 46.0f), b < 8 ? c[1] : c[2]);
    }
    for (i = 0; i < 3; i++)
        t[i][0] = 0;
    caps(all, s, sizeof all);
    for (i = 0; all[i] && n < 3;) {              /* words into lines of twelve letters or so */
        int w = 0;
        while (all[i + w] && all[i + w] != ' ')
            w++;
        if (len && len + 1 + w > 12) {
            n++, len = 0;
            if (n == 3)
                break;
        }
        if (len)
            t[n][len++] = ' ';
        while (w-- && len < 15)
            t[n][len++] = all[i++];
        t[n][len] = 0;
        while (all[i] == ' ')
            i++;
    }
    n = n < 3 ? n + 1 : 3;
    for (i = 0; i < n; i++)
        if (ui.cut_t > 0.25f + 0.45f * (float)i)
            cv_text(12, SY + 46 - 13 * n + 26 * i, &FONT_M, t[i], pop(k, c[0]));
}
static void keyhole(float cx, float cy, float s, uint16_t wall, uint16_t rim)   /* everything but what is seen through it */
{
    int32_t y;
    for (y = 0; y < SH; y++) {
        float d = ((float)y + 0.5f - cy) / fm_maxf(s, 0.01f), w = chord_w(20.0f, d + 12.0f);
        if (d > 2.0f && d < 30.0f)
            w = fm_maxf(w, 7.5f + (d - 2.0f) * 0.34f);
        w *= s;
        if (w <= 0.5f) {
            hspan(y, 0, 240, wall);
            continue;
        }
        fspan(y, -2.0f, cx - w, wall);
        fspan(y, cx + w, 242.0f, wall);
        fspan(y, cx - w - 4.0f, cx - w, rim);
        fspan(y, cx + w, cx + w + 4.0f, rim);
    }
}
static void behind_it(const uint16_t *c, uint16_t light, float cx)   /* the next room: pillars going by, a ball on the beat */
{
    int32_t y, i;
    float b = en_beat_pos, bx = ui.go * 1.3f;
    for (y = 0; y < SH; y++)
        hspan(y, 0, 240, y < 72 ? c[1] : c[3]);
    bx -= fm_floorf(bx * (1.0f / 306.0f)) * 306.0f;
    for (i = 0; i < 18; i++)
        box((int32_t)((float)i * 34.0f - bx), 0, 13, 72, c[2]);
    ball(cx, 62.0f - 34.0f * 4.0f * b * (1.0f - b), 10.0f, light);
}
static void shot_keyhole(const look_t *k, const uint16_t *c, float s, float cx)
{
    behind_it(c, pop(k, c[1]), cx);
    keyhole(cx, 48.0f, s, c[0], rgb(k->ink));
}
static void shot_dots(const look_t *k, const uint16_t *c)   /* rows of discs sliding past each other; one lights on each beat */
{
    int32_t y, r, i, on = (int32_t)(en_beats % 7u);
    for (y = 0; y < SH; y++)
        hspan(y, 0, 240, c[0]);
    for (r = 0; r < 3; r++) {
        float off = ui.go * (r == 1 ? -0.8f : 0.8f) + (float)r * 20.0f, rad = 12.5f + (r == 0 ? 2.5f * ui.hv[HIT_KEYS] : r == 1 ? 2.5f * ui.hv[HIT_LEAD] : 2.5f * ui.hv[HIT_BASS]);
        int32_t base = (int32_t)fm_floorf(off * (1.0f / 40.0f));
        off -= (float)base * 40.0f;
        for (i = -1; i < 7; i++) {
            int32_t id = i - base;               /* (a disc keeps its colour as it goes) */
            uint16_t q = c[1 + ((uint32_t)(id * 5 + r * 2) % 3u)];
            if (r == 1 && i == on)
                q = pop(k, c[0]);
            ball((float)i * 40.0f + off + 20.0f, 15.5f + 31.0f * (float)r, r == 1 && i == on ? rad + 2.0f : rad, q);
        }
    }
}
static void shot_stripes(const look_t *k, const uint16_t *c)   /* stripes going by, a ball over them as high as the tune */
{
    static const uint8_t W[8] = {26, 9, 40, 14, 20, 7, 33, 11};   /* (160 altogether) */
    int32_t y, i, sw = (int32_t)(ui.count[HIT_SNARE] & 1u);
    float off = ui.go * 1.4f, lean = ui.flip ? 0.42f : -0.42f, by = 46.0f - 3.4f * ui.note;
    off -= fm_floorf(off * (1.0f / 160.0f)) * 160.0f;
    for (y = 0; y < SH; y++) {
        float x = -off - 42.0f + lean * (float)(y - 46);
        hspan(y, 0, 240, c[0]);
        for (i = 0; x < 240.0f; i++) {
            float w = (float)W[i & 7] + (i & 1 ? 4.0f * ui.hv[HIT_BASS] : 0.0f);
            if (i & 1)
                fspan(y, x, x + w, c[1 + (uint32_t)((i >> 1) + sw) % 3u]);
            x += (float)W[i & 7];
        }
    }
    ball(120.0f + 70.0f * (en_phrase_pos * 2.0f - 1.0f) * (ui.flip ? -1.0f : 1.0f), by, 15.0f + 4.0f * ui.hv[HIT_LEAD], rgb(k->ink));
    ball(120.0f + 70.0f * (en_phrase_pos * 2.0f - 1.0f) * (ui.flip ? -1.0f : 1.0f), by, 11.0f + 4.0f * ui.hv[HIT_LEAD], rgb(k->paper));
}
static void swap(uint16_t *a, uint16_t *b)
{
    uint16_t t = *a;
    *a = *b, *b = t;
}
static void shot_beams(const look_t *k, const uint16_t *c)   /* two searchlights over the roofs */
{
    static const uint8_t ROOF[10] = {22, 30, 17, 26, 12, 34, 20, 28, 15, 24};
    float b = beat_now(), w = 0.13f + 0.10f * ui.brass + 0.05f * ui.hv[HIT_CYM];
    float a0 = 0.55f + 0.42f * fm_sinf(b * 0.196f + (float)(ui.seed & 7u)), a1 = -0.5f + 0.40f * fm_sinf(b * 0.153f + 2.0f);
    float l0 = fm_tanf(a0 - w), r0 = fm_tanf(a0 + w), l1 = fm_tanf(a1 - w), r1 = fm_tanf(a1 + w);
    uint16_t g = rgb(k->ink), sky = c[0], l = c[1], m = c[2], e = c[3];   /* the night is the darkest colour, the beams the lightest */
    int32_t y, i, j;
    if (lum(l) < lum(sky))
        swap(&l, &sky);
    if (lum(m) < lum(sky))
        swap(&m, &sky);
    if (lum(e) < lum(sky))
        swap(&e, &sky);
    if (lum(l) < lum(e))
        swap(&l, &e);
    if (lum(m) < lum(e))
        swap(&m, &e);
    for (y = 0; y < SH; y++) {
        float d = (float)(SH + 6 - y), x0 = 40.0f + l0 * d, x1 = 40.0f + r0 * d, x2 = 200.0f + l1 * d, x3 = 200.0f + r1 * d;
        hspan(y, 0, 240, sky);
        fspan(y, x0, x1, l);
        fspan(y, x2, x3, m);
        fspan(y, fm_maxf(x0, x2), fm_minf(x1, x3), rgb(k->paper));
    }
    ball(ui.flip ? 52.0f : 190.0f, 24.0f - 0.8f * ui.note, 10.0f + 3.0f * ui.hv[HIT_LEAD], e);
    for (i = 0; i < 10; i++) {                   /* roofs, and a window or two that changes as the keyboards play */
        uint32_t h = pick((uint32_t)i + 40u);
        int32_t t = SH - ROOF[(i + (int32_t)(ui.seed & 7u)) % 10], lit = (int32_t)((ui.count[HIT_KEYS] >> 1) + (h & 15u)) % 6;
        box(i * 24, t, 24, SH - t, g);
        for (j = 0; j < 4; j++)
            if (j == lit && t + 5 + (j >> 1) * 9 < SH - 4)
                box(i * 24 + 5 + (j & 1) * 9, t + 5 + (j >> 1) * 9, 5, 5, l);
    }
}
static void shot_blinds(const look_t *k, const uint16_t *c)   /* a blind opening and closing over a big disc */
{
    float open = 0.5f - 0.5f * fm_cosf(FM_TWO_PI * (0.10f + 0.90f * en_phrase_pos)), cx = 120.0f + (ui.flip ? -1.0f : 1.0f) * (70.0f - 140.0f * en_phrase_pos), th;
    int32_t y;
    open = fm_clampf(0.10f + 0.80f * open + 0.10f * ui.hv[HIT_KICK], 0.0f, 1.0f);
    th = 13.0f * (1.0f - open) + 2.0f;
    for (y = 0; y < SH; y++) {
        int32_t s = y % 13;
        float w = chord_w(36.0f + 3.0f * ui.hv[HIT_BASS], (float)y - 46.0f);
        if ((float)s < th) {
            hspan(y, 0, 240, s == 0 ? rgb(k->ink) : c[2]);
        } else {
            hspan(y, 0, 240, c[0]);
            fspan(y, cx - w, cx + w, c[1]);
        }
    }
    box(40, 0, 2, SH, rgb(k->ink));              /* (its cords) */
    box(198, 0, 2, SH, rgb(k->ink));
}
static void shot_slices(const uint16_t *c)       /* a disc in slices that slide into place, its colours changing over halfway */
{
    int32_t y;
    float p = ease(en_phrase_pos * 1.25f), mid = 120.0f + (ui.flip ? -24.0f : 24.0f) * (1.0f - p), r = 40.0f + 4.0f * ui.brass + 2.0f * ui.hv[HIT_KICK];
    for (y = 0; y < SH; y++) {
        int32_t s = y / 13;
        float w = chord_w(r, (float)y - 45.5f), o = ((float)((pick((uint32_t)s) >> 6) % 100u) - 50.0f) * 1.7f * (1.0f - p), x;
        if (((int32_t)en_beats & 7) == s)
            o += 9.0f * (1.0f - ease(en_beat_pos * 1.6f)) * (s & 1 ? 1.0f : -1.0f);
        x = 120.0f + o;
        hspan(y, 0, 240, c[1]);
        fspan(y, -2.0f, mid, c[0]);
        if (w > 0.0f) {
            fspan(y, x - w, fm_minf(x + w, mid), c[2]);
            fspan(y, fm_maxf(x - w, mid), x + w, c[3]);
        }
    }
}
static void shot_steps(const look_t *k, const uint16_t *c)   /* a ball going down the stairs, a step a beat */
{
    int32_t y, i, ns = en_beats_bar == 4 ? 8 : en_beats_bar == 5 ? 5 : 6, wd = 240 / ns, dy = 80 / ns, n = (int32_t)(en_beats % (uint32_t)ns), x;
    float p = en_beat_pos, bx, by;
    for (y = 0; y < SH; y++)
        hspan(y, 0, 240, c[0]);
    ball(ui.flip ? 62.0f : 178.0f, 23.0f, 16.0f + 3.0f * ui.strings + 2.0f * ui.hv[HIT_LEAD], c[3]);
    for (i = 0; i < ns; i++) {
        int32_t t = 20 + i * dy;
        x = ui.flip ? 240 - (i + 1) * wd : i * wd;
        box(x, t, wd, SH - t, i == n && p < 0.6f ? c[2] : c[1]);
        box(x, t, wd, 3, rgb(k->ink));
        box(ui.flip ? x - 3 : x + wd, t, 3, dy + 3, rgb(k->ink));
    }
    bx = ((float)n + 0.5f + p) * (float)wd;
    by = 12.0f + (float)dy * ((float)n + p * p) - 56.0f * p * (1.0f - p);
    ball(ui.flip ? 240.0f - bx : bx, by, 8.0f, pop(k, c[0]));
}
static void tile(int32_t x, int32_t y, uint32_t h, const uint16_t *c)   /* a 30 by 31 tile: a disc, a quarter of one, stripes, a corner */
{
    uint16_t a = c[h & 3u], b = c[((h & 3u) + 1u + (h >> 2) % 3u) & 3u];
    int32_t j;
    for (j = 0; j < 31; j++) {
        float w;
        hspan(y + j, x, x + 30, a);
        switch (h >> 5 & 7u) {
        case 0: case 1:
            w = chord_w(11.0f, (float)j - 15.0f);
            if (w > 0.0f)
                fspan(y + j, (float)x + 15.0f - w, (float)x + 15.0f + w, b);
            break;
        case 2:
            w = chord_w(30.0f, (float)j);
            hspan(y + j, x, x + (int32_t)w, b);
            break;
        case 3:
            w = chord_w(30.0f, (float)(30 - j));
            hspan(y + j, x + 30 - (int32_t)w, x + 30, b);
            break;
        case 4:
            if (j / 5 & 1)
                hspan(y + j, x, x + 30, b);
            break;
        case 5: hspan(y + j, x, x + j, b); break;
        case 6: hspan(y + j, x + 15, x + 30, b); break;
        default: break;
        }
    }
}
static void shot_tiles(const uint16_t *c)        /* a wall of tiles, one or two of them turning with every chord */
{
    uint32_t n = ui.count[HIT_KEYS] + ui.count[HIT_SNARE], i, j;
    for (i = 0; i < 24u; i++) {
        uint32_t age = 0;
        for (j = 0; j < 12u; j++)                /* (which of the last twelve strokes turned this one) */
            if (pick(n - j) % 24u == i) {
                age = n - j + 1u;
                break;
            }
        tile((int32_t)(i % 8u) * 30, (int32_t)(i / 8u) * 31, pick(i + 100u) ^ (age * 2654435761u >> 9), c);
    }
}
static void shot_bars(const look_t *k, const uint16_t *c)   /* the band as bars, each as long as its player is loud */
{
    static const uint8_t WHO[7] = {HIT_BASS, HIT_KICK, HIT_KEYS, HIT_LEAD, HIT_BRASS, HIT_SNARE, HIT_BONGO};
    int32_t y, i;
    float len[7];
    for (i = 0; i < 7; i++) {
        float v = ui.hv[WHO[i]];
        if (WHO[i] == HIT_BRASS)
            v = fm_maxf(v, ui.brass);
        len[i] = 24.0f + 58.0f * v;
    }
    for (y = 0; y < SH; y++) {
        hspan(y, 0, 240, c[0]);
        for (i = 0; i < 7; i++) {
            float x = 18.0f + 32.0f * (float)i + 0.16f * (float)(y - 46) * (i & 1 ? 1.0f : -1.0f), w = 9.0f;
            if ((i ^ ui.flip) & 1 ? (float)y < len[i] : (float)(SH - 1 - y) < len[i])
                fspan(y, x - w, x + w, WHO[i] == HIT_LEAD ? pop(k, c[0]) : c[1 + i % 3]);
        }
    }
}

#ifdef PLAT_HOST
static int shot_host = -1;                       /* the simulator's "shotis N" */
#endif
static void picture(const look_t *k)
{
    uint16_t c[4];
    int32_t i, y;
#ifdef PLAT_HOST
    if (shot_host >= 0)
        ui.shot = (uint8_t)(shot_host % NSHOT);
#endif
    for (i = 0; i < 4; i++)                      /* which colour is the ground goes round with the cuts */
        c[i] = rgb(k->c[(uint32_t)(i + (ui.shot <= F_CLOSE ? 0 : ui.turn)) & 3u]);
    switch (ui.shot) {
    case F_TITLE: shot_title(k, c); break;
    case F_CLOSE: shot_keyhole(k, c, 1.35f * (1.0f - fm_clampf(ui.cut_t * 0.22f, 0.0f, 1.0f)), 120.0f); break;   /* the end */
    case F_DOTS: shot_dots(k, c); break;
    case F_STRIPES: shot_stripes(k, c); break;
    case F_BEAMS: shot_beams(k, c); break;
    case F_KEYHOLE: shot_keyhole(k, c, 1.18f + 0.22f * en_phrase_pos + 0.08f * ui.brass, 120.0f + (ui.flip ? 34.0f : -34.0f) * (1.0f - en_phrase_pos)); break;
    case F_BLINDS: shot_blinds(k, c); break;
    case F_SLICES: shot_slices(c); break;
    case F_STEPS: shot_steps(k, c); break;
    case F_TILES: shot_tiles(c); break;
    default: shot_bars(k, c); break;
    }
    if (ui.cut_t < 0.22f && (ui.seed >> 24 & 1u) && ui.shot > F_CLOSE) {   /* now and then it comes in through closing strips */
        int32_t w = (int32_t)(30.0f * (1.0f - ui.cut_t * (1.0f / 0.22f)));
        for (y = 0; y < SH; y++)
            for (i = 0; i < 8; i++)
                hspan(y, i * 30, i * 30 + w, rgb(k->ink));
    }
}

/* the tune's parts along the bottom: the taller, the more of them are playing; what is done is filled */
static void draw_parts(void)
{
    int i, tot = 0, x = 8, acc = 0, n = en_nsc;
    int32_t at;
    cv_rect(0, SC_H, 240, MAIN_H - SC_H, K_BG);
    for (i = 0; i < n; i++)
        tot += en_sclen[i];
    if (!tot)
        return;
    at = 8 + (int32_t)en_pos * 224 / 65535;
    for (i = 0; i < n; i++) {
        int x1, h = 2 + 2 * en_scforce[i], w, y;
        acc += en_sclen[i];
        x1 = 8 + acc * 224 / tot;
        w = x1 - x - 1;
        y = SC_H + 11 - h;
        cv_rect(x, y, w < 1 ? 1 : w, h, K_LINE);
        if (at > x)
            cv_rect(x, y, at - x < w ? at - x : w, h, i == en_sc ? K_ACC : K_DIM);
        x = x1;
    }
    cv_rect(at - 1, SC_H + 1, 2, 11, K_TEXT);
}
static char *key_name(char *b)                   /* "E minor" */
{
    b = cat_s(b, EN_NOTE_NAME[en_key % 12]);
    return cat_s(b, en_minor ? " minor" : " major");
}

static void draw_scene(void)
{
    char t[16];
    cv_begin(240, MAIN_H, K_BG);
    picture(&LOOK[en_style_look(proj.style)]);
    cv_text(8, 1, &FONT_S, en_title(en_song), K_TEXT);
    if (en_phase != PH_GAP) {
        cat_time(t, en_track_ms);
        cv_text(232 - text_w(&FONT_S, t), 1, &FONT_S, t, K_DIM);
        cv_text(8, SC_H - 18, &FONT_S, en_section_name(en_section), K_ACC);
        if (en_who != W_NONE && en_phase == PH_BODY)
            cv_text(16 + text_w(&FONT_S, en_section_name(en_section)), SC_H - 18, &FONT_S, en_who_name(en_who), K_TEXT);
        key_name(t);
        cv_text(232 - text_w(&FONT_S, t), SC_H - 18, &FONT_S, t, K_DIM);
    }
    draw_parts();
}

/* a button's card (help_tick): its name, then what it does. A line starting with a space goes on from the one
 * before (a screen reader joins them: sp_line) */
static const char *const BTN_LABEL[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                          "PLAY", "REC", "OCT-", "OCT+"};
static int help_lines(int b, const char *l[HELP_LINES])
{
    int n = 0;
#define L(t) (l[n++] = (t))
    switch (b) {
    case B_HOME: L("TUNE PAGE"); L("TEMPO, PLAYERS,"); L(" TREMOLO, SPRING"); break;
    case B_ENV: L("SOUND PAGE"); L("TONE, ECHO, HALL, AGE"); break;
    case B_GLO: L("SETUP PAGE"); L("WIDTH, LENGTH,"); L(" KEY SOUND, LIGHTS"); break;
    case B_FX: L("MIX PAGE"); L("LEAD, KEYS, BAND, RHYTHM"); break;
    case B_EDIT: L("NEXT TUNE"); break;
    case B_ARP: L("NEXT PART OF THE TUNE"); break;
    case B_REC: L("HOLD: STAY IN THIS PART"); L("PRESS AGAIN TO MOVE ON"); break;
    case B_OCTDN: L("KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVE"); L("KEEP HOLDING: RESET"); L(" THIS PRESET"); break;
    case B_SEL: L("SELECT: PAGES"); L("PRESETS: CHOOSE A PRESET"); L("ALGORITHM: PLAYERS"); break;
    default: break;
    }
#undef L
    return n;
}

static void draw_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    cv_round(16, 14, 208, 116, 6, K_PANEL);
    cv_round(16, 14, 208, 26, 6, K_ACC);
    cv_rect(16, 34, 208, 6, K_ACC);
    text_c(120, 18, &FONT_B, BTN_LABEL[ui.help - 1], K_BG);
    for (k = 0; k < n; k++)
        text_c(120, 50 + k * 20, &FONT_S, l[k] + (l[k][0] == ' '), K_TEXT);
}

static void draw_main(void)
{
    uint32_t now = plat_ms(), h;
    float dt = (float)(now - ui.draw_t) * 0.001f;
    if (ui.frame % 3u)                           /* 20 frames a second */
        return;
    ui.draw_t = now;
    if (dt > 0.2f)
        dt = 0.2f;
    scene_tick(dt);
    if (ui.help) {
        h = hash(0x48454C50u, ui.help | (uint32_t)proj.style << 8);
        if (h != ui.sig[1]) {
            ui.sig[1] = h;
            cv_begin(240, MAIN_H, K_BG);
            draw_help();
            cv_blit(0, MAIN_Y);
        }
        return;
    }
    ui.sig[1] = 0;
    draw_scene();                                /* (always moving) */
    cv_blit(0, MAIN_Y);
}

/* the knob strip (X0X's): a rule with the page's name and its dots; a cell a knob: name, ring (or pips), value */
static void draw_knobs(void)
{
    uint32_t h = hash(2166136261u, ui.view | (uint32_t)(uint8_t)ui.touched << 8 | (uint32_t)proj.style << 16), i;
    int now_touch = plat_ms() < ui.touch_until;
    for (i = 0; i < 4; i++)
        h = hash(h, (uint32_t)knob_get(VIEW_KNOB[ui.view][i]));
    h = hash(h, (uint32_t)now_touch);
    if (h == ui.sig[2])
        return;
    ui.sig[2] = h;
    cv_begin(240, KNB_H, K_BG);
    {
        char t[12];
        int k;
        int32_t xd = 237 - NVIEWS * 7, xt;
        caps(t, VIEW_NAME[ui.view], sizeof t);
        xt = xd - 6 - text_w(&FONT_XS, t);
        cv_rect(4, 5, xt - 9, 1, K_LINE);
        cv_text(xt, -1, &FONT_XS, t, K_ACC);
        for (k = 0; k < NVIEWS; k++)
            cv_round(xd + k * 7, 3, 5, 5, 2, k == ui.view ? K_ACC : K_LINE);
    }
    for (i = 0; i < 4; i++) {
        int k = VIEW_KNOB[ui.view][i], lo, hi, v, hot = now_touch && ui.touched == (int)i;
        int32_t x = (int32_t)i * 60, cx = x + 30;
        char t[16];
        uint16_t bg = hot ? K_PANEL : K_BG, fill = hot ? K_ACC : mix(K_ACC, K_BG, 3);
        if (k == K_NONE)
            continue;
        if (i)
            cv_rect(x, 16, 1, 46, K_LINE);
        if (hot)
            cv_round(x + 3, 11, 54, 57, 6, K_PANEL);
        knob_range(k, &lo, &hi);
        v = knob_get(k);
        caps(t, KNOB_LABEL[ui.view][i], sizeof t);
        text_c(cx, 12, &FONT_XS, t, hot ? K_TEXT : K_DIM);
        if (hi - lo < 6) {
            int n = hi - lo + 1, j, pw = n > 4 ? 6 : 9, gap = 3, w0 = n * (pw + gap) - gap;
            for (j = 0; j < n; j++)
                cv_round(cx - w0 / 2 + j * (pw + gap), 33, pw, 8, 2, j == v - lo ? fill : K_LINE);
        } else {
            arc(cx, 37, 12, hi > lo ? (float)(v - lo) / (float)(hi - lo) : 0.0f, K_LINE, fill, bg);
        }
        knob_text(k, t);
        text_c(cx, 50, text_w(&FONT_B, t) > 56 ? &FONT_S : &FONT_B, t, hot ? K_ACC : K_TEXT);
    }
    cv_blit(0, KNB_Y);
}

/* the lights: the page's button, PLAY, HOLD; the chord's notes on the keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = en_chord_pcs;
    b |= 1u << VIEW_BTN[ui.view];
    if (en_playing)
        b |= 1u << B_PLAY;
    if (en_hold_on)
        b |= 1u << B_REC;
    if (proj.leds && en_playing && en_phase != PH_GAP)
        for (i = 0; i < NKEYS; i++)
            if (pcs >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k | ui.keys);
}

/* AUTOSAVE (the flash wears, and a write can glitch the sound): the settings once the knobs have rested 10 s, at
 * most every 5 minutes; the count of power-ons at most hourly. Both at a quiet moment: a tune's ending or the gap
 * after it, or resting. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_TRACK 3600000u
static void autosave(void)
{
    uint32_t now = plat_ms(), since = now - ui.saved_t;
    int quiet = !en_playing || en_phase == PH_GAP || en_phase == PH_END, want;
    if (!quiet || ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_REST)
        return;
    want = (ui.dirty && since >= AUTOSAVE_SETTINGS) || (en_track_no != ui.saved_track && since >= AUTOSAVE_TRACK);
    if (!want)
        return;
    if (project_save() == 0) {
        ui.dirty = 0;
        ui.saved_track = en_track_no;
    }
    ui.saved_t = now;                            /* (a failed save waits its turn too) */
}

/* ------------------------------------------------------ screen reader --- */
/* The screen as text for a screen reader (announce.c; fm1-reader): a page once it settles, with its knobs; a
 * knob as it turns; a help card as it comes up; each new tune (its title, key, tempo); playing and paused; what a
 * button did (say). WHERE is the whole screen in two: the page and the header, then the tune and how far in. */
static struct {
    uint8_t view, help, started;
    int16_t val[4];
    uint32_t track;
} sp;
static char sp_buf[ANN_MAX + 1];
static uint32_t sp_n;

static void sp_cat(const char *s)
{
    while (*s && sp_n < ANN_MAX)
        sp_buf[sp_n++] = *s++;
    sp_buf[sp_n] = 0;
}
static void sp_int(uint32_t v)
{
    char t[12];
    cat_u(t, v);
    sp_cat(t);
}
static void sp_knob(int view, int i)
{
    char t[16];
    sp_cat(KNOB_LABEL[view][i]);
    sp_cat(" ");
    knob_text(VIEW_KNOB[view][i], t);
    sp_cat(t);
}
static void sp_page(int all)
{
    int i;
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(VIEW_NAME[ui.view]);
    sp_cat(" page");
    for (i = 0; i < 4; i++) {
        sp_cat(i ? ", " : ": ");
        sp_knob(ui.view, i);
    }
    if (!all)
        return;
    sp_cat(". Preset ");
    sp_cat(en_style_name(proj.style));
    sp_cat(sp_tp.playing ? ", playing" : ", paused");
    if (en_hold_on)
        sp_cat(", hold on");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}
static void sp_track_text(void)                  /* "Table Nine, in C minor, 138 BPM" */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(en_title(en_song));
    sp_cat(", in ");
    {
        char t[16];
        key_name(t);
        sp_cat(t);
    }
    sp_cat(", ");
    sp_int(en_bpm);
    sp_cat(" BPM");
}
static void sp_record(void)                      /* WHERE's second part: the tune, its part, who plays it, how far */
{
    char t[12];
    sp_track_text();
    if (en_phase == PH_GAP) {
        sp_cat(". Between tunes");
        return;
    }
    sp_cat(". ");
    sp_cat(en_section_name(en_section));
    if (en_who != W_NONE && en_phase == PH_BODY) {
        sp_cat(", ");
        sp_cat(en_who_name(en_who));
    }
    sp_cat(". ");
    cat_time(t, en_track_ms);
    sp_cat(t);
    sp_cat(" of ");
    cat_time(t, en_track_len_ms);
    sp_cat(t);
}
static void sp_line(const char *s)
{
    char p = sp_n ? sp_buf[sp_n - 1] : 0;
    if (*s == ' ')
        s++;
    else if (p != ',' && p != ':')
        sp_cat(".");
    sp_cat(" ");
    sp_cat(s);
}
static void sp_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(BTN_LABEL[ui.help - 1]);
    sp_cat(" button");
    for (k = 0; k < n; k++)
        sp_line(l[k]);
}
static void sp_style_text(void)
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("PRESET ");
    sp_cat(en_style_name(proj.style));
}
static void sp_style(void)
{
    if (!ann_on())
        return;
    sp_style_text();
    ann_say(sp_buf, 0, ANN_NOW);
    sp_said = 1;
}
static void sp_snap(void)
{
    int i;
    for (i = 0; i < 4; i++)
        sp.val[i] = (int16_t)knob_get(VIEW_KNOB[ui.view][i]);
    sp.view = ui.view;
    sp.help = ui.help;
    sp.track = en_track_no;
}

static void speak(void)
{
    uint32_t now = plat_ms();
    int where = ann_where(), i, changed = -1;
    if (!ann_on()) {
        sp.started = 0;
        sp_said = 0;
        return;
    }
    if (!sp.started || where) {
        sp.started = 1;
        sp_snap();
        if (ui.help) {
            sp_help();
            ann_say(sp_buf, 0, ANN_NOW);
            sp_page(1);
        } else {
            sp_page(1);
            ann_say(sp_buf, 0, ANN_NOW);
            sp_record();
        }
        ann_say(sp_buf, 0, 0);
        sp_said = 0;
        return;
    }
    if (sp_said) {
        sp_said = 0;
        sp_snap();
        return;
    }
    if (en_playing != sp_tp.playing && now - sp_tp.play_t > 150u) {
        sp_tp.playing = en_playing;
        ann_say(en_playing ? "PLAYING" : "PAUSED", 0, 0);
    }
    if (ui.help != sp.help) {
        sp.help = ui.help;
        if (ui.help) {
            sp_help();
            ann_say(sp_buf, 0, ANN_NOW);
            return;
        }
    }
    if (ui.view != sp.view) {
        sp_snap();
        sp_page(0);
        ann_later(sp_buf, ANN_NOW, 200u, now);
        return;
    }
    for (i = 0; i < 4; i++) {
        int v = knob_get(VIEW_KNOB[ui.view][i]);
        if (v != sp.val[i]) {
            sp.val[i] = (int16_t)v;
            if (changed < 0)
                changed = i;
        }
    }
    if (changed >= 0) {
        sp_n = 0;
        sp_knob(ui.view, changed);
        ann_later(sp_buf, ANN_NOW, 120u, now);
    }
    if (en_track_no != sp.track && en_phase != PH_GAP) {   /* a new tune: queued */
        sp.track = en_track_no;
        sp_track_text();
        ann_say(sp_buf, 0, 0);
    }
}

#ifdef PLAT_HOST
/* every page, knob value, help card, title and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"}, {"NEXT TUNE", 0},
                                         {"NEXT PART", 0}, {"PAUSED", 0}, {"PLAYING", 0}, {"HOLD", "ON"}, {"HOLD", "OFF"},
                                         {"SAVED", 0}, {"KEYS OCTAVE", "-2"}, {"KEYS OCTAVE", "-1"},
                                         {"KEYS OCTAVE", "0"}, {"KEYS OCTAVE", "+1"}, {"KEYS OCTAVE", "+2"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}, {"KEYS OCTAVE", "LOWEST"},
                                          {"KEYS OCTAVE", "HIGHEST"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    uint8_t keep_song = en_song, keep_key = en_key, keep_min = en_minor, keep_hold = en_hold_on;
    uint8_t keep_phase = en_phase, keep_sec = en_section, keep_who = en_who;
    int v, i, x, lo, hi;
    char t[64];
    for (v = 0; v < NVIEWS; v++) {
        ui.view = (uint8_t)v;
        sp_page(0);
        sp_print("SCREEN", sp_buf);
        for (i = 0; i < 4; i++) {
            int k = VIEW_KNOB[v][i];
            knob_range(k, &lo, &hi);
            for (x = lo; x <= hi; x++) {
                if (k < P_NPARAMS)
                    proj.par[k] = (int16_t)x;
                else
                    proj.leds = (uint8_t)x;
                sp_n = 0;
                sp_knob(v, i);
                sp_print("KNOB", sp_buf);
            }
            proj = keep;
        }
    }
    for (x = 0; x < 9; x++) {                    /* WHERE: playing, paused, unsaved, held, the parts of a tune */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_hold_on = (uint8_t)(x == 5);
        en_phase = (uint8_t)(x == 8 ? PH_GAP : PH_BODY);
        en_section = (uint8_t)(x % S_N);
        en_who = (uint8_t)(x % W_N);
        proj.style = (uint8_t)(x * 3 % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    for (x = 0; x < en_nsongs() * 12; x++) {     /* every tune in every key */
        en_song = (uint8_t)(x / 12);
        en_key = (uint8_t)(x % 12);
        en_minor = (uint8_t)(x / 12 % 3 != 2);
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    en_song = keep_song;
    en_key = keep_key;
    en_minor = keep_min;
    en_phase = keep_phase;
    en_section = keep_sec;
    en_who = keep_who;
    en_hold_on = keep_hold;
    ui.dirty = keep_dirty;
    sp_tp.playing = keep_play;
    ui.view = keep_view;
    for (i = 0; i < NB; i++) {
        const char *l[HELP_LINES];
        if (!help_lines(i, l))
            continue;
        ui.help = (uint8_t)(i + 1);
        sp_help();
        sp_print("HELP", sp_buf);
    }
    ui.help = keep_help;
    for (i = 0; i < (int)(sizeof MSG / sizeof MSG[0]); i++) {
        msg_text(MSG[i][0], MSG[i][1], t);
        sp_print("MSG", t);
    }
    for (i = 0; i < (int)(sizeof WARN / sizeof WARN[0]); i++) {
        msg_text(WARN[i][0], WARN[i][1], t);
        sp_print("WARN", t);
    }
    for (x = 0; x <= 4; x++) {
        char o[12];
        en_param_text(P_PLAYERS, x, o);
        msg_text("PLAYERS", o, t);
        sp_print("MSG", t);
    }
    for (x = 0; x < NSTYLES; x++) {
        proj.style = (uint8_t)x;
        sp_style_text();
        sp_print("MSG", sp_buf);
        msg_text("RESET", en_style_name(x), t);
        sp_print("MSG", t);
    }
    proj = keep;
    for (x = 0; x <= 4; x++)
        sp_print("WHERE", batt_words(x));
}
#endif

/* ARRIVING: every power-on starts on another tune. The seed comes from what this start happens to read in its first
 * frames (MASTER's knob and the battery, never twice quite the same) and from a count of the starts, kept whenever
 * the project is saved; then the music begins */
#define ARRIVE_FRAMES 12u
#ifdef PLAT_HOST
static uint32_t seed_host;                       /* the simulator's "seed N": the next start's */
#endif
static void arrive(void)
{
    static uint32_t h;
    if (ui.arrived)
        return;
    if (!ui.frame)
        h = en_track_rand(0x44415231u, proj.starts + 1u);
    h = en_track_rand(h ^ plat_master() << 12 ^ (uint32_t)plat_battery_raw(), ui.frame);
    if (ui.frame < ARRIVE_FRAMES)
        return;
    ui.arrived = 1;
    proj.starts++;
#ifdef PLAT_HOST
    if (seed_host)
        h = seed_host;
#endif
    en_track(0, h);
    en_play(1);
}

void ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    ui.touched = -1;
    ui.saved_t = plat_ms();
    ui.saved_track = 1u;                         /* (the tune the boot starts: nothing new to keep yet) */
    ui.act_t = plat_ms();
    ui.draw_t = plat_ms();
    lcd_fill(0, 0, 240, 240, K_BG);
    sp_tp.playing = 1;
    sp_tp.play_t = plat_ms();
}

void ui_frame(void)
{
    arrive();
    input();
    autosave();
    draw_header();
    draw_main();
    draw_knobs();
    leds();
    speak();
    ann_tick(plat_ms());
    ui.frame++;
}

void ui_input_only(void) { input(); }

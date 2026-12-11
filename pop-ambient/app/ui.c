/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * POP AMBIENT: ashtonwallen, 2026 */
/* POP AMBIENT's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the next piece (a short fade, then the quiet)
 *   REC            REPEAT: the piece plays on        OCT- / OCT+   the keys' octave
 *   PRESETS        the style (each kept as left)     ALGORITHM     Tone
 *   HOME ENV GLO   the pages: Piece, Blur, Setup (SELECT steps through them); FX the Mix (HOME back)
 *   KNOB 1-4       the page's four values
 *   keys           play along (the Keys instrument)
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the style back to
 *                  its recipe */
#include "fastmath.h"

enum { V_PIECE, V_BLUR, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Piece", "Blur", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_DENSITY, P_TONE, P_ROOM},
    {P_BLUR, P_WOW, P_ECHO, P_CHANGE},
    {P_WIDTH, P_LENGTH, P_KEYS, K_LEDS},
    {P_LOOPS, P_CHORDS, P_PULSE, P_HAZE},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Density", "Tone", "Room"},
    {"Blur", "Wow", "Echo", "Change"},
    {"Width", "Length", "Keys", "Lights"},
    {"Loops", "Chords", "Pulse", "Haze"},
};

/* the screen's colours: a dusky plum frame around the picture, warm peach for what is lit */
#define K_BG RGB(28, 24, 38)                   /* the header and the knobs */
#define K_PANEL RGB(48, 42, 64)
#define K_LINE RGB(68, 62, 88)
#define K_DIM RGB(156, 148, 176)
#define K_TEXT RGB(246, 238, 228)
#define K_ACC RGB(246, 156, 112)               /* peach */
#define K_SOFT RGB(214, 200, 232)              /* lavender-white */
#define K_LOW RGB(236, 84, 72)                 /* the battery at one bar or none */
#define K_PAPER RGB(244, 238, 232)             /* the help card */
#define K_INK RGB(40, 34, 52)

static struct {
    uint8_t view;
    uint32_t btn, keys, btn_used;
    uint32_t enc_t[NE];
    uint8_t enc_run[NE];
    uint32_t down_t[NB];
    uint32_t turn_t;
    uint8_t help;                      /* a button's card is up: the button + 1 */
    uint8_t reset_done;
    uint8_t dirty;                     /* the settings changed since the last save */
    uint32_t act_t, saved_t;           /* the last touch, the last save */
    uint32_t saved_track;              /* the piece the last save kept */
    char msg[2][28];
    uint32_t msg_until;
    int8_t touched;
    uint32_t touch_until;
    uint32_t frame;
    uint32_t sig[3];
    uint32_t keys_on;                  /* the keys sounding (played along), as MIDI notes, key bit */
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
static void set_style(int i)                    /* the style playing kept as it is; style i as it was left */
{
    project_style(i);
    project_apply();
    en_skip();                                   /* on to a new piece in the new style */
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
    say_as("STYLE", en_style_name(proj.style), 0);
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
        en_skip();
        say("NEXT PIECE", 0);
        if (!en_playing) {
            en_play(1);
            sp_tp.playing = 1;
        }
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
        say("REPEAT", en_repeat_on ? "OFF" : "ON");
        en_repeat(!en_repeat_on);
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

/* MIDI in (USB and the TRS jack): notes play along on the Keys instrument */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: Tone, from any page */
        char t[12];
        turn(EN_ALGO, P_TONE, e);
        en_param_text(P_TONE, proj.par[P_TONE], t);
        if (ui.view == V_PIECE) {
            ui.touched = 2;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("TONE", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_style(proj.style + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                       /* held: the style back to its recipe (not saved) */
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

/* the header: the style in a tag; on the right the battery, unsaved, the tempo, the part of the piece, REPEAT */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until, part = en_playing ? en_section : SEC_N;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_bpm << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)en_repeat_on << 17 | (uint32_t)ui.dirty << 18 |
                                                   (uint32_t)msg << 19 | (uint32_t)part << 20),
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
        w = text_w(&FONT_B, en_style_name(proj.style)) + 12;
        if (en_repeat_on) {
            x -= text_w(&FONT_XS, "REPEAT") + 14;
            cv_round(x, 7, text_w(&FONT_XS, "REPEAT") + 8, 15, 5, K_ACC);
            cv_text(x + 4, 7, &FONT_XS, "REPEAT", K_BG);
        }
        if (part < SEC_N) {                      /* the part of the piece in an outlined tag, if the style fits too */
            caps(t, en_section_name(part), sizeof t);
            if (x - text_w(&FONT_XS, t) - 14 > 4 + w + 4) {
                x -= text_w(&FONT_XS, t) + 14;
                cv_round(x, 7, text_w(&FONT_XS, t) + 8, 15, 5, K_SOFT);
                cv_round(x + 1, 8, text_w(&FONT_XS, t) + 6, 13, 4, K_BG);
                cv_text(x + 4, 7, &FONT_XS, t, K_SOFT);
            }
        }
        if (4 + w < x - 4) {
            cv_round(4, 4, w, 20, 6, K_ACC);
            cv_text(10, 6, &FONT_B, en_style_name(proj.style), K_BG);
        }
    }
    cv_blit(0, 0);
}

/* ---- the haze: an out-of-focus photograph of the music. A coarse grid of colour (points 8 px apart) made from
 * soft blobs, spread smooth over the screen and dithered: a blob for each of the piece's loops in its instrument's
 * colour, drifting, swelling as the loop gains notes and flaring as one is struck; a long low glow for the chord
 * bed; a warm bloom from the middle with each kick (while the pulse is heard). Over it a bokeh disc for each note,
 * rising as it fades. On top the piece's title, its part, key and time; at the foot the harmony as twelve lights
 * (the root brightest) and how far into the piece it is */
#define FW 31                                    /* the grid: 31 x 19 points, 8 px apart (240 x 144) */
#define FH 19
#define BAND_Y 122                               /* the foot: the harmony, the progress */
#define NBOKEH 16

/* each style's light: the top of the frame, its foot, the tint over everything */
static const uint8_t PAL[EN_NSTYLES][3][3] = {
    {{34, 26, 44}, {124, 70, 72}, {250, 192, 144}},    /* Paternoster: rose and amber */
    {{40, 36, 52}, {150, 128, 150}, {238, 220, 232}},  /* Lambswool: pink-grey wool */
    {{36, 26, 18}, {150, 96, 40}, {255, 204, 112}},    /* Brass Mittens */
    {{18, 30, 44}, {56, 108, 130}, {150, 220, 232}},   /* Pantograph: blue wires */
    {{30, 8, 10}, {122, 24, 28}, {255, 124, 100}},     /* Darkroom Red */
    {{40, 22, 26}, {170, 90, 70}, {255, 182, 150}},    /* Heated Tiles: terracotta */
    {{20, 26, 30}, {66, 100, 90}, {182, 232, 194}},    /* Coin Locker: station green */
    {{70, 66, 80}, {214, 204, 196}, {255, 250, 240}},  /* Overexposed: nearly white */
    {{38, 38, 20}, {146, 148, 60}, {242, 240, 140}},   /* Linden Pollen */
    {{36, 20, 30}, {130, 60, 90}, {250, 162, 182}},    /* Storage Heater: mauve */
    {{24, 24, 36}, {80, 80, 122}, {192, 192, 242}},    /* Lost Property: slate */
    {{30, 34, 40}, {120, 140, 152}, {232, 242, 252}},  /* Kettle Steam */
    {{20, 16, 40}, {100, 60, 142}, {222, 172, 255}},   /* Slow Shutter: violet */
};
static const uint8_t INST_RGB[I_N][3] = {
    {236, 170, 96},                              /* strings: amber */
    {230, 110, 92},                              /* horns: rose */
    {80, 190, 178},                              /* guitar: teal */
    {180, 150, 236},                             /* choir: lavender */
    {120, 172, 236},                             /* electric piano: blue */
};

static struct {
    uint32_t seed;
    float ph[8];                                 /* the blobs' drift */
    float a[4];                                  /* the loops' (and the keys') light, smoothed */
    float bed;                                   /* the chord bed's */
    uint16_t f[FH][FW][3];                       /* the grid: 0..65535 a channel */
} fz;

static uint32_t fz_rnd(uint32_t *s)
{
    *s = *s * 1664525u + 1013904223u;
    return *s >> 8;
}

static void inst_rgb(int inst, const uint8_t *tint, float *c)   /* an instrument's colour, in this style's light */
{
    int k;
    for (k = 0; k < 3; k++)
        c[k] = (inst >= 0 && inst < I_N ? 0.62f * (float)INST_RGB[inst][k] : 0.62f * 220.0f) * (1.0f / 255.0f) +
               0.38f * (float)tint[k] * (1.0f / 255.0f);
}

/* a soft blob's weight at (dx, dy): (1 - d^2/r^2)^2 inside r */
static float blob_w(float dx, float dy, float r)
{
    float q = (dx * dx + dy * dy) / (r * r);
    return q < 1.0f ? (1.0f - q) * (1.0f - q) : 0.0f;
}

/* a bokeh disc: a soft-edged disc of light, its rim a little brighter */
static void bokeh(float cx, float cy, float r, uint16_t c, float a)
{
    int32_t x0 = (int32_t)fm_floorf(cx - r - 1.0f), x1 = (int32_t)(cx + r + 1.0f);
    int32_t y0 = (int32_t)fm_floorf(cy - r - 1.0f), y1 = (int32_t)(cy + r + 1.0f), x, y;
    if (y1 >= BAND_Y)
        y1 = BAND_Y - 1;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, d = fm_sqrtf(dx * dx + dy * dy),
                  e = fm_clampf(r - d + 0.5f, 0.0f, 1.0f), rim = d > r - 1.6f ? 1.0f : 0.5f;
            if (e > 0.0f)
                px_blend(x, y, c, (uint32_t)(e * rim * a * 16.0f + 0.5f));
        }
}

static void haze_grid(void)
{
    const uint8_t (*pal)[3] = PAL[proj.style % EN_NSTYLES];
    uint32_t now = en_now_ms, w = en_log_w, i;
    float t = (float)plat_ms() * 0.001f, hot[4] = {0}, bl = en_bloom, kk = 0.0f, lc[4][3], bed[3], kc[3];
    float bx[4], by[4], br[4], bxs[2], amt[4];
    int s, x, y, k;
    if (fz.seed != en_track_seed || !fz.seed) {
        uint32_t r = en_track_seed ^ 0x9E3779B9u;
        fz.seed = en_track_seed | 1u;
        for (s = 0; s < 8; s++)
            fz.ph[s] = (float)(fz_rnd(&r) % 628u) * 0.01f;
    }
    /* how freshly each loop (and the keys) was struck */
    for (i = w > EN_NLOG ? w - EN_NLOG : 0u; i != w; i++) {
        en_logn_t n = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        float age = (float)(now - n.on), a;
        int src = n.src <= SRC_C ? n.src : n.src == SRC_KEYS ? 3 : n.src == SRC_END ? 0 : -1;
        if (src < 0 || !n.on || (int32_t)(now - n.on) < 0 || age > 3000.0f)
            continue;
        a = (float)n.vel * (1.0f / 127.0f) * fm_expf(-age / ((float)n.tau * 0.6f + 250.0f));
        if (a > hot[src])
            hot[src] = a;
    }
    for (s = 0; s < 4; s++) {
        int on = s == 3 ? hot[3] > 0.01f
                        : en_playing && en_src_inst[s] != 0xFF && (en_src_live >> s & 1u) &&
                              proj.par[P_LOOPS] > MIX_OFF;
        float tar = on ? (s == 3 ? 0.0f : 0.2f + 0.045f * (float)en_src_count[s]) + 0.5f * hot[s] : 0.0f;
        fz.a[s] += (tar - fz.a[s]) * (tar > fz.a[s] ? 0.35f : 0.05f);
        amt[s] = fz.a[s];
        inst_rgb(s == 3 ? proj.par[P_KEYS] : (int)en_src_inst[s], pal[2], lc[s]);
        bx[s] = 120.0f + (s == 3 ? 0.0f : 78.0f) * fm_sinf(t * (0.047f + 0.019f * (float)s) + fz.ph[s]);
        by[s] = s == 3 ? 104.0f : 76.0f + 30.0f * fm_sinf(t * (0.033f + 0.013f * (float)s) + fz.ph[s + 4]);
        br[s] = (s == 3 ? 40.0f : 52.0f + 6.0f * (float)(s < 3 ? en_src_count[s] : 0)) * (0.9f + 0.2f * bl);
    }
    fz.bed += ((en_playing && proj.par[P_CHORDS] > MIX_OFF ? 0.22f + 0.2f * bl : 0.0f) - fz.bed) * 0.04f;
    bxs[0] = 70.0f + 30.0f * fm_sinf(t * 0.021f + fz.ph[3]);
    bxs[1] = 170.0f + 30.0f * fm_sinf(t * 0.026f + fz.ph[7]);
    inst_rgb(-1, pal[2], bed);
    for (k = 0; k < 3; k++)
        bed[k] = bed[k] * 0.5f + (float)pal[1][k] * (0.5f / 255.0f);
    if (en_playing && en_pulse && proj.par[P_PULSE] > MIX_OFF && (int32_t)(now - en_kick_ms) >= 0) {
        float d = (float)(now - en_kick_ms) * (1.0f / 420.0f);
        kk = d < 1.0f ? (1.0f - d) * (1.0f - d) : 0.0f;
    }
    for (k = 0; k < 3; k++)
        kc[k] = 0.5f + 0.5f * (float)pal[2][k] * (1.0f / 255.0f);
    for (y = 0; y < FH; y++) {
        float py = (float)(y * 8), g = py * (1.0f / 144.0f), lift = 0.62f + 0.38f * bl + 0.1f * kk;
        for (x = 0; x < FW; x++) {
            float px = (float)(x * 8), c[3], wk = blob_w(px - 120.0f, (py - 84.0f) * 1.3f, 110.0f) * 0.2f * kk, wb;
            for (k = 0; k < 3; k++)
                c[k] = ((float)pal[0][k] + ((float)pal[1][k] - (float)pal[0][k]) * g * g) * (1.0f / 255.0f) * lift +
                       kc[k] * wk;
            wb = (blob_w(px - bxs[0], (py - 118.0f) * 1.8f, 110.0f) + blob_w(px - bxs[1], (py - 118.0f) * 1.8f, 110.0f)) *
                 fz.bed;
            for (k = 0; k < 3; k++)
                c[k] += bed[k] * wb;
            for (s = 0; s < 4; s++) {
                float bw;
                if (amt[s] < 0.005f)
                    continue;
                bw = blob_w(px - bx[s], (py - by[s]) * 1.15f, br[s]) * amt[s];
                for (k = 0; k < 3; k++)
                    c[k] += lc[s][k] * bw;
            }
            for (k = 0; k < 3; k++) {            /* the highlights rolled off, as film does */
                float v = c[k] > 0.7f ? 0.7f + (c[k] - 0.7f) / (1.0f + 3.0f * (c[k] - 0.7f)) : c[k];
                fz.f[y][x][k] = (uint16_t)(fm_clampf(v, 0.0f, 1.0f) * 65535.0f);
            }
        }
    }
}

/* the grid spread over the canvas: bilinear, ordered dither to the panel's 5-6-5; the foot darkened */
static void haze_blit(void)
{
    static const uint8_t BAY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    int cy, cx, y, x, k;
    for (cy = 0; cy < FH - 1; cy++)
        for (y = 0; y < 8; y++) {
            int py = cy * 8 + y, dark = py >= BAND_Y;
            uint16_t *q = &cv_px[(uint32_t)py * cv_w];
            for (cx = 0; cx < FW - 1; cx++) {
                int32_t l[3], st[3];
                for (k = 0; k < 3; k++) {
                    int32_t a = fz.f[cy][cx][k], b = fz.f[cy + 1][cx][k], a2 = fz.f[cy][cx + 1][k],
                            b2 = fz.f[cy + 1][cx + 1][k], L = a + ((b - a) * y >> 3), R = a2 + ((b2 - a2) * y >> 3);
                    if (dark)
                        L = L * 5 >> 4, R = R * 5 >> 4;
                    l[k] = L;
                    st[k] = (R - L) >> 3;
                }
                for (x = 0; x < 8; x++) {
                    int pxx = cx * 8 + x, d = BAY[py & 3][pxx & 3];
                    int32_t r = (l[0] + d * 128) >> 11, g = (l[1] + d * 64) >> 10, b = (l[2] + d * 128) >> 11;
                    r = r > 31 ? 31 : r, g = g > 63 ? 63 : g, b = b > 31 ? 31 : b;
                    q[pxx] = swap16((uint16_t)(r << 11 | g << 5 | b));
                    l[0] += st[0], l[1] += st[1], l[2] += st[2];
                }
            }
        }
}

static uint16_t rgbf(const float *c, float lift)  /* a colour as the panel's */
{
    int r = (int)(fm_clampf(c[0] * lift, 0.0f, 1.0f) * 255.0f), g = (int)(fm_clampf(c[1] * lift, 0.0f, 1.0f) * 255.0f),
        b = (int)(fm_clampf(c[2] * lift, 0.0f, 1.0f) * 255.0f);
    return RGB(r, g, b);
}

/* the notes as bokeh: each where its pitch falls across the frame, rising as it fades */
static void haze_bokeh(void)
{
    const uint8_t *tint = PAL[proj.style % EN_NSTYLES][2];
    uint32_t now = en_now_ms, w = en_log_w, i, n0 = w > NBOKEH ? w - NBOKEH : 0u;
    for (i = n0; i != w; i++) {
        en_logn_t n = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        uint32_t h = (i + 1u) * 2654435761u;
        float age = (float)(now - n.on), a, cx, cy, r, c[3];
        if (!n.on || (int32_t)(now - n.on) < 0 || age > 3600.0f || (n.src != SRC_KEYS && proj.par[P_LOOPS] <= MIX_OFF))
            continue;
        a = (0.45f + 0.5f * (float)n.vel * (1.0f / 127.0f)) * (1.0f - age / 3600.0f);
        if (age < 150.0f)
            a *= age * (1.0f / 150.0f);
        cx = 14.0f + (float)((int)n.note - 36) * 3.6f + (float)((int)(h >> 27) - 16) * 0.8f;
        cy = 108.0f - (float)(h >> 26 & 63u) - age * 0.009f;
        r = 5.0f + (float)n.vel * 0.07f + age * 0.002f;
        if (cy < 34.0f || cx < -10.0f || cx > 250.0f)
            continue;
        inst_rgb(n.inst, tint, c);
        bokeh(cx, cy, r, rgbf(c, 1.6f), a);
    }
}

/* the foot: twelve lights from C (the harmony's lit, its root brightest, the key's ringed); the piece's progress */
static void haze_foot(void)
{
    uint16_t pcs = en_playing ? en_chord_pcs : 0, tint;
    float c[3];
    int i;
    inst_rgb(-1, PAL[proj.style % EN_NSTYLES][2], c);
    tint = rgbf(c, 1.15f);
    for (i = 0; i < 12; i++) {
        float x = 120.0f + ((float)i - 5.5f) * 15.0f, y = 130.0f;
        if (pcs >> i & 1u)
            disc(x, y, i == en_chord_root % 12 ? 4.2f : 3.4f, i == en_chord_root % 12 ? K_ACC : tint);
        else
            disc(x, y, 1.4f, K_LINE);
        if (i == en_key % 12) {
            px_blend((int32_t)x - 1, 137, K_DIM, 16);
            px_blend((int32_t)x, 137, K_DIM, 16);
        }
    }
    cv_rect(8, 141, 224, 1, K_LINE);
    if (en_track_len_ms) {
        uint32_t p = en_track_ms >= en_track_len_ms ? 224u : (en_track_ms >> 8) * 224u / ((en_track_len_ms >> 8) + 1u);
        cv_rect(8, 141, (int32_t)p, 1, K_ACC);
    }
}

/* text over the picture: a dark shadow under it */
static int32_t text_sh(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(x + 1, y + 1, f, s, RGB(8, 6, 12));
    return cv_text(x, y, f, s, c);
}

/* the top: the piece's title; under it the part it is in, its key; its time on the right */
static void haze_top(void)
{
    char t[40], *e;
    int32_t w;
    en_title(en_track_seed, t);
    if (t[0] >= 'a' && t[0] <= 'z')
        t[0] = (char)(t[0] - 32);
    text_sh(8, 2, &FONT_S, t, en_playing ? K_TEXT : K_DIM);
    e = cat_s(t, en_section_name(en_section));
    t[0] = (char)(t[0] >= 'a' && t[0] <= 'z' ? t[0] - 32 : t[0]);
    e = cat_s(e, ", ");
    e = cat_s(e, EN_NOTE_NAME[en_key % 12]);
    e = cat_s(e, " ");
    cat_s(e, en_mode_name(en_mode));
    text_sh(8, 19, &FONT_XS, t, K_SOFT);
    if (en_phase == PH_GAP)
        cat_s(t, "next");
    else
        cat_time(t, en_track_ms);
    w = text_w(&FONT_XS, t);
    text_sh(232 - w, 19, &FONT_XS, t, en_phase == PH_GAP ? K_ACC : K_SOFT);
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
    case B_HOME: L("THE PIECE"); L("TEMPO, DENSITY, TONE, ROOM"); L("FROM THE MIX: BACK"); break;
    case B_ENV: L("THE BLUR"); L("BLUR, WOW, ECHO, CHANGE"); L("FROM THE MIX: BACK WITH HOME"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, LENGTH, KEYS,"); L(" LIGHTS"); break;
    case B_FX: L("THE MIX"); L("LOOPS, CHORDS, PULSE, HAZE"); L("OFF TO +6 DB, FOR ALL"); L("HOME: BACK"); break;
    case B_EDIT: L("THE NEXT PIECE:"); L("NEW LOOPS IN A NEW KEY"); break;
    case B_REC: L("REPEAT: THIS PIECE"); L(" PLAYS ON"); L("AGAIN: ON TO THE NEXT"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY STYLE"); L("KEEP HOLDING: THE STYLE"); L(" BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE STYLE"); L("ALGORITHM: TONE"); break;
    default: break;
    }
#undef L
    return n;
}

static void draw_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    cv_round(16, 14, 208, 116, 6, K_INK);
    cv_round(17, 15, 206, 114, 6, K_PAPER);
    cv_round(16, 14, 208, 26, 6, K_BG);
    cv_rect(16, 34, 208, 6, K_BG);
    cv_round(196, 19, 16, 16, 2, K_ACC);
    text_c(120, 18, &FONT_B, BTN_LABEL[ui.help - 1], K_TEXT);
    for (k = 0; k < n; k++)
        text_c(120, 52 + k * 19, &FONT_S, l[k] + (l[k][0] == ' '), K_INK);
}

static void draw_main(void)
{
    uint32_t h;
    if (ui.frame % 3u)                           /* 20 frames a second */
        return;
    if (ui.help) {
        h = hash(0x48454C50u, ui.help);
        if (h != ui.sig[1]) {
            ui.sig[1] = h;
            cv_begin(240, MAIN_H, K_PAPER);
            draw_help();
            cv_blit(0, MAIN_Y);
        }
        return;
    }
    h = hash(hash(hash(2166136261u, plat_ms() / 50u), en_log_w ^ (uint32_t)proj.style << 24),
             en_track_seed ^ (uint32_t)en_phase << 2 ^ (uint32_t)en_playing << 4 ^ en_chord_pcs << 8 ^
                 (uint32_t)en_src_live << 20);
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, K_BG);
    haze_grid();
    haze_blit();
    haze_bokeh();
    haze_foot();
    haze_top();
    cv_blit(0, MAIN_Y);
}

/* the knob strip (X0X's): a rule with the page's name and its dots; a cell a knob: name, ring (or pips), value */
static void draw_knobs(void)
{
    uint32_t h = hash(2166136261u, ui.view | (uint32_t)ui.touched << 8), i;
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
        uint16_t bg = hot ? K_PANEL : K_BG, fill = hot ? K_ACC : mix(K_ACC, K_SOFT, 8);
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

/* the lights: the page's button, PLAY, REPEAT; the chord's notes on the keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = en_chord_pcs;
    b |= 1u << VIEW_BTN[ui.view];
    if (en_playing)
        b |= 1u << B_PLAY;
    if (en_repeat_on)
        b |= 1u << B_REC;
    if (proj.leds && en_playing)
        for (i = 0; i < NKEYS; i++)
            if (pcs >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k | ui.keys);
}

/* AUTOSAVE (the flash wears, and a write can glitch the sound): the settings once the knobs have rested 10 s, at
 * most every 5 minutes; where the player is (the piece) at most hourly. Both at a quiet moment: a piece's close or
 * the quiet after it, or resting. SAVE saves at once */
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
 * knob as it turns; a help card as it comes up; each new piece (its title, loop, key, tempo); playing and
 * paused; what a button did (say). WHERE is the whole screen in two: the page and the header, then the piece. */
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
static void sp_key(void)                         /* "F Dorian" */
{
    sp_cat(EN_NOTE_NAME[en_key % 12]);
    sp_cat(" ");
    sp_cat(en_mode_name(en_mode));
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
    sp_cat(". Style ");
    sp_cat(en_style_name(proj.style));
    sp_cat(sp_tp.playing ? ", playing" : ", paused");
    if (en_repeat_on)
        sp_cat(", repeat on");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}
static void sp_track_text(void)                  /* "Piece 12, the warm stairwell. Strings loop in F minor, 104 BPM" */
{
    char t[32];
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Piece ");
    sp_int(en_track_no);
    sp_cat(", ");
    en_title(en_track_seed, t);
    sp_cat(t);
    sp_cat(". ");
    sp_cat(en_src_inst[0] < I_N ? en_inst_name(en_src_inst[0]) : "A");
    sp_cat(" loop in ");
    sp_key();
    sp_cat(", ");
    sp_int(en_bpm);
    sp_cat(" BPM");
}
static void sp_record(void)                      /* WHERE's second part: the piece, its part, how far in */
{
    char t[12];
    sp_track_text();
    sp_cat(". ");
    if (en_playing) {
        sp_cat(en_section_name(en_section));
        sp_cat(", ");
    }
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
    sp_cat("STYLE ");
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
    if (en_track_no != sp.track && en_phase != PH_GAP) {   /* a new piece: queued */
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
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"}, {"NEXT PIECE", 0},
                                         {"PAUSED", 0}, {"PLAYING", 0}, {"REPEAT", "ON"}, {"REPEAT", "OFF"},
                                         {"SAVED", 0}, {"KEYS OCTAVE", "-2"}, {"KEYS OCTAVE", "-1"},
                                         {"KEYS OCTAVE", "0"}, {"KEYS OCTAVE", "+1"}, {"KEYS OCTAVE", "+2"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}, {"KEYS OCTAVE", "LOWEST"},
                                          {"KEYS OCTAVE", "HIGHEST"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    uint32_t keep_no = en_track_no, keep_seed = en_track_seed;
    uint8_t keep_key = en_key, keep_mode = en_mode, keep_rep = en_repeat_on, keep_sec = en_section,
            keep_inst = en_src_inst[0];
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
    for (x = 0; x < 8; x++) {                    /* WHERE: playing, paused, unsaved, repeat, the modes */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_repeat_on = (uint8_t)(x == 5);
        en_key = (uint8_t)(x * 5 % 12);
        en_mode = (uint8_t)(x % 3);
        en_section = (uint8_t)(x % SEC_N);
        proj.style = (uint8_t)(x * 3 % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    for (x = 0; x < 300; x++) {                  /* pieces: their titles, loops, keys and tempos */
        en_track_no = (uint32_t)x + 1u;
        en_track_seed = en_track_rand(0x504F5041u, (uint32_t)x + 1u);
        en_key = (uint8_t)(x % 12);
        en_mode = (uint8_t)(x % 3);
        en_src_inst[0] = (uint8_t)(x / 3 % I_N);
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    en_track_no = keep_no;
    en_track_seed = keep_seed;
    en_key = keep_key;
    en_mode = keep_mode;
    en_section = keep_sec;
    en_src_inst[0] = keep_inst;
    en_repeat_on = keep_rep;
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
    for (x = 0; x <= 100; x += 10) {
        char o[12];
        en_param_text(P_TONE, x, o);
        msg_text("TONE", o, t);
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

void ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    ui.touched = -1;
    ui.saved_t = plat_ms();
    ui.saved_track = proj.track_no + 1u;          /* the piece the boot starts: nothing new to keep yet */
    ui.act_t = plat_ms();
    lcd_fill(0, 0, 240, 240, K_BG);
    if (!en_playing)
        en_play(1);                              /* it plays from the start */
    sp_tp.playing = 1;
    sp_tp.play_t = plat_ms();
}

void ui_frame(void)
{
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

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * KANKYO: ashtonwallen, 2026 */
/* KANKYO's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the next piece (a short fade, then the quiet)
 *   REC            REPEAT: the piece plays on        OCT- / OCT+   the keys' octave
 *   PRESETS        the style (each kept as left)     ALGORITHM     Tone
 *   HOME ENV GLO   the pages: Piece, Colour, Setup (SELECT steps through them); FX the Mix (HOME back)
 *   KNOB 1-4       the page's four values
 *   keys           play along (the Keys instrument)
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the style back to
 *                  its recipe */
#include "fastmath.h"

enum { V_PIECE, V_COLOUR, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Piece", "Colour", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_DENSITY, P_TONE, P_ROOM},
    {P_ECHO, P_CHORUS, P_CHANGE, P_SEASON},
    {P_WIDTH, P_LENGTH, P_KEYS, K_LEDS},
    {P_MOTIF, P_PAD, P_BELLS, P_FIELD},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Density", "Tone", "Room"},
    {"Echo", "Chorus", "Change", "Season"},
    {"Width", "Length", "Keys", "Lights"},
    {"Motif", "Pad", "Bells", "Field"},
};

/* the screen's colours: a print: indigo bands, a cream paper garden, sumi ink, a vermilion seal */
#define K_BG RGB(30, 40, 74)                   /* the indigo of the header and the knobs */
#define K_PANEL RGB(48, 60, 100)
#define K_LINE RGB(66, 80, 122)
#define K_DIM RGB(150, 158, 188)
#define K_TEXT RGB(240, 234, 218)
#define K_ACC RGB(232, 98, 66)                 /* vermilion */
#define K_SOFT RGB(214, 190, 140)
#define K_LOW RGB(232, 98, 66)                 /* the battery at one bar or none */
#define K_PAPER RGB(234, 228, 212)
#define K_RAKE RGB(208, 198, 174)
#define K_INK RGB(44, 46, 60)
#define K_PDIM RGB(124, 116, 100)
#define K_STONE RGB(96, 92, 86)
#define K_MOSS RGB(104, 124, 64)
#define K_WATER RGB(150, 172, 190)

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
/* three bands: the header (28 px), the garden (144), the knobs (68) */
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
/* a thick anti-aliased line: discs along it (ymax: nothing drawn below) */
static void rod(float x0, float y0, float x1, float y1, float r, uint16_t c, float ymax)
{
    float dx = x1 - x0, dy = y1 - y0, len = fm_sqrtf(dx * dx + dy * dy), t;
    int i, n = (int)(len / 1.2f) + 1;
    for (i = 0; i <= n; i++) {
        t = (float)i / (float)n;
        if (y0 + dy * t <= ymax)
            disc(x0 + dx * t, y0 + dy * t, r, c);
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

/* the header: the style in a tag; on the right the battery, the tempo (or FREE: no pulse), the season, REPEAT,
 * unsaved */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until, beat = en_season & 3;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_bpm << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)en_repeat_on << 17 | (uint32_t)ui.dirty << 18 |
                                                   (uint32_t)msg << 19 | (uint32_t)beat << 20 |
                                                   (uint32_t)en_idiom << 22),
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
        if (en_idiom == ID_FLOAT) {              /* no pulse */
            x -= text_w(&FONT_XS, "FREE");
            cv_text(x, 8, &FONT_XS, "FREE", en_playing ? K_TEXT : K_DIM);
        } else {
            cat_s(cat_u(t, en_bpm), "");
            x -= text_w(&FONT_XS, "BPM");
            cv_text(x, 8, &FONT_XS, "BPM", K_DIM);
            x -= text_w(&FONT_S, t) + 3;
            cv_text(x, 6, &FONT_S, t, en_playing ? K_TEXT : K_DIM);
        }
        if (!en_playing) {                       /* resting: two bars */
            x -= 14;
            cv_rect(x, 9, 3, 10, K_DIM);
            cv_rect(x + 5, 9, 3, 10, K_DIM);
        }
        {                                        /* the season: its first letters in an outlined tag */
            static const char *const SZ[4] = {"SPR", "SUM", "AUT", "WIN"};
            const char *s = SZ[beat];
            x -= text_w(&FONT_XS, s) + 14;
            cv_round(x, 7, text_w(&FONT_XS, s) + 8, 15, 5, K_SOFT);
            cv_round(x + 1, 8, text_w(&FONT_XS, s) + 6, 13, 4, K_BG);
            cv_text(x + 4, 7, &FONT_XS, s, K_SOFT);
        }
        if (en_repeat_on) {
            x -= text_w(&FONT_XS, "REPEAT") + 14;
            cv_round(x, 7, text_w(&FONT_XS, "REPEAT") + 8, 15, 5, K_ACC);
            cv_text(x + 4, 7, &FONT_XS, "REPEAT", K_BG);
        }
        w = text_w(&FONT_B, en_style_name(proj.style)) + 12;
        if (4 + w < x - 4) {
            cv_round(4, 4, w, 20, 6, K_ACC);
            cv_text(10, 6, &FONT_B, en_style_name(proj.style), K_BG);
        }
    }
    cv_blit(0, 0);
}

/* ---- the garden: a dry garden seen from above, as a plan. Raked gravel, a stone for each of the piece's loops
 * (moss on it while the loop plays), a water basin, the vermilion seal of the bells. Each note struck sends a ring
 * out from its stone in its instrument's ink, fading as the note does; drips and frogs ring the basin; birds cross;
 * the season's petals, fireflies, leaves or snow drift (as many as the field's level). Under it, twelve tiles: the
 * harmony now (the root in vermilion) */
#define TOP_H 30                         /* the title and its line */
#define GY 32                            /* the garden */
#define GH 96
#define TILE_Y 132
#define NSTONE 5
#define SEAL_X 214
#define SEAL_Y (GY + 6)
#define KEYS_X 120
#define KEYS_Y (GY + GH - 12)
#define NFEV 8

static struct {
    uint32_t seed;                       /* the piece the garden was laid out for */
    uint8_t rake[GH][30];                /* the gravel's lines, a bit a pixel */
    int16_t sx[NSTONE], sy[NSTONE];
    uint8_t srx[NSTONE], sry[NSTONE];
    int16_t bx, by;                      /* the basin */
    uint32_t fw;                         /* field events seen */
    struct {
        uint32_t t;
        uint8_t kind;
        int16_t x, y;
    } fev[NFEV];
    uint8_t fn;
} gd;

static uint32_t gd_rnd(uint32_t *s)
{
    *s = *s * 1664525u + 1013904223u;
    return *s >> 8;
}

static void garden_layout(uint32_t seed)
{
    uint32_t r = seed ^ 0x9E3779B9u;
    int s, x, y, k;
    float ph = (float)(gd_rnd(&r) % 628u) * 0.01f;
    gd.seed = seed;
    gd.bx = (int16_t)(gd_rnd(&r) & 1u ? 34 : 200);
    gd.by = (int16_t)(GH - 28);
    for (s = 0; s < NSTONE; s++) {
        int bx = 0, by = 0, best = -1, tries;
        for (tries = 0; tries < 40; tries++) {   /* the farthest of a few tries from what is placed */
            int cx = 24 + (int)(gd_rnd(&r) % 192u), cy = 16 + (int)(gd_rnd(&r) % 60u), m = 100000, j, d;
            for (j = 0; j < s; j++) {
                d = (cx - gd.sx[j]) * (cx - gd.sx[j]) + (cy - gd.sy[j]) * (cy - gd.sy[j]) * 2;
                m = d < m ? d : m;
            }
            d = (cx - gd.bx) * (cx - gd.bx) + (cy - gd.by) * (cy - gd.by) * 2;
            m = d < m ? d : m;
            d = (cx - SEAL_X) * (cx - SEAL_X) + (cy - (SEAL_Y - GY)) * (cy - (SEAL_Y - GY)) * 2;
            m = d < m ? d : m;
            d = (cx - KEYS_X) * (cx - KEYS_X) + (cy - (KEYS_Y - GY)) * (cy - (KEYS_Y - GY)) * 2;
            m = d < m ? d : m;
            if (m > best)
                best = m, bx = cx, by = cy;
            if (m > 2600)
                break;
        }
        gd.sx[s] = (int16_t)bx;
        gd.sy[s] = (int16_t)by;
        gd.srx[s] = (uint8_t)(6 + gd_rnd(&r) % 5u);
        gd.sry[s] = (uint8_t)(gd.srx[s] * 2 / 3 + 1);
    }
    memset(gd.rake, 0, sizeof gd.rake);
    for (y = 0; y < GH; y++)
        for (x = 0; x < 240; x++) {
            float best = 99.0f;
            int line;
            for (k = 0; k <= NSTONE; k++) {      /* the nearest stone (or the basin): rings around it */
                float dx = (float)(x - (k < NSTONE ? gd.sx[k] : gd.bx)),
                      dy = (float)(y - (k < NSTONE ? gd.sy[k] : gd.by)) * 1.35f,
                      d = fm_sqrtf(dx * dx + dy * dy) - (float)(k < NSTONE ? gd.srx[k] : 11);
                best = d < best ? d : best;
            }
            if (best < 17.0f)
                line = best > 1.0f && ((int)(best + 0.5f) & 3) == 2;
            else {
                float w = (float)y + 1.4f * fm_sinf((float)x * 0.045f + ph);
                line = ((int)(w + 100.0f)) % 5 == 0;
            }
            if (x < 4 || x > 235)
                line = 0;
            if (line)
                gd.rake[y][x >> 3] |= (uint8_t)(1u << (x & 7));
        }
}

/* an anti-aliased filled ellipse */
static void ellipse(float cx, float cy, float rx, float ry, uint16_t c, int a16)
{
    int32_t x0 = (int32_t)(cx - rx - 1.0f), x1 = (int32_t)(cx + rx + 1.0f), y0 = (int32_t)(cy - ry - 1.0f),
            y1 = (int32_t)(cy + ry + 1.0f), x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = ((float)x + 0.5f - cx) / rx, dy = ((float)y + 0.5f - cy) / ry,
                  d = fm_sqrtf(dx * dx + dy * dy), a = fm_clampf((1.0f - d) * rx + 0.5f, 0.0f, 1.0f);
            if (a > 0.0f)
                px_blend(x, y, c, (uint32_t)(a * (float)a16 + 0.5f));
        }
}

/* a ring, one pixel wide (the garden's rows only) */
static void ring(float cx, float cy, float r, uint16_t c, int a16)
{
    int n = (int)(r * 6.3f) + 8, i;
    float st = FM_TWO_PI / (float)n, cs = fm_cosf(st), sn = fm_sinf(st), x = r, y = 0.0f, t;
    if (a16 <= 0)
        return;
    for (i = 0; i < n; i++) {
        int32_t px = (int32_t)(cx + x), py = (int32_t)(cy + y * 0.74f);
        if (py >= GY && py < GY + GH && px >= 4 && px < 236)
            px_blend(px, py, c, (uint32_t)a16);
        t = x * cs - y * sn;
        y = x * sn + y * cs;
        x = t;
    }
}

static float wrapf(float a, float m) { return a - m * fm_floorf(a / m); }

static uint16_t inst_col(int i)          /* each instrument's ink */
{
    static const uint16_t C[I_N] = {RGB(190, 118, 46), RGB(150, 70, 46), RGB(58, 92, 150), RGB(206, 64, 44),
                                    RGB(40, 136, 136), RGB(84, 128, 60)};
    return i >= 0 && i < I_N ? C[i] : K_INK;
}

static void draw_garden(void)
{
    uint32_t now = en_now_ms, i, w = en_log_w;
    float hot[NSTONE + 3] = {0};             /* how freshly each stone (the seal, the keys) was struck */
    int s, fieldv = proj.par[P_FIELD], season = en_season & 3;
    uint16_t p = swap16(K_PAPER), l = swap16(K_RAKE);
    if (gd.seed != en_track_seed || !gd.seed)
        garden_layout(en_track_seed | 1u);
    /* the gravel */
    for (s = 0; s < GH; s++) {
        uint16_t *q = &cv_px[(uint32_t)(GY + s) * cv_w];
        int x;
        for (x = 0; x < 240; x++)
            q[x] = gd.rake[s][x >> 3] >> (x & 7) & 1u ? l : p;
    }
    cv_rect(3, GY, 1, GH, K_PDIM);           /* the garden's edge: a plan's frame */
    cv_rect(236, GY, 1, GH, K_PDIM);
    cv_rect(3, GY, 234, 1, K_PDIM);
    cv_rect(3, GY + GH - 1, 234, 1, K_PDIM);
    /* the notes: rings from their stones */
    for (i = w > EN_NLOG ? w - EN_NLOG : 0u; i != w; i++) {
        en_logn_t n = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        float age = (float)(now - n.on), tau = n.tau ? (float)n.tau : 1000.0f, a, r, cx, cy, r0;
        int k;
        if (!n.on || (int32_t)(now - n.on) < 0 || age > 5000.0f)
            continue;
        if (n.src < NSTONE) {
            k = n.src;
            cx = (float)gd.sx[k];
            cy = (float)(gd.sy[k] + GY);
            r0 = (float)gd.srx[k] + 2.0f;
        } else if (n.src == SRC_BELL) {
            k = NSTONE;
            cx = (float)SEAL_X + 9.0f;
            cy = (float)SEAL_Y + 9.0f;
            r0 = 12.0f;
        } else {
            k = NSTONE + 1;
            cx = (float)KEYS_X;
            cy = (float)KEYS_Y;
            r0 = 3.0f;
        }
        a = ((float)n.vel * (1.0f / 110.0f) + 0.2f) * fm_expf(-age / (tau * 1.6f + 300.0f));
        if (a > hot[k])
            hot[k] = a;
        if (a < 0.04f)
            continue;
        r = r0 + age * 0.011f;
        ring(cx, cy, r, inst_col(n.inst), q16(a * 1.4f));
        ring(cx, cy, r + 0.8f, inst_col(n.inst), q16(a * 0.7f));
        if (age < 900.0f)
            ring(cx, cy, r - 4.0f, inst_col(n.inst), q16(a * 0.45f * (1.0f - age / 900.0f)));
    }
    /* the field: drips and frogs ring the basin, a bird crosses, a gust streaks, crickets wink */
    if (en_field_w != gd.fw) {
        uint32_t r = en_field_w * 2654435761u;
        gd.fw = en_field_w;
        s = gd.fn++ % NFEV;
        gd.fev[s].t = now;
        gd.fev[s].kind = en_field_kind;
        gd.fev[s].x = (int16_t)(20 + (int)(r >> 8) % 160);
        gd.fev[s].y = (int16_t)(GY + 8 + (int)(r >> 20) % 30);
    }
    ellipse((float)gd.bx + 1.5f, (float)(gd.by + GY) + 1.5f, 11.0f, 8.5f, K_RAKE, 16);
    ellipse((float)gd.bx, (float)(gd.by + GY), 11.0f, 8.0f, K_STONE, 16);
    ellipse((float)gd.bx, (float)(gd.by + GY), 7.5f, 5.2f, K_WATER, 16);
    if (fieldv > MIX_OFF)
        for (s = 0; s < NFEV; s++) {
            float age = (float)(now - gd.fev[s].t), f;
            if (!gd.fev[s].t || age > 4000.0f || (int32_t)(now - gd.fev[s].t) < 0)
                continue;
            f = 1.0f - age / 4000.0f;
            switch (gd.fev[s].kind) {
            case FK_DRIP: case FK_FROG:
                ring((float)gd.bx, (float)(gd.by + GY), 4.0f + age * 0.006f, RGB(70, 104, 140), q16(f * 0.9f));
                if (gd.fev[s].kind == FK_FROG)
                    ring((float)gd.bx, (float)(gd.by + GY), 1.0f + age * 0.006f, RGB(70, 104, 140), q16(f * 0.6f));
                break;
            case FK_BIRD: {                      /* two strokes, drifting up and right */
                float bx = (float)gd.fev[s].x + age * 0.012f, by = (float)gd.fev[s].y - age * 0.004f,
                      fl = 2.0f + 1.5f * fm_sinf(age * 0.012f);
                if (by > GY + 2) {
                    rod(bx - 4.0f, by - fl, bx, by, 0.6f, K_INK, 240.0f);
                    rod(bx, by, bx + 4.0f, by - fl, 0.6f, K_INK, 240.0f);
                }
                break;
            }
            case FK_GUST: {
                int32_t gx = (int32_t)(age * 0.08f) - 60, gy = gd.fev[s].y + 20;
                for (i = 0; i < 60; i++)
                    if (gx + (int32_t)i > 4 && gx + (int32_t)i < 236)
                        px_blend(gx + (int32_t)i, gy, K_PDIM, (uint32_t)(q16(f * 0.7f) * (60 - i) / 60));
                break;
            }
            default:                             /* crickets: three dots by the frame's foot */
                for (i = 0; i < 3; i++)
                    disc((float)gd.fev[s].x + (float)i * 5.0f, (float)(GY + GH - 6), 0.9f, K_INK);
                break;
            }
        }
    /* the stones: a shadow, the stone, its light side, moss while its loop plays */
    for (s = 0; s < NSTONE; s++) {
        float cx = (float)gd.sx[s], cy = (float)(gd.sy[s] + GY), rx = (float)gd.srx[s], ry = (float)gd.sry[s];
        int live = en_src_inst[s] != 0xFF && (en_src_live >> s & 1u);
        ellipse(cx + 2.0f, cy + 2.0f, rx, ry, K_RAKE, 16);
        ellipse(cx, cy, rx, ry, K_STONE, 16);
        ellipse(cx - rx * 0.25f, cy - ry * 0.3f, rx * 0.55f, ry * 0.45f, RGB(132, 126, 116), 12);
        if (live)
            ellipse(cx + rx * 0.2f, cy + ry * 0.25f, rx * 0.55f, ry * 0.5f,
                    mix(K_MOSS, RGB(170, 196, 96), q16(hot[s] * 1.4f)), 16);
    }
    /* the seal: the bells' stamp, brighter as one rings */
    {
        int a = 9 + q16(hot[NSTONE] * 1.2f) * 7 / 16;
        cv_round(SEAL_X, SEAL_Y, 18, 18, 2, mix(K_PAPER, K_ACC, a));
        cv_rect(SEAL_X + 4, SEAL_Y + 4, 10, 1, K_PAPER);
        cv_rect(SEAL_X + 8, SEAL_Y + 4, 2, 10, K_PAPER);
        cv_rect(SEAL_X + 4, SEAL_Y + 9, 10, 1, K_PAPER);
        cv_rect(SEAL_X + 4, SEAL_Y + 13, 10, 1, K_PAPER);
    }
    /* the season, drifting: as many as the field's level (none when off) */
    if (fieldv > MIX_OFF) {
        static const uint16_t SC[4] = {RGB(226, 150, 166), RGB(176, 190, 60), RGB(204, 112, 48), RGB(150, 170, 196)};
        int np = 4 + (fieldv - MIX_OFF) / 4, j;
        float t = (float)(now % 600000u) * 0.001f;
        for (j = 0; j < np; j++) {
            uint32_t h = (uint32_t)(j + 1) * 2654435761u;
            float vx = season == 3 ? 1.5f : 4.0f + (float)(h >> 28), vy = season == 1 ? 0.0f : 3.0f + (float)(h >> 29),
                  x = wrapf((float)(h >> 8 & 255u) + t * vx, 232.0f) + 4.0f,
                  y = wrapf((float)(h >> 16 & 127u) + t * vy, (float)(GH - 4)) + (float)GY + 2.0f, a = 0.85f;
            if (season == 1)                      /* fireflies: still, glowing in and out */
                a = 0.5f + 0.5f * fm_sinf(t * 1.3f + (float)(h >> 24));
            disc(x, y, season == 3 ? 1.1f : 1.4f, SC[season]);
            if (a < 0.6f)
                disc(x, y, 1.6f, K_PAPER);
        }
    }
}

/* the tiles: the twelve pitch classes from C; the harmony's dark, its root vermilion, the key's outlined */
static void draw_tiles(void)
{
    int i;
    uint16_t pcs = en_playing ? en_chord_pcs : 0;
    for (i = 0; i < 12; i++) {
        int32_t x = 12 + i * 18;
        uint16_t c = K_RAKE;
        if (pcs >> i & 1u)
            c = i == en_chord_root % 12 ? K_ACC : K_BG;
        cv_rect(x, TILE_Y, 16, 9, c);
        if (i == en_key % 12 && !(pcs >> i & 1u)) {
            cv_rect(x, TILE_Y, 16, 9, K_PDIM);
            cv_rect(x + 1, TILE_Y + 1, 14, 7, K_PAPER);
        }
    }
}

/* the top: the piece's title; under it its form, key and mode, its pulse; its time on the right */
static void draw_top(void)
{
    char t[40], *e;
    uint32_t ms = en_track_ms;
    int32_t w;
    en_title(en_track_seed, en_idiom, t);
    if (t[0] >= 'a' && t[0] <= 'z')
        t[0] = (char)(t[0] - 32);
    cv_text(8, 0, &FONT_S, t, en_playing ? K_INK : K_PDIM);
    e = cat_s(t, en_idiom_name(en_idiom));
    e = cat_s(e, ", ");
    e = cat_s(e, EN_NOTE_NAME[en_key % 12]);
    e = cat_s(e, " ");
    e = cat_s(e, en_mode_name(en_mode));
    if (en_idiom != ID_FLOAT) {
        e = cat_s(e, ", ");
        e = cat_u(e, en_meter);
        cat_s(e, "/4");
    }
    cv_text(8, 17, &FONT_XS, t, K_PDIM);
    if (en_phase == PH_GAP)
        cat_s(t, "next");
    else
        cat_time(t, ms);
    w = text_w(&FONT_XS, t);
    cv_text(232 - w, 17, &FONT_XS, t, en_phase == PH_GAP ? K_ACC : K_PDIM);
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
    case B_ENV: L("THE COLOUR"); L("ECHO, CHORUS, CHANGE,"); L(" SEASON"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, LENGTH, KEYS,"); L(" LIGHTS"); break;
    case B_FX: L("THE MIX"); L("MOTIF, PAD, BELLS, FIELD"); L("OFF TO +6 DB, FOR ALL"); L("HOME: BACK"); break;
    case B_EDIT: L("THE NEXT PIECE:"); L("A NEW KEY AND GARDEN"); break;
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
    cv_round(17, 15, 206, 114, 6, RGB(246, 242, 230));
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
    h = hash(hash(hash(2166136261u, en_now_ms / 50u), en_log_w ^ en_field_w << 16 ^ (uint32_t)proj.par[P_FIELD] << 24),
             en_track_seed ^ (uint32_t)en_phase << 2 ^ (uint32_t)en_playing << 4 ^ en_chord_pcs << 8 ^
                 (uint32_t)en_src_live << 20);
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, K_PAPER);
    draw_garden();
    draw_tiles();
    draw_top();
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
 * knob as it turns; a help card as it comes up; each new piece (its title, idiom, key, tempo); playing and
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
static void sp_track_text(void)                  /* "Piece 12, quiet rooms. Nocturne in F minor, 52 BPM" */
{
    char t[32];
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Piece ");
    sp_int(en_track_no);
    sp_cat(", ");
    en_title(en_track_seed, en_idiom, t);
    sp_cat(t);
    sp_cat(". ");
    sp_cat(en_idiom_name(en_idiom));
    sp_cat(" in ");
    sp_key();
    sp_cat(", ");
    sp_int(en_bpm);
    sp_cat(" BPM");
}
static void sp_record(void)                      /* WHERE's second part: the piece, how far in */
{
    char t[12];
    sp_track_text();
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
    uint8_t keep_key = en_key, keep_mode = en_mode, keep_rep = en_repeat_on, keep_idiom = en_idiom;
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
        en_mode = (uint8_t)(x % 5);
        en_idiom = (uint8_t)(x % ID_N);
        proj.style = (uint8_t)(x * 3 % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    for (x = 0; x < 300; x++) {                  /* pieces: their titles, idioms, keys and tempos */
        en_track_no = (uint32_t)x + 1u;
        en_track_seed = en_track_rand(0x4B4E4B59u, (uint32_t)x + 1u);
        en_key = (uint8_t)(x % 12);
        en_mode = (uint8_t)(x % 5);
        en_idiom = (uint8_t)(x / 5 % ID_N);
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    en_track_no = keep_no;
    en_track_seed = keep_seed;
    en_key = keep_key;
    en_mode = keep_mode;
    en_idiom = keep_idiom;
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

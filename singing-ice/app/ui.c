/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SINGING ICE: ashtonwallen, 2026 */
/* SINGING ICE's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE and GLASS HARP: its
 * knobs, help cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the host
 * simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the ice sings now (a phrase)
 *   PRESETS        the preset (each kept as left)    ALGORITHM     the air's level (the mix's Air)
 *   HOME ENV GLO   the pages: Ice, Space, Setup      FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           a pew onto the set's nearest note
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_TABLE, V_ROOM, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Ice", "Space", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_ICE, P_PACE, P_BOOMS, P_SWEEP},
    {P_LAKE, P_ECHO, P_TONE, P_WIDTH},
    {P_DRIFT, P_EVENTS, P_TOUCH, K_LEDS},
    {P_MICE, P_MAIR, P_MDRONE, P_MSKY},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Ice", "Pace", "Booms", "Sweep"},
    {"Lake", "Echo", "Tone", "Width"},
    {"Drift", "Events", "Touch", "Lights"},
    {"Ice", "Air", "Drone", "Sky"},
};

/* the screen's colours: a winter night: ink blue, frost white, the ice's cyan */
#define K_BG RGB(6, 8, 16)
#define K_PANEL RGB(24, 32, 50)
#define K_LINE RGB(40, 52, 74)
#define K_DIM RGB(120, 136, 160)
#define K_TEXT RGB(232, 238, 246)
#define K_ACC RGB(150, 214, 246)
#define K_SOFT RGB(196, 176, 250)
#define K_LOW RGB(210, 92, 64)                 /* the battery at one bar or none */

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
    char msg[2][28];
    uint32_t msg_until;
    int8_t touched;
    uint32_t touch_until;
    uint32_t frame;
    uint32_t sig[3];
    uint8_t key_note[NKEYS];           /* the note each key sent (its octave then) */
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
static char *cat_age(char *b, uint32_t min)      /* "3h 05m", "12m", "2d 4h" */
{
    if (min >= 2880u) {
        b = cat_s(cat_u(b, min / 1440u), "d ");
        return cat_s(cat_u(b, min % 1440u / 60u), "h");
    }
    if (min >= 60u) {
        b = cat_s(cat_u(b, min / 60u), "h ");
        *b++ = (char)('0' + min % 60u / 10u);
        *b++ = (char)('0' + min % 10u);
        return cat_s(b, "m");
    }
    return cat_s(cat_u(b, min), "m");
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
static void set_style(int i)                    /* the preset playing kept as it is; preset i as it was left */
{
    project_style(i);
    project_apply();
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
    say_as("SINGING ICE", en_style_name(proj.style), 0);
    sp_style();
    mark_dirty();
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
        en_next();
        say("THE ICE", "SINGS");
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
            say("RESTING", 0);
        } else {
            en_play(1);
            say("PLAYING", 0);
        }
        break;
    case B_OCTDN: case B_OCTUP: {
        int o = proj.oct + (b == B_OCTUP ? 1 : -1);
        char t[8];
        if (o < 0 || o > 4) {
            warn("KEYS OCTAVE", o < 0 ? "LOWEST" : "HIGHEST");
            break;
        }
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
            say("SAVED", 0);
        } else {
            warn("NOT SAVED", "FLASH ERROR");
        }
        break;
    default: break;
    }
}

/* MIDI in (USB and the TRS jack): notes sing the ice too */
static void midi_in(void)
{
    uint32_t pkt;
    while (plat_midi_in(&pkt, 0)) {
        uint32_t st = (pkt >> 8) & 0xF0u, n = (pkt >> 16) & 0x7Fu, v = pkt >> 24;
        if (st == 0x90u)
            en_note((int)n, (int)v);
        else if (st == 0x80u)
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
    for (i = 0; i < NKEYS; i++)                  /* a key: a pew onto the nearest note (key 0 is F3) */
        if (ch >> i & 1u) {
            if (keys >> i & 1u) {
                int n = 53 + (int)i + (proj.oct - 2) * 12;
                ui.key_note[i] = (uint8_t)n;
                en_note(n, 100);
            } else {
                en_note(ui.key_note[i], 0);
            }
        }
    midi_in();
    if ((e = plat_enc(EN_SELECT)) != 0) {        /* SELECT: the pages */
        int v = (int)ui.view + (e > 0 ? 1 : -1);
        if (v >= 0 && v < NVIEWS)
            set_view(v);
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: the air's level, from any page */
        char t[12];
        turn(EN_ALGO, P_MAIR, e);
        en_param_text(P_MAIR, proj.par[P_MAIR], t);
        if (ui.view == V_MIX) {
            ui.touched = 1;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("AIR", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_style(proj.style + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                       /* held: the preset's knobs back to its recipe (not saved) */
        ui.btn_used |= 1u << B_SAVE;
        ui.help = 0;
        project_style_reset();
        {
            int p;
            for (p = 0; p < P_NPARAMS; p++)
                en_set(p, proj.par[p]);
        }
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
/* three bands: the header (28 px), the lake (144), the knobs (68) */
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
/* a soft glow: a disc fading out from its centre, a (0..1) at the middle */
static void glow(float cx, float cy, float r, uint16_t c, float a)
{
    int32_t x0 = (int32_t)fm_floorf(cx - r), x1 = (int32_t)(cx + r + 1.0f);
    int32_t y0 = (int32_t)fm_floorf(cy - r), y1 = (int32_t)(cy + r + 1.0f), x, y;
    float k = 1.0f / (r * r);
    if (a <= 0.02f)
        return;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, d = 1.0f - (dx * dx + dy * dy) * k;
            if (d > 0.0f)
                px_blend(x, y, c, (uint32_t)(d * d * a * 16.0f));
        }
}
/* a thin anti-aliased line: discs along it */
static void rod(float x0, float y0, float x1, float y1, float r, uint16_t c)
{
    float dx = x1 - x0, dy = y1 - y0, len = fm_sqrtf(dx * dx + dy * dy), t;
    int i, n = (int)(len / 1.2f) + 1;
    for (i = 0; i <= n; i++) {
        t = (float)i / (float)n;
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


static const char *const QUAL[4] = {"", "m", "sus", "+"};
static void chord_name(char *t)
{
    cat_s(cat_s(t, EN_NOTE_NAME[en_chord_pc % 12]), QUAL[en_chord_q & 3]);
}

/* the header: the preset in a tag; on the right the battery, unsaved, the chord in a pill (lit while the ice
 * sings), resting */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_chord_pc << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 |
                                                   (uint32_t)en_chord_q << 20 | (uint32_t)en_singing << 23),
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
        chord_name(t);                           /* the chord the lake is on */
        w = text_w(&FONT_S, t) + 10;
        x -= w;
        cv_round(x, 6, w, 17, 5, en_playing && en_singing ? K_ACC : K_LINE);
        text_c(x + w / 2, 6, &FONT_S, t, K_BG);
        x -= text_w(&FONT_XS, "CHORD") + 4;
        cv_text(x, 8, &FONT_XS, "CHORD", K_DIM);
        x -= 4;
        if (!en_playing) {                       /* resting: two bars */
            x -= 10;
            cv_rect(x, 9, 3, 10, K_DIM);
            cv_rect(x + 5, 9, 3, 10, K_DIM);
            x -= 4;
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


/* ---- the scene: a frozen lake under a huge sky. The stars and the Milky Way turn slowly about the pole as the
 * preset's time goes on; an aurora hangs its curtains when one comes; the far shore's spruces stand along the
 * horizon; on the ice the cracks light up in the colour of the note as they sing, the light running along them; a
 * skater crosses far off; blown ice crystals stream over it in the wind */
#define HOR_Y 88                                 /* the horizon (the far shore's foot) */
#define ICE_Y 90                                 /* the ice, from here down */
#define INFO_Y 128
#define POLE_X 54.0f                             /* the pole the sky turns about (off the top) */
#define POLE_Y -46.0f
static en_world_t uw;                            /* the world, as last read */

/* each preset's sky: the sky high up, at the horizon, the ice */
static const uint16_t SKY[EN_NSTYLES][3] = {
    {RGB(6, 10, 30), RGB(34, 46, 84), RGB(30, 40, 62)},      /* Ice Heave: evening's last blue */
    {RGB(4, 6, 18), RGB(30, 28, 44), RGB(26, 30, 42)},       /* Bob House: a shanty's lamp, night */
    {RGB(2, 4, 12), RGB(16, 24, 46), RGB(22, 30, 48)},       /* Forty Below: hard, clear, black */
    {RGB(12, 18, 44), RGB(70, 72, 104), RGB(44, 52, 74)},    /* Chandelier: late season, soft */
    {RGB(4, 10, 24), RGB(22, 44, 66), RGB(22, 38, 54)},      /* Seiche: deep teal */
    {RGB(2, 8, 18), RGB(14, 40, 44), RGB(18, 34, 40)},       /* Green Curtain: aurora country */
    {RGB(8, 12, 32), RGB(52, 46, 76), RGB(40, 44, 66)},      /* Skate Key: the town's glow */
    {RGB(3, 6, 20), RGB(24, 30, 64), RGB(26, 32, 56)},       /* Thermal Crack: indigo */
    {RGB(6, 8, 24), RGB(40, 36, 58), RGB(32, 34, 50)},       /* Auger Hole */
    {RGB(1, 2, 10), RGB(10, 14, 34), RGB(16, 20, 36)},       /* Cassiopeia: the darkest sky */
    {RGB(4, 8, 22), RGB(36, 50, 78), RGB(34, 44, 64)},       /* Ice Road: wide and pale */
    {RGB(4, 8, 20), RGB(44, 58, 72), RGB(28, 36, 50)},       /* Wolf Hour: the first grey before light */
    {RGB(6, 10, 26), RGB(36, 44, 66), RGB(30, 40, 58)},      /* Open Lead: windswept */
};
static const uint8_t STARRY[EN_NSTYLES] = {10, 13, 16, 8, 12, 14, 9, 13, 12, 16, 12, 9, 11};

/* a note's light: by its place in the octave, ice blue through violet to a pale gold */
static uint16_t pc_col(int pc)
{
    static const uint16_t C[12] = {
        RGB(150, 230, 255), RGB(140, 200, 255), RGB(170, 190, 255), RGB(200, 180, 255), RGB(230, 180, 250),
        RGB(255, 190, 230), RGB(255, 214, 190), RGB(250, 236, 170), RGB(210, 250, 190), RGB(160, 250, 210),
        RGB(140, 245, 240), RGB(150, 240, 255)};
    return C[(pc % 12 + 12) % 12];
}

/* the sky's points about the pole (px x 4): stars, and the Milky Way's (its stars and its haze); brightness, kind */
#define NSTAR 1300
#define NBAND 900
static struct {
    int16_t x, y;
    uint8_t b, kind;                             /* kind 0 a star, 1 a band star, 2 the band's haze */
} sky_pt[NSTAR + NBAND];
static int sky_ready;
static void sky_init(void)
{
    uint32_t h = 0x53544152u;
    int i;
    for (i = 0; i < NSTAR + NBAND; i++) {
        float x, y;
        h = en_hash(h, (uint32_t)i);
        if (i < NSTAR) {                         /* spread evenly over the ring the sky turns through */
            float u = (float)(h & 0xFFFFu) / 65536.0f, th = (float)(h >> 16) * (FM_TWO_PI / 65536.0f);
            float r = fm_sqrtf(u * (238.0f * 238.0f - 40.0f * 40.0f) + 40.0f * 40.0f);
            x = r * fm_cosf(th);
            y = r * fm_sinf(th);
            sky_pt[i].kind = 0;
            sky_pt[i].b = (uint8_t)(h >> 8 & 0xFFu);
        } else {                                 /* the band: across the sky, thicker in its middle */
            float t = (float)(h & 0xFFFFu) / 65536.0f, o;
            uint32_t g = en_hash(h, 77u);
            o = ((float)(g & 255u) + (float)(g >> 8 & 255u) + (float)(g >> 16 & 255u)) / 765.0f - 0.5f;
            x = -40.0f + 340.0f * t;
            y = 120.0f - 0.6f * x + o * (40.0f + 22.0f * fm_sinf(t * 9.0f));
            x -= POLE_X;
            y -= POLE_Y;
            sky_pt[i].kind = (uint8_t)((g >> 24 & 3u) ? 2 : 1);
            sky_pt[i].b = (uint8_t)(g >> 12 & 0xFFu);
        }
        sky_pt[i].x = (int16_t)(x * 4.0f);
        sky_pt[i].y = (int16_t)(y * 4.0f);
    }
    sky_ready = 1;
}

/* the far shore: a low line of hills with spruce tops; its height at x */
static int8_t shore_h[240];
static int shore_style = -1;
static void shore_init(int st)
{
    int32_t x;
    uint32_t h = en_hash(0x53484F52u, (uint32_t)st);
    float p1 = (float)(h & 255u) * 0.05f, p2 = (float)(h >> 8 & 255u) * 0.05f;
    for (x = 0; x < 240; x++) {
        float b = 2.0f + 1.5f * fm_sinf((float)x * 0.021f + p1) + 1.0f * fm_sinf((float)x * 0.057f + p2);
        shore_h[x] = (int8_t)(b < 1.0f ? 1.0f : b);
    }
    for (x = 2; x < 238;) {                      /* the spruces: narrow spires */
        uint32_t g = en_hash(h, (uint32_t)x);
        int32_t th = 2 + (int32_t)(g % 6u), k;
        if ((g >> 8) % 6u == 0u)
            th += 4;
        for (k = -2; k <= 2; k++) {
            int32_t hh = shore_h[x] + th - (k < 0 ? -k : k) * (th / 3 + 1);
            if (x + k >= 0 && x + k < 240 && hh > shore_h[x + k])
                shore_h[x + k] = (int8_t)hh;
        }
        x += 2 + (int32_t)((g >> 12) % 5u);
    }
    shore_style = st;
}

/* where the sky's points are now: the sky turns once a day (of the preset's time) about the pole */
static float sky_c, sky_s;
static int sky_xy(int i, int32_t *x, int32_t *y)
{
    float px = (float)sky_pt[i].x * 0.25f, py = (float)sky_pt[i].y * 0.25f;
    *x = (int32_t)(POLE_X + px * sky_c - py * sky_s);
    *y = (int32_t)(POLE_Y + px * sky_s + py * sky_c);
    return *x >= 0 && *x < 240 && *y >= 0 && *y < HOR_Y - shore_h[*x];
}

static void draw_sky(uint32_t now)
{
    int st = proj.style % EN_NSTYLES, i;
    uint16_t top = SKY[st][0], hor = SKY[st][1];
    float rot = ((float)uw.minutes + (float)(now % 60000u) * (1.0f / 60000.0f)) * (FM_TWO_PI / 1440.0f);
    float aur = en_aurora, starry = (float)STARRY[st] / 16.0f * (1.0f - 0.35f * en_wind);
    int32_t y, x, yy;
    hor = mix(hor, RGB(30, 90, 70), q16(aur * 0.45f));
    for (y = 0; y < HOR_Y; y++)
        cv_rect(0, y, 240, 1, mix(top, hor, y * y * 16 / (HOR_Y * HOR_Y)));
    if (!sky_ready)
        sky_init();
    sky_c = fm_cosf(rot);
    sky_s = fm_sinf(rot);
    for (i = 0; i < NSTAR + NBAND; i++) {        /* the stars and the band, turned; the bright ones on the ice too */
        uint32_t b = sky_pt[i].b, a;
        if (!sky_xy(i, &x, &yy))
            continue;
        if (sky_pt[i].kind == 2) {               /* the haze */
            px_blend(x, yy, RGB(180, 190, 230), (uint32_t)(starry * 4.0f) + (b & 1u));
            continue;
        }
        if (sky_pt[i].kind == 0 && b > (uint32_t)(110.0f + 145.0f * starry))
            continue;                            /* (fewer in a pale sky) */
        a = 4u + (b * 9u >> 8);
        if (((now / 300u + b * 7u) & 31u) == 0u) /* a twinkle */
            a = a > 4u ? a - 3u : a;
        a = (uint32_t)((float)a * (0.55f + 0.45f * starry) * (1.0f - 0.45f * (float)yy / (float)HOR_Y)) + 3u;
        px_blend(x, yy, b > 238u ? RGB(255, 232, 200) : b > 205u ? RGB(200, 220, 255) : RGB(235, 240, 255), a);
        if (b > 244u) {                          /* the brightest: a little cross */
            px_blend(x - 1, yy, RGB(220, 230, 255), a / 3u);
            px_blend(x + 1, yy, RGB(220, 230, 255), a / 3u);
            px_blend(x, yy - 1, RGB(220, 230, 255), a / 3u);
            px_blend(x, yy + 1, RGB(220, 230, 255), a / 3u);
        }
    }
    if (aur > 0.02f) {                           /* the aurora: curtains along a slow wave, green below, violet above */
        float t = (float)(now % 600000u) * 0.001f;
        for (x = 0; x < 240; x++) {
            float base = 52.0f + 10.0f * fm_sinf((float)x * 0.026f + t * 0.11f) + 4.0f * fm_sinf((float)x * 0.071f - t * 0.17f);
            float in = 0.55f + 0.45f * fm_sinf((float)x * 0.13f + t * 0.6f) * fm_sinf((float)x * 0.031f - t * 0.23f);
            int32_t hgt = 18 + (int32_t)(18.0f * in), k;
            in *= aur;
            for (k = 0; k < hgt; k++) {
                float f = (float)k / (float)hgt, a = in * (k < 3 ? (float)(k + 1) / 3.0f : 1.0f - f * 0.85f);
                yy = (int32_t)base - k;
                if (yy < 0 || yy >= HOR_Y - shore_h[x])
                    continue;
                px_blend(x, yy, mix(RGB(90, 255, 160), RGB(190, 120, 255), q16(f * 1.3f)), (uint32_t)(a * 9.0f));
            }
        }
    }
}

static void draw_shore(void)
{
    int32_t x;
    for (x = 0; x < 240; x++)
        cv_rect(x, HOR_Y - shore_h[x], 1, shore_h[x] + ICE_Y - HOR_Y, RGB(4, 6, 10));
}

/* the cracks: each preset's own, long jagged lines across the ice (one branch each), nearer ones lower and longer */
#define NCRACK 7
#define NCP 12
#define NBR 4
static int16_t crack_pt[NCRACK][NCP + NBR][2];
static uint8_t crack_bk[NCRACK];                 /* where its branch leaves it */
static int crack_style = -1;
static void cracks_init(int st)
{
    int c, k;
    uint32_t h = en_hash(0x43524B53u, (uint32_t)st);
    for (c = 0; c < NCRACK; c++) {
        float d = (float)c / (float)(NCRACK - 1), y = (float)ICE_Y + 3.0f + d * (float)(INFO_Y - ICE_Y - 9);
        float seg = 5.0f + 9.0f * d, x, ang, s = 0.35f + 0.65f * d;
        h = en_hash(h, (uint32_t)c);
        x = (float)(h % 120u) - 40.0f + (float)(c & 1) * 60.0f;
        ang = ((float)(h >> 8 & 255u) / 255.0f - 0.5f) * 0.5f;
        for (k = 0; k < NCP; k++) {
            uint32_t g = en_hash(h, (uint32_t)k + 11u);
            crack_pt[c][k][0] = (int16_t)x;
            crack_pt[c][k][1] = (int16_t)y;
            ang += ((float)(g & 255u) / 255.0f - 0.5f) * 0.9f;
            ang = fm_clampf(ang, -0.6f, 0.6f);
            x += seg * fm_cosf(ang) * (0.7f + 0.6f * (float)(g >> 8 & 255u) / 255.0f);
            y += seg * fm_sinf(ang) * s * 0.5f;
            y = fm_clampf(y, (float)ICE_Y + 2.0f, (float)INFO_Y - 4.0f);
        }
        crack_bk[c] = (uint8_t)(3 + h % 6u);
        x = crack_pt[c][crack_bk[c]][0];
        y = crack_pt[c][crack_bk[c]][1];
        ang = (h >> 20 & 1u) ? 0.9f : -0.9f;
        for (k = 0; k < NBR; k++) {
            uint32_t g = en_hash(h, (uint32_t)k + 97u);
            ang += ((float)(g & 255u) / 255.0f - 0.5f) * 0.6f;
            x += seg * 0.7f * fm_cosf(ang);
            y += seg * 0.7f * fm_sinf(ang) * s * 0.5f;
            y = fm_clampf(y, (float)ICE_Y + 2.0f, (float)INFO_Y - 4.0f);
            crack_pt[c][NCP + k][0] = (int16_t)x;
            crack_pt[c][NCP + k][1] = (int16_t)y;
        }
    }
    crack_style = st;
}
/* the light on each crack: when it was struck, by what (the log), from which end the light runs */
static uint32_t crack_on[NCRACK];
static uint8_t crack_vel[NCRACK], crack_kind[NCRACK], crack_dir[NCRACK];
static int8_t crack_pc[NCRACK];
static uint32_t log_seen;
static void cracks_take(void)
{
    uint32_t w = en_log_w, i;
    if (w - log_seen > EN_NLOG)
        log_seen = w - EN_NLOG;
    for (i = log_seen; i != w; i++) {
        en_logn_t l = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        int c, best = 0;
        float bd = 1e9f, x = 120.0f + (float)l.pan * 1.1f, want;
        if (!l.on)
            continue;
        /* the booms on the nearest cracks, the tinkles far off, the pews spread by their note */
        want = l.kind == K_BOOM ? 5.5f : l.kind == K_GROAN ? 4.5f : l.kind == K_TINKLE ? 0.5f :
               1.0f + (float)((l.pc * 5) % 7) * 0.6f;
        for (c = 0; c < NCRACK; c++) {
            float cx = (float)(crack_pt[c][0][0] + crack_pt[c][NCP - 1][0]) * 0.5f;
            float d = fm_fabsf(cx - x) * 0.02f + fm_fabsf((float)c - want) +
                      (crack_on[c] && l.on - crack_on[c] < 900u ? 3.0f : 0.0f);
            if (d < bd) {
                bd = d;
                best = c;
            }
        }
        crack_on[best] = l.on;
        crack_vel[best] = l.vel;
        crack_kind[best] = l.kind;
        crack_pc[best] = l.pc;
        crack_dir[best] = (uint8_t)(l.pan < 0);
    }
    log_seen = w;
}

/* a line of the crack from point a to b: its pixels, lit up to head (0..1 along the crack, from t0 to t1) */
static void crack_seg(int c, int a, int b, float t0, float t1, int lit, float head, float al, uint16_t col)
{
    int32_t x0 = crack_pt[c][a][0], y0 = crack_pt[c][a][1], x1 = crack_pt[c][b][0], y1 = crack_pt[c][b][1];
    int32_t dx = x1 - x0, dy = y1 - y0, adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy, n = adx > ady ? adx : ady, s;
    uint32_t base = (uint32_t)(3 + c / 2);
    if (n < 1)
        n = 1;
    for (s = 0; s < n; s++) {
        int32_t px = x0 + dx * s / n, py = y0 + dy * s / n;
        float t = t0 + (t1 - t0) * (float)s / (float)n, a;
        px_blend(px, py, RGB(200, 216, 238), base);
        if (!lit || t > head)
            continue;
        a = fm_minf(al * (head - t < 0.2f ? 1.4f : 0.8f), 1.0f);
        px_blend(px, py, col, (uint32_t)(a * 16.0f));
        px_blend(px, py - 1, col, (uint32_t)(a * 8.0f));
        px_blend(px, py + 1, col, (uint32_t)(a * (c > 2 ? 7.0f : 3.0f)));
    }
}

static void draw_ice(uint32_t now)
{
    int st = proj.style % EN_NSTYLES, c, k, i;
    uint16_t ic = SKY[st][2], hor = SKY[st][1];
    int32_t y;
    float aur = en_aurora;
    for (y = ICE_Y - 2; y < MAIN_H; y++) {       /* the ice: the sky's light near the shore, darker toward us */
        int32_t t = y < ICE_Y ? 0 : (y - ICE_Y) * 16 / (MAIN_H - ICE_Y);
        uint16_t col = mix(mix(hor, ic, 7), mix(ic, RGB(6, 8, 14), 9), t);
        if (y > HOR_Y)
            cv_rect(0, y, 240, 1, mix(col, RGB(40, 160, 110), q16(aur * 0.3f * (float)(16 - t) / 16.0f)));
    }
    for (i = 0; i < NSTAR; i++) {                /* the brightest stars, reflected faintly */
        int32_t sx, sy, ry;
        if (sky_pt[i].b <= 244u || !sky_xy(i, &sx, &sy))
            continue;
        ry = HOR_Y + 3 + (HOR_Y - sy) * 2 / 5;
        if (ry < INFO_Y - 2) {
            px_blend(sx, ry, RGB(200, 214, 240), 4u);
            px_blend(sx, ry + 1, RGB(200, 214, 240), 2u);
        }
    }
    for (c = 0; c < NCRACK; c++) {               /* the cracks, and the light running along them */
        uint32_t age = now - crack_on[c];
        int lit = crack_on[c] && (int32_t)age >= 0 && age < 4500u;
        float run = crack_kind[c] == K_BOOM ? 1800.0f : crack_kind[c] == K_GROAN ? 2500.0f : 500.0f;
        float head = lit ? (float)age / run : 0.0f, fade = lit ? 1.0f - (float)age / 4500.0f : 0.0f;
        float al = fade * (0.35f + 0.65f * (float)crack_vel[c] / 127.0f), bt;
        uint16_t col = crack_kind[c] == K_BOOM ? RGB(176, 204, 255) : pc_col(crack_pc[c]);
        int dir = crack_dir[c];
        for (k = 0; k + 1 < NCP; k++) {
            float t0 = (float)k / (float)(NCP - 1), t1 = (float)(k + 1) / (float)(NCP - 1);
            crack_seg(c, k, k + 1, dir ? 1.0f - t0 : t0, dir ? 1.0f - t1 : t1, lit, head, al, col);
        }
        bt = (float)crack_bk[c] / (float)(NCP - 1);      /* the branch lights after the point it leaves from */
        bt = dir ? 1.0f - bt : bt;
        crack_seg(c, crack_bk[c], NCP, bt, bt + 0.12f, lit, head, al * 0.8f, col);
        for (k = 0; k + 1 < NBR; k++)
            crack_seg(c, NCP + k, NCP + k + 1, bt + 0.12f * (float)(k + 1), bt + 0.12f * (float)(k + 2), lit, head,
                      al * 0.8f, col);
        if (lit && head < 1.0f && age < 3000u) { /* the travelling spark */
            float along = dir ? 1.0f - head : head, f = along * (float)(NCP - 1), fr, sx, sy;
            int i0 = (int)f;
            if (i0 >= NCP - 1)
                i0 = NCP - 2;
            fr = f - (float)i0;
            sx = (float)crack_pt[c][i0][0] + fr * (float)(crack_pt[c][i0 + 1][0] - crack_pt[c][i0][0]);
            sy = (float)crack_pt[c][i0][1] + fr * (float)(crack_pt[c][i0 + 1][1] - crack_pt[c][i0][1]);
            glow(sx + 0.5f, sy + 0.5f, 3.0f + (float)c * 0.8f, col, 0.75f * fade);
            disc(sx + 0.5f, sy + 0.5f, 0.9f, mix(col, RGB(255, 255, 255), 10));
        }
    }
}

/* a skater far off, on the ice under the shore, legs swinging */
static void draw_skater(uint32_t now)
{
    float near = en_skate, x;
    int32_t xi, y, leg;
    uint16_t c = RGB(6, 8, 14);
    if (near < 0.05f || !en_playing)
        return;
    x = 120.0f + en_skate_x * 110.0f;
    xi = (int32_t)x;
    y = ICE_Y + 3 + (int32_t)(near * 6.0f);
    leg = (int32_t)((now / 520u) & 1u);
    cv_rect(xi, y - 6, 2, 2, c);                 /* the head */
    cv_rect(xi - (en_skate_x < 0.0f ? 0 : 1), y - 4, 2, 3, c);   /* the body, leaning */
    cv_rect(xi - 1 + leg * 2, y - 1, 1, 2, c);   /* the legs */
    cv_rect(xi + 1 - leg, y - 1, 1, 2, c);
    px_blend(xi - 3, y + 1, RGB(160, 180, 210), 4u);   /* the blade's line behind */
    px_blend(xi + 3, y + 1, RGB(160, 180, 210), 3u);
}

/* ice crystals blowing over the ice in the wind */
static void draw_wind(uint32_t now)
{
    float w = en_wind;
    int k, n = (int)(w * w * 40.0f);
    for (k = 0; k < n; k++) {
        uint32_t h = en_hash(0x57494E44u, (uint32_t)k);
        uint32_t sp = 60u + (h >> 20) % 80u, per = 260000u / sp;
        int32_t x = (int32_t)(((now / 4u + (h & 0xFFFFu)) % per) * sp / 1000u) - 10;
        int32_t y = ICE_Y + 2 + (int32_t)((h >> 8) % (uint32_t)(INFO_Y - ICE_Y - 6)), t;
        int32_t len = 3 + (y - ICE_Y) / 8;
        for (t = 0; t < len; t++)
            px_blend(x - t, y, RGB(210, 225, 245), (uint32_t)(5 - t * 4 / len));
    }
}

static int temp_c(void) { return -6 - (int)(en_cold * 30.0f + 0.5f); }   /* the cold as the screen shows it */

static void draw_info(void)                      /* along the bottom: the set, the cold and the event, the age */
{
    char t[40], *e;
    int tc = temp_c();
    e = cat_s(t, EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    e = cat_s(e, " ");
    cat_s(e, en_style_scale(proj.style));
    cv_text(6, INFO_Y, &FONT_XS, t, RGB(120, 140, 170));
    e = t;
    if (en_aurora > 0.3f)
        e = cat_s(e, "aurora  ");
    else if (en_snap > 0.3f)
        e = cat_s(e, "snap  ");
    else if (en_skate > 0.2f)
        e = cat_s(e, "skater  ");
    *e++ = '-';
    e = cat_s(cat_u(e, (uint32_t)(-tc)), " C  ");
    cat_age(e, uw.minutes);
    cv_text(234 - text_w(&FONT_XS, t), INFO_Y, &FONT_XS, t, RGB(120, 140, 170));
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms;
    en_world_get(&uw);
    if (shore_style != proj.style)
        shore_init(proj.style);
    if (crack_style != proj.style)
        cracks_init(proj.style);
    cracks_take();
    draw_sky(now);
    draw_shore();
    draw_ice(now);
    draw_skater(now);
    draw_wind(now);
    draw_info();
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
    case B_HOME: L("THE ICE"); L("ICE, PACE, BOOMS, SWEEP"); break;
    case B_ENV: L("THE SPACE"); L("LAKE, ECHO, TONE, WIDTH"); break;
    case B_GLO: L("THE SETUP"); L("DRIFT, EVENTS,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("ICE, AIR, DRONE, SKY"); L("HOME GOES BACK"); break;
    case B_EDIT: L("THE ICE SINGS"); L("A PHRASE NOW"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PRESET"); L("KEEP HOLDING: THIS ONE'S"); L(" KNOBS BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE PLACE"); L("ALGORITHM: AIR"); L("KEYS: SING THE ICE"); break;
    default: break;
    }
#undef L
    return n;
}

static void draw_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    cv_round(16, 10, 208, 124, 6, K_PANEL);
    cv_round(16, 10, 208, 26, 6, K_ACC);
    cv_rect(16, 30, 208, 6, K_ACC);
    text_c(120, 14, &FONT_B, BTN_LABEL[ui.help - 1], K_BG);
    for (k = 0; k < n; k++)
        text_c(120, 48 + k * 20, &FONT_S, l[k] + (l[k][0] == ' '), K_TEXT);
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
            cv_begin(240, MAIN_H, K_BG);
            draw_help();
            cv_blit(0, MAIN_Y);
        }
        return;
    }
    ui.sig[1] = 0;
    cv_begin(240, MAIN_H, K_BG);
    draw_scene();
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


/* the lights: the page's button, PLAY; the chord's notes on the keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = 0;
    int g;
    for (g = 0; g < 3; g++) {
        int16_t t[3];
        en_style_chord(proj.style, uw.path, uw.chord, t);
        pcs |= 1u << en_cents_pc(en_style_tonic(proj.style) * 100 + t[g]);
    }
    b |= 1u << VIEW_BTN[ui.view];
    if (en_playing)
        b |= 1u << B_PLAY;
    if (proj.leds && en_playing)
        for (i = 0; i < NKEYS; i++)
            if (pcs >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k | ui.keys);
}

/* AUTOSAVE (the flash wears, and a write can glitch the sound): the settings once the knobs have rested 10 s, at
 * most every 5 minutes; the world at most hourly. Both at a lull: the ice not singing, nothing begun for two
 * seconds, or resting. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static int lull(void)
{
    uint32_t now = en_now_ms;
    if (!en_playing)
        return 1;
    return !en_singing && now - en_last_note_ms >= 2000u;
}
static void autosave(void)
{
    uint32_t now = plat_ms(), since = now - ui.saved_t;
    int want;
    if (ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_REST || !lull())
        return;
    want = (ui.dirty && since >= AUTOSAVE_SETTINGS) || (en_playing && since >= AUTOSAVE_WORLD);
    if (!want)
        return;
    if (project_save() == 0)
        ui.dirty = 0;
    ui.saved_t = now;                            /* (a failed save waits its turn too) */
}

/* ------------------------------------------------------ screen reader --- */
/* The screen as text for a screen reader (announce.c; fm1-reader): a page once it settles, with its knobs; a
 * knob as it turns; a help card as it comes up; the preset as it changes; playing and resting; what a button did
 * (say). WHERE is the whole screen in two: the page and the header, then the lake. */
static struct {
    uint8_t view, help, started;
    int16_t val[4];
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
    sp_cat(sp_tp.playing ? ", playing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}

static void sp_record(void)                      /* WHERE's second part: the preset, its set, the chord, the cold, its age */
{
    char t[16];
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_scale(proj.style));
    sp_cat(" on ");
    sp_cat(EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    if (en_playing) {
        sp_cat(". Chord ");
        sp_cat(EN_NOTE_NAME[en_chord_pc % 12]);
        sp_cat(en_chord_q == 1 ? " minor" : en_chord_q == 2 ? " sus" : en_chord_q == 3 ? " augmented" : "");
    }
    sp_cat(". Minus ");
    sp_int((uint32_t)(-temp_c()));
    sp_cat(" degrees");
    if (en_aurora > 0.3f)
        sp_cat(". Aurora");
    else if (en_snap > 0.3f)
        sp_cat(". Cold snap");
    else if (en_skate > 0.2f)
        sp_cat(". A skater");
    sp_cat(". Lake time ");
    en_world_get(&uw);
    if (uw.minutes >= 60u) {
        sp_int(uw.minutes / 60u);
        sp_cat(uw.minutes / 60u == 1u ? " hour " : " hours ");
    }
    sp_int(uw.minutes % 60u);
    sp_cat(uw.minutes % 60u == 1u ? " minute" : " minutes");
    (void)t;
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
    sp_cat("SINGING ICE ");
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
        ann_say(en_playing ? "PLAYING" : "RESTING", 0, 0);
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
}


#ifdef PLAT_HOST
/* every page, knob value, help card, preset and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"THE ICE", "SINGS"}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
                                         {"KEYS OCTAVE", "-2"}, {"KEYS OCTAVE", "-1"}, {"KEYS OCTAVE", "0"},
                                         {"KEYS OCTAVE", "+1"}, {"KEYS OCTAVE", "+2"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}, {"KEYS OCTAVE", "LOWEST"},
                                          {"KEYS OCTAVE", "HIGHEST"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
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
    for (x = 0; x < NSTYLES * 2; x++) {          /* WHERE: every preset, playing, resting, unsaved */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        proj.style = (uint8_t)(x % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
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
    for (x = 0; x <= 100; x++) {
        char o[12];
        en_param_text(P_MAIR, x, o);
        msg_text("AIR", o, t);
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


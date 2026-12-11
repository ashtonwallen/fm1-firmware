/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * RAINFOREST CANOPY: ashtonwallen, 2026 */
/* RAINFOREST CANOPY's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE and GLASS HARP: its
 * knobs, help cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the host
 * simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the weather moves on (its next phase)
 *   PRESETS        the place (each kept as left)     ALGORITHM     the rain's level (the mix's Rain)
 *   HOME ENV GLO   the pages: Canopy, Air, Setup     FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           a drip on the set's note nearest the key
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the place's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_CANOPY, V_AIR, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Canopy", "Air", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_SHOWERS, P_CHORUS, P_LEAVES, P_PULSE},
    {P_ROOM, P_TONE, P_WIDTH, P_PAD},
    {P_DRIFT, P_CALLS, P_TOUCH, K_LEDS},
    {P_MRAIN, P_MFROG, P_MDRIP, P_MFOREST},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Showers", "Chorus", "Leaves", "Pulse"},
    {"Room", "Tone", "Width", "Pad"},
    {"Drift", "Calls", "Touch", "Lights"},
    {"Rain", "Frogs", "Drips", "Forest"},
};

/* the screen's colours: the forest floor's dark, leaf green, a frog's orange */
#define K_BG RGB(8, 14, 12)
#define K_PANEL RGB(24, 40, 34)
#define K_LINE RGB(40, 62, 54)
#define K_DIM RGB(120, 142, 132)
#define K_TEXT RGB(230, 236, 224)
#define K_ACC RGB(156, 214, 120)
#define K_SOFT RGB(244, 172, 96)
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
static void set_style(int i)                    /* the place playing kept as it is; place i as it was left */
{
    project_style(i);
    project_apply();
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
    say_as("RAINFOREST", en_style_name(proj.style), 0);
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
        say("THE WEATHER", "MOVES ON");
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

/* MIDI in (USB and the TRS jack): notes drip too */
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
    for (i = 0; i < NKEYS; i++)                  /* a key: a drip on the nearest note of the set (key 0 is F3) */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: the rain's level, from any page */
        char t[12];
        turn(EN_ALGO, P_MRAIN, e);
        en_param_text(P_MRAIN, proj.par[P_MRAIN], t);
        if (ui.view == V_MIX) {
            ui.touched = 3;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("RAIN", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_style(proj.style + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                       /* held: the place's knobs back to its recipe (not saved) */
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
/* three bands: the header (28 px), the canopy (144), the knobs (68) */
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

/* the header: the place in a tag; on the right the battery, unsaved, the pad's chord in a pill, resting */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_chord_pc << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 |
                                                   (uint32_t)en_chord_q << 20 | (uint32_t)en_phase << 23),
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
        chord_name(t);                           /* the pad's chord */
        w = text_w(&FONT_S, t) + 10;
        x -= w;
        cv_round(x, 6, w, 17, 5, en_playing ? K_SOFT : K_LINE);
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

/* ---- the scene: the canopy in layers (far crowns and trunks, the big leaves, the dark leaves near), the rain's sheets
 * sweeping across, the frogs on the leaves with their throats glowing as they call (each in its note's colour), drops
 * gathering on the leaves' tips and falling as they ring, steam rising after the rain */
static en_world_t uw;                            /* the world, as last read */

/* each time of day's light: the sky at the top and low down; the far crowns; the leaves (light side, shade side) */
typedef struct {
    uint16_t top, low, far, mid_a, mid_b, near_a, near_b, vein, frog;
} pal_t;
static const pal_t PAL[6] = {
    {RGB(150, 196, 176), RGB(226, 232, 190), RGB(70, 116, 84), RGB(70, 150, 70), RGB(44, 112, 52), RGB(22, 70, 36),
     RGB(14, 48, 26), RGB(150, 210, 120), RGB(92, 200, 70)},                            /* morning */
    {RGB(176, 216, 200), RGB(238, 244, 214), RGB(84, 136, 92), RGB(84, 170, 70), RGB(52, 128, 52), RGB(26, 80, 36),
     RGB(16, 54, 26), RGB(170, 226, 120), RGB(100, 210, 70)},                           /* midday */
    {RGB(150, 172, 150), RGB(232, 206, 150), RGB(76, 110, 74), RGB(76, 146, 62), RGB(48, 108, 46), RGB(24, 66, 32),
     RGB(16, 46, 24), RGB(170, 204, 110), RGB(96, 196, 66)},                            /* afternoon */
    {RGB(80, 66, 96), RGB(230, 140, 96), RGB(52, 60, 60), RGB(52, 96, 54), RGB(34, 72, 40), RGB(18, 42, 28),
     RGB(12, 30, 20), RGB(140, 150, 96), RGB(80, 170, 64)},                             /* evening */
    {RGB(8, 16, 30), RGB(22, 40, 54), RGB(14, 30, 32), RGB(24, 56, 44), RGB(16, 40, 32), RGB(8, 22, 18),
     RGB(5, 14, 12), RGB(60, 100, 80), RGB(60, 130, 60)},                               /* night */
    {RGB(28, 34, 62), RGB(110, 104, 130), RGB(30, 44, 52), RGB(36, 72, 56), RGB(24, 52, 42), RGB(12, 30, 24),
     RGB(8, 20, 16), RGB(90, 120, 100), RGB(70, 150, 64)},                              /* before sunrise */
};

static uint16_t pc_col(int pc)                   /* a note's light: by its place in the octave, warm to cool */
{
    static const uint16_t C[12] = {
        RGB(255, 196, 120), RGB(255, 170, 120), RGB(250, 214, 140), RGB(236, 226, 150), RGB(200, 232, 160),
        RGB(160, 232, 190), RGB(130, 224, 220), RGB(140, 200, 250), RGB(170, 180, 255), RGB(200, 170, 250),
        RGB(236, 170, 220), RGB(255, 180, 170)};
    return C[(pc % 12 + 12) % 12];
}

/* the leaves: a stem, a tip, a half width; their layer (1 the middle, 2 near). The first eight's tips drip (leaf i is
 * the engine's leaf i); frogs sit on the middle ones (FROG_LEAF) */
typedef struct {
    int16_t bx, by, tx, ty;
    uint8_t w, layer;
} leaf_t;
#define NLEAVES 12
static const leaf_t LEAVES[NLEAVES] = {
    {-4, 40, 72, 74, 15, 1},  {244, 30, 168, 68, 16, 1}, {58, -6, 108, 46, 13, 1}, {204, -6, 142, 40, 12, 1},
    {-4, 98, 80, 110, 14, 1}, {244, 92, 158, 112, 15, 1}, {-14, -14, 40, 24, 18, 2}, {254, -14, 212, 20, 16, 2},
    {118, 150, 124, 92, 14, 1}, {-16, 150, 54, 120, 24, 2}, {256, 150, 186, 124, 24, 2}, {100, -8, 128, 18, 9, 1},
};
static const uint8_t FROG_LEAF[EN_NFROG] = {0, 1, 2, 3, 5, 8};
static const float FROG_AT[EN_NFROG] = {0.58f, 0.6f, 0.62f, 0.6f, 0.55f, 0.55f};
#define NSPAN 1800
static struct {
    int16_t y0, n, at;                           /* first row, rows, where its rows start in SP */
} lv_rows[NLEAVES];
static uint8_t SP[NSPAN][3];                     /* each row: x0, x1, the midrib (255: none) */
static uint8_t lv_ready;

static float leaf_shape(float t) { return t <= 0.0f || t >= 1.0f ? 0.0f : fm_sinf(FM_PI * fm_powf(t, 0.7f)); }
static void leaves_prepare(void)                 /* each leaf's rows, once */
{
    int i, used = 0;
    for (i = 0; i < NLEAVES; i++) {
        const leaf_t *L = &LEAVES[i];
        float ax = (float)(L->tx - L->bx), ay = (float)(L->ty - L->by), len = fm_sqrtf(ax * ax + ay * ay);
        int32_t y0 = (L->by < L->ty ? L->by : L->ty) - L->w, y1 = (L->by > L->ty ? L->by : L->ty) + L->w, y, x;
        int32_t x0 = (L->bx < L->tx ? L->bx : L->tx) - L->w, x1 = (L->bx > L->tx ? L->bx : L->tx) + L->w;
        ax /= len, ay /= len;
        y0 = y0 < 0 ? 0 : y0;
        y1 = y1 > MAIN_H - 1 ? MAIN_H - 1 : y1;
        x0 = x0 < 0 ? 0 : x0;
        x1 = x1 > 239 ? 239 : x1;
        lv_rows[i].y0 = (int16_t)y0;
        lv_rows[i].at = (int16_t)used;
        lv_rows[i].n = 0;
        for (y = y0; y <= y1 && used < NSPAN; y++) {
            int32_t a = -1, b = -1, m = 255;
            float bd = 1e9f;
            for (x = x0; x <= x1; x++) {
                float px = (float)x + 0.5f - (float)L->bx, py = (float)y + 0.5f - (float)L->by;
                float t = (px * ax + py * ay) / len, d = px * ay - py * ax;
                if (fm_fabsf(d) <= (float)L->w * leaf_shape(t)) {
                    if (a < 0)
                        a = x;
                    b = x;
                    if (fm_fabsf(d) < bd)
                        bd = fm_fabsf(d), m = x;
                }
            }
            SP[used][0] = (uint8_t)(a < 0 ? 255 : a);
            SP[used][1] = (uint8_t)(b < 0 ? 0 : b);
            SP[used][2] = (uint8_t)(a < 0 ? 255 : m);
            used++;
            lv_rows[i].n++;
        }
    }
    lv_ready = 1;
}

static void draw_leaf(int i, int32_t dx, uint16_t ca, uint16_t cb, uint16_t vein)
{
    const leaf_t *L = &LEAVES[i];
    int r;
    for (r = 0; r < lv_rows[i].n; r++) {
        const uint8_t *s = SP[lv_rows[i].at + r];
        int32_t y = lv_rows[i].y0 + r, a, b, m;
        if (s[0] == 255)
            continue;
        a = s[0] + dx, b = s[1] + dx, m = s[2] + dx;
        cv_rect(a, y, m - a + 1, 1, ca);         /* the two halves either side of the midrib */
        cv_rect(m + 1, y, b - m, 1, cb);
        px_blend(a - 1, y, ca, 7u);
        px_blend(b + 1, y, cb, 7u);
    }
    {                                            /* the midrib and a few veins */
        float ax = (float)(L->tx - L->bx), ay = (float)(L->ty - L->by), len = fm_sqrtf(ax * ax + ay * ay), t;
        float nx = -ay / len, ny = ax / len;
        cv_line(L->bx + dx, L->by, L->tx + dx, L->ty, vein);
        for (t = 0.28f; t < 0.8f; t += 0.17f) {
            float cx = (float)L->bx + ax * t, cy = (float)L->by + ay * t, w = (float)L->w * leaf_shape(t + 0.1f) * 0.8f;
            int k;
            for (k = -1; k <= 1; k += 2)
                cv_line((int32_t)cx + dx, (int32_t)cy, (int32_t)(cx + ax * 0.1f + nx * w * (float)k) + dx,
                        (int32_t)(cy + ay * 0.1f + ny * w * (float)k), mix(vein, ca, 9));
        }
    }
}

/* the sky through the gaps, the far crowns and trunks */
static void draw_far(const pal_t *p, float rain)
{
    int32_t y, k;
    uint16_t top = mix(p->top, RGB(120, 132, 130), q16(rain * 0.6f)), low = mix(p->low, RGB(150, 160, 154), q16(rain * 0.6f));
    uint16_t far = mix(p->far, mix(top, low, 8), q16(0.25f + rain * 0.35f));
    uint32_t h = en_hash(0x43524F57u, (uint32_t)proj.style);
    for (y = 0; y < MAIN_H; y++)
        cv_rect(0, y, 240, 1, mix(top, low, y * 16 / MAIN_H));
    for (k = 0; k < 4; k++) {                    /* trunks, far */
        int32_t x, w;
        h = en_hash(h, (uint32_t)k);
        x = 20 + k * 58 + (int32_t)(h % 30u);
        w = 4 + (int32_t)(h >> 8) % 6;
        cv_rect(x, 30, w, MAIN_H - 30, mix(far, RGB(20, 26, 22), 5));
    }
    for (k = 0; k < 11; k++) {                   /* crowns: round clumps along the top */
        int32_t cx, cy, r, yy;
        h = en_hash(h, (uint32_t)k + 40u);
        cx = (int32_t)(k * 24 + (int32_t)(h % 16u)) - 6;
        cy = 4 + (int32_t)((h >> 8) % 34u);
        r = 14 + (int32_t)((h >> 16) % 13u);
        for (yy = -r; yy <= r; yy++) {
            int32_t w = (int32_t)fm_sqrtf((float)(r * r - yy * yy));
            cv_rect(cx - w, cy + yy, 2 * w + 1, 1, mix(far, top, yy < -r / 2 ? 3 : 0));
        }
    }
}

/* the rain: thin streaks falling, in sheets that sweep across with the waves */
static void draw_rain(uint32_t now, float rain, int nearer)
{
    int n = (int)((nearer ? 6.0f : 14.0f) + (nearer ? 110.0f : 260.0f) * rain), k;
    uint32_t h = nearer ? 0x52414E31u : 0x52414E30u;
    float sh = en_sheet;
    uint16_t c = nearer ? RGB(220, 232, 236) : RGB(190, 206, 210);
    if (rain < 0.015f)
        return;
    for (k = 0; k < n; k++) {
        int32_t x0, y0, len, t;
        uint32_t sp;
        float a;
        h = en_hash(h, (uint32_t)k);
        sp = (nearer ? 260u : 170u) + (h >> 20) % 80u;
        x0 = (int32_t)(h % 260u) - 10;
        y0 = (int32_t)(((now * sp / 1000u) + (h >> 8)) % (uint32_t)(MAIN_H + 20)) - 10;
        x0 += y0 / 4;                            /* (slanting a little) */
        a = (0.45f + 0.55f * (0.5f + 0.5f * fm_sinf((float)x0 * 0.035f - sh * 3.0f + (float)(now % 60000u) * 0.0006f)));
        len = nearer ? 12 : 8;
        for (t = 0; t < len; t++)
            px_blend(x0 + t / 4, y0 + t, c, (uint32_t)(a * (nearer ? 10.0f : 8.0f) * (float)(t + 2) / (float)(len + 1)));
    }
}

/* the frogs: a red-eyed tree frog on its leaf; the throat swelling and glowing as it calls */
static void draw_frog(int i, const pal_t *p)
{
    const leaf_t *L = &LEAVES[FROG_LEAF[i]];
    float t = FROG_AT[i], x = (float)L->bx + (float)(L->tx - L->bx) * t, y = (float)L->by + (float)(L->ty - L->by) * t - 4.0f;
    float g = en_frog_glow[i], dir = L->tx > L->bx ? 1.0f : -1.0f;
    uint16_t body = p->frog, c = pc_col(en_frog_pc[i]);
    if (g > 0.04f)
        glow(x + 3.5f * dir, y + 1.5f, 5.0f + 7.0f * g, c, 0.75f * g);
    disc(x - 2.0f * dir, y + 2.4f, 1.3f, RGB(236, 130, 50));   /* the legs, tucked */
    disc(x + 2.0f * dir, y + 2.8f, 1.1f, RGB(236, 130, 50));
    disc(x, y, 3.0f, body);                      /* the body, the head */
    disc(x + 2.8f * dir, y - 1.0f, 2.3f, body);
    disc(x - 0.6f * dir, y - 1.2f, 1.2f, mix(body, RGB(255, 255, 220), 6));
    if (g > 0.04f)                               /* the throat */
        disc(x + 3.6f * dir, y + 1.2f, 1.0f + 2.4f * g, mix(RGB(250, 240, 210), c, 7));
    disc(x + 3.4f * dir, y - 2.8f, 1.15f, RGB(220, 40, 30));   /* the red eyes */
    disc(x + 1.6f * dir, y - 2.9f, 1.0f, RGB(200, 36, 28));
    px_blend((int32_t)(x + 3.4f * dir), (int32_t)(y - 3.0f), RGB(10, 10, 10), 12u);
}

/* the drips: each leaf's last, its age (ms; big when none) */
static uint32_t drip_age[EN_NLEAF + 1];
static uint8_t drip_vel[EN_NLEAF + 1];
static int8_t drip_pc[EN_NLEAF + 1];
static uint32_t key_flash;                       /* pitch classes dripped in the last moment (the keys' lights) */
static void drips_read(uint32_t now)
{
    uint32_t i, w = en_log_w;
    int k;
    for (k = 0; k <= EN_NLEAF; k++)
        drip_age[k] = 1u << 30;
    key_flash = 0;
    for (i = w > EN_NLOG ? w - EN_NLOG : 0u; i != w; i++) {
        en_logn_t l = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        int lf = l.leaf < EN_NLEAF ? l.leaf : EN_NLEAF;
        if (!l.on || (int32_t)(now - l.on) < 0)
            continue;
        if (now - l.on < 260u)
            key_flash |= 1u << (l.pc % 12);
        if (now - l.on < drip_age[lf]) {
            drip_age[lf] = now - l.on;
            drip_vel[lf] = l.vel;
            drip_pc[lf] = l.pc;
        }
    }
}
static void draw_tips(void)
{
    int i;
    float wet = en_wet;
    for (i = 0; i < EN_NLEAF; i++) {
        const leaf_t *L = &LEAVES[i];
        float x = (float)L->tx + 0.5f, y = (float)L->ty + 1.0f, age = (float)drip_age[i] * 0.001f;
        if (age < 0.9f) {                        /* it rang: a ring at the tip, the drop falling */
            float a = (float)drip_vel[i] / 127.0f, r = 1.5f + age * 12.0f;
            uint16_t c = pc_col(drip_pc[i]);
            glow(x, y, r + 3.0f, c, a * (1.0f - age / 0.9f) * 0.9f);
            disc(x, y + age * age * 260.0f + age * 20.0f, 1.3f, mix(RGB(230, 244, 250), c, 6));
        } else if (wet > 0.25f) {                /* a drop gathering */
            disc(x, y + 0.5f, 0.6f + 1.0f * wet, RGB(214, 236, 240));
            px_blend((int32_t)x - 1, (int32_t)y, RGB(255, 255, 255), 9u);
        }
    }
}

/* steam rising off the leaves after the rain, in the warm */
static void draw_steam(uint32_t now)
{
    float s = en_phase == PH_STEAM ? en_wet * (1.0f - en_rain * 3.0f) : 0.0f;
    int k;
    int32_t y, x;
    if (s < 0.15f)
        return;
    for (k = 0; k < 3; k++) {
        int32_t yc = 96 - k * 30 - (int32_t)((now / 90u + (uint32_t)k * 37u) % 30u);
        for (y = yc - 4; y <= yc + 4; y++)
            for (x = (k * 70) % 240; x < 240; x += 2)
                px_blend(x + (y & 1), y, RGB(220, 230, 220), (uint32_t)(s * 2.6f * (1.0f - fm_fabsf((float)(y - yc)) / 5.0f)));
    }
}

static void draw_info(void)                      /* along the bottom: the set, the weather, the place's age */
{
    char t[40], *e;
    int32_t w;
    uint16_t c = RGB(196, 214, 190);
    cv_rect(0, MAIN_H - 12, 240, 12, mix(K_BG, RGB(20, 40, 30), 6));
    e = cat_s(t, EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    e = cat_s(e, " ");
    cat_s(e, en_style_scale(proj.style));
    cv_text(5, MAIN_H - 15, &FONT_XS, t, c);
    e = cat_s(t, en_phase_name(en_phase));
    e = cat_s(e, "  ");
    cat_age(e, uw.minutes);
    w = text_w(&FONT_XS, t);
    cv_text(235 - w, MAIN_H - 15, &FONT_XS, t, c);
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms;
    const pal_t *p = &PAL[en_style_tod(proj.style) % 6];
    float rain = en_rain;
    int i;
    if (!lv_ready)
        leaves_prepare();
    en_world_get(&uw);
    drips_read(now);
    draw_far(p, rain);
    draw_rain(now, rain, 0);
    draw_steam(now);
    for (i = 0; i < NLEAVES; i++)                /* the middle leaves, swaying in the rain */
        if (LEAVES[i].layer == 1) {
            float sw = (0.4f + 1.6f * rain) * fm_sinf((float)(now % 100000u) * 0.0021f + (float)i * 1.7f);
            uint16_t ca = mix(p->mid_a, RGB(110, 130, 120), q16(rain * 0.25f)), cb = mix(p->mid_b, RGB(80, 96, 90), q16(rain * 0.25f));
            draw_leaf(i, (int32_t)(sw + (sw < 0.0f ? -0.5f : 0.5f)), ca, cb, mix(p->vein, ca, 6));
        }
    for (i = 0; i < EN_NFROG; i++)
        if (en_frogs_on >> i & 1u)
            draw_frog(i, p);
    for (i = 0; i < NLEAVES; i++)                /* the near ones */
        if (LEAVES[i].layer == 2)
            draw_leaf(i, 0, p->near_a, p->near_b, mix(p->vein, p->near_a, 10));
    draw_tips();
    draw_rain(now, rain, 1);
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
    case B_HOME: L("THE CANOPY"); L("SHOWERS, CHORUS,"); L(" LEAVES, PULSE"); break;
    case B_ENV: L("THE AIR"); L("ROOM, TONE, WIDTH, PAD"); break;
    case B_GLO: L("THE SETUP"); L("DRIFT, CALLS,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("RAIN, FROGS, DRIPS,"); L(" FOREST"); L("HOME GOES BACK"); break;
    case B_EDIT: L("THE WEATHER MOVES ON"); L("TO ITS NEXT TURN"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PLACE"); L("KEEP HOLDING: THIS PLACE'S"); L(" KNOBS BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE PLACE"); L("ALGORITHM: RAIN"); L("KEYS: A DRIP"); break;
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


/* the lights: the page's button, PLAY; the keys flash with the drips, each on its note */
static void leds(void)
{
    uint32_t b = 0, k = 0, i;
    b |= 1u << VIEW_BTN[ui.view];
    if (en_playing)
        b |= 1u << B_PLAY;
    if (proj.leds && en_playing)
        for (i = 0; i < NKEYS; i++)
            if (key_flash >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k | ui.keys);
}

/* AUTOSAVE (the flash wears, and a write can glitch the sound): the settings once the knobs have rested 10 s, at
 * most every 5 minutes; the world at most hourly. Both at a lull: no drip for a second and a half and no frog
 * calling, or resting. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static int lull(void)
{
    uint32_t now = en_now_ms;
    int i;
    if (!en_playing)
        return 1;
    if (now - en_last_note_ms < 1500u)
        return 0;
    for (i = 0; i < EN_NFROG; i++)
        if (en_frog_glow[i] > 0.05f)
            return 0;
    return 1;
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
 * knob as it turns; a help card as it comes up; the place as it changes; playing and resting; what a button did
 * (say). WHERE is the whole screen in two: the page and the header, then the place. */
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
    sp_cat(". Place ");
    sp_cat(en_style_name(proj.style));
    sp_cat(sp_tp.playing ? ", playing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}

static void sp_record(void)                      /* WHERE's second part: the place, its set, the chord, the weather, its age */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_tod_name(en_style_tod(proj.style)));
    sp_cat(", ");
    sp_cat(en_style_scale(proj.style));
    sp_cat(" on ");
    sp_cat(EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    if (en_playing) {
        sp_cat(". Chord ");
        sp_cat(EN_NOTE_NAME[en_chord_pc % 12]);
        sp_cat(en_chord_q == 1 ? " minor" : en_chord_q == 2 ? " sus" : "");
    }
    sp_cat(". ");
    sp_cat(en_phase_name(en_phase));
    sp_cat(", rain ");
    sp_int((uint32_t)(en_rain * 100.0f + 0.5f));
    sp_cat(" percent. Forest time ");
    en_world_get(&uw);
    if (uw.minutes >= 60u) {
        sp_int(uw.minutes / 60u);
        sp_cat(uw.minutes / 60u == 1u ? " hour " : " hours ");
    }
    sp_int(uw.minutes % 60u);
    sp_cat(uw.minutes % 60u == 1u ? " minute" : " minutes");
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
    sp_cat("RAINFOREST ");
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
/* every page, knob value, help card, place and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"THE WEATHER", "MOVES ON"}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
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
    for (x = 0; x < NSTYLES * 2; x++) {          /* WHERE: every place, playing, resting, unsaved */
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
        en_param_text(P_MRAIN, x, o);
        msg_text("RAIN", o, t);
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


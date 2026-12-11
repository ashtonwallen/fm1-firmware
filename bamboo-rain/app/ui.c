/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * BAMBOO RAIN: ashtonwallen, 2026 */
/* BAMBOO RAIN's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE and GLASS HARP: its knobs, help
 * cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the host simulator
 * includes it too.
 *
 *   PLAY           playing / resting                 EDIT   a melody phrase now
 *   PRESETS        the garden (each kept as left)    ALGORITHM     the rain's level (the mix's Rain)
 *   HOME ENV GLO   the pages: Garden, Space, Setup   FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           the garden's instrument on the nearest note of its set
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the garden's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_GARDEN, V_SPACE, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Garden", "Space", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_SHOWERS, P_SPOUT, P_DRIPS, P_MELODY},
    {P_ROOM, P_TONE, P_WIDTH, P_BREEZE},
    {P_DRIFT, P_EVENTS, P_TOUCH, K_LEDS},
    {P_MRAIN, P_MWATER, P_MBELLS, P_MGARDEN},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Showers", "Spout", "Drips", "Melody"},
    {"Room", "Tone", "Width", "Breeze"},
    {"Drift", "Events", "Touch", "Lights"},
    {"Rain", "Water", "Bells", "Garden"},
};

/* the screen's colours: wet slate, moss, paper lanterns */
#define K_BG RGB(10, 14, 14)
#define K_PANEL RGB(28, 38, 36)
#define K_LINE RGB(46, 60, 56)
#define K_DIM RGB(128, 144, 136)
#define K_TEXT RGB(232, 234, 222)
#define K_ACC RGB(176, 206, 120)
#define K_SOFT RGB(236, 196, 128)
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
static void set_style(int i)                    /* the garden playing kept as it is; garden i as it was left */
{
    project_style(i);
    project_apply();
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
    say_as("BAMBOO RAIN", en_style_name(proj.style), 0);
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
        say("THE MELODY", "PLAYS");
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

/* MIDI in (USB and the TRS jack): notes play the garden's instrument too */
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
    for (i = 0; i < NKEYS; i++)                  /* a key: the instrument on the nearest note (key 0 is F3) */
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
        ui.reset_done = 1;                       /* held: the garden's knobs back to its recipe (not saved) */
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

/* the header: the garden in a tag; on the right the battery, unsaved, the chord in a pill, resting */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_chord_pc << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 |
                                                   (uint32_t)en_chord_q << 20 | (uint32_t)(en_section != SEC_GAP) << 23),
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
        chord_name(t);                           /* the chord the garden is on */
        w = text_w(&FONT_S, t) + 10;
        x -= w;
        cv_round(x, 6, w, 17, 5, en_playing && en_section != SEC_GAP ? K_SOFT : K_LINE);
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


/* ---- the scene: the garden in the rain. A sky with the garden's light, far hills and a temple roof (rings of sound
 * when its bell tolls), bamboo swaying in the wind, the teahouse eave dripping into a stone basin, a stone lantern,
 * the spout filling from its pipe, tipping and knocking, the pond with rain rings (and the melody's notes rippling it
 * in their colours), a warbler on a stalk, a frog on a stone, rain streaks over it all */
#define GROUND_Y 98
#define POND_Y0 103
#define POND_Y1 127
#define POND_CX 112
#define POND_RX 82
#define INFO_Y 129
static en_world_t uw;                            /* the world, as last read */

/* each garden's light: the sky at the top and the horizon, the far hills; how dark it is (0..16) */
static const uint16_t SKY[EN_NSTYLES][3] = {
    {RGB(92, 104, 104), RGB(170, 178, 166), RGB(70, 86, 78)},      /* Hollow Culm: a grey-green afternoon */
    {RGB(120, 140, 156), RGB(214, 214, 196), RGB(96, 116, 104)},   /* Engawa: a pale morning */
    {RGB(60, 56, 90), RGB(160, 120, 124), RGB(46, 48, 62)},        /* Moss Lantern: a violet evening */
    {RGB(84, 92, 100), RGB(150, 156, 158), RGB(60, 70, 70)},       /* Oiled Paper: a dark midday */
    {RGB(80, 96, 90), RGB(150, 166, 150), RGB(54, 74, 62)},        /* Sixth Month: the rainy season */
    {RGB(130, 146, 156), RGB(214, 220, 214), RGB(100, 120, 110)},  /* Koi Shadow: bright cloud */
    {RGB(14, 18, 36), RGB(40, 48, 74), RGB(10, 14, 24)},           /* Cedar Bath: night */
    {RGB(120, 150, 180), RGB(236, 222, 196), RGB(92, 120, 104)},   /* Swept Moss: early, clearing */
    {RGB(56, 60, 66), RGB(110, 114, 118), RGB(38, 42, 44)},        /* Sumi Wash: slate */
    {RGB(70, 60, 80), RGB(190, 140, 110), RGB(50, 44, 50)},        /* Teahouse Eaves: a warm evening */
    {RGB(96, 110, 150), RGB(176, 176, 206), RGB(70, 84, 100)},     /* Ajisai Blue: a blue morning */
    {RGB(110, 120, 130), RGB(226, 200, 160), RGB(84, 96, 84)},     /* Stepping Stones: late, clearing */
};
static const uint8_t DARK[EN_NSTYLES] = {1, 0, 6, 2, 2, 0, 11, 0, 4, 6, 2, 2};

static uint16_t pc_col(int pc)                   /* a note's light: by its place in the octave, warm to cool */
{
    static const uint16_t C[12] = {
        RGB(255, 196, 120), RGB(255, 170, 120), RGB(250, 214, 140), RGB(236, 226, 150), RGB(200, 232, 160),
        RGB(160, 232, 190), RGB(130, 224, 220), RGB(140, 200, 250), RGB(170, 180, 255), RGB(200, 170, 250),
        RGB(236, 170, 220), RGB(255, 180, 170)};
    return C[(pc % 12 + 12) % 12];
}
static int st_now(void) { return proj.style % EN_NSTYLES; }
static uint16_t shade(uint16_t c)                /* the garden's darkness over a colour, and the rain's grey */
{
    c = mix(c, RGB(110, 118, 122), q16(en_rain * 0.25f));
    return mix(c, RGB(6, 8, 14), DARK[st_now()]);
}

/* the newest log entry of a kind (its age in ms, or big) */
static uint32_t log_age(int kind, int spot, uint8_t *vel, int8_t *pc)
{
    uint32_t i, w = en_log_w, now = en_now_ms, best = 1u << 30;
    for (i = w > EN_NLOG ? w - EN_NLOG : 0u; i != w; i++) {
        en_logn_t l = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        if (!l.on || l.kind != kind || (spot >= 0 && l.spot != spot) || (int32_t)(now - l.on) < 0)
            continue;
        if (now - l.on < best) {
            best = now - l.on;
            if (vel)
                *vel = l.vel;
            if (pc)
                *pc = l.pc;
        }
    }
    return best;
}

/* a ring on water: an ellipse, flat */
static void ring(float cx, float cy, float r, uint16_t c, float a, float flat, int32_t ymin, int32_t ymax)
{
    int k, n = 8 + (int)(r * 3.0f);
    if (a <= 0.02f)
        return;
    for (k = 0; k < n; k++) {
        float an = (float)k * (FM_TWO_PI / (float)n);
        int32_t x = (int32_t)(cx + fm_cosf(an) * r), y = (int32_t)(cy + fm_sinf(an) * r * flat + 0.5f);
        if (y >= ymin && y <= ymax)
            px_blend(x, y, c, (uint32_t)(a * 16.0f));
    }
}
static float pond_hw(int32_t y)                  /* the pond's half width at row y (0 outside) */
{
    float t = ((float)y - (float)(POND_Y0 + POND_Y1) * 0.5f) / ((float)(POND_Y1 - POND_Y0) * 0.5f);
    return t <= -1.0f || t >= 1.0f ? 0.0f : (float)POND_RX * fm_sqrtf(1.0f - t * t);
}

static void draw_sky(uint32_t now)
{
    int st = st_now(), k;
    uint16_t top = shade(SKY[st][0]), hor = shade(SKY[st][1]), hill = shade(SKY[st][2]);
    int32_t y, x;
    top = mix(top, RGB(80, 86, 92), q16(en_shower * 0.4f));
    for (y = 0; y < GROUND_Y; y++)
        cv_rect(0, y, 240, 1, mix(top, hor, y * 16 / 70));
    for (x = 0; x < 240; x++) {                  /* the far hills, two ridges */
        float h1 = 58.0f + 6.0f * fm_sinf((float)x * 0.021f + 1.3f) + 3.0f * fm_sinf((float)x * 0.057f);
        float h2 = 70.0f + 4.0f * fm_sinf((float)x * 0.033f + 0.4f) + 2.0f * fm_sinf((float)x * 0.11f + 2.0f);
        cv_rect(x, (int32_t)h1, 1, GROUND_Y - (int32_t)h1, mix(hill, hor, 7));
        cv_rect(x, (int32_t)h2, 1, GROUND_Y - (int32_t)h2, mix(hill, hor, 2));
    }
    {                                            /* the temple roof on the far ridge */
        uint16_t c = mix(hill, RGB(20, 20, 24), 6);
        int32_t cx = 146, by = 58;
        int32_t r;
        for (r = 0; r < 9; r++) {                /* a hall: one wide hipped roof, its eaves curling up */
            int32_t w = 6 + r * 2 + (r > 6 ? 2 : 0);
            cv_rect(cx - w, by - 20 + r, 2 * w, 1, c);
        }
        px_blend(cx - 25, by - 13, c, 12u);
        px_blend(cx + 24, by - 13, c, 12u);
        px_blend(cx - 26, by - 14, c, 8u);
        px_blend(cx + 25, by - 14, c, 8u);
        cv_rect(cx - 8, by - 22, 16, 2, c);      /* the ridge */
        cv_rect(cx - 9, by - 23, 2, 2, c);
        cv_rect(cx + 7, by - 23, 2, 2, c);
        cv_rect(cx - 16, by - 11, 32, 7, mix(c, hill, 5));   /* the hall under it */
        for (k = 0; k < 5; k++)
            cv_rect(cx - 14 + k * 7, by - 11, 1, 7, c);
        if (en_bell > 0.03f) {                   /* its bell: rings of sound going out */
            for (k = 0; k < 3; k++) {
                float r = 8.0f + (float)((now / 30u + (uint32_t)k * 33u) % 100u) * 0.45f;
                float a = en_bell * 0.5f * (1.0f - r / 54.0f);
                ring((float)cx, (float)by - 14.0f, r, RGB(250, 236, 200), a, 0.5f, 0, GROUND_Y - 30);
            }
        }
    }
}

/* a bamboo stalk: x at the ground, its width, its sway, its colour */
static void stalk(int32_t x0, int32_t w, float sway, uint16_t c, int leaves, uint32_t seed)
{
    int32_t y, k;
    uint16_t hi = mix(c, RGB(230, 236, 180), 5), lo = mix(c, RGB(10, 16, 8), 6);
    for (y = -2; y < GROUND_Y + 2; y++) {
        float f = 1.0f - (float)y / (float)GROUND_Y;
        int32_t x = x0 + (int32_t)(sway * f * f * 6.0f);
        cv_rect(x, y, w, 1, c);
        px_blend(x, y, hi, 9u);
        px_blend(x + w - 1, y, lo, 10u);
    }
    for (k = 0; k < 6; k++) {                    /* the nodes */
        int32_t ny = 8 + k * 17 + (int32_t)(seed >> (k * 3) & 3u), x;
        float f = 1.0f - (float)ny / (float)GROUND_Y;
        if (ny >= GROUND_Y)
            break;
        x = x0 + (int32_t)(sway * f * f * 6.0f);
        cv_rect(x - 1, ny, w + 2, 1, lo);
        cv_rect(x, ny + 1, w, 1, hi);
    }
    for (k = 0; k < leaves; k++) {               /* leaves: thin blades off the nodes, drooping with the wet */
        uint32_t h = en_hash(seed, (uint32_t)k);
        int32_t ny = 6 + (int32_t)(h % 50u), dir = (h >> 8) & 1u ? 1 : -1, len = 7 + (int32_t)(h >> 12 & 7u);
        float f = 1.0f - (float)ny / (float)GROUND_Y, bx = (float)x0 + sway * f * f * 6.0f + (dir > 0 ? (float)w : 0.0f);
        float droop = 0.35f + 0.3f * en_wet, s = sway * 0.4f;
        rod(bx, (float)ny, bx + (float)(dir * len) + s * 3.0f, (float)ny + (float)len * droop, 0.7f,
            mix(c, RGB(170, 200, 110), 4 + (int)(h >> 16 & 3u)));
    }
}

static void draw_bamboo(uint32_t now, int front)
{
    static const int16_t BX[2][5] = {{30, 48, 196, 230, -1}, {4, 15, 222, -1, -1}};
    static const int8_t BW[2][5] = {{3, 3, 3, 3, 0}, {6, 5, 6, 0, 0}};
    int k, st = st_now();
    float g = en_gust, t = (float)(now % 600000u) * 0.001f;
    uint16_t c = front ? shade(RGB(92, 128, 60)) : mix(shade(RGB(84, 116, 72)), shade(SKY[st][1]), 7);
    for (k = 0; k < 5 && BX[front][k] >= 0; k++) {
        float sway = g * (1.3f + 0.9f * fm_sinf(t * (0.9f + 0.17f * (float)k) + (float)k)) * (front ? 1.0f : 0.7f);
        stalk(BX[front][k], BW[front][k], sway, c, front ? 9 : 5, 0x42414D00u + (uint32_t)(k + front * 7));
    }
    if (front && en_bird > 0.04f) {              /* the warbler on a stalk, its throat moving as it sings */
        float sway = g * (1.3f + 0.9f * fm_sinf(t * 0.9f)), f = 1.0f - 40.0f / (float)GROUND_Y, bx = 10.0f + sway * f * f * 6.0f + 4.0f;
        uint16_t bc = shade(RGB(126, 130, 72));
        disc(bx + 3.0f, 38.0f, 2.6f, bc);
        disc(bx + 5.5f, 35.8f, 1.8f, bc);
        rod(bx + 1.0f, 39.0f, bx - 3.0f, 41.5f, 0.8f, bc);
        px_blend((int32_t)(bx + 6.5f), 35, RGB(20, 20, 20), 12u);
        rod(bx + 7.0f, 36.2f, bx + 8.6f + en_bird * 1.2f, 36.0f - en_bird * 0.8f, 0.5f, RGB(200, 180, 110));
        rod(bx + 7.0f, 36.6f, bx + 8.6f + en_bird * 1.2f, 37.0f + en_bird * 1.0f, 0.5f, RGB(200, 180, 110));
    }
}

static void draw_ground(void)
{
    int32_t y;
    uint16_t moss = shade(RGB(58, 84, 44)), dark = shade(RGB(30, 44, 26));
    for (y = GROUND_Y; y < MAIN_H; y++)
        cv_rect(0, y, 240, 1, mix(moss, dark, (y - GROUND_Y) * 16 / (MAIN_H - GROUND_Y)));
    {                                            /* the moss's texture */
        uint32_t h = 0x4D4F5353u;
        int k;
        for (k = 0; k < 60; k++) {
            h = en_hash(h, (uint32_t)k);
            px_blend((int32_t)(h % 240u), GROUND_Y + (int32_t)((h >> 8) % (uint32_t)(MAIN_H - GROUND_Y)),
                     mix(moss, RGB(150, 180, 90), 6), 7u);
        }
    }
}

static void draw_pond(uint32_t now)
{
    int st = st_now(), k;
    int32_t y;
    uint16_t deep = shade(mix(SKY[st][0], RGB(16, 30, 34), 9)), near = shade(mix(SKY[st][1], RGB(20, 40, 44), 8));
    float r = en_rain;
    for (y = POND_Y0; y <= POND_Y1; y++) {       /* the water, the sky in it */
        float hw = pond_hw(y);
        if (hw < 1.0f)
            continue;
        cv_rect(POND_CX - (int32_t)hw, y, (int32_t)(hw * 2.0f) + 1, 1, mix(near, deep, (y - POND_Y0) * 16 / (POND_Y1 - POND_Y0)));
    }
    for (y = POND_Y0; y <= POND_Y1; y++) {       /* its edge of stones */
        float hw = pond_hw(y);
        if (hw < 1.0f)
            continue;
        px_blend(POND_CX - (int32_t)hw, y, shade(RGB(120, 120, 112)), 12u);
        px_blend(POND_CX + (int32_t)hw, y, shade(RGB(100, 100, 96)), 12u);
    }
    cv_rect(POND_CX - 40, POND_Y0, 80, 1, shade(RGB(130, 130, 120)));
    /* rain rings: each slot a drop, landing somewhere new each time round */
    {
        int n = 3 + (int)(34.0f * fm_minf(r + 0.2f * en_shower, 1.0f));
        uint16_t rc = mix(near, RGB(230, 240, 240), 9);
        for (k = 0; k < n; k++) {
            uint32_t per = 700u + (uint32_t)k * 37u % 400u, off = en_hash(0x52494E47u, (uint32_t)k) % per;
            uint32_t cyc = (now + off) / per, age = (now + off) % per;
            uint32_t h = en_hash((uint32_t)k * 131u, cyc);
            int32_t ry = POND_Y0 + 3 + (int32_t)(h % (uint32_t)(POND_Y1 - POND_Y0 - 6));
            float hw = pond_hw(ry) - 6.0f, rx;
            if (hw < 4.0f)
                continue;
            rx = (float)POND_CX - hw + (float)((h >> 10) % (uint32_t)(hw * 2.0f));
            ring(rx, (float)ry, 1.0f + (float)age * 0.009f, rc, 0.7f * (1.0f - (float)age / (float)per), 0.35f,
                 POND_Y0 + 1, POND_Y1 - 1);
        }
    }
    /* the melody's notes and the keys: a ripple each, in its colour, where its note lies */
    {
        uint32_t i, w = en_log_w;
        for (i = w > EN_NLOG ? w - EN_NLOG : 0u; i != w; i++) {
            en_logn_t l = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
            uint32_t age;
            float cx, cy;
            if (!l.on || (l.kind != L_MEL && l.kind != L_KEY && l.kind != L_PLOP) || (int32_t)(now - l.on) < 0)
                continue;
            age = now - l.on;
            if (age > 2600u)
                continue;
            if (l.kind == L_PLOP) {              /* a carp turning: a wide ring, slow */
                ring(150.0f, 118.0f, 2.0f + (float)age * 0.012f, RGB(220, 230, 230), 0.8f * (1.0f - (float)age / 2600.0f),
                     0.33f, POND_Y0 + 1, POND_Y1 - 1);
                continue;
            }
            cx = 54.0f + (float)(l.pc % 12) * 10.5f;
            cy = 110.0f + (float)(l.pc % 3) * 6.0f;
            ring(cx, cy, 1.5f + (float)age * 0.008f, pc_col(l.pc), (float)l.vel / 127.0f * (1.0f - (float)age / 2600.0f),
                 0.35f, POND_Y0 + 1, POND_Y1 - 1);
            if (age < 500u)
                glow(cx, cy, 5.0f, pc_col(l.pc), 0.5f * (1.0f - (float)age / 500.0f));
        }
    }
    if (en_frog > 0.03f) {                       /* a frog on a stone at the pond's edge, its throat swelling */
        uint16_t sc = shade(RGB(118, 116, 108)), fc = shade(RGB(110, 150, 60));
        disc(176.0f, 109.0f, 4.0f, sc);
        cv_rect(172, 109, 9, 3, sc);
        disc(176.0f, 105.5f, 2.6f, fc);
        disc(174.6f, 103.6f, 1.0f, fc);
        disc(177.4f, 103.6f, 1.0f, fc);
        disc(176.0f, 107.0f, 0.6f + 1.8f * fm_minf(en_frog * 2.5f, 1.0f), mix(fc, RGB(230, 230, 190), 8));
    }
}

/* the teahouse eave at the top right, its drips into the stone basin below */
#define EAVE_X0 150
#define BASIN_X 192
#define BASIN_Y 96
static int32_t drip_x(int k) { return BASIN_X - 9 + k * 6; }
static void draw_eave_basin(uint32_t now)
{
    int k;
    int32_t x;
    uint16_t wood = shade(RGB(52, 36, 28)), tile = shade(RGB(40, 44, 50)), stone = shade(RGB(124, 124, 116));
    for (x = EAVE_X0; x < 240; x++) {            /* the eave: tiles, their rounded ends, the beam */
        cv_rect(x, 0, 1, 7, tile);
        if ((x - EAVE_X0) % 7 == 0)
            disc((float)x + 3.0f, 7.0f, 2.6f, mix(tile, RGB(140, 150, 160), 3));
    }
    cv_rect(EAVE_X0, 10, 240 - EAVE_X0, 3, wood);
    cv_rect(EAVE_X0, 13, 240 - EAVE_X0, 1, mix(wood, RGB(0, 0, 0), 8));
    /* the basin: a round stone, water in its dish */
    disc((float)BASIN_X, (float)BASIN_Y + 4.0f, 11.0f, stone);
    cv_rect(BASIN_X - 11, BASIN_Y + 4, 23, 8, stone);
    cv_rect(BASIN_X - 8, BASIN_Y - 2, 17, 2, mix(stone, RGB(230, 230, 220), 4));
    cv_rect(BASIN_X - 7, BASIN_Y, 15, 2, shade(RGB(40, 64, 70)));
    for (k = 0; k < EN_NDRIP; k++) {
        float dx = (float)drip_x(k) + 0.5f;
        uint8_t vel = 0;
        int8_t pc = 0;
        uint32_t age = log_age(L_DRIP, k, &vel, &pc);
        int32_t tl;
        if (age < 1600u) {                       /* its ring in the dish, and its note's light */
            ring(dx, (float)BASIN_Y + 0.8f, 1.0f + (float)age * 0.004f, pc_col(pc), 0.9f * (1.0f - (float)age / 1600.0f),
                 0.3f, BASIN_Y, BASIN_Y + 1);
            if (age < 700u)
                glow(dx, (float)BASIN_Y, 7.0f, pc_col(pc), 0.45f * (float)vel / 127.0f * (1.0f - (float)age / 700.0f));
        }
        if (!en_drip_next[k] || !en_playing)
            continue;
        tl = (int32_t)(en_drip_next[k] - now);
        if (tl > 0 && tl < (int32_t)EN_FALL_MS) {   /* falling */
            float p = 1.0f - (float)tl / (float)EN_FALL_MS, yy = 14.0f + ((float)BASIN_Y - 14.0f) * p * p;
            disc(dx, yy - 3.0f, 0.5f, RGB(150, 180, 190));
            disc(dx, yy, 1.2f, RGB(220, 240, 250));
        } else if (tl >= (int32_t)EN_FALL_MS && tl < (int32_t)EN_FALL_MS + 1500) {   /* gathering on the beam */
            float gg = 1.0f - (float)(tl - (int32_t)EN_FALL_MS) / 1500.0f;
            disc(dx, 14.0f + gg * 1.2f, 0.5f + 0.9f * gg, RGB(200, 226, 236));
        }
    }
}

static void draw_lantern(uint32_t now)
{
    int lit = en_style_lamp(st_now());
    uint16_t s = shade(RGB(136, 134, 124)), d = shade(RGB(96, 94, 88));
    int32_t cx = 222;
    float fl = 0.8f + 0.1f * fm_sinf((float)(now % 100000u) * 0.013f) + 0.06f * fm_sinf((float)(now % 100000u) * 0.031f);
    if (lit)
        glow((float)cx, 70.0f, 30.0f, RGB(255, 196, 110), 0.35f * fl);
    cv_rect(cx - 3, 80, 7, 20, s);               /* the post */
    cv_rect(cx - 8, 77, 17, 3, d);               /* the platform */
    cv_rect(cx - 6, 66, 13, 11, s);              /* the fire box */
    cv_rect(cx - 3, 69, 7, 5, lit ? mix(RGB(255, 210, 130), RGB(255, 240, 200), q16(fl - 0.7f)) : RGB(30, 30, 30));
    cv_rect(cx - 11, 63, 23, 3, d);              /* the roof, curling up */
    cv_rect(cx - 8, 61, 17, 2, d);
    cv_rect(cx - 4, 58, 9, 3, d);
    disc((float)cx + 0.5f, 56.5f, 2.0f, d);
    px_blend(cx - 12, 62, d, 12u);
    px_blend(cx + 12, 62, d, 12u);
    cv_rect(cx - 7, 100, 15, 3, d);
}

/* the shishi-odoshi: the pipe from the grove, the tube on its pivot, its stone */
#define PIV_X 84
#define PIV_Y 86
static void draw_spout(uint32_t now)
{
    float tip = en_tip, fill = en_fill, a, ca, sa, mx, my, bx, by;
    uint16_t bam = shade(RGB(168, 160, 92)), bdk = shade(RGB(110, 104, 56)), stone = shade(RGB(112, 112, 104));
    uint16_t water = RGB(190, 220, 230), post = shade(RGB(70, 54, 40));
    uint32_t kage = log_age(L_KNOCK, -1, 0, 0);
    /* the angle: mouth up (resting), lower as it fills, down when it tips */
    a = -0.42f + 0.12f * fill * (1.0f - tip) + 1.05f * tip;
    ca = fm_cosf(a), sa = fm_sinf(a);
    mx = (float)PIV_X - 26.0f * ca, my = (float)PIV_Y + 26.0f * sa;   /* the mouth (left) */
    bx = (float)PIV_X + 22.0f * ca, by = (float)PIV_Y - 22.0f * sa;   /* the back (right), onto the stone */
    /* the stone it knocks, and a mark of the knock */
    disc(bx + 3.0f, (float)PIV_Y + 13.0f, 6.0f, stone);
    cv_rect((int32_t)bx - 3, PIV_Y + 13, 13, 6, stone);
    if (kage < 350u) {
        float k = 1.0f - (float)kage / 350.0f;
        int j;
        for (j = 0; j < 3; j++) {
            float an = -0.6f + 0.6f * (float)j;
            rod(bx + 6.0f * fm_cosf(an), by - 4.0f + 6.0f * fm_sinf(an), bx + (9.0f + 4.0f * (1.0f - k)) * fm_cosf(an),
                by - 4.0f + (9.0f + 4.0f * (1.0f - k)) * fm_sinf(an), 0.5f, mix(K_BG, RGB(250, 240, 210), q16(k)));
        }
    }
    /* the posts and the pivot */
    rod((float)PIV_X - 3.0f, (float)GROUND_Y + 4.0f, (float)PIV_X - 1.0f, (float)PIV_Y, 1.1f, post);
    rod((float)PIV_X + 3.0f, (float)GROUND_Y + 4.0f, (float)PIV_X + 1.0f, (float)PIV_Y, 1.1f, post);
    /* the pipe from the grove, and its stream into the mouth (or, tipped, over it) */
    rod(10.0f, 58.0f, 57.0f, 63.0f, 2.0f, bam);
    rod(10.0f, 59.5f, 57.0f, 64.5f, 0.6f, bdk);
    disc(57.5f, 63.0f, 2.1f, mix(bam, RGB(40, 30, 20), 8));
    if (en_playing && uw.magic) {
        int32_t y;
        for (y = 66; y < (int32_t)my - 1; y++) {
            float wob = fm_sinf((float)y * 0.7f + (float)(now % 10000u) * 0.02f) * 0.4f;
            px_blend((int32_t)(58.0f + (float)(y - 66) * 0.12f + wob), y, water, 9u);
        }
    }
    /* the tube */
    rod(mx, my, bx, by, 3.0f, bam);
    rod(mx, my + 1.6f, bx, by + 1.6f, 1.2f, bdk);
    rod(mx + 0.5f, my - 1.4f, bx, by - 1.4f, 0.6f, mix(bam, RGB(250, 250, 200), 6));
    {                                            /* its node and the cut mouth showing the water in it */
        float nx = (float)PIV_X + 6.0f * ca, ny = (float)PIV_Y - 6.0f * sa;
        rod(nx - 3.0f * sa, ny - 3.0f * ca, nx + 3.0f * sa, ny + 3.0f * ca, 0.6f, bdk);
        disc(mx, my, 2.6f, mix(bdk, RGB(30, 30, 24), 6));
        if (fill > 0.05f)
            disc(mx, my, 1.8f * fill, water);
    }
    if (tip > 0.3f) {                            /* pouring into the pond */
        int32_t y;
        for (y = (int32_t)my + 2; y < POND_Y0 + 4; y++)
            px_blend((int32_t)mx - 1 + (y & 1), y, water, (uint32_t)(tip * 12.0f));
        ring(mx, (float)POND_Y0 + 4.0f, 2.0f + 3.0f * tip, water, tip * 0.8f, 0.35f, POND_Y0, POND_Y1);
    }
}

/* rain streaks over everything, slanting with the wind */
static void draw_rain(uint32_t now)
{
    int k, n = (int)(6.0f + 110.0f * fm_minf(en_rain + 0.25f * en_shower, 1.0f));
    float slant = 0.15f + 0.45f * en_gust;
    uint16_t c = mix(shade(SKY[st_now()][1]), RGB(230, 236, 240), 8);
    for (k = 0; k < n; k++) {
        uint32_t h = en_hash(0x53545245u, (uint32_t)k), sp = 260u + (h >> 20) % 120u;
        int32_t y = (int32_t)(((now * sp / 1000u) + (h >> 4)) % (uint32_t)(MAIN_H + 12)) - 10;
        float x = (float)(h % 260u) - 10.0f + (float)y * slant;
        int t;
        for (t = 0; t < 6; t++)
            px_blend((int32_t)(x - (float)t * slant), y - t, c, (uint32_t)(5 - t * 4 / 6));
    }
}

static void draw_info(void)                      /* along the bottom: the scale, the weather, the garden's age */
{
    char t[40], *e;
    int32_t w;
    uint16_t c = RGB(196, 206, 184);
    e = cat_s(t, EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    e = cat_s(e, " ");
    cat_s(e, en_style_scale(proj.style));
    cv_text(4, INFO_Y, &FONT_XS, t, c);
    e = cat_s(t, en_shower > 0.3f ? "shower  " : en_lull > 0.3f ? "lull  " : "rain ");
    if (en_shower <= 0.3f && en_lull <= 0.3f) {
        e = cat_u(e, (uint32_t)(en_rain * 100.0f + 0.5f));
        e = cat_s(e, "%  ");
    }
    cat_age(e, uw.minutes);
    w = text_w(&FONT_XS, t);
    cv_text(236 - w, INFO_Y, &FONT_XS, t, c);
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms;
    en_world_get(&uw);
    draw_sky(now);
    draw_bamboo(now, 0);
    draw_ground();
    draw_pond(now);
    draw_lantern(now);
    draw_eave_basin(now);
    draw_spout(now);
    draw_bamboo(now, 1);
    draw_rain(now);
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
    case B_HOME: L("THE GARDEN"); L("SHOWERS, SPOUT, DRIPS,"); L(" MELODY"); break;
    case B_ENV: L("THE SPACE"); L("ROOM, TONE, WIDTH, BREEZE"); break;
    case B_GLO: L("THE SETUP"); L("DRIFT, EVENTS,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("RAIN, WATER, BELLS,"); L(" GARDEN"); L("HOME GOES BACK"); break;
    case B_EDIT: L("A MELODY PHRASE NOW"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY GARDEN"); L("KEEP HOLDING: THIS GARDEN'S"); L(" KNOBS BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE GARDEN"); L("ALGORITHM: RAIN"); L("KEYS: PLAY ITS MELODY"); break;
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
    uint32_t b = 0, k = 0, i, pcs = en_chord_pcs;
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
 * most every 5 minutes; the world at most hourly. Both at a lull: no phrase, nothing begun for two seconds, no
 * knock or drip about to land, the bell quiet; or resting. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static int lull(void)
{
    uint32_t now = en_now_ms;
    int i;
    if (!en_playing)
        return 1;
    if (en_section != SEC_GAP || now - en_last_note_ms < 2000u || en_bell > 0.1f)
        return 0;
    if (en_knock_next && (int32_t)(en_knock_next - now) < 1500)
        return 0;
    for (i = 0; i < EN_NDRIP; i++)
        if (en_drip_next[i] && (int32_t)(en_drip_next[i] - now) < 400)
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
 * knob as it turns; a help card as it comes up; the garden as it changes; playing and resting; what a button did
 * (say). WHERE is the whole screen in two: the page and the header, then the garden. */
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
    sp_cat(". Garden ");
    sp_cat(en_style_name(proj.style));
    sp_cat(sp_tp.playing ? ", playing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}

static void sp_record(void)                      /* WHERE's second part: the garden, its set, the chord, the weather, its age */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_scale(proj.style));
    sp_cat(" on ");
    sp_cat(EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    sp_cat(", ");
    sp_cat(en_style_when(proj.style));
    if (en_playing) {
        sp_cat(". Chord ");
        sp_cat(EN_NOTE_NAME[en_chord_pc % 12]);
        sp_cat(en_chord_q == 1 ? " minor" : en_chord_q == 2 ? " open" : "");
    }
    if (en_shower > 0.3f)
        sp_cat(". A shower");
    else if (en_lull > 0.3f)
        sp_cat(". A lull in the rain");
    else {
        sp_cat(". Rain ");
        sp_int((uint32_t)(en_rain * 100.0f + 0.5f));
        sp_cat(" percent");
    }
    sp_cat(". Garden time ");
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
    sp_cat("BAMBOO RAIN ");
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
/* every page, knob value, help card, garden and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"THE MELODY", "PLAYS"}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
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
    for (x = 0; x < NSTYLES * 2; x++) {          /* WHERE: every garden, playing, resting, unsaved */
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

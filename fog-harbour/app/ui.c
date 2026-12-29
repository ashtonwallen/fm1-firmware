/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * FOG HARBOUR: ashtonwallen, 2026 */
/* FOG HARBOUR's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE and GLASS HARP: its knobs,
 * help cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the host simulator
 * includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the fog rolls in, or lifts
 *   PRESETS        the preset (each kept as left)    ALGORITHM     the water's level (the mix's Water)
 *   HOME ENV GLO   the pages: Harbour, Sound, Setup     FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           ring the bell nearest the note
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_HARBOUR, V_SOUND, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Harbour", "Sound", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_FOG, P_SWELL, P_PACE, P_WEATHER},
    {P_HORN, P_BELL, P_RING, P_ROOM},
    {P_WIDTH, P_PASSING, P_TOUCH, K_LEDS},
    {P_MBELLS, P_MHORNS, P_MFOG, P_MWATER},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Fog", "Swell", "Pace", "Weather"},
    {"Horn", "Bell", "Ring", "Room"},
    {"Width", "Passing", "Touch", "Lights"},
    {"Bells", "Horns", "Fog", "Water"},
};

/* the screen's colours: wet slate, lamplight, bell buoy green */
#define K_BG RGB(10, 15, 19)
#define K_PANEL RGB(24, 38, 48)
#define K_LINE RGB(40, 60, 72)
#define K_DIM RGB(120, 140, 150)
#define K_TEXT RGB(234, 232, 222)
#define K_ACC RGB(244, 200, 128)
#define K_SOFT RGB(150, 200, 190)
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
    uint8_t arrived;                   /* the first sound has been asked for */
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
    say_as("FOG HARBOUR", en_style_name(proj.style), 0);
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
    static en_world_t uw0;
    int v;
    for (v = 0; v < NVIEWS; v++)
        if (VIEW_BTN[v] == b) {
            set_view(v);
            return;
        }
    switch (b) {
    case B_EDIT:
        en_world_get(&uw0);
        en_fog_turn();
        say("THE FOG", uw0.fog_to < 500 ? "ROLLS IN" : "LIFTS");
        sp_tp.playing = 1;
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

/* MIDI in (USB and the TRS jack): notes ring bells too */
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
    for (i = 0; i < NKEYS; i++)                  /* a key: a bell (key 0 is F3) */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: the water's level, from any page */
        char t[12];
        turn(EN_ALGO, P_MWATER, e);
        en_param_text(P_MWATER, proj.par[P_MWATER], t);
        if (ui.view == V_MIX) {
            ui.touched = 3;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("WATER", t);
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
/* three bands: the header (28 px), the harbour (144), the knobs (68) */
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

/* the header: the preset in a tag; on the right the battery, unsaved, the chord in a pill, resting */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_chord_pc << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 |
                                                   (uint32_t)en_chord_q << 20 | (uint32_t)(en_voices != 0) << 23),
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
        chord_name(t);                           /* the chord the horns are on */
        w = text_w(&FONT_S, t) + 10;
        x -= w;
        cv_round(x, 6, w, 17, 5, en_playing && en_voices ? K_SOFT : K_LINE);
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

/* a translucent band, one row */
static void band(int32_t x0, int32_t x1, int32_t y, uint16_t c, uint32_t a)
{
    int32_t x;
    if (x0 < 0)
        x0 = 0;
    if (x1 > 240)
        x1 = 240;
    for (x = x0; x < x1; x++)
        px_blend(x, y, c, a);
}
static float fract1(float x) { return x - fm_floorf(x); }

/* ---- the scene, far to near: the sky, the headland with its light (the far horn), the breakwater (the low horn), the
 * pier (the near horn), six bell buoys and two chime buoys rocking as the engine rocks them, a boat; between them banks
 * of fog as thick as what you hear, and every lamp glowing through it in its note's colour while it sounds */
#define HZ 56                                    /* the horizon */
static en_world_t uw;

/* each preset's light: the sky at the top and the horizon, the water far and near, the fog */
static const uint16_t LIGHT[EN_NSTYLES][5] = {
    {RGB(58, 84, 108), RGB(158, 176, 180), RGB(92, 118, 128), RGB(18, 34, 44), RGB(176, 190, 194)},   /* grey morning */
    {RGB(24, 32, 44), RGB(74, 90, 100), RGB(44, 58, 68), RGB(8, 14, 20), RGB(104, 120, 130)},         /* before light */
    {RGB(36, 40, 84), RGB(236, 150, 110), RGB(120, 92, 110), RGB(16, 18, 40), RGB(196, 156, 160)},    /* evening */
    {RGB(70, 104, 120), RGB(196, 200, 176), RGB(84, 116, 112), RGB(14, 34, 36), RGB(188, 198, 186)},  /* a working day */
    {RGB(128, 144, 172), RGB(244, 214, 196), RGB(150, 160, 170), RGB(34, 48, 62), RGB(222, 212, 210)}, /* first light */
    {RGB(38, 44, 48), RGB(94, 102, 102), RGB(56, 64, 66), RGB(12, 16, 18), RGB(118, 126, 126)},       /* no horizon */
    {RGB(6, 12, 34), RGB(30, 56, 92), RGB(18, 34, 60), RGB(4, 8, 20), RGB(74, 98, 128)},              /* a clear dark */
    {RGB(64, 136, 190), RGB(220, 230, 220), RGB(64, 136, 154), RGB(10, 46, 60), RGB(216, 226, 226)},  /* bright */
    {RGB(12, 16, 36), RGB(50, 60, 88), RGB(28, 36, 56), RGB(6, 8, 18), RGB(86, 96, 122)},             /* the moon */
    {RGB(94, 76, 70), RGB(222, 178, 124), RGB(122, 104, 84), RGB(28, 24, 22), RGB(204, 184, 154)},    /* a low sun */
    {RGB(44, 92, 132), RGB(190, 214, 212), RGB(58, 112, 126), RGB(8, 34, 48), RGB(190, 208, 208)},    /* fresh */
    {RGB(72, 82, 84), RGB(168, 172, 162), RGB(92, 102, 100), RGB(20, 28, 28), RGB(184, 188, 180)},    /* silver */
    {RGB(20, 28, 50), RGB(98, 92, 116), RGB(52, 56, 78), RGB(8, 12, 24), RGB(120, 120, 142)},         /* violet */
};
static const uint8_t ORB[EN_NSTYLES] = {0, 0, 1, 0, 1, 0, 0, 0, 2, 1, 0, 0, 0};
static const uint8_t DARK[EN_NSTYLES] = {0, 1, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0, 1};

static uint16_t pc_col(int pc)                   /* a note's light: by its place in the octave, warm to cool */
{
    static const uint16_t C[12] = {
        RGB(255, 196, 120), RGB(255, 170, 120), RGB(250, 214, 140), RGB(236, 226, 150), RGB(200, 232, 160),
        RGB(160, 232, 190), RGB(130, 224, 220), RGB(140, 200, 250), RGB(170, 180, 255), RGB(200, 170, 250),
        RGB(236, 170, 220), RGB(255, 180, 170)};
    return C[(pc % 12 + 12) % 12];
}
static uint16_t lt(int k) { return LIGHT[en_style_light(proj.style) % EN_NSTYLES][k]; }
/* a thing's colour, paler with distance and fog */
static uint16_t veil(uint16_t c, float far) { return mix(c, lt(4), q16(far * (0.25f + 0.65f * en_fog))); }

/* a bank of fog over rows y0..y1, thickest at ym: slow billows on a coarse grid, smoothed and dithered */
static void fog_bank(int32_t y0, int32_t y1, int32_t ym, float den, uint32_t now, int which)
{
    static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    float t = (float)(now % 6000000u) * 0.001f * (0.5f + 0.35f * (float)which), g[32];
    uint16_t c = mix(lt(4), RGB(255, 255, 255), which == 2 ? 1 : 0);
    int32_t y, x, i;
    if (den < 0.02f)
        return;
    for (y = y0; y < y1; y++) {
        float d = (float)(y < ym ? ym - y : y - ym) / (float)(y < ym ? ym - y0 + 1 : y1 - ym + 1), row = den * (1.0f - d * d);
        for (i = 0; i <= 30; i++) {
            float u = (float)i * 8.0f, w = (float)y;
            float n = fm_sin_turns(fract1(u * 0.0061f + w * 0.006f + t * 0.0060f + (float)which * 0.37f)) +
                      0.6f * fm_sin_turns(fract1(u * 0.0137f - w * 0.021f - t * 0.0041f + (float)which * 0.71f)) +
                      0.4f * fm_sin_turns(fract1(u * 0.0049f + w * 0.043f + t * 0.0083f));
            g[i] = fm_clampf(row * (0.78f + 0.34f * n), 0.0f, 1.0f) * 256.0f;
        }
        for (x = 0; x < 240; x++) {
            int32_t a = (int32_t)(g[x >> 3] + (g[(x >> 3) + 1] - g[x >> 3]) * (float)(x & 7) * 0.125f);
            a = (a + BAYER[y & 3][x & 3]) >> 4;
            if (a > 0)
                px_blend(x, y, c, (uint32_t)a);
        }
    }
}

static void draw_sky(uint32_t now)
{
    int st = en_style_light(proj.style), k;
    int32_t y, x;
    float clear = 1.0f - en_fog;
    for (y = 0; y < HZ; y++)
        cv_rect(0, y, 240, 1, mix(lt(0), lt(1), y * 16 / HZ));
    if (DARK[st])
        for (k = 0; k < 34; k++) {               /* stars, as far as the fog lets them */
            uint32_t h = en_hash(0x53544152u, (uint32_t)k);
            px_blend((int32_t)(h % 240u), (int32_t)((h >> 9) % 34u), RGB(226, 230, 255),
                     (uint32_t)(clear * clear * (float)(5u + (h >> 20) % 8u + ((now / 700u + h) & 3u))));
        }
    if (ORB[st] == 1) {
        glow(150.0f, (float)HZ - 9.0f, 30.0f, RGB(255, 232, 186), 0.6f * (0.35f + 0.65f * clear));
        disc(150.0f, (float)HZ - 9.0f, 5.0f, mix(RGB(255, 240, 208), lt(1), q16(en_fog * 0.8f)));
    } else if (ORB[st] == 2) {
        glow(168.0f, 15.0f, 22.0f, RGB(204, 212, 240), 0.45f);
        disc(168.0f, 15.0f, 4.6f, mix(RGB(236, 236, 240), lt(4), q16(en_fog * 0.7f)));
    }
    /* the headland, falling to the water */
    for (x = 0; x < 104; x++) {
        float f = (float)x, h = 17.0f * (1.0f - f / 104.0f) + 2.4f * fm_sin_turns(fract1(f * 0.021f + 0.1f)) +
                                1.1f * fm_sin_turns(fract1(f * 0.063f));
        int32_t top = HZ - (int32_t)fm_maxf(h, 0.0f);
        cv_rect(x, top, 1, HZ - top, veil(mix(RGB(34, 46, 50), lt(3), 5), 0.75f));
    }
}
#define LH_X 30
#define LH_Y 24
static void draw_lighthouse(void)
{
    uint16_t c = veil(RGB(214, 210, 200), DARK[en_style_light(proj.style)] ? 0.95f : 0.6f);
    int32_t y;
    if (DARK[en_style_light(proj.style)])
        c = mix(c, RGB(20, 26, 40), 8);
    for (y = LH_Y; y < 42; y++) {
        int32_t w = 3 + (y - LH_Y) / 7;
        cv_rect(LH_X - w / 2, y, w, 1, (y / 5) % 3 == 1 ? mix(c, RGB(170, 60, 50), 9) : c);
    }
    cv_rect(LH_X - 2, LH_Y - 1, 5, 1, mix(c, RGB(20, 20, 24), 8));
    cv_rect(LH_X - 1, LH_Y - 4, 3, 3, mix(c, RGB(255, 230, 170), 8));
}

static void draw_water(uint32_t now)
{
    int32_t y, x;
    int k;
    float t = (float)(now % 6000000u) * 0.001f, sw = 0.3f + 0.7f * (float)proj.par[P_SWELL] * 0.01f;
    for (y = HZ; y < MAIN_H; y++) {
        float p = (float)(y - HZ) / (float)(MAIN_H - HZ);
        cv_rect(0, y, 240, 1, mix(lt(2), lt(3), q16(fm_sqrtf(p) * 1.1f)));
    }
    for (k = 0; k < 13; k++) {                   /* the swell's long low backs, a glint along each */
        float p = ((float)k + fract1(t * 0.055f)) / 13.0f, cy = (float)HZ + 88.0f * p * p + 2.0f;
        uint16_t c = mix(lt(2), lt(1), 9);
        for (x = 0; x < 240; x++) {
            float f = (float)x, m = fm_sin_turns(fract1(f * 0.0091f * (1.4f - p) + (float)k * 0.37f + t * 0.012f)) +
                                    0.5f * fm_sin_turns(fract1(f * 0.023f - (float)k * 0.21f - t * 0.02f));
            if (m > 0.25f)
                px_blend(x, (int32_t)(cy - m * 2.2f * p * sw), c, (uint32_t)((m - 0.25f) * (3.0f + 5.0f * sw + 4.0f * en_lap)));
        }
    }
}

/* a sound going out from a horn: a glow, and rings widening while it blows */
static void horn_light(float x, float y, float r, int h, uint32_t now)
{
    float a = en_horn_amp[h];
    uint16_t c = pc_col(en_horn_pc[h]);
    int k, i;
    glow(x, y, r * (1.6f + 1.2f * en_fog), RGB(255, 226, 170), 0.28f);
    disc(x, y, 1.3f, RGB(255, 236, 196));
    if (a < 0.03f)
        return;
    glow(x, y, r * (2.0f + 1.6f * en_fog + 0.8f * a), c, 0.75f * a);
    for (k = 0; k < 3; k++) {
        float u = fract1((float)(now % 600000u) * 0.00032f + (float)k * 0.3333f), rr = r * (0.8f + 3.4f * u);
        for (i = 0; i < 72; i++) {
            float an = (float)i * (1.0f / 72.0f);
            px_blend((int32_t)(x + rr * fm_sin_turns(an)), (int32_t)(y + 0.62f * rr * fm_sin_turns(fract1(an + 0.25f))), c,
                     (uint32_t)(10.0f * a * (1.0f - u)));
        }
    }
}

typedef struct {
    int16_t x, y;
    float s;                                     /* its size: 1 near */
} spot_t;
static const spot_t BUOY[EN_NBUOY] = {{88, 118, 1.0f}, {162, 122, 1.05f}, {34, 103, 0.8f},
                                      {214, 112, 0.85f}, {128, 77, 0.45f}, {68, 84, 0.55f}};
static const spot_t CHIME[2] = {{124, 101, 0.75f}, {48, 73, 0.42f}};

/* where a leaning buoy's lamp is */
static void lamp_at(const spot_t *b, float ang, float *lx, float *ly)
{
    *lx = (float)b->x + ang * 11.0f * b->s;
    *ly = (float)b->y - 23.0f * b->s + (ang < 0.0f ? -ang : ang) * 2.5f * b->s;
}
static void draw_buoy(const spot_t *b, float ang, uint16_t paint, float amp, int pc)
{
    float x = (float)b->x, y = (float)b->y + ang * 0.8f, s = b->s, lx, ly, far = 1.0f - s * 0.85f, mx, my;
    uint16_t c = veil(paint, far), dk = mix(c, RGB(8, 12, 16), 7), bell = veil(RGB(196, 158, 88), far);
    int32_t j;
    lamp_at(b, ang, &lx, &ly);
    for (j = -3; j <= 4; j++) {                  /* the float, tipped with the lean, its foot in the water */
        float w = s * (9.5f - 0.35f * (float)(j * j)), tx = x + ang * 1.6f * (float)-j * 0.4f;
        if (j * s < 3.4f)
            band((int32_t)(tx - w), (int32_t)(tx + w + 1.0f), (int32_t)(y + (float)j * s), j < 0 ? c : dk, 16u);
    }
    rod(x - 6.5f * s, y - 3.0f * s, lx - 1.8f * s, ly + 2.0f * s, 0.55f * s + 0.2f, dk);
    rod(x + 6.5f * s, y - 3.0f * s, lx + 1.8f * s, ly + 2.0f * s, 0.55f * s + 0.2f, c);
    mx = x + (lx - x) * 0.45f;                   /* the bell in its cage */
    my = y + (ly - y) * 0.45f;
    if (amp > 0.03f)
        glow(mx, my, (7.0f + 6.0f * amp) * s, pc_col(pc), 0.8f * amp);
    disc(mx, my, 2.9f * s, amp > 0.03f ? mix(bell, pc_col(pc), q16(amp)) : bell);
    band((int32_t)(mx - 3.6f * s), (int32_t)(mx + 3.6f * s + 1.0f), (int32_t)(my + 2.6f * s), bell, 14u);
    rod(lx - 2.4f * s, ly + 2.0f * s, lx + 2.4f * s, ly + 2.0f * s, 0.6f * s, dk);
    band((int32_t)(x - 11.0f * s), (int32_t)(x + 11.0f * s), (int32_t)(b->y + 4.0f * s), mix(lt(2), lt(1), 8), 6u);
}
/* the lamp over the fog: a small steady light, and its bell's note while it rings; its track on the water */
static void draw_lamp(const spot_t *b, float ang, float amp, float on, int pc, uint32_t now)
{
    float lx, ly, r = (5.0f + 6.0f * b->s) * (1.0f + 0.8f * en_fog), v = 0.25f + 0.75f * on;
    uint16_t c = pc_col(pc);
    int k;
    lamp_at(b, ang, &lx, &ly);
    glow(lx, ly, r, RGB(255, 226, 176), 0.32f * v);
    if (amp > 0.02f)
        glow(lx, ly, r * (1.2f + 1.1f * amp), c, 0.95f * amp * v);
    disc(lx, ly, 0.8f + 0.7f * b->s, mix(mix(lt(4), RGB(255, 232, 190), q16(0.4f + 0.6f * v)), c, q16(amp)));
    for (k = 1; k < 9; k++) {
        float w = fm_sin_turns(fract1((float)(now % 600000u) * 0.0004f + (float)k * 0.31f)) * 1.8f * b->s;
        int32_t yy = b->y + (int32_t)((5.0f + 2.1f * (float)k) * b->s), xx = (int32_t)(lx + w);
        band(xx - 1, xx + 2, yy, amp > 0.05f ? c : RGB(255, 226, 176),
             (uint32_t)((2.5f + 8.0f * amp) * v * (1.0f - (float)k / 10.0f)));
    }
}

static void draw_breakwater(void)                /* low stones and a horn house, across the mouth */
{
    uint16_t c = veil(mix(RGB(58, 62, 62), lt(3), 4), 0.55f);
    int32_t x;
    for (x = 84; x < 116; x++)
        cv_rect(x, 63 + ((x * 7) % 5 == 0) - (x > 92 && x < 112), 1, 5, (x * 5) % 7 < 2 ? mix(c, RGB(0, 0, 0), 3) : c);
    cv_rect(98, 55, 9, 8, mix(c, RGB(200, 196, 184), 6));
    cv_rect(97, 54, 11, 1, mix(c, RGB(90, 40, 36), 8));
}
static void draw_pier(uint32_t now)              /* the pier, right: its deck, its pilings with the water at them */
{
    uint16_t c = veil(mix(RGB(74, 62, 52), lt(3), 4), 0.35f), d = mix(c, RGB(6, 8, 10), 7);
    int32_t x;
    for (x = 184; x < 240; x += 9) {
        float w = fm_sin_turns(fract1((float)(now % 600000u) * 0.00021f + (float)x * 0.013f));
        cv_rect(x, 86, 3, 14, d);
        band(x - 3, x + 6, 98 + (int32_t)(w * 1.2f), mix(lt(2), lt(1), 10), (uint32_t)(5.0f + 7.0f * en_lap));
    }
    cv_rect(180, 83, 60, 3, c);
    cv_rect(180, 86, 60, 1, d);
    cv_rect(186, 72, 13, 11, mix(c, RGB(210, 204, 190), 5));
    cv_rect(185, 70, 15, 2, mix(c, RGB(120, 50, 44), 8));
    cv_rect(190, 76, 4, 7, d);
    if (en_style_light(proj.style) == 3 || en_style_light(proj.style) == 8)   /* masts at their moorings */
        for (x = 206; x < 238; x += 11) {
            float a = fm_sin_turns(fract1((float)(now % 600000u) * 0.00013f + (float)x * 0.07f)) * 2.0f;
            rod((float)x + a, 50.0f + (float)(x % 7), (float)x, 84.0f, 0.5f, d);
        }
}
static void draw_boat(void)
{
    float u = en_boat, x, y = 92.0f;
    uint16_t c, k;
    int d = en_boat_dir;
    if (u < 0.0f)
        return;
    x = d > 0 ? -24.0f + 288.0f * u : 264.0f - 288.0f * u;
    c = veil(RGB(112, 48, 40), 0.3f);
    k = veil(RGB(206, 200, 186), 0.45f);
    band((int32_t)x - 15, (int32_t)x + 16, (int32_t)y - 3, c, 16u);
    band((int32_t)x - 14, (int32_t)x + 15, (int32_t)y - 2, c, 16u);
    band((int32_t)x - 13, (int32_t)x + 14, (int32_t)y - 1, c, 16u);
    band((int32_t)x - 12, (int32_t)x + 12, (int32_t)y, c, 16u);
    band((int32_t)x - 9 * d - 4, (int32_t)x - 9 * d + 5, (int32_t)y - 4, c, 16u);
    {
        int32_t j;
        for (j = 5; j < 12; j++)
            band((int32_t)x + 2 * d - 5, (int32_t)x + 2 * d + 5, (int32_t)y - j, j > 7 && j < 10 ? c : k, 15u);
    }
    rod(x - 3.0f * (float)d, y - 11.0f, x - 3.0f * (float)d, y - 20.0f, 0.5f, c);
    band((int32_t)x - 24 * (d > 0) - 14 * (d < 0), (int32_t)x + 24 * (d < 0) + 14 * (d > 0), (int32_t)y + 2, lt(1), 6u);
}
static void draw_boat_lamps(void)
{
    float u = en_boat, x;
    int d = en_boat_dir;
    if (u < 0.0f)
        return;
    x = d > 0 ? -24.0f + 288.0f * u : 264.0f - 288.0f * u;
    glow(x - 3.0f * (float)d, 71.0f, 11.0f + 5.0f * en_fog, RGB(255, 244, 220), 0.7f);
    disc(x - 3.0f * (float)d, 71.0f, 1.2f, RGB(255, 250, 236));
    glow(x + 6.0f * (float)d, 83.0f, 7.0f, d > 0 ? RGB(90, 230, 130) : RGB(255, 90, 80), 0.7f);
}

static void draw_gull(uint32_t now)              /* a gull as it calls, drifting over the mouth */
{
    uint32_t age;
    float x, y, fl;
    uint16_t c = DARK[en_style_light(proj.style)] ? RGB(150, 158, 184) : RGB(236, 238, 238);
    if (!en_gull_ms || (int32_t)(now - en_gull_ms) < 0)
        return;
    age = now - en_gull_ms;
    if (age > 9000u)
        return;
    c = mix(c, lt(4), q16(en_fog * 0.8f + (age > 7000u ? (float)(age - 7000u) * 0.0005f : 0.0f)));
    x = 120.0f + en_gull_x * 80.0f + (float)age * 0.004f;
    y = 26.0f + fm_sinf((float)age * 0.0011f) * 3.0f;
    fl = fm_sinf((float)age * 0.010f) * 1.8f;
    rod(x - 6.0f, y - 1.5f + fl, x, y + 1.0f, 0.5f, c);
    rod(x, y + 1.0f, x + 6.0f, y - 1.5f + fl, 0.5f, c);
}

static void draw_info(void)                      /* on the dark water: the mode; the fog, and where it is going */
{
    char t[40], *e;
    uint16_t c = mix(lt(4), RGB(255, 255, 255), 5);
    e = cat_s(t, EN_NOTE_NAME[(en_style_tonic(proj.style) + (uw.key ? en_style_near(proj.style) : 0) + 12) % 12]);
    e = cat_s(e, " ");
    cat_s(e, en_style_scale(proj.style));
    cv_text(6, MAIN_H - 13, &FONT_XS, t, c);
    e = cat_s(t, en_slack ? "slack water  " : "");
    e = cat_s(e, en_fog_word(en_fog));
    cat_s(e, en_fog_going == 1 ? ", thickening" : en_fog_going == 0 ? ", lifting" : "");
    cv_text(234 - text_w(&FONT_XS, t), MAIN_H - 13, &FONT_XS, t, c);
}

static void draw_scene(void)
{
    static const uint16_t PAINT[2] = {RGB(190, 62, 50), RGB(46, 122, 84)};
    uint32_t now = en_now_ms;
    int i;
    float f = en_fog, ca[2], t = (float)(now % 6000000u) * 0.001f;
    ca[0] = 0.5f * fm_sin_turns(fract1(t * 0.083f));
    ca[1] = 0.4f * fm_sin_turns(fract1(t * 0.071f + 0.4f));
    en_world_get(&uw);
    draw_sky(now);
    draw_lighthouse();
    draw_gull(now);
    fog_bank(14, HZ + 2, HZ - 6, 0.10f + 0.95f * f, now, 0);
    draw_water(now);
    draw_breakwater();
    draw_buoy(&CHIME[1], ca[1], RGB(206, 176, 70), en_chime_amp[1], en_chime_pc[1]);
    draw_buoy(&BUOY[4], en_buoy_ang[4], PAINT[0], en_buoy_amp[4], en_buoy_pc[4]);
    draw_buoy(&BUOY[5], en_buoy_ang[5], PAINT[1], en_buoy_amp[5], en_buoy_pc[5]);
    fog_bank(HZ - 22, 100, 68, 1.02f * f, now, 1);
    draw_pier(now);
    draw_boat();
    draw_buoy(&CHIME[0], ca[0], RGB(206, 176, 70), en_chime_amp[0], en_chime_pc[0]);
    draw_buoy(&BUOY[2], en_buoy_ang[2], PAINT[0], en_buoy_amp[2], en_buoy_pc[2]);
    draw_buoy(&BUOY[3], en_buoy_ang[3], PAINT[1], en_buoy_amp[3], en_buoy_pc[3]);
    fog_bank(66, 130, 98, 0.80f * f * f, now, 2);
    draw_buoy(&BUOY[0], en_buoy_ang[0], PAINT[1], en_buoy_amp[0], en_buoy_pc[0]);
    draw_buoy(&BUOY[1], en_buoy_ang[1], PAINT[0], en_buoy_amp[1], en_buoy_pc[1]);
    /* the lights come through it all */
    horn_light((float)LH_X, (float)LH_Y - 3.0f, 8.0f, H_FAR, now);
    horn_light(102.0f, 53.0f, 9.0f, H_LOW, now);
    horn_light(192.0f, 69.0f, 9.0f, H_NEAR, now);
    draw_boat_lamps();
    for (i = 0; i < 2; i++)
        draw_lamp(&CHIME[i], ca[i], en_chime_amp[i], 1.0f - 0.5f * f, en_chime_pc[i], now);
    for (i = 0; i < EN_NBUOY; i++)
        draw_lamp(&BUOY[i], en_buoy_ang[i], en_buoy_amp[i], en_buoy_on[i], en_buoy_pc[i], now);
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
    case B_HOME: L("THE HARBOUR"); L("FOG, SWELL, PACE,"); L(" WEATHER"); break;
    case B_ENV: L("THE SOUND"); L("HORN, BELL, RING, ROOM"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, PASSING BOATS,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("BELLS, HORNS, FOG, WATER"); L("HOME GOES BACK"); break;
    case B_EDIT: L("THE FOG ROLLS IN"); L("AGAIN: IT LIFTS"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PRESET"); L("KEEP HOLDING: THIS PRESET'S"); L(" KNOBS BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE PRESET"); L("ALGORITHM: WATER"); L("KEYS: RING A BELL"); break;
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


/* the lights: the page's button, PLAY; the buoys' notes on the keys, the ones ringing now with Lights on Keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = 0;
    int g;
    for (g = 0; g < EN_NBUOY; g++)
        if (proj.leds != 2 || en_buoy_amp[g] > 0.12f)
            pcs |= 1u << (en_buoy_pc[g] % 12);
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
 * most every 5 minutes; the world at most hourly. Both at a lull: no horn sounding and no bell just struck, or
 * resting. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static int lull(void)
{
    if (!en_playing)
        return 1;
    return en_now_ms - en_hush_ms < 100u;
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
 * (say). WHERE is the whole screen in two: the page and the header, then the scene. */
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

static void sp_record(void)                      /* WHERE's second part: the preset, its mode, the chord, the fog */
{
    sp_n = 0;
    sp_buf[0] = 0;
    en_world_get(&uw);
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_scale(proj.style));
    sp_cat(" on ");
    sp_cat(EN_NOTE_NAME[(en_style_tonic(proj.style) + (uw.key ? en_style_near(proj.style) : 0) + 12) % 12]);
    sp_cat(". Chord ");
    sp_cat(EN_NOTE_NAME[en_chord_pc % 12]);
    sp_cat(en_chord_q == 1 ? " minor" : en_chord_q == 2 ? " sus" : "");
    sp_cat(". Fog ");
    sp_int((uint32_t)(en_fog * 100.0f + 0.5f));
    sp_cat(" percent, ");
    sp_cat(en_fog_word(en_fog));
    if (en_boat >= 0.0f)
        sp_cat(". A boat going by");
    sp_cat(". Time ");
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
    sp_cat("FOG HARBOUR ");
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
                                         {"THE FOG", "ROLLS IN"}, {"THE FOG", "LIFTS"}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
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
        en_param_text(P_MWATER, x, o);
        msg_text("WATER", o, t);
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
    sp_tp.playing = 1;                           /* it plays from the start: see arrive */
    sp_tp.play_t = plat_ms();
}

/* a power-on opens its own way: nothing on the FM-1 tells the time, so the seed is the jitter of its two analogue
 * readings (MASTER, the battery) over the first frames, with how long the harbour has played */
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
        h = en_hash(0x46485242u, proj.world[proj.style].minutes + proj.starts * 977u);
    h = en_hash(h, plat_master() << 12 ^ (uint32_t)plat_battery_raw());
    if (ui.frame < ARRIVE_FRAMES)
        return;
    ui.arrived = 1;
    proj.starts++;                               /* (kept with the next save) */
#ifdef PLAT_HOST
    if (seed_host)
        h = seed_host;
#endif
    en_visit(h);
    en_play(1);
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


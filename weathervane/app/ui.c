/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WEATHERVANE: ashtonwallen, 2026 */
/* WEATHERVANE's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE and GLASS HARP: its knobs,
 * help cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the host simulator
 * includes it too.
 *
 *   PLAY           playing / resting                 EDIT   on to the next part of the day
 *   PRESETS        the station (each kept as left)   ALGORITHM     the weather's level (the mix's Weather)
 *   HOME ENV GLO   the pages: Weather, Sound, Setup  FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   REC            the weather held as it is (again: it goes on)
 *   keys           a wire hums the chord tone nearest the note, while held
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the station's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_WEATHER, V_SOUND, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Weather", "Sound", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_WIND, P_GUSTS, P_FRONTS, P_DAY},
    {P_TONE, P_BREATH, P_WHIRR, P_ROOM},
    {P_WIDTH, P_PINGS, P_TOUCH, K_LEDS},
    {P_MWIRES, P_MBUOY, P_MSTATION, P_MWEATHER},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Wind", "Gusts", "Fronts", "Day"},
    {"Tone", "Breath", "Whirr", "Room"},
    {"Width", "Pings", "Touch", "Lights"},
    {"Wires", "Buoy", "Station", "Weather"},
};

/* the screen's colours: a station hut's lamp light against a grey-blue coast */
#define K_BG RGB(10, 14, 20)
#define K_PANEL RGB(28, 36, 48)
#define K_LINE RGB(46, 56, 72)
#define K_DIM RGB(126, 136, 150)
#define K_TEXT RGB(232, 234, 226)
#define K_ACC RGB(232, 178, 92)
#define K_SOFT RGB(150, 204, 222)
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
static void caps(char *d, const char *s, int n);
static void sp_style(void);
static void set_style(int i)                    /* the station playing kept as it is; station i as it was left */
{
    project_style(i);
    project_apply();
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
    say_as("WEATHERVANE", en_style_name(proj.style), 0);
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
        {                                        /* (said as the part it moves on to) */
            char t[20];
            en_next();
            caps(t, en_phase_name((en_phase + 1) % PH_N, en_gale), sizeof t);
            say("ON TO", t);
        }
        if (!en_playing) {
            en_play(1);
            sp_tp.playing = 1;
        }
        break;
    case B_REC:                                  /* the weather held as it is, or let go */
        {
            int on = !en_held;
            en_hold(on);
            en_held = (uint8_t)on;               /* (the engine confirms it at its next block) */
            say("WEATHER", on ? "HELD" : "GOES ON");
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

/* MIDI in (USB and the TRS jack): notes hum wires too, for as long as they are held */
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
    for (i = 0; i < NKEYS; i++)                  /* a key: a wire hums while held (key 0 is F3) */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: the weather's level, from any page */
        char t[12];
        turn(EN_ALGO, P_MWEATHER, e);
        en_param_text(P_MWEATHER, proj.par[P_MWEATHER], t);
        if (ui.view == V_MIX) {
            ui.touched = 3;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("WEATHER", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_style(proj.style + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                       /* held: the station's knobs back to its recipe (not saved) */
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
/* three bands: the header (28 px), the headland (144), the knobs (68) */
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

/* the header: the station in a tag; on the right the battery, unsaved, the chord in a pill, held, resting */
static void draw_header(void)
{
    char t[24];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_sector << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 |
                                                   (uint32_t)en_held << 20 | (uint32_t)en_style_i << 21),
                           (uint32_t)(batt() + 1) | en_n_chords << 4),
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
        en_chord_text(t);                        /* the chord the wires are on */
        w = text_w(&FONT_S, t) + 10;
        x -= w;
        cv_round(x, 6, w, 17, 5, en_playing ? K_SOFT : K_LINE);
        text_c(x + w / 2, 6, &FONT_S, t, K_BG);
        x -= 4;
        if (en_held) {                           /* the weather held: a pin */
            x -= 8;
            disc((float)x + 3.5f, 11.5f, 3.0f, K_ACC);
            cv_rect(x + 3, 14, 1, 6, K_ACC);
            x -= 4;
        }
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

/* ---- the scene: the sky by the hour and the weather (clouds that run with the wind, rain that slants with it,
 * stars on a clear night), the sea with its swell and the buoy far out, the headland with the hut (its window lit,
 * the teleprinter's paper), the lattice mast with its nine guy-wires (lit in their notes' colours as they hum), the
 * anemometer's three cups spinning and the vane on top; the dial: the wind's way and its strength */
#define HOR_Y 96                                 /* the horizon */
#define MAST_X 92
#define MAST_TOP 22
#define MAST_FOOT 112
#define DIAL_X 204
#define DIAL_Y 36
#define DIAL_R 25
static en_world_t uw;                            /* the world, as last read */

static uint16_t pc_col(int pc)                   /* a note's light: by its place in the octave, warm to cool */
{
    static const uint16_t C[12] = {
        RGB(255, 196, 120), RGB(255, 170, 120), RGB(250, 214, 140), RGB(236, 226, 150), RGB(200, 232, 160),
        RGB(160, 232, 190), RGB(130, 224, 220), RGB(140, 200, 250), RGB(170, 180, 255), RGB(200, 170, 250),
        RGB(236, 170, 220), RGB(255, 180, 170)};
    return C[(pc % 12 + 12) % 12];
}

/* the sky through a day: night, first light, morning, noon, late, sunset, dusk (top, horizon) at those hours */
static const uint8_t SKY_H[8] = {0, 5, 7, 10, 15, 19, 21, 24};
static const uint16_t SKY_C[8][2] = {
    {RGB(10, 14, 30), RGB(26, 32, 54)},    {RGB(30, 36, 70), RGB(150, 110, 120)},
    {RGB(70, 104, 150), RGB(236, 190, 150)}, {RGB(84, 136, 190), RGB(190, 214, 226)},
    {RGB(80, 128, 184), RGB(200, 210, 210)}, {RGB(70, 74, 120), RGB(244, 160, 100)},
    {RGB(28, 32, 62), RGB(110, 80, 110)},  {RGB(10, 14, 30), RGB(26, 32, 54)}};
/* each station's light: a tint over the sky (some greyer, some warmer, one green, one blue-cold) */
static const uint16_t TINT[EN_NSTYLES] = {
    RGB(150, 130, 100), RGB(120, 140, 150), RGB(150, 150, 160), RGB(160, 140, 150), RGB(100, 110, 120),
    RGB(140, 160, 170), RGB(110, 110, 140), RGB(150, 150, 150), RGB(110, 100, 130), RGB(90, 120, 140),
    RGB(170, 140, 120), RGB(120, 150, 130)};

static float fmodp(float x, float m) { return x - m * fm_floorf(x / m); }   /* x mod m, 0..m */
static float hour_now(void) { return fmodp(5.0f + 24.0f * en_dp, 24.0f); }
static void sky_at(float hr, uint16_t *top, uint16_t *hor)
{
    int i = 0, t;
    while (i < 6 && hr >= (float)SKY_H[i + 1])
        i++;
    t = (int)((hr - (float)SKY_H[i]) / (float)(SKY_H[i + 1] - SKY_H[i]) * 16.0f);
    *top = mix(SKY_C[i][0], SKY_C[i + 1][0], t);
    *hor = mix(SKY_C[i][1], SKY_C[i + 1][1], t);
}
static float night_of(float hr)                  /* 1 at night, 0 by day */
{
    if (hr < 4.5f || hr > 21.5f)
        return 1.0f;
    if (hr < 6.5f)
        return (6.5f - hr) * 0.5f;
    if (hr > 19.5f)
        return (hr - 19.5f) * 0.5f;
    return 0.0f;
}

static void draw_sky(uint32_t now, float hr, float cloud)
{
    int st = proj.style % EN_NSTYLES, k;
    uint16_t top, hor, grey = RGB(96, 102, 112);
    float night = night_of(hr);
    int32_t y;
    sky_at(hr, &top, &hor);
    top = mix(top, TINT[st], 3);
    hor = mix(hor, TINT[st], 3);
    grey = mix(grey, RGB(24, 28, 38), q16(night));
    top = mix(top, grey, q16(cloud * 0.75f));
    hor = mix(hor, grey, q16(cloud * 0.6f));
    for (y = 0; y < HOR_Y; y++)
        cv_rect(0, y, 240, 1, mix(top, hor, y * 16 / HOR_Y));
    if (night > 0.2f && cloud < 0.7f) {          /* stars */
        uint32_t h = 0x53544152u + (uint32_t)st;
        for (k = 0; k < 40; k++) {
            int32_t sx, sy;
            uint32_t tw;
            h = en_hash(h, (uint32_t)k);
            sx = (int32_t)(h % 240u);
            sy = (int32_t)((h >> 9) % (uint32_t)(HOR_Y - 30));
            tw = 4u + (uint32_t)((now / 300u + (h >> 20)) % 7u);
            px_blend(sx, sy, RGB(230, 232, 240), (uint32_t)((float)tw * (night - 0.2f) * (1.0f - cloud)));
        }
    }
    {                                            /* the sun or the moon, low and soft */
        float d = (hr - 5.5f) / 15.0f, sx, sy;
        if (d > 0.0f && d < 1.0f) {
            sx = 20.0f + 150.0f * d;
            sy = (float)HOR_Y - 8.0f - 60.0f * fm_sinf(d * FM_PI);
            glow(sx, sy, 22.0f, RGB(255, 226, 170), 0.55f * (1.0f - cloud));
            disc(sx, sy, 4.5f, mix(RGB(255, 240, 200), hor, q16(cloud * 0.8f)));
        } else if (night > 0.5f) {
            glow(150.0f, 24.0f, 14.0f, RGB(200, 210, 230), 0.3f * (1.0f - cloud));
            disc(150.0f, 24.0f, 3.5f, mix(RGB(226, 228, 220), top, q16(cloud * 0.9f)));
        }
    }
    {                                            /* clouds: long soft banks running with the wind */
        float drift = (float)(now % 600000u) * 0.001f * (1.5f + 9.0f * en_wind);
        float east = fm_sinf(en_dir * (FM_PI / 180.0f));   /* (the wind from the east carries them left) */
        int n = 3 + (int)(cloud * 9.0f);
        uint16_t cc = mix(mix(RGB(206, 208, 212), RGB(110, 114, 124), q16(cloud)), RGB(40, 44, 56), q16(night * 0.8f));
        for (k = 0; k < n; k++) {
            uint32_t h = en_hash(0x434C4F55u, (uint32_t)k);
            float w = 30.0f + (float)(h % 50u), cy = 8.0f + (float)((h >> 8) % 60u),
                  sp = 0.6f + 0.4f * (float)((h >> 16) % 8u) / 8.0f,
                  cx = fmodp((float)((h >> 4) % 400u) - drift * sp * (east >= 0.0f ? 1.0f : -1.0f) + 4000.0f,
                                360.0f) - 60.0f;
            int j;
            for (j = 0; j < 4; j++) {
                float px = cx + w * (0.2f + 0.2f * (float)j), r = w * (0.16f + 0.05f * (float)((h >> (j * 3)) & 3u));
                glow(px, cy + (float)((j & 1) * 2), r, cc, 0.45f + 0.35f * cloud);
            }
        }
    }
}

static void draw_sea(uint32_t now, float hr)
{
    uint16_t top, hor, deep;
    int32_t y, x;
    float night = night_of(hr), sw = en_swell, ph = en_swell_ph;
    sky_at(hr, &top, &hor);
    deep = mix(RGB(30, 56, 72), RGB(8, 14, 24), q16(night));
    hor = mix(hor, deep, 9);
    for (y = HOR_Y; y < MAIN_H; y++)
        cv_rect(0, y, 240, 1, mix(hor, deep, (y - HOR_Y) * 16 / (MAIN_H - HOR_Y)));
    for (y = HOR_Y + 3; y < MAIN_H; y += 4) {    /* the swell's lines, slower and bigger nearer */
        float k = (float)(y - HOR_Y) / (float)(MAIN_H - HOR_Y), amp = 0.6f + 2.4f * sw * k;
        for (x = 0; x < 240; x += 2) {
            float s = fm_sinf((float)x * (0.05f - 0.03f * k) + ph * FM_TWO_PI + (float)y * 0.7f);
            if (s > 0.55f)
                px_blend(x, y + (int32_t)(s * amp), mix(hor, RGB(220, 230, 236), 6), (uint32_t)(4.0f + 6.0f * k));
        }
    }
    {                                            /* the buoy: it rides the swell; its light flashes as it pings */
        float bx = 196.0f, by = (float)HOR_Y + 10.0f + 2.0f * sw * fm_sinf(ph * FM_TWO_PI + 1.3f);
        uint32_t since = en_now_ms - en_ping_ms;
        rod(bx, by - 8.0f, bx, by, 0.7f, RGB(60, 50, 44));
        disc(bx, by + 1.0f, 2.8f, RGB(196, 70, 52));
        cv_rect((int32_t)bx - 3, (int32_t)by + 2, 7, 2, mix(deep, RGB(200, 220, 230), 5));
        if (since < 2500u && en_playing) {
            float a = 1.0f - (float)since / 2500.0f;
            glow(bx, by - 9.0f, 4.0f + 8.0f * a, pc_col(en_ping_pc), a);
            disc(bx, by - 9.0f, 1.4f, pc_col(en_ping_pc));
        } else {
            disc(bx, by - 9.0f, 1.0f, RGB(90, 80, 60));
        }
    }
    (void)now;
}

/* the headland: a long grassy rise from the left, falling to rocks at the water */
static int32_t land_y(int32_t x)
{
    if (x < 150)
        return 104 - (int32_t)(6.0f * fm_sinf((float)x * 0.02f)) + (x > 120 ? (x - 120) / 2 : 0);
    return MAIN_H;
}
static void draw_land(float hr)
{
    float night = night_of(hr);
    uint16_t g0 = mix(RGB(78, 96, 62), RGB(20, 26, 24), q16(night)),
             g1 = mix(RGB(48, 60, 40), RGB(12, 16, 16), q16(night)), rock = mix(RGB(80, 76, 72), RGB(22, 22, 26), q16(night));
    int32_t x;
    for (x = 0; x < 170; x++) {
        int32_t y0 = x < 150 ? land_y(x) : 0;
        if (x < 150) {
            cv_rect(x, y0, 1, MAIN_H - y0, g1);
            cv_rect(x, y0, 1, 2, g0);
        }
        if (x >= 128 && x < 170) {               /* the rocks at the foot */
            int32_t ry = 112 + (int32_t)((en_hash(0x524F434Bu, (uint32_t)x / 5u) % 9u)) + (x - 128) / 4;
            cv_rect(x, ry, 1, MAIN_H - ry, rock);
        }
    }
}

/* the hut: whitewashed, a slate roof, a lit window (warmer at night and in weather), the teleprinter's paper
 * curling out under the eaves while it runs, and the barometer's needle on the wall by the door */
static void draw_hut(uint32_t now, float hr, float cloud)
{
    float night = night_of(hr), lamp = fm_minf(1.0f, night + cloud * 0.6f + 0.2f);
    uint16_t wall = mix(RGB(214, 210, 196), RGB(70, 72, 80), q16(night * 0.8f)),
             roof = mix(RGB(70, 76, 88), RGB(26, 28, 34), q16(night));
    int32_t x0 = 16, y0 = 88, w = 42, h = 18;
    cv_rect(x0, y0, w, h, wall);
    cv_rect(x0 - 3, y0 - 6, w + 6, 6, roof);
    cv_rect(x0 - 1, y0 - 8, w + 2, 2, roof);
    cv_rect(x0 + 6, y0 - 13, 4, 6, roof);         /* the chimney */
    cv_rect(x0 + 28, y0 + 6, 7, 12, mix(RGB(90, 60, 44), RGB(30, 22, 18), q16(night)));   /* the door */
    cv_rect(x0 + 8, y0 + 5, 12, 8, mix(RGB(60, 70, 84), RGB(255, 206, 120), q16(lamp)));   /* the window */
    cv_rect(x0 + 13, y0 + 5, 1, 8, wall);
    if (lamp > 0.4f)
        glow((float)x0 + 14.0f, (float)y0 + 9.0f, 14.0f, RGB(255, 200, 120), (lamp - 0.4f) * 0.5f);
    if (en_tele > 0.02f) {                       /* the teleprinter: a strip of paper creeping out */
        uint32_t f = now / 120u;
        int32_t len = 2 + (int32_t)(f % 6u), j;
        for (j = 0; j < len; j++)
            px_blend(x0 + w + j / 2, y0 + 3 + j, RGB(236, 232, 214), (uint32_t)(14.0f * en_tele));
    }
    {                                            /* the barometer by the door: its needle on the glass */
        float cx = (float)x0 + 40.0f, cy = (float)y0 + 4.0f, a = (en_press - 1003.0f) / 30.0f * 2.4f - 1.2f;
        uint32_t since = en_now_ms - en_tick_ms;
        disc(cx, cy, 3.0f, RGB(196, 160, 90));
        disc(cx, cy, 2.2f, RGB(236, 230, 210));
        rod(cx, cy, cx + 2.0f * fm_sinf(a), cy - 2.0f * fm_cosf(a), 0.4f, since < 300u ? RGB(200, 60, 40) : RGB(40, 40, 40));
    }
}

/* the mast: a lattice tower; the nine guy-wires from its three heights to three anchors (two in view, one behind),
 * each lit in its note's colour as it hums; the cups at the top spinning; the vane over them */
static const int16_t ANCHOR[3][2] = {{58, 108}, {140, 114}, {108, 101}};   /* 30, 150, 270 degrees on the screen */
static const int16_t ATT_Y[3] = {86, 62, 38};
static void draw_mast(float hr)
{
    float night = night_of(hr);
    uint16_t steel = mix(RGB(70, 72, 78), RGB(140, 146, 156), q16(1.0f - night)), wire = mix(steel, K_BG, 6);
    int32_t y, i;
    float shake = (en_wind * 0.6f + en_gust) * 0.5f;
    for (i = 0; i < EN_NW; i++) {                /* the wires: behind first */
        int a = i % 3, hgt = i / 3;
        float ax = ANCHOR[a][0], ay = ANCHOR[a][1], mx = (float)MAST_X + (a == 1 ? 1.5f : -1.5f) + 0.5f,
              my = (float)ATT_Y[hgt], amp = en_wire_amp[i];
        uint16_t c = amp > 0.05f ? mix(wire, pc_col(en_wire_pc[i]), q16(0.35f + amp)) : wire;
        if (a != 2)
            continue;
        rod(mx, my, ax, ay, 0.45f, mix(c, K_BG, 5));
    }
    for (y = MAST_TOP + 6; y < MAST_FOOT; y++) { /* the tower: two legs, cross-bracing */
        int32_t hw = 1 + (y - MAST_TOP) / 30;
        px_blend(MAST_X - hw, y, steel, 16u);
        px_blend(MAST_X + hw + 1, y, steel, 16u);
        if (((y - MAST_TOP) % 8) < 1)
            cv_rect(MAST_X - hw, y, 2 * hw + 2, 1, steel);
        else
            px_blend(MAST_X - hw + (int32_t)(((y - MAST_TOP) % 8) * (2 * hw + 1) / 8), y, steel, 10u);
    }
    for (i = 0; i < EN_NW; i++) {                /* the wires in front: lit as they hum, trembling in the gusts */
        int a = i % 3, hgt = i / 3;
        float ax = ANCHOR[a][0], ay = ANCHOR[a][1], mx = (float)MAST_X + (a == 1 ? 1.5f : -1.5f) + 0.5f,
              my = (float)ATT_Y[hgt], amp = en_wire_amp[i], j = 0.0f;
        uint16_t c = amp > 0.05f ? mix(wire, pc_col(en_wire_pc[i]), q16(0.35f + amp)) : wire;
        if (a == 2)
            continue;
        if (amp > 0.05f)
            j = shake * amp * fm_sinf((float)(en_now_ms % 100000u) * 0.05f + (float)i * 1.7f);
        rod(mx, my, (mx + ax) * 0.5f + j, (my + ay) * 0.5f + 1.5f, 0.5f, c);
        rod((mx + ax) * 0.5f + j, (my + ay) * 0.5f + 1.5f, ax, ay, 0.5f, c);
        if (amp > 0.3f)
            glow((mx + ax) * 0.5f, (my + ay) * 0.5f, 6.0f, pc_col(en_wire_pc[i]), (amp - 0.3f) * 0.6f);
    }
    for (i = 0; i < 2; i++)                      /* the anchors' blocks */
        cv_rect(ANCHOR[i][0] - 2, ANCHOR[i][1] - 1, 5, 3, steel);
    {                                            /* the cups: three on arms, turning with the wind */
        float cx = (float)MAST_X + 0.5f, cy = (float)MAST_TOP + 4.0f;
        int k, pass;
        rod(cx, cy, cx, (float)MAST_TOP + 8.0f, 0.7f, steel);
        for (pass = 0; pass < 2; pass++)         /* (the far cups first) */
            for (k = 0; k < 3; k++) {
                float a = (en_rot + (float)k / 3.0f) * FM_TWO_PI, x = cx + 8.0f * fm_cosf(a), z = fm_sinf(a);
                if ((z < 0.0f) != (pass == 0))
                    continue;
                rod(cx, cy, x, cy + z * 1.2f, 0.4f, steel);
                disc(x, cy + z * 1.2f, 1.8f + 0.4f * z, mix(steel, RGB(240, 240, 236), q16(0.4f + 0.4f * z)));
            }
    }
    {                                            /* the vane: an arrow turning to point into the wind, a cockerel's tail */
        float cx = (float)MAST_X + 0.5f, cy = (float)MAST_TOP - 6.0f, a = en_dir * (FM_PI / 180.0f),
              ex = fm_sinf(a), ez = fm_cosf(a), L = 11.0f;
        float hx = cx + ex * L, hy = cy - ez * 1.5f, tx = cx - ex * L, ty = cy + ez * 1.5f;
        uint16_t c = mix(RGB(70, 60, 40), RGB(200, 150, 80), q16(1.0f - night * 0.7f));
        rod(cx, cy + 1.0f, cx, (float)MAST_TOP + 4.0f, 0.6f, steel);
        rod(tx, ty, hx, hy, 0.6f, c);
        disc(hx, hy, 1.4f, c);                   /* the point */
        rod(tx, ty, tx - ex * 2.0f, ty - 4.5f, 0.9f, c);   /* the tail's fin */
        rod(tx, ty, tx + ex * 1.5f, ty - 4.0f, 0.9f, c);
    }
}

/* the rain: streaks slanting with the wind */
static void draw_rain(uint32_t now)
{
    int n = (int)(en_rain * 110.0f), k;
    float slant = fm_sinf(en_dir * (FM_PI / 180.0f)) * (0.2f + 0.9f * en_wind);
    for (k = 0; k < n; k++) {
        uint32_t h = en_hash(0x5241494Eu, (uint32_t)k);
        uint32_t per = 500u + (h >> 22) % 300u;
        float p = (float)((now + (h >> 4)) % per) / (float)per, x0 = (float)(h % 280u) - 20.0f,
              y = p * (float)(MAIN_H + 10) - 10.0f, x = x0 - slant * y;
        int j;
        for (j = 0; j < 5; j++)
            px_blend((int32_t)(x + slant * (float)j), (int32_t)y - j, RGB(200, 210, 222), (uint32_t)(6 - j));
    }
}

/* the dial: N up; the arrow flies downwind from where the wind blows; the outer arc the wind's strength (Beaufort);
 * the chord's sector marked on the rim */
static void draw_dial(float hr)
{
    float cx = (float)DIAL_X + 0.5f, cy = (float)DIAL_Y + 0.5f, r = (float)DIAL_R, a, s, c;
    int k;
    char t[8];
    (void)hr;
    disc(cx, cy, r + 2.0f, RGB(40, 34, 28));
    disc(cx, cy, r, RGB(232, 224, 204));
    disc(cx, cy, r - 1.2f, RGB(244, 238, 222));
    a = (float)en_sector * (FM_TWO_PI / 8.0f);   /* the chord's sector: a soft wedge */
    for (k = -5; k <= 5; k++) {
        float b = a + (float)k * 0.07f;
        rod(cx + fm_sinf(b) * (r - 8.0f), cy - fm_cosf(b) * (r - 8.0f), cx + fm_sinf(b) * (r - 2.0f),
            cy - fm_cosf(b) * (r - 2.0f), 0.6f, mix(RGB(244, 238, 222), K_SOFT, 9));
    }
    for (k = 0; k < 16; k++) {                   /* the points */
        float b = (float)k * (FM_TWO_PI / 16.0f), l = (k & 3) == 0 ? 5.0f : (k & 1) == 0 ? 3.0f : 1.6f;
        rod(cx + fm_sinf(b) * (r - 1.5f), cy - fm_cosf(b) * (r - 1.5f), cx + fm_sinf(b) * (r - 1.5f - l),
            cy - fm_cosf(b) * (r - 1.5f - l), 0.45f, RGB(90, 80, 66));
    }
    text_c(DIAL_X + 1, DIAL_Y - DIAL_R + 3, &FONT_XS, "N", RGB(150, 60, 40));
    /* the wind's strength: an arc round the outside, Force 0..12 */
    s = fm_clampf((float)en_beaufort / 12.0f, 0.0f, 1.0f);
    for (k = 0; k <= 48; k++) {
        float b = -2.3f + 4.6f * (float)k / 48.0f;
        uint16_t col = (float)k / 48.0f <= s ? mix(K_SOFT, K_ACC, q16(s)) : RGB(70, 64, 56);
        disc(cx + fm_sinf(b) * (r + 5.0f), cy - fm_cosf(b) * (r + 5.0f), 1.0f, col);
    }
    /* the arrow: its tail at the rim the wind comes from, its head downwind */
    a = en_dir * (FM_PI / 180.0f);
    s = fm_sinf(a);
    c = fm_cosf(a);
    {
        float tx = cx + s * (r - 6.0f), ty = cy - c * (r - 6.0f), hx = cx - s * (r - 7.0f), hy = cy + c * (r - 7.0f);
        uint16_t col = RGB(40, 44, 56);
        rod(tx, ty, hx, hy, 0.8f, col);
        rod(hx, hy, hx + s * 5.0f + c * 3.0f, hy - c * 5.0f + s * 3.0f, 0.8f, col);
        rod(hx, hy, hx + s * 5.0f - c * 3.0f, hy - c * 5.0f - s * 3.0f, 0.8f, col);
        rod(tx, ty, tx + c * 3.0f, ty + s * 3.0f, 0.7f, RGB(180, 70, 50));   /* the feathers */
        rod(tx, ty, tx - c * 3.0f, ty - s * 3.0f, 0.7f, RGB(180, 70, 50));
    }
    disc(cx, cy, 2.0f, RGB(60, 54, 46));
    t[0] = 'F';
    cat_u(t + 1, en_beaufort);
    text_c(DIAL_X + 1, DIAL_Y + 7, &FONT_XS, t, RGB(90, 80, 66));
}

static void draw_info(float hr)                  /* along the bottom: the key, the part of the day; the glass, the hour */
{
    char t[40], *e;
    int32_t w;
    int hh = (int)hr, mm = (int)((hr - (float)hh) * 60.0f);
    uint16_t c = RGB(214, 220, 226);
    e = cat_s(t, EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    e = cat_s(e, " ");
    e = cat_s(e, en_style_mode(proj.style));
    e = cat_s(e, "  ");
    cat_s(e, en_phase_name(en_phase, en_gale));
    cv_rect(0, MAIN_H - 13, 240, 13, RGB(12, 18, 26));
    cv_text(5, MAIN_H - 15, &FONT_XS, t, c);
    e = cat_u(t, (uint32_t)(en_press + 0.5f));
    e = cat_s(e, en_trend < -0.8f ? " falling  " : en_trend > 0.8f ? " rising  " : " steady  ");
    *e++ = (char)('0' + hh / 10);
    *e++ = (char)('0' + hh % 10);
    *e++ = ':';
    *e++ = (char)('0' + mm / 10);
    *e++ = (char)('0' + mm % 10);
    *e = 0;
    w = text_w(&FONT_XS, t);
    cv_text(235 - w, MAIN_H - 15, &FONT_XS, t, mix(c, K_ACC, 8));
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms;
    float hr = hour_now(), cloud = fm_clampf(0.15f + 0.8f * en_rain + (en_phase == PH_FRONT ? 0.3f * en_dp : 0.0f) +
                                                 (en_phase == PH_GALE ? 0.35f : 0.0f), 0.0f, 1.0f);
    en_world_get(&uw);
    draw_sky(now, hr, cloud);
    draw_sea(now, hr);
    draw_land(hr);
    draw_hut(now, hr, cloud);
    draw_mast(hr);
    draw_rain(now);
    draw_dial(hr);
    draw_info(hr);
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
    case B_HOME: L("THE WEATHER"); L("WIND, GUSTS, FRONTS, DAY"); break;
    case B_ENV: L("THE SOUND"); L("TONE, BREATH, WHIRR, ROOM"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, PINGS,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("WIRES, BUOY, STATION,"); L(" WEATHER"); L("HOME GOES BACK"); break;
    case B_EDIT: L("ON TO THE NEXT"); L("PART OF THE DAY"); break;
    case B_REC: L("HOLDS THE WEATHER"); L("AS IT IS"); L("AGAIN: IT GOES ON"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY STATION"); L("KEEP HOLDING: THIS"); L(" STATION'S KNOBS BACK"); L(" TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE STATION"); L("ALGORITHM: WEATHER"); L("KEYS: HUM A WIRE"); break;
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
        text_c(120, 44 + k * 20, &FONT_S, l[k] + (l[k][0] == ' '), K_TEXT);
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


/* the lights: the page's button, PLAY, REC while the weather is held; the chord's notes on the keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = en_chord_pcs();
    b |= 1u << VIEW_BTN[ui.view];
    if (en_playing)
        b |= 1u << B_PLAY;
    if (en_held)
        b |= 1u << B_REC;
    if (proj.leds && en_playing)
        for (i = 0; i < NKEYS; i++)
            if (pcs >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k | ui.keys);
}

/* AUTOSAVE (the flash wears, and a write can glitch the sound): the settings once the knobs have rested 10 s, at
 * most every 5 minutes; the world at most hourly. Both at a lull (en_lull: no chord change under way, the
 * teleprinter still, the buoy quiet a while and not about to ping, the vane not creaking), or resting. SAVE saves
 * at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static void autosave(void)
{
    uint32_t now = plat_ms(), since = now - ui.saved_t;
    int want;
    if (ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_REST || !en_lull())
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
 * knob as it turns; a help card as it comes up; the station as it changes; playing and resting; what a button did
 * (say). WHERE is the whole screen in two: the page and the header, then the station and its weather. */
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
    sp_cat(". Station ");
    sp_cat(en_style_name(proj.style));
    sp_cat(sp_tp.playing ? ", playing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}

static const char *const POINT_WORDS[16] = {"north", "north northeast", "northeast", "east northeast", "east",
                                            "east southeast", "southeast", "south southeast", "south",
                                            "south southwest", "southwest", "west southwest", "west",
                                            "west northwest", "northwest", "north northwest"};
static void sp_record(void)                      /* WHERE's second part: the station, the chord, the weather, the glass */
{
    char t[40];
    int d = ((int)(en_dir + 11.25f) / 22) % 16;
    float hr = hour_now();
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_mode(proj.style));
    sp_cat(" on ");
    sp_cat(EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    sp_cat(". Chord ");
    en_chord_words(t);
    sp_cat(t);
    sp_cat(". ");
    {                                            /* (the phase as a sentence: its first letter big) */
        const char *p = en_phase_name(en_phase, en_gale);
        char *q = t;
        *q++ = (char)(p[0] >= 'a' && p[0] <= 'z' ? p[0] - 32 : p[0]);
        cat_s(q, p + 1);
    }
    sp_cat(t);
    if (en_held)
        sp_cat(", held");
    sp_cat(". Wind force ");
    sp_int(en_beaufort);
    sp_cat(" from the ");
    sp_cat(POINT_WORDS[d]);
    sp_cat(". Glass ");
    sp_int((uint32_t)(en_press + 0.5f));
    sp_cat(en_trend < -0.8f ? ", falling" : en_trend > 0.8f ? ", rising" : ", steady");
    sp_cat(". ");
    sp_int((uint32_t)hr);
    sp_cat(" o'clock");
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
    sp_cat("WEATHERVANE ");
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
/* every page, knob value, help card, station and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0}, {"WEATHER", "HELD"},
                                         {"WEATHER", "GOES ON"},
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
    for (x = 0; x < NSTYLES * 2; x++) {          /* WHERE: every station, playing, resting, unsaved */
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
        en_param_text(P_MWEATHER, x, o);
        msg_text("WEATHER", o, t);
        sp_print("MSG", t);
    }
    for (x = 0; x < PH_N; x++) {                 /* EDIT: on to each part of the day (and the gale's three) */
        char o[20];
        caps(o, en_phase_name(x, x == PH_GALE ? 0.1f : 0.0f), sizeof o);
        msg_text("ON TO", o, t);
        sp_print("MSG", t);
        if (x == PH_GALE) {
            caps(o, en_phase_name(x, 0.4f), sizeof o);
            msg_text("ON TO", o, t);
            sp_print("MSG", t);
            caps(o, en_phase_name(x, 0.9f), sizeof o);
            msg_text("ON TO", o, t);
            sp_print("MSG", t);
        }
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

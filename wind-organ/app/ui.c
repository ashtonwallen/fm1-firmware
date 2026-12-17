/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WIND ORGAN: ashtonwallen, 2026 */
/* WIND ORGAN's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE and GLASS HARP: its knobs,
 * help cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the host simulator
 * includes it too.
 *
 *   PLAY           playing / resting                 EDIT   a big set rolls in
 *   PRESETS        the preset (each kept as left)    ALGORITHM     the waves' level (the mix's Waves)
 *   HOME ENV GLO   the pages: Sea, Pipes, Setup      FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           blow the pipe nearest the note, while held
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_SEA, V_PIPES, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Sea", "Pipes", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_SWELL, P_BREEZE, P_PACE, P_WEATHER},
    {P_BREATH, P_TONE, P_REACH, P_ROOM},
    {P_WIDTH, P_GULLS, P_TOUCH, K_LEDS},
    {P_MPIPES, P_MWAVES, P_MWIND, P_MAIR},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Swell", "Breeze", "Pace", "Weather"},
    {"Breath", "Tone", "Reach", "Room"},
    {"Width", "Gulls", "Touch", "Lights"},
    {"Pipes", "Waves", "Wind", "Air"},
};

/* the screen's colours: deep water, pale stone, sea light */
#define K_BG RGB(8, 14, 20)
#define K_PANEL RGB(24, 38, 48)
#define K_LINE RGB(40, 60, 72)
#define K_DIM RGB(120, 140, 150)
#define K_TEXT RGB(234, 232, 222)
#define K_ACC RGB(222, 206, 160)
#define K_SOFT RGB(130, 206, 214)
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
    say_as("WIND ORGAN", en_style_name(proj.style), 0);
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
        en_set_in();
        say("A SET", "ROLLS IN");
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

/* MIDI in (USB and the TRS jack): notes blow pipes too, for as long as they are held */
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
    for (i = 0; i < NKEYS; i++)                  /* a key: a pipe blown while held (key 0 is F3) */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: the waves' level, from any page */
        char t[12];
        turn(EN_ALGO, P_MWAVES, e);
        en_param_text(P_MWAVES, proj.par[P_MWAVES], t);
        if (ui.view == V_MIX) {
            ui.touched = 1;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("WAVES", t);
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
/* three bands: the header (28 px), the sea and the steps (144), the knobs (68) */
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
        chord_name(t);                           /* the chord the pipes are tuned to */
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

static float smooth_ui(float x)
{
    x = fm_clampf(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}
static const char *tide_word(int t)              /* minutes from high water */
{
    int h = (int)EN_TIDE_MIN / 2;
    if (t < 45 || t > (int)EN_TIDE_MIN - 45)
        return "high water";
    if (t > h - 45 && t < h + 45)
        return "low water";
    return t < h ? "falling" : "rising";
}

/* ---- the scene: the sky over the sea, the swell rolling in to the stone steps, the wash running up them and
 * sucking back; the pipes' mouths in the top step, glowing in their notes' colours as they breathe (the deep pipe
 * at the left, the highest at the right); the small pipes along its edge, which the wind plays; gulls far off */
#define HZ 50                                    /* the horizon */
#define STEP_TOP 112                             /* the top step's edge: its stone below, to the bottom */
#define MOUTH_Y 119                              /* the mouths' slots */
#define WHIS_Y 114                               /* the small pipes, along the edge */
static en_world_t uw;
static const int16_t STEP_Y[4] = {84, 92, 101, 112};   /* the steps' far edges, the lowest step first */

/* each preset's light: the sky at the top and the horizon, the sea far and near; its sun (1) or moon (2) */
static const uint16_t SKY[EN_NSTYLES][4] = {
    {RGB(92, 124, 160), RGB(196, 206, 210), RGB(96, 130, 150), RGB(36, 66, 82)},     /* Salt Lung: afternoon */
    {RGB(52, 60, 72), RGB(130, 136, 140), RGB(70, 84, 92), RGB(28, 38, 44)},         /* Breakwater: slate */
    {RGB(84, 92, 100), RGB(170, 172, 168), RGB(86, 100, 104), RGB(34, 46, 50)},      /* Riprap: overcast */
    {RGB(120, 150, 186), RGB(226, 226, 214), RGB(110, 140, 160), RGB(38, 70, 88)},   /* Groundswell: wide and pale */
    {RGB(150, 160, 186), RGB(236, 222, 206), RGB(150, 166, 176), RGB(66, 92, 106)},  /* Neap: a hazy morning */
    {RGB(70, 62, 96), RGB(232, 150, 96), RGB(120, 92, 96), RGB(34, 34, 50)},         /* Cormorant: copper evening */
    {RGB(60, 120, 196), RGB(190, 220, 236), RGB(40, 110, 150), RGB(18, 58, 88)},     /* Blowhole: scoured blue */
    {RGB(10, 14, 34), RGB(40, 52, 84), RGB(22, 32, 52), RGB(8, 12, 24)},             /* Mooring Ring: night */
    {RGB(40, 52, 54), RGB(110, 124, 118), RGB(46, 64, 62), RGB(16, 26, 26)},         /* Undertow: dark green-grey */
    {RGB(140, 170, 206), RGB(250, 226, 190), RGB(120, 156, 170), RGB(48, 82, 94)},   /* Slipway: early */
    {RGB(80, 150, 220), RGB(220, 236, 244), RGB(50, 130, 170), RGB(22, 72, 98)},     /* Spume: bright, windy */
    {RGB(70, 96, 100), RGB(210, 190, 140), RGB(70, 104, 100), RGB(26, 48, 46)},      /* Bladderwrack: green-gold */
    {RGB(40, 100, 180), RGB(200, 224, 240), RGB(30, 90, 140), RGB(12, 48, 82)},      /* Long Fetch: open water */
};
static const uint8_t ORB[EN_NSTYLES] = {0, 0, 0, 0, 1, 1, 0, 2, 0, 1, 0, 1, 0};

static uint16_t pc_col(int pc)                   /* a note's light: by its place in the octave, warm to cool */
{
    static const uint16_t C[12] = {
        RGB(255, 196, 120), RGB(255, 170, 120), RGB(250, 214, 140), RGB(236, 226, 150), RGB(200, 232, 160),
        RGB(160, 232, 190), RGB(130, 224, 220), RGB(140, 200, 250), RGB(170, 180, 255), RGB(200, 170, 250),
        RGB(236, 170, 220), RGB(255, 180, 170)};
    return C[(pc % 12 + 12) % 12];
}
static int note_pc(int cents_over_tonic) { return en_cents_pc(en_style_tonic(proj.style) * 100 + cents_over_tonic); }

/* a translucent band, a row at a time */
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

static float water_y(void) { return 96.0f - 13.0f * en_tide; }   /* the sea's edge on the steps: high water, higher */

static void draw_sky(uint32_t now)
{
    int st = proj.style % EN_NSTYLES, k;
    float grey = fm_clampf(en_sea * 0.45f + (en_sea > 0.8f ? 0.25f : 0.0f), 0.0f, 0.7f);
    uint16_t top = mix(SKY[st][0], RGB(78, 84, 92), q16(grey)), hor = mix(SKY[st][1], RGB(150, 154, 156), q16(grey));
    int32_t y;
    for (y = 0; y < HZ; y++)
        cv_rect(0, y, 240, 1, mix(top, hor, y * 16 / HZ));
    if (ORB[st] == 1) {                          /* a low sun, through the haze */
        glow(172.0f, (float)HZ - 8.0f, 26.0f, RGB(255, 236, 190), 0.55f * (1.0f - grey));
        disc(172.0f, (float)HZ - 8.0f, 4.5f, mix(RGB(255, 240, 210), hor, q16(grey)));
    } else if (ORB[st] == 2) {                   /* the moon */
        glow(186.0f, 14.0f, 18.0f, RGB(200, 210, 240), 0.35f);
        disc(186.0f, 14.0f, 4.0f, RGB(230, 232, 240));
        for (k = 0; k < 24; k++) {               /* stars */
            uint32_t h = en_hash(0x53544152u, (uint32_t)k);
            px_blend((int32_t)(h % 240u), (int32_t)((h >> 9) % (uint32_t)(HZ - 4)), RGB(220, 226, 255),
                     (uint32_t)(4u + (h >> 20) % 8u + ((now / 700u + h) & 3u)));
        }
    }
    /* clouds, drifting with the wind: soft bands, more and greyer as the sea gets up */
    {
        int n = 3 + (int)(en_sea * 4.0f);
        uint16_t cc = ORB[st] == 2 ? RGB(60, 70, 96) : mix(RGB(240, 242, 244), RGB(120, 126, 134), q16(grey * 1.2f));
        for (k = 0; k < n; k++) {
            uint32_t h = en_hash(0x434C4F44u + (uint32_t)st, (uint32_t)k);
            float sp = (0.6f + 0.8f * (float)(h & 255u) / 255.0f) * (0.4f + 1.6f * en_wind);
            int32_t w = 34 + (int32_t)(h >> 8) % 40, cy = 5 + (int32_t)((h >> 16) % (uint32_t)(HZ - 16));
            int32_t cx = (int32_t)((float)((h >> 4) % 400u) + (float)(now % 4000000u) * 0.001f * sp) % 330 - 50;
            int32_t r;
            for (r = 0; r < 6; r++) {
                int32_t in = r < 3 ? (3 - r) * 5 : (r - 2) * 4;
                band(cx + in, cx + w - in, cy + r, cc, (uint32_t)(r == 0 || r == 5 ? 3 : 6));
            }
        }
    }
}

/* the sea: far to near, the swell's crests coming in with the waves' rhythm (the nearest reaches the steps as the
 * wave's crest does), glints under a sun or the moon */
static void draw_sea(uint32_t now)
{
    int st = proj.style % EN_NSTYLES, k;
    float wy = water_y(), f = en_wave_ph + 0.67f, grey = en_sea * 0.35f;
    uint16_t far = mix(SKY[st][2], RGB(96, 104, 108), q16(grey)), nearc = mix(SKY[st][3], RGB(40, 46, 50), q16(grey));
    int32_t y, x;
    f -= (float)(int)f;
    for (y = HZ; y < (int32_t)wy + 1; y++)
        cv_rect(0, y, 240, 1, mix(far, nearc, (y - HZ) * 16 / ((int32_t)wy + 1 - HZ)));
    cv_rect(0, HZ, 240, 1, mix(far, SKY[st][1], 8));   /* the horizon's line of light */
    for (k = 0; k < 6; k++) {                    /* the crests, far to near */
        float p = ((float)k + f) / 6.0f, cy = (float)HZ + (wy - (float)HZ) * fm_powf(p, 1.6f);
        float sz = k == 5 ? en_wave_size : 0.3f + 0.6f * en_sea, th = 0.6f + 2.4f * p;
        uint16_t hi = mix(nearc, RGB(236, 244, 246), q16(0.25f + 0.55f * sz));
        for (x = 0; x < 240; x += 1) {
            float fx = (float)x, dy = fm_sinf(fx * (0.045f + 0.02f * (float)k) + (float)k * 1.7f + p * 5.0f) * p * 1.6f;
            float m = fm_sinf(fx * 0.031f + (float)k * 2.9f) + 0.6f * fm_sinf(fx * 0.083f - (float)k * 1.3f);
            int32_t yy = (int32_t)(cy + dy);
            int32_t t;
            if (yy >= (int32_t)wy || m < 0.3f - 0.9f * sz)
                continue;
            m = fm_minf((m - 0.3f + 0.9f * sz) * 2.0f, 1.0f);
            for (t = 0; t < (int32_t)th + 1; t++)
                px_blend(x, yy - t, t == 0 ? hi : mix(hi, nearc, 8), (uint32_t)(m * (t == 0 ? 4.0f + 11.0f * p * sz : 5.0f * p)));
            px_blend(x, yy + 1, RGB(10, 20, 26), (uint32_t)(m * 5.0f * p));   /* the trough's shadow */
        }
    }
    if (ORB[st]) {                               /* the glitter path under the sun or the moon */
        int32_t gx = ORB[st] == 1 ? 172 : 186;
        for (k = 0; k < 40; k++) {
            uint32_t h = en_hash(0x474C4954u + now / 160u, (uint32_t)k);
            int32_t yy = HZ + 1 + (int32_t)((h >> 8) % (uint32_t)((int32_t)wy - HZ - 2));
            int32_t xx = gx + (int32_t)((h % 41u) - 20u) * (yy - HZ + 6) / 20;
            px_blend(xx, yy, ORB[st] == 1 ? RGB(255, 236, 196) : RGB(210, 220, 250), (uint32_t)(4u + (h >> 24) % 9u));
        }
    }
}

/* the steps: pale stone, darker and wet near the water; the wash running up them as a wave arrives, foam at its
 * edge, the water sucking back and leaving the stone dark */
static float wash_at(float ph)
{
    return ph < 0.33f ? smooth_ui((ph - 0.12f) / 0.21f) : 1.0f - smooth_ui((ph - 0.33f) / 0.42f);
}
static void draw_steps(uint32_t now)
{
    int st = proj.style % EN_NSTYLES, s;
    float wy = water_y(), reach = en_wave_size * (6.0f + 12.0f * en_tide), w = wash_at(en_wave_ph);
    float edge = wy + reach * w;
    uint16_t stone = RGB(198, 190, 172), dusk = SKY[st][3], night = ORB[st] == 2 ? 12 : 0;
    int32_t y, x;
    stone = mix(stone, RGB(70, 76, 92), (int)night);
    for (s = 0; s < 4; s++) {
        int32_t y0 = STEP_Y[s], y1 = s < 3 ? STEP_Y[s + 1] : MAIN_H;
        uint16_t c = mix(stone, mix(RGB(120, 118, 110), dusk, 6), 8 - s * 3 + (s == 3 ? 1 : 0));
        for (y = y0; y < y1; y++) {
            uint16_t cc = mix(c, RGB(232, 226, 210), s == 3 ? 0 : 3 - (y - y0) * 3 / (y1 - y0));
            if (y < (int32_t)wy) {               /* under the water */
                cv_rect(0, y, 240, 1, mix(cc, SKY[st][3], 12));
                continue;
            }
            cv_rect(0, y, 240, 1, cc);
        }
        for (x = (s * 19) % 37; x < 240; x += 37 + s * 6)   /* the joints between the blocks */
            for (y = y0 + 1; y < y1 && y < y0 + (s == 3 ? 5 : 12); y++)
                px_blend(x, y, RGB(60, 56, 50), y < (int32_t)wy ? 3u : 6u);
        if (y0 >= (int32_t)wy) {                 /* the nosing's light and the shadow under it */
            cv_rect(0, y0, 240, 1, mix(c, RGB(250, 246, 236), 6));
            if (s > 0)
                cv_rect(0, y0 - 1, 240, 1, mix(c, RGB(20, 24, 30), 9));
        }
    }
    /* the water's edge at rest, a ripple of light along it */
    for (x = 0; x < 240; x++) {
        float d = fm_sinf((float)x * 0.09f + (float)(now % 100000u) * 0.0016f) * 0.8f;
        px_blend(x, (int32_t)(wy + d), RGB(220, 232, 236), 7u);
    }
    /* the wash: water over the stone up to its edge (lace along it, running the wave's way), the wet stone behind */
    if (en_wave_size > 0.02f) {
        float wet = wy + reach;                  /* the highest it got */
        for (y = (int32_t)wy; y < (int32_t)wet && y < STEP_TOP + 6; y++) {
            if ((float)y < edge)
                band(0, 240, y, mix(SKY[st][3], RGB(170, 196, 200), 5), 9u);
            else if (en_wave_ph > 0.33f)
                band(0, 240, y, RGB(60, 60, 58), (uint32_t)(4.0f * (1.0f - en_wave_ph)));
        }
        if (w > 0.03f)
            for (x = 0; x < 240; x++) {
                float run = (float)x * 0.11f - (float)en_wave_dir * (float)(now % 100000u) * 0.004f;
                float d = fm_sinf(run) * 1.4f + fm_sinf(run * 2.3f + 1.0f) * 0.9f;
                int32_t yy = (int32_t)(edge + d);
                uint32_t a = (uint32_t)(5.0f + 10.0f * w * fm_minf(en_wave_size, 1.0f));
                px_blend(x, yy, RGB(246, 250, 250), a);
                px_blend(x, yy - 1, RGB(230, 240, 242), a / 2u);
                if ((x * 7 + (int32_t)(now / 90u)) % 13 == 0)   /* foam flecks behind it */
                    px_blend(x, yy - 2 - (x % 3), RGB(240, 246, 246), a / 2u);
            }
    }
}

/* the mouths: a slot each in the top step, glowing in its note's colour as it breathes, a breath of mist rising */
static int32_t mouth_x(int k) { return 14 + k * 212 / (EN_NMOUTH - 1); }
static int32_t whis_x(int k) { return 38 + k * 164 / (EN_NWHIS - 1); }
static void draw_mouths(uint32_t now)
{
    int k, i;
    for (k = 0; k < EN_NMOUTH; k++) {
        float a = fm_clampf(en_mouth_amp[k], 0.0f, 1.0f);
        int32_t x = mouth_x(k), w = k == 0 ? 16 : 12 - k / 3;
        uint16_t pc = pc_col(note_pc(en_mouth_cents[k]));
        if (a > 0.03f)
            glow((float)x, (float)MOUTH_Y + 2.0f, 8.0f + 12.0f * a, pc, 0.9f * a);
        cv_round(x - w / 2, MOUTH_Y, w, 6, 2, RGB(36, 32, 30));
        cv_rect(x - w / 2 + 1, MOUTH_Y + 4, w - 2, 1, RGB(150, 144, 130));
        if (a > 0.03f) {
            cv_round(x - w / 2 + 1, MOUTH_Y + 1, w - 2, 4, 1, mix(RGB(60, 50, 44), pc, q16(0.5f + 0.5f * a)));
            for (i = 0; i < 3; i++) {            /* the breath rising */
                float age = (float)((now / 10u + (uint32_t)(i * 60 + k * 23)) % 180u) / 180.0f;
                float mx = (float)x + fm_sinf(age * 6.0f + (float)(k + i)) * 2.5f, my = (float)MOUTH_Y - age * 22.0f;
                glow(mx, my, 3.0f + 4.0f * age, mix(RGB(250, 250, 250), pc, 5), a * (1.0f - age) * 0.6f);
            }
        }
    }
    for (k = 0; k < EN_NWHIS; k++) {             /* the small pipes along the edge */
        float a = fm_clampf(en_whis_amp[k], 0.0f, 1.0f);
        int32_t x = whis_x(k);
        uint16_t pc = pc_col(note_pc(en_whis_cents[k]));
        if (a > 0.03f)
            glow((float)x, (float)WHIS_Y + 1.0f, 5.0f + 8.0f * a, pc, 0.9f * a);
        disc((float)x + 0.5f, (float)WHIS_Y + 1.0f, 1.6f, a > 0.03f ? mix(RGB(50, 44, 40), pc, q16(a)) : RGB(46, 42, 38));
    }
}

static void draw_gull(uint32_t now)              /* a gull far off as it calls, drifting on the wind */
{
    uint32_t age;
    float x, y, fl;
    uint16_t c = ORB[proj.style % EN_NSTYLES] == 2 ? RGB(170, 176, 200) : RGB(60, 64, 72);
    if (!en_gull_ms || (int32_t)(now - en_gull_ms) < 0)
        return;
    age = now - en_gull_ms;
    if (age > 8000u)
        return;
    x = 120.0f + en_gull_x * 80.0f + (float)age * 0.004f * (0.5f + en_wind);
    y = 16.0f + fm_sinf((float)age * 0.0011f) * 3.0f;
    fl = fm_sinf((float)age * 0.012f) * 1.8f;
    rod(x - 5.0f, y - 1.0f + fl, x, y + 1.0f, 0.5f, c);
    rod(x, y + 1.0f, x + 5.0f, y - 1.0f + fl, 0.5f, c);
}

static void draw_info(void)                      /* on the stone: the set; the sea and the tide */
{
    char t[40], *e;
    int32_t w;
    uint16_t c = ORB[proj.style % EN_NSTYLES] == 2 ? RGB(176, 184, 206) : RGB(120, 110, 96);
    e = cat_s(t, EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    e = cat_s(e, " ");
    cat_s(e, en_style_scale(proj.style));
    cv_text(6, MAIN_H - 13, &FONT_XS, t, c);
    e = cat_s(t, en_sea_word(en_sea));
    e = cat_s(e, "  ");
    cat_s(e, tide_word(uw.tide));
    w = text_w(&FONT_XS, t);
    cv_text(234 - w, MAIN_H - 13, &FONT_XS, t, c);
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms;
    en_world_get(&uw);
    draw_sky(now);
    draw_gull(now);
    draw_sea(now);
    draw_steps(now);
    draw_mouths(now);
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
    case B_HOME: L("THE SEA"); L("SWELL, BREEZE, PACE,"); L(" WEATHER"); break;
    case B_ENV: L("THE PIPES"); L("BREATH, TONE, REACH, ROOM"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, GULLS,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("PIPES, WAVES, WIND, AIR"); L("HOME GOES BACK"); break;
    case B_EDIT: L("A BIG SET ROLLS IN"); L("THE PIPES SOUND FULL"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PRESET"); L("KEEP HOLDING: THIS PRESET'S"); L(" KNOBS BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE PRESET"); L("ALGORITHM: WAVES"); L("KEYS: BLOW A PIPE"); break;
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


/* the lights: the page's button, PLAY; the notes of the set on the keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = 0;
    int g;
    for (g = 0; g < EN_NWHIS; g++)
        pcs |= 1u << note_pc(en_whis_cents[g]);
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
 * most every 5 minutes; the world at most hourly. Both at a lull: no pipe sounding, or resting. SAVE saves at
 * once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static int lull(void)
{
    if (!en_playing)
        return 1;
    return en_voices == 0 && en_now_ms - en_quiet_ms < 200u;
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

static void sp_record(void)                      /* WHERE's second part: the preset, its set, the chord, the sea, the tide */
{
    sp_n = 0;
    sp_buf[0] = 0;
    en_world_get(&uw);
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_scale(proj.style));
    sp_cat(" on ");
    sp_cat(EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    sp_cat(". Chord ");
    sp_cat(EN_NOTE_NAME[en_chord_pc % 12]);
    sp_cat(en_chord_q == 1 ? " minor" : en_chord_q == 2 ? " sus" : en_chord_q == 3 ? " augmented" : "");
    sp_cat(". Sea ");
    sp_cat(en_sea_word(en_sea));
    sp_cat(", wind ");
    sp_int((uint32_t)(en_wind * 100.0f + 0.5f));
    sp_cat(" percent, ");
    sp_cat(tide_word(uw.tide));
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
    sp_cat("WIND ORGAN ");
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
                                         {"A SET", "ROLLS IN"}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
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
        en_param_text(P_MWAVES, x, o);
        msg_text("WAVES", o, t);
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


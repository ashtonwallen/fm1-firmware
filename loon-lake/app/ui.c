/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LOON LAKE: ashtonwallen, 2026 */
/* LOON LAKE's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE and GLASS HARP: its knobs, help
 * cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the host simulator
 * includes it too.
 *
 *   PLAY           playing / resting                 EDIT   a loon calls now (and the far one answers)
 *   PRESETS        the lake (each kept as left)      ALGORITHM     the water's level (the mix's Water)
 *   HOME ENV GLO   the pages: Lake, Air, Setup       FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           a loon wails the set's note nearest the key, while held; the far loon answers
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the lake's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_LAKE, V_AIR, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Lake", "Air", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_CALLS, P_CHORUS, P_BREEZE, P_PACE},
    {P_SPACE, P_ECHO, P_TONE, P_WIDTH},
    {P_NIGHT, P_EVENTS, P_TOUCH, K_LEDS},
    {P_MWATER, P_MLOONS, P_MFROGS, P_MDRONE},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Calls", "Chorus", "Breeze", "Pace"},
    {"Space", "Echo", "Tone", "Width"},
    {"Night", "Events", "Touch", "Lights"},
    {"Water", "Loons", "Frogs", "Drone"},
};

/* the screen's colours: a lake after sundown: deep blue, birch white, a lantern's amber */
#define K_BG RGB(6, 9, 18)
#define K_PANEL RGB(24, 32, 50)
#define K_LINE RGB(42, 52, 74)
#define K_DIM RGB(120, 132, 156)
#define K_TEXT RGB(232, 234, 236)
#define K_ACC RGB(236, 186, 108)
#define K_SOFT RGB(150, 196, 226)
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
static void set_style(int i)                    /* the lake playing kept as it is; lake i as it was left */
{
    project_style(i);
    project_apply();
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
    say_as("LOON LAKE", en_style_name(proj.style), 0);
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
        say("A LOON", "CALLS");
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

/* MIDI in (USB and the TRS jack): notes call the loon too, for as long as they are held */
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
    for (i = 0; i < NKEYS; i++)                  /* a key: a loon while held (key 0 is F3) */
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
        ui.reset_done = 1;                       /* held: the lake's knobs back to its recipe (not saved) */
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


/* the chord's name from its tones: Bm7, D6, A7sus, Cadd9, ... */
static void chord_name(char *t)
{
    int k, has[12] = {0}, r = en_chord_t[0];
    const char *ext = "";
    for (k = 1; k < en_chord_n && k < 4; k++)
        has[en_cents_pc(((en_chord_t[k] - r) % 1200 + 1200) % 1200 + 1200)]++;
    if (has[10])
        ext = "7";
    else if (has[9])
        ext = "6";
    else if (has[2])
        ext = has[4] ? "add9" : "9";
    else if (has[5] && has[3])
        ext = "11";
    else if (has[6])
        ext = "#11";
    t = cat_s(t, EN_NOTE_NAME[en_chord_pc % 12]);
    if (has[4])
        cat_s(t, ext);
    else if (has[3])
        cat_s(cat_s(t, "m"), ext);
    else
        cat_s(cat_s(t, ext[0] == 'a' ? "" : ext), "sus");
}

/* the header: the lake in a tag; on the right the battery, unsaved, the chord in a pill, resting */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_chord_pc << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 |
                                                   (uint32_t)en_chord_t[3] << 20 | (uint32_t)en_chord_t[1] << 4),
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
        chord_name(t);                           /* the drone's chord */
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

/* ---- the scene: the sky (its light following the night), stars, the moon, the far shore's treeline, the water with
 * the sky and the moon in it, the near loon (its head up and rings spreading as it calls), the far loon, reeds where
 * the peepers sing, and whatever this lake has: a canoe's bow, a dock, a campfire, a cliff, an island, ice, fireflies,
 * meteors, the Dipper */
#define HOR_Y 74                                 /* the far shore meets the water */
#define WAT_Y 76
static en_world_t uw;                            /* the world, as last read */

static uint16_t sky_at(int top, float light, int dawn, int st)
{
    static const uint16_t NIGHT[2] = {RGB(6, 8, 24), RGB(22, 30, 60)};
    static const uint16_t DUSK[2] = {RGB(44, 48, 104), RGB(238, 138, 84)};
    static const uint16_t DAWN[2] = {RGB(70, 86, 140), RGB(244, 178, 156)};
    uint16_t c = mix(NIGHT[top ? 0 : 1], dawn ? DAWN[top ? 0 : 1] : DUSK[top ? 0 : 1], q16(light / 0.6f));
    if (st == 1)                                 /* Ice-Out: colder */
        c = mix(c, RGB(120, 150, 190), 3);
    else if (st == 2 || st == 6)                 /* the warm, damp ones */
        c = mix(c, RGB(90, 110, 70), 2);
    return c;
}

static void draw_sky(uint32_t now, int st, int look)
{
    float x = (float)uw.clock / (float)EN_CYCLE, light = en_light, dark = fm_clampf(1.0f - light / 0.35f, 0.0f, 1.0f);
    int dawn = x > 0.5f, k;
    int32_t y;
    uint16_t top = sky_at(1, light, dawn, st), hor = sky_at(0, light, dawn, st);
    for (y = 0; y < HOR_Y; y++)
        cv_rect(0, y, 240, 1, mix(top, hor, y * y * 16 / (HOR_Y * HOR_Y)));
    if (light > 0.05f)                           /* the sun's glow, just under the horizon */
        glow(dawn ? 70.0f : 170.0f, (float)HOR_Y + 6.0f, 70.0f, dawn ? RGB(255, 200, 170) : RGB(255, 170, 90),
             light * 0.55f);
    if (dark > 0.02f) {                          /* the stars, coming out */
        uint32_t h = 0x53544152u + (uint32_t)st;
        for (k = 0; k < 70; k++) {
            int32_t sx, sy;
            float tw, a;
            h = en_hash(h, (uint32_t)k);
            sx = (int32_t)(h % 240u);
            sy = (int32_t)((h >> 9) % (uint32_t)(HOR_Y - 12));
            tw = 0.6f + 0.4f * fm_sinf((float)now * 0.0021f * (1.0f + (float)(h >> 20 & 7u) * 0.2f) + (float)k);
            a = dark * tw * (0.35f + 0.65f * (float)(h >> 24 & 255u) / 255.0f) * (1.0f - (float)sy / (float)HOR_Y * 0.6f);
            px_blend(sx, sy, RGB(236, 240, 255), (uint32_t)(a * 16.0f));
        }
        if (look & F_DIPPER) {                   /* the Big Dipper, plain to see */
            static const uint8_t D[7][2] = {{62, 14}, {82, 12}, {98, 18}, {112, 26}, {116, 42}, {140, 46}, {144, 30}};
            for (k = 0; k < 7; k++) {
                glow((float)D[k][0], (float)D[k][1], 3.5f, RGB(230, 236, 255), dark * 0.7f);
                disc((float)D[k][0], (float)D[k][1], 0.9f, mix(top, RGB(250, 252, 255), q16(dark)));
            }
        }
        if ((look & F_METEORS) && dark > 0.5f) { /* a shooting star every few seconds */
            uint32_t slot = now / 5200u, t = now % 5200u, h2 = en_hash(0x4D455445u, slot);
            if (t < 520u && (h2 & 3u)) {
                float p = (float)t / 520.0f, x0 = 30.0f + (float)(h2 >> 8 & 127u), y0 = 6.0f + (float)(h2 >> 16 & 15u);
                for (k = 0; k < 14; k++) {
                    float q = p - (float)k * 0.025f;
                    if (q < 0.0f)
                        break;
                    px_blend((int32_t)(x0 + q * 70.0f), (int32_t)(y0 + q * 26.0f), RGB(255, 255, 240),
                             (uint32_t)((1.0f - (float)k / 14.0f) * (1.0f - p) * 16.0f));
                }
            }
        }
    }
    if (en_moon > 0.01f && uw.moonrise) {        /* the moon, rising over the trees on the left, across */
        float p = ((float)uw.clock - (float)uw.moonrise) / 30000.0f, mx = 30.0f + p * 180.0f, my = (float)HOR_Y - 6.0f - en_moon * 50.0f;
        glow(mx, my, 22.0f, RGB(240, 236, 210), 0.35f * en_moon);
        disc(mx, my, 6.5f, RGB(246, 242, 222));
        disc(mx + 1.5f, my - 1.0f, 1.6f, RGB(222, 218, 200));
        disc(mx - 2.0f, my + 2.0f, 1.1f, RGB(226, 222, 204));
    }
}

/* the far shore: spruces, a jagged line; the island in the narrows; the cliff */
static int32_t shore_h(int32_t x, int st)
{
    uint32_t h = en_hash(0x54524545u + (uint32_t)st, (uint32_t)(x / 5));
    int32_t base = 5 + (int32_t)(h % 5u), tip = (int32_t)(h >> 8 & 7u) + 4, d = x % 5 - 2;
    return base + tip - (d < 0 ? -d : d) * tip / 3;
}
static void draw_shore(int st, int look)
{
    float light = en_light;
    uint16_t c = mix(RGB(4, 6, 10), RGB(36, 40, 52), q16(light * 0.8f));
    int32_t x;
    for (x = 0; x < 240; x++) {
        int32_t h = shore_h(x, st) * (st == 10 ? 14 : 10) / 10;   /* (Spruce Gum: taller spruces) */
        cv_rect(x, HOR_Y - h, 1, h + 2, c);
    }
    if (look & F_ISLE) {                         /* an island, near: the narrows */
        for (x = 120; x < 200; x++) {
            int32_t d = x - 160, h = 10 + shore_h(x * 2, st + 7) - d * d / 90;
            if (h > 0)
                cv_rect(x, HOR_Y + 8 - h, 1, h, mix(c, RGB(0, 0, 0), 6));
        }
    }
    if (look & F_CLIFF) {                        /* a granite face on the right, the old ochre figures on it */
        for (x = 172; x < 240; x++) {
            int32_t h = 20 + (x - 172) * 5 / 8 + (int32_t)(en_hash(0x434C4946u, (uint32_t)x / 3) % 3u);
            cv_rect(x, HOR_Y + 2 - h, 1, h, mix(RGB(40, 38, 40), RGB(110, 100, 96), q16(light * 0.8f + 0.12f)));
        }
        {
            uint16_t o = mix(RGB(90, 30, 20), RGB(176, 74, 46), q16(light + 0.25f));
            cv_rect(196, 50, 2, 6, o);           /* a figure, arms out */
            cv_rect(193, 52, 8, 1, o);
            cv_rect(195, 56, 1, 3, o);
            cv_rect(198, 56, 1, 3, o);
            cv_rect(210, 46, 7, 1, o);           /* a canoe, two paddlers */
            cv_rect(211, 44, 1, 2, o);
            cv_rect(215, 44, 1, 2, o);
            disc(219.0f, 55.0f, 1.4f, o);        /* the sun */
        }
    }
    if (look & F_FIRE) {                         /* a campfire on the far shore */
        float f = 0.7f + 0.3f * fm_sinf((float)en_now_ms * 0.013f) * fm_sinf((float)en_now_ms * 0.0071f);
        glow(52.0f, (float)HOR_Y - 2.0f, 10.0f, RGB(255, 150, 60), 0.7f * f);
        disc(52.0f, (float)HOR_Y - 1.5f, 1.4f, RGB(255, 210, 120));
    }
}

static void draw_water(uint32_t now, int st, int look)
{
    float x = (float)uw.clock / (float)EN_CYCLE, light = en_light;
    int dawn = x > 0.5f, k;
    int32_t y;
    uint16_t hor = sky_at(0, light, dawn, st), top = sky_at(1, light, dawn, st);
    for (y = WAT_Y - 2; y < MAIN_H; y++) {       /* the sky in it, darker, the far end lightest */
        int t = (y - WAT_Y) * 16 / (MAIN_H - WAT_Y);
        cv_rect(0, y, 240, 1, mix(mix(hor, top, t), RGB(2, 4, 10), 5 + t / 3));
    }
    {                                            /* the shore's reflection, dark and short */
        uint16_t c = mix(RGB(4, 6, 10), hor, 3);
        int32_t xx;
        for (xx = 0; xx < 240; xx++) {
            int32_t h = shore_h(xx, st) * 6 / 10;
            cv_rect(xx, WAT_Y - 1, 1, h, c);
        }
    }
    /* ripples: light lines that drift and break, more with the breeze */
    {
        uint32_t h = 0x52495050u;
        int n = 26 + (int)(40.0f * en_breeze);
        for (k = 0; k < n; k++) {
            int32_t ry, rx, w;
            float a;
            h = en_hash(h, (uint32_t)k);
            ry = WAT_Y + 2 + (int32_t)((h >> 4) % (uint32_t)(MAIN_H - WAT_Y - 4));
            w = 3 + (int32_t)(h >> 12 & 7u) + (ry - WAT_Y) / 6;
            rx = (int32_t)(((h >> 16) + now / (60u + (h & 31u))) % 260u) - 10;
            a = (0.18f + 0.4f * en_breeze) * (0.5f + 0.5f * fm_sinf((float)now * 0.002f + (float)k));
            cv_rect(rx, ry, w, 1, mix(mix(RGB(10, 14, 26), hor, 8), RGB(240, 240, 250), q16(a * (0.3f + light))));
        }
    }
    if (en_moon > 0.01f && uw.moonrise) {        /* the moon's path on the water */
        float p = ((float)uw.clock - (float)uw.moonrise) / 30000.0f, mx = 30.0f + p * 180.0f;
        uint32_t h = 0x4D4F4F4Eu + now / 160u;
        for (y = WAT_Y + 1; y < MAIN_H; y += 2) {
            float spread = 2.0f + (float)(y - WAT_Y) * 0.35f;
            for (k = 0; k < 2; k++) {
                int32_t w;
                h = en_hash(h, (uint32_t)(y * 2 + k));
                w = 2 + (int32_t)(h % 6u);
                cv_rect((int32_t)(mx + ((float)(h >> 8 & 255u) / 127.5f - 1.0f) * spread) - w / 2, y, w, 1,
                        mix(RGB(30, 34, 50), RGB(246, 240, 210), q16(en_moon * (0.9f - (float)(y - WAT_Y) * 0.008f))));
            }
        }
    }
    if (light > 0.05f) {                         /* the sky's glow on the water */
        float sx = dawn ? 70.0f : 170.0f;
        for (y = WAT_Y; y < WAT_Y + 26; y += 2)
            cv_rect((int32_t)sx - 16 + (int32_t)((now / 90u + (uint32_t)y * 7u) % 9u), y, 22, 1,
                    mix(hor, RGB(255, 200, 140), q16(light * 0.7f)));
    }
    if (look & F_FIRE) {                         /* the fire's flicker in the water */
        for (y = WAT_Y; y < WAT_Y + 14; y += 2)
            cv_rect(50 - (int32_t)((now / 70u + (uint32_t)y) % 3u), y, 4, 1, RGB(200, 110, 50));
    }
    if (look & F_ICE) {                          /* the last ice, in floes */
        static const uint8_t FL[5][3] = {{20, 92, 26}, {70, 84, 14}, {108, 100, 20}, {196, 90, 18}, {226, 118, 28}};
        uint16_t c = mix(RGB(70, 80, 100), RGB(200, 214, 230), q16(0.25f + light + en_moon * 0.5f));
        for (k = 0; k < 5; k++) {
            int32_t w = FL[k][2], fx = FL[k][0] + (int32_t)((now / 900u + (uint32_t)k * 37u) % 12u) - 6;
            cv_round(fx - w / 2, FL[k][1], w, 3 + w / 10, 1, c);
        }
    }
    if ((look & F_WAVES) && en_breeze > 0.3f) {  /* whitecaps */
        uint32_t h = 0x57415645u + now / 300u;
        for (k = 0; k < (int)(en_breeze * 12.0f); k++) {
            h = en_hash(h, (uint32_t)k);
            cv_rect((int32_t)(h % 230u), WAT_Y + 6 + (int32_t)((h >> 10) % 60u), 3 + (int32_t)(h >> 20 & 3u), 1,
                    RGB(210, 216, 226));
        }
    }
}

/* rings on the water: centre, how old (0..1), how wide at the end */
static void rings(float cx, float cy, float age, float r1, uint16_t c, float a)
{
    int k, j;
    for (j = 0; j < 2; j++) {
        float t = age - (float)j * 0.22f, r;
        if (t <= 0.0f || t >= 1.0f)
            continue;
        r = 2.0f + t * r1;
        for (k = 0; k < 40; k++) {
            float an = (float)k * (FM_TWO_PI / 40.0f);
            px_blend((int32_t)(cx + fm_cosf(an) * r), (int32_t)(cy + fm_sinf(an) * r * 0.28f), c,
                     (uint32_t)((1.0f - t) * a * 16.0f));
        }
    }
}

/* a loon on the water: s the scale, up how far its head is lifted (calling) */
static void draw_loon(float cx, float cy, float s, float up, float bob, int far)
{
    uint16_t body = RGB(10, 12, 16), rim = mix(RGB(60, 70, 96), RGB(220, 214, 196), q16(en_light + en_moon * 0.7f));
    uint16_t spot = mix(body, RGB(230, 234, 240), far ? 6 : 13);
    float y = cy + bob, k, nx, ny, hx, hy;
    int i, pass;
    nx = cx + 9.0f * s, ny = y - 2.5f * s, hx = nx + (4.0f - 2.5f * up) * s, hy = ny - (4.0f + 5.0f * up) * s;
    for (pass = 0; pass < 2; pass++) {           /* the sky's light along its top, then the bird */
        uint16_t c = pass ? body : rim;
        float o = pass ? 0.0f : -0.9f;
        for (k = -1.0f; k <= 1.0f; k += 0.05f) {  /* the body, low in the water */
            float w = fm_sqrtf(1.0f - k * k);
            cv_rect((int32_t)(cx + k * 11.0f * s), (int32_t)(y + o - w * 3.6f * s), (int32_t)(s + 1.0f),
                    (int32_t)(w * 3.6f * s) + 1, c);
        }
        rod(nx, ny + o, hx, hy + o, 1.3f * s, c);
        disc(hx, hy + o, 2.1f * s, c);
        rod(hx + 1.5f * s, hy + o, hx + (4.5f - 1.0f * up) * s, hy - 1.5f * up * s + o, 0.6f * s, c);   /* the bill */
    }
    if (!far) {                                  /* its chequered back, its necklace, the red eye */
        for (i = 0; i < 14; i++)
            px_blend((int32_t)(cx - 7.0f * s + (float)(i >> 1) * 1.9f * s), (int32_t)(y - 1.6f * s - (float)(i & 1) * 1.6f * s),
                     spot, 13u);
        for (i = 0; i < 3; i++)
            px_blend((int32_t)(nx + ((hx - nx) * 0.45f) - 1.0f + (float)i), (int32_t)(ny + (hy - ny) * 0.45f), spot, 11u);
        px_blend((int32_t)(hx + 0.5f), (int32_t)(hy - 0.5f), RGB(220, 40, 40), 14u);
    }
    cv_rect((int32_t)(cx - 12.0f * s), (int32_t)(y + 0.5f), (int32_t)(24.0f * s), 1, mix(RGB(40, 50, 70), rim, 6));
}

static void draw_life(uint32_t now, int look)
{
    float lap = en_lap, bob = fm_sinf((float)now * 0.0016f) * (0.6f + 1.2f * lap);
    int k;
    static uint32_t call_t[2], was[2];
    for (k = 0; k < 2; k++) {                    /* when each loon began calling */
        uint32_t on = en_loon[k] > 0.08f || (k == 0 && en_loon[2] > 0.08f);
        if (on && !was[k])
            call_t[k] = now;
        was[k] = on;
    }
    {                                            /* the far loon, out by the shore */
        float up = fm_maxf(en_loon[1], 0.0f), age = (float)(now - call_t[1]) / 2600.0f;
        if (was[1] || age < 1.0f)
            rings(64.0f, 88.0f, age - fm_floorf(age), 14.0f, RGB(200, 210, 230), 0.6f);
        draw_loon(64.0f, 88.0f, 0.45f, fm_minf(up * 1.5f, 1.0f), bob * 0.3f, 1);
    }
    {                                            /* the near loon */
        float up = fm_maxf(en_loon[0], en_loon[2]), age = (float)(now - call_t[0]) / 2400.0f;
        if (was[0] || age < 1.0f)
            rings(170.0f, 112.0f, age - fm_floorf(age), 34.0f, RGB(220, 228, 240), 0.8f);
        if (up > 0.05f)
            glow(180.0f, 94.0f, 18.0f + 10.0f * up, RGB(200, 220, 255), 0.25f * up);
        draw_loon(170.0f, 112.0f, 1.45f, fm_minf(up * 1.4f, 1.0f), bob, 0);
    }
    if (en_slap_ms && now - en_slap_ms < 3000u)  /* a beaver's slap: a splash and its rings */
        rings(96.0f, 96.0f, (float)(now - en_slap_ms) / 3000.0f, 40.0f, RGB(220, 230, 240), 1.0f);
    /* the reeds at the near edge, where the peepers are: a speck lights as each one peeps */
    for (k = 0; k < 22; k++) {
        uint32_t h = en_hash(0x52454544u, (uint32_t)k);
        int32_t rx = k < 11 ? (int32_t)(h % 70u) : 170 + (int32_t)(h % 70u), rh = 10 + (int32_t)(h >> 8 & 15u);
        float sway = fm_sinf((float)now * 0.0012f + (float)k) * (0.5f + 2.0f * en_breeze);
        rod((float)rx, (float)MAIN_H, (float)rx + sway, (float)(MAIN_H - rh), 0.5f, RGB(8, 10, 8));
    }
    for (k = 0; k < EN_NPEEP; k++)
        if (en_peep[k] > 0.05f) {
            uint32_t h = en_hash(0x52454544u, (uint32_t)(k * 2 + (k & 1)));
            int32_t rx = k & 1 ? 170 + (int32_t)(h % 70u) : (int32_t)(h % 70u);
            glow((float)rx, (float)(MAIN_H - 6), 3.5f, RGB(210, 240, 200), en_peep[k] * 0.8f);
        }
    if ((look & F_FLIES) && en_light < 0.3f)     /* fireflies over the shore */
        for (k = 0; k < 12; k++) {
            uint32_t h = en_hash(0x464C4945u, (uint32_t)k), ph = (now + (h & 4095u)) % (2600u + (h >> 12 & 1023u));
            if (ph < 500u) {
                float a = fm_sinf((float)ph / 500.0f * FM_PI);
                glow((float)(h >> 4 & 255u) * 0.94f, (float)(HOR_Y - 4) + (float)(h >> 20 & 31u),
                     2.5f, RGB(200, 255, 120), a * (1.0f - en_light / 0.3f));
            }
        }
    if (look & F_CANOE) {                        /* the canoe from the stern seat: its gunwales meeting at the bow */
        float b = fm_sinf((float)now * 0.0011f) * 1.2f + lap * 1.5f, tx = 62.0f, ty = 121.0f + b;
        int32_t y;
        uint16_t wood = mix(RGB(40, 22, 12), RGB(150, 92, 52), q16(en_light * 0.8f + en_moon * 0.3f + 0.1f));
        uint16_t rail = mix(wood, RGB(236, 206, 156), 6);
        for (y = (int32_t)ty; y < MAIN_H; y++) {
            float t = ((float)y - ty) / ((float)MAIN_H - ty), l = tx - t * 78.0f, r = tx + t * 70.0f;
            int32_t x;
            for (x = (int32_t)l; x <= (int32_t)r; x++) {   /* the cedar strips, running to the stem */
                float u = (r > l) ? ((float)x - l) / (r - l) : 0.5f;
                int strip = (int)(u * 9.0f + t * 2.0f) & 1;
                cv_rect(x, y, 1, 1, mix(wood, RGB(0, 0, 0), strip ? 3 : 6));
            }
            cv_rect((int32_t)l - 2, y, 3, 1, rail);   /* the gunwales */
            cv_rect((int32_t)r, y, 3, 1, rail);
        }
        cv_round((int32_t)tx - 4, (int32_t)ty - 1, 9, 4, 1, rail);   /* the deck plate */
    }
    if (look & F_DOCK) {                         /* an old dock, its end */
        int32_t y;
        for (y = 0; y < 3; y++)
            cv_rect(160, MAIN_H - 18 + y * 6, 80, 4, mix(RGB(40, 30, 24), RGB(110, 90, 70), q16(en_light + 0.15f)));
        cv_rect(172, MAIN_H - 16, 3, 16, RGB(26, 20, 16));
        cv_rect(226, MAIN_H - 16, 3, 16, RGB(26, 20, 16));
        cv_round(196, MAIN_H - 25, 6, 8, 2, RGB(170, 60, 50));   /* the thermos */
    }
}

static void draw_info(void)                      /* along the bottom: the set, the night, the lake's time */
{
    char t[40], *e;
    int32_t w;
    uint16_t c = RGB(150, 160, 186);
    e = cat_s(t, EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    e = cat_s(e, " ");
    cat_s(e, en_style_scale(proj.style));
    cv_text(4, -2, &FONT_XS, t, c);
    e = cat_s(t, en_phase_name(en_phase_of(uw.clock)));
    e = cat_s(e, "  ");
    cat_age(e, uw.minutes);
    w = text_w(&FONT_XS, t);
    cv_text(236 - w, -2, &FONT_XS, t, c);
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms;
    int st = proj.style % EN_NSTYLES, look = en_style_look(st);
    en_world_get(&uw);
    draw_sky(now, st, look);
    draw_shore(st, look);
    draw_water(now, st, look);
    draw_life(now, look);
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
    case B_HOME: L("THE LAKE"); L("CALLS, CHORUS, BREEZE,"); L(" PACE"); break;
    case B_ENV: L("THE AIR"); L("SPACE, ECHO, TONE, WIDTH"); break;
    case B_GLO: L("THE SETUP"); L("NIGHT, EVENTS,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("WATER, LOONS, FROGS,"); L(" DRONE"); L("HOME GOES BACK"); break;
    case B_EDIT: L("A LOON CALLS NOW"); L("AND THE FAR ONE ANSWERS"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY LAKE"); L("KEEP HOLDING: THIS LAKE'S"); L(" KNOBS BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE LAKE"); L("ALGORITHM: WATER"); L("KEYS: A LOON CALLS"); break;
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
    for (g = 0; g < en_chord_n && g < 4; g++)
        pcs |= 1u << en_cents_pc(en_style_tonic(proj.style) * 100 + en_chord_t[g] + 1200);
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
 * most every 5 minutes; the world at most hourly. Both at a lull: no loon calling, no loon, drone or bullfrog note
 * begun for two seconds, or resting. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static int lull(void)
{
    if (!en_playing)
        return 1;
    return !en_calling && en_now_ms - en_last_note_ms >= 2000u;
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
 * knob as it turns; a help card as it comes up; the lake as it changes; playing and resting; what a button did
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
    sp_cat(". Lake ");
    sp_cat(en_style_name(proj.style));
    sp_cat(sp_tp.playing ? ", playing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}

static void sp_record(void)                      /* WHERE's second part: the lake, its set, the chord, the night, its age */
{
    int k, q = 2;
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_scale(proj.style));
    sp_cat(" on ");
    sp_cat(EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    for (k = 1; k < en_chord_n && k < 4; k++) {
        int iv = ((en_chord_t[k] - en_chord_t[0]) % 1200 + 1200) % 1200;
        if (iv >= 370 && iv <= 410)
            q = 0;
        else if (iv >= 280 && iv <= 330 && q)
            q = 1;
    }
    sp_cat(". Chord ");
    sp_cat(EN_NOTE_NAME[en_chord_pc % 12]);
    sp_cat(q == 0 ? " major" : q == 1 ? " minor" : " suspended");
    en_world_get(&uw);
    sp_cat(". ");
    sp_cat(en_phase_name(en_phase_of(uw.clock)));
    if (en_moon > 0.05f)
        sp_cat(", the moon up");
    sp_cat(". Lake time ");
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
    sp_cat("LOON LAKE ");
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
/* every page, knob value, help card, lake and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"A LOON", "CALLS"}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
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
    for (x = 0; x < NSTYLES * 2; x++) {          /* WHERE: every lake, playing, resting, unsaved */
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


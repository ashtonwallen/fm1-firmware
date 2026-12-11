/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * TIN ROOF: ashtonwallen, 2026 */
/* TIN ROOF's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE and GLASS HARP: its knobs, help
 * cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the host simulator
 * includes it too.
 *
 *   PLAY           playing / resting                 EDIT   a gust of wind (the chimes swing)
 *   PRESETS        the preset (each kept as left)    ALGORITHM     the rain's level (the mix's Rain)
 *   HOME ENV GLO   the pages: Porch, Chimes, Setup   FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           strike the rod nearest the note
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_TABLE, V_ROOM, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Porch", "Chimes", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_WIND, P_STORM, P_PACE, P_THUNDER},
    {P_CLAPPER, P_RING, P_DRONE, P_ROOM},
    {P_WIDTH, P_KETTLE, P_TOUCH, K_LEDS},
    {P_MRAIN, P_MCHIME, P_MSTORM, P_MCABIN},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Wind", "Pour", "Pace", "Thunder"},
    {"Clapper", "Ring", "Drone", "Room"},
    {"Width", "Kettle", "Touch", "Lights"},
    {"Rain", "Chimes", "Storm", "Cabin"},
};

/* the screen's colours: a porch at night: dark blue, weathered wood, lantern light */
#define K_BG RGB(10, 12, 18)
#define K_PANEL RGB(30, 32, 44)
#define K_LINE RGB(48, 52, 68)
#define K_DIM RGB(126, 130, 148)
#define K_TEXT RGB(236, 232, 222)
#define K_ACC RGB(240, 178, 104)
#define K_SOFT RGB(150, 190, 226)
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
    say_as("TIN ROOF", en_style_name(proj.style), 0);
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
        en_gust();
        say("A GUST", "OF WIND");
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

/* MIDI in (USB and the TRS jack): notes strike rods too */
static void midi_in(void)
{
    uint32_t pkt;
    while (plat_midi_in(&pkt, 0)) {
        uint32_t st = (pkt >> 8) & 0xF0u, n = (pkt >> 16) & 0x7Fu, v = pkt >> 24;
        if (st == 0x90u)
            en_note((int)n, (int)v);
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
    for (i = 0; i < NKEYS; i++)                  /* a key: a strike on the nearest rod (key 0 is F3) */
        if (ch >> i & 1u) {
            if (keys >> i & 1u) {
                int n = 53 + (int)i + (proj.oct - 2) * 12;
                ui.key_note[i] = (uint8_t)n;
                en_note(n, 100);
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
/* three bands: the header (28 px), the porch (144), the knobs (68) */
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


static const char *const PH_WORD[4] = {"LULL", "BUILDING", "HEIGHT", "PASSING"};

/* the header: the preset in a tag; on the right the battery, unsaved, the storm in a pill, resting */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_phase << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 |
                                                   (uint32_t)(en_flash > 0.3f) << 20),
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
        cat_s(t, PH_WORD[en_phase & 3]);         /* where the storm is */
        w = text_w(&FONT_S, t) + 10;
        x -= w;
        cv_round(x, 6, w, 17, 5, en_flash > 0.3f ? K_TEXT : en_playing ? K_SOFT : K_LINE);
        text_c(x + w / 2, 6, &FONT_S, t, K_BG);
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

/* ---- the scene: the porch at night, looking out through the rain. The tin roof's eave along the top with drips
 * falling off it, a post each side, the rail and the boards; beyond, the sky over a treeline, brightening far off
 * when lightning goes; the chimes hanging from the beam, their rods glowing as they ring, the clapper and the sail
 * swinging in the wind; the lantern on the post, the fire's light from the door on the boards, the kettle's steam */
#define EAVE_Y 13                                /* the eave's edge */
#define RAIL_Y 104                               /* the rail's top */
#define FLOOR_Y 122                              /* the boards */
#define POST_L 4
#define POST_R 226
#define CH_X 140                                 /* the chimes' hook */
static en_world_t uw;                            /* the world, as last read */

/* each preset's sky: the top, the horizon, the treeline */
static const uint16_t SKY[EN_NSTYLES][3] = {
    {RGB(14, 20, 44), RGB(48, 56, 86), RGB(8, 12, 18)},       /* Rocking Chair: evening */
    {RGB(6, 8, 18), RGB(24, 28, 44), RGB(4, 5, 8)},           /* Lightning Rod: midnight */
    {RGB(40, 30, 60), RGB(170, 96, 70), RGB(26, 16, 20)},     /* Dog Days: hot dusk */
    {RGB(70, 76, 86), RGB(128, 132, 136), RGB(40, 46, 44)},   /* Mason Jar: grey afternoon */
    {RGB(30, 22, 48), RGB(86, 62, 92), RGB(14, 12, 18)},      /* Bottle Tree: humid evening */
    {RGB(4, 6, 12), RGB(18, 22, 32), RGB(3, 4, 6)},           /* Tar Paper: small hours */
    {RGB(78, 92, 112), RGB(150, 160, 168), RGB(46, 58, 56)},  /* Spring House: cool morning */
    {RGB(10, 10, 22), RGB(34, 30, 44), RGB(6, 6, 10)},        /* Coal Oil: lamplight */
    {RGB(34, 52, 44), RGB(96, 120, 92), RGB(16, 24, 18)},     /* Storm Cellar: green sky */
    {RGB(12, 18, 40), RGB(60, 64, 96), RGB(6, 8, 14)},        /* Whippoorwill: clearing late */
    {RGB(96, 104, 124), RGB(196, 176, 140), RGB(54, 60, 48)}, /* Sweet Tea: hot afternoon */
    {RGB(104, 132, 160), RGB(200, 208, 206), RGB(60, 78, 66)},   /* Clothesline: breezy morning */
    {RGB(30, 42, 80), RGB(120, 110, 140), RGB(14, 18, 26)},   /* June Bug: early evening */
};

static uint16_t pc_col(int pc)                   /* a note's light: by its place in the octave, warm to cool */
{
    static const uint16_t C[12] = {
        RGB(255, 196, 120), RGB(255, 170, 120), RGB(250, 214, 140), RGB(236, 226, 150), RGB(200, 232, 160),
        RGB(160, 232, 190), RGB(130, 224, 220), RGB(140, 200, 250), RGB(170, 180, 255), RGB(200, 170, 250),
        RGB(236, 170, 220), RGB(255, 180, 170)};
    return C[(pc % 12 + 12) % 12];
}

static void draw_sky(uint32_t now)
{
    int st = proj.style % EN_NSTYLES, k;
    float rain = en_rain, fl = en_flash;
    uint16_t top = SKY[st][0], hor = SKY[st][1], tree = SKY[st][2];
    int32_t y, x;
    top = mix(top, RGB(40, 44, 54), q16(rain * 0.35f));                     /* the rain greys it */
    hor = mix(hor, RGB(70, 74, 84), q16(rain * 0.4f));
    top = mix(top, RGB(150, 150, 200), q16(fl * 0.8f));                    /* lightning far off */
    hor = mix(hor, RGB(210, 200, 236), q16(fl * 0.95f));
    for (y = 0; y < RAIL_Y; y++)
        cv_rect(0, y, 240, 1, mix(top, hor, y * 16 / RAIL_Y));
    if (fl > 0.45f) {                            /* the bolt itself, small, low over the trees */
        uint32_t h = en_hash(0x424F4C54u, uw.thunders);
        float bx = 30.0f + (float)(h % 180u), by = 52.0f, nx;
        uint16_t c = mix(hor, RGB(250, 246, 255), q16((fl - 0.45f) * 2.0f));
        for (k = 0; k < 7; k++) {
            h = en_hash(h, (uint32_t)k);
            nx = bx + (float)((int32_t)(h % 9u) - 4);
            rod(bx, by, nx, by + 5.0f, 0.5f, c);
            bx = nx;
            by += 5.0f;
        }
    }
    {                                            /* the treeline: pines and hardwoods, dark against the sky */
        uint32_t h = en_hash(0x54524545u, (uint32_t)st);
        for (x = 0; x < 240; x++) {
            int32_t hh;
            if ((x & 3) == 0)
                h = en_hash(h, (uint32_t)x);
            hh = 10 + (int32_t)(h % 9u) + ((h >> 8) % 5u == 0 ? 8 : 0) + (int32_t)(4.0f * fm_sinf((float)x * 0.05f));
            cv_rect(x, RAIL_Y - hh, 1, hh, mix(tree, hor, q16(fl * 0.15f)));
        }
    }
    {                                            /* the rain beyond the eave: streaks, slanting with the wind */
        int n = (int)(4.0f + 70.0f * fm_minf(rain * 1.2f, 1.0f));
        float slant = 0.15f + 0.5f * fm_minf(en_wind, 1.2f);
        uint32_t h = 0x9E3779B9u;
        uint16_t c = mix(hor, RGB(200, 210, 226), 7);
        for (k = 0; k < n; k++) {
            int32_t sx, sy, t, len;
            uint32_t sp, per;
            h = en_hash(h, (uint32_t)k);
            sp = 160u + (h >> 20) % 120u;
            per = (uint32_t)(RAIL_Y - EAVE_Y + 20) * 1000u / sp;
            sx = (int32_t)(h % 260u) - 10;
            sy = EAVE_Y - 10 + (int32_t)(((now + (h >> 4) % per) % per) * sp / 1000u);
            len = 5 + (int32_t)((h >> 12) % 6u);
            for (t = 0; t < len; t++) {
                int32_t py = sy - t, px = sx - (int32_t)(slant * (float)(py - EAVE_Y) * 0.3f) + (int32_t)(slant * (float)t);
                if (py > EAVE_Y && py < RAIL_Y)
                    px_blend(px, py, c, (uint32_t)(7 - t * 6 / len));
            }
        }
    }
}

static void draw_porch(uint32_t now)
{
    int32_t x, y, k;
    float fire = en_fire;
    /* the roof's underside and the eave: tin, ridged */
    cv_rect(0, 0, 240, EAVE_Y, RGB(34, 30, 30));
    for (x = 0; x < 240; x += 6)
        cv_rect(x, 0, 2, EAVE_Y - 2, RGB(46, 40, 38));
    cv_rect(0, EAVE_Y - 2, 240, 2, RGB(92, 90, 92));
    cv_rect(0, EAVE_Y, 240, 1, RGB(60, 58, 60));
    /* the posts */
    cv_rect(POST_L, EAVE_Y, 10, FLOOR_Y - EAVE_Y, RGB(58, 42, 32));
    cv_rect(POST_L + 8, EAVE_Y, 2, FLOOR_Y - EAVE_Y, RGB(36, 26, 20));
    cv_rect(POST_R, EAVE_Y, 10, FLOOR_Y - EAVE_Y, RGB(48, 34, 26));
    cv_rect(POST_R, EAVE_Y, 2, FLOOR_Y - EAVE_Y, RGB(70, 52, 38));
    /* the rail and the balusters */
    cv_rect(0, RAIL_Y, 240, 4, RGB(70, 52, 40));
    cv_rect(0, RAIL_Y + 4, 240, 1, RGB(34, 24, 18));
    for (x = 18; x < POST_R; x += 13)
        cv_rect(x, RAIL_Y + 5, 3, FLOOR_Y - RAIL_Y - 5, RGB(52, 38, 30));
    /* the boards, the fire's light from the door across them */
    for (y = FLOOR_Y; y < MAIN_H; y++) {
        uint16_t c = mix(RGB(54, 40, 32), RGB(30, 22, 18), (y - FLOOR_Y) * 16 / (MAIN_H - FLOOR_Y));
        cv_rect(0, y, 240, 1, c);
    }
    for (y = FLOOR_Y + 3; y < MAIN_H; y += 5)
        cv_rect(0, y, 240, 1, RGB(26, 18, 14));
    glow(10.0f, (float)MAIN_H, 70.0f + 8.0f * fire, RGB(255, 150, 70), 0.22f + 0.3f * fire);
    /* the lantern on the left post */
    glow(POST_L + 16.0f, 34.0f, 26.0f, RGB(255, 190, 110), 0.5f + 0.04f * fm_sinf((float)(now % 6283u) * 0.003f));
    cv_rect(POST_L + 13, 26, 7, 12, RGB(250, 200, 120));
    cv_rect(POST_L + 12, 24, 9, 2, RGB(40, 30, 26));
    cv_rect(POST_L + 12, 38, 9, 2, RGB(40, 30, 26));
    /* the kettle's steam, drifting out of the door at the left */
    if (en_kettle > 0.05f)
        for (k = 0; k < 5; k++) {
            float t = (float)((now + (uint32_t)k * 400u) % 2000u) / 2000.0f;
            disc(22.0f + t * 18.0f + 3.0f * fm_sinf(t * 9.0f + (float)k), 96.0f - t * 40.0f, 2.0f + t * 4.0f,
                 mix(RGB(60, 50, 50), RGB(200, 196, 196), q16(en_kettle * (1.0f - t) * 0.6f)));
        }
}

/* the chimes: the rods hang round a ring, low to high, longer for lower; the clapper between them, the sail below */
static void draw_chimes(uint32_t now)
{
    int n = en_nrod, i, pass;
    float cxp = en_clap_x, cyp = en_clap_y, sw = cxp * 2.5f, ring_y = 24.0f, len0 = 62.0f;
    uint16_t metal = RGB(196, 198, 206);
    (void)now;
    if (n < 1 || n > EN_NROD)
        return;
    rod(CH_X, (float)EAVE_Y, CH_X + sw * 0.4f, ring_y, 0.5f, RGB(120, 110, 100));   /* the string from the hook */
    for (pass = 0; pass < 2; pass++)             /* the rods behind, the ring, the rods in front */
        for (i = 0; i < n; i++) {
            float a = (float)i / (float)n + 0.08f, ca = fm_cosf(a * FM_TWO_PI), sa = fm_sinf(a * FM_TWO_PI);
            float x = CH_X + sw * 0.4f + 20.0f * ca, y = ring_y + 3.0f * sa, len = len0 - 30.0f * (float)i / (float)(n - 1 > 0 ? n - 1 : 1);
            float rg = en_ring[i], kick = 0.0f;
            int pc = en_cents_pc(en_rod_cents(proj.style, i));
            uint16_t c;
            if ((sa < 0.0f) != (pass == 0))
                continue;
            kick = rg * 1.6f * fm_sinf((float)(now % 100000u) * 0.012f + (float)i);
            c = mix(mix(metal, RGB(90, 92, 104), sa < 0.0f ? 7 : 0), pc_col(pc), q16(rg * 1.4f));
            if (rg > 0.08f)
                glow(x + sw, y + len * 0.5f, 6.0f + 6.0f * rg, pc_col(pc), 0.35f * rg);
            rod(x, y, x + sw + kick, y + len, 1.5f, c);
            rod(x - 0.6f, y + 2.0f, x - 0.6f + (sw + kick) * 0.5f, y + len * 0.5f, 0.45f,
                mix(c, RGB(255, 236, 200), 9));      /* the lantern's light down one side */
            cv_rect((int32_t)x - 1, (int32_t)y - 1, 3, 2, RGB(70, 60, 50));   /* its cap */
        }
    /* the ring (the top), then the clapper and the sail */
    {
        float rx = CH_X + sw * 0.4f;
        int k;
        for (k = 0; k < 40; k++) {
            float a = (float)k / 40.0f * FM_TWO_PI;
            px_blend((int32_t)(rx + 21.0f * fm_cosf(a)), (int32_t)(ring_y - 1.0f + 3.0f * fm_sinf(a)), RGB(110, 90, 70), 14u);
        }
        {
            float kx = rx + cxp * 17.0f, ky = ring_y + 34.0f + cyp * 2.5f, sx = rx + cxp * 30.0f, sy = 90.0f;
            rod(rx, ring_y, kx, ky, 0.4f, RGB(120, 110, 100));
            disc(kx, ky, 4.0f, RGB(120, 84, 56));
            disc(kx - 1.0f, ky - 1.0f, 1.5f, RGB(170, 126, 90));
            rod(kx, ky, sx, sy - 8.0f, 0.4f, RGB(120, 110, 100));
            rod(sx - 3.0f, sy - 8.0f, sx + 3.0f, sy + 6.0f, 3.5f, RGB(96, 70, 50));   /* the sail */
        }
    }
}

/* drips off the eave: more as the gutters overflow */
static void draw_drips(uint32_t now)
{
    int k, n = (int)(2.0f + 14.0f * en_gutter * en_gutter + 6.0f * en_rain);
    for (k = 0; k < n; k++) {
        uint32_t h = en_hash(0x44524950u, (uint32_t)k), per = 900u + (h >> 8) % 1400u, t = (now + (h >> 3)) % per;
        float x = 18.0f + (float)(h % 204u), y, p;
        if (t > 650u)                            /* gathering on the eave */
            disc(x, (float)EAVE_Y + 0.8f, 0.6f + 0.8f * (float)(t - 650u) / (float)(per - 650u), RGB(170, 190, 210));
        else {
            p = (float)t / 650.0f;
            y = (float)EAVE_Y + (float)(FLOOR_Y - EAVE_Y) * p * p;
            disc(x, y, 1.0f, RGB(190, 206, 224));
            px_blend((int32_t)x, (int32_t)y - 2, RGB(150, 170, 190), 6u);
        }
    }
}

static void draw_info(void)                      /* on the boards: the set; the storm, the rain, the age */
{
    char t[48], *e;
    int32_t w;
    static const char *const PHW[4] = {"lull", "building", "height", "passing"};
    e = cat_s(t, EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    e = cat_s(e, " ");
    cat_s(e, en_style_scale(proj.style));
    cv_text(6, MAIN_H - 14, &FONT_XS, t, RGB(196, 160, 120));
    e = cat_s(t, PHW[en_phase & 3]);
    e = cat_s(e, "  rain ");
    e = cat_u(e, (uint32_t)(en_rain * 100.0f + 0.5f));
    e = cat_s(e, "%  ");
    cat_age(e, uw.minutes);
    w = text_w(&FONT_XS, t);
    cv_text(234 - w, MAIN_H - 14, &FONT_XS, t, RGB(196, 160, 120));
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms;
    en_world_get(&uw);
    draw_sky(now);
    draw_porch(now);
    draw_chimes(now);
    draw_drips(now);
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
    case B_HOME: L("THE PORCH"); L("WIND, POUR, PACE,"); L(" THUNDER"); break;
    case B_ENV: L("THE CHIMES"); L("CLAPPER, RING, DRONE,"); L(" ROOM"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, KETTLE,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("RAIN, CHIMES, STORM,"); L(" CABIN"); L("HOME GOES BACK"); break;
    case B_EDIT: L("A GUST OF WIND"); L("THE CHIMES SWING"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PRESET"); L("KEEP HOLDING: THIS ONE'S"); L(" KNOBS BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE PLACE"); L("ALGORITHM: RAIN"); L("KEYS: STRIKE A ROD"); break;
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


/* the lights: the page's button, PLAY; the chimes' notes on the keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = 0;
    int g;
    for (g = 0; g < en_style_nrod(proj.style); g++)
        pcs |= 1u << en_cents_pc(en_rod_cents(proj.style, g));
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
 * most every 5 minutes; the world at most hourly. Both at a quiet moment: no chime struck for two seconds, or
 * resting. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static int lull(void)
{
    if (!en_playing)
        return 1;
    return en_now_ms - en_last_note_ms >= 2000u;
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
 * (say). WHERE is the whole screen in two: the page and the header, then the porch. */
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

static void sp_record(void)                      /* WHERE's second part: the preset, its chimes, the storm, its age */
{
    static const char *const PHS[4] = {"A lull", "The storm building", "The storm at its height", "The storm passing"};
    char t[16];
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_time(proj.style));
    sp_cat(". Chimes in ");
    sp_cat(EN_NOTE_NAME[en_style_tonic(proj.style) % 12]);
    sp_cat(" ");
    sp_cat(en_style_scale(proj.style));
    sp_cat(". ");
    sp_cat(PHS[en_phase & 3]);
    sp_cat(", rain ");
    sp_int((uint32_t)(en_rain * 100.0f + 0.5f));
    sp_cat(" percent. Time here ");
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
    sp_cat("TIN ROOF ");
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
                                         {"A GUST", "OF WIND"}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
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


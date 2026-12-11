/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CARAVAN: ashtonwallen, 2026 */
/* CARAVAN's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE and GLASS HARP: its knobs, help
 * cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the host simulator
 * includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the musicians start their next tune
 *   PRESETS        the route (each kept as left)     ALGORITHM     the desert's level (wind, sand, bells, fire)
 *   HOME ENV GLO   the pages: Caravan, Room, Setup   FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           the oud, on the nearest note of the maqam
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the route's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_CARAVAN, V_ROOM, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Caravan", "Room", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_HOUR, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_PACE, P_DAY, P_OASES, P_STORMS},
    {P_SPACE, P_TONE, P_WIDTH, P_ORNAMENT},
    {P_DESERT, K_HOUR, P_TOUCH, K_LEDS},
    {P_MOUD, P_MNEY, P_MDRUMS, P_MDRONE},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Pace", "Day", "Oases", "Storms"},
    {"Space", "Tone", "Width", "Ornament"},
    {"Desert", "Hour", "Touch", "Lights"},
    {"Oud", "Ney", "Drums", "Drone"},
};

/* the screen's colours: night sand and lamplight: indigo, warm brown, ivory, saffron */
#define K_BG RGB(12, 10, 18)
#define K_PANEL RGB(38, 30, 40)
#define K_LINE RGB(60, 50, 60)
#define K_DIM RGB(140, 128, 124)
#define K_TEXT RGB(240, 230, 212)
#define K_ACC RGB(232, 172, 84)
#define K_SOFT RGB(150, 196, 214)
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
    int16_t hour_v;                    /* the Hour knob as last turned (the engine takes a block to catch up) */
    uint32_t hour_t;
} ui;
static en_world_t uw;                  /* the world, as last read */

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
    if (k == K_HOUR) {                           /* the caravan's clock, in half hours */
        if (ui.hour_t && plat_ms() - ui.hour_t < 400u)
            return ui.hour_v;
        en_world_get(&uw);
        return uw.clock / 30;
    }
    return 0;
}
static void knob_range(int k, int *lo, int *hi)
{
    if (k < P_NPARAMS) {
        *lo = en_param_info(k)->lo;
        *hi = en_param_info(k)->hi;
    } else {
        *lo = 0;
        *hi = k == K_LEDS ? 2 : k == K_HOUR ? 47 : 0;
    }
}
static char *cat_clock(char *b, int m)           /* "06:30" */
{
    *b++ = (char)('0' + m / 600);
    *b++ = (char)('0' + m / 60 % 10);
    *b++ = ':';
    *b++ = (char)('0' + m % 60 / 10);
    *b++ = (char)('0' + m % 10);
    *b = 0;
    return b;
}
static void knob_text(int k, char *b)
{
    int v = knob_get(k);
    if (k < P_NPARAMS)
        en_param_text(k, v, b);
    else if (k == K_LEDS)
        cat_s(b, v == 2 ? "Keys" : v ? "On" : "Off");
    else if (k == K_HOUR)
        cat_clock(b, ui.hour_t && plat_ms() - ui.hour_t < 400u ? v * 30 : (en_world_get(&uw), uw.clock % 1440));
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
    } else if (k == K_HOUR) {
        ui.hour_v = (int16_t)v;
        ui.hour_t = plat_ms();
        en_hour(v * 30);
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
static void set_style(int i)                    /* the route playing kept as it is; route i as it was left */
{
    project_style(i);
    project_apply();
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
    say_as("CARAVAN", en_style_name(proj.style), 0);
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
        say("THE MUSICIANS", "PLAY ON");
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

/* MIDI in (USB and the TRS jack): notes play the oud too */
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
    for (i = 0; i < NKEYS; i++)                  /* a key: the oud on the nearest note of the maqam (key 0 is F3) */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: the desert's level, from any page */
        char t[12];
        turn(EN_ALGO, P_DESERT, e);
        en_param_text(P_DESERT, proj.par[P_DESERT], t);
        if (ui.view == V_SETUP) {
            ui.touched = 0;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("DESERT", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_style(proj.style + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                       /* held: the route's knobs back to its recipe (not saved) */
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
/* three bands: the header (28 px), the desert (144), the knobs (68) */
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


/* the header: the route in a tag; on the right the battery, unsaved, the maqam in a pill (lit while a line plays),
 * halted */

static void draw_header(void)
{
    const char *mq;
    int msg = plat_ms() < ui.msg_until, lit = en_playing && (en_oud_on || en_ney_on);
    uint32_t h;
    en_world_get(&uw);
    mq = en_style_maqam(proj.style, uw.mode);
    h = hash(hash(hash(2166136261u, proj.style | (uint32_t)uw.mode << 8 | (uint32_t)en_playing << 16 |
                                        (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 | (uint32_t)lit << 20),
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
        w = text_w(&FONT_S, mq) + 10;            /* the maqam the musicians are in */
        x -= w;
        cv_round(x, 6, w, 17, 5, lit ? K_SOFT : K_LINE);
        text_c(x + w / 2, 6, &FONT_S, mq, lit ? K_BG : K_TEXT);
        x -= 4;
        if (!en_playing) {                       /* halted: two bars */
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

/* ---- the scene: the sky at the caravan's hour (sun or moon on its arc, stars at night), far dunes and near ones
 * drifting past at the camels' pace, the string of camels (riders on some, a rope between them) walking with the
 * beat or kneeling, palms and water at an oasis, the tent and the fire at camp, blowing sand in a storm */
#define HOR_Y 92                                 /* where the far dunes stand */
#define GND_Y 124                                /* the camels' feet */
#define BAND_Y 131                               /* the strip with the info line */

typedef struct {
    int16_t m;                                   /* minutes past midnight */
    uint16_t top, hor;                           /* the sky at the top and at the horizon */
    uint8_t lit;                                 /* daylight on the sand, 0..16 */
} skykey_t;
static const skykey_t SKYK[] = {
    {0, RGB(6, 8, 24), RGB(20, 22, 50), 0},
    {270, RGB(8, 10, 30), RGB(28, 28, 62), 0},
    {330, RGB(30, 34, 80), RGB(150, 96, 100), 3},
    {390, RGB(84, 112, 172), RGB(250, 182, 112), 9},
    {480, RGB(70, 128, 200), RGB(214, 214, 206), 14},
    {720, RGB(94, 150, 214), RGB(240, 232, 206), 16},
    {870, RGB(100, 150, 210), RGB(244, 226, 188), 16},
    {1050, RGB(76, 104, 170), RGB(246, 170, 100), 12},
    {1140, RGB(46, 44, 100), RGB(200, 96, 84), 5},
    {1230, RGB(14, 16, 44), RGB(40, 34, 72), 1},
    {1440, RGB(6, 8, 24), RGB(20, 22, 50), 0},
};
static void sky_at(int clock, uint16_t *top, uint16_t *hor, int *lit)
{
    int k = 0, t;
    while (k < (int)(sizeof SKYK / sizeof SKYK[0]) - 2 && clock >= SKYK[k + 1].m)
        k++;
    t = (clock - SKYK[k].m) * 16 / (SKYK[k + 1].m - SKYK[k].m);
    *top = mix(SKYK[k].top, SKYK[k + 1].top, t);
    *hor = mix(SKYK[k].hor, SKYK[k + 1].hor, t);
    *lit = SKYK[k].lit + (SKYK[k + 1].lit - SKYK[k].lit) * t / 16;
}

/* each route's sand by day: pale salt flats, orange crescents, red stone, grey hamada... */
static const uint16_t SAND[EN_NSTYLES] = {
    RGB(226, 200, 150),  /* Salt Road */
    RGB(232, 168, 96),   /* Barchan */
    RGB(214, 184, 130),  /* Tamarisk */
    RGB(206, 170, 128),  /* Indigo Veil */
    RGB(224, 190, 136),  /* Waterskin */
    RGB(176, 150, 124),  /* Hamada */
    RGB(222, 174, 116),  /* Frankincense */
    RGB(228, 196, 142),  /* Five Wells */
    RGB(212, 150, 92),   /* Khamsin */
    RGB(200, 172, 132),  /* Hobble Rope */
    RGB(222, 180, 120),  /* Saddle Blanket */
    RGB(218, 186, 134),  /* Date Stone */
};

static float scroll;                             /* how far the scene has drifted (px) */
static uint32_t scroll_ms;

static float dune(float x, float seed, float amp)
{
    return amp * (0.6f * fm_sinf(x * 0.021f + seed) + 0.4f * fm_sinf(x * 0.047f + seed * 2.1f) + 1.0f);
}

static void draw_sky(int clock, uint32_t now, uint16_t top, uint16_t hor, int lit)
{
    int32_t y;
    float dark = 1.0f - (float)lit / 16.0f;
    for (y = 0; y < HOR_Y; y++)
        cv_rect(0, y, 240, 1, mix(top, hor, y * 16 / HOR_Y));
    if (dark > 0.3f) {                           /* stars, more as it darkens, twinkling */
        uint32_t h = 0x53544152u + (uint32_t)proj.style * 7919u;
        int k, n = (int)(90.0f * (dark - 0.3f) / 0.7f);
        for (k = 0; k < n; k++) {
            int32_t sx, sy;
            uint32_t a;
            h = en_hash(h, (uint32_t)k);
            sx = (int32_t)(h % 240u);
            sy = (int32_t)((h >> 9) % (uint32_t)(HOR_Y - 14));
            a = 4u + (h >> 20) % 9u;
            if (((h >> 14) & 7u) == 0u)          /* a few twinkle */
                a = (uint32_t)((float)a * (0.55f + 0.45f * fm_sinf((float)((now + (h & 4095u)) % 2400u) * (FM_TWO_PI / 2400.0f))));
            px_blend(sx, sy, RGB(236, 236, 255), (uint32_t)((float)a * (dark - 0.2f)));
            if (((h >> 24) & 15u) == 0u) {       /* a bright one */
                px_blend(sx - 1, sy, RGB(220, 220, 255), 4u);
                px_blend(sx + 1, sy, RGB(220, 220, 255), 4u);
                px_blend(sx, sy - 1, RGB(220, 220, 255), 4u);
                px_blend(sx, sy + 1, RGB(220, 220, 255), 4u);
            }
        }
    }
    if (clock >= 330 && clock <= 1170) {         /* the sun, 5:30 to 19:30, low and orange at the ends */
        float t = (float)(clock - 330) / 840.0f, sx = 14.0f + 212.0f * t, sy = (float)HOR_Y - 4.0f - 72.0f * fm_sinf(FM_PI * t);
        float low = fm_clampf(1.0f - fm_sinf(FM_PI * t) * 2.2f, 0.0f, 1.0f);
        uint16_t c = mix(RGB(255, 246, 214), RGB(255, 150, 80), q16(low));
        glow(sx, sy, 22.0f, c, 0.35f + 0.25f * low);
        disc(sx, sy, 5.5f, c);
    } else {                                     /* the moon, a crescent */
        int m = clock >= 1170 ? clock - 1170 : clock + 270;
        float t = (float)m / 600.0f, mx = 20.0f + 200.0f * t, my = (float)HOR_Y - 10.0f - 62.0f * fm_sinf(FM_PI * t);
        uint16_t bg = mix(top, hor, (int)(my * 16.0f / (float)HOR_Y));
        glow(mx, my, 14.0f, RGB(200, 210, 240), 0.18f);
        disc(mx, my, 5.0f, RGB(236, 234, 214));
        disc(mx + 2.4f, my - 1.2f, 4.6f, bg);
    }
}

static void draw_dunes(int lit, uint16_t hor)
{
    int st = proj.style % EN_NSTYLES;
    uint16_t sand = mix(RGB(26, 24, 46), SAND[st], lit), far = mix(sand, hor, 7), near = mix(sand, RGB(20, 16, 24), 3);
    uint16_t lee = mix(near, RGB(12, 10, 20), 5);
    float sf = scroll * 0.18f, sn = scroll * 0.6f, seed = (float)st * 1.7f;
    int32_t x, y;
    for (x = 0; x < 240; x++) {                  /* far dunes: hazy, slow */
        int32_t t = HOR_Y - 14 - (int32_t)dune((float)x + sf, seed, 7.0f);
        cv_rect(x, t, 1, BAND_Y - t, far);
    }
    if (en_stage == ST_HEAT || (lit > 12 && en_storm < 0.1f))   /* the heat's haze on the horizon */
        for (y = HOR_Y - 12; y < HOR_Y + 6; y++) {
            int32_t x2;
            uint32_t a = (uint32_t)(en_stage == ST_HEAT ? 7 : 4) - (uint32_t)((y > HOR_Y - 3 ? y - (HOR_Y - 3) : HOR_Y - 3 - y) / 3);
            for (x2 = 0; x2 < 240; x2++)
                px_blend(x2, y, hor, a);
        }
    for (x = 0; x < 240; x++) {                  /* near dunes, the sun's side lighter */
        float a = (float)x + sn, h0 = dune(a, seed + 4.0f, 5.0f), h1 = dune(a + 1.0f, seed + 4.0f, 5.0f);
        int32_t t = 106 - (int32_t)h0;
        cv_rect(x, t, 1, BAND_Y - t, near);
        if (h1 <= h0)                            /* the lee side, shaded just under the crest */
            cv_rect(x, t, 1, 7, mix(near, lee, 5));
    }
    {                                            /* ripples in the sand, drifting past */
        int k;
        for (k = 0; k < 26; k++) {
            uint32_t h = en_hash(0x52495050u, (uint32_t)k);
            int32_t rx = (int32_t)((float)(h % 300u) - fm_floorf(scroll) + 3000.0f) % 300 - 30;
            int32_t ry = 110 + (int32_t)((h >> 10) % (uint32_t)(BAND_Y - 112)), w = 6 + (int32_t)((h >> 18) % 12u);
            cv_rect(rx, ry, w, 1, mix(near, lee, 6));
        }
    }
    cv_rect(0, BAND_Y, 240, MAIN_H - BAND_Y, RGB(24, 18, 16));
    cv_rect(0, BAND_Y, 240, 1, mix(near, RGB(24, 18, 16), 10));
}

static void draw_palm(float x, float base, float h, uint16_t c, uint32_t now, float k)
{
    float tx = x + h * 0.18f, ty = base - h, sw = 0.8f * fm_sinf((float)(now % 5000u) * (FM_TWO_PI / 5000.0f) + k);
    int i;
    rod(x, base, x + h * 0.05f, base - h * 0.5f, 1.3f, c);
    rod(x + h * 0.05f, base - h * 0.5f, tx, ty, 1.1f, c);
    for (i = 0; i < 6; i++) {                    /* the fronds, drooping */
        float an = -FM_PI + (float)i * (FM_PI / 5.0f), dx = fm_cosf(an) * 11.0f, dy = fm_sinf(an) * 5.0f;
        float ex = tx + dx + sw, ey = ty + dy + 6.0f - fm_fabsf(dx) * 0.15f;
        rod(tx, ty, tx + dx * 0.55f + sw * 0.5f, ty + dy * 0.8f - 1.0f, 0.9f, c);
        rod(tx + dx * 0.55f + sw * 0.5f, ty + dy * 0.8f - 1.0f, ex, ey, 0.7f, c);
    }
}

static void draw_oasis(int lit, uint16_t top, uint32_t now)
{
    uint16_t c = mix(RGB(10, 14, 20), RGB(40, 76, 44), lit / 2), water = mix(top, RGB(120, 170, 200), 6);
    int32_t y;
    for (y = 0; y < 6; y++) {                    /* the pool, the sky in it */
        int32_t w = 34 - (y - 3) * (y - 3) * 3;
        cv_rect(150 - w, 107 + y, 2 * w, 1, mix(water, RGB(20, 30, 40), y * 2));
    }
    cv_rect(124, 109, 22, 1, mix(water, RGB(255, 255, 255), 6));
    draw_palm(104.0f, 108.0f, 34.0f, c, now, 0.0f);
    draw_palm(176.0f, 107.0f, 40.0f, c, now, 1.3f);
    draw_palm(196.0f, 109.0f, 26.0f, c, now, 2.2f);
    draw_palm(122.0f, 106.0f, 22.0f, c, now, 3.1f);
}

static void draw_camp(int lit, uint32_t now)
{
    uint16_t c = mix(RGB(16, 12, 18), RGB(120, 84, 60), lit / 2);
    float fire = en_stage == ST_CAMP ? 1.0f : en_stage == ST_NIGHT ? 0.55f : 0.3f;
    float fl = 0.8f + 0.2f * fm_sinf((float)(now % 900u) * (FM_TWO_PI / 900.0f)) * fm_sinf((float)(now % 1300u) * (FM_TWO_PI / 1300.0f));
    int32_t y;
    for (y = 0; y < 22; y++) {                   /* the tent */
        int32_t w = 4 + y * 13 / 10;
        cv_rect(214 - w, 104 + y, 2 * w, 1, c);
    }
    cv_rect(212, 114, 4, 12, mix(c, RGB(0, 0, 0), 8));
    rod(214.0f, 104.0f, 214.0f, 99.0f, 0.6f, c);
    glow(178.0f, 122.0f, 26.0f * fl, RGB(255, 150, 60), 0.45f * fire);   /* the fire */
    disc(178.0f, 123.0f, 2.6f * fire * fl + 0.8f, RGB(255, 190, 90));
    disc(177.0f, 120.5f - fl, 1.6f * fire, RGB(255, 236, 170));
    rod(173.0f, 125.0f, 183.0f, 124.0f, 0.7f, RGB(40, 24, 16));
}

/* a camel: its feet at (cx, gy), facing right; walking with the gait's phase, or kneeling */
static void draw_camel(float cx, float gy, float ph, int kneel, int rider, uint16_t c)
{
    float by = kneel ? gy - 7.0f : gy - 13.0f - 0.8f * fm_fabsf(fm_sinf(ph * FM_TWO_PI));
    int k;
    if (!kneel)
        for (k = 0; k < 4; k++) {                /* legs: the far pair a step out of phase */
            float lx = cx + (k < 2 ? -5.0f : 5.0f), sw = 3.2f * fm_sinf((ph + (k & 1 ? 0.5f : 0.0f) + (k < 2 ? 0.25f : 0.0f)) * FM_TWO_PI);
            rod(lx, by + 2.0f, lx + sw * 0.4f, by + 7.0f, 0.9f, c);
            rod(lx + sw * 0.4f, by + 7.0f, lx + sw, gy - 0.5f, 0.75f, c);
        }
    else
        cv_rect((int32_t)cx - 8, (int32_t)gy - 2, 17, 2, c);
    for (k = 0; k < 7; k++)                      /* the shadow */
        px_blend((int32_t)cx - 7 + k * 2, (int32_t)gy + 1, RGB(0, 0, 0), 4u);
    disc(cx - 4.0f, by, 4.2f, c);                /* the body and the hump */
    disc(cx + 4.0f, by, 4.0f, c);
    disc(cx, by - 3.5f, 4.6f, c);
    rod(cx + 7.0f, by - 1.0f, cx + 11.5f, by - (kneel ? 11.0f : 8.0f), 1.4f, c);   /* the neck, the head */
    rod(cx + 11.5f, by - (kneel ? 11.0f : 8.0f), cx + 15.5f, by - (kneel ? 10.0f : 7.0f), 1.3f, c);
    rod(cx - 8.0f, by - 1.0f, cx - 9.5f, by + 4.0f, 0.5f, c);    /* the tail */
    if (rider) {
        disc(cx, by - 10.0f, 2.0f, c);           /* a head wrapped, a robe */
        cv_rect((int32_t)cx - 2, (int32_t)(by - 9.0f), 5, 4, c);
    }
}

static void draw_caravan(int lit, uint32_t now)
{
    int n = uw.camels < 3 ? 3 : uw.camels > 9 ? 9 : uw.camels, i;
    int kneel = en_pace < 0.12f;
    uint16_t c = mix(RGB(10, 10, 22), RGB(34, 24, 22), lit);
    float x0 = 200.0f, gap = n > 6 ? 21.0f : 26.0f;
    (void)now;
    for (i = n - 1; i >= 0; i--) {
        float cx = x0 - gap * (float)i, ph = en_walk - (float)i * 0.13f;
        uint32_t h = en_hash(0x43414D4Cu + proj.style, (uint32_t)i);
        if (i < n - 1 && !kneel)                 /* the rope to the camel behind */
            rod(cx - 9.0f, GND_Y - 13.0f, cx - gap + 14.0f, GND_Y - 19.0f, 0.4f, c);
        draw_camel(cx, (float)GND_Y, ph, kneel, !kneel && (i == 0 || (h & 3u) == 1u), c);
    }
}

static void draw_storm(uint32_t now)
{
    float s = en_storm;
    int32_t y, k;
    uint16_t dust = RGB(196, 150, 100);
    if (s < 0.02f)
        return;
    for (y = 0; y < BAND_Y; y++) {               /* the air thick with sand, thickest low */
        uint32_t a = (uint32_t)(s * (6.0f + 6.0f * (float)y / (float)BAND_Y));
        int32_t x;
        for (x = (y & 1); x < 240; x += 2)
            px_blend(x, y, dust, a);
    }
    for (k = 0; k < 60; k++) {                   /* streaks blowing past */
        uint32_t h = en_hash(0x53414E44u, (uint32_t)k);
        uint32_t sp = 160u + h % 200u;
        int32_t sx = 260 - (int32_t)(((now * sp / 1000u) + (h >> 8)) % 300u), sy = (int32_t)((h >> 16) % (uint32_t)BAND_Y);
        int32_t w = 6 + (int32_t)((h >> 24) % 12u), x;
        for (x = 0; x < w; x++)
            px_blend(sx + x, sy, RGB(236, 206, 160), (uint32_t)(s * (float)(10 - x * 8 / w)));
    }
}

static void draw_info(void)                      /* along the bottom: the maqam on its tonic; the hour, the stage, the day */
{
    char t[40], *e;
    int32_t w;
    e = cat_s(t, EN_NOTE_NAME[en_style_tonic(proj.style, uw.mode) % 12]);
    e = cat_s(e, " ");
    e = cat_s(e, en_style_maqam(proj.style, uw.mode));
    if (en_iqa != IQ_NONE && en_playing) {
        e = cat_s(e, "  ");
        cat_s(e, EN_IQA_NAME[en_iqa]);
    }
    cv_text(6, BAND_Y - 1, &FONT_XS, t, RGB(190, 160, 120));
    e = cat_s(t, "");
    *e++ = (char)('0' + uw.clock / 600u);
    *e++ = (char)('0' + uw.clock / 60u % 10u);
    *e++ = ':';
    *e++ = (char)('0' + uw.clock % 60u / 10u);
    *e++ = (char)('0' + uw.clock % 10u);
    e = cat_s(e, "  ");
    e = cat_s(e, EN_STAGE_NAME[en_stage % ST_NSTAGE]);
    e = cat_s(e, "  day ");
    cat_u(e, (uint32_t)uw.day);
    w = text_w(&FONT_XS, t);
    cv_text(234 - w, BAND_Y - 1, &FONT_XS, t, RGB(190, 160, 120));
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms, pms = plat_ms();
    uint16_t top, hor;
    int lit, st;
    en_world_get(&uw);
    st = en_stage;
    if (scroll_ms)
        scroll += en_pace * (float)(pms - scroll_ms) * 0.012f;
    scroll_ms = pms;
    if (scroll > 30000.0f)
        scroll -= 30000.0f;
    sky_at(uw.clock % 1440, &top, &hor, &lit);
    top = mix(top, RGB(150, 116, 84), q16(en_storm * 0.8f));   /* a storm browns the sky */
    hor = mix(hor, RGB(196, 150, 100), q16(en_storm * 0.8f));
    draw_sky(uw.clock % 1440, now, top, hor, lit);
    draw_dunes(lit, hor);
    if (st == ST_OASIS)
        draw_oasis(lit, top, now);
    if (st == ST_CAMP || st == ST_NIGHT || st == ST_DAWN)
        draw_camp(lit, now);
    draw_caravan(lit, now);
    draw_storm(now);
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
    case B_HOME: L("THE CARAVAN"); L("PACE, DAY, OASES,"); L(" STORMS"); break;
    case B_ENV: L("THE ROOM"); L("SPACE, TONE, WIDTH,"); L(" ORNAMENT"); break;
    case B_GLO: L("THE SETUP"); L("DESERT, HOUR,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("OUD, NEY, DRUMS, DRONE"); L("HOME GOES BACK"); break;
    case B_EDIT: L("THE MUSICIANS PLAY ON"); L("TO THE NEXT TUNE"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY ROUTE"); L("KEEP HOLDING: THIS ROUTE'S"); L(" KNOBS BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE ROUTE"); L("ALGORITHM: THE DESERT"); L("KEYS: PLAY THE OUD"); break;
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


/* the lights: the page's button, PLAY; the maqam's notes (the nearest semitone) on the keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = 0;
    int d;
    for (d = 0; d < 7; d++)
        pcs |= 1u << en_cents_pc(en_deg_cents(proj.style, uw.mode, d));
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
 * most every 5 minutes; the journey at most hourly. Both at a lull: no melody note begun for a second and a half,
 * or resting. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static int lull(void)
{
    if (!en_playing)
        return 1;
    return en_now_ms - en_last_note_ms >= 1500u;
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
 * knob as it turns; a help card as it comes up; the route as it changes; playing and resting; what a button did
 * (say). WHERE is the whole screen in two: the page and the header, then the journey. */
static struct {
    uint8_t view, help, started, stage;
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
    sp_cat(". Route ");
    sp_cat(en_style_name(proj.style));
    sp_cat(sp_tp.playing ? ", playing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}

static void sp_record(void)                      /* WHERE's second part: the route, its maqam, the hour, the stage, the day */
{
    char t[16];
    sp_n = 0;
    sp_buf[0] = 0;
    en_world_get(&uw);
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_maqam(proj.style, uw.mode));
    sp_cat(" on ");
    sp_cat(EN_NOTE_NAME[en_style_tonic(proj.style, uw.mode) % 12]);
    sp_cat(". ");
    cat_clock(t, uw.clock % 1440);
    sp_cat(t);
    sp_cat(", ");
    sp_cat(EN_STAGE_NAME[en_stage % ST_NSTAGE]);
    sp_cat(", day ");
    sp_int((uint32_t)uw.day);
    sp_cat(". Oases ");
    sp_int(uw.oases);
    sp_cat(", storms ");
    sp_int(uw.storms);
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
    sp_cat("CARAVAN ");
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
        sp.stage = en_stage;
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
    if (en_stage != sp.stage) {                  /* the caravan reaches an oasis, makes camp, a storm comes... */
        sp.stage = en_stage;
        if (en_playing)
            ann_say(EN_STAGE_NAME[en_stage % ST_NSTAGE], 0, 0);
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
/* every page, knob value, help card, table and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"THE MUSICIANS", "PLAY ON"}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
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
    for (x = 0; x < NSTYLES * 2; x++) {          /* WHERE: every route, playing, resting, unsaved */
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
        en_param_text(P_DESERT, x, o);
        msg_text("DESERT", o, t);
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


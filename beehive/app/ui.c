/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * BEEHIVE: ashtonwallen, 2026 */
/* BEEHIVE's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE and GLASS HARP: its knobs, help
 * cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the host simulator
 * includes it too.
 *
 *   PLAY           playing / resting                 EDIT   a scout comes home and dances
 *   PRESETS        the hive (each kept as left)      ALGORITHM     the garden's level (the mix's Garden)
 *   HOME ENV GLO   the pages: Hive, Air, Season      FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           plant a flower (its note chimes; the foragers visit it, and it pulls the harmony its way)
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the hive's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_HIVE, V_AIR, V_SEASON, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Hive", "Air", "Season", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_COLONY, P_PACE, P_FORAGERS, P_BUZZ},
    {P_ROOM, P_GLIDE, P_TONE, P_WIDTH},
    {P_DAY, P_EVENTS, P_TOUCH, K_LEDS},
    {P_MHUM, P_MFLIGHT, P_MDANCE, P_MGARDEN},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Colony", "Pace", "Foragers", "Buzz"},
    {"Room", "Glide", "Tone", "Width"},
    {"Day", "Events", "Touch", "Lights"},
    {"Hum", "Flight", "Dance", "Garden"},
};

/* the screen's colours: dark propolis, wax, honey and pollen, a clover-green for the hum */
#define K_BG RGB(16, 12, 8)
#define K_PANEL RGB(44, 34, 22)
#define K_LINE RGB(70, 56, 38)
#define K_DIM RGB(150, 136, 112)
#define K_TEXT RGB(244, 236, 216)
#define K_ACC RGB(240, 186, 60)
#define K_SOFT RGB(170, 214, 140)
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
static void set_style(int i)                    /* the hive playing kept as it is; hive i as it was left */
{
    project_style(i);
    project_apply();
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
    say_as("BEEHIVE", en_style_name(proj.style), 0);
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
        say("A SCOUT", "DANCES");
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

/* MIDI in (USB and the TRS jack): notes plant flowers too */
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
    for (i = 0; i < NKEYS; i++)                  /* a key: a flower planted (key 0 is F3) */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: the garden's level, from any page */
        char t[12];
        turn(EN_ALGO, P_MGARDEN, e);
        en_param_text(P_MGARDEN, proj.par[P_MGARDEN], t);
        if (ui.view == V_MIX) {
            ui.touched = 3;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("GARDEN", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_style(proj.style + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                       /* held: the hive's knobs back to its recipe (not saved) */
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
/* three bands: the header (28 px), the hive and the garden (144), the knobs (68) */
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


/* the header: the hive in a tag; on the right the battery, unsaved, the chord in a pill, resting */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_chord << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 |
                                                   (uint32_t)(en_mode != M_INSIDE) << 20),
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
        cat_s(t, en_chord_name(proj.style, en_chord));   /* the chord the hive hums */
        w = text_w(&FONT_S, t) + 10;
        x -= w;
        cv_round(x, 6, w, 17, 5, en_playing ? K_SOFT : K_LINE);
        text_c(x + w / 2, 6, &FONT_S, t, K_BG);
        x -= text_w(&FONT_XS, "HUM") + 4;
        cv_text(x, 8, &FONT_XS, "HUM", K_DIM);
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

/* ---- the scene: the hive cut away (its comb: honey, pollen and brood in the cells, bees at work, a scout dancing,
 * queen cells), the entrance, and the garden outside (the sky by the hive's time of day, the sun or the moon, a
 * hedge and grass by the season, the flowers in bloom, planted ones in front, foragers flying to them and back,
 * rain, a swarm lifting away) */
#define HX0 4                                    /* the hive's box */
#define HX1 104
#define HY0 12
#define HY1 124
#define CX0 12                                   /* its comb */
#define CX1 96
#define CY0 20
#define CY1 112
#define ENT_X 104                                /* the entrance, on the garden side */
#define ENT_Y 119
#define GX0 104                                  /* the garden */
#define GROUND_Y 96
#define STRIP_Y 128                              /* the line along the bottom */
#define DANCE_X 54.0f
#define DANCE_Y 68.0f
static en_world_t uw;                            /* the world, as last read */

/* the flowers: each kind's colour and shape (0 a ring of petals, 1 a spike, 2 a cluster, 3 a cup) */
static const uint16_t FL_COL[EN_NSPECIES + EN_NPLANTK] = {
    RGB(170, 110, 230), RGB(246, 244, 240), RGB(236, 220, 90), RGB(250, 212, 40), RGB(250, 206, 214),
    RGB(244, 240, 232), RGB(236, 196, 214), RGB(226, 232, 150), RGB(240, 200, 214), RGB(160, 130, 230),
    RGB(90, 140, 250), RGB(150, 150, 240), RGB(200, 150, 210), RGB(214, 90, 170), RGB(190, 210, 90),
    RGB(255, 200, 30), RGB(170, 200, 250), RGB(236, 50, 40), RGB(236, 110, 190), RGB(190, 160, 240),
    RGB(252, 252, 250), RGB(240, 130, 160),
    RGB(250, 140, 200), RGB(190, 90, 200), RGB(110, 90, 230), RGB(250, 150, 30), RGB(150, 150, 230),
    RGB(176, 110, 220)};
static const uint8_t FL_SHAPE[EN_NSPECIES + EN_NPLANTK] = {3, 0, 1, 0, 0, 2, 2, 2, 0, 1, 0, 2, 2, 1, 2,
                                                          0, 1, 3, 1, 0, 3, 1, 0, 1, 1, 0, 1, 2};

/* each hive's place: its box (the wood, or straw, stone, paint), the hedge behind, the ground's tint, blossom on
 * the hedge (0: none) */
static const struct {
    uint16_t box, hedge, ground, speck;
} PLACE[EN_NSTYLES] = {
    {RGB(206, 166, 88), RGB(40, 70, 30), RGB(120, 150, 70), 0},                /* Straw Skep: a straw hive */
    {RGB(150, 106, 58), RGB(70, 110, 40), RGB(110, 150, 60), RGB(230, 230, 150)},   /* Lime Walk: the limes */
    {RGB(130, 96, 60), RGB(60, 50, 60), RGB(130, 100, 120), 0},              /* Ling Heather: a moor */
    {RGB(150, 146, 136), RGB(50, 66, 40), RGB(110, 130, 70), 0},             /* Bee Bole: a stone wall */
    {RGB(150, 106, 58), RGB(44, 70, 40), RGB(100, 130, 150), 0},             /* Phacelia: a blue field */
    {RGB(120, 84, 50), RGB(26, 50, 26), RGB(130, 116, 70), 0},               /* Ivy Flow: autumn */
    {RGB(226, 222, 206), RGB(40, 70, 34), RGB(100, 140, 60), 0},             /* Cut Comb: a white hive */
    {RGB(140, 100, 60), RGB(50, 50, 44), RGB(110, 126, 70), RGB(250, 250, 246)},   /* Blackthorn Week: blossom */
    {RGB(200, 150, 80), RGB(50, 90, 40), RGB(100, 160, 60), 0},              /* Play Flight: bright */
    {RGB(150, 106, 58), RGB(40, 76, 36), RGB(110, 150, 70), RGB(246, 220, 230)},   /* Clover Ley */
    {RGB(170, 120, 66), RGB(70, 76, 40), RGB(150, 140, 80), 0},              /* Thyme Bank: a dry bank */
    {RGB(110, 150, 190), RGB(40, 80, 40), RGB(100, 150, 70), RGB(250, 200, 220)},  /* Queen Cup: a painted hive */
};
#define PL PLACE[en_style_sky(proj.style) % EN_NSTYLES]

static void lerp_rgb(uint16_t *c, uint16_t a, uint16_t b, float t) { *c = mix(a, b, q16(t)); }
static void sky_cols(float tod, uint16_t *top, uint16_t *hor)
{
    static const float T[8] = {0.0f, 0.2f, 0.25f, 0.32f, 0.76f, 0.83f, 0.89f, 1.0f};
    static const uint16_t TOP[8] = {RGB(8, 12, 30), RGB(8, 12, 30), RGB(60, 58, 108), RGB(86, 146, 214),
                                    RGB(86, 146, 214), RGB(70, 56, 116), RGB(10, 14, 34), RGB(8, 12, 30)};
    static const uint16_t HOR[8] = {RGB(22, 26, 52), RGB(22, 26, 52), RGB(244, 150, 110), RGB(188, 218, 238),
                                    RGB(188, 218, 238), RGB(250, 148, 76), RGB(30, 30, 62), RGB(22, 26, 52)};
    int i;
    for (i = 0; i < 7 && tod >= T[i + 1]; i++)
        ;
    {
        float x = (tod - T[i]) / (T[i + 1] - T[i]);
        lerp_rgb(top, TOP[i], TOP[i + 1], x);
        lerp_rgb(hor, HOR[i], HOR[i + 1], x);
    }
}
static uint16_t season_green(float s)            /* the hedge and the grass through the year */
{
    static const uint16_t G[9] = {RGB(110, 140, 76), RGB(100, 160, 70), RGB(84, 150, 60), RGB(70, 136, 52),
                                  RGB(66, 124, 48), RGB(110, 126, 54), RGB(150, 112, 50), RGB(104, 96, 80),
                                  RGB(110, 140, 76)};
    float x = s * 8.0f;
    int i = (int)x;
    i = i < 0 ? 0 : i > 7 ? 7 : i;
    return mix(G[i], G[i + 1], q16(x - (float)i));
}

static void draw_garden(uint32_t now)
{
    float tod = en_tod, light = en_light, rain = en_rain, s = en_season;
    uint16_t top, hor, grn = season_green(s), dark, gro = mix(grn, PL.ground, 7);
    int32_t y, x, k;
    sky_cols(tod, &top, &hor);
    top = mix(top, RGB(96, 102, 112), q16(rain * 0.6f * (0.3f + 0.7f * light)));
    hor = mix(hor, RGB(140, 146, 152), q16(rain * 0.6f * (0.3f + 0.7f * light)));
    dark = mix(top, RGB(0, 0, 0), 6);
    for (y = 0; y < GROUND_Y; y++)               /* the sky */
        cv_rect(GX0, y, 240 - GX0, 1, mix(top, hor, y * 16 / GROUND_Y));
    if (light < 0.6f) {                          /* stars */
        uint32_t h = 0x53544152u;
        for (k = 0; k < 26; k++) {
            uint32_t tw;
            h = en_hash(h, (uint32_t)k);
            tw = (h >> 20) & 7u;
            px_blend(GX0 + 2 + (int32_t)(h % 132u), 2 + (int32_t)((h >> 8) % 70u), RGB(236, 236, 250),
                     (uint32_t)((1.0f - light / 0.6f) * (float)(6u + ((now / 400u + tw) % 5u) * 2u)));
        }
    }
    if (light > 0.02f) {                         /* the sun on its arc */
        float p = fm_clampf((tod - 0.215f) / 0.645f, 0.0f, 1.0f), sx = 112.0f + p * 122.0f;
        float sy = 88.0f - fm_sinf(p * FM_PI) * 70.0f;
        glow(sx, sy, 16.0f, RGB(255, 230, 160), 0.55f * light * (1.0f - 0.8f * rain));
        disc(sx, sy, 4.5f, mix(RGB(255, 200, 120), RGB(255, 244, 200), q16(fm_sinf(p * FM_PI))));
    } else {                                     /* the moon */
        float tt = tod < 0.5f ? tod + 1.0f : tod, p = fm_clampf((tt - 0.86f) / 0.355f, 0.0f, 1.0f);
        float mx = 112.0f + p * 122.0f, my = 80.0f - fm_sinf(p * FM_PI) * 60.0f;
        glow(mx, my, 9.0f, RGB(200, 210, 240), 0.25f * (1.0f - rain));
        disc(mx, my, 3.5f, RGB(232, 232, 216));
        disc(mx + 1.4f, my - 0.8f, 2.8f, mix(top, hor, (int)(my * 16.0f / (float)GROUND_Y)));
    }
    {                                            /* the hedge along the back */
        uint32_t h = 0x48454447u;
        uint16_t hc = mix(mix(grn, PL.hedge, 10), dark, q16((1.0f - light) * 0.8f));
        for (x = GX0; x < 240; x++) {
            int32_t hh;
            if ((x & 3) == 0)
                h = en_hash(h, (uint32_t)x);
            hh = 9 + (int32_t)(h % 7u) + (int32_t)(4.0f * fm_sinf((float)x * 0.11f));
            cv_rect(x, GROUND_Y - hh, 1, hh, hc);
            if (PL.speck && (h >> 20 & 3u) == 0 && s < 0.4f)   /* (blossom on it in spring) */
                px_blend(x, GROUND_Y - hh + 2 + (int32_t)(h >> 24 & 3u), PL.speck, (uint32_t)(12.0f * light));
        }
    }
    for (y = GROUND_Y; y < STRIP_Y; y++) {       /* the grass */
        uint16_t c = mix(gro, mix(gro, RGB(30, 50, 20), 8), (y - GROUND_Y) * 16 / (STRIP_Y - GROUND_Y));
        c = mix(c, RGB(206, 220, 232), q16(en_cold * 0.45f));   /* (frost) */
        cv_rect(GX0, y, 240 - GX0, 1, mix(c, RGB(10, 16, 12), q16((1.0f - light) * 0.75f)));
    }
    {
        uint32_t h = 0x47524153u;
        uint16_t tc = mix(mix(gro, RGB(200, 230, 140), 5), RGB(10, 16, 12), q16((1.0f - light) * 0.75f));
        for (k = 0; k < 40; k++) {
            int32_t gx, gy;
            h = en_hash(h, (uint32_t)k);
            gx = GX0 + 2 + (int32_t)(h % 134u);
            gy = GROUND_Y + 3 + (int32_t)((h >> 8) % 28u);
            px_blend(gx, gy, tc, 9u);
            px_blend(gx + 1, gy - 1, tc, 6u);
        }
    }
}

/* a flower: its stem and leaves, and as it blooms its head (b 0..1) */
static void flower_xy(int i, float *fx, float *fy)   /* where a flower's head is: the five, then those planted */
{
    if (i < EN_NCH) {
        uint32_t h = en_hash(0x464C5752u, (uint32_t)(proj.style * 8 + i));
        *fx = 122.0f + (float)i * 25.0f + (float)(h % 5u);
        *fy = (float)GROUND_Y - 6.0f + (float)((i & 1) * 10) - (float)(h >> 8 & 3u);
    } else {
        const en_plant_t *p = &uw.plant[(i - EN_NCH) % EN_NPLANT];
        *fx = 112.0f + (float)p->x * 120.0f / 255.0f;
        *fy = 112.0f + (float)((i & 1) * 5);
    }
}
static void draw_flower(int kind, float fx, float fy, float b, float shade, int hot, uint32_t now)
{
    uint16_t c = mix(FL_COL[kind % (EN_NSPECIES + EN_NPLANTK)], RGB(10, 14, 24), q16(shade));
    uint16_t stem = mix(RGB(70, 130, 50), RGB(8, 14, 10), q16(shade));
    float base = fy + (fy < 108.0f ? 16.0f : 11.0f), r = 1.6f + 2.2f * b;
    int k;
    rod(fx, base, fx, fy + 1.0f, 0.6f, stem);
    disc(fx - 2.2f, base - 5.0f, 1.4f, stem);
    disc(fx + 2.0f, base - 8.0f, 1.2f, stem);
    if (b < 0.05f) {                             /* a bud */
        disc(fx, fy + 1.5f, 1.4f, mix(stem, c, 4));
        return;
    }
    if (hot)
        glow(fx, fy, 7.0f + 2.0f * fm_sinf((float)(now % 2000u) * 0.00314f), c, 0.35f);
    switch (FL_SHAPE[kind % (EN_NSPECIES + EN_NPLANTK)]) {
    case 0:                                      /* a ring of petals round a centre */
        for (k = 0; k < 6; k++) {
            float a = (float)k * (FM_TWO_PI / 6.0f);
            disc(fx + fm_cosf(a) * r * 1.1f, fy + fm_sinf(a) * r * 1.1f, 0.9f + 1.0f * b, c);
        }
        disc(fx, fy, 1.0f + 0.8f * b, kind == 15 ? RGB(90, 50, 20) : RGB(250, 200, 60));
        break;
    case 1:                                      /* a spike */
        for (k = 0; k < 5; k++)
            disc(fx + (k & 1 ? 0.7f : -0.7f), fy + 4.0f - (float)k * 2.4f * (0.6f + 0.4f * b), 1.7f - 0.18f * (float)k,
                 c);
        break;
    case 2:                                      /* a cluster */
        for (k = 0; k < 6; k++) {
            float a = (float)k * 1.9f;
            disc(fx + fm_cosf(a) * r, fy + fm_sinf(a) * r * 0.8f, 1.1f + 0.5f * b, c);
        }
        disc(fx, fy, 1.3f, c);
        break;
    default:                                     /* a cup */
        disc(fx, fy, 2.0f + 1.4f * b, c);
        disc(fx, fy - 1.0f, 1.1f + 0.7f * b, mix(c, RGB(40, 20, 30), 5));
        break;
    }
}

static void draw_flowers(uint32_t now)
{
    int i;
    float shade = (1.0f - en_light) * 0.7f, fx, fy;
    int hot = en_dance_on ? en_dance_flower : 255;
    for (i = 0; i < EN_NCH; i++) {               /* the hive's five, by the season */
        flower_xy(i, &fx, &fy);
        draw_flower(en_flower_kind(proj.style, i), fx, fy, en_flower_bloom(proj.style, i, en_season), shade,
                    hot == i, now);
    }
    for (i = 0; i < uw.nplant && i < EN_NPLANT; i++)   /* those planted, in front */
        if (uw.plant[i].life) {
            flower_xy(EN_NCH + i, &fx, &fy);
            draw_flower(EN_NSPECIES + uw.plant[i].kind, fx, fy, fm_minf((float)uw.plant[i].life / 30.0f, 1.0f), shade,
                        hot == EN_NCH + i, now);
        }
}

/* a bee: wings a pale blur, a dark head, a striped amber body (sz: its size, 1 on the comb) */
static void bee(float x, float y, float a, float sz)
{
    uint32_t al = (uint32_t)(a * 16.0f);
    if (al < 2u)
        return;
    disc(x - 0.2f * sz, y - 1.6f * sz, 1.2f * sz, mix(K_BG, RGB(226, 236, 246), (int)(al * 9u / 16u)));
    disc(x + 1.0f * sz, y - 1.5f * sz, 1.0f * sz, mix(K_BG, RGB(226, 236, 246), (int)(al * 9u / 16u)));
    disc(x + 1.3f * sz, y + 0.2f * sz, 1.55f * sz, mix(K_BG, RGB(246, 186, 40), (int)al));
    disc(x + 1.5f * sz, y + 0.2f * sz, 0.45f * sz, mix(K_BG, RGB(50, 32, 14), (int)al));
    disc(x - 0.6f * sz, y + 0.1f * sz, 1.25f * sz, mix(K_BG, RGB(56, 38, 18), (int)al));
}

/* the comb: wax, and in its cells honey (capped at the top), pollen round the brood, the brood in the middle */
static void draw_hive(uint32_t now)
{
    int32_t y, row, col;
    float honey = (float)uw.honey * 0.001f, pop = (float)uw.pop * 0.001f, light = en_light;
    /* the box: a roof, the walls, the comb behind glass */
    int dk = q16((1.0f - light) * 0.6f);         /* (the box darker at night) */
    for (y = 4; y < HY0; y++) {
        int32_t in = (HY0 - y) / 2;
        cv_rect(HX0 - 2 + in, y, HX1 - HX0 + 4 - 2 * in, 1,
                mix(mix(RGB(120, 96, 70), RGB(80, 60, 44), (y - 4) * 2), K_BG, dk));
    }
    cv_rect(HX0, HY0, HX1 - HX0, HY1 - HY0, mix(PL.box, K_BG, dk));
    cv_rect(HX0 + 2, HY0 + 2, HX1 - HX0 - 4, HY1 - HY0 - 4, mix(mix(PL.box, RGB(40, 24, 10), 4), K_BG, dk));
    cv_rect(CX0 - 2, CY0 - 2, CX1 - CX0 + 4, CY1 - CY0 + 4, RGB(90, 60, 30));
    cv_rect(CX0, CY0, CX1 - CX0, CY1 - CY0, RGB(206, 158, 70));      /* the wax */
    for (row = 0; row < 12; row++)
        for (col = 0; col < 10; col++) {
            int32_t cx = CX0 + 5 + col * 9 + (row & 1) * 4, cy = CY0 + 5 + row * 8, dy;
            float nx = (float)(cx - CX0) / (float)(CX1 - CX0), ny = (float)(cy - CY0) / (float)(CY1 - CY0);
            float ex = (nx - 0.5f) / (0.24f + 0.2f * pop), ey = (ny - 0.62f) / (0.2f + 0.2f * pop), d = ex * ex + ey * ey;
            uint32_t h = en_hash(0x434F4D42u, (uint32_t)(row * 16 + col));
            uint16_t c;
            int larva = 0, shine = 0;
            if (cx + 4 > CX1 || cy + 4 > CY1)
                continue;
            if (d < 1.0f) {                      /* brood: capped, or a larva curled in its cell */
                larva = (h & 3u) == 0;
                c = larva ? RGB(246, 238, 220) : RGB(188, 132, 70);
            } else if (d < 1.6f && (h & 1u)) {   /* pollen */
                static const uint16_t P[4] = {RGB(236, 150, 40), RGB(240, 200, 60), RGB(176, 90, 40), RGB(200, 170, 90)};
                c = P[h >> 4 & 3u];
            } else if (ny < 0.12f + 0.5f * honey) {   /* honey: capped at the top, glistening below */
                if (ny < (0.12f + 0.5f * honey) * 0.65f)
                    c = RGB(244, 226, 160);
                else {
                    c = RGB(214, 136, 30);
                    shine = 1;
                }
            } else
                c = RGB(84, 52, 22);
            for (dy = -4; dy <= 4; dy++) {
                int32_t hw = dy >= -2 && dy <= 2 ? 3 : dy == -3 || dy == 3 ? 2 : 1;
                cv_rect(cx - hw, cy + dy, 2 * hw + 1, 1, c);
            }
            if (larva) {
                px_blend(cx - 1, cy, RGB(200, 180, 150), 10u);
                px_blend(cx, cy + 1, RGB(200, 180, 150), 10u);
                px_blend(cx + 1, cy, RGB(200, 180, 150), 10u);
            }
            if (shine)
                px_blend(cx - 1, cy - 2, RGB(255, 236, 170), 12u);
        }
    /* queen cells hang at the comb's foot in the swarming season; one piping rings */
    if (en_season > 0.2f && en_season < 0.62f && uw.pop > 700) {
        int q;
        for (q = 0; q < 2; q++) {
            float qx = 30.0f + (float)q * 34.0f, qy = (float)CY1 - 3.0f;
            disc(qx, qy, 2.4f, RGB(196, 150, 84));
            disc(qx, qy + 3.0f, 2.0f, RGB(180, 132, 70));
        }
    }
    {
        int i;
        for (i = 0; i < EN_NFLY; i++)
            if (en_fly[i].on && en_fly[i].dir == 2) {   /* piping: rings from the cell */
                float r = (float)(now % 600u) * 0.02f + 2.0f;
                int k;
                for (k = 0; k < 20; k++) {
                    float a = (float)k * (FM_TWO_PI / 20.0f);
                    px_blend((int32_t)(30.0f + fm_cosf(a) * r), (int32_t)((float)CY1 - 3.0f + fm_sinf(a) * r),
                             RGB(255, 250, 230), (uint32_t)(12.0f * en_fly[i].lvl * (1.0f - r / 14.0f)));
                }
                break;
            }
    }
    /* the hive's warmth: a glow as it hums */
    glow((CX0 + CX1) * 0.5f, (CY0 + CY1) * 0.55f, 46.0f, RGB(255, 200, 90), 0.12f + 0.22f * en_busy);
    /* bees at work on the comb: more as it is busier */
    {
        int i, n = 4 + (int)(en_busy * 24.0f) - (en_mode == M_SWARM ? (int)(en_swarm * 20.0f) : 0);
        float t = (float)(now % 600000u) * 0.001f;
        for (i = 0; i < n && i < 30; i++) {
            uint32_t h = en_hash(0x42454553u, (uint32_t)i);
            float bx = (float)CX0 + 6.0f + (float)(h % (uint32_t)(CX1 - CX0 - 12));
            float by = (float)CY0 + 6.0f + (float)((h >> 8) % (uint32_t)(CY1 - CY0 - 12));
            float k1 = 0.15f + (float)(h >> 16 & 15u) * 0.02f, k2 = 0.12f + (float)(h >> 20 & 15u) * 0.02f;
            float bxx = bx + 5.0f * fm_sinf(t * k1 + (float)(h & 63u)), byy = by + 4.0f * fm_sinf(t * k2 + (float)(h >> 6 & 63u));
            if (en_dance_on) {                   /* (the dancer's followers gather round her) */
                float dx = bxx - DANCE_X, dy = byy - DANCE_Y;
                if (dx * dx + dy * dy < 400.0f && i < 6) {
                    float a = (float)i * (FM_TWO_PI / 6.0f) + 0.4f;
                    bxx = DANCE_X + fm_cosf(a) * 13.0f;
                    byy = DANCE_Y + fm_sinf(a) * 11.0f;
                }
            }
            bee(bxx, byy, 0.95f, 1.0f);
        }
    }
    /* the dancer: the waggle run along her flower's bearing, then a loop back, one side and the other */
    if (en_dance_on) {
        uint32_t h = en_hash(0x44414E43u, (uint32_t)(proj.style * 16 + en_dance_flower));
        float th = (float)(h & 255u) * (FM_TWO_PI / 256.0f), len = 14.0f + (float)(h >> 8 & 7u);
        float ux = fm_sinf(th), uy = -fm_cosf(th), sx = DANCE_X - ux * len * 0.5f, sy = DANCE_Y - uy * len * 0.5f;
        float age = (float)(en_now_ms - en_dance_ms), bx, by;
        int kind = en_dance_flower < EN_NCH ? en_flower_kind(proj.style, en_dance_flower)
                                            : EN_NSPECIES + uw.plant[(en_dance_flower - EN_NCH) % EN_NPLANT].kind;
        uint16_t fc = FL_COL[kind % (EN_NSPECIES + EN_NPLANTK)];
        rod(sx, sy, sx + ux * len, sy + uy * len, 0.5f, mix(RGB(206, 158, 70), fc, 9));
        if (en_waggle > 0.1f) {                  /* the run: along the line, shaking */
            float p = fm_clampf(age / 900.0f, 0.0f, 1.0f), w = 1.6f * fm_sinf((float)en_now_ms * 0.5f) * en_waggle;
            bx = sx + ux * len * p - uy * w;
            by = sy + uy * len * p + ux * w;
            glow(bx, by, 7.0f, fc, 0.55f * en_waggle);
        } else {                                 /* the return: round one side to the start */
            float p = fm_clampf(age / 1100.0f, 0.0f, 1.0f), a = p * FM_PI, side = en_dance_side ? 1.0f : -1.0f;
            float mx = DANCE_X, my = DANCE_Y, rr = len * 0.5f;
            bx = mx + ux * rr * fm_cosf(a) + (-uy) * side * rr * 0.8f * fm_sinf(a);
            by = my + uy * rr * fm_cosf(a) + ux * side * rr * 0.8f * fm_sinf(a);
        }
        bee(bx, by, 1.0f, 1.5f);
    }
    /* the entrance and the landing board, bees coming and going */
    cv_rect(ENT_X - 22, ENT_Y - 3, 20, 4, RGB(30, 18, 8));
    cv_rect(ENT_X - 24, ENT_Y + 1, 30, 2, RGB(170, 126, 76));
    cv_rect(HX0, HY1, HX1 - HX0, 3, RGB(70, 50, 30));          /* the stand */
    {
        int i, n = (int)(en_forage * 6.0f + 0.5f);
        for (i = 0; i < n; i++)
            bee((float)(ENT_X - 20 + i * 4) + fm_sinf((float)en_now_ms * 0.003f + (float)i) * 1.5f, (float)ENT_Y - 1.5f,
                0.9f, 0.9f);
    }
}

/* the foragers in flight: each on a curve from the entrance to its flower (or back) */
static void draw_flights(void)
{
    int i, k, n = (int)(en_forage * 9.0f * (1.0f - en_rain) + 0.5f);
    for (i = 0; i < n; i++) {                    /* the many foragers, silent: out and back to the flowers in bloom */
        uint32_t h = en_hash(0x57524B52u, (uint32_t)i), per = 9000u + h % 7000u;
        float t = (float)((en_now_ms + h) % per) / (float)per, fx, fy, ex = (float)ENT_X + 3.0f, ey = (float)ENT_Y - 2.0f;
        float u, cxp, cyp, bx, by;
        int f = (int)(h >> 8) % EN_NCH, tries;
        for (tries = 0; tries < EN_NCH && en_flower_bloom(proj.style, f, en_season) < 0.1f; tries++)
            f = (f + 1) % EN_NCH;
        if (tries == EN_NCH)
            break;
        flower_xy(f, &fx, &fy);
        t = t < 0.5f ? t * 2.0f : 2.0f - t * 2.0f;   /* out, then home */
        u = 1.0f - t;
        cxp = (ex + fx) * 0.5f + (float)(h >> 12 & 31u) - 16.0f;
        cyp = fm_minf(ey, fy) - 10.0f - (float)(h >> 17 & 31u);
        bx = u * u * ex + 2.0f * u * t * cxp + t * t * fx;
        by = u * u * ey + 2.0f * u * t * cyp + t * t * fy + fm_sinf((float)en_now_ms * 0.01f + (float)i) * 1.2f;
        bee(bx, by, 0.75f * fm_minf(t * 8.0f, 1.0f), 1.0f);
    }
    for (i = 0; i < EN_NFLY; i++) {
        float fx, fy, ex = (float)ENT_X + 3.0f, ey = (float)ENT_Y - 1.0f, cxp, cyp, t, a;
        uint32_t h;
        if (!en_fly[i].on || en_fly[i].dir == 2)
            continue;
        flower_xy(en_fly[i].flower < EN_NCH + EN_NPLANT ? en_fly[i].flower : 0, &fx, &fy);
        if (en_fly[i].flower >= EN_NCH && (en_fly[i].flower - EN_NCH >= uw.nplant ||
                                           !uw.plant[(en_fly[i].flower - EN_NCH) % EN_NPLANT].life))
            flower_xy(en_chord, &fx, &fy);
        h = en_hash(0x464C5947u, (uint32_t)i);
        cxp = (ex + fx) * 0.5f + (float)(h % 21u) - 10.0f;
        cyp = fm_minf(ey, fy) - 24.0f - (float)(h >> 8 & 15u) - (float)(en_fly[i].note % 12) * 2.0f;
        t = en_fly[i].dir ? 1.0f - en_fly[i].prog : en_fly[i].prog;
        a = fm_clampf(en_fly[i].lvl * 1.4f, 0.0f, 1.0f);
        for (k = 3; k >= 0; k--) {               /* a faint trail, then the bee */
            float tt = fm_clampf(t - (en_fly[i].dir ? -1.0f : 1.0f) * 0.035f * (float)k, 0.0f, 1.0f), u = 1.0f - tt;
            float bx = u * u * ex + 2.0f * u * tt * cxp + tt * tt * fx, by = u * u * ey + 2.0f * u * tt * cyp + tt * tt * fy;
            if (k)
                px_blend((int32_t)bx, (int32_t)by, RGB(250, 230, 160), (uint32_t)(a * (float)(8 - 2 * k)));
            else
                bee(bx, by, a, 1.3f);
        }
    }
}

/* a swarm: a cloud of bees from the entrance, climbing and drifting off */
static void draw_swarm(uint32_t now)
{
    float s = en_swarm, cx, cy, r;
    int i;
    if (en_mode != M_SWARM || s < 0.08f || s > 0.9f)
        return;
    cx = (float)ENT_X + s * 160.0f;
    cy = (float)ENT_Y - s * 170.0f;
    r = 8.0f + 26.0f * s;
    for (i = 0; i < 46; i++) {
        uint32_t h = en_hash(0x5357524Du, (uint32_t)i);
        float a = (float)(h & 1023u) * 0.00614f + (float)now * 0.0016f * (0.6f + (float)(h >> 10 & 7u) * 0.1f);
        float rr = r * (0.3f + 0.7f * (float)(h >> 14 & 255u) / 255.0f);
        bee(cx + fm_cosf(a) * rr, cy + fm_sinf(a) * rr * 0.6f, 0.85f, 0.9f);
    }
}

/* rain: streaks falling over everything outside */
static void draw_rain(uint32_t now)
{
    int n = (int)(en_rain * 70.0f), k;
    for (k = 0; k < n; k++) {
        uint32_t h = en_hash(0x5241494Eu, (uint32_t)k), sp = 90u + (h >> 20) % 60u;
        int32_t x = (int32_t)(h % 240u), y = (int32_t)(((now * sp / 1000u) + (h >> 8)) % 150u) - 6, t;
        if (x >= HX0 - 2 && x < HX1 + 2 && y >= 4 && y < HY1 + 2)
            continue;                            /* (not in the hive) */
        for (t = 0; t < 4; t++)
            px_blend(x - t / 2, y - t, RGB(200, 214, 230), (uint32_t)(8 - t * 2));
    }
}

static void draw_strip(void)                     /* along the bottom: the season, the flower, the time */
{
    char t[40], *e;
    int32_t x;
    int tod = en_tod_minutes(uw.hsec), kind = en_dance_on ? (en_dance_flower < EN_NCH ? en_flower_kind(proj.style,
                                                                                                         en_dance_flower)
                                                                                      : EN_NSPECIES + uw.plant[(en_dance_flower - EN_NCH) % EN_NPLANT].kind)
                                                         : en_flower_kind(proj.style, en_chord);
    int32_t w;
    cv_rect(0, STRIP_Y, 240, MAIN_H - STRIP_Y, RGB(34, 24, 14));
    cat_s(t, en_season_name(en_season));
    x = cv_text(6, STRIP_Y - 1, &FONT_XS, t, RGB(196, 170, 120));
    e = t;
    *e++ = (char)('0' + tod / 600);
    *e++ = (char)('0' + tod / 60 % 10);
    *e++ = ':';
    *e++ = (char)('0' + tod % 60 / 10);
    *e++ = (char)('0' + tod % 10);
    *e = 0;
    w = text_w(&FONT_XS, t);
    cv_text(234 - w, STRIP_Y - 1, &FONT_XS, t, RGB(196, 170, 120));
    cat_s(t, en_species_name(kind));
    {                                            /* (the flower dim when it is out of bloom) */
        int out = kind < EN_NSPECIES && !en_dance_on && en_flower_bloom(proj.style, en_chord, en_season) <= 0.0f;
        cv_text(x + 10 > 112 ? x + 10 : 112, STRIP_Y - 1, &FONT_XS, t,
                out ? K_LINE : FL_COL[kind % (EN_NSPECIES + EN_NPLANTK)]);
    }
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms;
    en_world_get(&uw);
    draw_garden(now);
    draw_flowers(now);
    draw_hive(now);
    draw_flights();
    draw_swarm(now);
    draw_rain(now);
    draw_strip();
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
    case B_HOME: L("THE HIVE"); L("COLONY, PACE,"); L(" FORAGERS, BUZZ"); break;
    case B_ENV: L("THE AIR"); L("ROOM, GLIDE, TONE, WIDTH"); break;
    case B_GLO: L("THE SEASON"); L("DAY, EVENTS,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("HUM, FLIGHT, DANCE,"); L(" GARDEN"); L("HOME GOES BACK"); break;
    case B_EDIT: L("A SCOUT COMES HOME"); L("AND DANCES"); L("FOR A FLOWER"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY HIVE"); L("KEEP HOLDING: THIS HIVE'S"); L(" KNOBS BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE HIVE"); L("ALGORITHM: GARDEN"); L("KEYS: PLANT A FLOWER"); break;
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


/* the lights: the page's button, PLAY; on the keys the notes the colony sings to now (the chord's melody set) */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = en_chord_mel(proj.style, en_chord);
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
 * most every 5 minutes; the world at most hourly. Both at a lull: no dance and no swarm under way, nothing begun for
 * two seconds, or resting. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static int lull(void)
{
    if (!en_playing)
        return 1;
    return en_mode != M_DANCE && en_mode != M_SWARM && en_now_ms - en_last_note_ms >= 2000u;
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
 * knob as it turns; a help card as it comes up; the hive as it changes; playing and resting; what a button did
 * (say). WHERE is the whole screen in two: the page and the header, then the hive and the garden. */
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
    sp_cat(". Hive ");
    sp_cat(en_style_name(proj.style));
    sp_cat(sp_tp.playing ? ", playing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}

/* a chord's name as words: "Fadd9" "F add 9", "Bbm9" "B flat minor 9", "F#/E" "F sharp over E" */
static void sp_chord(const char *c)
{
    char t[40], *e = t;
    *e++ = *c++;
    while (*c == 'b' || *c == '#') {
        e = cat_s(e, *c == 'b' ? " flat" : " sharp");
        c++;
    }
    while (*c) {
        if (*c == '/') {
            e = cat_s(e, " over ");
            c++;
            *e++ = *c++;
            continue;
        }
        if (c[0] == 'm' && c[1] == 'a' && c[2] == 'j') {
            e = cat_s(e, " major ");
            c += 3;
        } else if (c[0] == 'm') {
            e = cat_s(e, " minor ");
            c++;
        } else if (c[0] == 'a' && c[1] == 'd' && c[2] == 'd') {
            e = cat_s(e, " add ");
            c += 3;
        } else if (c[0] == 's' && c[1] == 'u' && c[2] == 's') {
            e = cat_s(e, " sus");
            c += 3;
        } else if (c[0] == 'b' || c[0] == '#') {
            e = cat_s(e, c[0] == 'b' ? " flat " : " sharp ");
            c++;
        } else {
            if (e[-1] != ' ' && (c[0] < '0' || c[0] > '9' || e[-1] < '0' || e[-1] > '9'))
                *e++ = ' ';
            *e++ = *c++;
        }
        *e = 0;
    }
    *e = 0;
    for (e = t; *e; e++)                         /* (no double spaces) */
        if (e[0] == ' ' && e[1] == ' ') {
            char *q = e;
            while ((q[0] = q[1]))
                q++;
            e--;
        }
    sp_cat(t);
}
static const char *const MODE_WORDS[5] = {"the colony inside", "foraging", "a scout dancing",
                                          "the colony taking up her figure", "swarming"};
static void sp_record(void)                      /* WHERE's second part: the hive, its key, the chord, the garden */
{
    int tod, kind;
    en_world_get(&uw);
    tod = en_tod_minutes(uw.hsec);
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_mode(proj.style));
    sp_cat(" on ");
    sp_cat(EN_NOTE_NAME[en_style_key(proj.style) % 12]);
    sp_cat(". Chord ");
    sp_chord(en_chord_name(proj.style, en_chord));
    sp_cat(", ");
    sp_cat(en_species_name(en_flower_kind(proj.style, en_chord)));
    sp_cat(". ");
    sp_cat(en_playing ? MODE_WORDS[en_mode % 5] : "resting");
    sp_cat(". ");
    sp_cat(en_season_name(en_season));
    sp_cat(", day ");
    sp_int(uw.hsec / EN_DAY_S + 1u);
    sp_cat(", ");
    sp_int((uint32_t)(tod / 60));
    sp_cat(tod % 60 < 10 ? ":0" : ":");
    sp_int((uint32_t)(tod % 60));
    if (en_rain > 0.3f)
        sp_cat(", raining");
    if (en_cold > 0.3f)
        sp_cat(", a cold spell");
    sp_cat(". Colony ");
    sp_int(uw.pop);
    sp_cat(", honey ");
    sp_int(uw.honey);
    for (kind = 0; kind < uw.nplant && kind < EN_NPLANT; kind++)
        if (uw.plant[kind].life)
            break;
    if (kind < uw.nplant && kind < EN_NPLANT) {
        int n = 0, k;
        for (k = 0; k < uw.nplant && k < EN_NPLANT; k++)
            n += uw.plant[k].life != 0;
        sp_cat(". ");
        sp_int((uint32_t)n);
        sp_cat(n == 1 ? " flower planted" : " flowers planted");
    }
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
    sp_cat("BEEHIVE ");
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
/* every page, knob value, help card, hive and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"A SCOUT", "DANCES"}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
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
    for (x = 0; x < NSTYLES * 2; x++) {          /* WHERE: every hive, playing, resting, unsaved */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        proj.style = (uint8_t)(x % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    for (x = 0; x < NSTYLES * EN_NCH; x++) {     /* every hive's chords and flowers */
        sp_n = 0;
        sp_buf[0] = 0;
        sp_cat("Chord ");
        sp_chord(en_chord_name(x / EN_NCH, x % EN_NCH));
        sp_cat(", ");
        sp_cat(en_species_name(en_flower_kind(x / EN_NCH, x % EN_NCH)));
        sp_print("WHERE", sp_buf);
    }
    for (x = 0; x < EN_NSPECIES + EN_NPLANTK; x++)
        sp_print("WHERE", en_species_name(x));
    for (x = 0; x < 5; x++)
        sp_print("WHERE", MODE_WORDS[x]);
    for (x = 0; x < 16; x++)
        sp_print("WHERE", en_season_name((float)x / 16.0f));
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
        en_param_text(P_MGARDEN, x, o);
        msg_text("GARDEN", o, t);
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


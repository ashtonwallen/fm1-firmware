/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WOODSTOVE: ashtonwallen, 2026 */
/* WOODSTOVE's UI: the panel and the screen (from AMB-1's by way of FELT PIANO and CAVE: its knobs, help cards,
 * messages and screen reader). Part of the unity build (after gfx.c and project.c); the host simulator includes it
 * too.
 *
 *   PLAY           playing / resting                 EDIT   another piece (the player starts the next)
 *   PRESETS        the evening (each kept as left)   ALGORITHM     the music's level (the mix's Music)
 *   HOME ENV GLO   the pages: Music, Cabin, Setup    FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           the instrument next door, on the piece's scale, while held
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the evening's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_MUSIC, V_CABIN, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Music", "Cabin", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_PAUSE, P_DOOR, P_PLAYER},
    {P_FIRE, P_STORM, P_KETTLE, P_WIDTH},
    {P_DRIFT, P_TONE, P_TOUCH, K_LEDS},
    {P_MFIRE, P_MMUSIC, P_MSTORM, P_MROOM},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Pause", "Door", "Player"},
    {"Fire", "Storm", "Kettle", "Width"},
    {"Drift", "Tone", "Touch", "Lights"},
    {"Fire", "Music", "Storm", "Room"},
};

/* the screen's colours: a cabin at night: dark wood, firelight, snow-white */
#define K_BG RGB(16, 11, 9)
#define K_PANEL RGB(44, 30, 24)
#define K_LINE RGB(70, 50, 40)
#define K_DIM RGB(160, 136, 120)
#define K_TEXT RGB(240, 230, 218)
#define K_ACC RGB(244, 162, 84)
#define K_SOFT RGB(206, 222, 236)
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
static void set_style(int i)                    /* the evening playing kept as it is; evening i as it was left */
{
    project_style(i);
    project_apply();
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
    say_as("WOODSTOVE", en_style_name(proj.style), 0);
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
        say("ANOTHER PIECE", 0);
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

/* MIDI in (USB and the TRS jack): notes play the instrument next door too, for as long as they are held */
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
    for (i = 0; i < NKEYS; i++)                  /* a key: the instrument next door while held (key 0 is F3) */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: the music's level, from any page */
        char t[12];
        turn(EN_ALGO, P_MMUSIC, e);
        en_param_text(P_MMUSIC, proj.par[P_MMUSIC], t);
        if (ui.view == V_MIX) {
            ui.touched = 1;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("MUSIC", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_style(proj.style + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                       /* held: the evening's knobs back to its recipe (not saved) */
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
/* three bands: the header (28 px), the cabin (144), the knobs (68) */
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


static const char *const QUAL[4] = {"", "m", "sus", "dim"};
static const char *const EXT[4] = {"", "7", "maj7", "add9"};
static void chord_name(char *t)
{
    char *e = cat_s(cat_s(t, EN_NOTE_NAME[en_chord_pc % 12]), QUAL[en_chord_q & 3]);
    cat_s(e, (en_chord_q & 3) == 1 && (en_chord_x & 3) == 2 ? "7" : EXT[en_chord_x & 3]);
}

/* the header: the evening in a tag; on the right the battery, unsaved, the chord in a pill, resting */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_chord_pc << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 |
                                                   (uint32_t)en_chord_q << 20 | (uint32_t)en_chord_x << 25 |
                                                   (uint32_t)(en_section != SEC_GAP) << 23),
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
        chord_name(t);                           /* the chord the player is on */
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

/* ---- the scene: a log wall; on the left the doorway to the next room (lamplight, the instrument, its notes drifting
 * out), in the middle the stove (its window full of flames, the pipe, the kettle on top steaming), on the right the
 * window (the storm's snow blowing past, frost creeping in from the corners), the floorboards */
#define FLOOR_Y 114
#define DX0 10                                   /* the doorway */
#define DX1 58
#define DY0 20
#define SCX 120                                  /* the stove's middle */
#define SX0 94
#define SX1 146
#define SY0 60
#define SY1 104
#define WIN_X0 170                               /* the window */
#define WIN_X1 230
#define WIN_Y0 18
#define WIN_Y1 82
static en_world_t uw;                            /* the world, as last read */

/* each evening's sky through the window: the top and the bottom */
static const uint16_t SKY[EN_NSTYLES][2] = {
    {RGB(28, 34, 58), RGB(70, 76, 104)},         /* evening */
    {RGB(52, 56, 84), RGB(128, 120, 136)},       /* early dark, the last light */
    {RGB(36, 40, 50), RGB(86, 90, 98)},          /* full storm: grey-white */
    {RGB(14, 18, 34), RGB(40, 46, 70)},          /* small hours */
    {RGB(30, 36, 48), RGB(74, 80, 92)},          /* wind */
    {RGB(56, 54, 80), RGB(150, 120, 120)},       /* the fire just lit: dusk */
    {RGB(10, 12, 24), RGB(30, 34, 54)},          /* late */
    {RGB(70, 74, 84), RGB(136, 140, 146)},       /* blizzard: white-out grey */
    {RGB(30, 30, 52), RGB(84, 72, 92)},          /* lamplight */
    {RGB(64, 72, 96), RGB(150, 156, 170)},       /* tea time: afternoon */
    {RGB(32, 36, 46), RGB(80, 84, 94)},          /* the storm's height */
    {RGB(16, 20, 38), RGB(46, 52, 78)},          /* bedtime */
    {RGB(86, 90, 98), RGB(170, 172, 176)},       /* whiteout */
};

static uint16_t warm(uint16_t c, float a)        /* the stove's light on a colour */
{
    return mix(c, RGB(255, 140, 60), q16(a));
}

static void draw_room(void)
{
    int32_t y, x;
    float gl = en_glow * 0.85f + en_fire * 0.25f;
    for (y = 0; y < FLOOR_Y; y++) {              /* the log wall: rounded logs, dark chinking */
        int r = y % 12;
        uint16_t c = r == 0 || r == 11 ? RGB(30, 20, 14) : r < 3 ? RGB(78, 52, 34) : r < 8 ? RGB(66, 44, 30) :
                                                                                        RGB(56, 37, 25);
        cv_rect(0, y, 240, 1, c);
    }
    {                                            /* the ends of the logs and their grain */
        uint32_t h = 0x4C4F4753u;
        int k;
        for (k = 0; k < 18; k++) {
            int32_t gx, gy;
            h = en_hash(h, (uint32_t)k);
            gx = (int32_t)(h % 240u);
            gy = (int32_t)((h >> 8) % 9u) * 12 + 5;
            cv_rect(gx, gy, 14 + (int32_t)((h >> 16) % 30u), 1, RGB(50, 33, 22));
        }
    }
    for (y = FLOOR_Y; y < MAIN_H; y++)           /* the floorboards */
        cv_rect(0, y, 240, 1, (y - FLOOR_Y) % 7 == 0 ? RGB(34, 22, 16) : RGB(84, 56, 36));
    for (x = 0; x < 240; x += 37)
        cv_rect(x + ((x / 37) & 1) * 11, FLOOR_Y, 1, MAIN_H - FLOOR_Y, RGB(40, 26, 18));
    /* the stove's light on it all, breathing with the flames */
    glow((float)SCX, (float)(SY0 + SY1) * 0.5f + 10.0f, 92.0f, RGB(255, 120, 40), 0.30f * gl);
    glow((float)SCX, (float)FLOOR_Y + 8.0f, 60.0f, RGB(255, 150, 70), 0.35f * gl);
}

static void draw_doorway(uint32_t now)
{
    int32_t y, x;
    float mu = en_music, door = (float)proj.par[P_DOOR] * 0.01f;
    int32_t dw = (int32_t)(DX1 - DX0) - 4;
    /* the next room through it: lamplight on its far wall */
    for (y = DY0; y < FLOOR_Y; y++)
        cv_rect(DX0 + 2, y, dw, 1, mix(RGB(150, 104, 56), RGB(86, 58, 34), (y - DY0) * 16 / (FLOOR_Y - DY0)));
    glow((float)DX0 + 14.0f, (float)DY0 + 30.0f, 26.0f, RGB(255, 214, 140), 0.5f + 0.3f * mu);
    cv_rect(DX0 + 12, DY0 + 36, 4, 8, RGB(240, 200, 130));              /* the lamp */
    cv_rect(DX0 + 13, DY0 + 44, 2, 20, RGB(60, 40, 26));
    if (en_instr == PL_GUITAR) {                 /* a chair, the guitar against it */
        cv_rect(DX0 + 26, 84, 16, 3, RGB(54, 34, 22));
        cv_rect(DX0 + 26, 87, 2, 27, RGB(54, 34, 22));
        cv_rect(DX0 + 40, 66, 2, 48, RGB(54, 34, 22));
        disc((float)DX0 + 34.0f, 104.0f, 6.0f, RGB(150, 92, 48));
        disc((float)DX0 + 34.0f, 96.0f, 4.6f, RGB(150, 92, 48));
        disc((float)DX0 + 34.0f, 101.0f, 1.6f, RGB(40, 24, 14));
        rod((float)DX0 + 34.0f, 92.0f, (float)DX0 + 36.0f, 72.0f, 0.9f, RGB(70, 44, 26));
    } else {                                     /* the upright piano's end, its keys catching the light */
        cv_rect(DX0 + 22, 70, dw - 20, FLOOR_Y - 70, RGB(36, 22, 16));
        cv_rect(DX0 + 22, 70, dw - 20, 2, RGB(70, 46, 30));
        cv_rect(DX0 + 22, 90, dw - 20, 3, RGB(226, 214, 190));
        for (x = DX0 + 24; x < DX0 + 2 + dw; x += 3)
            cv_rect(x, 90, 1, 2, RGB(30, 24, 20));
    }
    /* the door, open as far as the Door knob says; the frame */
    {
        int32_t ow = (int32_t)(4.0f + (1.0f - door) * 20.0f);
        cv_rect(DX1 - 2 - ow, DY0, ow, FLOOR_Y - DY0, RGB(60, 40, 26));
        cv_rect(DX1 - 2 - ow, DY0, 1, FLOOR_Y - DY0, RGB(84, 58, 38));
    }
    cv_rect(DX0 - 3, DY0 - 3, DX1 - DX0 + 6, 3, RGB(98, 68, 44));
    cv_rect(DX0 - 3, DY0, 3, FLOOR_Y - DY0, RGB(98, 68, 44));
    cv_rect(DX1, DY0, 3, FLOOR_Y - DY0, RGB(84, 58, 38));
    /* the notes drifting out into the cabin */
    {
        uint32_t i, w = en_log_w;
        for (i = w > EN_NLOG ? w - EN_NLOG : 0u; i != w; i++) {
            en_logn_t l = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
            float age, x0, y0, a;
            if (!l.on || (int32_t)(now - l.on) < 0 || now - l.on > 4000u)
                continue;
            age = (float)(now - l.on) * 0.001f;
            x0 = (float)DX1 - 6.0f + age * 9.0f + (float)((l.note * 5) % 9);
            y0 = 92.0f - (float)(l.note - 36) * 0.9f - age * 7.0f + 2.0f * fm_sinf(age * 2.0f + (float)l.note);
            a = (1.0f - age / 4.0f) * (0.25f + (float)l.vel / 160.0f);
            if (l.role == R_MEL || l.role == R_KEY)
                glow(x0, y0, 4.0f, RGB(255, 226, 160), a);
            px_blend((int32_t)x0, (int32_t)y0, RGB(255, 236, 190), (uint32_t)(a * 16.0f));
        }
    }
}

static void draw_stove(uint32_t now)
{
    int32_t y, x;
    float fi = en_fire, gl = en_glow, dr = en_door;
    uint16_t iron = warm(RGB(36, 34, 34), gl * 0.18f), edge = warm(RGB(78, 74, 70), gl * 0.3f);
    /* the pipe, up through the ceiling, and its collar */
    cv_rect(SCX - 6, 0, 12, SY0 - 4, warm(RGB(40, 38, 38), gl * 0.12f));
    cv_rect(SCX - 6, 0, 2, SY0 - 4, RGB(70, 66, 64));
    cv_rect(SCX - 8, 30, 16, 3, edge);
    /* the top plate, the body, the legs, the ash lip */
    cv_rect(SX0 - 4, SY0 - 4, SX1 - SX0 + 8, 4, edge);
    cv_rect(SX0, SY0, SX1 - SX0, SY1 - SY0, iron);
    cv_rect(SX0, SY0, 2, SY1 - SY0, edge);
    cv_rect(SX0 + 3, SY1 - 6, SX1 - SX0 - 6, 2, edge);
    cv_rect(SX0 + 2, SY1, 5, FLOOR_Y - SY1, iron);
    cv_rect(SX1 - 7, SY1, 5, FLOOR_Y - SY1, iron);
    /* the window: embers, flames by the fire, brighter with the door open */
    {
        int32_t wx0 = SX0 + 8, wx1 = SX1 - 8, wy0 = SY0 + 8, wy1 = SY1 - 12, wh = wy1 - wy0;
        float t = (float)now * 0.001f;
        cv_rect(wx0, wy0, wx1 - wx0, wh, RGB(26, 10, 6));
        for (x = wx0; x < wx1; x++) {
            float u = (float)(x - wx0) / (float)(wx1 - wx0);
            float h = fi * (0.55f + 0.25f * fm_sinf(t * 7.0f + u * 9.0f) + 0.2f * fm_sinf(t * 11.3f - u * 17.0f)) *
                      (1.0f - 0.5f * (2.0f * u - 1.0f) * (2.0f * u - 1.0f)) * (1.0f + 0.4f * dr);
            int32_t fh = (int32_t)(fm_clampf(h, 0.0f, 1.0f) * (float)wh);
            for (y = 0; y < fh; y++) {
                float q = (float)y / (float)(fh + 1);
                uint16_t c = q < 0.3f ? RGB(255, 236, 170) : q < 0.6f ? RGB(255, 170, 60) : RGB(220, 80, 30);
                px_blend(x, wy1 - 1 - y, c, (uint32_t)(16.0f - q * 9.0f));
            }
            px_blend(x, wy1 - 1, RGB(255, 120, 40), (uint32_t)(6.0f + 10.0f * gl));   /* the bed of embers */
            px_blend(x, wy1 - 2, RGB(220, 70, 24), (uint32_t)(4.0f + 8.0f * gl));
        }
        if (now - en_spark_ms < 700u) {          /* a pop: sparks fly up */
            float a = (float)(now - en_spark_ms) * 0.001f;
            int k;
            for (k = 0; k < 5; k++) {
                uint32_t h = en_hash(en_spark_ms, (uint32_t)k);
                float sx = (float)wx0 + 4.0f + (float)(h % (uint32_t)(wx1 - wx0 - 8)), sy = (float)wy1 - 4.0f - a * (20.0f + (float)(h >> 24 & 15u));
                if (sy > (float)wy0)
                    px_blend((int32_t)sx, (int32_t)sy, RGB(255, 230, 160), (uint32_t)(16.0f * (1.0f - a / 0.7f)));
            }
        }
        glow((float)(wx0 + wx1) * 0.5f, (float)wy1 - 4.0f, 22.0f, RGB(255, 150, 60), 0.25f * fi);
        if (dr > 0.3f) {                         /* the door swung open to the left */
            cv_rect(wx0 - 18, wy0 - 2, 8, wh + 4, iron);
            cv_rect(wx0 - 18, wy0 - 2, 8, 1, edge);
        } else {
            cv_rect(wx0 - 2, wy0 - 2, wx1 - wx0 + 4, 2, edge);   /* its frame */
            cv_rect(wx0 - 2, wy1, wx1 - wx0 + 4, 2, edge);
            cv_rect(wx0 - 2, wy0, 2, wh, edge);
            cv_rect(wx1, wy0, 2, wh, edge);
            cv_rect(wx1 + 2, wy0 + wh / 2 - 2, 3, 4, RGB(150, 140, 130));   /* the latch */
        }
    }
    /* the kettle on the top plate, its steam */
    {
        float kx = (float)SX1 - 12.0f, ky = (float)SY0 - 11.0f, st = en_kettle;
        disc(kx, ky, 7.5f, RGB(120, 70, 40));
        cv_rect((int32_t)kx - 7, (int32_t)ky, 15, 7, RGB(120, 70, 40));
        disc(kx - 2.0f, ky - 3.0f, 2.0f, RGB(190, 130, 80));
        rod(kx + 6.0f, ky + 1.0f, kx + 12.0f, ky - 5.0f, 1.0f, RGB(110, 64, 36));
        rod(kx - 5.0f, ky - 6.0f, kx + 5.0f, ky - 6.0f, 0.7f, RGB(60, 40, 30));
        if (st > 0.04f) {
            int k;
            for (k = 0; k < 7; k++) {
                float p = (float)((now / 7u + (uint32_t)k * 180u) % 1260u) / 1260.0f;
                float sx = kx + 13.0f + p * 10.0f + 3.0f * fm_sinf(p * 6.0f + (float)k);
                float sy = ky - 6.0f - p * 34.0f;
                glow(sx, sy, 3.0f + p * 6.0f, RGB(230, 230, 236), st * 0.55f * (1.0f - p));
            }
        }
    }
}

static int in_pane(int32_t x, int32_t y)
{
    int32_t mx = (WIN_X0 + WIN_X1) / 2, my = (WIN_Y0 + WIN_Y1) / 2;
    return x > WIN_X0 + 3 && x < WIN_X1 - 3 && y > WIN_Y0 + 3 && y < WIN_Y1 - 3 && (x < mx - 1 || x > mx + 1) &&
           (y < my - 1 || y > my + 1);
}

static void draw_window(uint32_t now)
{
    int st = proj.style % EN_NSTYLES, k;
    float sto = en_storm, gu = en_gust, wv = fm_minf(sto + gu * 0.6f, 1.3f);
    uint16_t top = SKY[st][0], bot = SKY[st][1];
    int32_t y, x, mx = (WIN_X0 + WIN_X1) / 2, my = (WIN_Y0 + WIN_Y1) / 2, pw = WIN_X1 - WIN_X0 - 8;
    top = mix(top, RGB(120, 124, 132), q16(sto * 0.45f));    /* the storm whitens it */
    bot = mix(bot, RGB(176, 178, 184), q16(sto * 0.5f));
    for (y = WIN_Y0 + 4; y < WIN_Y1 - 4; y++)
        cv_rect(WIN_X0 + 4, y, pw, 1, mix(top, bot, (y - WIN_Y0) * 16 / (WIN_Y1 - WIN_Y0)));
    for (x = WIN_X0 + 4; x < WIN_X1 - 4; x++) {  /* the far trees, half lost in the snow */
        uint32_t h = en_hash(0x54524545u, (uint32_t)(x / 5));
        int32_t hh = 8 + (int32_t)(h % 16u) - (x % 5 == 2 ? 0 : 3);
        cv_rect(x, WIN_Y1 - 4 - hh, 1, hh, mix(RGB(26, 34, 36), bot, 6 + q16(sto) / 2));
    }
    /* the snow going past: more and faster and more sideways as the wind rises */
    {
        int n = 12 + (int)(150.0f * fm_minf(wv, 1.0f));
        float slant = 0.25f + 2.2f * wv, sp = 9.0f + 30.0f * wv, t = (float)(now % 600000u) * 0.001f;
        for (k = 0; k < n; k++) {
            uint32_t h = en_hash(0x534E4F57u, (uint32_t)k);
            float v = sp * (0.6f + (float)(h & 255u) / 400.0f), ph = (float)(h >> 8 & 1023u);
            uint32_t yi = (uint32_t)(ph + t * v), xi = (uint32_t)((float)(h >> 18 & 1023u) + t * v * slant);
            float yy = (float)(yi % (uint32_t)(WIN_Y1 - WIN_Y0)), xx = (float)(xi % (uint32_t)pw);
            int32_t sx = WIN_X0 + 4 + (int32_t)xx, sy = WIN_Y0 + (int32_t)yy;
            if (in_pane(sx, sy)) {
                px_blend(sx, sy, RGB(244, 246, 250), (h >> 30) ? 14u : 9u);
                if (wv > 0.6f && in_pane(sx - 1, sy))
                    px_blend(sx - 1, sy, RGB(230, 234, 240), 5u);
            }
        }
    }
    /* snow banked on the outside sill, the frost in from the corners */
    {
        float bank = 2.0f + 5.0f * (float)uw.storm * 0.001f;
        for (x = WIN_X0 + 4; x < WIN_X1 - 4; x++) {
            float b = bank * (0.8f + 0.2f * fm_sinf((float)x * 0.4f));
            cv_rect(x, WIN_Y1 - 4 - (int32_t)b, 1, (int32_t)b, RGB(226, 230, 236));
        }
        for (y = WIN_Y0 + 4; y < WIN_Y1 - 4; y++)
            for (x = WIN_X0 + 4; x < WIN_X1 - 4; x++) {
                int32_t dx = x < mx ? x - WIN_X0 - 4 : WIN_X1 - 5 - x, dy = y < my ? y - WIN_Y0 - 4 : WIN_Y1 - 5 - y;
                int32_t dxm = x < mx ? mx - 2 - x : x - mx - 2, dym = y < my ? my - 2 - y : y - my - 2;
                int32_t d = dx < dy ? dx : dy, dm = dxm < dym ? dxm : dym, dd = d < dm ? d : dm;
                float fw = 3.0f + 5.0f * sto;
                if ((float)dd < fw && in_pane(x, y)) {
                    uint32_t h = en_hash((uint32_t)x, (uint32_t)y);
                    px_blend(x, y, RGB(220, 230, 240), (uint32_t)((1.0f - (float)dd / fw) * (8.0f + (float)(h & 5u))));
                }
            }
    }
    /* the frame, the glazing bars, the inside sill */
    cv_rect(WIN_X0, WIN_Y0, WIN_X1 - WIN_X0, 4, RGB(96, 66, 42));
    cv_rect(WIN_X0, WIN_Y1 - 4, WIN_X1 - WIN_X0, 4, RGB(96, 66, 42));
    cv_rect(WIN_X0, WIN_Y0, 4, WIN_Y1 - WIN_Y0, RGB(96, 66, 42));
    cv_rect(WIN_X1 - 4, WIN_Y0, 4, WIN_Y1 - WIN_Y0, RGB(84, 58, 36));
    cv_rect(mx - 1, WIN_Y0, 3, WIN_Y1 - WIN_Y0, RGB(96, 66, 42));
    cv_rect(WIN_X0, my - 1, WIN_X1 - WIN_X0, 3, RGB(96, 66, 42));
    cv_rect(WIN_X0 - 4, WIN_Y1, WIN_X1 - WIN_X0 + 8, 4, warm(RGB(110, 76, 50), en_glow * 0.2f));
    cv_rect(WIN_X0 - 4, WIN_Y1 + 4, WIN_X1 - WIN_X0 + 8, 1, RGB(40, 26, 18));
}

static void draw_info(void)                      /* along the floor: who plays what; the storm, the evening's age */
{
    char t[48], *e;
    int32_t w;
    uint16_t c = RGB(214, 176, 132);
    e = cat_s(t, en_instr == PL_GUITAR ? "guitar, " : "piano, ");
    if (en_section == SEC_GAP || !en_notes_played)
        cat_s(e, "between pieces");
    else {
        e = cat_s(cat_s(e, en_idiom_name(en_idiom)), " in ");
        e = cat_s(e, EN_NOTE_NAME[en_key_pc % 12]);
        cat_s(e, en_minor ? "m" : "");
    }
    cv_text(6, FLOOR_Y + 14, &FONT_XS, t, c);
    e = cat_s(t, "storm ");
    e = cat_u(e, (uint32_t)(en_storm * 100.0f + 0.5f));
    e = cat_s(e, "%  ");
    cat_age(e, uw.minutes);
    w = text_w(&FONT_XS, t);
    cv_text(234 - w, FLOOR_Y + 14, &FONT_XS, t, c);
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms;
    en_world_get(&uw);
    draw_room();
    draw_doorway(now);
    draw_window(now);
    draw_stove(now);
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
    case B_HOME: L("THE MUSIC"); L("TEMPO, PAUSE, DOOR,"); L(" PLAYER"); break;
    case B_ENV: L("THE CABIN"); L("FIRE, STORM, KETTLE,"); L(" WIDTH"); break;
    case B_GLO: L("THE SETUP"); L("DRIFT, TONE,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("FIRE, MUSIC, STORM,"); L(" ROOM"); L("HOME GOES BACK"); break;
    case B_EDIT: L("ANOTHER PIECE"); L("THE PLAYER STOPS AND"); L(" STARTS THE NEXT"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY EVENING"); L("KEEP HOLDING: THE KNOBS"); L(" BACK TO THE RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE EVENING"); L("ALGORITHM: MUSIC"); L("KEYS: PLAY NEXT DOOR"); break;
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


/* the lights: the page's button, PLAY; the piece's scale on the keys */
static void leds(void)
{
    static const uint8_t MODE_PC[2][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}};
    uint32_t b = 0, k = 0, i, pcs = 0;
    int g;
    for (g = 0; g < 7; g++)
        pcs |= 1u << ((en_key_pc + MODE_PC[en_minor & 1][g]) % 12u);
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
 * most every 5 minutes; the world at most hourly. Both at a lull: between pieces with nothing played for two
 * seconds, or resting. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static int lull(void)
{
    uint32_t now = en_now_ms;
    if (!en_playing)
        return 1;
    return en_section == SEC_GAP && now - en_last_note_ms >= 2000u;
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
 * knob as it turns; a help card as it comes up; the evening as it changes; playing and resting; what a button did
 * (say). WHERE is the whole screen in two: the page and the header, then the cabin. */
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
    sp_cat(". Evening ");
    sp_cat(en_style_name(proj.style));
    sp_cat(sp_tp.playing ? ", playing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}

static void sp_record(void)                      /* WHERE's second part: the evening, the piece, the chord, the storm, its age */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_place(proj.style));
    sp_cat(". ");
    sp_cat(en_instr == PL_GUITAR ? "Guitar" : "Piano");
    if (en_playing && en_section != SEC_GAP && en_notes_played) {
        sp_cat(", ");
        sp_cat(en_idiom_name(en_idiom));
        sp_cat(" in ");
        sp_cat(EN_NOTE_NAME[en_key_pc % 12]);
        sp_cat(en_minor ? " minor" : " major");
        sp_cat(". Chord ");
        sp_cat(EN_NOTE_NAME[en_chord_pc % 12]);
        sp_cat(en_chord_q == 1 ? " minor" : en_chord_q == 2 ? " sus" : en_chord_q == 3 ? " diminished" : "");
        sp_cat(en_chord_x == 1 ? " seventh" : en_chord_x == 2 ? (en_chord_q == 1 ? " seventh" : " major seventh") :
               en_chord_x == 3 ? " add nine" : "");
    } else
        sp_cat(", between pieces");
    sp_cat(". Storm ");
    sp_int((uint32_t)(en_storm * 100.0f + 0.5f));
    sp_cat(" percent. Fire ");
    sp_int((uint32_t)(en_fire * 100.0f + 0.5f));
    sp_cat(" percent. Evening time ");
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
    sp_cat("WOODSTOVE ");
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
/* every page, knob value, help card, evening and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"ANOTHER PIECE", 0}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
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
    for (x = 0; x < NSTYLES * 2; x++) {          /* WHERE: every evening, playing, resting, unsaved */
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
        en_param_text(P_MMUSIC, x, o);
        msg_text("MUSIC", o, t);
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


/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WHEAT FIELD: ashtonwallen, 2026 */
/* WHEAT FIELD's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE, GLASS HARP and WIND ORGAN: its
 * knobs, help cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the host
 * simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   a strong gust now
 *   REC            the hour held still / running     ALGORITHM     the wind's hiss (the mix's Wind)
 *   PRESETS        the preset (each kept as left)
 *   HOME ENV GLO   the pages: Field, Stalks, Setup   FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           a stand on the chord tone nearest the note, while held
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_FIELD, V_STALKS, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Field", "Stalks", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_WIND, P_GUSTS, P_SWEEP, P_DAY},
    {P_BREATH, P_TONE, P_SWELL, P_ROOM},
    {P_WIDTH, P_STORMS, P_TOUCH, K_LEDS},
    {P_MFIELD, P_MGROUND, P_MWIND, P_MNIGHT},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Wind", "Gusts", "Sweep", "Day"},
    {"Breath", "Tone", "Swell", "Room"},
    {"Width", "Storms", "Touch", "Lights"},
    {"Field", "Ground", "Wind", "Night"},
};

/* the screen's colours: dark earth, ripe wheat, evening sky */
#define K_BG RGB(18, 14, 12)
#define K_PANEL RGB(48, 38, 28)
#define K_LINE RGB(76, 62, 46)
#define K_DIM RGB(162, 146, 122)
#define K_TEXT RGB(246, 238, 220)
#define K_ACC RGB(244, 194, 92)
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
    say_as("WHEAT FIELD", en_style_name(proj.style), 0);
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
        en_event(EV_GUST);
        say("A GUST", "COMES");
        sp_tp.playing = 1;                       /* (it plays, if it was resting) */
        break;
    case B_REC:
        proj.hold = !proj.hold;
        en_hold(proj.hold);
        mark_dirty();
        say(proj.hold ? "HOUR HELD" : "HOUR RUNS ON", 0);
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

/* MIDI in (USB and the TRS jack): notes sound stands too, for as long as they are held */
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
    for (i = 0; i < NKEYS; i++)                  /* a key: a stand sounds while held (key 0 is F3) */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: the wind's hiss, from any page */
        char t[12];
        turn(EN_ALGO, P_MWIND, e);
        en_param_text(P_MWIND, proj.par[P_MWIND], t);
        if (ui.view == V_MIX) {
            ui.touched = 2;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("WIND", t);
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
/* three bands: the header (28 px), the field and its sky (144), the knobs (68) */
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


static void chord_name(char *t) { cat_s(cat_s(t, EN_NOTE_NAME[en_chord_pc % 12]), en_chord_kind(en_chord_q, 0)); }

/* the header: the preset in a tag; on the right the battery, unsaved, the chord in a pill, the hour held, resting */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_chord_pc << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 |
                                                   (uint32_t)en_chord_q << 20 | (uint32_t)(en_voices != 0) << 24 |
                                                   (uint32_t)proj.hold << 25),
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
        chord_name(t);                           /* the chord on the field */
        w = text_w(&FONT_S, t) + 10;
        x -= w;
        cv_round(x, 6, w, 17, 5, en_playing && en_voices ? K_SOFT : K_LINE);
        text_c(x + w / 2, 6, &FONT_S, t, K_BG);
        x -= 4;
        if (proj.hold) {                         /* the hour held */
            x -= text_w(&FONT_XS, "HOLD") + 2;
            cv_text(x, 8, &FONT_XS, "HOLD", K_ACC);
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

/* ---- the scene: the field in rows from the horizon to your feet, bending with each front as it crosses (en_bend, the
 * sound's own curve), the stands that sound lit in their notes' colours; over it the sky of the hour, clouds going
 * with the wind, a far thunderhead, something on the horizon */
#define HZ 54                                    /* the horizon */
#define NROW 9
static en_world_t uw;

static uint16_t pc_col(int pc)                   /* a note's light: by its place in the octave, warm to cool */
{
    static const uint16_t C[12] = {
        RGB(255, 196, 120), RGB(255, 160, 110), RGB(255, 222, 130), RGB(244, 236, 140), RGB(196, 240, 150),
        RGB(140, 236, 180), RGB(120, 228, 224), RGB(136, 204, 255), RGB(166, 180, 255), RGB(204, 168, 255),
        RGB(244, 168, 224), RGB(255, 172, 164)};
    return C[(pc % 12 + 12) % 12];
}
static uint16_t dim(uint16_t c, uint16_t shade, float t) { return mix(c, shade, q16(t)); }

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

/* the sky through the day: the hour in quarters, its top, its horizon, the light on the field (0 dark .. 16), the
 * colour of that light */
static const struct {
    uint8_t q;
    uint16_t top, hor, light;
    uint8_t day;
} SKY[] = {
    {0, RGB(6, 8, 26), RGB(22, 28, 58), RGB(110, 130, 190), 5},
    {17, RGB(10, 14, 40), RGB(44, 44, 82), RGB(112, 128, 186), 5},
    {21, RGB(40, 52, 104), RGB(226, 138, 112), RGB(200, 140, 130), 8},
    {25, RGB(86, 128, 186), RGB(252, 214, 170), RGB(255, 224, 180), 13},
    {36, RGB(70, 138, 212), RGB(198, 224, 236), RGB(255, 248, 224), 16},
    {60, RGB(66, 130, 204), RGB(214, 224, 218), RGB(255, 246, 214), 16},
    {70, RGB(92, 118, 176), RGB(252, 208, 134), RGB(255, 210, 130), 15},
    {78, RGB(78, 64, 116), RGB(252, 132, 70), RGB(255, 150, 80), 12},
    {83, RGB(30, 30, 74), RGB(136, 72, 96), RGB(150, 110, 140), 7},
    {88, RGB(8, 10, 32), RGB(28, 34, 66), RGB(112, 130, 190), 5},
    {96, RGB(6, 8, 26), RGB(22, 28, 58), RGB(110, 130, 190), 5},
};
/* each preset's wheat: the ears and the straw; and what stands on its horizon */
enum { LM_BARN, LM_ELEV, LM_PUMP, LM_POLES, LM_COMBINE, LM_STOOKS, LM_TREES };
static const struct {
    uint16_t ear, straw;
    uint8_t lm;
} CROP[EN_NSTYLES] = {
    {RGB(236, 166, 92), RGB(168, 96, 48), LM_BARN},       /* Red Fife */
    {RGB(250, 232, 176), RGB(186, 164, 108), LM_TREES},   /* Winnow */
    {RGB(244, 206, 104), RGB(170, 126, 46), LM_POLES},    /* Section Line */
    {RGB(232, 176, 82), RGB(146, 98, 40), LM_ELEV},       /* Grain Elevator */
    {RGB(255, 214, 84), RGB(184, 128, 30), LM_PUMP},      /* Kernel Panic */
    {RGB(206, 176, 116), RGB(122, 104, 60), LM_STOOKS},   /* Einkorn */
    {RGB(248, 200, 118), RGB(168, 116, 58), LM_COMBINE},  /* Combine at Rest */
    {RGB(240, 200, 126), RGB(152, 112, 62), LM_STOOKS},   /* Stook */
    {RGB(214, 226, 168), RGB(116, 142, 84), LM_TREES},    /* Volunteer Oats */
    {RGB(226, 150, 72), RGB(136, 76, 36), LM_BARN},       /* Threshing Floor */
    {RGB(206, 222, 122), RGB(104, 136, 58), LM_POLES},    /* Lark's Tenancy */
    {RGB(214, 172, 96), RGB(118, 88, 48), LM_ELEV},       /* Far Anvil */
    {RGB(228, 212, 164), RGB(130, 118, 86), LM_PUMP},     /* Gleaner's Lamp */
};

static struct {
    uint16_t top, hor, light;
    float day, hour, night;
} sk;
static void sky_now(void)
{
    int i = 0, t;
    float q = (float)uw.clock * (1.0f / 900.0f);
    while (i < (int)(sizeof SKY / sizeof SKY[0]) - 2 && q >= (float)SKY[i + 1].q)
        i++;
    t = (int)((q - (float)SKY[i].q) * 16.0f / (float)(SKY[i + 1].q - SKY[i].q));
    sk.top = mix(SKY[i].top, SKY[i + 1].top, t);
    sk.hor = mix(SKY[i].hor, SKY[i + 1].hor, t);
    sk.light = mix(SKY[i].light, SKY[i + 1].light, t);
    sk.day = ((float)SKY[i].day * (float)(16 - t) + (float)SKY[i + 1].day * (float)t) * (1.0f / 256.0f);
    sk.hour = q * 0.25f;
    sk.night = en_night(sk.hour);
}

static void draw_sky(uint32_t now)
{
    int k;
    int32_t y;
    float h = sk.hour;
    for (y = 0; y < HZ; y++)
        cv_rect(0, y, 240, 1, mix(sk.top, sk.hor, y * y * 16 / (HZ * HZ)));
    if (sk.night > 0.1f)
        for (k = 0; k < 56; k++) {               /* stars */
            uint32_t s = en_hash(0x53544152u, (uint32_t)k);
            float tw = 0.55f + 0.45f * fm_sinf((float)((now / 16u + (s >> 7)) % 1000u) * 0.00628f * (float)(1u + (s & 3u)));
            px_blend((int32_t)(s % 240u), (int32_t)((s >> 9) % (uint32_t)(HZ - 3)), RGB(226, 232, 255),
                     (uint32_t)((3.0f + (float)(s >> 20 & 11u)) * tw * sk.night));
        }
    if (h > 5.2f && h < 20.1f) {                 /* the sun, up in the east (the left), down in the west */
        float u = (h - 5.2f) / 14.9f, x = 14.0f + 212.0f * u, a = 4.0f * u * (1.0f - u);
        float sy = (float)HZ + 3.0f - 44.0f * a, low = 1.0f - fm_minf(a * 1.6f, 1.0f);
        uint16_t c = mix(RGB(255, 252, 232), RGB(255, 190, 110), q16(low));
        glow(x, sy, 22.0f + 14.0f * low, c, 0.55f);
        disc(x, sy, 5.0f + 1.5f * low, c);
    } else {                                     /* the moon */
        float hh = h < 12.0f ? h + 24.0f : h, u = fm_clampf((hh - 20.1f) / 9.1f, 0.0f, 1.0f), x = 20.0f + 200.0f * u;
        float my = (float)HZ - 2.0f - 38.0f * 4.0f * u * (1.0f - u);
        glow(x, my, 17.0f, RGB(196, 208, 244), 0.32f);
        disc(x, my, 4.2f, RGB(232, 234, 242));
        disc(x + 1.9f, my - 0.9f, 3.4f, mix(RGB(232, 234, 242), sk.top, 11));
    }
    if (proj.par[P_STORMS] > 0 && (h > 12.0f || h < 3.0f)) {   /* the thunderhead, a long way off */
        static const int8_t PUFF[11][3] = {{-22, 0, 7}, {-10, -2, 9}, {4, -1, 10}, {17, 1, 7}, {-8, -12, 9}, {6, -13, 9},
                                           {-3, -22, 9}, {9, -23, 8}, {-12, -30, 6}, {17, -30, 6}, {3, -31, 7}};
        float up = h > 12.0f && h < 15.0f ? (h - 12.0f) * 0.333f : 1.0f, x0 = 186.0f, fl = en_flash;
        uint16_t body = dim(mix(RGB(228, 226, 232), sk.light, 6), mix(sk.top, RGB(40, 44, 64), 6), 0.35f + 0.55f * sk.night);
        for (k = 0; k < 11; k++) {
            float px = x0 + (float)PUFF[k][0], py = (float)HZ - 2.0f + (float)PUFF[k][1] * up, r = (float)PUFF[k][2] * (0.6f + 0.4f * up);
            uint16_t c = mix(mix(body, sk.hor, 5 - k / 3), RGB(255, 246, 226), q16(fl * (k & 1 ? 0.75f : 0.45f)));
            glow(px, py, r * 1.55f, c, 1.0f);
        }
        for (k = 0; k < 6; k++)                  /* its anvil, spread flat */
            band((int32_t)x0 - 30 + k * 2 + (k == 0 ? 6 : 0), (int32_t)x0 + 40 - k * 5, HZ - 2 - (int32_t)(35.0f * up) + k,
                 mix(mix(body, sk.hor, 1), RGB(255, 246, 226), q16(fl * 0.4f)), k == 0 || k == 5 ? 5u : 9u);
        if (fl > 0.03f)
            glow(x0, (float)HZ - 14.0f, 38.0f, RGB(236, 232, 255), 0.6f * fl);
    }
    for (k = 0; k < 6; k++) {                    /* clouds: thin and few, going with the wind */
        uint32_t s = en_hash(0x434C4F55u + proj.style, (uint32_t)k);
        float sp = (0.7f + 0.8f * (float)(s & 255u) / 255.0f) * (0.6f + 2.4f * en_wind) * (uw.dir ? -1.0f : 1.0f);
        int32_t w = 30 + (int32_t)(s >> 8) % 44, cy = 4 + (int32_t)((s >> 16) % 34u), r;
        int32_t cx = ((int32_t)((float)((s >> 4) % 340u) + (float)(now % 8000000u) * 0.001f * sp) % 340 + 340) % 340 - 80;
        uint16_t cc = mix(mix(RGB(255, 255, 255), sk.light, 10), sk.top, q16(0.15f + 0.6f * sk.night));
        for (r = 0; r < 5; r++) {
            int32_t in = r < 3 ? (2 - r) * 7 + (r == 0 ? 3 : 0) : (r - 2) * 5;
            band(cx + in, cx + w - in, cy + r, cc, (uint32_t)(r == 0 || r == 4 ? 2 : 5));
        }
    }
}

static void draw_landmark(void)                  /* small, dark against the horizon; a lit window after sundown */
{
    uint16_t c = mix(mix(RGB(52, 56, 60), sk.hor, 5), RGB(8, 10, 20), q16(sk.night * 0.7f));
    uint16_t lit = RGB(255, 214, 130);
    int32_t b = HZ + 1, k;
    int dark = sk.day < 0.72f;
    for (k = 0; k < 240; k++) {                  /* the far treeline */
        int32_t h = (int32_t)(1.6f + 1.3f * fm_sinf((float)k * 0.07f + 1.0f) + 0.9f * fm_sinf((float)k * 0.31f));
        if (h > 0)
            cv_rect(k, b - h, 1, h, mix(c, sk.hor, 6));
    }
    switch (CROP[proj.style % EN_NSTYLES].lm) {
    case LM_BARN:
        cv_rect(58, b - 9, 20, 9, c);
        for (k = 0; k < 6; k++)
            cv_rect(56 + k * 2, b - 10 - k, 24 - k * 4, 1, c);
        cv_rect(82, b - 13, 5, 13, c);
        cv_round(81, b - 15, 7, 4, 2, c);
        if (dark)
            cv_rect(66, b - 6, 2, 2, lit);
        break;
    case LM_ELEV:
        cv_rect(62, b - 20, 12, 20, c);
        cv_rect(65, b - 26, 6, 6, c);
        for (k = 0; k < 4; k++)
            cv_rect(74 + k, b - 14 + k, 1, 14 - k, c);
        cv_rect(78, b - 9, 14, 9, c);
        cv_rect(52, b - 12, 4, 12, c);
        cv_rect(57, b - 12, 4, 12, c);
        if (dark)
            cv_rect(67, b - 24, 2, 2, lit);
        break;
    case LM_PUMP: {
        float a = (float)(en_now_ms % 1000000u) * 0.0011f;
        rod(66.0f, (float)b, 69.0f, (float)b - 20.0f, 0.35f, c);
        rod(74.0f, (float)b, 71.0f, (float)b - 20.0f, 0.35f, c);
        cv_rect(67, b - 8, 6, 1, c);
        cv_rect(68, b - 14, 4, 1, c);
        for (k = 0; k < 6; k++) {
            float t = a * (0.4f + 1.6f * en_wind) + (float)k * 1.0472f;
            rod(70.0f, (float)b - 21.0f, 70.0f + 6.0f * fm_cosf(t), (float)b - 21.0f + 6.0f * fm_sinf(t), 0.4f, c);
        }
        break;
    }
    case LM_POLES:
        for (k = 0; k < 6; k++) {
            int32_t x = 12 + k * 26 - k * k, h = 17 - k * 2;
            cv_rect(x, b - h, 1, h, c);
            cv_rect(x - 2, b - h + 2, 5, 1, c);
            if (k < 5) {
                int32_t x2 = 12 + (k + 1) * 26 - (k + 1) * (k + 1), h2 = h - 2, j;
                for (j = x; j < x2; j++) {
                    float u = (float)(j - x) / (float)(x2 - x);
                    px_blend(j, (int32_t)((float)(b - h + 2) + (float)(h - h2) * u + 6.0f * u * (1.0f - u)), c, 8u);
                }
            }
        }
        break;
    case LM_COMBINE:
        cv_round(60, b - 9, 20, 8, 2, c);
        cv_rect(64, b - 14, 7, 6, c);
        cv_rect(52, b - 5, 9, 4, c);
        cv_rect(78, b - 12, 9, 1, c);
        disc(65.0f, (float)b - 1.5f, 3.0f, c);
        disc(76.0f, (float)b - 1.0f, 2.0f, c);
        if (dark)
            cv_rect(65, b - 13, 3, 2, lit);
        break;
    case LM_STOOKS:
        for (k = 0; k < 7; k++) {
            int32_t x = 18 + k * 29 + (k * 7) % 5, j;
            for (j = 0; j < 7; j++)
                cv_rect(x - (j < 3 ? 3 - j : j / 2), b - 7 + j, 1 + 2 * (j < 3 ? 3 - j : j / 2), 1, c);
        }
        break;
    default:
        for (k = 0; k < 9; k++)
            disc(40.0f + (float)k * 7.0f, (float)b - 3.0f - (float)(k * 5 % 4), 3.4f, c);
        break;
    }
}

/* the bend over the field, worked out once a frame, -1.1 .. 1.1 of its width */
#define NBT 45
static float bt[NBT];
static float bend_px(float x)
{
    float u = (x - 120.0f) * (1.0f / 112.0f), f = (u + 1.1f) * ((float)(NBT - 1) / 2.2f);
    int i;
    f = fm_clampf(f, 0.0f, (float)NBT - 1.01f);
    i = (int)f;
    f -= (float)i;
    return bt[i] + (bt[i + 1] - bt[i]) * f;
}
static float voice_px(int v) { return 120.0f + en_v_x[v] * 112.0f; }
static int voice_row(int v)                      /* low notes at your feet, high ones far off */
{
    int r = NROW - 1 - ((int)en_v_note[v] - 46) * (NROW - 1) / 42;
    return r < 1 ? 1 : r > NROW - 1 ? NROW - 1 : r;
}

static void draw_field(uint32_t now)
{
    const uint16_t ear0 = CROP[proj.style % EN_NSTYLES].ear, straw0 = CROP[proj.style % EN_NSTYLES].straw;
    uint16_t shade = mix(RGB(10, 14, 32), RGB(40, 30, 24), q16(sk.day));
    uint16_t ear = mix(shade, mix(ear0, sk.light, 5 + (int)(sk.night * 6.0f)), q16(0.32f + 0.68f * sk.day));
    uint16_t straw = mix(shade, mix(straw0, sk.light, 3), q16(0.16f + 0.80f * sk.day));
    float ripple = (float)(now % 6283185u) * 0.001f, calm = 0.05f + 0.10f * en_wind;
    int r, i, v;
    for (i = 0; i < NBT; i++)
        bt[i] = en_bend(-1.1f + 2.2f * (float)i / (float)(NBT - 1));
    cv_rect(0, HZ, 240, 6, mix(mix(straw, sk.hor, 6), ear, 4));
    for (r = 0; r < NROW; r++) {
        float p = (float)r / (float)(NROW - 1), h = 5.0f + 27.0f * p * p + 6.0f * p, yb = (float)HZ + 6.0f + 92.0f * fm_powf(p, 1.45f);
        float gap = 2.7f + 7.0f * p, far = 1.0f - p;
        uint16_t ec = mix(ear, sk.hor, q16(far * far * 0.42f)), sc = mix(straw, sk.hor, q16(far * far * 0.36f));
        int32_t x, y0 = (int32_t)(yb - h * 0.72f), y1 = r < NROW - 1 ? (int32_t)yb + 14 : MAIN_H;
        for (x = 0; x < 240; x += 2) {           /* the crop's body: it shines where it is bent over */
            float b = fm_fabsf(bend_px((float)x));
            cv_rect(x, y0 + (int32_t)(b * h * 0.16f), 2, y1 - y0, mix(mix(sc, shade, 3 + r / 2), ec, q16(0.10f + 0.62f * b)));
        }
        for (i = -1; (float)i * gap < 244.0f; i++) {
            uint32_t s = en_hash(0x57484541u + (uint32_t)r, (uint32_t)(i + 1));
            float x0 = ((float)i + (float)(s & 255u) * (0.8f / 255.0f)) * gap, hh = h * (0.84f + 0.0012f * (float)(s >> 8 & 255u));
            float lean = bend_px(x0) * 0.95f + calm * fm_sinf(ripple * 1.7f + x0 * 0.05f + (float)r * 0.8f + (float)(s >> 16 & 63u) * 0.02f);
            float dx, top, lit = 0.0f;
            uint16_t c = ec, lc = 0;
            int32_t k, m = (int32_t)hh, hd = m - (m * 3 + 4) / 9;
            if (m < 3)
                m = 3;
            lean = fm_clampf(lean, -1.25f, 1.25f);
            dx = lean * hh * 0.62f;
            top = 1.0f - 0.26f * lean * lean;
            for (v = 0; v < EN_NV; v++) {        /* the stand that sounds is lit */
                float d;
                if (en_v_amp[v] < 0.03f || voice_row(v) != r)
                    continue;
                d = 1.0f - fm_fabsf(x0 - voice_px(v)) / (7.0f + 9.0f * p);
                d *= en_v_amp[v];
                if (d > lit) {
                    lit = d;
                    lc = pc_col(en_v_note[v]);
                }
            }
            if (lit > 0.0f)
                c = mix(ec, lc, q16(0.35f + lit));
            for (k = 0; k < m; k++) {
                float u = (float)k / (float)m, fx = x0 + dx * u * fm_sqrtf(u), fr;
                int32_t xi, y = (int32_t)(yb - (float)k * top + 0.5f);
                uint16_t cc = k >= hd ? c : mix(sc, ec, (int)(u * 7.0f));
                if (y >= MAIN_H)
                    continue;
                xi = (int32_t)fm_floorf(fx);
                fr = fx - (float)xi;
                px_blend(xi, y, cc, (uint32_t)(16.0f * (1.0f - fr)));
                px_blend(xi + 1, y, cc, (uint32_t)(16.0f * fr));
                if (k >= hd && r >= 3) {         /* the ear, fatter near you, its light side */
                    px_blend(xi + 1, y, cc, 13u);
                    if (r >= 5 && k < m - 1)
                        px_blend(xi - 1, y, mix(cc, shade, 4), 11u);
                    if (r >= 7 && k > hd && k < m - 1)
                        px_blend(xi + 2, y, mix(cc, RGB(255, 250, 230), q16(0.25f * sk.day)), 10u);
                }
            }
            if (r >= 5)                          /* the beard */
                for (k = 0; k < 4 + (r - 5) * 2; k++) {
                    float u = (float)k, bx = x0 + dx + lean * u * 1.1f;
                    int32_t y = (int32_t)(yb - hh * top - u * (1.0f - 0.4f * fm_fabsf(lean)));
                    px_blend((int32_t)(bx + u * 0.35f + 0.5f), y, c, 7u);
                    px_blend((int32_t)(bx - u * 0.35f + 0.5f), y, c, 7u);
                }
        }
        for (v = 0; v < EN_NV; v++) {            /* its glow */
            float a = en_v_amp[v], vx;
            if (a < 0.03f || voice_row(v) != r)
                continue;
            vx = voice_px(v);
            glow(vx + bend_px(vx) * h * 0.5f, yb - h * 0.86f, 7.0f + 11.0f * p + 7.0f * a, pc_col(en_v_note[v]), 0.62f * a);
        }
    }
    if (sk.night > 0.3f)                         /* fireflies, over the ears */
        for (i = 0; i < 7; i++) {
            float t = (float)((now + (uint32_t)i * 1931u) % 5200u) * (1.0f / 5200.0f), a = t < 0.22f ? fm_sinf(t * 14.28f) : 0.0f;
            uint32_t s = en_hash(0x464C59u + (now + (uint32_t)i * 1931u) / 5200u, (uint32_t)i);
            if (a > 0.0f)
                glow((float)(s % 232u) + 4.0f + t * 18.0f, 66.0f + (float)(s >> 9 & 63u) - t * 14.0f, 4.0f, RGB(220, 255, 130), a * 0.9f * sk.night);
        }
}

static void draw_bird(uint32_t now)              /* a small one going over as it calls */
{
    uint32_t age;
    float x, y, fl, d = uw.dir ? -1.0f : 1.0f;
    uint16_t c = mix(RGB(40, 44, 56), sk.hor, 3);
    if (!en_bird_ms || (int32_t)(now - en_bird_ms) < 0)
        return;
    age = now - en_bird_ms;
    if (age > 9000u)
        return;
    x = 120.0f + d * ((float)age * 0.026f - 124.0f);
    y = 34.0f - (float)age * 0.0016f + fm_sinf((float)age * 0.003f) * 3.0f;
    fl = fm_sinf((float)age * 0.021f) * 2.2f;
    rod(x - 4.0f, y - 1.0f + fl, x, y, 0.45f, c);
    rod(x, y, x + 4.0f, y - 1.0f + fl, 0.45f, c);
}

static void text_sh(int32_t x, int32_t y, const char *s, uint16_t c)   /* small text over the sky, with a shadow */
{
    uint16_t sh = mix(sk.top, RGB(6, 10, 24), 11);
    cv_text(x + 1, y + 1, &FONT_XS, s, sh);
    cv_text(x, y, &FONT_XS, s, c);
}
static char *cat_clock(char *b)
{
    uint32_t h = uw.clock / 3600u, m = uw.clock / 60u % 60u;
    *b++ = (char)('0' + h / 10u);
    *b++ = (char)('0' + h % 10u);
    *b++ = ':';
    *b++ = (char)('0' + m / 10u);
    *b++ = (char)('0' + m % 10u);
    *b = 0;
    return b;
}
static int home_pc(void) { return ((en_style_tonic(proj.style) + en_key_off(uw.key)) % 12 + 12) % 12; }
static void draw_info(void)                      /* over the sky: the hour; the key */
{
    char t[40], *e;
    e = cat_clock(t);
    e = cat_s(e, "  ");
    cat_s(e, en_part_word(sk.hour));
    text_sh(6, 1, t, RGB(250, 246, 232));
    e = cat_s(t, EN_NOTE_NAME[home_pc()]);
    e = cat_s(e, " ");
    cat_s(e, en_style_scale(proj.style));
    text_sh(234 - text_w(&FONT_XS, t), 1, t, RGB(250, 246, 232));
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms;
    en_world_get(&uw);
    sky_now();
    draw_sky(now);
    draw_landmark();
    draw_bird(now);
    draw_field(now);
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
    case B_HOME: L("THE FIELD"); L("WIND, GUSTS,"); L(" SWEEP, DAY"); break;
    case B_ENV: L("THE STALKS"); L("BREATH, TONE, SWELL, ROOM"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, STORMS,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("FIELD, GROUND, WIND, NIGHT"); L("HOME GOES BACK"); break;
    case B_EDIT: L("A STRONG GUST COMES"); L("THE WHOLE CHORD ROLLS"); break;
    case B_REC: L("HOLDS THE HOUR"); L("THE GUSTS GO ON"); L("AGAIN: THE DAY RUNS ON"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PRESET"); L("KEEP HOLDING: THIS PRESET'S"); L(" KNOBS BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE PRESET"); L("ALGORITHM: WIND NOISE"); L("KEYS: PLAY THE STALKS"); break;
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


/* the lights: the page's button, PLAY, REC while the hour is held; the chord's notes on the keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = en_chord_pcs;
    b |= 1u << VIEW_BTN[ui.view];
    if (en_playing)
        b |= 1u << B_PLAY;
    if (proj.hold)
        b |= 1u << B_REC;
    if (proj.leds && en_playing)
        for (i = 0; i < NKEYS; i++)
            if (pcs >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k | ui.keys);
}

/* AUTOSAVE (the flash wears, and a write can glitch the sound): the settings once the knobs have rested 10 s, at
 * most every 5 minutes; the world at most hourly. Both at a lull: no stand sounding, or resting. SAVE saves at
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

static void sp_record(void)                      /* WHERE's second part: the preset, its key, the chord, the hour, the wind */
{
    float h;
    sp_n = 0;
    sp_buf[0] = 0;
    en_world_get(&uw);
    h = (float)uw.clock * (1.0f / 3600.0f);
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_scale(proj.style));
    sp_cat(" on ");
    sp_cat(EN_NOTE_NAME[home_pc()]);
    sp_cat(". Chord ");
    sp_cat(EN_NOTE_NAME[en_chord_pc % 12]);
    sp_cat(" ");
    sp_cat(en_chord_kind(en_chord_q, 1));
    sp_cat(". Hour ");
    sp_int(uw.clock / 3600u);
    sp_cat(", ");
    sp_cat(en_part_word(h));
    sp_cat(proj.hold ? ", held. Wind " : ". Wind ");
    sp_int((uint32_t)(en_wind * 100.0f + 0.5f));
    sp_cat(uw.dir ? " percent, from the right" : " percent, from the left");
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
    sp_cat("WHEAT FIELD ");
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
                                         {"A GUST", "COMES"}, {"HOUR HELD", 0}, {"HOUR RUNS ON", 0}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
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
        en_param_text(P_MWIND, x, o);
        msg_text("WIND", o, t);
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


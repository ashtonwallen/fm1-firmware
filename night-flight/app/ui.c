/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * NIGHT FLIGHT: ashtonwallen, 2026 */
/* NIGHT FLIGHT's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the next flight (a short fade)
 *   REC            CIRCLE: this leg goes on          OCT- / OCT+   the keys' octave
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Tone
 *   HOME ENV GLO   the pages: Flight, Sound, Setup (SELECT steps through them); FX the Mix (HOME back)
 *   KNOB 1-4       the page's four values
 *   keys           play along (the Keys instrument)
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  its recipe */
#include "fastmath.h"

enum { V_FLIGHT, V_SOUND, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Flight", "Sound", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_SPEED, P_TOWNS, P_TONE, P_SPACE},
    {P_ECHO, P_CHORUS, P_GLASS, P_SWELL},
    {P_WIDTH, P_LENGTH, P_KEYS, K_LEDS},
    {P_PAD, P_LIGHTS, P_BASS, P_CABIN},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Speed", "Towns", "Tone", "Space"},
    {"Echo", "Chorus", "Glass", "Swell"},
    {"Width", "Length", "Keys", "Lights"},
    {"Pad", "Lights", "Bass", "Cabin"},
};

/* the screen's colours: a dark cabin, warm lamps */
#define K_BG RGB(20, 20, 32)                   /* the cabin wall: the header, the knobs */
#define K_PANEL RGB(40, 40, 58)
#define K_LINE RGB(56, 56, 78)
#define K_DIM RGB(146, 146, 170)
#define K_TEXT RGB(240, 234, 222)
#define K_ACC RGB(255, 178, 92)                /* sodium amber */
#define K_SOFT RGB(214, 170, 120)
#define K_LOW RGB(236, 92, 72)                 /* the battery at one bar or none */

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
    uint8_t arrived;                   /* the first sound has been asked for */
    char msg[2][28];
    uint32_t msg_until;
    int8_t touched;
    uint32_t touch_until;
    uint32_t frame;
    uint32_t sig[3];
    uint32_t keys_on;                  /* the keys sounding (played along), as MIDI notes, key bit */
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
static char *cat_time(char *b, uint32_t ms)      /* "2:05" */
{
    uint32_t s = ms / 1000u;
    b = cat_u(b, s / 60u);
    *b++ = ':';
    *b++ = (char)('0' + s % 60u / 10u);
    *b++ = (char)('0' + s % 10u);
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
    en_skip();                                   /* on to a new flight in the new preset */
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
    say_as("PRESET", en_style_name(proj.style), 0);
    sp_style();
    mark_dirty();
}

static void keys_off(void)
{
    int k;
    for (k = 0; k < NKEYS; k++)
        if (ui.keys_on >> k & 1u)
            en_note(53 + k + (proj.oct - 2) * 12, 0);
    ui.keys_on = 0;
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
        en_skip();
        say("NEXT FLIGHT", 0);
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
            say("PAUSED", 0);
        } else {
            en_play(1);
            say("PLAYING", 0);
        }
        break;
    case B_REC:
        say("CIRCLE", en_repeat_on ? "OFF" : "ON");
        en_repeat(!en_repeat_on);
        break;
    case B_OCTDN: case B_OCTUP: {
        int o = proj.oct + (b == B_OCTUP ? 1 : -1);
        char t[8];
        if (o < 0 || o > 4) {
            warn("KEYS OCTAVE", o < 0 ? "LOWEST" : "HIGHEST");
            break;
        }
        keys_off();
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

/* MIDI in (USB and the TRS jack): notes play along on the Keys instrument */
static void midi_in(void)
{
    uint32_t pkt;
    while (plat_midi_in(&pkt, 0)) {
        uint32_t st = (pkt >> 8) & 0xF0u, n = (pkt >> 16) & 0x7Fu, v = pkt >> 24;
        if (st == 0x90u && v)
            en_note((int)n, (int)v);
        else if (st == 0x80u || st == 0x90u)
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
    for (i = 0; i < NKEYS; i++)
        if (ch >> i & 1u) {
            int note = 53 + (int)i + (proj.oct - 2) * 12;   /* key 0 is F3 */
            if (keys >> i & 1u) {
                en_note(note, 96);
                ui.keys_on |= 1u << i;
            } else if (ui.keys_on >> i & 1u) {
                en_note(note, 0);
                ui.keys_on &= ~(1u << i);
            }
        }
    midi_in();
    if ((e = plat_enc(EN_SELECT)) != 0) {        /* SELECT: the pages */
        int v = (int)ui.view + (e > 0 ? 1 : -1);
        if (v >= 0 && v < NVIEWS)
            set_view(v);
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: Tone, from any page */
        char t[12];
        turn(EN_ALGO, P_TONE, e);
        en_param_text(P_TONE, proj.par[P_TONE], t);
        if (ui.view == V_FLIGHT) {
            ui.touched = 2;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("TONE", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_style(proj.style + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                       /* held: the preset back to its recipe (not saved) */
        ui.btn_used |= 1u << B_SAVE;
        ui.help = 0;
        project_style_reset();
        project_apply();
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
/* three bands: the header (28 px), the window (144), the knobs (68) */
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
/* a thick anti-aliased line: discs along it (ymax: nothing drawn below) */
static void rod(float x0, float y0, float x1, float y1, float r, uint16_t c, float ymax)
{
    float dx = x1 - x0, dy = y1 - y0, len = fm_sqrtf(dx * dx + dy * dy), t;
    int i, n = (int)(len / 1.2f) + 1;
    for (i = 0; i <= n; i++) {
        t = (float)i / (float)n;
        if (y0 + dy * t <= ymax)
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

/* the header: the preset in a tag; on the right the battery, the tempo (or DRIFT: no pulse), the leg (filled
 * while circling), unsaved */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until, leg = en_leg % LG_N;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_bpm << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)en_repeat_on << 17 | (uint32_t)ui.dirty << 18 |
                                                   (uint32_t)msg << 19 | (uint32_t)leg << 20 |
                                                   (uint32_t)en_manner << 24),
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
        int32_t x = 232, w = text_w(&FONT_B, en_style_name(proj.style)) + 12, lw;
        char s[8];
        caps(s, en_leg_name(leg), sizeof s);
        lw = text_w(&FONT_XS, s) + 8;
        if (batt() >= 0) {
            x -= BATT_W;
            draw_batt(x, batt());
            x -= 8;
        }
        if (ui.dirty) {
            cv_round(x - 5, 12, 5, 5, 2, K_DIM);
            x -= 11;
        }
        if (en_manner == MN_DRIFT) {             /* no pulse */
            x -= text_w(&FONT_XS, "DRIFT");
            cv_text(x, 8, &FONT_XS, "DRIFT", en_playing ? K_TEXT : K_DIM);
        } else {
            cat_s(cat_u(t, en_bpm), "");
            if (x - 60 - lw > 4 + w) {           /* (a long name: the number alone) */
                x -= text_w(&FONT_XS, "BPM");
                cv_text(x, 8, &FONT_XS, "BPM", K_DIM);
            }
            x -= text_w(&FONT_S, t) + 3;
            cv_text(x, 6, &FONT_S, t, en_playing ? K_TEXT : K_DIM);
        }
        if (!en_playing) {                       /* resting: two bars */
            x -= 14;
            cv_rect(x, 9, 3, 10, K_DIM);
            cv_rect(x + 5, 9, 3, 10, K_DIM);
        }
        if (x - lw - 4 > 4 + w) {                /* the leg, in an outlined tag; filled while circling on it */
            x -= lw + 6;
            cv_round(x, 7, lw, 15, 5, en_repeat_on ? K_ACC : K_SOFT);
            if (!en_repeat_on)
                cv_round(x + 1, 8, lw - 2, 13, 4, K_BG);
            cv_text(x + 4, 7, &FONT_XS, s, en_repeat_on ? K_BG : K_SOFT);
        }
        cv_round(4, 4, w, 20, 6, K_ACC);         /* the preset always */
        cv_text(10, 6, &FONT_B, en_style_name(proj.style), K_BG);
    }
    cv_blit(0, 0);
}

/* ---- the window: a seat on the left side, looking out and down past the wing. The ground slides from right to left.
 * Every note is a light below, placed by its pitch (high ones far off near the horizon, low ones close under), and it
 * sounds as it reaches the wing's leading edge, where it flares and fades as the note does. Round them each place's
 * silent lights. Cloud, sea and peaks come with the legs; at dawn the horizon warms. Under the window, the flight's
 * title and its route, leg by leg */
#define WIN_X0 5
#define WIN_X1 234
#define WIN_Y0 2
#define WIN_Y1 120
#define WIN_R 36
#define HZ 42                            /* the horizon */
#define TIP_X 66
#define TIP_Y 57
#define NSTAR 34

static struct {
    uint8_t in[WIN_Y1 - WIN_Y0 + 1];     /* the window's curve: each row's inset */
    uint8_t made;
    float cloud, sea, peak, dawn, dim;   /* how much of each there is, easing */
    float roll;                          /* the ground's travel, in beats (for what has no note) */
    int32_t pos;
    uint32_t track;
} wn;

static float edge_x(float y)             /* the wing's leading edge */
{
    return (float)TIP_X + (y - (float)TIP_Y) * 0.60f;
}
static float ground_v(float y) { return 4.6f + (y - (float)HZ) * 0.165f; }   /* pixels a beat: near is faster */
static float ground_x(float y, float beats) { return edge_x(y) + beats * ground_v(y); }
static uint32_t wn_hash(uint32_t a, uint32_t b)
{
    uint32_t h = a * 2654435761u ^ (b + 0x9E37u) * 0x85EBCA6Bu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    return h ^ h >> 13;
}
static int wn_in(int32_t x, int32_t y)
{
    return y >= WIN_Y0 && y <= WIN_Y1 && x >= WIN_X0 + wn.in[y - WIN_Y0] && x <= WIN_X1 - wn.in[y - WIN_Y0];
}
static void wn_px(int32_t x, int32_t y, uint16_t c, int a)
{
    if (a > 0 && wn_in(x, y))
        px_blend(x, y, c, (uint32_t)a);
}
/* a soft light: a bright middle, a glow falling off to r */
static void glow(float cx, float cy, float r, uint16_t c, float a)
{
    int32_t x, y, x0 = (int32_t)(cx - r), x1 = (int32_t)(cx + r + 1.0f), y0 = (int32_t)(cy - r),
            y1 = (int32_t)(cy + r + 1.0f);
    float ir = 1.0f / (r * r);
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, d = 1.0f - (dx * dx + dy * dy) * ir;
            if (d > 0.0f)
                wn_px(x, y, c, q16(a * d * d));
        }
}
typedef struct { float r, g, b; } rgb_t;
static rgb_t rgb_mix(rgb_t a, rgb_t b, float t)
{
    rgb_t c = {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
    return c;
}
static uint16_t rgb_565(rgb_t c, float d)        /* d: a dither, 0..1 of a step */
{
    int r = (int)(c.r * (31.0f / 255.0f) + d), g = (int)(c.g * (63.0f / 255.0f) + d), b = (int)(c.b * (31.0f / 255.0f) + d);
    r = r > 31 ? 31 : r, g = g > 63 ? 63 : g, b = b > 31 ? 31 : b;
    return (uint16_t)(r << 11 | g << 5 | b);
}
static void wn_row(int32_t y, rgb_t c)
{
    static const float D[2][2] = {{0.2f, 0.7f}, {0.95f, 0.45f}};
    uint16_t a = swap16(rgb_565(c, D[y & 1][0])), b = swap16(rgb_565(c, D[y & 1][1]));
    uint16_t *q = &cv_px[(uint32_t)y * cv_w];
    int32_t x, x0 = WIN_X0 + wn.in[y - WIN_Y0], x1 = WIN_X1 - wn.in[y - WIN_Y0];
    for (x = x0; x <= x1; x++)
        q[x] = x & 1 ? b : a;
}
static uint16_t inst_col(int i)
{
    static const uint16_t C[I_N] = {RGB(255, 190, 104), RGB(204, 228, 255), RGB(255, 134, 104), RGB(255, 240, 200)};
    return C[(unsigned)i < I_N ? i : 0];
}
static void ease(float *v, float t, float k) { *v += (t - *v) * k; }

static void draw_window(void)
{
    int32_t x, y, now = en_pos;
    int leg = en_leg % LG_N, i, k;
    uint32_t w, ms = en_now_ms;
    float beat = (float)now * (1.0f / (float)EN_TPB), wing_a;
    static const rgb_t SKY0 = {6, 8, 24}, SKY1 = {26, 32, 66}, DAWN0 = {38, 48, 96}, DAWN1 = {250, 160, 112};
    static const rgb_t LAND0 = {18, 20, 34}, LAND1 = {7, 8, 16}, SEA0 = {20, 32, 62}, SEA1 = {6, 12, 28};
    if (!wn.made) {
        wn.made = 1;
        for (y = 0; y <= WIN_Y1 - WIN_Y0; y++) {
            int e = y < WIN_R ? WIN_R - y : y > WIN_Y1 - WIN_Y0 - WIN_R ? y - (WIN_Y1 - WIN_Y0 - WIN_R) : 0;
            wn.in[y] = (uint8_t)((float)WIN_R - fm_sqrtf((float)(WIN_R * WIN_R - e * e)) + 0.5f);
        }
    }
    {                                            /* what is out there, easing from leg to leg */
        float k_ = 0.012f, d = 0.0f;
        if (leg == LG_DAWN && en_leg_i < en_nlegs) {
            int a = en_leg_at[en_leg_i], n = en_leg_at[en_leg_i + 1] - a;
            d = 0.25f + 0.75f * (float)(en_block - a) / (float)(n > 1 ? n - 1 : 1);
        }
        if (wn.track != en_track_no) {           /* a new flight: its own night at once */
            wn.track = en_track_no;
            k_ = 1.0f;
        }
        ease(&wn.cloud, leg == LG_CLOUD ? 1.0f : leg == LG_CLIMB ? 0.25f : 0.0f, k_);
        ease(&wn.sea, leg == LG_OCEAN ? 1.0f : 0.0f, k_);
        ease(&wn.peak, leg == LG_PEAKS ? 1.0f : 0.0f, k_);
        ease(&wn.dawn, d, k_ * 0.6f);
        ease(&wn.dim, en_playing && en_phase != PH_GAP ? 1.0f : 0.35f, 0.06f);
    }
    /* the sky, the ground */
    for (y = WIN_Y0; y <= WIN_Y1; y++) {
        rgb_t c;
        if (y < HZ) {
            float t = (float)(y - WIN_Y0) / (float)(HZ - WIN_Y0);
            rgb_t n = rgb_mix(SKY0, SKY1, t * t), d = rgb_mix(DAWN0, DAWN1, t * t * t);
            c = rgb_mix(n, d, wn.dawn * (0.35f + 0.65f * t));
        } else {
            float t = (float)(y - HZ) / (float)(WIN_Y1 - HZ);
            rgb_t l = rgb_mix(LAND0, LAND1, fm_sqrtf(t)), o = rgb_mix(SEA0, SEA1, fm_sqrtf(t));
            rgb_t g = {74, 58, 74};
            c = rgb_mix(l, o, wn.sea);
            c = rgb_mix(c, g, wn.dawn * 0.75f * (1.0f - t));
        }
        wn_row(y, c);
    }
    for (i = 0; i < NSTAR; i++) {                /* the stars */
        uint32_t h = wn_hash(en_track_seed, (uint32_t)i);
        float a = (0.35f + 0.65f * (float)(h >> 24) * (1.0f / 255.0f)) * (1.0f - 0.9f * wn.dawn);
        a *= 0.8f + 0.2f * fm_sinf((float)(ms % 100000u) * 0.0016f + (float)(h & 63u));
        wn_px(8 + (int32_t)(h % 224u), 4 + (int32_t)(h >> 9 & 31u), RGB(226, 232, 255), q16(a));
    }
    if (en_track_seed & 4u) {                    /* some nights a moon, and its road on the sea */
        glow(182.0f, 20.0f, 15.0f, RGB(180, 190, 230), 0.35f * (1.0f - 0.7f * wn.dawn));
        disc(182.0f, 20.0f, 5.5f, RGB(236, 232, 214));
        disc(179.6f, 18.8f, 4.8f, mix(RGB(200, 200, 196), RGB(236, 232, 214), 6));
    }
    if (wn.sea > 0.05f)
        for (y = HZ + 2; y < WIN_Y1; y += 2)
            for (k = 0; k < 5; k++) {
                uint32_t h = wn_hash((uint32_t)y, (uint32_t)k * 7u + ms / 420u);
                float sp = 5.0f + (float)(y - HZ) * 0.42f;
                int32_t gx = (en_track_seed & 4u ? 182 : 120) + (int32_t)(((float)(h & 255u) * (1.0f / 128.0f) - 1.0f) * sp),
                        ln = 1 + (y - HZ) / 22;
                if (h >> 20 & 1u)
                    for (x = 0; x < ln; x++)
                        wn_px(gx + x, y, RGB(150, 168, 214), q16(wn.sea * (en_track_seed & 4u ? 0.42f : 0.16f)));
            }
    if (wn.peak > 0.04f)                         /* the peaks: two ridges with snow on them, sliding by */
        for (k = 0; k < 2; k++) {
            float v = k ? 9.0f : 5.2f, base = (float)(k ? HZ + 40 : HZ + 12), amp = (k ? 34.0f : 20.0f) * wn.peak;
            uint16_t body = k ? RGB(20, 24, 44) : RGB(30, 36, 64), snow = k ? RGB(118, 130, 172) : RGB(84, 96, 140),
                     lit = k ? RGB(40, 46, 76) : RGB(44, 52, 86);   /* the side the moon is on */
            for (x = WIN_X0; x <= WIN_X1; x++) {
                float u = ((float)x + beat * v) * (k ? 0.021f : 0.034f) + 7.0f * (float)k, f = u - fm_floorf(u), g, top;
                uint32_t c0 = (uint32_t)(int32_t)fm_floorf(u);
                float h0 = (float)(wn_hash(c0, 3u) & 255u) * (1.0f / 255.0f), h1 = (float)(wn_hash(c0 + 1u, 3u) & 255u) *
                                                                                (1.0f / 255.0f);
                g = f < 0.5f ? h0 * (1.0f - 2.0f * f) : h1 * (2.0f * f - 1.0f);
                g += 0.10f * fm_fabsf(fm_sinf(u * 9.0f)) + 0.04f * fm_fabsf(fm_sinf(u * 23.0f));
                top = base - amp * g;
                for (y = (int32_t)top; y <= WIN_Y1; y++) {
                    int32_t dy = y - (int32_t)top, fall = dy * 16 / ((int32_t)(amp * g) + 4);
                    if (y >= (int32_t)(base + 22.0f))
                        break;
                    wn_px(x, y, f <= 0.5f ? (dy < 2 && g > 0.3f ? lit : body)
                          : dy < (int32_t)((g - 0.25f) * (k ? 15.0f : 9.0f)) ? snow
                          : mix(lit, body, fall > 16 ? 16 : fall),
                          (int)(wn.peak * 16.0f) * (y > (int32_t)base ? 22 - (y - (int32_t)base) : 22) / 22);
                }
            }
        }
    /* the places' silent lights */
    w = en_town_w;
    for (i = 0; i < EN_NTOWN; i++) {
        static const uint8_t N[5] = {2, 9, 26, 84, 30};
        en_town_t t = *(const en_town_t *)&EN_TOWN[i];
        float t0, tl;
        if (!t.len || w == 0u)
            continue;
        t0 = (float)(t.tick - now) * (1.0f / (float)EN_TPB);
        tl = (float)t.len * (1.0f / (float)EN_TPB);
        for (k = 0; k < N[t.big > 4 ? 4 : t.big]; k++) {
            uint32_t h = wn_hash(t.seed, (uint32_t)k), h2 = wn_hash(h, 5u);
            float u = (float)(h & 1023u) * (1.0f / 1023.0f), v = (float)(h >> 10 & 1023u) * (1.0f / 1023.0f), gy, gx, a;
            if (t.big == 4) {                    /* a coast road: a line that bends */
                u = (float)k / 29.0f;
                gy = (float)HZ + 22.0f + 16.0f * fm_sinf(u * 4.0f + (float)(t.seed & 7u)) + 2.0f * v;
            } else if (t.big == 3 && (k & 1)) {  /* a city: half its lights along its streets */
                gy = (float)HZ + 8.0f + 9.0f * (float)(h >> 10 & 7u);
            } else
                gy = (float)HZ + 6.0f + (t.big == 3 ? 66.0f : 46.0f) * v * (0.4f + 0.6f * v);
            gx = ground_x(gy, t0 + (t.big < 3 ? u * (tl + 2.0f) - 1.0f : u * tl));
            if (gx < (float)WIN_X0 || gx > (float)WIN_X1)
                continue;
            a = (0.30f + 0.6f * (float)(h2 & 255u) * (1.0f / 255.0f)) * (1.0f - 0.85f * wn.cloud) * wn.dim * (1.0f - 0.5f * wn.dawn);
            wn_px((int32_t)gx, (int32_t)gy, h2 >> 8 & 3u ? RGB(236, 160, 84) : RGB(190, 206, 236), q16(a));
        }
    }
    if (wn.cloud > 0.03f)                        /* the cloud's top: three soft layers */
        for (k = 0; k < 3; k++) {
            static const uint16_t CC[3] = {RGB(58, 66, 106), RGB(70, 78, 122), RGB(88, 96, 142)};
            float v = 5.0f + 3.6f * (float)k, base = (float)(HZ + 6 + k * 24), am = 4.0f + 3.6f * (float)k;
            uint16_t cc = mix(CC[k], RGB(222, 150, 136), q16(wn.dawn * 0.6f));
            int a = q16(wn.cloud * 0.92f);
            for (x = WIN_X0; x <= WIN_X1; x++) {
                float u = ((float)x + beat * v) * (0.072f - 0.017f * (float)k) + 2.1f * (float)k;
                float top = base - am * (fm_fabsf(fm_sinf(u)) + 0.6f * fm_fabsf(fm_sinf(u * 1.7f + 1.0f)) +
                                         0.25f * fm_fabsf(fm_sinf(u * 4.3f)));
                int32_t yt = (int32_t)top, ye = k == 2 ? WIN_Y1 : (int32_t)base + 24;
                for (y = yt; y <= ye; y++)
                    {                                /* bright on top, dark in its folds */
                    int d = y - yt < 26 ? (y - yt) * 9 / 26 : 9;
                    wn_px(x, y, y - yt < 2 ? mix(cc, K_TEXT, 3 - (y - yt)) : mix(cc, RGB(24, 28, 56), d), y == yt ? a / 2 : a);
                }
            }
        }
    /* the notes to come: their lights, brighter as they near the wing */
    w = en_light_w;
    for (i = 0; i < EN_NLIGHT; i++) {
        en_light_t n = *(const en_light_t *)&EN_LIGHT[i];
        float b, gx, gy, v, pn;
        if (!n.vel)
            continue;
        b = (float)(n.tick - now) * (1.0f / (float)EN_TPB);
        if (b < 0.0f || b > 34.0f)
            continue;
        pn = fm_clampf(((float)n.note - 46.0f) * (1.0f / 44.0f), 0.0f, 1.0f);
        gy = (float)WIN_Y1 - 8.0f - pn * 62.0f;
        gx = ground_x(gy, b);
        if (gx > (float)WIN_X1 + 4.0f)
            continue;
        v = (0.45f + (float)n.vel * (1.0f / 127.0f)) * wn.dim;
        if (wn.cloud > 0.3f)                     /* through the cloud: a glow */
            glow(gx, gy, 6.0f, inst_col(n.inst), v * 0.7f * wn.cloud);
        else if (n.inst == I_LEAD)
            glow(gx, gy, 4.6f, inst_col(n.inst), v * 0.8f);
        else
            glow(gx, gy, 2.6f, inst_col(n.inst), v * 0.55f);
        wn_px((int32_t)gx, (int32_t)gy, inst_col(n.inst), q16(v * 1.3f));
        wn_px((int32_t)gx + 1, (int32_t)gy, inst_col(n.inst), q16(v * 0.8f));
    }
    /* the wing: over the lights that have passed under it */
    for (y = TIP_Y; y <= WIN_Y1; y++) {
        float xe = edge_x((float)y), t = (float)(y - TIP_Y) / (float)(WIN_Y1 - TIP_Y), xt = (float)TIP_X - 7.0f - 62.0f * t;
        int32_t x0 = xt < (float)WIN_X0 ? WIN_X0 : (int32_t)xt, x1 = (int32_t)xe;
        uint16_t c = mix(RGB(34, 38, 58), RGB(17, 19, 32), q16(t));
        c = mix(c, RGB(190, 128, 112), q16(wn.dawn * 0.35f * (1.0f - t)));
        for (x = x0; x <= x1; x++)
            wn_px(x, y, x > x1 - 3 ? mix(c, RGB(120, 130, 164), 9) : c, x == x1 ? 10 : 16);
        if (y > TIP_Y + 12) {                    /* the flap's line */
            int32_t fx = (int32_t)(xt + (xe - xt) * 0.30f);
            wn_px(fx, y, RGB(8, 9, 18), 12);
        }
    }
    rod((float)TIP_X - 3.0f, (float)TIP_Y, (float)TIP_X - 8.0f, (float)TIP_Y - 11.0f, 1.3f, RGB(40, 44, 66), 240.0f);
    /* the notes now: flaring on the leading edge */
    for (i = 0; i < EN_NLIGHT; i++) {
        en_light_t n = *(const en_light_t *)&EN_LIGHT[i];
        float b, gy, v, pn;
        if (!n.vel || n.tick > now)
            continue;
        b = (float)(now - n.tick) * 60.0f / ((float)EN_TPB * (float)(en_bpm ? en_bpm : 60));   /* seconds */
        if (b > 4.0f)
            continue;
        pn = fm_clampf(((float)n.note - 46.0f) * (1.0f / 44.0f), 0.0f, 1.0f);
        gy = (float)WIN_Y1 - 8.0f - pn * 62.0f;
        v = (0.5f + (float)n.vel * (1.0f / 110.0f)) * fm_expf(-b * (n.inst == I_LEAD ? 0.7f : 1.3f));
        glow(edge_x(gy), gy, 5.0f + 4.0f * fm_minf(b * 3.0f, 1.0f) + (float)n.vel * 0.05f, inst_col(n.inst), v * 0.9f);
        if (b < 0.7f)
            disc(edge_x(gy), gy, 1.6f, mix(inst_col(n.inst), RGB(255, 255, 255), 8));
    }
    /* the wing's lights: the red one steady, the white one every other bar */
    wing_a = beat * 0.125f;
    wing_a -= fm_floorf(wing_a);
    glow((float)TIP_X - 8.0f, (float)TIP_Y - 11.0f, 6.0f, RGB(255, 60, 44), 0.75f);
    if (wing_a < 0.02f && en_playing)
        glow((float)TIP_X - 8.0f, (float)TIP_Y - 11.0f, 15.0f, RGB(255, 255, 255), 0.9f);
    /* the keys: a star flares */
    for (i = 0; i < EN_NKLOG; i++)
        if (EN_KLOG_T[i] && ms - EN_KLOG_T[i] < 2200u) {
            float a = 1.0f - (float)(ms - EN_KLOG_T[i]) * (1.0f / 2200.0f);
            float sx = 20.0f + (float)(EN_KLOG_N[i] * 5 % 200), sy = 34.0f - (float)(EN_KLOG_N[i] % 12) * 2.0f;
            glow(sx, sy, 7.0f, RGB(220, 232, 255), a * a);
        }
    /* the window's rim: a lamp's light on it, brighter as the chime rings */
    {
        float ch = en_chime_ms && ms - en_chime_ms < 3000u ? 1.0f - (float)(ms - en_chime_ms) * (1.0f / 3000.0f) : 0.0f;
        for (y = WIN_Y0; y <= WIN_Y1; y++) {
            int32_t in = wn.in[y - WIN_Y0], nx = y < HZ ? (y > WIN_Y0 ? wn.in[y - WIN_Y0 - 1] : 40)
                                                      : (y < WIN_Y1 ? wn.in[y - WIN_Y0 + 1] : 40), j;
            uint16_t rim = mix(RGB(52, 50, 68), RGB(150, 118, 92), q16((1.0f - (float)y / (float)WIN_Y1) * 0.6f + ch * 0.6f));
            for (j = in - 2; j <= (nx > in + 1 ? nx : in + 1); j++) {
                int a = j < in ? 8 : 16;
                px_blend(WIN_X0 + j, y, rim, (uint32_t)a);
                px_blend(WIN_X1 - j, y, rim, (uint32_t)a);
            }
        }
        cv_rect(WIN_X0 + 40, WIN_Y0, WIN_X1 - WIN_X0 - 79, 1, mix(RGB(52, 50, 68), RGB(150, 118, 92), q16(0.6f + ch * 0.4f)));
        cv_rect(WIN_X0 + 40, WIN_Y1, WIN_X1 - WIN_X0 - 79, 1, RGB(52, 50, 68));
    }
}

/* under the window: the flight's title, its key and time; the route: a line a leg, what is flown in amber */
static void draw_route(void)
{
    char t[40], w2[44], *e;
    int i, j, nb = en_leg_at[en_nlegs % (EN_MAXLEG + 1)];
    int32_t w, x0 = 8, x1 = 232;
    float at;
    en_title(en_track_seed, t);
    t[0] = (char)(t[0] - 32);
    for (i = j = 0; t[i] && j < 42; i++) {       /* (the small font's space is narrow) */
        w2[j++] = t[i];
        if (t[i] == ' ')
            w2[j++] = ' ';
    }
    w2[j] = 0;
    cv_text(8, 122, &FONT_XS, w2, en_playing ? K_TEXT : K_DIM);
    if (en_phase == PH_GAP)
        cat_s(t, "next");
    else {
        e = cat_s(t, EN_NOTE_NAME[en_key % 12]);
        e = cat_s(e, "  ");
        e = cat_s(e, en_mode_name(en_mode));
        e = cat_s(e, "   ");
        cat_time(e, en_track_ms);
    }
    w = text_w(&FONT_XS, t);
    cv_text(232 - w, 122, &FONT_XS, t, en_phase == PH_GAP ? K_ACC : K_DIM);
    if (nb < 1)
        return;
    at = (float)en_block + (float)(en_pos % EN_BLOCK) * (1.0f / (float)EN_BLOCK);
    if (en_phase != PH_FLY)
        at = (float)nb;
    for (i = 0; i < en_nlegs; i++) {
        int32_t a = x0 + (x1 - x0) * en_leg_at[i] / nb, b = x0 + (x1 - x0) * en_leg_at[i + 1] / nb - 3, p;
        p = x0 + (int32_t)((float)(x1 - x0) * at / (float)nb);
        cv_rect(a, 139, b - a, 2, i == en_leg_i ? K_DIM : K_LINE);
        if (p > a)
            cv_rect(a, 139, (p < b ? p : b) - a, 2, K_ACC);
    }
    disc((float)x0 + (float)(x1 - x0) * at / (float)nb, 140.0f, 2.6f, K_TEXT);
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
    case B_HOME: L("THE FLIGHT"); L("SPEED, TOWNS, TONE, SPACE"); L("FROM THE MIX: BACK"); break;
    case B_ENV: L("THE SOUND"); L("ECHO, CHORUS, GLASS,"); L(" SWELL"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, LENGTH, KEYS,"); L(" LIGHTS"); break;
    case B_FX: L("THE MIX"); L("PAD, LIGHTS, BASS, CABIN"); L("OFF TO +6 DB, FOR ALL"); L("HOME: BACK"); break;
    case B_EDIT: L("THE NEXT FLIGHT:"); L("A NEW ROUTE, KEY, THEMES"); break;
    case B_REC: L("CIRCLE: STAY ON THIS LEG"); L("AGAIN: FLY ON"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PRESET"); L("KEEP HOLDING: THIS PRESET"); L(" BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE PRESET"); L("ALGORITHM: TONE"); break;
    default: break;
    }
#undef L
    return n;
}

static void draw_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    cv_round(16, 14, 208, 116, 6, K_LINE);
    cv_round(17, 15, 206, 114, 6, K_PANEL);
    cv_round(16, 14, 208, 26, 6, K_ACC);
    cv_rect(16, 34, 208, 6, K_ACC);
    text_c(120, 18, &FONT_B, BTN_LABEL[ui.help - 1], K_BG);
    for (k = 0; k < n; k++)
        text_c(120, 52 + k * 19, &FONT_S, l[k] + (l[k][0] == ' '), K_TEXT);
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
    h = hash(hash(2166136261u, en_now_ms / 50u), en_track_seed ^ (uint32_t)en_phase << 2 ^ (uint32_t)en_playing << 4);
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, K_BG);
    draw_window();
    draw_route();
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

/* the lights: the page's button, PLAY, REPEAT; the chord's notes on the keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = en_chord_pcs;
    b |= 1u << VIEW_BTN[ui.view];
    if (en_playing)
        b |= 1u << B_PLAY;
    if (en_repeat_on)
        b |= 1u << B_REC;
    if (proj.leds && en_playing)
        for (i = 0; i < NKEYS; i++)
            if (pcs >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k | ui.keys);
}

/* AUTOSAVE (the flash wears, and a write can glitch the sound): the settings once the knobs have rested 10 s, at
 * most every 5 minutes, at a quiet moment: a flight's last chord or the quiet after it, or resting; after half an hour
 * of waiting, wherever it is. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WAIT 1800000u
static void autosave(void)
{
    uint32_t now = plat_ms(), since = now - ui.saved_t;
    int quiet = !en_playing || en_phase != PH_FLY || since >= AUTOSAVE_WAIT;
    if (!ui.dirty || !quiet || ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_REST || since < AUTOSAVE_SETTINGS)
        return;
    if (project_save() == 0)
        ui.dirty = 0;
    ui.saved_t = now;                            /* (a failed save waits its turn too) */
}

/* ------------------------------------------------------ screen reader --- */
/* The screen as text for a screen reader (announce.c; fm1-reader): a page once it settles, with its knobs; a
 * knob as it turns; a help card as it comes up; each new flight (its title, key, speed); playing and
 * paused; what a button did (say). WHERE is the whole screen in two: the page and the header, then the flight. */
static struct {
    uint8_t view, help, started;
    int16_t val[4];
    uint32_t track;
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
static void sp_key(void)                         /* "F Dorian" */
{
    sp_cat(EN_NOTE_NAME[en_key % 12]);
    sp_cat(" ");
    sp_cat(en_mode_name(en_mode));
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
    sp_cat(sp_tp.playing ? ", playing" : ", paused");
    if (en_repeat_on)
        sp_cat(", circling");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}
static void sp_track_text(void)                  /* "Flight 12, over quiet counties. F minor, 52 BPM" */
{
    char t[40];
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Flight ");
    sp_int(en_track_no);
    sp_cat(", ");
    en_title(en_track_seed, t);
    sp_cat(t);
    sp_cat(". ");
    sp_key();
    sp_cat(", ");
    sp_int(en_bpm);
    sp_cat(" BPM");
}
static void sp_record(void)                      /* WHERE's second part: the flight, its leg, how far in */
{
    char t[12];
    sp_track_text();
    sp_cat(". ");
    sp_cat(en_leg_name(en_leg));
    sp_cat(", ");
    cat_time(t, en_track_ms);
    sp_cat(t);
    sp_cat(" of ");
    cat_time(t, en_track_len_ms);
    sp_cat(t);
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
    sp_cat("PRESET ");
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
    sp.track = en_track_no;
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
        ann_say(en_playing ? "PLAYING" : "PAUSED", 0, 0);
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
    if (en_track_no != sp.track && en_phase != PH_GAP) {   /* a new flight: queued */
        sp.track = en_track_no;
        sp_track_text();
        ann_say(sp_buf, 0, 0);
    }
}

#ifdef PLAT_HOST
/* every page, knob value, help card, title and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"}, {"NEXT FLIGHT", 0},
                                         {"PAUSED", 0}, {"PLAYING", 0}, {"CIRCLE", "ON"}, {"CIRCLE", "OFF"},
                                         {"SAVED", 0}, {"KEYS OCTAVE", "-2"}, {"KEYS OCTAVE", "-1"},
                                         {"KEYS OCTAVE", "0"}, {"KEYS OCTAVE", "+1"}, {"KEYS OCTAVE", "+2"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}, {"KEYS OCTAVE", "LOWEST"},
                                          {"KEYS OCTAVE", "HIGHEST"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    uint32_t keep_no = en_track_no, keep_seed = en_track_seed;
    uint8_t keep_key = en_key, keep_mode = en_mode, keep_rep = en_repeat_on, keep_leg = en_leg;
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
    for (x = 0; x < 8; x++) {                    /* WHERE: playing, paused, unsaved, repeat, the modes */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_repeat_on = (uint8_t)(x == 5);
        en_key = (uint8_t)(x * 5 % 12);
        en_mode = (uint8_t)(x % 5);
        en_leg = (uint8_t)(x % LG_N);
        proj.style = (uint8_t)(x * 3 % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    for (x = 0; x < 300; x++) {                  /* flights: their titles, keys and speeds */
        en_track_no = (uint32_t)x + 1u;
        en_track_seed = en_track_rand(0x4E464C54u, (uint32_t)x + 1u);
        en_key = (uint8_t)(x % 12);
        en_mode = (uint8_t)(x % 5);
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    en_track_no = keep_no;
    en_track_seed = keep_seed;
    en_key = keep_key;
    en_mode = keep_mode;
    en_leg = keep_leg;
    en_repeat_on = keep_rep;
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
    for (x = 0; x <= 100; x += 10) {
        char o[12];
        en_param_text(P_TONE, x, o);
        msg_text("TONE", o, t);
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
 * readings (MASTER, the battery) over the first frames, with the power-ons counted */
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
        h = en_track_rand(0x4E464C54u, proj.starts + 1u);
    h = en_track_rand(h ^ plat_master() << 12 ^ (uint32_t)plat_battery_raw(), ui.frame);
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

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * WARM CIRCUITS: ashtonwallen, 2026 */
/* WARM CIRCUITS's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the next piece
 *   REC            REPEAT: this piece goes round     OCT- / OCT+   the keys' octave
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Beat (how busy the drums are; 0: none)
 *   HOME ENV GLO   the pages: Play, Sound, Setup     FX     the Mix page (SELECT steps through them all)
 *   KNOB 1-4       the page's four values
 *   keys           play along on one of the synths
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  its recipe */
#include "fastmath.h"

enum { V_PLAY, V_SOUND, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Play", "Sound", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_BEAT, P_TONE, P_DRIFT},
    {P_ECHO, P_ROOM, P_SWING, P_WARMTH},
    {P_WIDTH, P_LENGTH, P_KEYS, K_LEDS},
    {P_MELODY, P_PADS, P_BASS, P_DRUMS},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Beat", "Tone", "Drift"},
    {"Echo", "Room", "Swing", "Warmth"},
    {"Width", "Length", "Keys", "Lights"},
    {"Melody", "Pads", "Bass", "Drums"},
};

/* the screen's colours: a dark room, warm lights */
#define K_BG RGB(13, 12, 20)
#define K_PANEL RGB(38, 36, 52)
#define K_LINE RGB(64, 62, 84)
#define K_DIM RGB(150, 146, 168)
#define K_TEXT RGB(242, 236, 226)
#define K_ACC RGB(250, 178, 92)
#define K_ROSE RGB(226, 104, 112)
#define K_SECOND RGB(104, 178, 232)            /* the second line */
#define K_LOW RGB(222, 88, 62)                 /* the battery at one bar or none */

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
    uint32_t keys_on;                  /* the keys sounding (played along), as MIDI notes, key bit */
    /* the desk, eased toward what plays */
    uint32_t draw_t;
    float t, hv[NHITS], mel_a, ctr_a, pad_a, pad_y[4], reel, spin, tape, needle;
    uint8_t hits[NHITS];
    int8_t bg_look;                    /* the light the room was drawn in (-1: none yet) */
    uint8_t arrived;                   /* the first sound has been asked for */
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
    en_skip();                                   /* on to a new piece */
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
        say("NEXT PIECE", 0);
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
        say("REPEAT", en_repeat_on ? "OFF" : "ON");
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

/* MIDI in (USB and the TRS jack): notes play along on the keys' sound */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: Beat, from any page */
        char t[12];
        turn(EN_ALGO, P_BEAT, e);
        en_param_text(P_BEAT, proj.par[P_BEAT], t);
        if (ui.view == V_PLAY) {
            ui.touched = 1;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("BEAT", t);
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
/* three bands: the header (28 px), the desk (144), the knobs (68) */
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

/* the header: the preset in a tag; on the right the battery, unsaved, the tempo, REPEAT */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_bpm << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)en_repeat_on << 17 | (uint32_t)ui.dirty << 18 |
                                                   (uint32_t)msg << 19),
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
        cat_u(t, en_bpm);
        if (!en_repeat_on) {                     /* (REPEAT takes its room: the preset's name stays) */
            x -= text_w(&FONT_XS, "BPM") + 3;
            cv_text(x + 3, 8, &FONT_XS, "BPM", K_DIM);
        }
        x -= text_w(&FONT_S, t);
        cv_text(x, 6, &FONT_S, t, en_playing ? K_TEXT : K_DIM);
        if (!en_playing) {                       /* resting: two bars */
            x -= 14;
            cv_rect(x, 9, 3, 10, K_DIM);
            cv_rect(x + 5, 9, 3, 10, K_DIM);
        }
        if (en_repeat_on) {
            x -= text_w(&FONT_XS, "REPEAT") + 16;
            cv_round(x, 7, text_w(&FONT_XS, "REPEAT") + 8, 15, 5, K_ACC);
            cv_text(x + 4, 7, &FONT_XS, "REPEAT", K_BG);
        }
        w = text_w(&FONT_B, en_style_name(proj.style)) + 12;
        if (4 + w < x - 4) {
            cv_round(4, 4, w, 20, 6, K_ACC);
            cv_text(10, 6, &FONT_B, en_style_name(proj.style), K_BG);
        }
    }
    cv_blit(0, 0);
}

/* ---- the desk: a bedroom at night, small machines on a shelf and a desk: a round scope with the sound on it, a
 * string machine (its sliders the pads' notes), a tape recorder turning; under them the drum machine, a step light
 * for each step of its bar, and a little synth whose keys light with the tune (amber) and the second line (blue).
 * Along the bottom the piece's sections, the one playing filling up. The room is drawn once (bg_px), what moves every
 * frame */
static uint16_t bg_px[240 * MAIN_H] PLAT_POOL;  /* (as the canvas keeps them: byte-swapped) */
#define SHELF_Y 89                               /* the shelf under the first machines */
#define DESK_Y 110                               /* the desk's edge behind the others */
#define FORM_Y 129                               /* the piece's sections */
#define SCOPE_X 31
#define SCOPE_Y 64
#define SCOPE_R 18
#define STEPS_X 13
#define KEYS_X 128
#define KEYS_Y 106

static uint16_t rgbf(float r, float g, float b)  /* a colour from 0..255 floats, clamped */
{
    int R = (int)fm_clampf(r, 0.0f, 255.0f), G = (int)fm_clampf(g, 0.0f, 255.0f), B = (int)fm_clampf(b, 0.0f, 255.0f);
    return RGB(R, G, B);
}
/* light added to a pixel, a (0..1) of the colour r g b (in 5-6-5 steps) */
static void px_add(int32_t x, int32_t y, float a, float r, float g, float b)
{
    uint16_t *q;
    uint32_t c;
    int R, G, B;
    y += cv_oy;
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1 || a <= 0.004f)
        return;
    q = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    c = swap16(*q);
    R = (int)(c >> 11) + (int)(a * r);
    G = (int)((c >> 5) & 63u) + (int)(a * g);
    B = (int)(c & 31u) + (int)(a * b);
    *q = swap16((uint32_t)((R > 31 ? 31 : R) << 11 | (G > 63 ? 63 : G) << 5 | (B > 31 ? 31 : B)));
}
static void glow(float cx, float cy, float r, float a, float cr, float cg, float cb)   /* a soft round light */
{
    int32_t x, y;
    for (y = (int32_t)(cy - r); y <= (int32_t)(cy + r); y++)
        for (x = (int32_t)(cx - r); x <= (int32_t)(cx + r); x++) {
            float dx = (float)x - cx, dy = (float)y - cy, d = (dx * dx + dy * dy) / (r * r);
            if (d < 1.0f)
                px_add(x, y, a * (1.0f - d) * (1.0f - d), cr, cg, cb);
        }
}

/* four lights for the room: a yellow lamp, a green-shaded one, dusk and a pink lamp, only the moon and the machines */
typedef struct {
    uint8_t wall[3], sky0[3], sky1[3], lamp[3], trace[3], wood[3];
    float lit;
} look_t;
static const look_t LOOK[4] = {
    {{52, 48, 66}, {10, 14, 38}, {34, 44, 84}, {31, 40, 14}, {12, 58, 16}, {112, 74, 48}, 0.75f},
    {{34, 54, 56}, {12, 20, 40}, {40, 62, 82}, {24, 46, 14}, {31, 42, 8}, {98, 72, 50}, 0.60f},
    {{62, 40, 72}, {28, 18, 56}, {186, 92, 84}, {31, 26, 18}, {8, 52, 29}, {106, 64, 56}, 0.62f},
    {{28, 34, 62}, {6, 8, 24}, {20, 30, 62}, {20, 34, 29}, {20, 50, 31}, {72, 60, 66}, 0.36f},
};
static const uint8_t STARS[11][2] = {{92, 36}, {99, 47}, {104, 33}, {111, 41}, {87, 52}, {126, 35}, {133, 45}, {139, 33},
                                     {147, 40}, {151, 51}, {124, 52}};

static void knob_dot(int32_t x, int32_t y, uint16_t c, uint16_t mark)   /* a small panel knob */
{
    disc((float)x + 0.5f, (float)y + 0.5f, 2.6f, c);
    px_blend(x, y - 2, mark, 16u);
    px_blend(x, y - 1, mark, 12u);
}

static void bg_build(int look)
{
    const look_t *L = &LOOK[look & 3];
    uint16_t wood = RGB(L->wood[0], L->wood[1], L->wood[2]), wood_hi = mix(wood, RGB(255, 226, 180), 4);
    uint16_t wood_lo = mix(wood, K_BG, 9), body = RGB(46, 46, 54), body_hi = RGB(84, 84, 94), dark = RGB(20, 20, 26);
    int32_t x, y, i;
    cv_begin(240, MAIN_H, K_BG);
    for (y = 20; y < FORM_Y - 2; y++) {          /* the wall, darker toward the top where the title is */
        float l = fm_clampf((float)(y - 20) / 34.0f, 0.0f, 1.0f);
        cv_rect(0, y, 240, 1, mix(K_BG, RGB(L->wall[0], L->wall[1], L->wall[2]), q16(l)));
    }
    /* the window over the string machine: the sky, a few stars, the frame */
    for (y = 31; y < 62; y++) {
        float t = (float)(y - 31) / 30.0f;
        cv_rect(83, y, 74, 1, rgbf((float)L->sky0[0] + t * (float)(L->sky1[0] - L->sky0[0]),
                                   (float)L->sky0[1] + t * (float)(L->sky1[1] - L->sky0[1]),
                                   (float)L->sky0[2] + t * (float)(L->sky1[2] - L->sky0[2])));
    }
    for (i = 0; i < 11; i++)
        px_blend(STARS[i][0], STARS[i][1], RGB(220, 224, 240), (look & 3) == 2 ? 6u : 9u);
    if ((look & 3) == 3) {                       /* the moon */
        disc(143.0f, 41.0f, 5.0f, RGB(232, 232, 220));
        disc(145.5f, 39.5f, 4.4f, rgbf(9.0f, 12.0f, 32.0f));
    }
    for (x = 83; x < 157; x++) {                 /* roofs outside */
        int h = 3 + (int)((uint32_t)(x * 7 / 19) * 5u % 6u);
        cv_rect(x, 60 - h, 1, h + 1, mix(K_BG, RGB(L->sky1[0], L->sky1[1], L->sky1[2]), 2));
    }
    cv_rect(81, 29, 78, 2, RGB(112, 108, 112));
    cv_rect(81, 29, 2, 32, RGB(112, 108, 112));
    cv_rect(157, 29, 2, 32, RGB(96, 92, 98));
    cv_rect(119, 31, 2, 30, RGB(96, 92, 98));
    /* the shelf and the desk */
    cv_rect(0, SHELF_Y, 240, 3, wood);
    cv_rect(0, SHELF_Y, 240, 1, wood_hi);
    cv_rect(0, SHELF_Y + 3, 240, 3, mix(K_BG, wood, 3));
    for (y = DESK_Y; y < FORM_Y - 2; y++)
        cv_rect(0, y, 240, 1, mix(wood_lo, wood, q16((float)(y - DESK_Y) / 16.0f)));
    cv_rect(0, DESK_Y, 240, 1, wood_hi);
    /* the scope: its case, the dark glass, three knobs */
    cv_round(6, 41, 58, 48, 4, body);
    cv_rect(9, 41, 52, 1, body_hi);
    disc((float)SCOPE_X, (float)SCOPE_Y, (float)SCOPE_R + 3.0f, body_hi);
    disc((float)SCOPE_X, (float)SCOPE_Y, (float)SCOPE_R + 1.2f, dark);
    for (y = -SCOPE_R; y <= SCOPE_R; y++)
        for (x = -SCOPE_R; x <= SCOPE_R; x++)
            if (x * x + y * y < SCOPE_R * SCOPE_R) {
                float d = 1.0f - (float)(x * x + y * y) / (float)(SCOPE_R * SCOPE_R);
                px_add(SCOPE_X + x, SCOPE_Y + y, 0.05f + 0.10f * d + (x % 9 == 0 || y % 9 == 0 ? 0.07f : 0.0f),
                       (float)L->trace[0], (float)L->trace[1], (float)L->trace[2]);
            }
    for (i = 0; i < 3; i++)
        knob_dot(57, 52 + i * 12, RGB(150, 146, 140), dark);
    /* the string machine: wooden ends, sliders, a row of tabs */
    cv_round(70, 61, 96, 28, 3, wood);
    cv_rect(75, 61, 86, 28, RGB(38, 36, 44));
    cv_rect(75, 61, 86, 1, RGB(88, 84, 92));
    for (i = 0; i < 4; i++)
        cv_rect(83 + i * 10, 66, 2, 17, dark);
    for (i = 0; i < 5; i++) {
        static const uint8_t TAB[5][3] = {{200, 196, 184}, {200, 196, 184}, {206, 128, 70}, {206, 128, 70}, {150, 62, 56}};
        cv_round(124 + i * 7, 74, 5, 9, 1, RGB(TAB[i][0], TAB[i][1], TAB[i][2]));
    }
    cv_rect(124, 69, 20, 1, RGB(150, 146, 156));
    /* the tape recorder: the deck, its meter */
    cv_round(172, 41, 62, 48, 4, RGB(70, 66, 64));
    cv_rect(175, 41, 56, 1, RGB(120, 114, 108));
    cv_round(184, 73, 38, 13, 2, RGB(222, 200, 148));
    for (i = 0; i < 7; i++)
        px_blend(189 + i * 5, 75, i > 4 ? RGB(190, 50, 40) : dark, 14u);
    cv_rect(178, 77, 3, 3, RGB(150, 60, 50));
    cv_rect(226, 77, 3, 3, RGB(140, 136, 130));
    /* the drum machine and the synth on the desk */
    cv_round(7, 94, 112, 31, 3, dark);
    cv_round(7, 93, 112, 31, 3, RGB(176, 170, 156));
    cv_rect(10, 93, 106, 1, RGB(214, 208, 192));
    cv_rect(12, 112, 102, 9, RGB(50, 48, 52));
    for (i = 0; i < 4; i++)
        knob_dot(17 + i * 9, 102, RGB(54, 52, 58), RGB(230, 226, 214));
    cv_round(KEYS_X - 4, 94, 113, 31, 3, dark);
    cv_round(KEYS_X - 4, 93, 113, 31, 3, RGB(58, 52, 74));
    cv_rect(KEYS_X - 1, 93, 107, 1, RGB(108, 98, 128));
    for (i = 0; i < 6; i++)
        knob_dot(KEYS_X + 4 + i * 8, 99, RGB(190, 184, 176), dark);
    cv_rect(KEYS_X + 64, 98, 36, 1, RGB(132, 122, 152));
    cv_rect(KEYS_X + 64, 101, 36, 1, RGB(132, 122, 152));
    /* the leads between them */
    rod(66.0f, 84.0f, 70.0f, 92.0f, 0.5f, dark, 999.0f);
    rod(119.5f, 104.0f, 124.0f, 104.0f, 0.5f, dark, 999.0f);
    rod(168.0f, 78.0f, 169.5f, 94.0f, 0.5f, dark, 999.0f);
    /* the lamp at the right, its light over everything */
    for (i = 0; i < 9; i++)
        cv_rect(228 - i / 2, 28 + i, 12 + i, 1, mix(rgbf((float)L->lamp[0] * 7.0f, (float)L->lamp[1] * 3.4f,
                                                         (float)L->lamp[2] * 7.0f), K_BG, 6 - i / 2));
    for (y = 24; y < FORM_Y - 2; y++)
        for (x = 0; x < 240; x++) {
            float dx = (float)x - 234.0f, dy = ((float)y - 38.0f) * 1.3f, d2 = dx * dx + dy * dy, a;
            a = L->lit * (0.62f / (1.0f + d2 * (1.0f / 3600.0f)) - 0.06f) * (y < 37 ? (float)(y - 23) / 14.0f : 1.0f);
            if (a > 0.0f)
                px_add(x, y, a, (float)L->lamp[0], (float)L->lamp[1], (float)L->lamp[2]);
        }
    memcpy(bg_px, cv_px, sizeof bg_px);
}

/* the scope: the last of the sound, from where it rises through the middle */
static void draw_scope(const look_t *L)
{
    int i, s, w = en_scope_w, x, y0 = 0;
    uint16_t tr = rgbf((float)L->trace[0] * 8.0f, (float)L->trace[1] * 4.0f, (float)L->trace[2] * 8.0f);
    s = w - 200;                                 /* (the ring holds 256: 200 back leaves room to look and to draw) */
    for (i = 0; i < 90; i++)
        if (en_scope[(s + i) & 255] < 0 && en_scope[(s + i + 1) & 255] >= 0)
            break;
    s += i;
    for (x = -(SCOPE_R - 2); x <= SCOPE_R - 2; x++) {
        int h = (int)fm_sqrtf((float)(SCOPE_R * SCOPE_R - x * x)) - 2;
        int v = en_scope[(s + (x + SCOPE_R - 2) * 3) & 255], y, a, b;
        y = -(v * (SCOPE_R - 3)) / 96;
        y = y > h ? h : y < -h ? -h : y;
        if (x == -(SCOPE_R - 2))
            y0 = y;
        a = y < y0 ? y : y0;
        b = y < y0 ? y0 : y;
        for (; a <= b; a++) {
            px_blend(SCOPE_X + x, SCOPE_Y + a, tr, 14u);
            px_add(SCOPE_X + x - 1, SCOPE_Y + a, 0.16f, (float)L->trace[0], (float)L->trace[1], (float)L->trace[2]);
            px_add(SCOPE_X + x + 1, SCOPE_Y + a, 0.16f, (float)L->trace[0], (float)L->trace[1], (float)L->trace[2]);
        }
        px_add(SCOPE_X + x, SCOPE_Y + y - 1, 0.25f, (float)L->trace[0], (float)L->trace[1], (float)L->trace[2]);
        px_add(SCOPE_X + x, SCOPE_Y + y + 1, 0.25f, (float)L->trace[0], (float)L->trace[1], (float)L->trace[2]);
        y0 = y;
    }
}

/* the string machine: a slider a note, the jewel lit while it plays */
static void draw_strings(void)
{
    int i;
    for (i = 0; i < 4; i++) {
        int32_t y = 79 - (int32_t)((ui.pad_y[i] - 50.0f) * 0.52f);
        y = y < 66 ? 66 : y > 80 ? 80 : y;
        cv_round(81 + i * 10, y, 6, 4, 1, mix(RGB(206, 200, 186), K_ACC, q16(ui.pad_a * 0.8f)));
    }
    disc(151.5f, 69.5f, 2.6f, mix(RGB(74, 22, 20), RGB(255, 104, 70), q16(ui.pad_a)));
    if (ui.pad_a > 0.05f)
        glow(151.5f, 69.5f, 9.0f, 0.5f * ui.pad_a, 31.0f, 16.0f, 7.0f);
}

/* the recorder: two reels, the meter */
static void draw_tape(void)
{
    static const int16_t RX[2] = {189, 217};
    int r, k;
    for (r = 0; r < 2; r++) {
        float cx = (float)RX[r] + 0.5f, cy = 57.5f, pack = r ? 9.0f - 2.5f * ui.tape : 6.5f + 2.5f * ui.tape;
        disc(cx, cy, 12.0f, RGB(160, 156, 150));
        disc(cx, cy, 11.0f, RGB(96, 92, 90));
        disc(cx, cy, pack, RGB(66, 38, 28));
        for (k = 0; k < 3; k++) {
            float a = ui.reel + (float)k * 2.0944f + (float)r;
            rod(cx, cy, cx + 10.5f * fm_cosf(a), cy + 10.5f * fm_sinf(a), 0.8f, RGB(172, 168, 162), 999.0f);
        }
        disc(cx, cy, 2.6f, RGB(206, 200, 190));
    }
    {
        float a = -0.85f + 1.7f * ui.needle;
        rod(203.5f, 86.0f, 203.5f + 11.0f * fm_sinf(a), 86.0f - 10.0f * fm_cosf(a), 0.35f, RGB(30, 26, 30), 85.0f);
    }
}

/* the drum machine: a light a step (what its bar has there), the one playing bright; four pads */
static void draw_steps(void)
{
    static const uint8_t COL[4][3] = {{222, 84, 64}, {236, 146, 62}, {240, 206, 96}, {226, 222, 210}};
    static const uint8_t PADS_HIT[4] = {HIT_KICK, HIT_SNARE, HIT_HAT, HIT_PERC};
    int i, n = en_nstep == 12 ? 12 : 16, now = en_playing && en_phase == PH_BODY ? en_step : -1, g = n == 12 ? 3 : 4;
    int32_t pitch = n == 12 ? 8 : 6, x0 = STEPS_X + 1 + (100 - n * pitch) / 2;
    for (i = 0; i < n; i++) {
        int on = (en_pat[0] | en_pat[1]) >> i & 1, soft = (en_pat[2] | en_pat[3]) >> i & 1;
        const uint8_t *C = COL[i / g & 3];
        uint16_t full = RGB(C[0], C[1], C[2]), c = mix(RGB(34, 32, 36), full, i == now ? 16 : on ? 9 : soft ? 4 : 2);
        int32_t x = x0 + i * pitch;
        cv_round(x, 114, pitch - 1, 5, 1, c);
        if (i == now)
            glow((float)x + 2.5f, 116.0f, 7.0f, on ? 0.7f : 0.35f, (float)C[0] / 8.0f, (float)C[1] / 4.0f, (float)C[2] / 8.0f);
    }
    for (i = 0; i < 4; i++) {
        float h = ui.hv[PADS_HIT[i]];
        uint16_t full = RGB(COL[i][0], COL[i][1], COL[i][2]);
        cv_round(55 + i * 15, 97, 12, 11, 2, RGB(70, 66, 68));
        cv_round(56 + i * 15, 98, 10, 9, 2, mix(RGB(104, 98, 98), full, q16(h)));
        if (h > 0.3f)
            glow(61.0f + (float)i * 15.0f, 102.0f, 10.0f, 0.35f * h, (float)COL[i][0] / 8.0f, (float)COL[i][1] / 4.0f,
                 (float)COL[i][2] / 8.0f);
    }
}

/* the synth: two octaves of keys, the melody's and the second line's lit; its lights blink with the arpeggio */
static int on_keys(int note) { return note < 60 ? note % 12 : note >= 84 ? 12 + note % 12 : note - 60; }
static void draw_synth(void)
{
    static const uint8_t WHITE[7] = {0, 2, 4, 5, 7, 9, 11}, BLACK[5] = {1, 3, 6, 8, 10}, BX[5] = {5, 12, 26, 33, 40};
    int m = on_keys(en_mel_note), c = on_keys(en_ctr_note), i;
    uint16_t mc = K_ACC, cc = K_SECOND;
    for (i = 0; i < 15; i++) {
        int k = WHITE[i % 7] + 12 * (i / 7);
        float a = k == m ? ui.mel_a : 0.0f, b = k == c ? ui.ctr_a : 0.0f;
        uint16_t col = RGB(208, 202, 190);
        col = a >= b ? mix(col, mc, q16(a)) : mix(col, cc, q16(b));
        cv_rect(KEYS_X + i * 7, KEYS_Y, 6, 16, col);
        cv_rect(KEYS_X + i * 7, KEYS_Y + 15, 6, 1, mix(col, K_BG, 6));
    }
    for (i = 0; i < 10; i++) {
        int k = BLACK[i % 5] + 12 * (i / 5);
        float a = k == m ? ui.mel_a : 0.0f, b = k == c ? ui.ctr_a : 0.0f;
        uint16_t col = RGB(28, 26, 34);
        col = a >= b ? mix(col, mc, q16(a)) : mix(col, cc, q16(b));
        cv_rect(KEYS_X + BX[i % 5] + 49 * (i / 5), KEYS_Y, 4, 9, col);
    }
    disc((float)KEYS_X + 54.5f, 99.5f, 1.8f, mix(RGB(70, 26, 30), RGB(255, 96, 80), q16(ui.hv[HIT_ARP])));
    disc((float)KEYS_X + 59.5f, 99.5f, 1.8f, mix(RGB(26, 50, 30), RGB(130, 255, 130), q16(ui.hv[HIT_BASS])));
}

/* the piece's title, its key and mode; where it is, and the time, on the right */
static void draw_top(void)
{
    char t[40], *e;
    int32_t w;
    cv_text(6, 0, &FONT_S, en_title(en_tune), en_playing ? K_TEXT : K_DIM);
    e = cat_s(t, EN_NOTE_NAME[en_key % 12]);
    e = cat_s(e, " ");
    cat_s(e, en_mode_name(en_mode));
    cv_text(6, 15, &FONT_XS, t, K_DIM);
    if (en_phase == PH_GAP)
        cat_s(t, "next");
    else
        cat_time(t, en_track_ms);
    w = text_w(&FONT_XS, t);
    cv_text(234 - w, 15, &FONT_XS, t, en_phase == PH_GAP ? K_ACC : K_DIM);
    if (en_phase != PH_GAP && en_playing) {
        caps(t, en_section_name(en_section), sizeof t);
        cv_text(234 - w - 8 - text_w(&FONT_XS, t), 15, &FONT_XS, t, K_ACC);
    }
}

/* the sections along the bottom: a block each in its colour, the one playing filling as its bars go by */
static uint16_t sec_col(int s)
{
    static const uint8_t C[S_N][3] = {{120, 118, 140}, {250, 178, 92}, {104, 178, 232}, {196, 120, 200}, {112, 166, 128},
                                      {120, 118, 140}, {120, 118, 140}, {60, 60, 80}};
    const uint8_t *c = C[s >= 0 && s < S_N ? s : 0];
    return RGB(c[0], c[1], c[2]);
}
static void draw_form(void)
{
    int n = en_nsec, i, now = en_phase == PH_GAP ? n : en_phase == PH_END || en_section == S_END ? n : en_sec;
    int32_t w0;
    cv_rect(0, FORM_Y - 2, 240, MAIN_H - FORM_Y + 2, K_BG);
    if (n < 1 || n > EN_MAXSEC)
        return;
    w0 = 232 / n;
    for (i = 0; i < n; i++) {
        int32_t x = 4 + (232 - w0 * n) / 2 + i * w0;
        uint16_t c = sec_col(en_form[i]), off = mix(K_BG, c, 5);
        cv_round(x + 1, FORM_Y + 2, w0 - 2, 9, 2, i < now ? mix(K_BG, c, 10) : off);
        if (i == now) {
            float p = ((float)en_bar + (float)(en_step + 1) / (float)en_nstep) / (float)(en_nbar ? en_nbar : 1);
            int32_t f = (int32_t)(fm_clampf(p, 0.0f, 1.0f) * (float)(w0 - 2) + 0.5f);
            cv_rect(x + 1, FORM_Y, w0 - 2, 1, c);
            cv_rect(x + 1, FORM_Y + 12, w0 - 2, 1, c);
            if (f > 0)
                cv_round(x + 1, FORM_Y + 2, f, 9, 2, en_playing ? c : mix(K_BG, c, 10));
        }
    }
}

static void draw_scene(void)
{
    int look = en_style_look(proj.style) & 3, i;
    if (ui.bg_look != look) {
        bg_build(look);
        ui.bg_look = (int8_t)look;
    }
    cv_begin(240, MAIN_H, K_BG);
    memcpy(cv_px, bg_px, sizeof bg_px);
    for (i = 0; i < 3; i++) {                    /* a star or two brighter for a moment */
        float a = fm_sinf(ui.t * (0.7f + 0.31f * (float)i) + 2.1f * (float)i);
        if (a > 0.3f)
            px_add(STARS[i * 4][0], STARS[i * 4][1], a * 0.7f, 20.0f, 40.0f, 20.0f);
    }
    draw_scope(&LOOK[look]);
    draw_strings();
    draw_tape();
    draw_steps();
    draw_synth();
    draw_top();
    draw_form();
}

/* what moves, eased toward what plays */
static void scene_tick(float dt)
{
    float e = fm_minf(dt * 5.0f, 1.0f), lv;
    int i;
    ui.t += dt;
    if (ui.t > 3600.0f)
        ui.t -= 3600.0f;
    for (i = 0; i < NHITS; i++) {
        uint8_t h = en_hits[i];
        if (h != ui.hits[i]) {
            ui.hits[i] = h;
            ui.hv[i] = 1.0f;
        } else {
            ui.hv[i] = fm_maxf(0.0f, ui.hv[i] - dt * 6.0f);
        }
    }
    ui.mel_a = en_mel_on ? fm_minf(1.0f, fm_maxf(ui.hv[HIT_MEL], 0.75f)) : fm_maxf(0.0f, ui.mel_a - dt * 5.0f);
    ui.ctr_a = en_ctr_on ? fm_minf(1.0f, fm_maxf(ui.hv[HIT_CTR], 0.75f)) : fm_maxf(0.0f, ui.ctr_a - dt * 5.0f);
    for (i = 0; i < 4; i++)
        ui.pad_y[i] += (fm_clampf((float)en_pad_note[i], 50.0f, 78.0f) - ui.pad_y[i]) * e;
    ui.pad_a += ((en_npad ? 1.0f : 0.0f) - ui.pad_a) * fm_minf(dt * 2.2f, 1.0f);
    ui.spin += ((en_playing && en_phase != PH_GAP ? 1.0f : 0.0f) - ui.spin) * fm_minf(dt * 2.5f, 1.0f);
    ui.reel += dt * 2.3f * ui.spin;
    if (ui.reel > FM_TWO_PI)
        ui.reel -= FM_TWO_PI;
    ui.tape = en_track_len_ms ? fm_clampf((float)en_track_ms / (float)en_track_len_ms, 0.0f, 1.0f) : 0.0f;
    lv = fm_clampf(fm_maxf(en_vu_l, en_vu_r), 0.0f, 1.0f);
    ui.needle += (lv - ui.needle) * fm_minf(dt * (lv > ui.needle ? 12.0f : 5.0f), 1.0f);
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
    case B_HOME: L("THE PLAY PAGE"); L("TEMPO, BEAT, TONE, DRIFT"); L("FROM THE MIX: BACK"); break;
    case B_ENV: L("THE SOUND"); L("ECHO, ROOM, SWING,"); L(" WARMTH"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, LENGTH, KEYS,"); L(" LIGHTS"); break;
    case B_FX: L("THE MIX"); L("MELODY, PADS, BASS, DRUMS"); L("SAME FOR EVERY PRESET"); L("HOME: BACK"); break;
    case B_EDIT: L("THE NEXT PIECE:"); L("THIS ONE FADES OUT"); break;
    case B_REC: L("REPEAT: THIS PIECE"); L(" GOES ROUND AGAIN"); L("PRESS AGAIN: IT ENDS"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PRESET"); L("KEEP HOLDING: THIS PRESET"); L(" BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE PRESET"); L("ALGORITHM: BEAT"); break;
    default: break;
    }
#undef L
    return n;
}

static void draw_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    cv_round(16, 14, 208, 116, 6, K_PANEL);
    cv_round(16, 14, 208, 26, 6, K_ACC);
    cv_rect(16, 34, 208, 6, K_ACC);
    text_c(120, 18, &FONT_B, BTN_LABEL[ui.help - 1], K_BG);
    for (k = 0; k < n; k++)
        text_c(120, 50 + k * 20, &FONT_S, l[k] + (l[k][0] == ' '), K_TEXT);
}

static void draw_main(void)
{
    uint32_t now = plat_ms(), h;
    float dt = (float)(now - ui.draw_t) * 0.001f;
    if (ui.frame % 3u)                           /* 20 frames a second */
        return;
    ui.draw_t = now;
    if (dt > 0.2f)
        dt = 0.2f;
    scene_tick(dt);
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
    draw_scene();                                /* (always moving) */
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
        uint16_t bg = hot ? K_PANEL : K_BG, fill = hot ? K_ACC : mix(K_ACC, K_ROSE, 6);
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
    if (proj.leds && en_playing && en_phase != PH_GAP)
        for (i = 0; i < NKEYS; i++)
            if (pcs >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k | ui.keys);
}

/* AUTOSAVE (the flash wears, and a write can glitch the sound): the settings once the knobs have rested 10 s, at
 * most every 5 minutes, at a quiet moment: a piece's last chord or the break after it, or resting; after half an hour
 * of waiting, wherever it is. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WAIT 1800000u
static void autosave(void)
{
    uint32_t now = plat_ms(), since = now - ui.saved_t;
    int quiet = !en_playing || en_phase != PH_BODY || since >= AUTOSAVE_WAIT;
    if (!ui.dirty || !quiet || ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_REST || since < AUTOSAVE_SETTINGS)
        return;
    if (project_save() == 0)
        ui.dirty = 0;
    ui.saved_t = now;                            /* (a failed save waits its turn too) */
}

/* ------------------------------------------------------ screen reader --- */
/* The screen as text for a screen reader (announce.c; fm1-reader): a page once it settles, with its knobs; a
 * knob as it turns; a help card as it comes up; each new piece (its title, key, tempo); playing and paused; what a
 * button did (say). WHERE is the whole screen in two: the page and the header, then the piece and where it is. */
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
        sp_cat(", repeat on");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}
static void sp_track_text(void)                  /* "Piece 12, Glow Stars. E Lydian, 82 BPM" */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Piece ");
    sp_int(en_track_no);
    sp_cat(", ");
    sp_cat(en_title(en_tune));
    sp_cat(". ");
    sp_cat(EN_NOTE_NAME[en_key % 12]);
    sp_cat(" ");
    sp_cat(en_mode_name(en_mode));
    sp_cat(", ");
    sp_int(en_bpm);
    sp_cat(" BPM");
}
static void sp_record(void)                      /* WHERE's second part: the piece, its section, how far in */
{
    char t[12];
    sp_track_text();
    if (en_phase == PH_GAP) {
        sp_cat(". Between pieces");
        return;
    }
    sp_cat(". ");
    sp_cat(en_section_name(en_section));
    sp_cat(". ");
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
    if (en_track_no != sp.track && en_phase != PH_GAP) {   /* a new piece: queued */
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
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"}, {"NEXT PIECE", 0},
                                         {"PAUSED", 0}, {"PLAYING", 0}, {"REPEAT", "ON"}, {"REPEAT", "OFF"},
                                         {"SAVED", 0}, {"KEYS OCTAVE", "-2"}, {"KEYS OCTAVE", "-1"},
                                         {"KEYS OCTAVE", "0"}, {"KEYS OCTAVE", "+1"}, {"KEYS OCTAVE", "+2"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}, {"KEYS OCTAVE", "LOWEST"},
                                          {"KEYS OCTAVE", "HIGHEST"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    uint32_t keep_no = en_track_no;
    uint8_t keep_key = en_key, keep_rep = en_repeat_on, keep_tune = en_tune, keep_mode = en_mode;
    uint8_t keep_phase = en_phase, keep_sec = en_section;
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
    for (x = 0; x < 10; x++) {                   /* WHERE: playing, paused, unsaved, repeat, the sections */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_repeat_on = (uint8_t)(x == 5);
        en_key = (uint8_t)(x * 5 % 12);
        en_mode = (uint8_t)(x % MODE_N);
        en_tune = (uint8_t)(x * 3 % en_ntunes());
        en_phase = (uint8_t)(x == 9 ? PH_GAP : PH_BODY);
        en_section = (uint8_t)(x % S_N);
        proj.style = (uint8_t)(x * 3 % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    for (x = 0; x < en_ntunes() * 2; x++) {      /* the pieces: their titles, keys, modes and tempos */
        en_track_no = (uint32_t)x + 1u;
        en_tune = (uint8_t)(x % en_ntunes());
        en_key = (uint8_t)(x % 12);
        en_mode = (uint8_t)(x / 5 % MODE_N);
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    en_track_no = keep_no;
    en_key = keep_key;
    en_mode = keep_mode;
    en_tune = keep_tune;
    en_phase = keep_phase;
    en_section = keep_sec;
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
    for (x = 0; x <= 100; x += 5) {
        char o[12];
        en_param_text(P_BEAT, x, o);
        msg_text("BEAT", o, t);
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
    ui.bg_look = -1;
    ui.saved_t = plat_ms();
    ui.act_t = plat_ms();
    ui.draw_t = plat_ms();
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
        h = en_track_rand(0x57524331u, proj.starts + 1u);
    h = en_track_rand(h ^ plat_master() << 12 ^ (uint32_t)plat_battery_raw(), ui.frame);
    if (ui.frame < ARRIVE_FRAMES)
        return;
    ui.arrived = 1;
    proj.starts++;                               /* (kept with the next save) */
#ifdef PLAT_HOST
    if (seed_host)
        h = seed_host;
#endif
    en_track(0, h);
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

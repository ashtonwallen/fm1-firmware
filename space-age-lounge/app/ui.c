/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SPACE-AGE LOUNGE: ashtonwallen, 2027 */
/* SPACE-AGE LOUNGE's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the next piece
 *   REC            REPEAT: this piece goes round     OCT- / OCT+   the keys' octave
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Sparkle (harp runs, small high notes)
 *   HOME ENV GLO   the pages: Play, Sound, Setup     FX     the Mix page (SELECT steps through them all)
 *   KNOB 1-4       the page's four values
 *   keys           play along on the sound Keys picks
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  its recipe */
#include "fastmath.h"

enum { V_PLAY, V_SOUND, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Play", "Sound", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_SPARKLE, P_STEREO, P_ROOM},
    {P_MALLETS, P_VIBRATO, P_MUTE, P_CHOIR},
    {P_LENGTH, P_KEYS, P_WARMTH, K_LEDS},
    {P_LEAD, P_STRINGS, P_RHYTHM, P_PERC},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Sparkle", "Stereo", "Room"},
    {"Mallets", "Vibrato", "Mute", "Choir"},
    {"Length", "Keys", "Warmth", "Lights"},
    {"Lead", "Strings", "Rhythm", "Percussion"},
};

/* the screen's colours: six record sleeves, each in a few flat inks (a preset names its own: en_style_look) */
typedef struct {
    uint16_t bg, panel, line, dim, text, acc, rose, low;
    uint16_t zone;                       /* the paper's second field */
    uint16_t ink[4];
} pal_t;
#define NPAL 6
static const pal_t PAL[NPAL] = {
    {RGB(244, 233, 208), RGB(230, 214, 178), RGB(198, 180, 142), RGB(112, 100, 82), RGB(40, 40, 46), RGB(190, 64, 38),
     RGB(216, 130, 44), RGB(190, 36, 24), RGB(220, 227, 206),
     {RGB(38, 134, 132), RGB(224, 160, 38), RGB(218, 84, 48), RGB(54, 56, 64)}},         /* cream, teal, mustard, coral */
    {RGB(206, 232, 223), RGB(180, 216, 205), RGB(140, 186, 175), RGB(66, 104, 98), RGB(22, 46, 48), RGB(178, 60, 30),
     RGB(214, 100, 62), RGB(190, 36, 24), RGB(178, 219, 209),
     {RGB(26, 120, 128), RGB(238, 172, 40), RGB(228, 100, 70), RGB(24, 58, 62)}},     /* turquoise */
    {RGB(234, 227, 184), RGB(216, 207, 152), RGB(184, 175, 116), RGB(104, 98, 54), RGB(42, 42, 28), RGB(150, 68, 18),
     RGB(214, 128, 40), RGB(186, 36, 20), RGB(213, 213, 156),
     {RGB(116, 132, 42), RGB(228, 138, 46), RGB(40, 134, 132), RGB(58, 56, 40)}},        /* olive */
    {RGB(42, 41, 48), RGB(65, 63, 73), RGB(94, 92, 104), RGB(172, 166, 150), RGB(246, 236, 214), RGB(240, 178, 60),
     RGB(230, 118, 78), RGB(255, 106, 80), RGB(54, 53, 64),
     {RGB(78, 188, 178), RGB(240, 178, 60), RGB(232, 100, 74), RGB(246, 236, 214)}},     /* charcoal */
    {RGB(246, 213, 200), RGB(234, 190, 176), RGB(206, 154, 142), RGB(124, 80, 72), RGB(44, 33, 38), RGB(168, 48, 42),
     RGB(212, 96, 78), RGB(178, 26, 22), RGB(240, 194, 179),
     {RGB(40, 148, 150), RGB(44, 33, 38), RGB(212, 70, 56), RGB(222, 158, 40)}},        /* pink */
    {RGB(236, 190, 70), RGB(218, 168, 44), RGB(184, 136, 30), RGB(100, 70, 16), RGB(40, 32, 24), RGB(138, 40, 20),
     RGB(190, 78, 30), RGB(160, 20, 12), RGB(226, 174, 46),
     {RGB(26, 120, 120), RGB(204, 66, 36), RGB(255, 243, 214), RGB(46, 43, 44)}},        /* mustard */
};
static const pal_t *slv = &PAL[0];
#define K_BG (slv->bg)
#define K_PANEL (slv->panel)
#define K_LINE (slv->line)
#define K_DIM (slv->dim)
#define K_TEXT (slv->text)
#define K_ACC (slv->acc)
#define K_ROSE (slv->rose)
#define K_LOW (slv->low)                       /* the battery at one bar or none */
#define NTRAIL 12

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
    /* the sleeve, eased toward what plays */
    uint32_t draw_t;
    float hv[NHITS], side_v[2], side_y[2], side_to[2], side_r[2], side_rt[2], str_a, str_y, cho_s, ther_a, ther_p, cym;
    uint8_t hits[NHITS], side_h[2], side_i[2], harp_n, trail_i;
    struct {
        float x, y, a;
    } trail[NTRAIL];                   /* the harp's stars */
    int8_t bg_look;                    /* the sleeve that is drawn (-1: none yet) */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: Sparkle, from any page */
        char t[12];
        turn(EN_ALGO, P_SPARKLE, e);
        en_param_text(P_SPARKLE, proj.par[P_SPARKLE], t);
        if (ui.view == V_PLAY) {
            ui.touched = 1;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("SPARKLE", t);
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
/* three bands: the header (28 px), the sleeve (144), the knobs (68) */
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

/* ---- the sleeve: the front of a 1950s hi-fi test record, in flat printed colours. Two starbursts stand for the two
 * ears: each opens when the tune or an answer sounds on its side, higher for higher notes, in its instrument's colour.
 * Between them a strung figure is the strings (it turns as their chords move) and the kidney shape behind it is the
 * choir. Below, a boomerang rocks with the bass; diamonds and a zigzag are the congas and guiro, circles, a triangle
 * and dots the bongos, blocks and maracas. The theremin is a ball on a long orbit, the harp a trail of stars. Along
 * the bottom are the piece's sections, the one playing filling up. The paper is drawn once (bg_px), what moves every
 * frame */
static uint16_t bg_px[240 * MAIN_H] PLAT_POOL;  /* (as the canvas keeps them: byte-swapped) */
#define FORM_Y 130                               /* the piece's sections */
#define BURST_Y 65
static const int16_t BURST_X[2] = {46, 194};

/* an anti-aliased hair line (Wu's): two pixels a step, sharing it by how near they are; a: 0..16 */
static void hair(float x0, float y0, float x1, float y1, uint16_t c, uint32_t a)
{
    float dx = x1 - x0, dy = y1 - y0, g, p;
    int32_t i, n, steep = fm_fabsf(dy) > fm_fabsf(dx), s, d;
    if (steep) {
        float t = x0;
        x0 = y0, y0 = t, t = x1, x1 = y1, y1 = t;
        t = dx, dx = dy, dy = t;
    }
    s = dx < 0.0f ? -1 : 1;
    n = (int32_t)(fm_fabsf(dx) + 0.5f);
    g = n ? dy / fm_fabsf(dx) : 0.0f;
    p = y0;
    d = (int32_t)fm_floorf(x0);
    for (i = 0; i <= n; i++, p += g, d += s) {
        float fl = fm_floorf(p), f = p - fl;
        int32_t q = (int32_t)fl;
        uint32_t lo = (uint32_t)((1.0f - f) * (float)a + 0.5f), hi = (uint32_t)(f * (float)a + 0.5f);
        if (steep) {
            px_blend(q, d, c, lo);
            px_blend(q + 1, d, c, hi);
        } else {
            px_blend(d, q, c, lo);
            px_blend(d, q + 1, c, hi);
        }
    }
}

/* a flat shape, column by column: an ellipse bent by `bend` px (a boomerang, a kidney); lop makes one end larger */
static void bent(float cx, float cy, float hw, float hh, float bend, float lop, uint16_t c)
{
    int32_t x, x0 = (int32_t)fm_floorf(cx - hw), x1 = (int32_t)(cx + hw) + 1, y;
    if (hw < 2.0f || hh < 0.8f)
        return;
    for (x = x0; x <= x1; x++) {
        float u = ((float)x + 0.5f - cx) / hw, w = 1.0f - u * u, h, yc, a, b;
        int32_t ya, yb;
        if (w <= 0.0f)
            continue;
        h = hh * fm_sqrtf(w) * (1.0f + lop * u);
        yc = cy + bend * (u * u - 0.35f);
        a = yc - h;
        b = yc + h;
        ya = (int32_t)fm_floorf(a);
        yb = (int32_t)fm_floorf(b);
        if (ya == yb) {
            px_blend(x, ya, c, (uint32_t)((b - a) * 16.0f));
            continue;
        }
        px_blend(x, ya, c, (uint32_t)((1.0f - (a - (float)ya)) * 16.0f));
        for (y = ya + 1; y < yb; y++)
            px_blend(x, y, c, 16u);
        px_blend(x, yb, c, (uint32_t)((b - (float)yb) * 16.0f));
    }
}

/* a four-pointed star: sharp, thin in the waist */
static void star4(float cx, float cy, float r, uint16_t c, uint32_t a)
{
    int32_t R = (int32_t)r + 1, x, y, ix = (int32_t)fm_floorf(cx), iy = (int32_t)fm_floorf(cy);
    for (y = -R; y <= R; y++)
        for (x = -R; x <= R; x++) {
            float ax = (float)(x < 0 ? -x : x), ay = (float)(y < 0 ? -y : y);
            float d = r - (ax + ay) - 1.5f * ax * ay / (r * 0.35f + 1.0f);
            if (d > -0.5f)
                px_blend(ix + x, iy + y, c, (uint32_t)(fm_minf(d + 0.5f, 1.0f) * (float)a));
        }
}
static void diamond(float cx, float cy, float w, float h, uint16_t c)
{
    int32_t x, y, ix = (int32_t)cx, iy = (int32_t)cy, W = (int32_t)w + 1, H = (int32_t)h + 1;
    for (y = -H; y <= H; y++)
        for (x = -W; x <= W; x++) {
            float d = (1.0f - (float)(x < 0 ? -x : x) / w - (float)(y < 0 ? -y : y) / h) * fm_minf(w, h) * 0.75f;
            if (d > -0.5f)
                px_blend(ix + x, iy + y, c, (uint32_t)(fm_minf(d + 0.5f, 1.0f) * 16.0f));
        }
}
/* an ellipse's outline, tipped over: n short lines */
static void orbit(float cx, float cy, float rx, float ry, float tip, uint16_t c, uint32_t a)
{
    float ct = fm_cosf(tip), st = fm_sinf(tip), px = 0.0f, py = 0.0f;
    int i, n = rx > 40.0f ? 40 : 18;
    for (i = 0; i <= n; i++) {
        float t = (float)i * FM_TWO_PI / (float)n, x = rx * fm_cosf(t), y = ry * fm_sinf(t);
        float qx = cx + x * ct - y * st, qy = cy + x * st + y * ct;
        if (i)
            hair(px, py, qx, qy, c, a);
        px = qx;
        py = qy;
    }
}

/* the paper: two fields of colour meeting in a long curve, small atoms and stars printed on them */
static void bg_build(int look)
{
    int32_t x, y;
    uint32_t i;
    uint16_t pr = mix(K_BG, K_LINE, 11);
    static const int16_t AT[6][6] = {            /* each sleeve's two atoms, and where its curve leans */
        {16, 86, 223, 43, 20, 1}, {16, 43, 223, 86, 26, 0}, {78, 86, 223, 43, 16, 1},
        {16, 86, 162, 42, 22, 0}, {16, 43, 162, 86, 30, 1}, {78, 42, 223, 86, 18, 0}};
    static const uint8_t ST[10][2] = {{16, 38}, {78, 36}, {164, 34}, {226, 40}, {12, 90}, {82, 90}, {160, 92}, {230, 88},
                                      {70, 58}, {170, 60}};
    const int16_t *at = AT[look];
    cv_begin(240, MAIN_H, K_BG);
    for (y = 0; y < FORM_Y - 3; y++) {           /* the darker field: left or right of the curve */
        float v = (float)y / (float)(FORM_Y - 3), b = 120.0f + (float)at[4] * fm_sinf(v * FM_TWO_PI * 0.75f + (at[5] ? 0.0f : FM_PI));
        int32_t e = (int32_t)fm_floorf(b);
        if (at[5]) {
            cv_rect(0, y, e, 1, slv->zone);
            px_blend(e, y, slv->zone, (uint32_t)((b - (float)e) * 16.0f));
        } else {
            cv_rect(e + 1, y, 240 - e - 1, 1, slv->zone);
            px_blend(e, y, slv->zone, (uint32_t)((1.0f - b + (float)e) * 16.0f));
        }
    }
    for (i = 0; i < 2; i++) {                    /* atoms: three orbits and a nucleus */
        float cx = (float)at[i * 2], cy = (float)at[i * 2 + 1];
        for (x = 0; x < 3; x++)
            orbit(cx, cy, 11.0f, 3.6f, 0.35f + 1.0472f * (float)x, pr, 12u);
        disc(cx, cy, 1.6f, pr);
    }
    for (i = 0; i < 10; i++)                     /* (none where an atom is) */
        if ((uint32_t)(ST[i][0] - at[0] + 16) > 32u && (uint32_t)(ST[i][0] - at[2] + 16) > 32u)
            star4((float)ST[i][0], (float)ST[i][1], i % 3u ? 2.0f : 4.0f, pr, 14u);
    cv_rect(0, FORM_Y - 3, 240, 1, K_LINE);
    memcpy(bg_px, cv_px, sizeof bg_px);
}

static uint16_t inst_col(int i)                  /* an instrument's ink */
{
    static const uint8_t C[I_N] = {1, 2, 0, 2, 3, 0, 3, 3, 1};
    return slv->ink[C[i >= 0 && i < I_N ? i : 0]];
}

/* a starburst: twelve spokes, long and short, a ball on each */
static void draw_burst(int s)
{
    float v = ui.side_v[s], cy = ui.side_y[s], cx = (float)BURST_X[s], rot = ui.side_r[s];
    uint16_t on = inst_col(ui.side_i[s]), c = mix(mix(K_BG, K_LINE, 14), on, q16(0.15f + 1.2f * v));
    int i;
    for (i = 0; i < 12; i++) {
        float a = rot + (float)i * (FM_TWO_PI / 12.0f), co = fm_cosf(a), si = fm_sinf(a);
        float len = (i & 1 ? 9.0f : 13.0f) + (i & 1 ? 7.0f : 12.0f) * v;
        hair(cx + co * 3.0f, cy + si * 3.0f, cx + co * len, cy + si * len, c, 16u);
        disc(cx + co * len, cy + si * len, (i & 1 ? 1.1f : 1.6f) + 1.1f * v, c);
    }
    disc(cx, cy, 3.4f + 2.0f * v, c);
}

/* the strung figure: fourteen lines between two rails, turned further round as the chord climbs */
static void draw_strung(void)
{
    float a = ui.str_a, tw = 5.0f + ui.str_y, x0 = 97.0f, w = 46.0f;
    uint16_t c = mix(K_LINE, slv->ink[0], q16(a * 1.3f));
    int i;
    for (i = 0; i < 14; i++) {
        float u = (float)i / 13.0f, t = u + tw * (1.0f / 13.0f), xb;
        t = t > 1.0f ? 2.0f - t : t;             /* (round the back of it) */
        xb = x0 + w * fm_clampf(t, 0.0f, 1.0f);
        hair(x0 + w * u, 40.0f, xb, 90.0f, c, (uint32_t)(6.0f + 10.0f * fm_minf(a * 1.3f, 1.0f)));
    }
    c = mix(K_LINE, K_TEXT, q16(0.2f + a));
    cv_round(95, 38, 51, 3, 1, c);
    cv_round(95, 90, 51, 3, 1, c);
}

static void draw_low(void)                       /* the boomerang, the small shapes */
{
    uint16_t idle = mix(K_BG, K_LINE, 13);
    float b = ui.hv[HIT_BASS], g = ui.hv[HIT_GUIRO], w = ui.hv[HIT_WOOD], k;
    int i;
#define ON(c, h) mix(idle, slv->ink[c], q16(ui.hv[h] * 1.4f))
    bent(120.0f, 112.0f - 3.0f * b, 24.0f + 3.0f * b, 4.6f + 1.2f * b, -9.0f - 5.0f * b, 0.25f, mix(idle, slv->ink[3], q16(0.25f + b)));
    k = ui.hv[HIT_COMP];
    star4(87.0f, 105.0f, 4.0f + 3.0f * k, ON(1, HIT_COMP), 16u);
    star4(153.0f, 105.0f, 4.0f + 3.0f * k, ON(1, HIT_COMP), 16u);
    diamond(15.0f, 110.0f, 6.0f + 2.0f * ui.hv[HIT_CONGA_L], 9.0f + 3.0f * ui.hv[HIT_CONGA_L], ON(2, HIT_CONGA_L));
    diamond(32.0f, 110.0f, 5.0f + 2.0f * ui.hv[HIT_CONGA_H], 8.0f + 3.0f * ui.hv[HIT_CONGA_H], ON(0, HIT_CONGA_H));
    for (i = 0; i < 6; i++)                      /* the guiro's notches */
        hair(44.0f + 5.0f * (float)i, i & 1 ? 106.0f - 2.0f * g : 113.0f + 2.0f * g, 49.0f + 5.0f * (float)i,
             i & 1 ? 113.0f + 2.0f * g : 106.0f - 2.0f * g, ON(3, HIT_GUIRO), 16u);
    for (i = 0; i < 3; i++)                      /* maracas: three dots */
        disc(166.0f + 6.0f * (float)i, 117.0f - 2.0f * (float)(i & 1), 1.5f + 1.3f * ui.hv[HIT_SHAKER], ON(1, HIT_SHAKER));
    for (i = 0; i < 9; i++)                      /* blocks and claves: a triangle */
        cv_rect(172 - i / 2 - (i && w > 0.5f), 102 + i, 1 + (i / 2) * 2 + 2 * (i && w > 0.5f), 1, ON(2, HIT_WOOD));
    disc(206.0f, 111.0f, 5.6f + 2.0f * ui.hv[HIT_BONGO_L], ON(0, HIT_BONGO_L));
    disc(224.0f, 110.0f, 4.4f + 2.0f * ui.hv[HIT_BONGO_H], ON(2, HIT_BONGO_H));
    k = ui.hv[HIT_BRUSH];                        /* the brush: a small fan */
    for (i = 0; i < 5; i++)
        hair(188.5f, 119.0f, 181.5f + 3.5f * (float)i, 105.0f - 3.0f * k, ON(3, HIT_BRUSH), 14u);
#undef ON
}

static void draw_trail(void)                     /* the harp's stars; the cymbals' */
{
    int i;
    float v = fm_maxf(ui.hv[HIT_BELL], ui.cym);
    for (i = 0; i < NTRAIL; i++)
        if (ui.trail[i].a > 0.02f)
            star4(ui.trail[i].x, ui.trail[i].y, 2.5f + 4.5f * ui.trail[i].a, slv->ink[(uint32_t)i % 3u],
                  (uint32_t)(16.0f * fm_minf(1.0f, ui.trail[i].a * 1.6f)));
    if (v > 0.03f)
        star4(208.0f, 36.0f, 3.0f + 7.0f * v, slv->ink[1], (uint32_t)(16.0f * fm_minf(1.0f, v * 1.5f)));
}

static void draw_orbit(void)                     /* the theremin: a ball on a long orbit, further round for higher */
{
    float a = ui.ther_a, t = FM_PI * (1.0f + fm_clampf((ui.ther_p - 50.0f) * (1.0f / 40.0f), 0.0f, 1.0f));
    float x = 104.0f * fm_cosf(t), y = 24.0f * fm_sinf(t), ct = fm_cosf(-0.10f), st = fm_sinf(-0.10f);
    if (a < 0.02f)
        return;
    orbit(120.0f, 68.0f, 104.0f, 24.0f, -0.10f, mix(K_LINE, K_TEXT, 8), (uint32_t)(14.0f * fm_minf(1.0f, a * 2.0f)));
    disc(120.0f + x * ct - y * st, 68.0f + x * st + y * ct, 3.0f + 5.5f * a, slv->ink[2]);
}

/* the piece's title; its rhythm and key; on the right where it is, and the time */
static void key_text(char *e)                    /* "Bolero in A", "Beguine in C minor" */
{
    e = cat_s(e, en_rhythm_name(en_rhythm));
    e = cat_s(e, " in ");
    e = cat_s(e, EN_NOTE_NAME[en_key % 12]);
    if (en_minor)
        cat_s(e, " minor");
}
static void draw_top(void)
{
    char t[40];
    int32_t w;
    cv_text(6, 0, &FONT_S, en_title(en_tune), en_playing ? K_TEXT : K_DIM);
    key_text(t);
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
    switch (s) {
    case S_A: return slv->ink[0];
    case S_B: return slv->ink[1];
    case S_SOLO: return slv->ink[2];
    case S_KEY: return K_ACC;
    default: return K_DIM;
    }
}
static void draw_form(void)
{
    int n = en_nsec, i, now = en_phase == PH_GAP ? n : en_phase == PH_END || en_section == S_END ? n : en_sec;
    int32_t w0;
    if (n < 1 || n > EN_MAXSEC)
        return;
    w0 = 232 / n;
    for (i = 0; i < n; i++) {
        int32_t x = 4 + (232 - w0 * n) / 2 + i * w0, j, f = 0;
        uint16_t c = sec_col(en_form[i]), off = mix(K_BG, c, 5), past = mix(K_BG, c, 10);
        if (i == now)
            f = (int32_t)(fm_clampf(((float)en_bar + 0.5f) / (float)(en_nbar ? en_nbar : 1), 0.0f, 1.0f) * (float)(w0 - 2) + 0.5f);
        for (j = 0; j < 9; j++) {                /* (leaning, as the period liked its stripes) */
            int32_t sx = x + 2 - j / 3;
            cv_rect(sx, FORM_Y + 2 + j, w0 - 2, 1, i < now ? past : off);
            if (f)
                cv_rect(sx, FORM_Y + 2 + j, f, 1, en_playing ? c : past);
        }
        if (i == now) {
            cv_rect(x + 2, FORM_Y, w0 - 2, 1, c);
            cv_rect(x - 1, FORM_Y + 12, w0 - 2, 1, c);
        }
    }
}

static void look_now(void)                       /* the preset's sleeve: everything is redrawn when it changes */
{
    int look = en_style_look(proj.style) % NPAL;
    if (ui.bg_look == look)
        return;
    ui.bg_look = (int8_t)look;
    slv = &PAL[look];
    bg_build(look);
    ui.sig[0] = ui.sig[1] = ui.sig[2] = 0;
}

static void draw_scene(void)
{
    cv_begin(240, MAIN_H, K_BG);
    memcpy(cv_px, bg_px, sizeof bg_px);
    bent(120.0f, 62.0f, 52.0f * ui.cho_s, 25.0f * ui.cho_s, 12.0f, 0.22f, mix(K_BG, slv->ink[2], 6));
    draw_strung();
    draw_orbit();
    draw_burst(0);
    draw_burst(1);
    draw_low();
    draw_trail();
    draw_top();
    draw_form();
}

/* what moves, eased toward what plays */
static void scene_tick(float dt)
{
    float e = fm_minf(dt * 5.0f, 1.0f), m;
    int i, n;
    for (i = 0; i < NHITS; i++) {
        uint8_t h = en_hits[i];
        if (h != ui.hits[i]) {
            ui.hits[i] = h;
            ui.hv[i] = 1.0f;
        } else {
            ui.hv[i] = fm_maxf(0.0f, ui.hv[i] - dt * 5.0f);
        }
    }
    ui.cym = ui.hv[HIT_CYMBAL] >= 1.0f ? 1.0f : fm_maxf(0.0f, ui.cym - dt * 0.9f);
    for (i = 0; i < 2; i++) {
        uint8_t h = en_side_hit[i];
        if (h != ui.side_h[i]) {
            ui.side_h[i] = h;
            ui.side_i[i] = en_side_inst[i];
            ui.side_v[i] = 1.0f;
            ui.side_to[i] = (float)BURST_Y - fm_clampf(((float)en_side_note[i] - 72.0f) * 0.55f, -10.0f, 10.0f);
            ui.side_rt[i] += i ? -0.13f : 0.13f;
        } else {
            ui.side_v[i] = fm_maxf(0.0f, ui.side_v[i] - dt * (0.5f + 2.0f * ui.side_v[i]));
        }
        ui.side_y[i] += (ui.side_to[i] - ui.side_y[i]) * fm_minf(dt * 12.0f, 1.0f);
        ui.side_r[i] += (ui.side_rt[i] - ui.side_r[i]) * fm_minf(dt * 9.0f, 1.0f);
        if (ui.side_rt[i] > FM_TWO_PI || ui.side_rt[i] < -FM_TWO_PI) {
            float q = ui.side_rt[i] > 0.0f ? FM_TWO_PI : -FM_TWO_PI;
            ui.side_rt[i] -= q;
            ui.side_r[i] -= q;
        }
    }
    ui.str_a += (fm_clampf(en_str_lvl, 0.0f, 1.0f) - ui.str_a) * e;
    for (m = 0.0f, n = 0, i = 0; i < en_nstr && i < 5; i++)
        if (en_str_note[i]) {
            m += (float)en_str_note[i];
            n++;
        }
    if (n)
        ui.str_y += (fm_clampf((m / (float)n - 56.0f) * 0.5f, 0.0f, 9.0f) - ui.str_y) * fm_minf(dt * 3.0f, 1.0f);
    m = en_cho_lvl > 0.02f ? 0.55f + 0.45f * fm_minf(1.0f, en_cho_lvl) : 0.0f;
    ui.cho_s += (m - ui.cho_s) * fm_minf(dt * 2.4f, 1.0f);
    ui.ther_a += (fm_clampf(en_ther_lvl, 0.0f, 1.0f) - ui.ther_a) * e;
    ui.ther_p += (en_ther_pitch - ui.ther_p) * fm_minf(dt * 14.0f, 1.0f);
    for (i = 0; i < NTRAIL; i++)
        ui.trail[i].a = fm_maxf(0.0f, ui.trail[i].a - dt * 1.7f);
    if (en_harp_n != ui.harp_n) {
        float x = fm_clampf(en_harp_x, -1.0f, 1.0f);
        ui.harp_n = en_harp_n;
        i = ui.trail_i = (uint8_t)((ui.trail_i + 1) % NTRAIL);
        ui.trail[i].x = 120.0f + 104.0f * x;
        ui.trail[i].y = 34.0f + 16.0f * x * x;
        ui.trail[i].a = 1.0f;
    }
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
    case B_HOME: L("THE PLAY PAGE"); L("TEMPO, SPARKLE, STEREO,"); L(" ROOM"); L("FROM THE MIX: BACK"); break;
    case B_ENV: L("THE SOUND"); L("MALLETS, VIBRATO, MUTE,"); L(" CHOIR"); break;
    case B_GLO: L("THE SETUP"); L("LENGTH, KEYS, WARMTH,"); L(" LIGHTS"); break;
    case B_FX: L("THE MIX"); L("LEAD, STRINGS, RHYTHM,"); L(" PERCUSSION"); L("SAME FOR EVERY PRESET"); break;
    case B_EDIT: L("THE NEXT PIECE:"); L("THIS ONE FADES OUT"); break;
    case B_REC: L("REPEAT: THIS PIECE"); L(" GOES ROUND AGAIN"); L("PRESS AGAIN: IT ENDS"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PRESET"); L("KEEP HOLDING: THIS PRESET"); L(" BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE PRESET"); L("ALGORITHM: SPARKLE"); break;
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
            cv_rect(x, 28, 1, 36, K_LINE);
        if (hot)
            cv_round(x + 1, 11, 58, 57, 6, K_PANEL);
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
static void sp_track_text(void)                  /* "Piece 12, Tie Tack Serenade. Bolero in A, 88 BPM" */
{
    char t[40];
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Piece ");
    sp_int(en_track_no);
    sp_cat(", ");
    sp_cat(en_title(en_tune));
    sp_cat(". ");
    key_text(t);
    sp_cat(t);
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
    uint8_t keep_key = en_key, keep_rep = en_repeat_on, keep_tune = en_tune, keep_mode = en_minor, keep_rhy = en_rhythm;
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
        en_minor = (uint8_t)(x % 4 == 3);
        en_rhythm = (uint8_t)(x % en_nrhythms());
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
    for (x = 0; x < en_ntunes() * 2; x++) {      /* the pieces: their titles, keys, rhythms and tempos */
        en_track_no = (uint32_t)x + 1u;
        en_tune = (uint8_t)(x % en_ntunes());
        en_key = (uint8_t)(x % 12);
        en_minor = (uint8_t)(x % 5 == 4);
        en_rhythm = (uint8_t)(x % en_nrhythms());
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    en_track_no = keep_no;
    en_key = keep_key;
    en_minor = keep_mode;
    en_rhythm = keep_rhy;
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
        en_param_text(P_SPARKLE, x, o);
        msg_text("SPARKLE", o, t);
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
    ui.ther_p = 72.0f;
    ui.side_y[0] = ui.side_y[1] = ui.side_to[0] = ui.side_to[1] = (float)BURST_Y;
    slv = &PAL[en_style_look(proj.style) % NPAL];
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
        h = en_track_rand(0x53414C31u, proj.starts + 1u);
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
    look_now();
    draw_header();
    draw_main();
    draw_knobs();
    leds();
    speak();
    ann_tick(plat_ms());
    ui.frame++;
}

void ui_input_only(void) { input(); }

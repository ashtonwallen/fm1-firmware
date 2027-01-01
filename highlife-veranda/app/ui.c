/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * HIGHLIFE VERANDA: ashtonwallen, 2026 */
/* HIGHLIFE VERANDA's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / paused                  EDIT   the next piece
 *   REC            REPEAT: the piece plays on        OCT- / OCT+   the keys' octave
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Tone
 *   HOME ENV GLO FX   the pages: Tune, Players, Room, Mix (SELECT steps through them)
 *   KNOB 1-4       the page's four values
 *   keys           play along on the lead guitar
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  its own settings */
#include "fastmath.h"

enum { V_TUNE, V_PLAYERS, V_ROOM, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Tune", "Players", "Room", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_FULL, P_TONE, P_SWAY},
    {P_LEAD, P_ANS, P_SLIDE, P_DYN},
    {P_ROOM, P_ECHO, P_LENGTH, K_LEDS},
    {P_GTR, P_BASS, P_PERC, P_BAND},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Fullness", "Tone", "Sway"},
    {"Lead", "Answers", "Slides", "Dynamics"},
    {"Room", "Echo", "Length", "Lights"},
    {"Guitars", "Bass", "Drums", "Band"},
};

/* the screen's colours: a dark brown, cream, cloth gold, leaf green */
#define K_BG RGB(18, 13, 12)
#define K_PANEL RGB(54, 40, 32)
#define K_LINE RGB(86, 68, 54)
#define K_DIM RGB(190, 172, 148)
#define K_TEXT RGB(255, 246, 226)
#define K_ACC RGB(255, 196, 56)
#define K_SOFT RGB(118, 200, 110)
#define K_LOW RGB(222, 78, 56)                 /* the battery at one bar or none */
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
    uint8_t arrived;                   /* the first sound has been asked for */
    uint32_t act_t, saved_t;           /* the last touch, the last save */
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
    en_skip();                                   /* on to a new piece in the new preset */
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

/* MIDI in (USB and the TRS jack): notes play along on the lead guitar */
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
        if (ui.view == V_TUNE) {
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
        ui.reset_done = 1;                       /* held: the preset back to its own settings (not saved) */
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
/* three bands: the header (28 px), the cloth (144), the knobs (68) */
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

/* the header: the preset in a tag; on the right the battery, the tempo, REPEAT, unsaved */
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
        cat_s(cat_u(t, en_bpm), "");
        x -= text_w(&FONT_XS, "BPM");
        cv_text(x, 8, &FONT_XS, "BPM", K_DIM);
        x -= text_w(&FONT_S, t) + 3;
        cv_text(x, 6, &FONT_S, t, en_playing ? K_TEXT : K_DIM);
        if (!en_playing) {                       /* paused: two bars */
            x -= 14;
            cv_rect(x, 9, 3, 10, K_DIM);
            cv_rect(x + 5, 9, 3, 10, K_DIM);
        }
        if (en_repeat_on) {
            x -= text_w(&FONT_XS, "REPEAT") + 14;
            cv_round(x, 7, text_w(&FONT_XS, "REPEAT") + 8, 15, 5, K_ACC);
            cv_text(x + 4, 7, &FONT_XS, "REPEAT", K_BG);
        }
        {                                        /* the preset in its tag: the bold face, or the plain one if tight */
            const felucca_font_t *f = text_w(&FONT_B, en_style_name(proj.style)) + 16 < x - 4 ? &FONT_B : &FONT_S;
            w = text_w(f, en_style_name(proj.style)) + (f == &FONT_B ? 12 : 8);
            if (4 + w < x - 3) {
                cv_round(4, 4, w, 20, 6, K_ACC);
                cv_text(f == &FONT_B ? 10 : 8, 6, f, en_style_name(proj.style), K_BG);
            }
        }
    }
    cv_blit(0, 0);
}

/* ---- the cloth: woven strips side by side, one to each player, coming off the loom at the bottom and moving up. Every
 * note is a block in its player's strip: how high it is, how far across; how long, how tall. So what fills whose gap
 * can be seen. A bar is a field of the cloth: the ground changes from strip to strip and from bar to bar, as strip
 * cloth is sewn, with a gold line where each bar began. The shuttle crosses once a beat. Above: the piece, its key and
 * section, the time, the chord now */
#define CLOTH_Y 36                       /* the cloth under the titles */
#define FELL_Y 136                       /* where it is woven: now; the bare threads below */
#define BAR_PX 64                        /* a bar's height */
enum { T_PICK, T_LEAD, T_BASS, T_DRUM, T_BAND, T_NTHREAD };
typedef struct {
    uint16_t warp[2], weft[2], line, th[T_NTHREAD];   /* the two grounds' stripes, the bar line, the players' threads */
} cloth_t;
static const cloth_t CLOTH[8] = {
    {{RGB(10, 70, 44), RGB(6, 48, 32)}, {RGB(122, 24, 26), RGB(92, 14, 20)}, RGB(246, 184, 40),
     {RGB(250, 208, 70), RGB(255, 246, 220), RGB(244, 120, 44), RGB(150, 226, 120), RGB(120, 200, 236)}},
    {{RGB(26, 40, 92), RGB(16, 26, 66)}, {RGB(44, 78, 132), RGB(32, 60, 110)}, RGB(238, 226, 198),
     {RGB(244, 236, 214), RGB(255, 200, 84), RGB(226, 110, 66), RGB(140, 200, 236), RGB(240, 160, 180)}},
    {{RGB(96, 18, 34), RGB(70, 10, 26)}, {RGB(24, 30, 74), RGB(16, 20, 54)}, RGB(248, 196, 72),
     {RGB(252, 214, 110), RGB(255, 246, 228), RGB(240, 104, 72), RGB(132, 206, 190), RGB(255, 150, 60)}},
    {{RGB(12, 84, 104), RGB(8, 62, 82)}, {RGB(20, 46, 88), RGB(12, 34, 70)}, RGB(252, 220, 96),
     {RGB(252, 226, 110), RGB(255, 250, 236), RGB(255, 132, 92), RGB(140, 232, 210), RGB(244, 170, 210)}},
    {{RGB(118, 72, 22), RGB(92, 54, 16)}, {RGB(28, 62, 42), RGB(18, 46, 32)}, RGB(246, 228, 186),
     {RGB(250, 232, 180), RGB(255, 196, 64), RGB(226, 84, 48), RGB(170, 214, 120), RGB(246, 150, 110)}},
    {{RGB(58, 24, 82), RGB(42, 14, 62)}, {RGB(22, 20, 34), RGB(14, 12, 24)}, RGB(240, 180, 48),
     {RGB(248, 200, 80), RGB(255, 236, 222), RGB(236, 96, 120), RGB(126, 214, 130), RGB(190, 150, 255)}},
    {{RGB(150, 62, 16), RGB(120, 46, 12)}, {RGB(110, 20, 62), RGB(84, 12, 48)}, RGB(255, 222, 90),
     {RGB(255, 226, 100), RGB(255, 250, 232), RGB(70, 196, 190), RGB(250, 160, 190), RGB(140, 214, 250)}},
    {{RGB(38, 38, 44), RGB(26, 26, 32)}, {RGB(116, 20, 24), RGB(88, 12, 18)}, RGB(240, 192, 70),
     {RGB(248, 210, 100), RGB(255, 252, 244), RGB(232, 84, 60), RGB(176, 190, 204), RGB(252, 176, 76)}},
};
/* the strips, left to right, by the kind of group: whose, and how wide (each with a seam of 2 after it) */
typedef struct {
    uint8_t lane[7], w[7];
} loom_t;
#define L_NONE 255
static const loom_t LOOM[3] = {
    {{L_BELL, L_PICK, L_BASS, L_LEAD, L_DRUM, L_NONE, L_NONE}, {24, 66, 40, 66, 34, 0, 0}},
    {{L_BELL, L_PICK, L_BASS, L_LEAD, L_MUTE, L_DRUM, L_NONE}, {20, 52, 34, 60, 22, 40, 0}},
    {{L_BELL, L_PICK, L_BASS, L_LEAD, L_HORN, L_MUTE, L_DRUM}, {18, 42, 30, 44, 40, 16, 36}},
};
static const loom_t *loom_now(void)
{
    int k = en_style_kind(proj.style);
    return &LOOM[k == KD_PALM ? 0 : k == KD_BAND || k == KD_MODAL ? 2 : 1];
}

static uint16_t row_px[5][240];                  /* ready-made rows: the two fields, each with two picks; a bar line */
static uint8_t row_key = 255;
static uint32_t cloth_now, cloth_from;           /* the cloth's clock: stands still while paused */
static void rows_make(const cloth_t *c, const loom_t *l, int key)
{
    int i, r, x = 2, k;
    if (row_key == key)
        return;
    row_key = (uint8_t)key;
    for (r = 0; r < 5; r++)
        for (i = 0; i < 240; i++)
            row_px[r][i] = swap16(K_BG);
    for (k = 0; k < 7 && l->w[k]; k++) {
        for (i = 0; i < l->w[k]; i++, x++)
            for (r = 0; r < 2; r++) {            /* r: the bar's parity; a strip is striped one bar and plain the next */
                int plain = (k + r) & 1;
                uint16_t a = plain ? c->weft[0] : c->warp[i / 2 & 1], b = plain ? c->weft[1] : c->warp[i / 2 & 1];
                if (!plain && (i == 2 || i == l->w[k] - 3))
                    a = b = mix(c->warp[0], c->line, 7);
                row_px[r * 2][x] = swap16(a);
                row_px[r * 2 + 1][x] = swap16(mix(b, K_BG, 2));
                row_px[4][x] = swap16(i & 1 ? c->line : mix(c->line, c->warp[1], 6));
            }
        x += 2;
    }
}
static void row_put(int32_t y, int r)
{
    y += cv_oy;
    if (y >= cv_y0 && y < cv_y1)
        memcpy(&cv_px[(uint32_t)y * cv_w], row_px[r], 240u * sizeof(uint16_t));
}
/* a woven block: every other pick a shade down, a small figure along the long ones, lighter while the note is fresh */
static void block(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c, int fresh)
{
    int32_t j;
    uint16_t a = mix(c, RGB(255, 255, 250), fresh), b = mix(a, K_BG, 4), d = mix(c, K_BG, 11);
    for (j = 0; j < h; j++) {
        cv_rect(x, y + j, w, 1, (y + j) & 1 ? b : a);
        if (w > 7 && h > 7 && j > 1 && j < h - 2) {   /* (steps in and out: a row of diamonds) */
            int32_t k = (h - 1 - j) % 6, r = k < 3 ? k : 5 - k;
            if (r)
                cv_rect(x + w / 2 - r, y + j, 2 * r, 1, d);
        }
    }
}

static int32_t px_of(uint32_t t)                 /* a time's row on the cloth's own count */
{
    uint32_t bar = en_bar_ms ? en_bar_ms : 2000u;
    return (int32_t)((t - cloth_from) * (uint32_t)BAR_PX / bar);
}
static void draw_cloth(void)
{
    const cloth_t *c = &CLOTH[en_cloth & 7];
    const loom_t *l = loom_now();
    uint32_t i, w, now;
    int32_t y, n0, base = 0, edge = 32000;
    int par_ = 0, k, x0[L_N], wd[L_N];
    if (en_playing)
        cloth_now = en_now_ms;
    now = cloth_now;
    if (now - cloth_from > 20000000u || px_of(now) < 0)   /* (its own zero, so the count stays small) */
        cloth_from = now - (now - cloth_from) % 20000000u;
    rows_make(c, l, (en_cloth & 7) | (int)(l - LOOM) << 4);
    for (k = 0; k < L_N; k++)
        x0[k] = wd[k] = 0;
    for (k = 0; k < 7 && l->w[k]; k++) {
        x0[l->lane[k]] = 2 + base, wd[l->lane[k]] = l->w[k];
        base += l->w[k] + 2;
    }
    x0[L_SHAKER] = x0[L_DRUM], wd[L_SHAKER] = wd[L_DRUM];
    x0[L_ORGAN] = x0[L_HORN], wd[L_ORGAN] = wd[L_HORN];
    x0[L_KEYS] = x0[L_LEAD], wd[L_KEYS] = wd[L_LEAD];
    n0 = px_of(now);
    /* the fields, from the newest bar up: each bar's first row from the chord log */
    {
        int32_t at[5];
        int nb = 0, j;
        w = en_ch_w;
        for (i = w; i != (w > EN_NCH ? w - EN_NCH : 0u) && nb < 5; i--) {
            en_chl_t h = *(const en_chl_t *)&EN_CHL[(i - 1u) % EN_NCH];
            if (h.bar && (int32_t)(now - h.on) >= 0 && now - h.on < 12000u)
                at[nb++] = FELL_Y - (n0 - px_of(h.on));
        }
        par_ = (int)(en_bar_no & 1u);
        edge = FELL_Y;
        for (j = 0; j < nb && edge > CLOTH_Y; j++) {
            for (y = edge - 1; y >= at[j] && y >= CLOTH_Y; y--)
                row_put(y, par_ * 2 + (int)((uint32_t)(y - FELL_Y + n0) & 1u));
            for (y = at[j]; y < at[j] + 2 && y < FELL_Y; y++)
                if (y >= CLOTH_Y)
                    row_put(y, 4);
            edge = at[j];
            par_ ^= 1;
        }
        for (y = edge - 1; y >= CLOTH_Y; y--)
            row_put(y, par_ * 2 + (int)((uint32_t)(y - FELL_Y + n0) & 1u));
    }
    /* the bare threads, and the shuttle: across once a beat */
    for (k = 0; k < 7 && l->w[k]; k++) {
        int32_t x;
        uint16_t th = mix(c->warp[0], c->line, 5);
        for (x = x0[l->lane[k]]; x < x0[l->lane[k]] + wd[l->lane[k]]; x += 3)
            cv_rect(x, FELL_Y, 1, MAIN_H - FELL_Y, th);
    }
    /* the notes */
    w = en_log_w;
    for (i = w > EN_NLOG ? w - EN_NLOG : 0u; i != w; i++) {
        en_logn_t n = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        int32_t y0, y1, h, xx, ww;
        uint32_t age = now - n.on, len;
        uint16_t col;
        int fresh;
        if (!n.on || (int32_t)age < 0 || age > 12000u || n.lane >= L_N || !wd[n.lane])
            continue;
        y0 = FELL_Y - (n0 - px_of(n.on));
        if (y0 + BAR_PX < CLOTH_Y)
            continue;
        len = n.len < age ? n.len : age;
        h = (int32_t)(len * (uint32_t)BAR_PX / (en_bar_ms ? en_bar_ms : 2000u));
        fresh = age < 260u ? 10 - (int)(age * 10u / 260u) : 0;
        xx = x0[n.lane], ww = wd[n.lane];
        switch (n.lane) {
        case L_BELL:                             /* the bell: its high side to the right, its low side across */
            col = c->line, h = 3;
            if (n.x == 3)
                xx += 2, ww -= 4;
            else
                xx += ww / 2 - 2, ww = ww / 2;
            break;
        case L_PICK: {                           /* a column to each string, the thumb's two deeper in colour */
            int32_t s = ww / 6;
            col = n.x < 2 ? mix(c->th[T_PICK], c->th[T_BASS], 8) : c->th[T_PICK];
            xx += (ww - s * 6) / 2 + (n.x > 5 ? 5 : n.x) * s, ww = s - 1, h = 4;
            break;
        }
        case L_BASS: {
            int32_t p = n.note < 31 ? 0 : n.note > 50 ? 19 : n.note - 31;
            col = c->th[T_BASS];
            xx += p * (ww - 12) / 19, ww = 12;
            break;
        }
        case L_LEAD: case L_KEYS: {
            int32_t p = n.note < 55 ? 0 : n.note > 90 ? 35 : n.note - 55;
            col = n.lane == L_KEYS ? RGB(255, 255, 255) : n.x & 1 ? mix(c->th[T_LEAD], c->warp[0], 5) : c->th[T_LEAD];
            xx += p * (ww - 9) / 35, ww = 9;
            break;
        }
        case L_HORN: {
            int32_t p = n.note < 50 ? 0 : n.note > 84 ? 34 : n.note - 50;
            col = n.x ? mix(c->th[T_BAND], c->warp[1], 4) : c->th[T_BAND];
            xx += p * (ww - 9) / 34, ww = 9;
            break;
        }
        case L_ORGAN:                            /* the organ: a tint behind the horns */
            if (n.x != 1)
                continue;
            col = mix(c->th[T_BAND], c->warp[1], 11), fresh = fresh / 3, h = h < 3 ? 3 : h;
            break;
        case L_MUTE: col = mix(c->th[T_PICK], c->th[T_LEAD], 8), xx += 3, ww -= 6, h = 3; break;
        case L_SHAKER: col = mix(c->th[T_DRUM], c->warp[1], 7), xx += ww - 9, ww = 7, h = 1; break;
        default:                                 /* the drums: low at the left, high and the slap to the right; the kick */
            col = c->th[T_DRUM], h = 3;
            if (n.x == 9)
                xx += 2, ww -= 12, col = mix(col, c->warp[0], 8);
            else {
                static const uint8_t AT[14] = {0, 0, 0, 0, 0, 1, 2, 1, 2, 0, 0, 0, 0, 2};
                int32_t s = (ww - 12) / 3;
                xx += 2 + AT[n.x % 14u] * s, ww = s - 1;
            }
            break;
        }
        if (h < 2 && n.lane != L_SHAKER)
            h = 2;
        y1 = y0 + h > FELL_Y ? FELL_Y : y0 + h;
        if (y0 < CLOTH_Y)
            y0 = CLOTH_Y;
        if (y1 > y0)
            block(xx, y0, ww, y1 - y0, col, fresh);
    }
    {
        uint32_t since = now - en_bar_on, beat = (en_bar_ms ? en_bar_ms : 2000u) / 4u;
        uint32_t nb = beat ? since / beat : 0u;
        float u = beat ? (float)(since - nb * beat) / (float)beat : 0.0f, xs;
        u = u * u * (3.0f - 2.0f * u);
        if (since > en_bar_ms + 300u)
            nb = 0, u = 0.0f;                    /* (no one is weaving) */
        xs = 2.0f + 206.0f * (nb & 1u ? 1.0f - u : u);
        cv_rect(0, FELL_Y, 240, 1, mix(c->line, K_BG, 8));
        cv_round((int32_t)xs, FELL_Y + 2, 30, 5, 2, c->line);
        cv_rect((int32_t)xs + 8, FELL_Y + 4, 14, 1, c->weft[1]);
    }
}

static const char *section_name(void)
{
    switch (en_section) {
    case 'I': return "intro";
    case 'A': return "tune";
    case 'B': return "chorus";
    case 'G': return "guitar";
    case 'K': return "break";
    case 'H':
        return en_style_kind(proj.style) == KD_BAND ? "horns" : en_style_horns(proj.style) ? "saxophone" : "two guitars";
    default: return "ending";
    }
}
static void draw_top(void)
{
    char t[40], *e;
    int32_t w;
    cv_text(6, 0, &FONT_S, en_tune_title(en_tune), en_playing ? K_TEXT : K_DIM);
    if (en_phase == PH_GAP)
        cat_s(t, "next piece");
    else
        cat_s(cat_s(cat_s(t, EN_NOTE_NAME[en_key % 12]), ", "), section_name());
    cv_text(6, 18, &FONT_XS, t, K_DIM);
    e = t;
    if (en_phase != PH_GAP) {
        cat_time(e, en_track_ms);
        w = text_w(&FONT_XS, t);
        cv_text(234 - w, 18, &FONT_XS, t, K_DIM);
        if (en_ch_w) {
            en_chl_t c = *(const en_chl_t *)&EN_CHL[(en_ch_w - 1u) % EN_NCH];
            en_chord_name(c.root, c.type, t);
            w = text_w(&FONT_B, t);
            cv_text(234 - w, 0, &FONT_B, t, en_playing ? K_ACC : K_DIM);
        }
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
    case B_HOME: L("THE TUNE"); L("TEMPO, FULLNESS,"); L(" TONE, SWAY"); break;
    case B_ENV: L("THE PLAYERS"); L("LEAD, ANSWERS,"); L(" SLIDES, DYNAMICS"); break;
    case B_GLO: L("THE ROOM"); L("ROOM, ECHO,"); L(" LENGTH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("GUITARS, BASS,"); L(" DRUMS, BAND:"); L(" OFF TO +6 DB"); break;
    case B_EDIT: L("PLAYS THE NEXT PIECE"); break;
    case B_REC: L("REPEATS THIS PIECE"); L("PRESS AGAIN TO GO ON"); break;
    case B_OCTDN: L("KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PRESET"); L("KEEP HOLDING: RESETS"); L(" THIS PRESET"); break;
    case B_SEL: L("SELECT: THE PAGE"); L("PRESETS: THE PRESET"); L("ALGORITHM: TONE"); break;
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
        text_c(120, 56 + k * 20, &FONT_S, l[k] + (l[k][0] == ' '), K_TEXT);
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
    h = hash(hash(hash(2166136261u, en_playing ? en_now_ms / 50u : 0u), en_log_w ^ en_ch_w << 16 ^ (uint32_t)en_section << 24),
             en_track_seed ^ (uint32_t)en_phase << 2 ^ (uint32_t)en_playing << 4);
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, K_BG);
    draw_cloth();
    draw_top();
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
 * most every 5 minutes, at a quiet moment: a piece's close or the quiet after it, or paused. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
static void autosave(void)
{
    uint32_t now = plat_ms(), since = now - ui.saved_t;
    int quiet = !en_playing || en_phase == PH_GAP || en_phase == PH_END;
    if (!quiet || ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_REST)
        return;
    if (!ui.dirty || since < AUTOSAVE_SETTINGS)
        return;
    if (project_save() == 0)
        ui.dirty = 0;
    ui.saved_t = now;                            /* (a failed save waits its turn too) */
}

/* ------------------------------------------------------ screen reader --- */
/* The screen as text for a screen reader (announce.c; fm1-reader): a page once it settles, with its knobs; a
 * knob as it turns; a help card as it comes up; each new piece (its title, kind, key, tempo); playing and
 * paused; what a button did (say). WHERE is the whole screen in two: the page and the header, then the piece. */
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
static void sp_track_text(void)                  /* "Piece 12, Mind the Hen. Palm-wine in A, 104 BPM" */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Piece ");
    sp_int(en_track_no);
    sp_cat(", ");
    sp_cat(en_tune_title(en_tune));
    sp_cat(". ");
    sp_cat(en_kind_name(en_style_kind(proj.style)));
    sp_cat(" in ");
    sp_cat(EN_NOTE_NAME[en_key % 12]);
    sp_cat(", ");
    sp_int(en_bpm);
    sp_cat(" BPM");
}
static void sp_record(void)                      /* WHERE's second part: the piece, how far in */
{
    char t[12];
    sp_track_text();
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
    uint8_t keep_key = en_key, keep_rep = en_repeat_on, keep_tune = en_tune;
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
    for (x = 0; x < 8; x++) {                    /* WHERE: playing, paused, unsaved, repeat */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_repeat_on = (uint8_t)(x == 5);
        en_key = (uint8_t)(x * 5 % 12);
        en_tune = (uint8_t)(x * 3 % en_ntunes());
        proj.style = (uint8_t)(x * 3 % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    for (x = 0; x < 14 * 24; x++) {              /* pieces: every title, every kind, the keys */
        en_track_no = (uint32_t)x + 1u;
        en_key = (uint8_t)(x % 12);
        en_tune = (uint8_t)(x % en_ntunes());
        proj.style = (uint8_t)(x / 24 % NSTYLES);
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    proj = keep;
    en_track_no = keep_no;
    en_key = keep_key;
    en_tune = keep_tune;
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

/* A power-on starts somewhere new: its seed from how many starts there have been, where the MASTER pot stands and the
 * battery's reading in the first frames (their last digits are noise), and the time. Then it plays */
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
        h = en_track_rand(0x484C5631u, proj.starts + 1u);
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

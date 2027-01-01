/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * ROCKSTEADY RADIO: ashtonwallen, 2026 */
/* ROCKSTEADY RADIO's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / paused                  EDIT   the next song
 *   REC            REPEAT: the song plays on        OCT- / OCT+   the keys' octave
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Tone
 *   HOME ENV GLO FX   the pages: Song, Band, Studio, Mix (SELECT steps through them)
 *   KNOB 1-4       the page's four values
 *   keys           play along on the organ
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  its own settings */
#include "fastmath.h"

enum { V_SONG, V_BAND, V_STUDIO, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Song", "Band", "Studio", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_SWING, P_TONE, P_LENGTH},
    {P_LEAD, P_ANS, P_BUB, P_VOX},
    {P_SPRING, P_ROOM, P_DBL, K_LEDS},
    {P_MLEAD, P_MCHOP, P_MBASS, P_MDRUM},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Swing", "Tone", "Length"},
    {"Lead", "Answers", "Bubble", "Voices"},
    {"Spring", "Room", "Doubling", "Lights"},
    {"Lead", "Chops", "Bass", "Drums"},
};

/* the screen's colours: a dark brown, cream, orange, a grey blue */
#define K_BG RGB(20, 14, 15)
#define K_PANEL RGB(58, 40, 38)
#define K_LINE RGB(92, 68, 60)
#define K_DIM RGB(196, 174, 150)
#define K_TEXT RGB(255, 244, 222)
#define K_ACC RGB(250, 166, 66)
#define K_SOFT RGB(116, 176, 182)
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
    en_skip();                                   /* on to a new song in the new preset */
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
        say("NEXT SONG", 0);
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

/* MIDI in (USB and the TRS jack): notes play along on the organ */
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
        if (ui.view == V_SONG) {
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
/* three bands: the header (28 px), the speakers (144), the knobs (68) */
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

/* ---- the speakers: a sound system's stack painted in flat colours, each part with its own box. The two big cones are
 * the bass and move with it. Over them, a horn for the stick and the kick, another for the hats. The middle pair: guitar
 * and piano, on the chops. The four small ones: the organ's bubble, a pair to each hand. Across the top a
 * board with whoever has the tune painted on it, and a row of bulbs that lights where each of their notes lies, low to
 * high. Above it all: the song, its key and section, the time, the chord now */
#define STK_Y 37
typedef struct {
    uint16_t wall, cab, shade, trim, cone, lit, board, ink;
} paint_t;
static const paint_t PAINT[8] = {
    {RGB(52, 32, 32), RGB(212, 156, 92), RGB(176, 118, 64), RGB(252, 234, 198), RGB(58, 40, 38), RGB(255, 178, 74), RGB(32, 102, 112), RGB(252, 234, 198)},
    {RGB(60, 38, 48), RGB(228, 164, 154), RGB(196, 122, 118), RGB(252, 236, 210), RGB(74, 46, 56), RGB(255, 216, 150), RGB(84, 66, 108), RGB(252, 226, 206)},
    {RGB(22, 44, 58), RGB(78, 154, 172), RGB(50, 116, 138), RGB(250, 236, 206), RGB(28, 38, 50), RGB(255, 156, 76), RGB(208, 86, 52), RGB(254, 240, 210)},
    {RGB(44, 32, 26), RGB(220, 168, 60), RGB(184, 128, 38), RGB(252, 238, 204), RGB(62, 42, 30), RGB(255, 130, 70), RGB(112, 42, 38), RGB(250, 222, 160)},
    {RGB(66, 44, 42), RGB(240, 222, 188), RGB(212, 186, 148), RGB(188, 88, 74), RGB(98, 66, 60), RGB(255, 184, 116), RGB(182, 94, 84), RGB(254, 240, 214)},
    {RGB(26, 22, 34), RGB(134, 44, 46), RGB(98, 28, 36), RGB(238, 200, 146), RGB(30, 24, 30), RGB(255, 138, 66), RGB(44, 54, 84), RGB(238, 200, 146)},
    {RGB(26, 46, 46), RGB(156, 188, 150), RGB(116, 152, 118), RGB(250, 240, 214), RGB(46, 58, 54), RGB(255, 200, 142), RGB(230, 120, 84), RGB(254, 242, 216)},
    {RGB(20, 22, 30), RGB(66, 82, 116), RGB(46, 58, 88), RGB(226, 214, 190), RGB(20, 20, 26), RGB(240, 172, 96), RGB(144, 64, 58), RGB(240, 222, 186)},
};
static float hit_env[L_N];                       /* how freshly each lane was struck, 1 .. 0 */
static uint32_t hit_on[L_N];
static uint8_t hit_low;                          /* the bubble's last stroke was the left hand's */
static uint8_t stack_moves;                      /* something is still moving or lit */
static int32_t wob(uint32_t k) { return (int32_t)((k * 2654435761u) >> 30 & 1u); }   /* a brush's edge: 0 or 1 */

static void cab(int32_t x, int32_t y, int32_t w, int32_t h, const paint_t *p)   /* a cabinet: a side in shade, a painted edge */
{
    int32_t j;
    cv_rect(x, y, w, h, p->shade);
    for (j = 0; j < h - 3; j++)
        cv_rect(x, y + j, w - 3 - wob((uint32_t)(x + j / 5)), 1, p->cab);
    for (j = 3; j < w - 7; j++) {
        cv_rect(x + j, y + 3 + wob((uint32_t)(x + j / 9)), 1, 1, p->trim);
        cv_rect(x + j, y + h - 7 + wob((uint32_t)(y + j / 7)), 1, 1, p->trim);
    }
    for (j = 3; j < h - 6; j++) {
        cv_rect(x + 3 + wob((uint32_t)(y + j / 9)), y + j, 1, 1, p->trim);
        cv_rect(x + w - 8 + wob((uint32_t)(x + j / 7)), y + j, 1, 1, p->trim);
    }
}
/* a speaker: its frame, the rubber, the cone, the cap. out: how far it stands forward, 0..1; glow: lit, 0..1. Each ring is
 * looked up by the square of the distance, blended at its edges; the lower right half a shade down */
#define SPK_N 960
static void speaker(int32_t cx, int32_t cy, int32_t r, float out, float glow, const paint_t *p)
{
    static uint16_t lut[2][SPK_N];               /* (ready for the screen: as it is, and the shaded half) */
    static float root[SPK_N] PLAT_POOL;
    static struct { int32_t r; float out, glow; const paint_t *p; } made;
    int32_t n = (r + 1) * (r + 1), i, x, y, edge = r * r - r / 2, hw = 0;
    float fr = (float)r;
    if (n > SPK_N)
        return;
    if (root[1] == 0.0f)
        for (i = 0; i < SPK_N; i++)
            root[i] = fm_sqrtf((float)i);
    if (made.r != r || made.out != out || made.glow != glow || made.p != p) {
        float rb[5] = {fr, fr - 1.6f - fr * 0.05f, fr * (0.80f - 0.02f * out), fr * (0.56f + 0.05f * out), fr * (0.25f + 0.09f * out)};
        uint16_t lit = mix(p->cone, p->lit, q16(0.15f + 0.85f * glow)), cn[5], sw[2][5];
        int k;
        for (k = 2; k < 5; k++)                  /* (the small ones: each ring inside the last) */
            rb[k] = fm_minf(rb[k], rb[k - 1] - 0.7f);
        made.r = r, made.out = out, made.glow = glow, made.p = p;
        cn[0] = p->trim;
        cn[1] = mix(p->cone, RGB(0, 0, 0), 7);
        cn[2] = mix(p->cone, lit, q16(glow * 0.45f));
        cn[3] = mix(p->cone, lit, q16(0.10f + glow * 0.75f));
        cn[4] = mix(lit, p->trim, q16(glow * 0.35f));
        for (k = 0; k < 5; k++)
            sw[0][k] = swap16(cn[k]), sw[1][k] = swap16(k ? mix(cn[k], RGB(0, 0, 0), 2) : cn[k]);
        for (i = 0, k = 4; i < n; i++) {         /* from the middle out: the ring, blended into the next at its edge */
            float d = root[i];
            while (k && d >= rb[k] + 0.5f)
                k--;
            if (k && d > rb[k] - 0.5f) {
                uint16_t c = mix(cn[k - 1], cn[k], q16(rb[k] - d + 0.5f));
                lut[0][i] = swap16(c), lut[1][i] = swap16(k > 1 ? mix(c, RGB(0, 0, 0), 2) : c);
            } else
                lut[0][i] = sw[0][k], lut[1][i] = sw[1][k];
        }
    }
    for (y = -r; y <= r; y++) {
        int32_t yy = cy + y + cv_oy, d2, e, cut;
        uint16_t *q;
        while (hw < r && (hw + 1) * (hw + 1) + y * y <= edge)   /* the row's half width */
            hw++;
        while (hw >= 0 && hw * hw + y * y > edge)
            hw--;
        if (yy < cv_y0 || yy >= cv_y1)
            continue;
        q = &cv_px[(uint32_t)yy * cv_w + (uint32_t)cx];
        cut = r / 3 - y;                         /* past here the shade */
        cut = cut > hw ? hw : cut < -hw - 1 ? -hw - 1 : cut;
        for (x = -hw, d2 = hw * hw + y * y; x <= cut; d2 += 2 * x + 1, x++)
            q[x] = lut[0][d2];
        for (; x <= hw; d2 += 2 * x + 1, x++)
            q[x] = lut[1][d2];
        for (x = hw + 1, e = x * x + y * y; x <= r && e < n; e += 2 * x + 1, x++) {
            uint32_t a = (uint32_t)(fm_clampf(fr + 0.5f - root[e], 0.0f, 1.0f) * 16.0f);
            px_blend(cx + x, cy + y, p->trim, a);
            if (x)
                px_blend(cx - x, cy + y, p->trim, a);
        }
        if (hw < 0)
            hw = 0;
    }
}
#define HORN_W 39
#define TOP_H 31
static void horn(int32_t x, float glow, const paint_t *p)   /* a flare: nine steps in, darker as they go, and the throat */
{
    int32_t k, y = STK_Y;
    uint16_t lit = mix(p->board, p->lit, q16(glow));
    for (k = 0; k < 9; k++)
        cv_rect(x + 6 + k, y + 6 + k * 2 / 3, HORN_W - 15 - k * 2, TOP_H - 15 - k * 4 / 3, mix(lit, p->cone, k + 2));
    cv_rect(x + 14, y + 11, HORN_W - 31, TOP_H - 25, mix(p->cone, p->lit, q16(glow * 0.8f)));
}
#define BULBS 17
#define BOARD_X 44
#define BOARD_W 152
static void bulb(int k, uint16_t c) { disc((float)(BOARD_X + 11) + (float)k * (float)(BOARD_W - 26) / (float)(BULBS - 1), (float)(STK_Y + TOP_H) - 11.5f, 2.4f, c); }
static void board(const paint_t *p, uint32_t now)   /* who has the tune, and the bulbs their notes light */
{
    static const char *const LAMP[LD_N] = {"ORGAN", "TENOR SAX", "TROMBONE", "SAX AND TROMBONE"};
    uint16_t on[BULBS];
    uint8_t lv[BULBS];
    uint32_t w0 = en_log_w, i;
    int k;
    for (k = 0; k < BULBS; k++)
        on[k] = 0, lv[k] = 0;
    for (i = w0 > 96u ? w0 - 96u : 0u; i != w0; i++) {
        en_logn_t n = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        uint32_t age = now - n.on;
        int at, v;
        if (!n.on || (int32_t)age < 0 || age > 4000u || proj.par[P_MLEAD] <= 0 || (n.lane != L_ORGAN && n.lane != L_SAX && n.lane != L_BONE && n.lane != L_VOX && n.lane != L_KEYS))
            continue;
        at = ((int)n.note - 46) * BULBS / 40;
        at = at < 0 ? 0 : at >= BULBS ? BULBS - 1 : at;
        v = age < n.len ? 16 : 16 - (int)((age - n.len) / 20u);
        if (v <= (int)lv[at])
            continue;
        lv[at] = (uint8_t)v;
        on[at] = n.lane == L_SAX ? RGB(255, 216, 110) : n.lane == L_BONE ? RGB(255, 168, 96) : n.lane == L_VOX ? RGB(246, 196, 214)
               : n.lane == L_KEYS ? RGB(255, 255, 255) : p->lit;
    }
    if (en_phase != PH_GAP)
        text_c(BOARD_X + BOARD_W / 2 - 2, STK_Y + 3, &FONT_XS, en_section == 'J' ? "BASS AND DRUMS" : LAMP[en_who % LD_N], p->ink);
    for (k = 0; k < BULBS; k++)
        if (lv[k])
            bulb(k, mix(mix(p->board, p->ink, 4), on[k], lv[k]));
}
/* what doesn't move, painted once for each set of colours and kept */
static uint16_t stk_bg[(MAIN_H - STK_Y + 3) * 240] PLAT_POOL;
static void stack_back(const paint_t *p)
{
    static const paint_t *made;
    uint16_t *at = &cv_px[(uint32_t)(STK_Y - 3) * 240u];
    int32_t k, i;
    if (made == p) {
        memcpy(at, stk_bg, sizeof stk_bg);
        return;
    }
    cv_rect(0, STK_Y - 3, 240, MAIN_H - STK_Y + 3, p->wall);
    cv_rect(0, MAIN_H - 2, 240, 2, mix(p->wall, RGB(0, 0, 0), 8));   /* the floor */
    for (k = 0; k < 2; k++) {
        int32_t x = k * 154;
        cab(3 + x, 70, 80, 72, p);
        for (i = 0; i < 4; i++)                  /* painted corners */
            disc((float)(13 + x + (i & 1) * 55), 79.5f + (float)(i >> 1) * 49.0f, 3.2f, p->board);
        x = k * 195;
        cab(3 + x, STK_Y, HORN_W, TOP_H, p);
        cv_rect(8 + x, STK_Y + 5, HORN_W - 13, TOP_H - 13, p->trim);
    }
    cab(85, 70, 70, 39, p);
    cab(85, 111, 70, 31, p);
    cab(BOARD_X, STK_Y, BOARD_W, TOP_H, p);
    cv_rect(BOARD_X + 5, STK_Y + 5, BOARD_W - 14, TOP_H - 13, p->board);
    for (k = 0; k < BULBS; k++)
        bulb(k, mix(p->board, p->ink, 4));
    memcpy(stk_bg, at, sizeof stk_bg);
    made = p;
}
static void draw_stack(void)
{
    static const uint8_t PART[L_N] = {[L_BASS] = P_MBASS, [L_DBL] = P_MCHOP, [L_CHOP] = P_MCHOP, [L_PIANO] = P_MCHOP, [L_BUB] = P_MLEAD,
                                      [L_ORGAN] = P_MLEAD, [L_SAX] = P_MLEAD, [L_BONE] = P_MLEAD, [L_VOX] = P_MLEAD, [L_KICK] = P_MDRUM,
                                      [L_STICK] = P_MDRUM, [L_HAT] = P_MDRUM, [L_FILL] = P_MDRUM, [L_KEYS] = P_MLEAD};
    static uint32_t was, seen;
    const paint_t *p = &PAINT[en_paint & 7];
    uint32_t now = en_now_ms, w = en_log_w, i;
    float dt = (float)(now - was), bass, gt, pn;
    int k;
    was = now;
    dt = dt > 200.0f ? 200.0f : dt;
    for (k = 0; k < L_N; k++)
        hit_env[k] *= fm_expf(-dt * (k == L_HAT ? 0.016f : 0.008f));
    for (i = w - seen > EN_NLOG ? w - EN_NLOG : seen; i != w; i++) {
        en_logn_t n = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        float v = 0.35f + (float)n.vel * (1.0f / 150.0f);
        if (n.lane >= L_N || proj.par[PART[n.lane]] <= 0)   /* (a part turned off stands still) */
            continue;
        hit_env[n.lane] = fm_maxf(hit_env[n.lane], fm_minf(v, 1.0f));
        hit_on[n.lane] = now;
        if (n.lane == L_BUB)
            hit_low = n.note < 58;
    }
    seen = w;
    stack_back(p);
    bass = proj.par[P_MBASS] > 0 ? fm_clampf(en_bass_env * 2.4f, 0.0f, 1.0f) : 0.0f;
    for (k = 0, stack_moves = bass > 0.02f; k < L_N; k++)
        stack_moves |= hit_env[k] > 0.02f;
    speaker(41, 104, 29, bass, bass * 0.9f, p);
    speaker(195, 104, 29, bass, bass * 0.9f, p);
    gt = fm_maxf(hit_env[L_CHOP], hit_env[L_DBL] * 0.35f), pn = hit_env[L_PIANO];
    if (now - hit_on[L_PIANO] > 6000u)           /* (no piano in this preset, or no guitar: the pair plays together) */
        pn = hit_env[L_CHOP];
    else if (now - hit_on[L_CHOP] > 6000u)
        gt = pn;
    speaker(102, 88, 12, gt, gt, p);
    speaker(135, 88, 12, pn, pn, p);
    for (k = 0; k < 4; k++) {                    /* (the left pair the left hand) */
        float e = (k >= 2) == !hit_low ? hit_env[L_BUB] : 0.0f;
        speaker(99 + k * 13, 125, 5, e, e, p);
    }
    horn(3, fm_maxf(hit_env[L_STICK], fm_maxf(hit_env[L_KICK] * 0.7f, hit_env[L_FILL])), p);
    horn(198, hit_env[L_HAT], p);
    board(p, now);
}

static const char *section_name(void)
{
    switch (en_section) {
    case 'J':
    case 'I': return "intro";
    case 'A': return "verse";
    case 'B': return "chorus";
    case 'S': return "solo";
    case 'T': return "intro again";
    default: return "ending";
    }
}
static void draw_top(void)
{
    char t[40], *e;
    int32_t w;
    cv_text(6, 0, &FONT_S, en_song_title(en_song), en_playing ? K_TEXT : K_DIM);
    if (en_phase == PH_GAP)
        cat_s(t, "next song");
    else
        cat_s(cat_s(cat_s(t, EN_NOTE_NAME[en_key % 12]), en_minor ? " minor, " : ", "), section_name());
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
    case B_HOME: L("THE SONG"); L("TEMPO, SWING,"); L(" TONE, LENGTH"); break;
    case B_ENV: L("THE BAND"); L("LEAD, ANSWERS,"); L(" BUBBLE, VOICES"); break;
    case B_GLO: L("THE STUDIO"); L("SPRING, ROOM,"); L(" DOUBLING, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("LEAD, CHOPS, BASS, DRUMS:"); L(" OFF TO +6 DB"); break;
    case B_EDIT: L("PLAYS THE NEXT SONG"); break;
    case B_REC: L("REPEATS THIS SONG"); L("PRESS AGAIN TO GO ON"); break;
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
    h = hash(hash(hash(2166136261u, en_playing || stack_moves ? en_now_ms / 50u : 0u), en_log_w ^ en_ch_w << 16 ^ (uint32_t)en_section << 24),
             en_track_seed ^ (uint32_t)en_phase << 2 ^ (uint32_t)en_playing << 4);
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, K_BG);
    draw_stack();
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
 * most every 5 minutes, at a quiet moment: a song's close or the quiet after it, or paused. SAVE saves at once */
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
 * knob as it turns; a help card as it comes up; each new song (its title, key, tempo); playing and
 * paused; what a button did (say). WHERE is the whole screen in two: the page and the header, then the song. */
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
static void sp_track_text(void)                  /* "Song 12, Half the Bench. In C, 76 BPM" */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Song ");
    sp_int(en_track_no);
    sp_cat(", ");
    sp_cat(en_song_title(en_song));
    sp_cat(". In ");
    sp_cat(EN_NOTE_NAME[en_key % 12]);
    sp_cat(en_minor ? " minor, " : ", ");
    sp_int(en_bpm);
    sp_cat(" BPM");
}
static void sp_record(void)                      /* WHERE's second part: the song, how far in */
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
    if (en_track_no != sp.track && en_phase != PH_GAP) {   /* a new song: queued */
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
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"}, {"NEXT SONG", 0},
                                         {"PAUSED", 0}, {"PLAYING", 0}, {"REPEAT", "ON"}, {"REPEAT", "OFF"},
                                         {"SAVED", 0}, {"KEYS OCTAVE", "-2"}, {"KEYS OCTAVE", "-1"},
                                         {"KEYS OCTAVE", "0"}, {"KEYS OCTAVE", "+1"}, {"KEYS OCTAVE", "+2"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}, {"KEYS OCTAVE", "LOWEST"},
                                          {"KEYS OCTAVE", "HIGHEST"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    uint32_t keep_no = en_track_no;
    uint8_t keep_key = en_key, keep_rep = en_repeat_on, keep_song = en_song, keep_minor = en_minor;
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
        en_song = (uint8_t)(x * 3 % en_nsongs());
        en_minor = (uint8_t)(x == 3);
        proj.style = (uint8_t)(x * 3 % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    for (x = 0; x < 12 * en_nsongs(); x++) {     /* songs: every title, the keys, major and minor */
        en_track_no = (uint32_t)x + 1u;
        en_key = (uint8_t)(x % 12);
        en_minor = (uint8_t)(x / 12 & 1);
        en_song = (uint8_t)(x % en_nsongs());
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    proj = keep;
    en_track_no = keep_no;
    en_key = keep_key;
    en_song = keep_song, en_minor = keep_minor;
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
        h = en_track_rand(0x524B5331u, proj.starts + 1u);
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

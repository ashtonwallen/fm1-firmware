/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * CAMPFIRE RADIO: ashtonwallen, 2026 */
/* CAMPFIRE RADIO's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / paused                  EDIT   the next piece
 *   REC            REPEAT: the piece plays on        OCT- / OCT+   the keys' octave
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Tone
 *   HOME ENV GLO FX   the pages: Tune, Guitars, Camp, Mix (SELECT steps through them)
 *   KNOB 1-4       the page's four values
 *   keys           play along on the lead guitar
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  its own settings */
#include "fastmath.h"

enum { V_TUNE, V_GUITARS, V_CAMP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Tune", "Guitars", "Camp", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_FULL, P_LOPE, P_DYN},
    {P_TONE, P_EDGE, P_ANS, P_BEND},
    {P_ROOM, P_FIRE, P_LENGTH, K_LEDS},
    {P_LEAD, P_RHY, P_BASS, P_PERC},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Players", "Lope", "Dynamics"},
    {"Tone", "Edge", "Answers", "Bends"},
    {"Room", "Fire", "Length", "Lights"},
    {"Lead", "Rhythm", "Bass", "Drums"},
};

/* the screen's colours: night blue-black, sand, firelight, ember red */
#define K_BG RGB(12, 11, 18)
#define K_PANEL RGB(46, 34, 42)
#define K_LINE RGB(78, 62, 66)
#define K_DIM RGB(196, 180, 166)
#define K_TEXT RGB(255, 244, 224)
#define K_ACC RGB(255, 170, 64)
#define K_SOFT RGB(226, 92, 52)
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
        if (ui.view == V_GUITARS) {
            ui.touched = 0;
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
/* three bands: the header (28 px), the scene (144), the knobs (68) */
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

/* ---- the scene: a fire under a wide night sky, with dunes. The sky, the sand and what stands beside the fire are
 * drawn once for each preset and kept; the rest is drawn from the log of notes, twenty times a second:
 *   the flames   the riff guitar: a tongue to each part of its range, higher as its notes sound
 *   the embers   its thumb, on the low string
 *   the sparks   the lead guitar, and the second one answering it in red: one to a note, higher for a high note
 *   the light    the bass and the low drums, on the sand
 *   the stars    the hands and the shaker
 * While it rests the fire burns down. Above: the piece, its key and section, the time, the chord now */
#define FIRE_X 112
#define FIRE_Y 128
#define GLOW_X0 16                               /* the firelight's map: where it reaches, how far */
#define GLOW_W 192
#define GLOW_Y0 62
#define GLOW_H (MAIN_H - GLOW_Y0)
#ifdef PLAT_HOST
#define UI_POOL
#else
#define UI_POOL __attribute__((section(".pool")))
#endif
typedef struct {
    uint8_t top[3], low[3], sand[3];             /* the sky overhead and at the horizon; the sand by night */
    uint8_t milky, moon;                         /* how strong the Milky Way is; the moon: 0 none, 1 new, 2 low */
    uint8_t dune;                                /* which dunes */
} sky_t;
static const sky_t SKY[14] = {
    {{8, 10, 34}, {64, 42, 74}, {74, 52, 52}, 15, 0, 0},
    {{4, 8, 22}, {18, 34, 58}, {48, 46, 56}, 18, 1, 1},
    {{20, 10, 34}, {136, 56, 50}, {92, 50, 44}, 7, 0, 2},
    {{8, 18, 40}, {70, 96, 124}, {112, 112, 122}, 11, 2, 3},
    {{16, 20, 62}, {150, 84, 92}, {112, 72, 62}, 8, 1, 1},
    {{10, 8, 30}, {92, 40, 66}, {84, 48, 50}, 14, 0, 3},
    {{2, 4, 14}, {10, 22, 38}, {38, 36, 44}, 24, 0, 0},
    {{24, 8, 18}, {146, 44, 24}, {90, 44, 34}, 6, 0, 2},
    {{2, 6, 18}, {14, 44, 54}, {42, 48, 52}, 22, 0, 3},
    {{6, 16, 36}, {30, 86, 92}, {76, 66, 58}, 13, 1, 0},
    {{14, 12, 44}, {84, 58, 104}, {86, 62, 70}, 14, 0, 2},
    {{12, 14, 40}, {112, 78, 78}, {104, 76, 62}, 12, 2, 1},
    {{6, 12, 40}, {48, 60, 108}, {70, 62, 74}, 18, 1, 3},
    {{18, 10, 36}, {122, 60, 40}, {98, 62, 42}, 9, 0, 0},
};
/* what stands beside the fire, one to a preset. A letter a pixel: k black, n rubber, d and b wood, s sand-coloured, m and
 * g metal, w white, a amber, y light, r red, t teal */
static const char *const THING[14][22] = {
    {"..wwwwww...wwwwww...wwwwww..", "..w....w...w....w...w....w..", "..w....w...w....w...w....w..", "..waaaaw...waaaaw...waaaaw..",
     "..waaaaw...waaaaw...waaaaw..", "..waaaaw...waaaaw...waaaaw..", "...waaw.....waaw.....waaw...", "..wwwwww...wwwwww...wwwwww..",
     "gggggggggggggggggggggggggggg", ".mmmmmmmmmmmmmmmmmmmmmmmmmm."},
    {".....gggg.....", "....g....g....", "...g......g...", "...g......g...", "...g.mmmm.g...", "...g.gggg.g...", "...ggwwwwgg...",
     "...gw.yy.wg...", "...gw.yy.wg...", "...gwyyyywg...", "...gwyyyywg...", "...gwyaaywg...", "...gw.aa.wg...", "...ggwwwwgg...",
     "....gggggg....", "..rrrrrrrrrr..", "..rrrrrrrrrr..", "..rrrrrrrrrr..", "..mmmmmmmmmm.."},
    {"......gggggggggg......", "...gggnnnnnnnnnnggg...", "..ggnnnnnnnnnnnnnngg..", ".gnnnn..........nnnng.", "gnnn..............nnng",
     "nnn................nnn", "nnn................nnn", "nnnn..............nnnn", ".nnnnn..........nnnnn.", "..nnnnnnnnnnnnnnnnnn..",
     "....nnnnnnnnnnnnnn...."},
    {"......wwwwwwwwwwwwwwww", ".....wwwwwwwwwwwwwwwwg", ".....wwwwwbwwwwwwwwwwg", "....wwwwwwbwwwwwwwwwgg", "....wwwwwwbwwwwwwwwwg.",
     "...wwwwwwwbwwwwwwwwgg.", "...bbbbbbbbbbbbbbbbg..", "..wwwwwwwwbwwwwwwwgg..", "..wwwwwwwwbwwwwwwwg...", ".wwwwwwwwwbwwwwwwgg...",
     ".wwwwwwwwwbwwwwwwg....", "wwwwwwwwwwbwwwwwgg....", "ggggggggggggggggg....."},
    {".....ww.....", ".....ww.....", "....wwwg....", "....wwwg....", "...wwwwgg...", "...wwwwgg...", "...wwwwgg...", "..wwwwwwgg..",
     "..wwwwwwgg..", ".wwwwwwwwgg.", ".tttttttttt.", ".tttttttttt.", ".tttttttttt.", "tttttttttttt", "tttttttttttt", "tttttttttttt"},
    {"...ggggg........ggggg...", "..gnnnnng......gnnnnng..", "..nrnnnrn......nrnnnrn..", "..nnrnrnn......nnrnrnn..", "..nnnrnnn......nnnrnnn..",
     "..nnnnnnn......nnnnnnn..", "...nnnnn........nnnnn...", "...nnnnn........nnnnn...", "..nrrrrrn......nrrrrrn..", "..nnnnnnn......nnnnnnn..",
     "...nnnnn........nnnnn..."},
    {"..gggggggggggggggggggg..", "..g..................g..", "..g.rrrrrrrrrrrrrrrr.g..", "..g.rrrrrrrrrrrrrrrr.g..", "..g.mmmmmmmmmmmmmmmm.g..",
     "..gmmggggmmmmmmrrrrm.g..", "..gmgmmmmgmmmmmrwwrm.g..", "..gmgmkkmgmmmmmrwwrm.g..", "..gmgmmmmgmmmmmrrrrm.g..", "..gmmggggmmmmmmmmmmm.g..",
     "..gmmmmmmmmmmmmmmmmm.g..", "..gggggggggggggggggggg..", "..kkk..............kkk.."},
    {"..........gggggggggg......................", ".........ggttttttttgg.....................", "........gg.tt....tttgg....................",
     ".......gg..tt....tt..g....................", "......gg...tt....tt..gg...................", ".sssssssssssssssssssssssssssssssssssssss..",
     "sbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbs.", "ybbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbr.", "bbbbkkkkkbbbbbbbbbbbbbbbbbbbkkkkkbbbbbbbb.",
     "mmmknnnnnkmmmmmmmmmmmmmmmmmknnnnnkmmmmmmm.", "...nngggnn.................nngggnn........", "...nngggnn.................nngggnn........",
     "...knnnnnk.................knnnnnk........", "....kkkkk...................kkkkk........."},
    {"...bbbbbbbbbbbbbbbbbb...", "....b......gg......b....", "....b.....gmmg.....b....", "....b.....gmmg.....b....", "....b......gg......b....",
     "....b......s.......b....", "....b......s.......b....", "....b......s.......b....", "....b.....ggg......b....", "....b....g...g.....b....",
     "....b...rrrrrr.....b....", "....b...rrrrrr.....b....", "....b....rrrr......b....", "..sssssssssssssssssss...", ".sgssgsssgssssgsssgsss..",
     ".sssgsssssgsssssgsssss..", ".sgssssgsssssgsssssgss..", "..sssssssssssssssssss..."},
    {".......gggggggg.......", "....gggnnnnnnnnggg....", "...gnnnnnnnnnnnnnng...", "..gnnnnnnnnnnnnnnnng..", ".gnnnnnn......nnnnnng.",
     ".nnnnn..........nnnnn.", ".nnnn............nnnn.", ".nnnn............nnnn.", ".nnnnn..........nnnnn.", ".nnnnnnn......nnnnnnn.",
     "..nnnnnnnnnnnnnnnnnn..", "...nnnnnnnnnnnnnnnn...", ".....nnnnnnnnnnnn....."},
    {".....................b....................", "....................sss...................", "..................sssssdd.................",
     "................sssssssdddd...............", "..............sssssssssdddddd.............", "...........sssssssssssssdddddddd..........",
     "........sssssssssssssssskddddddddd........", ".....ssssssssssssssssssskkdddddddddd......", "....bsssssssssssssssssskkkkddddddddb......",
     "...b.ssssssssssssssssssykkkdddddddd.b.....", "..b..sssssssssssssssssyykkkkdddddddd.b....", ".b...sssssssssssssssssyykkkkdddddddd..b...",
     "b....sssssssssssssssssyykkkkdddddddd...bb.", "....................................b....."},
    {".......tttttttttttttttt.......", "...ttttttttttttttttttttttt....", "..tttttttttttttttttttttttttt..", ".ttttttttttttttttttttttttttttt",
     "....tttttt..ttttttttt..tttt...", ".......d......ttt......d......", "........d......d......d.......", ".........d.....d.....d........",
     "..........dd...d....d.........", "............d..d...d..........", ".............dddddd...........", "..............dddd............",
     "...............dd.............", "...............dd.............", "...............dd.............", "...............dd.............",
     "..............dddd............", ".............d.dd.d..........."},
    {"......dd......", "......dd......", "......ss......", "......dd......", "......dd......", "......dd......", "......dd......",
     "......dd......", "......dd......", "....bbddbb....", "...bbbddbbb...", "..bbbbddbbbb..", "..bbbbddbbbb..", "...bbkkkkbb...",
     "...bbkkkkbb...", "..bbbkkkkbbb..", ".bbbbbkkbbbbb.", ".bbbbbbbbbbbb.", ".bbbbddddbbbb.", ".bbbbbbbbbbbb.", "..bbbbbbbbbb..",
     "....bbbbbb...."},
    {".........................gggg.", "......................ggggkkg.", "...................ggggkkggg..", "................ggggkkgggg....",
     ".............ggggkkgggg.......", "..........ggggkkgggg..........", ".......ggggkkgggg.............", "....ggggkkgggg................",
     ".ggggkkgggg...................", "ggkkgggg......................", "ggggg.........................", "mm............................"},
};
/* where each stands: its left edge, and how far down its foot is */
static const uint8_t THING_X[14] = {160, 168, 164, 166, 172, 162, 164, 176, 168, 166, 186, 196, 170, 162};
static const uint8_t THING_Y[14] = {138, 138, 137, 137, 138, 138, 137, 112, 134, 138, 113, 116, 136, 138};
static const char *const KETTLE[10] = {".......gg.......", ".....tttttt.....", "..g.ggggggggt...", ".g.tttttttttt.tt", "g..twttttttttttt",
                                       "g.ttwtttttttttt.", "g.ttwttttttttt..", ".gttttttttttt...", "..ttttttttttt...", "...nnnnnnnnn...."};
#define NSTAR 30
static uint16_t scn[240 * MAIN_H] UI_POOL;       /* the sky and the sand, as the canvas keeps its pixels */
static uint8_t glow[GLOW_H][GLOW_W] UI_POOL;     /* how much of the firelight each place gets */
static uint8_t glow_in[GLOW_H];                  /* where each row of it begins (and, mirrored, ends) */
static uint8_t scn_key = 255;
static uint8_t star_x[NSTAR], star_y[NSTAR];
static uint32_t scene_now;                       /* the scene's clock: stands still while paused */

static uint32_t rnd_at(uint32_t x, uint32_t y, uint32_t s)
{
    uint32_t h = x * 374761393u + y * 668265263u + s * 2246822519u;
    h = (h ^ h >> 13) * 1274126177u;
    return h ^ h >> 16;
}
static float soft_noise(float x, float y, uint32_t s)   /* 0..1, smooth */
{
    int32_t ix = (int32_t)fm_floorf(x), iy = (int32_t)fm_floorf(y);
    float fx = x - (float)ix, fy = y - (float)iy, a, b;
    float n00 = (float)(rnd_at((uint32_t)ix, (uint32_t)iy, s) & 255u), n10 = (float)(rnd_at((uint32_t)ix + 1u, (uint32_t)iy, s) & 255u);
    float n01 = (float)(rnd_at((uint32_t)ix, (uint32_t)iy + 1u, s) & 255u), n11 = (float)(rnd_at((uint32_t)ix + 1u, (uint32_t)iy + 1u, s) & 255u);
    fx = fx * fx * (3.0f - 2.0f * fx), fy = fy * fy * (3.0f - 2.0f * fy);
    a = n00 + (n10 - n00) * fx, b = n01 + (n11 - n01) * fx;
    return (a + (b - a) * fy) * (1.0f / 255.0f);
}
static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static uint16_t rgb_dither(float r, float g, float b, int32_t x, int32_t y)   /* the panel's few shades, mixed by eye */
{
    float d = ((float)BAYER[y & 3][x & 3] - 7.5f) * (1.0f / 16.0f);
    int32_t ir = (int32_t)(fm_clampf(r + d * 8.0f, 0.0f, 255.0f)), ig = (int32_t)(fm_clampf(g + d * 4.0f, 0.0f, 255.0f));
    int32_t ib = (int32_t)(fm_clampf(b + d * 8.0f, 0.0f, 255.0f));
    return RGB(ir, ig, ib);
}
static uint16_t ink(char c)
{
    switch (c) {
    case 'k': return RGB(14, 12, 16);
    case 'n': return RGB(40, 38, 46);
    case 'd': return RGB(84, 56, 40);
    case 'b': return RGB(150, 96, 52);
    case 's': return RGB(206, 168, 116);
    case 'm': return RGB(84, 90, 100);
    case 'g': return RGB(156, 160, 168);
    case 'w': return RGB(244, 232, 212);
    case 'a': return RGB(226, 128, 34);
    case 'y': return RGB(255, 220, 112);
    case 'r': return RGB(190, 62, 40);
    default: return RGB(52, 116, 112);
    }
}
static void stamp(const char *const *s, int rows, int32_t x, int32_t foot)   /* a small drawing into the kept scene */
{
    int32_t j, i;
    for (j = 0; j < rows && s[j]; j++)
        ;
    rows = (int)j;
    for (j = 0; j < rows; j++)
        for (i = 0; s[j][i]; i++) {
            int32_t px = x + i, py = foot - rows + 1 + j;
            if (s[j][i] != '.' && px >= 0 && px < 240 && py >= 0 && py < MAIN_H)
                scn[py * 240 + px] = swap16(ink(s[j][i]));
        }
}
/* the dunes: each a crest at (x, y), falling away gently on one side and steeply on the other, lit on one of them */
typedef struct { int16_t x, y; float l, r; } dune_t;
static const dune_t DUNES[4][3] = {
    {{62, 84, 0.16f, 0.42f}, {196, 92, 0.34f, 0.14f}, {128, 103, 0.10f, 0.12f}},
    {{178, 80, 0.20f, 0.46f}, {40, 94, 0.30f, 0.13f}, {226, 104, 0.10f, 0.30f}},
    {{92, 90, 0.34f, 0.15f}, {214, 82, 0.19f, 0.40f}, {8, 102, 0.20f, 0.09f}},
    {{28, 82, 0.30f, 0.17f}, {142, 93, 0.15f, 0.36f}, {236, 98, 0.13f, 0.20f}},
};
static void scene_make(int k)
{
    const sky_t *s = &SKY[k];
    const dune_t *dn = DUNES[s->dune];
    uint8_t line[240];
    int32_t x, y, i;
    if (scn_key == k)
        return;
    scn_key = (uint8_t)k;
    memset(line, 255, sizeof line);
    for (y = 0; y < MAIN_H; y++) {
        float t = (float)y * (1.0f / 108.0f), v = t > 1.0f ? 1.0f : t * t * (0.35f + 0.65f * t);
        for (x = 0; x < 240; x++) {
            float c[3], shade = 1.0f;
            uint32_t h = rnd_at((uint32_t)x, (uint32_t)y, 7u + (uint32_t)k);
            int sand = 0;
            for (i = 0; i < 3; i++)
                c[i] = (float)s->top[i] + ((float)s->low[i] - (float)s->top[i]) * v;
            for (i = 0; i < 3; i++) {            /* the dunes, the far ones first */
                float dx = (float)(x - dn[i].x), e, w = soft_noise((float)x * 0.035f, (float)i * 9.0f, 31u) * 5.0f;
                e = (float)dn[i].y + w + (dx < 0.0f ? -dx * dn[i].l : dx * dn[i].r) * (1.0f - 0.0016f * fm_fabsf(dx));
                if ((float)y >= e) {             /* the crest runs down the face in a curve: lit on its gentle side */
                    float d = (float)y - (float)dn[i].y - w, bend = dx - d * 0.9f + 7.0f * fm_sin_turns(d * 0.028f);
                    sand = i + 1;
                    shade = (bend < 0.0f) == (dn[i].l < dn[i].r) ? 0.80f + 0.16f * (float)i : 0.42f + 0.12f * (float)i;
                }
            }
            if ((float)y >= 112.0f + 5.0f * soft_noise((float)x * 0.022f, 3.0f, 12u)) {   /* the flat sand, its ripples */
                float rp = fm_sin_turns((float)y * 0.19f + 0.9f * soft_noise((float)x * 0.03f, (float)y * 0.05f, 5u) + (float)x * 0.004f);
                sand = 4, shade = 1.0f + 0.10f * rp - 0.004f * (float)(y - 112);
            }
            if (sand) {
                if (line[x] == 255)
                    line[x] = (uint8_t)y;
                for (i = 0; i < 3; i++)          /* (the far ones take some of the sky's colour) */
                    c[i] = ((float)s->sand[i] * (0.55f + 0.15f * (float)sand) + (float)s->low[i] * (0.24f - 0.06f * (float)sand)) * shade;
            } else {
                float u = ((float)y - 96.0f + (float)x * 0.46f) * (1.0f / 30.0f), m, n;
                u += 0.7f * (soft_noise((float)x * 0.02f, (float)y * 0.02f, 3u) - 0.5f);
                m = u * u < 1.0f ? (1.0f - u * u) * (1.0f - u * u) * (float)s->milky : 0.0f;
                n = soft_noise((float)x * 0.055f, (float)y * 0.055f, 9u) * 0.7f + soft_noise((float)x * 0.15f, (float)y * 0.15f, 10u) * 0.5f;
                m *= n * (1.0f - 0.5f * v);
                c[0] += m * 1.7f, c[1] += m * 1.8f, c[2] += m * 2.6f;
                if ((h & 1023u) < 7u + (uint32_t)(m * 1.3f)) {   /* the small stars */
                    float b = 26.0f + (float)(h >> 10 & 127u) * (1.0f - 0.55f * v);
                    c[0] += b, c[1] += b, c[2] += b * 1.1f;
                }
            }
            scn[y * 240 + x] = swap16(rgb_dither(c[0], c[1], c[2], x, y));
        }
    }
    if (s->moon) {                               /* a thin moon, or a low one, past its full */
        int32_t mx = s->moon == 1 ? 206 : 34, my = s->moon == 1 ? 50 : 62, r = s->moon == 1 ? 8 : 11;
        for (y = -r - 1; y <= r + 1; y++)
            for (x = -r - 1; x <= r + 1; x++) {
                float d = fm_sqrtf((float)(x * x + y * y)), a = fm_clampf((float)r - d + 0.5f, 0.0f, 1.0f), e;
                uint16_t *q = &scn[(my + y) * 240 + mx + x];
                float ox = (float)x + (s->moon == 1 ? 4.5f : 3.0f), oy = (float)y + (s->moon == 1 ? 2.5f : 1.0f);
                e = fm_sqrtf(ox * ox + oy * oy);
                a *= fm_clampf(e - (float)r + (s->moon == 1 ? 1.2f : -6.0f) + (s->moon == 1 ? 0.0f : 8.0f), 0.0f, 1.0f);
                if (a > 0.0f && my + y < line[mx + x])
                    *q = swap16(mix(swap16(*q), s->moon == 1 ? RGB(252, 244, 220) : RGB(244, 214, 160), (int)(a * 16.0f)));
            }
    }
    for (i = 0; i < NSTAR; i++) {                /* the bright ones, kept apart: they move with the hands */
        uint32_t h = rnd_at((uint32_t)i, (uint32_t)k, 77u);
        star_x[i] = (uint8_t)(4u + h % 232u);
        star_y[i] = (uint8_t)(31u + (h >> 9) % 58u);
        if (star_y[i] + 3 > line[star_x[i]])
            star_y[i] = 0;
    }
    stamp(KETTLE, 10, 62, 134);
    stamp(THING[k], 22, THING_X[k], THING_Y[k]);
    for (y = 0; y < GLOW_H; y++) {               /* the firelight: across the sand, and a little in the air */
        for (x = 0; x < GLOW_W; x++) {
            float dx = (float)(x + GLOW_X0 - FIRE_X), dy = (float)(y + GLOW_Y0 - FIRE_Y), g, a;
            if (y + GLOW_Y0 >= 112)
                g = 1.0f - (dx * dx * (1.0f / (92.0f * 92.0f)) + dy * dy * (1.0f / (26.0f * 26.0f)));
            else
                g = 0.0f;
            a = 1.0f - (dx * dx + (dy + 14.0f) * (dy + 14.0f)) * (1.0f / (50.0f * 50.0f));
            g = g > 0.0f ? g * g * 220.0f : 0.0f;
            a = a > 0.0f ? a * a * 92.0f : 0.0f;
            glow[y][x] = (uint8_t)(g > a ? g : a);
        }
        for (x = 0; x < GLOW_W / 2 - 1 && glow[y][x] < 4 && glow[y][GLOW_W - 1 - x] < 4; x++)
            ;
        glow_in[y] = (uint8_t)x;
    }
}

static float sway(float t, int i)                /* a slow unsteadiness, -1..1 */
{
    return fm_sin_turns(t * (0.61f + 0.13f * (float)i) + (float)i * 0.37f) * 0.6f + fm_sin_turns(t * (1.57f + 0.21f * (float)i) + (float)i * 0.71f) * 0.4f;
}
/* a tongue of flame: it narrows upward and leans. c: its colour; k: how much of its width */
static void tongue(float x, float h, float w, float lean, float t, int i, float k, uint16_t c)
{
    int32_t y, n = (int32_t)h;
    for (y = 0; y < n; y++) {
        float u = (float)y / h, v = 1.0f - u, ww, cx, x0, x1;
        int32_t a, b;
        ww = w * k * fm_sqrtf(v) * (0.45f + 2.2f * u * v + 0.35f * v);
        cx = x + lean * u * u * 9.0f + fm_sin_turns(t * 1.9f - u * 0.8f + (float)i * 0.43f) * u * 3.4f;
        x0 = cx - ww, x1 = cx + ww;
        a = (int32_t)fm_floorf(x0), b = (int32_t)fm_floorf(x1);
        if (b > a) {
            px_blend(a, FIRE_Y - y, c, (uint32_t)((1.0f - (x0 - (float)a)) * 15.0f));
            cv_rect(a + 1, FIRE_Y - y, b - a - 1, 1, c);
            px_blend(b, FIRE_Y - y, c, (uint32_t)((x1 - (float)b) * 15.0f));
        } else
            px_blend(a, FIRE_Y - y, c, (uint32_t)(fm_clampf(x1 - x0, 0.0f, 1.0f) * 15.0f));
    }
}
#define NTNG 6
static void draw_scene(void)
{
    static const uint8_t ORDER[NTNG] = {0, 5, 1, 4, 2, 3};
    float e[NTNG] = {0}, ember = 0.0f, bass = 0.0f, hands = 0.0f, shak = 0.0f, t, light, rest;
    uint32_t i, w, now;
    int32_t x, y;
    int k, layer;
    if (en_playing)
        scene_now = en_now_ms;
    now = scene_now;
    t = (float)(now % 600000u) * 0.001f;
    rest = en_playing && en_phase != PH_GAP ? 1.0f : 0.45f;
    scene_make(en_look % 14);
    memcpy(cv_px, scn, sizeof scn);
    /* who has just played */
    w = en_log_w;
    for (i = w > EN_NLOG ? w - EN_NLOG : 0u; i != w; i++) {
        en_logn_t n = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        uint32_t age = now - n.on;
        float v;
        if (!n.on || (int32_t)age < 0 || age > 900u)
            continue;
        v = (float)n.vel * (1.0f / 127.0f) * fm_expf(-(float)age * (1.0f / 190.0f));
        switch (n.lane) {
        case L_RIFF:
            k = n.note < 42 ? 0 : (n.note - 42) / 5;
            e[k > NTNG - 1 ? NTNG - 1 : k] += v;
            break;
        case L_CHOP: e[(int)(n.on >> 5) % NTNG] += v * 0.35f; break;
        case L_THUMB: ember += v, e[1] += v * 0.3f; break;
        case L_BASS: bass += v; break;
        case L_CALA: bass += n.note == 0 ? v * 0.5f : 0.0f; break;   /* (the fist) */
        case L_KIT: bass += n.note == 3 ? v * 0.5f : 0.0f; break;    /* (the kick) */
        case L_CLAP: hands += v; break;
        case L_SHAK: shak += v; break;
        default: break;
        }
    }
    light = (0.50f + 0.06f * sway(t, 9) + 0.42f * (bass > 1.0f ? 1.0f : bass) + 0.14f * (ember > 1.0f ? 1.0f : ember)) * rest;
    /* the stars: each on its own slow count; all of them with the hands */
    for (i = 0; i < NSTAR; i++) {
        float b;
        int a;
        if (!star_y[i])
            continue;
        b = 0.34f + 0.26f * sway(t * 0.8f, (int)i) + 0.75f * hands * (i & 1u ? 1.0f : 0.6f) + (i % 5u == 0u ? shak * 0.3f : 0.0f);
        a = q16(b);
        px_blend(star_x[i], star_y[i], RGB(255, 250, 236), (uint32_t)(a < 5 ? 5 : a));
        if (a > 7) {
            uint32_t d = (uint32_t)(a - 6) >> 1;
            px_blend(star_x[i] - 1, star_y[i], RGB(220, 226, 255), d), px_blend(star_x[i] + 1, star_y[i], RGB(220, 226, 255), d);
            px_blend(star_x[i], star_y[i] - 1, RGB(220, 226, 255), d), px_blend(star_x[i], star_y[i] + 1, RGB(220, 226, 255), d);
        }
    }
    /* the firelight */
    {
        uint32_t lv = (uint32_t)(fm_clampf(light, 0.0f, 1.2f) * 256.0f);
        for (y = 0; y < GLOW_H; y++) {
            uint16_t *q = &cv_px[(y + GLOW_Y0) * 240 + GLOW_X0];
            const uint8_t *g = glow[y], *by = BAYER[y & 3];
            int32_t x1 = GLOW_W - glow_in[y];
            for (x = glow_in[y]; x < x1; x++) {
                uint32_t a = (g[x] * lv + ((uint32_t)by[x & 3] << 8)) >> 12;   /* (0..16, dithered) */
                if (a) {                         /* toward the fire's orange: red and blue together, then green */
                    uint32_t p = swap16(q[x]), rb = p & 0xF81Fu, gg = p & 0x07E0u;
                    a = a > 16u ? 16u : a;
                    rb = (rb * (16u - a) + 0xF005u * a) >> 4 & 0xF81Fu, gg = (gg * (16u - a) + 0x03C0u * a) >> 4 & 0x07E0u;
                    q[x] = swap16(rb | gg);
                }
            }
        }
    }
    /* the wood, and under it the embers */
    k = q16((0.35f + 0.10f * sway(t, 5) + 0.7f * ember) * (rest > 0.9f ? 1.0f : 0.7f));
    cv_round(FIRE_X - 20, FIRE_Y + 1, 41, 6, 3, mix(RGB(70, 22, 12), RGB(255, 120, 30), k));
    for (i = 0; i < 9; i++) {
        uint32_t h = rnd_at(i, now / 240u + i, 5u);
        cv_rect(FIRE_X - 17 + (int32_t)i * 4, FIRE_Y + 2 + (int32_t)(h & 1u), 2, 2, mix(RGB(120, 30, 12), RGB(255, 206, 96), (int)((h >> 3 & 7u)) + k / 2));
    }
    /* the flames: the outer colour of every tongue, then the next one in */
    for (layer = 0; layer < 3; layer++) {
        static const uint16_t C[3] = {RGB(214, 66, 18), RGB(255, 148, 30), RGB(255, 226, 120)};
        for (i = 0; i < NTNG; i++) {
            float x0, h, a;
            k = ORDER[i];
            a = e[k] > 1.1f ? 1.1f : e[k];
            x0 = (float)FIRE_X + ((float)k - 2.5f) * 6.2f;
            h = (11.0f + 4.0f * sway(t * 1.3f, k) + 34.0f * a + (k == 2 || k == 3 ? 7.0f : 0.0f)) * (rest > 0.9f ? 1.0f : 0.55f);
            tongue(x0, h * (layer == 0 ? 1.0f : layer == 1 ? 0.72f : 0.42f), 5.4f + 1.2f * a, sway(t * 0.7f, k + 3) - ((float)k - 2.5f) * 0.28f, t, k,
                   layer == 0 ? 1.0f : layer == 1 ? 0.70f : 0.40f, C[layer]);
        }
    }
    for (i = 0; i < 3; i++) {                    /* three logs, laid across */
        static const int8_t LG[3][4] = {{-24, 5, 12, 1}, {-10, 1, 25, 6}, {-22, 8, 22, 8}};
        int32_t j;
        for (j = 0; j < 4; j++)
            cv_line(FIRE_X + LG[i][0], FIRE_Y + LG[i][1] + j, FIRE_X + LG[i][2], FIRE_Y + LG[i][3] + j,
                    j == 0 ? mix(RGB(96, 52, 30), RGB(255, 150, 60), q16(light * 0.7f)) : j < 3 ? RGB(62, 34, 24) : RGB(36, 20, 18));
    }
    /* the sparks: up from the fire, slower and slower, and out */
    for (i = w > EN_NLOG ? w - EN_NLOG : 0u; i != w; i++) {
        en_logn_t n = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        uint32_t age = now - n.on, life, h;
        float a, u, top, dx, px, py, ox, oy;
        uint16_t c;
        if (!n.on || (int32_t)age < 0 || (n.lane != L_LEAD && n.lane != L_ANS && n.lane != L_KEYS))
            continue;
        life = 1000u + (n.len > 1400u ? 1400u : n.len);
        if (age >= life)
            continue;
        h = rnd_at(n.on, n.note, 3u);
        top = 24.0f + (float)(n.note < 50 ? 0 : n.note > 90 ? 40 : n.note - 50) * 1.75f;
        dx = ((float)(h & 127u) - 63.5f) * (n.lane == L_ANS ? 0.62f : 0.46f) + (n.lane == L_ANS ? 14.0f : -4.0f);
        u = (float)age * (1.0f / 620.0f);
        a = 1.0f - fm_expf(-u);
        px = (float)FIRE_X + dx * a + 3.0f * fm_sin_turns(u * 0.45f + (float)(h >> 8 & 63u) * 0.0156f) * a;
        py = (float)(FIRE_Y - 12) - top * a;
        u = (float)(age > 70u ? age - 70u : 0u) * (1.0f / 620.0f);   /* (where it was a moment ago: its tail) */
        a = 1.0f - fm_expf(-u);
        ox = (float)FIRE_X + dx * a + 3.0f * fm_sin_turns(u * 0.45f + (float)(h >> 8 & 63u) * 0.0156f) * a;
        oy = (float)(FIRE_Y - 12) - top * a;
        u = 1.0f - (float)age / (float)life;
        c = n.lane == L_KEYS ? RGB(236, 244, 255) : n.lane == L_ANS ? RGB(255, 122, 62) : RGB(255, 224, 130);
        for (k = 1; k < 4; k++) {
            float f = (float)k * 0.25f;
            px_blend((int32_t)(px + (ox - px) * f), (int32_t)(py + (oy - py) * f), mix(c, RGB(220, 70, 20), 4 + k * 2), (uint32_t)(u * (float)(12 - 3 * k)));
        }
        disc(px + 0.5f, py + 0.5f, n.x ? 0.9f : 0.8f + 0.9f * (u > 0.75f ? 1.0f : u * 1.33f), mix(RGB(214, 70, 24), c, q16(u * 1.4f)));
    }
}

static const char *section_name(void)
{
    switch (en_section) {
    case 'I': return "intro";
    case 'A': return "tune";
    case 'B': return "answer";
    case 'R': return "riff";
    case 'G': case 'H': return "solo";
    case 'K': return "break";
    default: return "ending";
    }
}
static void draw_top(void)
{
    char t[40], *e;
    int32_t w;
    cv_text(6, 0, &FONT_S, en_tune_title(en_tune), en_playing ? K_TEXT : K_DIM);
    if (en_phase == PH_GAP)
        cat_s(t, "next song");
    else
        cat_s(cat_s(cat_s(cat_s(t, EN_NOTE_NAME[en_key % 12]), en_major ? " major" : " minor"), ", "), section_name());
    cv_text(6, 18, &FONT_XS, t, K_DIM);
    e = t;
    if (en_phase != PH_GAP) {
        cat_time(e, en_track_ms);
        w = text_w(&FONT_XS, t);
        cv_text(234 - w, 18, &FONT_XS, t, K_DIM);
        if (en_chord_pcs) {
            en_chord_name(en_ch_root, en_ch_minor, t);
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
    case B_HOME: L("THE TUNE"); L("LOPE: HOW UNEVEN THE"); L(" THREE NOTES OF A BEAT ARE"); break;
    case B_ENV: L("THE GUITARS"); L("EDGE: GRIT FROM THE AMPS"); L("ANSWERS: SHORT REPLIES"); break;
    case B_GLO: L("THE CAMP"); L("ROOM, SOUND OF THE FIRE,"); L(" LENGTH OF A SONG, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("HOW LOUD EACH PART IS,"); L(" OFF TO +6 DB"); break;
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
    h = hash(hash(hash(2166136261u, en_playing ? en_now_ms / 50u : 0u), en_log_w ^ (uint32_t)en_chord_pcs << 12 ^ (uint32_t)en_section << 24),
             en_track_seed ^ (uint32_t)en_phase << 2 ^ (uint32_t)en_playing << 4);
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, K_BG);
    draw_scene();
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
static void sp_track_text(void)                  /* "Song 12, The Well Moved. One guitar in A minor, 64 BPM" */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Song ");
    sp_int(en_track_no);
    sp_cat(", ");
    sp_cat(en_tune_title(en_tune));
    sp_cat(". ");
    sp_cat(en_kind_name(en_style_kind(proj.style)));
    sp_cat(" in ");
    sp_cat(EN_NOTE_NAME[en_key % 12]);
    sp_cat(en_major ? " major, " : " minor, ");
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
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"}, {"NEXT SONG", 0},
                                         {"PAUSED", 0}, {"PLAYING", 0}, {"REPEAT", "ON"}, {"REPEAT", "OFF"},
                                         {"SAVED", 0}, {"KEYS OCTAVE", "-2"}, {"KEYS OCTAVE", "-1"},
                                         {"KEYS OCTAVE", "0"}, {"KEYS OCTAVE", "+1"}, {"KEYS OCTAVE", "+2"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}, {"KEYS OCTAVE", "LOWEST"},
                                          {"KEYS OCTAVE", "HIGHEST"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    uint32_t keep_no = en_track_no;
    uint8_t keep_key = en_key, keep_rep = en_repeat_on, keep_tune = en_tune, keep_maj = en_major;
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
        en_major = (uint8_t)(x / 12 & 1);
        proj.style = (uint8_t)(x / 24 % NSTYLES);
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    proj = keep;
    en_track_no = keep_no;
    en_key = keep_key;
    en_tune = keep_tune;
    en_major = keep_maj;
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
        h = en_track_rand(0x43465231u, proj.starts + 1u);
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

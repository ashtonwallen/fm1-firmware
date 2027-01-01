/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * ONE LONG NOTE: ashtonwallen, 2026 */
/* ONE LONG NOTE's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   on to the next note now
 *   REC            HOLD: stay on this note           OCT- / OCT+   everything an octave down / up
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Tone
 *   HOME ENV GLO   the pages: Note, Sound, Setup (SELECT steps through them); FX the Mix (HOME back)
 *   KNOB 1-4       the page's four values
 *   keys           the overtones: the white keys 1 to 16, the black keys higher ones
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  how it came */
#include "fastmath.h"

enum { V_NOTE, V_SOUND, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Note", "Sound", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_PACE, P_TUNES, P_TONE, P_BREATH},
    {P_BEATS, P_BUZZ, P_FIFTH, P_AIR},
    {P_WIDTH, P_LENGTH, P_PITCH, K_LEDS},
    {P_GROUND, P_OVER, P_SHIM, P_ROOM},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Pace", "Tunes", "Tone", "Breath"},
    {"Beats", "Buzz", "Fifth", "Air"},
    {"Width", "Length", "Pitch", "Lights"},
    {"Ground", "Overtones", "Shimmer", "Room"},
};

/* the screen's colours: near black, and the preset's own light (accent) */
#define K_BG RGB(10, 10, 14)
#define K_PANEL RGB(32, 32, 42)
#define K_LINE RGB(54, 54, 66)
#define K_DIM RGB(150, 148, 158)
#define K_TEXT RGB(240, 236, 228)
#define K_LOW RGB(236, 92, 72)                 /* the battery at one bar or none */
static uint16_t accent(void);
#define K_ACC accent()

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
    uint8_t full;                      /* the string has the whole screen */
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
    say_as("PRESET", en_style_name(proj.style), 0);
    sp_style();
    mark_dirty();
}

/* the keys: the white ones overtones 1 (the note itself) to 16, the black ones higher, up to 48 */
static int key_h(int k)
{
    static const uint8_t WHITE[12] = {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1}, BLACK[11] = {18, 20, 24, 25, 27, 30, 32, 36, 40, 45, 48};
    int i, w = 0, b = 0;
    for (i = 0; i < k; i++)                      /* key 0 is an F */
        WHITE[(5 + i) % 12] ? w++ : b++;
    return WHITE[(5 + k) % 12] ? w + 1 : BLACK[b % 11];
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
        en_turn();
        say("NEXT NOTE", 0);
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
        say("HOLD", en_hold_on ? "OFF" : "ON");
        en_hold(!en_hold_on);
        break;
    case B_OCTDN: case B_OCTUP: {
        int o = proj.oct + (b == B_OCTUP ? 1 : -1);
        if (o < 0 || o > 2) {
            warn("OCTAVE", o < 0 ? "LOWEST" : "HIGHEST");
            break;
        }
        proj.oct = (uint8_t)o;
        en_octave(o - 1);
        mark_dirty();
        say("OCTAVE", o < 1 ? "-1" : o > 1 ? "+1" : "0");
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

/* MIDI in (USB and the TRS jack): each note plays the overtone nearest to it */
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
        if (ch >> i & 1u)
            en_key(key_h((int)i), keys >> i & 1u ? 96 : 0);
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
        if (ui.view == V_NOTE) {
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
        ui.reset_done = 1;                       /* held: the preset back to how it came (not saved) */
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

/* the header: the preset in a tag; on the right the battery, unsaved, paused, HOLD */
static void draw_header(void)
{
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_playing << 16 | (uint32_t)en_hold_on << 17 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19),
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
        int32_t x = 232, w = text_w(&FONT_B, en_style_name(proj.style)) + 12;
        if (batt() >= 0) {
            x -= BATT_W;
            draw_batt(x, batt());
            x -= 8;
        }
        if (ui.dirty) {
            cv_round(x - 5, 12, 5, 5, 2, K_DIM);
            x -= 11;
        }
        if (!en_playing) {                       /* resting: two bars */
            x -= 8;
            cv_rect(x, 9, 3, 10, K_DIM);
            cv_rect(x + 5, 9, 3, 10, K_DIM);
            x -= 8;
        }
        if (en_hold_on) {
            int32_t lw = text_w(&FONT_XS, "HOLD") + 8;
            x -= lw;
            cv_round(x, 7, lw, 15, 5, K_TEXT);
            cv_text(x + 4, 7, &FONT_XS, "HOLD", K_BG);
        }
        cv_round(4, 4, w, 20, 6, K_ACC);         /* the preset always */
        cv_text(10, 6, &FONT_B, en_style_name(proj.style), K_BG);
    }
    cv_blit(0, 0);
}

/* ---- the picture: one string of light. Its left end stays; the right end is the bridge, and the higher the note, the
 * shorter the string. It moves as the sum of what sounds: overtone 2 stands in two loops, 3 in three, and so on, each
 * as wide as the overtone is loud, and the string glows where the loops are. In a turn the bridge slides while the
 * overtone the two notes share keeps its loops. Under it the numbers 1 to 16, lit as their overtones sound */
#define ST_X0 10                         /* the fixed end */
#define ST_W 220                         /* the longest string */
#define ST_CY 52                         /* its height in the window */
#define ST_R 50                          /* how far its light reaches */
typedef struct { uint8_t lo[3], hi[3]; } pal_t;
static const pal_t PAL[NSTYLES] = {      /* each preset's light: the note itself, its high overtones */
    {{208, 92, 36}, {255, 212, 136}},  {{150, 84, 176}, {255, 188, 206}}, {{190, 58, 36}, {255, 166, 104}},
    {{66, 128, 84}, {212, 238, 166}},  {{56, 92, 140}, {188, 214, 240}},  {{24, 128, 124}, {168, 246, 226}},
    {{84, 80, 184}, {196, 200, 255}},  {{36, 92, 164}, {164, 222, 255}},  {{150, 44, 118}, {255, 168, 220}},
    {{136, 108, 50}, {246, 228, 150}}, {{98, 88, 130}, {226, 214, 246}},  {{184, 112, 8}, {255, 220, 66}},
    {{140, 58, 56}, {246, 188, 168}},
};
static uint16_t accent(void)             /* the preset's colour: its tag, the knobs */
{
    const uint8_t *c = PAL[proj.style % NSTYLES].hi;
    return RGB(c[0], c[1], c[2]);
}
static struct {
    float a[EN_NH + 1], ph[EN_NH + 1];   /* each overtone as drawn: its width, where it is in its swing */
    float y[ST_W + 1], e[ST_W + 1], c[ST_W + 1];   /* the string, its loops' width squared, its colour, along it */
    uint8_t fall[128];                   /* the glow's fall-off */
    uint8_t made;
    uint32_t t;
} sg;

static float string_w(void)              /* its length now: shorter for a higher note (less than a real one, to fit) */
{
    return (float)ST_W * fm_sqrtf(fm_clampf(en_flow / fm_maxf(en_f0, 1.0f), 0.4f, 1.0f));
}
static void string_tick(float scale)             /* what sounds, as a shape */
{
    uint32_t now = en_now_ms, h;
    float dt = fm_clampf((float)(now - sg.t) * 0.001f, 0.0f, 0.2f), f0 = fm_maxf(en_f0, 1.0f);
    float w = string_w(), lv = en_level;
    int x;
    sg.t = now;
    if (!sg.made) {
        sg.made = 1;
        for (x = 0; x < 128; x++) {
            float u = (float)x * (1.0f / 127.0f), v = 1.0f / (1.0f + 60.0f * u * u) * (1.0f - u) * (1.0f - u * u);
            sg.fall[x] = (uint8_t)(v * 255.0f);
        }
    }
    for (x = 0; x <= ST_W; x++)
        sg.y[x] = sg.e[x] = sg.c[x] = 0.0f;
    for (h = 1; h <= EN_NH; h++) {
        float a = EN_AMP[h], k, c2, s0, s1, s2, sw, col, wn;
        int n = (int)w;
        if (h <= 3)
            a += lv * (h == 1 ? 0.75f : h == 2 ? 0.34f : 0.20f);
        a = fm_sqrtf(fm_clampf(a, 0.0f, 1.3f)) * 15.0f / fm_sqrtf(0.6f + 0.4f * (float)h) * scale;
        sg.a[h] += (a - sg.a[h]) * fm_minf(dt * 7.0f, 1.0f);
        sg.ph[h] += dt * (0.20f + 0.085f * (float)h);      /* the high ones swing faster, all of them slow enough to see */
        sg.ph[h] -= (float)(int)sg.ph[h];
        a = sg.a[h];
        if (a < 0.12f)
            continue;
        k = FM_PI * (float)h * (en_fb / f0) / w;
        sw = fm_sinf(FM_TWO_PI * sg.ph[h]) * a;
        col = fm_log2f((float)h) * 0.25f;
        wn = a * a * (h <= 3 ? 0.10f : 1.0f);              /* (the overtones' loops glow more than the note's) */
        c2 = 2.0f * fm_cosf(k);
        s0 = -fm_sinf(k);
        s1 = 0.0f;
        for (x = 0; x <= n; x++) {
            float q = s1 * s1 * wn;
            sg.y[x] += s1 * sw;
            sg.e[x] += q;
            sg.c[x] += q * col;
            s2 = c2 * s1 - s0;
            s0 = s1;
            s1 = s2;
        }
    }
    {                                            /* down to nothing at the bridge, even while it slides */
        int n = (int)w, i;
        for (i = 0; i < 10 && n - i >= 0; i++) {
            float t = (float)i * 0.1f;
            sg.y[n - i] *= t;
            sg.e[n - i] *= t;
        }
    }
}

static void draw_string(int32_t cy, int32_t r)   /* into the canvas, its rows from -cv_oy on */
{
    static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    const pal_t *p = &PAL[proj.style % NSTYLES];
    int32_t n = (int32_t)string_w(), x, top = -cv_oy, bot = top + cv_y1, sc = (127 << 8) / r;
    uint16_t dim = mix(K_BG, RGB(p->lo[0], p->lo[1], p->lo[2]), 7), core;
    cv_rect(ST_X0 + n, cy, ST_W - n, 1, dim);    /* the rest of it, past the bridge */
    for (x = 0; x <= n; x++) {
        float e = fm_sqrtf(sg.e[x]), m = sg.e[x] > 1e-3f ? fm_clampf(sg.c[x] / sg.e[x], 0.0f, 1.0f) : 0.0f, y = sg.y[x], sl;
        float yn = sg.y[x < n ? x + 1 : x], yp = sg.y[x ? x - 1 : x], th;
        float end = fm_minf((float)(x < n - x ? x : n - x) * 0.06f, 1.0f);      /* (dim towards both ends) */
        int32_t g = (int32_t)((36.0f + fm_minf(e * 19.0f, 170.0f)) * (0.25f + 0.75f * end)), fl = (int32_t)fm_minf(e * 15.0f, 120.0f);
        int32_t yi, j, j0, j1;
        int32_t cr = p->lo[0] + (int32_t)((float)(p->hi[0] - p->lo[0]) * m), cg = p->lo[1] + (int32_t)((float)(p->hi[1] - p->lo[1]) * m),
                cb = p->lo[2] + (int32_t)((float)(p->hi[2] - p->lo[2]) * m);
        int32_t ie = (int32_t)(65536.0f / (e * e * 1.7f + 1.0f)), px = ST_X0 + x;
        const uint8_t *by = BAYER[px & 3];
        uint16_t *q;
        y = fm_clampf(y, (float)(6 - r), (float)(r - 6));
        yi = (int32_t)fm_floorf(y + 0.5f);
        j0 = cy - r < top ? top : cy - r;
        j1 = cy + r >= bot ? bot - 1 : cy + r;
        q = &cv_px[(uint32_t)(j0 + cv_oy) * cv_w + (uint32_t)px];
        for (j = j0; j <= j1; j++, q += cv_w) {  /* the light round it, and the loops it swings through */
            int32_t dy = j - cy, d = dy - yi, v, i, d8, cr8, cg8, cb8;
            d = d < 0 ? -d : d;
            i = d * sc >> 8;
            v = i < 128 ? sg.fall[i] * g >> 8 : 0;
            i = 65536 - dy * dy * ie;
            if (i > 0)
                v += fl * (i >> 8) >> 8;
            if (v < 3)
                continue;
            v = v > 255 ? 255 : v;
            d8 = by[j & 3];
            cr8 = (cr * v >> 8) + 8 + (d8 >> 1);
            cg8 = (cg * v >> 8) + 8 + (d8 >> 2);
            cb8 = (cb * v >> 8) + 8 + (d8 >> 1);
            cr8 = cr8 > 255 ? 255 : cr8, cg8 = cg8 > 255 ? 255 : cg8, cb8 = cb8 > 255 ? 255 : cb8;
            *q = swap16((uint32_t)((cr8 >> 3) << 11 | (cg8 >> 2) << 5 | cb8 >> 3));
        }
        sl = (yn - yp) * 0.5f;                   /* the string itself */
        th = fm_sqrtf(1.0f + sl * sl) * (0.9f + fm_minf(e * 0.045f, 0.5f));
        core = mix(RGB(cr, cg, cb), RGB(255, 250, 240), 6 + (int)fm_minf(e * 0.8f, 8.0f));
        for (j = (int32_t)fm_floorf(y - th - 0.5f); j <= (int32_t)(y + th + 1.5f); j++)
            px_blend(px, cy + j, core, (uint32_t)(fm_clampf(th + 0.5f - fm_fabsf((float)j - y), 0.0f, 1.0f) * 16.0f));
    }
    core = RGB(p->hi[0], p->hi[1], p->hi[2]);
    cv_rect(ST_X0 - 2, cy - 7, 2, 15, mix(K_BG, core, 9));       /* the fixed end, the bridge */
    cv_rect(ST_X0 + n + 1, cy - 7, 2, 15, mix(K_BG, core, 12));
}

static void note_text(float hz, char *b, int gap)   /* "F2" ("F 2" for the screen reader) */
{
    int n = en_note_of(hz);
    b = cat_s(b, EN_NOTE_NAME[(n % 12 + 12) % 12]);
    if (gap)
        b = cat_s(b, " ");
    cat_u(b, (uint32_t)(n / 12 - 1 < 0 ? 0 : n / 12 - 1));
}
static void next_text(char *b, int reader)       /* when the note moves */
{
    if (en_scene == SC_TURN && en_fnext > 0.0f) {
        b = cat_s(b, "Moving to ");
        note_text(en_fnext, b, reader);
    } else if (en_hold_on) {
        cat_s(b, "Holding this note");
    } else if (!en_left_s) {
        cat_s(b, "Next note soon");
    } else {
        uint32_t m = (en_left_s + 59u) / 60u;
        b = cat_u(cat_s(b, "Next note in "), m);
        cat_s(b, reader ? m == 1u ? " minute" : " minutes" : " min");
    }
}

static void draw_numbers(void)
{
    const pal_t *p = &PAL[proj.style % NSTYLES];
    int h;
    for (h = 1; h <= 16; h++) {
        char t[4];
        float a = fm_clampf(EN_AMP[h] * 1.6f + (h == 1 ? en_level : 0.0f), 0.0f, 1.0f), m = fm_log2f((float)h) * 0.25f;
        uint16_t c = RGB(p->lo[0] + (int)((float)(p->hi[0] - p->lo[0]) * m), p->lo[1] + (int)((float)(p->hi[1] - p->lo[1]) * m),
                         p->lo[2] + (int)((float)(p->hi[2] - p->lo[2]) * m));
        int32_t cx = ST_X0 - 3 + (h * 2 - 1) * 226 / 32;
        cat_u(t, (uint32_t)h);
        text_c(cx, 105, &FONT_T, t, a < 0.06f ? K_LINE : mix(K_LINE, mix(c, K_TEXT, 5), 3 + (int)(a * 13.0f)));
    }
}

static void draw_caption(void)
{
    char t[32];
    note_text(en_scene == SC_TURN ? en_fb : en_f0, t, 0);
    cv_text(ST_X0 - 2, 121, &FONT_B, t, accent());
    if (!en_playing)
        cat_s(t, "Paused");
    else
        next_text(t, 0);
    cv_text(231 - text_w(&FONT_S, t), 122, &FONT_S, t, K_DIM);
}

/* nothing touched for FULL_AFTER: the string takes the whole screen */
#define FULL_AFTER 30000u
static int ui_full(void)
{
    uint32_t now = plat_ms();
    return !ui.help && ui.arrived && now - ui.act_t > FULL_AFTER && now - ui.turn_t > FULL_AFTER && now >= ui.msg_until;
}
static void draw_full(void)                      /* in two halves of the same moment */
{
    int k;
    string_tick(2.0f);
    for (k = 0; k < 2; k++) {
        cv_begin(240, 120, K_BG);
        cv_oy = -120 * k;
        draw_string(120, 92);
        cv_blit(0, (uint32_t)(120 * k));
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
    case B_HOME: L("THE NOTE"); L("PACE, TUNES, TONE, BREATH"); L("FROM THE MIX: BACK"); break;
    case B_ENV: L("THE SOUND"); L("BEATS, BUZZ, FIFTH, AIR"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, LENGTH, PITCH,"); L(" LIGHTS"); break;
    case B_FX: L("THE MIX"); L("GROUND, OVERTONES,"); L(" SHIMMER, ROOM"); L("HOME: BACK"); break;
    case B_EDIT: L("ON TO THE NEXT NOTE NOW"); break;
    case B_REC: L("HOLD: STAY ON THIS NOTE"); L("AGAIN: LET IT MOVE ON"); break;
    case B_OCTDN: L("ALL OF IT AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("ALL OF IT AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PRESET"); L("KEEP HOLDING: RESETS"); L(" THIS PRESET"); break;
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
    h = hash(hash(2166136261u, en_now_ms / 50u), proj.style | (uint32_t)en_playing << 8);
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, K_BG);
    string_tick(1.25f);
    draw_string(ST_CY, ST_R);
    draw_numbers();
    draw_caption();
    cv_blit(0, MAIN_Y);
}

/* the knob strip (X0X's): a rule with the page's name and its dots; a cell a knob: name, ring (or pips), value */
static void draw_knobs(void)
{
    uint32_t h = hash(2166136261u, ui.view | (uint32_t)ui.touched << 8), i;
    int now_touch = plat_ms() < ui.touch_until;
    for (i = 0; i < 4; i++)
        h = hash(h, (uint32_t)knob_get(VIEW_KNOB[ui.view][i]));
    h = hash(h, (uint32_t)now_touch | (uint32_t)proj.style << 1);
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
        uint16_t bg = hot ? K_PANEL : K_BG, fill = hot ? K_ACC : mix(K_ACC, K_BG, 3);
        if (k == K_NONE)
            continue;
        if (i)
            cv_rect(x, 16, 1, 46, K_LINE);
        if (hot)
            cv_round(x + 3, 11, 54, 57, 6, K_PANEL);
        knob_range(k, &lo, &hi);
        v = knob_get(k);
        caps(t, KNOB_LABEL[ui.view][i], sizeof t);
        text_c(cx, text_w(&FONT_XS, t) > 52 ? 14 : 12, text_w(&FONT_XS, t) > 52 ? &FONT_T : &FONT_XS, t, hot ? K_TEXT : K_DIM);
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

/* the lights: the page's button, PLAY, REC while holding; on the keys, the overtones sounding */
static void leds(void)
{
    uint32_t b = 0, k = 0, i;
    b |= 1u << VIEW_BTN[ui.view];
    if (en_playing)
        b |= 1u << B_PLAY;
    if (en_hold_on)
        b |= 1u << B_REC;
    if (proj.leds)
        for (i = 0; i < NKEYS; i++) {
            int h = key_h((int)i);
            if (EN_AMP[h] > 0.16f || (h == 1 && en_playing))
                k |= 1u << i;
        }
    plat_glow(proj.leds == 1);
    plat_leds(b, k | ui.keys);
}

/* AUTOSAVE (the flash wears, and a write can glitch the sound): the settings once the knobs have rested 10 s, at
 * most every 5 minutes, while the note is alone or resting; after half an hour of waiting, wherever it is. SAVE saves
 * at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WAIT 1800000u
static void autosave(void)
{
    uint32_t now = plat_ms(), since = now - ui.saved_t;
    int quiet = !en_playing || en_scene == SC_STILL || since >= AUTOSAVE_WAIT;
    if (!ui.dirty || !quiet || ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_REST || since < AUTOSAVE_SETTINGS)
        return;
    if (project_save() == 0)
        ui.dirty = 0;
    ui.saved_t = now;                            /* (a failed save waits its turn too) */
}

/* ------------------------------------------------------ screen reader --- */
/* The screen as text for a screen reader (announce.c; fm1-reader): a page once it settles, with its knobs; a
 * knob as it turns; a help card as it comes up; each new note the ground moves to; playing and paused; what a button
 * did (say). WHERE is the whole screen in two: the page and the header, then the note and when it moves. */
static struct {
    uint8_t view, help, started;
    int16_t val[4];
    uint32_t ground;
} sp;
static char sp_buf[ANN_MAX + 1];
static uint32_t sp_n;

static void sp_cat(const char *s)
{
    while (*s && sp_n < ANN_MAX)
        sp_buf[sp_n++] = *s++;
    sp_buf[sp_n] = 0;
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
    if (en_hold_on)
        sp_cat(", holding");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}
static void sp_ground(void)                      /* "The note is F 2" */
{
    char t[12];
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("The note is ");
    note_text(en_f0, t, 1);
    sp_cat(t);
}
static void sp_record(void)                      /* WHERE's second part: the note, and when it moves */
{
    char t[40];
    sp_ground();
    sp_cat(". ");
    next_text(t, 1);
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
    sp.ground = en_ground_no;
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
    if (en_ground_no != sp.ground) {             /* the ground has moved: queued */
        sp.ground = en_ground_no;
        sp_ground();
        ann_say(sp_buf, 0, 0);
    }
}

#ifdef PLAT_HOST
/* every page, knob value, help card, title and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"}, {"NEXT NOTE", 0},
                                         {"PAUSED", 0}, {"PLAYING", 0}, {"HOLD", "ON"}, {"HOLD", "OFF"},
                                         {"SAVED", 0}, {"OCTAVE", "-1"}, {"OCTAVE", "0"}, {"OCTAVE", "+1"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}, {"OCTAVE", "LOWEST"}, {"OCTAVE", "HIGHEST"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    float keep_f = en_f0, keep_n = en_fnext;
    uint32_t keep_left = en_left_s;
    uint8_t keep_hold = en_hold_on, keep_sc = en_scene;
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
    for (x = 0; x < 48; x++) {                   /* WHERE: every note, playing, paused, unsaved, holding, moving */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_hold_on = (uint8_t)(x % 8 == 5);
        en_scene = (uint8_t)(x % 8 == 3 ? SC_TURN : SC_STILL);
        en_f0 = 440.0f * fm_exp2f((float)(x - 48) * (1.0f / 12.0f));
        en_fnext = 440.0f * fm_exp2f((float)(x - 43) * (1.0f / 12.0f));
        en_left_s = (uint32_t)(x * 47);
        proj.style = (uint8_t)(x * 3 % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
        sp_ground();
        sp_print("TRACK", sp_buf);
    }
    proj = keep;
    en_f0 = keep_f;
    en_fnext = keep_n;
    en_left_s = keep_left;
    en_scene = keep_sc;
    en_hold_on = keep_hold;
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
        h = en_rand(0x4C4E4731u, proj.starts + 1u);
    h = en_rand(h ^ plat_master() << 12 ^ (uint32_t)plat_battery_raw(), ui.frame);
    if (ui.frame < ARRIVE_FRAMES)
        return;
    ui.arrived = 1;
    proj.starts++;                               /* (kept with the next save) */
#ifdef PLAT_HOST
    if (seed_host)
        h = seed_host;
#endif
    en_start(h, 1);
    en_play(1);
}

void ui_frame(void)
{
    arrive();
    input();
    autosave();
    if (ui_full()) {
        ui.full = 1;
        if (ui.frame % 3u == 0)
            draw_full();
    } else {
        if (ui.full)                             /* back: everything drawn again */
            ui.sig[0] = ui.sig[1] = ui.sig[2] = 0;
        ui.full = 0;
        draw_header();
        draw_main();
        draw_knobs();
    }
    leds();
    speak();
    ann_tick(plat_ms());
    ui.frame++;
}

void ui_input_only(void) { input(); }

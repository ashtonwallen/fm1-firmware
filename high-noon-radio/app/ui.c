/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * HIGH NOON RADIO: ashtonwallen, 2026 */
/* HIGH NOON RADIO's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the next tune
 *   ARP            on to the tune's next part        REC    HOLD: this part goes round until it is let go
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Players (how many ever come in)
 *   HOME ENV GLO   the pages: Tune, Sound, Setup     FX     Mix (SELECT steps through all four)
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           play along: the guitar, the whistle, the trumpet or the bells
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  its first settings */
#include "fastmath.h"

enum { V_TUNE, V_SOUND, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Tune", "Sound", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_PLAYERS, P_TREM, P_SPRING},
    {P_TONE, P_ECHO, P_HALL, P_AGE},
    {P_WIDTH, P_LENGTH, P_KEYS, K_LEDS},
    {P_LEAD, P_GUITARS, P_BAND, P_DRUMS},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Players", "Tremolo", "Spring"},
    {"Tone", "Echo", "Hall", "Age"},
    {"Width", "Length", "Keys", "Lights"},
    {"Lead", "Guitars", "Band", "Drums"},
};

/* the screen's colours: black bars, cream words, and each preset's own colour for the rest */
static uint16_t accent(void);
#define K_BG RGB(16, 12, 8)
#define K_PANEL RGB(46, 38, 34)
#define K_LINE RGB(68, 57, 50)
#define K_DIM RGB(176, 161, 146)
#define K_TEXT RGB(252, 241, 222)
#define K_ACC accent()
#define K_LOW RGB(255, 84, 64)                  /* the battery at one bar or none */

#define NLIGHT 8                               /* the last notes, as lights along the wires */
typedef struct {
    float x;
    uint8_t wire, big;
} light_t;
static struct {
    uint8_t view, arrived;
    uint32_t btn, keys, btn_used;
    uint32_t enc_t[NE];
    uint8_t enc_run[NE];
    uint32_t down_t[NB];
    uint32_t turn_t;
    uint8_t help;                      /* a button's card is up: the button + 1 */
    uint8_t reset_done;
    uint8_t dirty;                     /* the settings changed since the last save */
    uint32_t act_t, saved_t;           /* the last touch, the last save */
    uint32_t saved_track;              /* the tune the last save kept */
    char msg[2][28];
    uint32_t msg_until;
    int8_t touched;
    uint32_t touch_until;
    uint32_t frame;
    uint32_t sig[3];
    uint32_t keys_on;                  /* the keys sounding (played along), as MIDI notes, key bit */
    /* the picture */
    uint32_t draw_t, phrase, track, bell_t;      /* what it was cut to; when a bell last rang */
    float hv[NHITS], go, shift, down, choir, dust, swing, swing_v;   /* the land gone by, the sun's way down, the bell */
    light_t light[NLIGHT];
    uint8_t hits[NHITS], light_i, shot, flip;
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
static void start_playing(void)
{
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
}
static void set_style(int i)                    /* the preset playing kept as it is; preset i as it was left */
{
    project_style(i);
    project_apply();
    en_hold(0);
    en_skip();                                   /* on to a new tune */
    start_playing();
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
        en_hold(0);
        en_skip();
        say("NEXT TUNE", 0);
        start_playing();
        break;
    case B_ARP:
        en_hold(0);
        en_on();
        say("NEXT PART", 0);
        start_playing();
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
            ui.saved_track = en_track_no;
            say("SAVED", 0);
        } else {
            warn("NOT SAVED", "FLASH ERROR");
        }
        break;
    default: break;
    }
}

/* MIDI in (USB and the TRS jack): notes play along */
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: Players, from any page */
        char t[12];
        turn(EN_ALGO, P_PLAYERS, e);
        en_param_text(P_PLAYERS, proj.par[P_PLAYERS], t);
        if (ui.view == V_TUNE) {
            ui.touched = 1;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("PLAYERS", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_style(proj.style + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                       /* held: the preset back to its first settings (not saved) */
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
/* three bands: the header (28 px), the picture (144), the knobs (68) */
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


/* the header: the preset in a tag; on the right the battery, unsaved, the tempo, HOLD while it is on */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_bpm << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)en_hold_on << 17 | (uint32_t)ui.dirty << 18 |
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
        x -= text_w(&FONT_XS, "BPM");
        cv_text(x, 8, &FONT_XS, "BPM", K_DIM);
        x -= text_w(&FONT_S, t) + 3;
        cv_text(x, 6, &FONT_S, t, en_playing ? K_TEXT : K_DIM);
        if (!en_playing) {                       /* resting: two bars */
            x -= 14;
            cv_rect(x, 9, 3, 10, K_DIM);
            cv_rect(x + 5, 9, 3, 10, K_DIM);
        }
        if (en_hold_on) {
            x -= text_w(&FONT_XS, "HOLD") + 15;
            cv_round(x, 7, text_w(&FONT_XS, "HOLD") + 8, 15, 5, K_TEXT);
            cv_text(x + 4, 7, &FONT_XS, "HOLD", K_BG);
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

/* ---- the picture: a wide landscape between two black bars, in a poster's flat colours: the sky in four bands, the sun,
 * the mesas, the ground and a telegraph line. It cuts to another framing with each phrase of the tune (en_phrase). The
 * sun stands high as a tune begins and sets with its ending. The notes of the tune run along the wires as lights, the
 * choir widens the ring round the sun, the drums raise dust far off, a bell swings when one is rung. Flat colours and
 * spans, so it costs little. Over the bars: the tune's title and time, its part, who plays the tune, its key; along the
 * bottom its parts */
#define SC_H 131                                 /* the picture and its bars; under it the strip of parts */
#define SY 19                                    /* the landscape: its first row, its height */
#define SH 93
typedef struct {
    uint32_t sky[4], ring, sun;                  /* the sky from the top down, the ring round the sun, the sun */
    uint32_t lit, shade, ground, near_, acc;     /* the mesas' two sides, the ground, what stands close, the screen's accent */
} look_t;
static const look_t LOOK[NSTYLES] = {
    {{0xB8321E, 0xD9501F, 0xEF7B22, 0xF8AE3A}, 0xFBCB5A, 0xFFF1C4, 0x8E2A22, 0x5A1A20, 0xC8642A, 0x1E0D12, 0xFFA43C},   /* Borrowed Horse */
    {{0xD8C48E, 0xE6D49C, 0xF1E2B0, 0xFAF0CC}, 0xFFF8DE, 0xFFFFFF, 0xC08A48, 0x8A5A34, 0xDDBB7C, 0x2B1B14, 0xF0D080},   /* Squint */
    {{0x5E4A78, 0x86618E, 0xB9819E, 0xE4ABA8}, 0xF2C7B4, 0xFFF0DC, 0x6E4A70, 0x473158, 0x94708A, 0x1D1426, 0xE8AEB6},   /* Widow's Lace */
    {{0x2A9AA0, 0x55B4AA, 0x92CDB0, 0xD3E3B4}, 0xF6E08A, 0xFFF29C, 0xE07A38, 0xAA4E2C, 0xEBB766, 0x1C2A2E, 0xFFB84A},   /* Nobody's Mule */
    {{0x4C86B4, 0x7BA8C4, 0xB2CBCB, 0xEFE3C4}, 0xF7B79A, 0xE8503C, 0xD88A72, 0xA45C58, 0xE6C79A, 0x1F2233, 0xF58A6C},   /* Sunday Boots */
    {{0xD69A1E, 0xE6B02C, 0xF2C74A, 0xF9DE7E}, 0xFFEDA6, 0xFFFBE2, 0x2F4470, 0x1D2B50, 0xC48A2A, 0x111528, 0xF7C63C},   /* Tin Bugle */
    {{0x0F3A44, 0x1C5558, 0x3B7A70, 0x86A98A}, 0xB6C79A, 0xF3F0CE, 0x27504C, 0x173538, 0x456E5C, 0x081A20, 0x9ED0A4},   /* Telegraph Hum */
    {{0x241C4E, 0x44296A, 0x7C3B74, 0xCF6A5C}, 0xEE9A62, 0xFFE0A0, 0x43295E, 0x2A1B44, 0x6B3A5E, 0x0E0A20, 0xF0A060},   /* Goat at Vespers */
    {{0x6F7A3A, 0x98963E, 0xC2AE4A, 0xE5CC72}, 0xF2DE94, 0xFFF6CE, 0xA6502A, 0x733420, 0xB58A3C, 0x20190F, 0xE0BE50},   /* Poncho Weather */
    {{0xC01C3C, 0xE03446, 0xF2604A, 0xFB9A50}, 0xFFC84A, 0xFFEC5C, 0x7A1448, 0x4C0E36, 0xE24A3A, 0x1B0716, 0xFFC23E},   /* Dynamite Picnic */
    {{0x6A2E22, 0x93472C, 0xBE6C3E, 0xE2A068}, 0xEFC08A, 0xFBEBCE, 0x5A3A36, 0x3A2426, 0x8E5638, 0x160E0E, 0xEDA566},   /* Boxcar Sermon */
    {{0x8AA08A, 0xAEB894, 0xCECB9C, 0xE9DDB0}, 0xF3E9C4, 0xFFFBEA, 0x9A7A4E, 0x6A5238, 0xC2AA74, 0x23201A, 0xCCCB88},   /* Buzzard Manners */
    {{0x1E2A66, 0x53407E, 0xA0577E, 0xEF8E74}, 0xF8B884, 0xFFE6B8, 0x5A2C5E, 0x361C46, 0x8A4668, 0x0E0D26, 0xF7A07E},   /* Long Credits */
};
static uint16_t rgb(uint32_t c) { return RGB(c >> 16 & 255u, c >> 8 & 255u, c & 255u); }
static uint16_t accent(void) { return rgb(LOOK[en_style_look(proj.style)].acc); }

/* the framings */
enum { F_WIDE, F_SUN, F_MESA, F_ROAD, F_CANYON, F_WIRES, F_BELL, NSHOT };
#define FB(f) (1u << (f))
static const uint8_t SHOTS[KD_N] = {             /* the ones that suit each kind of tune */
    FB(F_WIDE) | FB(F_SUN) | FB(F_MESA) | FB(F_ROAD) | FB(F_WIRES),      /* a ride */
    FB(F_WIDE) | FB(F_MESA) | FB(F_ROAD) | FB(F_WIRES),                  /* a march */
    FB(F_SUN) | FB(F_MESA) | FB(F_CANYON) | FB(F_WIRES),                 /* a standoff */
    FB(F_WIDE) | FB(F_SUN) | FB(F_MESA) | FB(F_CANYON),                  /* a lament */
    FB(F_WIDE) | FB(F_SUN) | FB(F_WIRES) | FB(F_CANYON),                 /* a waltz */
    FB(F_WIDE) | FB(F_MESA) | FB(F_ROAD) | FB(F_WIRES),                  /* a trot */
};
static const uint8_t PACE[KD_N] = {30, 18, 3, 4, 7, 12};   /* how fast the land goes by, in pixels a second */
static void cut(void)
{
    uint32_t h = en_track_rand(en_track_no * 31u + 7u, en_phrase), set = SHOTS[en_kind % KD_N], i, n = 0;
    uint8_t list[NSHOT];
    if (ui.bell_t && plat_ms() - ui.bell_t < 14000u)
        set |= FB(F_BELL);
    set &= ~FB(ui.shot);
    for (i = 0; i < NSHOT; i++)
        if (set >> i & 1u)
            list[n++] = (uint8_t)i;
    ui.shot = en_phrase <= 1u || en_section == S_LAST ? F_WIDE : list[(h >> 8) % n];   /* it opens and closes on the wide one */
    ui.flip = (uint8_t)(h >> 20 & 1u);
    ui.shift = (float)(h & 255u);
}

static void scene_tick(float dt)
{
    static const float FALL[NHITS] = {5.0f, 7.0f, 1.2f, 6.0f, 3.0f, 4.0f, 0.8f, 3.0f, 9.0f, 5.0f};
    float e = fm_minf(dt * 4.0f, 1.0f), down;
    int i;
    if (en_phrase != ui.phrase || en_track_no != ui.track) {
        ui.phrase = en_phrase;
        ui.track = en_track_no;
        cut();
    }
    for (i = 0; i < NHITS; i++) {
        uint8_t n = en_hits[i];
        ui.hv[i] *= fm_maxf(1.0f - dt * FALL[i], 0.0f);
        if (n != ui.hits[i]) {
            ui.hv[i] += (1.0f - ui.hv[i]) * 0.8f;
            ui.hits[i] = n;
            if (i == HIT_LEAD || i == HIT_RIFF) {   /* a light for the note, along a wire */
                light_t *g = &ui.light[ui.light_i = (uint8_t)((ui.light_i + 1u) % NLIGHT)];
                g->x = -4.0f;
                g->wire = i == HIT_RIFF ? 2u : (uint8_t)(ui.light_i & 1u);
                g->big = i == HIT_LEAD;
            } else if (i == HIT_BELL) {
                ui.bell_t = plat_ms() | 1u;
                ui.swing_v += ui.swing_v < 0.0f ? -2.4f : 2.4f;
            }
        }
    }
    for (i = 0; i < NLIGHT; i++)
        if (ui.light[i].x < 300.0f)
            ui.light[i].x += dt * 130.0f;
    ui.swing_v -= (ui.swing * 26.0f + ui.swing_v * 0.55f) * dt;   /* the bell, a pendulum */
    ui.swing = fm_clampf(ui.swing + ui.swing_v * dt, -0.7f, 0.7f);
    ui.choir += (fm_maxf(en_choir, en_strings * 0.6f) - ui.choir) * e;
    ui.dust += ((en_phase == PH_BODY ? ui.hv[HIT_SNARE] : 0.0f) - ui.dust) * fm_minf(dt * 1.5f, 1.0f);
    down = en_phase == PH_BODY ? (float)en_pos * (0.92f / 65535.0f) : 1.0f;   /* (the tune's way through, and the sun's) */
    if (en_track_ms < 400u && en_phase == PH_BODY)
        ui.down = down;
    ui.down += (down - ui.down) * fm_minf(dt * 0.8f, 1.0f);
    if (en_playing) {
        ui.go += dt * (float)PACE[en_kind % KD_N];
        if (ui.go > 61440.0f)
            ui.go -= 61440.0f;
    }
}

static void hspan(int32_t y, int32_t x0, int32_t x1, uint16_t c)   /* a row of the landscape from x0 up to x1 */
{
    uint16_t *p, v = (uint16_t)swap16(c);
    if (y < 0 || y >= SH)
        return;
    x0 = x0 < 0 ? 0 : x0;
    x1 = x1 > 240 ? 240 : x1;
    for (p = &cv_px[(uint32_t)(SY + y) * cv_w + (uint32_t)x0]; x0 < x1; x0++)
        *p++ = v;
}
static void vspan(int32_t x, int32_t y0, int32_t y1, uint16_t c)
{
    uint16_t *p, v = (uint16_t)swap16(c);
    if (x < 0 || x >= 240)
        return;
    y0 = y0 < 0 ? 0 : y0;
    y1 = y1 > SH ? SH : y1;
    for (p = &cv_px[(uint32_t)(SY + y0) * cv_w + (uint32_t)x]; y0 < y1; y0++, p += cv_w)
        *p = v;
}
static void box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    for (; h > 0; h--, y++)
        hspan(y, x, x + w, c);
}
static void dot(float x, float y, uint16_t c, float a)   /* a pixel between two rows */
{
    int32_t iy = (int32_t)fm_floorf(y), ix = (int32_t)x;
    float f = y - (float)iy;
    if (iy >= 0 && iy < SH)
        px_blend(ix, SY + iy, c, (uint32_t)((1.0f - f) * a * 16.0f));
    if (iy >= -1 && iy < SH - 1)
        px_blend(ix, SY + iy + 1, c, (uint32_t)(f * a * 16.0f));
}
static void ball(float cx, float cy, float r, uint16_t c)   /* a disc, its edge softened */
{
    int32_t y, y0 = (int32_t)fm_floorf(cy - r), y1 = (int32_t)(cy + r) + 1;
    for (y = y0 < 0 ? 0 : y0; y < y1 && y < SH; y++) {
        float d = (float)y + 0.5f - cy, w = r * r - d * d, a, b;
        int32_t ia, ib;
        if (w <= 0.0f)
            continue;
        w = fm_sqrtf(w);
        a = cx - w, b = cx + w;
        ia = (int32_t)fm_floorf(a) + 1, ib = (int32_t)fm_floorf(b);
        hspan(y, ia, ib, c);
        px_blend(ia - 1, SY + y, c, (uint32_t)(((float)ia - a) * 16.0f));
        px_blend(ib, SY + y, c, (uint32_t)((b - (float)ib) * 16.0f));
    }
}

static void sky(const look_t *k, int32_t hz)     /* four flat bands, each printed into the next through a screen of dots */
{
    static const uint8_t BAY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    int32_t y, x;
    uint16_t c[5];
    for (x = 0; x < 4; x++)
        c[x] = rgb(k->sky[x]);
    c[4] = c[3];
    for (y = 0; y < hz && y < SH; y++) {
        int32_t v = y * 64 / hz, b = v >> 4, f = (v & 15) - 9;
        if (f <= 0) {
            hspan(y, 0, 240, c[b]);
        } else {
            uint16_t *p = &cv_px[(uint32_t)(SY + y) * cv_w], a = (uint16_t)swap16(c[b]), n = (uint16_t)swap16(c[b + 1]);
            const uint8_t *q = BAY[y & 3];
            for (x = 0; x < 240; x++)
                *p++ = q[x & 3] < f * 2 + 1 ? n : a;
        }
    }
}
static void sun(const look_t *k, float x, float y, float r)
{
    ball(x, y, r + 3.0f + r * (0.10f + 0.34f * ui.choir), rgb(k->ring));
    ball(x, y, r, rgb(k->sun));
}
static void rays(const look_t *k, float x, float y, int32_t hz)   /* wide beams from the sun, turning slowly */
{
    float s[9], w[9], a0 = ui.go * 0.0016f + ui.choir * 0.1f;
    uint16_t c = mix(rgb(k->sky[2]), rgb(k->ring), 7);
    int i;
    int32_t r;
    a0 -= fm_floorf(a0 * 9.0f) * (1.0f / 9.0f);
    for (i = 0; i < 9; i++) {                    /* how far across it goes for each row up, at its two sides */
        float t = ((float)i + a0 * 9.0f) * (FM_PI / 9.0f) * 0.94f + 0.12f;
        s[i] = fm_cosf(t) / fm_maxf(fm_sinf(t), 0.03f);
        t += 0.14f;
        w[i] = fm_cosf(t) / fm_maxf(fm_sinf(t), 0.03f);
    }
    for (r = 0; r < hz; r++) {
        float up = y - (float)r;
        if (up <= 0.0f)
            break;
        for (i = 0; i < 9; i++)
            hspan(r, (int32_t)(x + w[i] * up), (int32_t)(x + s[i] * up), c);
    }
}

/* a mesa: its middle, half its top's width, its height, how far its foot of fallen rock spreads */
typedef struct {
    int16_t x;
    uint8_t w, h, sp;
} mesa_t;
static void mesas(const look_t *k, const mesa_t *m, int n, float off, float wrap, int32_t hz, int far_)
{
    uint16_t lit = rgb(k->lit), sh = rgb(k->shade), back = rgb(k->sky[3]);
    int32_t x, i;
    if (far_) {
        lit = mix(lit, back, 6);
        sh = mix(sh, back, 6);
    }
    for (i = 0; i < n; i++) {
        float mx = (float)m[i].x - off;
        int32_t cx, w = m[i].w, h = m[i].h, sp = m[i].sp, foot = h * 2 / 5;
        mx -= fm_floorf((mx + 120.0f) / wrap) * wrap;
        cx = (int32_t)fm_floorf(mx);
        for (x = cx - w - sp; x <= cx + w + sp; x++) {
            int32_t d = x - cx, a = d < 0 ? -d : d;
            uint32_t hh = ((uint32_t)(a * 7 + i * 13) * 2654435761u) >> 28;
            if (x < 0 || x >= 240)
                continue;
            if (a <= w) {                        /* the cliff, with a step at its edges, cracks down its face */
                int32_t t = h - (a > w - 3 ? h / 6 : a > w - 6 ? h / 12 : 0), e = w / 3 + (int32_t)(hh & 1u);
                vspan(x, hz - t, hz - foot, d > e || (hh == 3u && !far_) ? sh : lit);
                vspan(x, hz - foot, hz, d > e + foot / 2 ? sh : mix(lit, rgb(k->ground), 5));
            } else {
                int32_t t = foot * (w + sp - a) / (sp ? sp : 1);
                vspan(x, hz - t, hz, d > 0 ? sh : mix(lit, rgb(k->ground), 5));
            }
        }
    }
}
static void ground(const look_t *k, int32_t hz, float speed)   /* the plain, its scrub going by */
{
    uint16_t g = rgb(k->ground), d = mix(g, rgb(k->near_), 7), l = mix(g, rgb(k->ring), 4);
    int32_t y, i;
    for (y = hz; y < SH; y++)
        hspan(y, 0, 240, y == hz ? l : g);
    for (i = 0; i < 16; i++) {
        uint32_t h = (uint32_t)(i * 37 + 11) * 2654435761u;
        float z = (float)(i + 1) * (1.0f / 16.0f), x;
        int32_t sx, w = 2 + (int32_t)(z * 7.0f);
        y = hz + 2 + (int32_t)(z * z * (float)(SH - hz));
        x = (float)(h >> 20 & 255u) * 1.1f - ui.go * speed * (0.15f + 0.85f * z * z);
        x -= fm_floorf(x * (1.0f / 280.0f)) * 280.0f;
        sx = (int32_t)x - 20;
        hspan(y, sx, sx + w, d);
        if (z > 0.45f) {
            hspan(y - 1, sx + 1, sx + w - 1, d);
            hspan(y - 2, sx + w / 3, sx + w / 3 + 1 + w / 4, d);
        }
    }
}
static void dust(const look_t *k, int32_t hz)    /* something coming, far off: as big as the drums are loud */
{
    float x = ui.flip ? 210.0f - en_phrase_pos * 60.0f : 30.0f + en_phrase_pos * 60.0f, s = ui.flip ? 1.0f : -1.0f;
    uint16_t c = mix(rgb(k->ground), rgb(k->ring), 8);
    int i;
    if (ui.dust < 0.04f)
        return;
    for (i = 0; i < 5; i++)
        ball(x + s * (float)i * 5.0f, (float)hz + 1.0f - ui.dust * (float)i * 1.2f, 1.0f + ui.dust * (3.0f + 1.6f * (float)i), c);
}

/* the telegraph line from the side: poles `gap` apart with two arms, three wires hanging between them */
static float wire_y(float x, float gap, int w, float top)   /* how high a wire is, x from a pole */
{
    float u = x / gap, sh = w == 2 ? ui.hv[HIT_RIFF] : ui.hv[HIT_LEAD];
    u -= fm_floorf(u);
    return top + (w == 0 ? 2.0f : w == 1 ? 5.0f : 12.0f) + u * (1.0f - u) * gap * (w == 2 ? 0.42f : 0.34f) +
           (w == 2 ? 1.4f : 0.9f) * sh * fm_sinf(u * FM_PI) * (ui.frame & 4u ? 1.0f : -1.0f);
}
static void line_side(const look_t *k, float gap, float top, float speed, int thick)
{
    uint16_t c = rgb(k->near_), l = rgb(k->sun);
    float off = ui.go * speed + ui.shift, x;
    int32_t i, w, n = (int32_t)(240.0f / gap) + 2;
    off -= fm_floorf(off / gap) * gap;
    for (w = 0; w < 3; w++)
        for (i = 0; i < 240; i++)
            dot((float)i, wire_y((float)i + off, gap, (int)w, top), c, 0.9f);
    for (i = 0; i < n; i++) {
        int32_t px = (int32_t)((float)i * gap - off), ty = (int32_t)top, a = thick * 5;
        box(px - thick / 2, ty - 3, thick, SH, c);
        box(px - a, ty + 1, a * 2 + 1, thick > 3 ? 3 : 2, c);
        box(px - a + 2, ty + 11, a * 2 - 3, thick > 3 ? 3 : 2, c);
        box(px - a, ty - 1, 2, 2, c);
        box(px + a - 1, ty - 1, 2, 2, c);
    }
    for (i = 0; i < NLIGHT; i++) {               /* the notes */
        x = ui.light[i].x;
        if (x > -4.0f && x < 244.0f)
            ball(x, wire_y(x + off, gap, ui.light[i].wire, top) + 0.5f, ui.light[i].big ? 2.6f : 1.7f, l);
    }
}

static void shot_road(const look_t *k, float noon)   /* down the line: the rails and the poles to where they meet */
{
    const int32_t hz = 42;
    float vx = ui.flip ? 150.0f : 90.0f, sd = ui.flip ? -1.0f : 1.0f, z0 = ui.go * 0.055f, px = 0.0f, py = 0.0f, py2 = 0.0f;
    uint16_t c = rgb(k->near_), g = rgb(k->ground), bed = mix(g, c, 4);
    static const mesa_t M[4] = {{30, 16, 18, 10}, {118, 9, 24, 7}, {176, 22, 14, 12}, {260, 10, 20, 8}};
    int i;
    int32_t y;
    z0 -= fm_floorf(z0);
    sky(k, hz);
    sun(k, vx, 8.0f + 32.0f * noon, 13.0f);
    mesas(k, M, 4, ui.shift, 300.0f, hz, 1);
    for (y = hz; y < SH; y++) {
        float s = (float)(y - hz + 1) * (1.0f / 50.0f);
        hspan(y, 0, 240, g);
        hspan(y, (int32_t)(vx - 52.0f * s), (int32_t)(vx + 52.0f * s), bed);
    }
    for (i = 9; i >= 0; i--) {                   /* the sleepers */
        float z = ((float)i + 1.0f - z0) * 0.5f + 0.5f, s = 1.0f / z;
        y = hz + (int32_t)(50.0f * s);
        box((int32_t)(vx - 44.0f * s), y, (int32_t)(88.0f * s), 1 + (int32_t)(3.0f * s * s), mix(bed, c, 8));
    }
    for (y = hz; y < SH; y++) {
        float s = (float)(y - hz + 1) * (1.0f / 50.0f);
        int32_t w = 1 + (int32_t)(2.6f * s);
        hspan(y, (int32_t)(vx - 32.0f * s), (int32_t)(vx - 32.0f * s) + w, c);
        hspan(y, (int32_t)(vx + 32.0f * s), (int32_t)(vx + 32.0f * s) + w, c);
    }
    for (i = 9; i >= 0; i--) {                   /* the poles, far to near, the wires from each to the next */
        float z = ((float)i + 1.0f - z0) * 0.8f + 0.1f, s = 1.0f / z, x = vx + sd * 74.0f * s, top = (float)hz - 46.0f * s, arm = 11.0f * s;
        int32_t w = 1 + (int32_t)(3.4f * s), b = hz + (int32_t)(52.0f * s);
        if (i < 9) {
            float dx = x - px, t0 = top + 2.0f * s, t1 = top + 9.0f * s;
            int32_t j, n = (int32_t)fm_fabsf(dx);
            for (j = 0; j <= n && n < 400; j++) {
                float u = n ? (float)j / (float)n : 0.0f, xx = px + dx * u, sag = u * (1.0f - u) * 16.0f * s;
                if (xx < 0.0f || xx >= 240.0f)
                    continue;
                dot(xx, py + (t0 - py) * u + sag, c, 0.9f);
                dot(xx, py2 + (t1 - py2) * u + sag, c, 0.8f);
            }
        }
        if (x > -40.0f && x < 280.0f) {
            box((int32_t)x - w / 2, (int32_t)top, w, b - (int32_t)top, c);
            box((int32_t)(x - arm), (int32_t)(top + 2.0f * s), (int32_t)(2.0f * arm) + 1, 1 + (int32_t)(1.6f * s), c);
            box((int32_t)(x - arm * 0.8f), (int32_t)(top + 9.0f * s), (int32_t)(1.6f * arm) + 1, 1 + (int32_t)(1.6f * s), c);
        }
        px = x, py = top + 2.0f * s, py2 = top + 9.0f * s;
    }
}
static void shot_bell(const look_t *k, float noon)   /* out through the arch of a bell wall */
{
    static const uint8_t BELL[24] = {4, 6, 7, 8, 9, 9, 10, 10, 10, 10, 11, 11, 11, 12, 12, 13, 13, 14, 15, 16, 17, 19, 21, 21};
    static const mesa_t M[3] = {{70, 20, 20, 12}, {140, 9, 28, 8}, {206, 26, 15, 14}};
    const int32_t hz = 76;
    float cx = ui.flip ? 138.0f : 102.0f;
    uint16_t c = rgb(k->near_), wall = rgb(k->lit), in = rgb(k->shade);
    int32_t y, i;
    sky(k, hz);
    sun(k, cx + (ui.flip ? 22.0f : -22.0f), 30.0f + 46.0f * noon, 11.0f);
    mesas(k, M, 3, 10.0f + ui.go * 0.1f, 260.0f, hz, 1);
    ground(k, hz, 0.1f);
    for (y = 0; y < SH; y++) {                   /* the wall round the opening, its thickness on one side */
        float d = 56.0f - (float)y, w = d > 0.0f ? 52.0f * 52.0f - d * d : 52.0f * 52.0f;
        int32_t a, b;
        w = w > 0.0f ? fm_sqrtf(w) : 0.0f;
        a = (int32_t)(cx - w), b = (int32_t)(cx + w);
        hspan(y, 0, a, wall);
        hspan(y, b, 240, wall);
        if (w > 0.0f) {
            hspan(y, a, a + 7, in);
            hspan(y, b, b + 2, in);
        }
    }
    for (i = 0; i < 9; i++) {                    /* a few bare bricks */
        uint32_t h = (uint32_t)(i * 29 + 5) * 2654435761u;
        int32_t x = (int32_t)(h >> 8 & 255u) - 8;
        y = (int32_t)(h >> 20 & 15u) * 6 + 2;
        if (x + 14 < (int32_t)cx - 56 || x > (int32_t)cx + 58)
            box(x, y, 13, 4, mix(wall, in, 7));
    }
    box((int32_t)cx - 54, 15, 108, 4, c);
    for (i = 0; i < 27; i++) {                   /* it swings about the beam */
        float x = cx + ui.swing * (float)(i + 4), w = i < 3 ? 2.0f : (float)BELL[i - 3];
        hspan(19 + i, (int32_t)(x - w), (int32_t)(x + w) + 1, c);
    }
    ball(cx + ui.swing * 42.0f, 48.0f, 3.4f, c);
}

#ifdef PLAT_HOST
static int shot_host = -1;                       /* the simulator's "shotis N" */
#endif
static void landscape(const look_t *k)
{
    static const mesa_t FAR[6] = {{20, 14, 16, 8}, {74, 26, 11, 14}, {130, 7, 22, 7}, {150, 5, 17, 6}, {214, 18, 14, 10}, {280, 30, 10, 16}};
    static const mesa_t MID[4] = {{48, 22, 34, 18}, {150, 9, 42, 13}, {236, 34, 26, 20}, {330, 12, 36, 14}};
    static const mesa_t BIG[2] = {{84, 52, 70, 34}, {196, 12, 34, 16}};
    static const mesa_t TWO[2] = {{156, 12, 60, 18}, {58, 46, 54, 30}};
    float noon = ui.down, pan = (en_phrase_pos - 0.5f) * 10.0f, x;
    int32_t y, hz;
#ifdef PLAT_HOST
    if (shot_host >= 0)
        ui.shot = (uint8_t)(shot_host % NSHOT);
#endif
    switch (ui.shot) {
    case F_SUN:                                  /* the sun, as big as it will go */
        hz = 82;
        x = ui.flip ? 96.0f + pan : 144.0f - pan;
        sky(k, hz);
        rays(k, x, 46.0f + 32.0f * noon, hz);
        sun(k, x, 46.0f + 32.0f * noon, 32.0f);
        mesas(k, FAR, 6, ui.shift + ui.go * 0.12f, 340.0f, hz, 0);
        ground(k, hz, 0.3f);
        line_side(k, 150.0f, 9.0f, 0.5f, 3);
        break;
    case F_MESA:                                 /* close under a mesa, the line small along its foot */
        hz = 80;
        sky(k, hz);
        sun(k, ui.flip ? 34.0f : 206.0f, 14.0f + 58.0f * noon, 9.0f);
        mesas(k, FAR, 6, ui.shift, 340.0f, hz, 1);
        mesas(k, ui.flip ? TWO : BIG, 2, pan * 0.8f, 1000.0f, hz, 0);
        ground(k, hz, 0.5f);
        dust(k, hz);
        for (y = 0; y < 12; y++) {
            int32_t px = (int32_t)((float)y * 24.0f - ui.go * 0.5f + fm_floorf(ui.go * (0.5f / 24.0f)) * 24.0f);
            box(px, hz - 9, 1, 12, rgb(k->near_));
            box(px - 2, hz - 8, 5, 1, rgb(k->near_));
        }
        hspan(hz - 7, 0, 240, rgb(k->near_));
        break;
    case F_ROAD:
        shot_road(k, noon);
        break;
    case F_CANYON:                               /* between two walls of rock, going slowly in */
        hz = 72;
        sky(k, hz);
        sun(k, 120.0f + (ui.flip ? 9.0f : -9.0f), 24.0f + 46.0f * noon, 16.0f);
        mesas(k, MID, 4, 20.0f + ui.shift * 0.3f + pan, 400.0f, hz, 1);
        ground(k, hz, 0.1f);
        for (y = 0; y < SH; y++) {
            static const int8_t L[12] = {0, 2, 3, 1, 1, 4, 6, 5, 8, 7, 9, 12}, E[12] = {0, 1, 4, 3, 5, 4, 3, 6, 8, 7, 10, 13};
            int32_t in = (int32_t)(en_phrase_pos * 9.0f), a = 74 - 2 * L[y >> 3] - in - (y & 7) / 5, b = 172 + 2 * E[(y + 3) >> 3] + in + ((y + 3) & 7) / 5;
            if (y > 79)                          /* (the fallen rock at their feet) */
                a += (y - 79) * 2, b -= (y - 79) * 2;
            hspan(y, 0, a, rgb(k->near_));
            hspan(y, a - 7, a, rgb(k->shade));
            hspan(y, b, 240, rgb(k->near_));
            hspan(y, b, b + 12 - (y >> 4), rgb(k->lit));
            hspan(y, b + 12 - (y >> 4), b + 15, rgb(k->shade));
        }
        break;
    case F_WIRES:                                /* under the wires, looking up */
        hz = 90;
        sky(k, hz);
        sun(k, ui.flip ? 62.0f : 182.0f, 30.0f + 44.0f * noon, 15.0f);
        mesas(k, FAR, 6, ui.shift + 40.0f, 340.0f, hz, 1);
        line_side(k, 210.0f, 18.0f, 0.9f, 6);
        break;
    case F_BELL:
        shot_bell(k, noon);
        break;
    default:                                     /* all of it */
        hz = 62;
        sky(k, hz);
        sun(k, ui.flip ? 78.0f : 164.0f, 16.0f + 46.0f * noon, 14.0f);
        mesas(k, FAR, 6, ui.shift + ui.go * 0.08f, 340.0f, hz, 1);
        mesas(k, MID, 4, ui.shift * 1.3f + ui.go * 0.22f, 400.0f, hz, 0);
        ground(k, hz, 0.7f);
        dust(k, hz);
        line_side(k, 104.0f, 34.0f, 1.0f, 3);
        break;
    }
}

/* the tune's parts along the bottom: the taller, the more of them are playing; what is done is filled */
static void draw_parts(void)
{
    int i, tot = 0, x = 8, acc = 0, n = en_nsc;
    int32_t at;
    cv_rect(0, SC_H, 240, MAIN_H - SC_H, K_BG);
    for (i = 0; i < n; i++)
        tot += en_sclen[i];
    if (!tot)
        return;
    at = 8 + (int32_t)en_pos * 224 / 65535;
    for (i = 0; i < n; i++) {
        int x1, h = 2 + 2 * en_scforce[i], w, y;
        acc += en_sclen[i];
        x1 = 8 + acc * 224 / tot;
        w = x1 - x - 1;
        y = SC_H + 11 - h;
        cv_rect(x, y, w < 1 ? 1 : w, h, K_LINE);
        if (at > x)
            cv_rect(x, y, at - x < w ? at - x : w, h, i == en_sc ? K_ACC : K_DIM);
        x = x1;
    }
    cv_rect(at - 1, SC_H + 1, 2, 11, K_TEXT);
}
static char *key_name(char *b)                   /* "E minor" */
{
    b = cat_s(b, EN_NOTE_NAME[en_key % 12]);
    return cat_s(b, en_minor ? " minor" : " major");
}

static void draw_scene(void)
{
    char t[16];
    cv_begin(240, MAIN_H, K_BG);
    landscape(&LOOK[en_style_look(proj.style)]);
    cv_text(8, 1, &FONT_S, en_title(en_song), K_TEXT);
    if (en_phase != PH_GAP) {
        cat_time(t, en_track_ms);
        cv_text(232 - text_w(&FONT_S, t), 1, &FONT_S, t, K_DIM);
        cv_text(8, SC_H - 18, &FONT_S, en_section_name(en_section), K_ACC);
        if (en_who != W_NONE && en_phase == PH_BODY)
            cv_text(16 + text_w(&FONT_S, en_section_name(en_section)), SC_H - 18, &FONT_S, en_who_name(en_who), K_TEXT);
        key_name(t);
        cv_text(232 - text_w(&FONT_S, t), SC_H - 18, &FONT_S, t, K_DIM);
    }
    draw_parts();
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
    case B_HOME: L("TUNE PAGE"); L("TEMPO, PLAYERS,"); L(" TREMOLO, SPRING"); break;
    case B_ENV: L("SOUND PAGE"); L("TONE, ECHO, HALL, AGE"); break;
    case B_GLO: L("SETUP PAGE"); L("WIDTH, LENGTH, KEYS, LIGHTS"); break;
    case B_FX: L("MIX PAGE"); L("LEAD, GUITARS, BAND, DRUMS"); break;
    case B_EDIT: L("NEXT TUNE"); break;
    case B_ARP: L("NEXT PART OF THE TUNE"); break;
    case B_REC: L("HOLD: STAY IN THIS PART"); L("PRESS AGAIN TO MOVE ON"); break;
    case B_OCTDN: L("KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVE"); L("KEEP HOLDING: RESET"); L(" THIS PRESET"); break;
    case B_SEL: L("SELECT: PAGES"); L("PRESETS: CHOOSE A PRESET"); L("ALGORITHM: PLAYERS"); break;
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
        h = hash(0x48454C50u, ui.help | (uint32_t)proj.style << 8);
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
    uint32_t h = hash(2166136261u, ui.view | (uint32_t)(uint8_t)ui.touched << 8 | (uint32_t)proj.style << 16), i;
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

/* the lights: the page's button, PLAY, HOLD; the chord's notes on the keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = en_chord_pcs;
    b |= 1u << VIEW_BTN[ui.view];
    if (en_playing)
        b |= 1u << B_PLAY;
    if (en_hold_on)
        b |= 1u << B_REC;
    if (proj.leds && en_playing && en_phase != PH_GAP)
        for (i = 0; i < NKEYS; i++)
            if (pcs >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k | ui.keys);
}

/* AUTOSAVE (the flash wears, and a write can glitch the sound): the settings once the knobs have rested 10 s, at
 * most every 5 minutes; the count of power-ons at most hourly. Both at a quiet moment: a tune's ending or the gap
 * after it, or resting. SAVE saves at once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_TRACK 3600000u
static void autosave(void)
{
    uint32_t now = plat_ms(), since = now - ui.saved_t;
    int quiet = !en_playing || en_phase == PH_GAP || en_phase == PH_END, want;
    if (!quiet || ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_REST)
        return;
    want = (ui.dirty && since >= AUTOSAVE_SETTINGS) || (en_track_no != ui.saved_track && since >= AUTOSAVE_TRACK);
    if (!want)
        return;
    if (project_save() == 0) {
        ui.dirty = 0;
        ui.saved_track = en_track_no;
    }
    ui.saved_t = now;                            /* (a failed save waits its turn too) */
}

/* ------------------------------------------------------ screen reader --- */
/* The screen as text for a screen reader (announce.c; fm1-reader): a page once it settles, with its knobs; a
 * knob as it turns; a help card as it comes up; each new tune (its title, key, tempo); playing and paused; what a
 * button did (say). WHERE is the whole screen in two: the page and the header, then the tune and how far in. */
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
    if (en_hold_on)
        sp_cat(", hold on");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}
static void sp_track_text(void)                  /* "Who Blinks, in D minor, 66 BPM" */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(en_title(en_song));
    sp_cat(", in ");
    {
        char t[16];
        key_name(t);
        sp_cat(t);
    }
    sp_cat(", ");
    sp_int(en_bpm);
    sp_cat(" BPM");
}
static void sp_record(void)                      /* WHERE's second part: the tune, its part, who plays it, how far */
{
    char t[12];
    sp_track_text();
    if (en_phase == PH_GAP) {
        sp_cat(". Between tunes");
        return;
    }
    sp_cat(". ");
    sp_cat(en_section_name(en_section));
    if (en_who != W_NONE && en_phase == PH_BODY) {
        sp_cat(", ");
        sp_cat(en_who_name(en_who));
    }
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
    if (en_track_no != sp.track && en_phase != PH_GAP) {   /* a new tune: queued */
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
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"}, {"NEXT TUNE", 0},
                                         {"NEXT PART", 0}, {"PAUSED", 0}, {"PLAYING", 0}, {"HOLD", "ON"}, {"HOLD", "OFF"},
                                         {"SAVED", 0}, {"KEYS OCTAVE", "-2"}, {"KEYS OCTAVE", "-1"},
                                         {"KEYS OCTAVE", "0"}, {"KEYS OCTAVE", "+1"}, {"KEYS OCTAVE", "+2"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}, {"KEYS OCTAVE", "LOWEST"},
                                          {"KEYS OCTAVE", "HIGHEST"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    uint8_t keep_song = en_song, keep_key = en_key, keep_min = en_minor, keep_hold = en_hold_on;
    uint8_t keep_phase = en_phase, keep_sec = en_section, keep_who = en_who;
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
    for (x = 0; x < 9; x++) {                    /* WHERE: playing, paused, unsaved, held, the parts of a tune */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_hold_on = (uint8_t)(x == 5);
        en_phase = (uint8_t)(x == 8 ? PH_GAP : PH_BODY);
        en_section = (uint8_t)(x % S_N);
        en_who = (uint8_t)(x % W_N);
        proj.style = (uint8_t)(x * 3 % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    for (x = 0; x < en_nsongs() * 12; x++) {     /* every tune in every key */
        en_song = (uint8_t)(x / 12);
        en_key = (uint8_t)(x % 12);
        en_minor = (uint8_t)(x / 12 % 3 != 2);
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    en_song = keep_song;
    en_key = keep_key;
    en_minor = keep_min;
    en_phase = keep_phase;
    en_section = keep_sec;
    en_who = keep_who;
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
    for (x = 0; x <= 4; x++) {
        char o[12];
        en_param_text(P_PLAYERS, x, o);
        msg_text("PLAYERS", o, t);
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

/* ARRIVING: every power-on starts on another tune. The seed comes from what this start happens to read in its first
 * frames (MASTER's knob and the battery, never twice quite the same) and from a count of the starts, kept whenever
 * the project is saved; then the music begins */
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
        h = en_track_rand(0x484E5231u, proj.starts + 1u);
    h = en_track_rand(h ^ plat_master() << 12 ^ (uint32_t)plat_battery_raw(), ui.frame);
    if (ui.frame < ARRIVE_FRAMES)
        return;
    ui.arrived = 1;
    proj.starts++;
#ifdef PLAT_HOST
    if (seed_host)
        h = seed_host;
#endif
    en_track(0, h);
    en_play(1);
}

void ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    ui.touched = -1;
    ui.saved_t = plat_ms();
    ui.saved_track = 1u;                         /* (the tune the boot starts: nothing new to keep yet) */
    ui.act_t = plat_ms();
    ui.draw_t = plat_ms();
    lcd_fill(0, 0, 240, 240, K_BG);
    sp_tp.playing = 1;
    sp_tp.play_t = plat_ms();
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

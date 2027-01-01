/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * STAKEOUT RADIO: ashtonwallen, 2027 */
/* STAKEOUT RADIO's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the next tune
 *   ARP            on to the tune's next part        REC    HOLD: this part goes round until it is let go
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Players (how many ever come in)
 *   HOME ENV GLO   the pages: Tune, Sound, Setup     FX     Mix (SELECT steps through all four)
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           play along: the electric piano, the clavinet, the flute or the guitar
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  its first settings */
#include "fastmath.h"

enum { V_TUNE, V_SOUND, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Tune", "Sound", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_PLAYERS, P_WAH, P_SWING},
    {P_TONE, P_PHASER, P_ECHO, P_ROOM},
    {P_WIDTH, P_LENGTH, P_KEYS, K_LEDS},
    {P_GROOVE, P_LEAD, P_BAND, P_RHYTHM},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Players", "Wah", "Swing"},
    {"Tone", "Phaser", "Echo", "Room"},
    {"Width", "Length", "Keys", "Lights"},
    {"Groove", "Lead", "Band", "Rhythm"},
};

/* the screen's colours: black bars, pale words, and each preset's own colour for the rest */
static uint16_t accent(void);
#define K_BG RGB(9, 9, 13)
#define K_PANEL RGB(36, 36, 46)
#define K_LINE RGB(58, 58, 70)
#define K_DIM RGB(160, 160, 174)
#define K_TEXT RGB(246, 244, 236)
#define K_ACC accent()
#define K_LOW RGB(255, 84, 64)                  /* the battery at one bar or none */

#define NTRAIL 24                              /* the tune's last notes, as windows */
typedef struct {
    float a;
    uint8_t x, y;
} trail_t;
#define NCAR 3                                 /* the cars in the street: how far off, which way */
typedef struct {
    float z;
    uint8_t away, on;
} car_t;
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
    uint32_t draw_t, phrase, track, look_at;     /* what it was cut to, and where it looks */
    float hv[NHITS], go, since, pass, glow, lead, needle, dice, dice_v;   /* each part's strokes, the way gone ... */
    trail_t trail[NTRAIL];
    car_t car[NCAR];
    uint8_t hits[NHITS], trail_i, shot, flip, turn_;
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

/* ---- the picture: a city street at night, seen through the windscreen of a parked car. It cuts to another view with
 * each phrase of the tune (en_phrase): down the street, the building opposite, a crossing, the city from a hill, the
 * mirror, an alley, and on the move in a chase. The more players, the more windows are lit; the guitar, the clavinet and
 * the electric piano each flick their own; the tune lights the floor its note is on, low notes low down; the bass sends
 * cars past; the strings are the glow over the roofs. The traffic light is green while a part plays, amber in its last
 * bar, red in a breakdown, at the end and while HOLD is on. Flat colours and spans, so it costs little. Over the bars:
 * the tune's title and time, its part, who plays the tune, its key; along the bottom its parts */
#define SC_H 131                                 /* the picture and its bars; under it the strip of parts */
#define SY 19                                    /* the street: its first row, its height */
#define SH 93
typedef struct {
    uint32_t sky, low;                           /* the sky high up, and over the roofs */
    uint32_t far_, wall, road;                   /* buildings far off, near ones, the street */
    uint32_t win, cool, lamp;                    /* a lit window, the other kind, the street lamps */
    uint32_t car, dial, acc;                     /* the car's inside, its dials, the screen's accent */
} look_t;
static const look_t LOOK[NSTYLES] = {
    {0x0B1020, 0x4A3244, 0x24243E, 0x141726, 0x191B26, 0xFFC860, 0x7FD0E0, 0xFFB050, 0x06070B, 0x58E0A0, 0xFFB84A},   /* Unmarked Sedan */
    {0x14100E, 0x5E3C26, 0x34261F, 0x1F1613, 0x211A17, 0xFFD08A, 0xD88A58, 0xFFA860, 0x080605, 0xFFB060, 0xE8AC70},   /* Cold Coffee */
    {0x07141C, 0x12565A, 0x0F343C, 0x0A2028, 0x0D191E, 0xFFE08A, 0xFF5A46, 0x9AF0E0, 0x060A0C, 0xFF6A50, 0xFF7A5C},   /* Wrong Briefcase */
    {0x1A1030, 0x6A3868, 0x342250, 0x1F1438, 0x1C1530, 0xFFD4A0, 0xE89AC8, 0xFFC0A0, 0x0A0614, 0xE8A0D0, 0xEBA0C8},   /* Turtleneck */
    {0x12160E, 0x66602A, 0x32341C, 0x1E2112, 0x1D1E14, 0xFFE46A, 0xA8D878, 0xFFE090, 0x080906, 0xC8E86A, 0xE8D44E},   /* Expense Account */
    {0x180C10, 0x7A3226, 0x3E2022, 0x2A1416, 0x201416, 0xFFC070, 0x86C8D8, 0xFF9A50, 0x0A0506, 0xFF8E50, 0xFF9248},   /* Laundry Chute */
    {0x060E14, 0x1C4048, 0x132A31, 0x0B1B21, 0x0E181D, 0xCFEFC8, 0x6FB8B0, 0xB8F0D0, 0x06090B, 0x7AD8B8, 0x8FD8BC},   /* Nobody Upstairs */
    {0x120A1C, 0x80283E, 0x3A1838, 0x260F27, 0x1E1220, 0xFFD24A, 0xFF4A3C, 0xFFD890, 0x0A050C, 0xFFD24A, 0xFF6A4A},   /* Ketchup Evidence */
    {0x100E1E, 0x443A68, 0x262142, 0x17142C, 0x181526, 0xF0B870, 0x9A90E0, 0xE8B890, 0x07060D, 0xB0A0F0, 0xB4A4EC},   /* Slow Informant */
    {0x081226, 0x2C547C, 0x162E56, 0x0D1D39, 0x10192A, 0xFFE6B0, 0x70B0F0, 0xD8E8FF, 0x060910, 0x74C0FF, 0x86C2F8},   /* Loose Hubcap */
    {0x1C0A1A, 0x7E2652, 0x3C1634, 0x290D22, 0x20101E, 0xFFCC9A, 0xFF7AA0, 0xFFB8A0, 0x0B040A, 0xFF86A8, 0xFF8CAA},   /* Velvet Lapels */
    {0x0A1030, 0xB0442E, 0x2C2450, 0x161436, 0x191726, 0xFFD660, 0x5ADCF0, 0xFF8A4C, 0x060710, 0x5ADCF0, 0xFFA040},   /* Handbrake Turn */
    {0x10183A, 0xA06A70, 0x323664, 0x1D2246, 0x1D2034, 0xFFDCA0, 0x9AC4F0, 0xFFC8A0, 0x080A16, 0x9AD8F0, 0xF5B08E},   /* Long Shift */
};
static uint16_t rgb(uint32_t c) { return RGB(c >> 16 & 255u, c >> 8 & 255u, c & 255u); }
static uint16_t accent(void) { return rgb(LOOK[en_style_look(proj.style)].acc); }

/* the views */
enum { F_CITY, F_STREET, F_BLOCK, F_CROSS, F_MIRROR, F_ALLEY, F_DRIVE, NSHOT };
#define FB(f) (1u << (f))
static const uint8_t SHOTS[KD_N] = {             /* the ones that suit each kind of tune */
    FB(F_STREET) | FB(F_BLOCK) | FB(F_MIRROR) | FB(F_CROSS) | FB(F_ALLEY),      /* slow */
    FB(F_STREET) | FB(F_BLOCK) | FB(F_MIRROR) | FB(F_CROSS) | FB(F_CITY),       /* a strut */
    FB(F_DRIVE) | FB(F_MIRROR) | FB(F_CROSS),                                   /* a chase */
    FB(F_STREET) | FB(F_BLOCK) | FB(F_MIRROR) | FB(F_CITY),                     /* a love theme */
    FB(F_STREET) | FB(F_BLOCK) | FB(F_MIRROR) | FB(F_ALLEY),                    /* waiting */
};
static const float PACE[KD_N] = {0.8f, 1.2f, 5.0f, 0.7f, 0.5f};   /* how fast the street goes by on the move */
static void cut(void)
{
    uint32_t h = en_track_rand(en_track_no * 31u + 7u, en_phrase), set = SHOTS[en_kind % KD_N], i, n = 0;
    uint8_t list[NSHOT];
    if (en_kind != KD_CHASE || ui.shot != F_DRIVE || !(h >> 4 & 1u))   /* (in a chase the drive may run on) */
        set &= ~FB(ui.shot);
    for (i = 0; i < NSHOT; i++)
        if (set >> i & 1u)
            list[n++] = (uint8_t)i;
    ui.shot = en_phrase <= 1u || en_section == S_LAST ? F_CITY : list[(h >> 8) % n];   /* it opens and closes over the city */
    ui.flip = (uint8_t)(h >> 20 & 1u);
    ui.look_at = h >> 12 & 255u;
    for (i = 0; i < NTRAIL; i++)
        ui.trail[i].a = 0.0f;
}

static int lights_now(void)                      /* the traffic light: 0 red, 1 amber, 2 green */
{
    int i, tot = 0, end = 0;
    if (en_phase != PH_BODY || !en_playing || en_hold_on || en_section == S_BREAK)
        return 0;
    for (i = 0; i < en_nsc; i++) {
        tot += en_sclen[i];
        if (i <= en_sc)
            end = tot;
    }
    return (float)end - (float)en_pos * (float)tot * (1.0f / 65535.0f) <= 1.02f ? 1 : 2;
}

static void scene_tick(float dt)
{
    static const float FALL[NHITS] = {6.0f, 6.0f, 9.0f, 6.0f, 1.5f, 4.0f, 7.0f, 8.0f, 3.0f, 3.0f, 2.5f};
    float e = fm_minf(dt * 4.0f, 1.0f), v;
    int i;
    if (en_phrase != ui.phrase || en_track_no != ui.track) {
        ui.phrase = en_phrase;
        ui.track = en_track_no;
        cut();
    }
    ui.since += dt;
    for (i = 0; i < NHITS; i++) {
        uint8_t n = en_hits[i];
        ui.hv[i] *= fm_maxf(1.0f - dt * FALL[i], 0.0f);
        if (n == ui.hits[i])
            continue;
        ui.hv[i] += (1.0f - ui.hv[i]) * 0.85f;
        ui.hits[i] = n;
        if (i == HIT_LEAD && en_lead_pitch > 20.0f) {   /* a window for the note: how far into the phrase, how high */
            trail_t *t = &ui.trail[ui.trail_i = (uint8_t)((ui.trail_i + 1u) % NTRAIL)];
            t->x = (uint8_t)fm_clampf(en_phrase_pos * 15.0f, 0.0f, 14.0f);
            t->y = (uint8_t)fm_clampf((en_lead_pitch - 57.0f) * 0.25f, 0.0f, 6.0f);
            t->a = 1.0f;
        } else if (i == HIT_SNARE) {
            ui.dice_v += ui.dice_v < 0.0f ? -0.9f : 0.9f;
        } else if (i == HIT_BASS && ui.since > (en_kind == KD_CHASE ? 0.8f : 2.2f)) {   /* a car, either way in turn */
            for (n = 0; n < NCAR && ui.car[n].on; n++)
                ;
            if (n < NCAR) {
                ui.turn_ ^= 1u;
                ui.car[n].on = 1;
                ui.car[n].away = ui.turn_;
                ui.car[n].z = ui.turn_ ? 0.95f : 16.0f;
                ui.since = 0.0f;
            }
        }
    }
    for (i = 0; i < NTRAIL; i++)
        ui.trail[i].a *= fm_maxf(1.0f - dt * 0.22f, 0.0f);
    v = ui.shot == F_DRIVE ? 11.0f : 4.6f;
    for (i = 0; i < NCAR; i++)
        if (ui.car[i].on) {
            ui.car[i].z += ui.car[i].away ? dt * 3.4f : -dt * v;
            ui.car[i].on = ui.car[i].z > 0.75f && ui.car[i].z < 17.0f;
        }
    ui.dice_v -= (ui.dice * 30.0f + ui.dice_v * 0.8f) * dt;       /* the dice under the mirror, a pendulum */
    ui.dice = fm_clampf(ui.dice + ui.dice_v * dt, -0.6f, 0.6f);
    ui.glow += (en_strings - ui.glow) * e;
    ui.lead += (en_lead_amp - ui.lead) * fm_minf(dt * 12.0f, 1.0f);
    ui.needle += (fm_minf(fm_maxf(en_vu_l, en_vu_r) * 1.5f, 1.0f) - ui.needle) * fm_minf(dt * 6.0f, 1.0f);
    ui.pass += dt * 0.11f;
    ui.pass -= fm_floorf(ui.pass);
    if (en_playing) {
        ui.go += dt * PACE[en_kind % KD_N];
        if (ui.go > 4000.0f)
            ui.go -= 4000.0f;
    }
}

static void hspan(int32_t y, int32_t x0, int32_t x1, uint16_t c)   /* a row of the picture from x0 up to x1 */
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
static void oval(float cx, float cy, float rx, float ry, uint16_t c)   /* a pool of light on the ground */
{
    int32_t y, y1 = (int32_t)(cy + ry) + 1;
    for (y = (int32_t)(cy - ry); y < y1; y++) {
        float d = ((float)y + 0.5f - cy) / ry, w = 1.0f - d * d;
        if (w > 0.0f) {
            w = rx * fm_sqrtf(w);
            hspan(y, (int32_t)(cx - w), (int32_t)(cx + w), c);
        }
    }
}
static void glare(int32_t x, int32_t y, int32_t n, int32_t w, uint16_t c)   /* a light in the wet street under it */
{
    int32_t j, i;
    for (j = 0; j < n; j++)
        if (y + j >= 0 && y + j < SH)
            for (i = 0; i < w; i++)
                px_blend(x + i + ((j >> 1) & 1), SY + y + j, c, (uint32_t)((n - j) * 9 / n));
}

static void sky(const look_t *k, int32_t hz)     /* four flat bands, each printed into the next through a screen of dots */
{
    static const uint8_t BAY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    int32_t y, x, g = (int32_t)(ui.glow * 9.0f);
    uint16_t c[5], a_ = rgb(k->sky), b_ = mix(rgb(k->low), rgb(k->lamp), g > 5 ? 5 : g);
    for (x = 0; x < 4; x++)
        c[x] = mix(a_, b_, (int)x * 5 + (x == 3));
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

static uint16_t wall_of(const look_t *k) { return mix(rgb(k->wall), rgb(k->low), 2); }

/* the windows: sixteen sorts. Some are always lit, some as more players come in, some go with a player's strokes */
static uint16_t wc[16], wf[16];                  /* their colours in this frame: near, and far off */
static uint32_t bits(uint32_t v)
{
    v *= 2654435761u;
    return v ^ v >> 15;
}
static void windows_now(const look_t *k)
{
    uint16_t dark = mix(wall_of(k), rgb(k->low), 4), w = mix(rgb(k->win), wall_of(k), 3), c = mix(rgb(k->cool), wall_of(k), 4);
    int f = en_playing && en_phase != PH_GAP && en_nsc ? en_scforce[en_sc] : 0, i;
    for (i = 0; i < 16; i++)
        wc[i] = dark;
    wc[0] = w;
    wc[1] = f >= 1 ? w : dark;
    wc[2] = f >= 2 ? c : dark;
    wc[3] = f >= 3 ? w : dark;
    wc[4] = f >= 4 ? mix(w, c, 6) : dark;
    wc[5] = wc[6] = mix(dark, rgb(k->win), q16(ui.hv[HIT_GTR]));
    wc[7] = mix(dark, rgb(k->cool), q16(ui.hv[HIT_CLAV]));
    wc[8] = mix(dark, rgb(k->lamp), q16(ui.hv[HIT_KEYS]));
    wc[9] = mix(dark, rgb(k->win), q16(ui.hv[HIT_BRASS]));
    for (i = 0; i < 16; i++)
        wf[i] = mix(wc[i], rgb(k->far_), 6);
}
static int lead_floor(void) { return (int)fm_clampf((en_lead_pitch - 57.0f) * 0.25f, 0.0f, 6.0f); }

static uint16_t signal(int i)                    /* a lamp of the traffic light, from the top */
{
    static const uint32_t ON[3] = {0xFF4030, 0xFFC02C, 0x4CE88C}, OFF[3] = {0x3A1412, 0x3A2C10, 0x10301E};
    return rgb(lights_now() == i ? ON[i] : OFF[i]);
}
static void traffic(int32_t x, int32_t y, float s, uint16_t c)   /* the traffic light itself, s times 4 pixels a lamp */
{
    int32_t w = (int32_t)(4.4f * s), h = (int32_t)(11.6f * s);
    int i;
    box(x - w / 2 - 1, y, w + 3, h, c);
    for (i = 0; i < 3; i++)
        ball((float)x + 0.5f, (float)y + (2.2f + 3.6f * (float)i) * s, 1.45f * s, signal(i));
}

/* down the street: walls, lamps and cars to where they meet; `go` how far along it we are */
static void car_end(const look_t *k, const car_t *c, float vx, int32_t hz)   /* a car from in front or behind */
{
    float s = 1.0f / c->z, x = vx + (c->away ? 36.0f : -36.0f) * s, y = (float)hz + 47.0f * s, r = 0.7f + 3.2f * s;
    uint16_t body = mix(rgb(k->car), rgb(k->far_), 5), l = c->away ? RGB(255, 60, 40) : RGB(255, 246, 214), road = rgb(k->road);
    int32_t w = (int32_t)(44.0f * s), i;
    if (w > 3) {
        box((int32_t)x - w / 2, (int32_t)(y - 17.0f * s), w, (int32_t)(15.0f * s), body);
        box((int32_t)x - w * 2 / 5, (int32_t)(y - 26.0f * s), w * 4 / 5, (int32_t)(10.0f * s), body);
    }
    for (i = -1; i <= 1; i += 2) {
        float lx = x + (float)i * 16.0f * s, ly = y - 10.0f * s;
        if (!c->away)
            ball(lx, ly, r * 2.3f, mix(road, l, 4 + q16(ui.hv[HIT_BASS]) / 4));
        ball(lx, ly, r * (c->away ? 0.8f : 1.0f), c->away ? mix(l, body, 6 - q16(ui.hv[HIT_SNARE]) * 6 / 16) : l);
        glare((int32_t)(lx - r * 0.5f), (int32_t)y, (int32_t)(4.0f + 26.0f * s), 1 + (int32_t)(3.0f * s), l);
    }
}
static void street(const look_t *k, float go, int drive)
{
    const int32_t hz = 42;
    float vx = ui.flip ? 138.0f : 102.0f, o;
    uint16_t wall = wall_of(k), fog = rgb(k->far_), road = rgb(k->road), walk = mix(road, rgb(k->low), 4), lamp = rgb(k->lamp);
    uint16_t pool = mix(road, lamp, 3), line = mix(road, rgb(k->win), 8);
    int lf = lead_floor(), hot = q16(ui.lead * 1.3f), i;
    int32_t x, y;
    sky(k, hz + 1);
    for (y = hz; y < SH; y++)
        hspan(y, 0, 240, walk);
    for (x = 0; x < 240; x++) {                  /* the walls, a column at a time */
        float dx = (float)x + 0.5f - vx, a = fm_fabsf(dx), z, u, h, e;
        int32_t lot, col, f;
        uint32_t hh, side = dx > 0.0f;
        uint16_t c;
        if (a < 5.0f) {
            vspan(x, hz - 5, hz, fog);
            continue;
        }
        z = 118.0f / a;
        u = (z + go) * 0.40f + 64.0f;
        lot = (int32_t)u;
        u -= (float)lot;
        hh = bits((uint32_t)lot * 2u + side + ui.look_at);
        h = 0.42f + 0.062f * (float)(hh >> 8 & 15u);
        c = mix(wall, fog, z > 8.0f ? 16 : (int)(z * 2.0f));
        vspan(x, hz - (int32_t)(h * a), hz + (int32_t)(0.40f * a), c);
        if (u < 0.03f)                           /* the gap between two buildings */
            continue;
        col = (int32_t)(u * 4.0f);
        u = u * 4.0f - (float)col;
        if (a < 15.0f || u < 0.24f || u > 0.74f)
            continue;
        for (f = 0, e = -0.12f; e + 0.15f < h; f++, e += 0.165f) {
            uint16_t w = wc[bits(hh + (uint32_t)(col * 7 + f * 29)) & 15u];
            if (f == lf && side != ui.flip)
                w = mix(w, rgb(k->win), hot);
            vspan(x, hz - (int32_t)((e + 0.095f) * a), hz - (int32_t)(e * a), w);
        }
        if (hh >> 13 & 1u)                       /* a shop, still lit */
            vspan(x, hz + (int32_t)(0.17f * a), hz + (int32_t)(0.34f * a), mix(c, lamp, 5 + q16(ui.hv[HIT_KEYS]) / 4));
    }
    for (y = hz + 1; y < SH; y++) {              /* the road, its line */
        float d = (float)(y - hz), z = 47.0f / d + go;
        hspan(y, (int32_t)(vx - 1.72f * d), (int32_t)(vx + 1.72f * d), road);
        z = z * 0.55f;
        if (z - fm_floorf(z) < 0.5f)
            hspan(y, (int32_t)(vx - 0.02f * d), (int32_t)(vx + 0.03f * d) + 1, line);
    }
    o = go * (1.0f / 2.6f);
    o -= fm_floorf(o);
    for (i = 6; i >= 0; i--) {                   /* the lamps, their light on the street */
        float z = ((float)i + 1.0f - o) * 2.6f - 1.3f, s;
        int side;
        if (z < 0.72f)
            continue;
        s = 1.0f / z;
        for (side = -1; side <= 1; side += 2) {
            float px = vx + (float)side * 92.0f * s, top = (float)hz - 54.0f * s;
            int32_t w = 1 + (int32_t)(1.8f * s);
            oval(px - (float)side * 26.0f * s, (float)hz + 46.0f * s, 36.0f * s, 5.0f * s + 0.6f, pool);
            box((int32_t)px, (int32_t)top, w, (int32_t)(100.0f * s), rgb(k->car));
            box((int32_t)(side < 0 ? px : px - 15.0f * s), (int32_t)top, (int32_t)(15.0f * s) + 1, 1 + (int32_t)s, rgb(k->car));
            ball(px - (float)side * 15.0f * s, top + 1.0f, 1.2f + 5.0f * s, mix(wall, lamp, 5));
            ball(px - (float)side * 15.0f * s, top + 1.0f, 0.8f + 2.0f * s, mix(lamp, RGB(255, 255, 255), 6));
        }
    }
    if (drive) {                                 /* the one we are following, its brakes on the snare */
        car_t c = {2.5f + 0.7f * fm_sinf(ui.go * 0.11f), 1, 1};
        car_end(k, &c, vx, hz);
    } else {                                     /* over the crossing ahead */
        int32_t tx = (int32_t)vx + (ui.flip ? -19 : 19);
        box(tx - (ui.flip ? 22 : 0), 9, 23, 1, rgb(k->car));
        glare(tx - 1, hz + 7, 26, 4, rgb(lights_now() == 0 ? 0xFF4030 : lights_now() == 1 ? 0xFFC02C : 0x4CE88C));
        traffic(tx, 10, 2.0f, mix(rgb(k->car), rgb(k->win), 3));
    }
    for (i = 0; i < NCAR; i++)
        if (ui.car[i].on && ui.car[i].z > 1.4f)
            car_end(k, &ui.car[i], vx, hz);
    for (i = 0; i < NCAR; i++)
        if (ui.car[i].on && ui.car[i].z <= 1.4f)
            car_end(k, &ui.car[i], vx, hz);
}

/* a car from the side, 46 long and 13 high, its wheels on row y */
static void sedan(const look_t *k, float fx, int32_t y, int left, uint16_t body)
{
    static const uint8_t R[12][2] = {{17, 31}, {15, 33}, {14, 34}, {12, 36}, {11, 37}, {2, 45}, {1, 46}, {0, 46}, {0, 46}, {0, 46}, {1, 46}, {3, 44}};
    int32_t x = (int32_t)fx, i, hx = left ? x : x + 44;
    uint16_t glass = mix(body, rgb(k->win), 3), l = RGB(255, 246, 214);
    for (i = 0; i < 12; i++) {
        int32_t a = left ? 46 - R[i][1] : R[i][0], b = left ? 46 - R[i][0] : R[i][1];
        hspan(y - 14 + i, x + a, x + b, body);
        if (i > 0 && i < 5) {
            hspan(y - 14 + i, x + a + 2, x + 22, glass);
            hspan(y - 14 + i, x + 24, x + b - 2, glass);
        }
    }
    ball((float)x + 10.0f, (float)y - 3.0f, 3.4f, rgb(k->car));
    ball((float)x + 36.0f, (float)y - 3.0f, 3.4f, rgb(k->car));
    for (i = 0; i < 26; i++) {                   /* its beam */
        int32_t bx = left ? hx - 1 - i : hx + 2 + i, j;
        if ((uint32_t)bx < 240u)
            for (j = -i / 6; j <= 1 + i / 4; j++)
                if (y - 7 + j >= 0 && y - 7 + j < SH)
                    px_blend(bx, SY + y - 7 + j, l, (uint32_t)(5 - i / 6));
    }
    box(hx, y - 8, 2, 3, l);
    box(left ? x + 44 : x, y - 8, 2, 3, RGB(255, 60, 40));
}
static void passing(const look_t *k, int32_t y, uint16_t body)   /* one each way, at their own pace */
{
    float p = ui.pass * 2.0f, q = ui.pass * 2.0f - 0.9f;
    if (p < 1.0f)
        sedan(k, 250.0f - 310.0f * p, y - 3, 1, body);
    if (q > 0.0f && q < 1.0f)
        sedan(k, -60.0f + 310.0f * q, y, 0, mix(body, rgb(k->low), 3));
}

static void shot_block(const look_t *k)          /* the building opposite: the tune goes across its windows */
{
    uint16_t wall = wall_of(k), edge = mix(wall, rgb(k->low), 6), road = rgb(k->road), lamp = rgb(k->lamp);
    int32_t ox = (int32_t)((en_phrase_pos - 0.5f) * 8.0f) + 14, x, y, i;
    sky(k, 30);
    box(0, 22, 240, 50, mix(rgb(k->far_), wall, 6));
    for (i = 0; i < 40; i++)                     /* the neighbours */
        if (i % 20 < 2 || i % 20 > 17)
            box((i % 20) * 12 + 3 + (i % 20 > 17 ? 3 : 0), 28 + (i / 20) * 16, 5, 7, wf[bits((uint32_t)i + ui.look_at) & 15u]);
    box(ox - 2, 3, 215, 70, wall);
    box(ox - 4, 2, 219, 2, edge);
    for (y = 0; y < 5; y++)
        for (x = 0; x < 15; x++) {
            uint16_t c = wc[bits((uint32_t)(y * 15 + x) + ui.look_at * 7u) & 15u];
            int32_t wx = ox + 3 + x * 14, wy = 7 + y * 11;
            box(wx, wy, 7, 7, c);
            hspan(wy + 3, wx, wx + 7, wall);
            hspan(wy + 7, wx - 1, wx + 8, edge);
        }
    for (i = 0; i < NTRAIL; i++)                 /* the tune's own windows */
        if (ui.trail[i].a > 0.06f) {
            int32_t wx = ox + 3 + ui.trail[i].x * 14, wy = 7 + (4 - (ui.trail[i].y > 4 ? 4 : ui.trail[i].y)) * 11;
            uint16_t c = mix(wall_of(k), mix(rgb(k->win), RGB(255, 255, 255), q16(ui.trail[i].a) / 2), q16(ui.trail[i].a * 1.3f));
            box(wx - (ui.trail[i].a > 0.8f), wy - (ui.trail[i].a > 0.8f), ui.trail[i].a > 0.8f ? 9 : 7, ui.trail[i].a > 0.8f ? 9 : 7, c);
        }
    for (i = 0; i < 5; i++) {                    /* the shops under it */
        int32_t sx = ox + 2 + i * 42;
        uint16_t s = bits((uint32_t)i * 5u + ui.look_at) & 1u ? mix(wall, lamp, 6 + q16(ui.hv[HIT_KEYS]) / 3) : mix(wall, rgb(k->low), 4);
        box(sx, 64, 30, 10, s);
        box(sx + 14, 64, 1, 10, wall);
        box(sx + 33, 63, 6, 11, mix(wall, rgb(k->car), 9));
        for (x = 0; x < 15; x++)
            box(sx + x * 2, 61, 2, 3, x >> 1 & 1 ? edge : mix(rgb(k->cool), wall, 9));
    }
    box(0, 74, 240, 3, mix(road, rgb(k->low), 5));
    box(0, 77, 240, SH - 77, road);
    passing(k, 84, mix(rgb(k->car), rgb(k->far_), 7));
}

static void city_row(const look_t *k, int n, int32_t base, int32_t lo, int32_t hi, int32_t off, uint16_t c, const uint16_t *w, uint32_t sd)
{
    int32_t x = -(off % 26), i, xx, yy, lf = lead_floor();
    for (i = off / 26; x < 240 && n > 0; i++, n--) {
        uint32_t h = bits((uint32_t)i + sd);
        int32_t bw = 15 + (int32_t)(h >> 5 & 15u), t = lo + (int32_t)(h >> 9 & 31u) * (hi - lo) / 31;
        box(x, base - t, bw, t, c);
        if (h >> 15 & 1u)
            box(x + bw / 3, base - t - 3, bw / 3, 3, c);
        for (yy = 0; yy * 6 < t - 7; yy++)
            for (xx = 0; xx * 5 < bw - 5; xx++) {
                uint32_t b = bits(h + (uint32_t)(yy * 31 + xx)) & 15u;
                if (b < 10u)
                    box(x + 3 + xx * 5, base - 8 - yy * 6, 2, 3, yy == lf + 1 && (h >> 17 & 1u) ? mix(w[b], rgb(k->win), q16(ui.lead * 1.3f)) : w[b]);
            }
        x += 26;
    }
}
static void shot_city(const look_t *k)           /* all of it, from a hill: the road below */
{
    const int32_t hz = 66;
    int32_t pan = (int32_t)(ui.look_at & 63u) + (int32_t)(en_phrase_pos * 5.0f), i, y;
    uint16_t far2 = mix(rgb(k->far_), rgb(k->low), 5), ground = mix(wall_of(k), rgb(k->car), 7), road = mix(rgb(k->road), rgb(k->lamp), 2);
    sky(k, hz);
    city_row(k, 11, hz, 14, 40, pan, far2, wf, 300u);
    box(118, 6, 2, hz - 6, far2);                /* a mast, its light on the beat */
    box(116, 22, 6, hz - 22, far2);
    ball(119.0f, 6.0f, 2.4f, mix(rgb(k->sky), RGB(255, 64, 48), q16(1.0f - en_beat_pos)));
    city_row(k, 11, hz + 6, 10, 46, pan * 2 + 90, wall_of(k), wc, 900u);
    for (y = hz + 6; y < SH; y++)
        hspan(y, 0, 240, ground);
    for (i = 0; i < 240; i++) {                  /* the road in a long bend */
        float u = ((float)i - 120.0f) * (1.0f / 120.0f);
        y = hz + 9 + (int32_t)(5.0f * (1.0f - u * u));
        vspan(i, y, y + 4, road);
    }
    for (i = 0; i < 26; i++) {
        float p = (float)i * (1.0f / 13.0f) + (i & 1 ? ui.pass : -ui.pass) + (float)(bits((uint32_t)i) & 31u) * 0.004f, u;
        p -= fm_floorf(p);
        u = p * 2.0f - 1.0f;
        y = hz + 9 + (int32_t)(5.0f * (1.0f - u * u));
        box((int32_t)(p * 244.0f) - 2, i & 1 ? y : y + 3, 2, 1, i & 1 ? RGB(255, 70, 48) : mix(RGB(255, 246, 214), road, 6 - q16(ui.hv[HIT_BASS]) * 6 / 16));
    }
}

static void shot_cross(const look_t *k)          /* waiting at the crossing */
{
    const int32_t hz = 64;
    int32_t lx = ui.flip ? 54 : 186, i, y, s = lights_now();
    uint16_t c = rgb(k->car), road = rgb(k->road), on = signal(s), stripe = mix(road, rgb(k->lamp), 5);
    sky(k, hz);
    city_row(k, 11, hz, 16, 44, (int32_t)(ui.look_at & 63u) + 30, rgb(k->far_), wf, 60u);
    city_row(k, 11, hz, 8, 22, (int32_t)(ui.look_at & 63u) * 2, wall_of(k), wc, 500u);
    for (y = hz; y < SH; y++)
        hspan(y, 0, 240, y < hz + 3 ? mix(road, rgb(k->low), 5) : road);
    oval(ui.flip ? 176.0f : 64.0f, (float)hz + 8.0f, 46.0f, 5.0f, mix(road, rgb(k->lamp), 3));
    passing(k, hz + 10, mix(c, rgb(k->far_), 7));
    for (i = -5; i <= 5; i++)                    /* the stripes to walk over */
        for (y = hz + 13; y < hz + 22; y++) {
            float d = (float)(y - hz + 12);
            hspan(y, (int32_t)(120.0f + ((float)i - 0.25f) * d), (int32_t)(120.0f + ((float)i + 0.25f) * d), stripe);
        }
    i = ui.flip ? 196 : 40;                      /* a lamp on the other side */
    box(i, 20, 2, hz - 16, c);
    box(ui.flip ? i - 10 : i, 20, 12, 2, c);
    ball((float)(ui.flip ? i - 10 : i + 12), 23.0f, 7.0f, mix(rgb(k->far_), rgb(k->lamp), 5));
    ball((float)(ui.flip ? i - 10 : i + 12), 23.0f, 3.0f, mix(rgb(k->lamp), RGB(255, 255, 255), 6));
    box(lx - 1, 0, 3, SH, c);                    /* and the light, close */
    ball((float)lx + 0.5f, 6.0f + (2.2f + 3.6f * (float)s) * 4.6f, 15.0f, mix(wall_of(k), on, 4 + (ui.hv[HIT_SNARE] > 0.4f)));
    traffic(lx, 6, 4.6f, mix(c, rgb(k->win), 3));
    glare(lx - 3, hz + 4, 24, 7, on);
}

static void shot_mirror(const look_t *k)         /* close on the mirror: what is behind; the street ahead out of focus */
{
    const int32_t x0 = 36, y0 = 10, w = 168, h = 50, hz = y0 + 19;
    uint16_t c = rgb(k->car), road = rgb(k->road), rim = mix(c, rgb(k->low), 9);
    float vx = 120.0f + (ui.flip ? 9.0f : -9.0f);
    int32_t i, y, j;
    sky(k, SH + 20);
    for (i = 0; i < 17; i++) {                   /* lights, blurred */
        uint32_t b = bits((uint32_t)i * 3u + ui.look_at);
        float x = (float)(b >> 4 & 255u) - ui.go * (en_kind == KD_CHASE ? 9.0f : 0.0f), r = 4.0f + (float)(b >> 12 & 7u);
        uint16_t l = i % 5 == 4 ? RGB(255, 70, 50) : wc[(b >> 16) % 10u];
        x -= fm_floorf(x * (1.0f / 270.0f)) * 270.0f;
        ball(x - 14.0f, (float)(b >> 20 & 63u) + 8.0f, r, mix(rgb(k->sky), l, 7));
    }
    cv_round(x0 - 3, SY + y0 - 3, w + 6, h + 6, 6, rim);
    cv_round(x0, SY + y0, w, h, 6, rgb(k->sky));
    for (y = y0 + 1; y < hz; y++)
        hspan(y, x0 + 3, x0 + w - 3, mix(rgb(k->sky), rgb(k->low), (int)(y - y0) * 12 / 19));
    for (i = 0; i < w - 6; i++) {                /* the street behind us */
        float dx = (float)(x0 + 3 + i) + 0.5f - vx, a = fm_fabsf(dx), z = 88.0f / (a + 2.0f);
        uint32_t lot = (uint32_t)(z * 0.5f) * 2u + (dx > 0.0f), b = bits(lot + ui.look_at + 40u);
        int32_t t = hz - (int32_t)(a * (0.22f + 0.05f * (float)(b >> 8 & 7u)));
        vspan(x0 + 3 + i, t < y0 + 1 ? y0 + 1 : t, hz + 1 + (int32_t)(a * 0.20f), mix(wall_of(k), rgb(k->far_), z > 4.0f ? 12 : 4));
        if (a > 16.0f && ((int32_t)(z * 9.0f) & 1))
            for (j = 0; j < 3; j++) {
                int32_t wy = hz - (int32_t)(a * (0.05f + 0.13f * (float)j));
                if (wy - 3 > t && wy - 3 > y0)
                    vspan(x0 + 3 + i, wy - (int32_t)(a * 0.06f), wy, wf[bits(lot * 11u + (uint32_t)((int32_t)(z * 9.0f) + j * 5)) & 15u]);
            }
    }
    for (y = hz + 1; y < y0 + h - 1; y++) {
        float d = (float)(y - hz) * 3.4f;
        int32_t a = (int32_t)(vx - d), b = (int32_t)(vx + d);
        hspan(y, a < x0 + 3 ? x0 + 3 : a, b > x0 + w - 3 ? x0 + w - 3 : b, road);
    }
    for (i = 2; i >= 0; i--) {                   /* and who is there: three of them, hanging back */
        float z = 1.9f + 1.7f * (float)i + 0.35f * fm_sinf(ui.pass * FM_TWO_PI + (float)i * 2.0f), s = 1.0f / z;
        float cx = vx + (i == 1 ? 15.0f : -13.0f) * s * 2.0f, cy = (float)hz + 22.0f * s;
        uint16_t l = RGB(255, 246, 214);
        if (i > (en_playing && en_nsc ? en_scforce[en_sc] : 0))
            continue;
        box((int32_t)(cx - 13.0f * s), (int32_t)(cy - 11.0f * s), (int32_t)(26.0f * s), (int32_t)(12.0f * s), c);
        for (j = -1; j <= 1; j += 2) {
            ball(cx + (float)j * 10.0f * s, cy - 3.0f * s, 1.4f + 4.6f * s, mix(road, l, 4 + q16(ui.hv[HIT_BASS]) / 4));
            ball(cx + (float)j * 10.0f * s, cy - 3.0f * s, 0.8f + 2.0f * s, l);
        }
    }
    for (i = 0; i < 2; i++) {                    /* the back window's frame, and the seats */
        int32_t sx = i ? x0 + w - 58 : x0 + 20;
        box(sx, y0 + h - 9, 38, 8, c);
        box(sx + 8, y0 + h - 15, 22, 7, c);
    }
    for (y = 0; y < 14; y++) {
        hspan(y0 + 1 + y, x0 + 3, x0 + 17 - y, c);
        hspan(y0 + 1 + y, x0 + w - 17 + y, x0 + w - 3, c);
    }
    box(117, 0, 6, y0 - 3, rim);
}

static void shot_alley(const look_t *k)          /* an alley, one lamp, the street at the far end */
{
    uint16_t wall = wall_of(k), c = rgb(k->car), lamp = rgb(k->lamp), edge = mix(wall, rgb(k->low), 5), cone = mix(wall, lamp, 3 + q16(ui.lead) / 5);
    int32_t gx = ui.flip ? 92 : 76, gw = 36, y, i, lx = gx + gw + 20, wx = gx - 50;
    float p = ui.pass * 4.0f;
    sky(k, 62);
    box(0, 0, gx, SH, wall);
    box(gx + gw, 0, 240 - gx - gw, SH, mix(wall, c, 4));
    for (i = 0; i < 46; i++) {                   /* a few of the bricks */
        uint32_t b = bits((uint32_t)i * 7u + 3u);
        int32_t bx = (int32_t)(b >> 4 & 255u) - 8 + (b >> 16 & 1u ? 4 : 0);
        if (bx + 8 < gx || bx > gx + gw + 1)
            box(bx, (int32_t)(b >> 20 & 31u) * 3, 7, 2, mix(wall, bx < gx ? rgb(k->low) : c, 2));
    }
    box(gx, 34, gw, 28, rgb(k->far_));           /* across the street at its end */
    for (i = 0; i < 15; i++)
        box(gx + 3 + (i % 5) * 7, 37 + (i / 5) * 8, 3, 4, wf[bits((uint32_t)i + ui.look_at) & 15u]);
    for (y = 62; y < SH; y++) {
        int32_t d = (y - 62) * 3 / 2;
        hspan(y, gx - d, gx + gw + d, mix(rgb(k->road), rgb(k->low), y < 65 ? 5 : 1));
    }
    p -= fm_floorf(p);                           /* a car goes by down there */
    if (p < 0.5f) {
        int32_t cx = gx - 14 + (int32_t)(p * 2.0f * (float)(gw + 20));
        for (i = 0; i < 12; i++)
            if (cx + i >= gx && cx + i < gx + gw)
                vspan(cx + i, 57 - (i > 2 && i < 9 ? 3 : 0), 62, i > 10 ? RGB(255, 246, 214) : c);
    }
    for (y = 0; y < 3; y++) {                    /* the iron stairs */
        int32_t py = 12 + y * 20, ax = gx - 58;
        box(ax, py, 46, 2, c);
        box(ax, py - 6, 46, 1, c);
        for (i = 0; i < 8; i++)
            box(ax + i * 6 + 1, py - 6, 1, 6, c);
        if (y < 2)
            for (i = 0; i < 18; i++)
                box(ax + (y & 1 ? 40 - i * 2 : 4 + i * 2), py + 1 + i, 4, 1, c);
        box(wx + 14, py - 10, 10, 9, y == 1 ? mix(wall, rgb(k->win), 3 + q16(ui.lead * 1.2f) * 13 / 16) : wc[bits((uint32_t)y + ui.look_at) & 15u]);
        hspan(py - 1, wx + 13, wx + 25, edge);
    }
    for (y = 30; y < SH; y++)                    /* the lamp over a door */
        hspan(y, lx - 3 - (y - 30) * 2 / 5, lx + 4 + (y - 30) * 2 / 5, cone);
    box(lx - 7, 56, 15, SH - 56, mix(cone, c, 11));
    ball((float)lx + 0.5f, 29.0f, 6.0f, mix(cone, lamp, 5));
    ball((float)lx + 0.5f, 29.0f, 2.8f, mix(lamp, RGB(255, 255, 255), 6));
    box(lx - 5, 24, 11, 3, c);
    for (i = 0; i < 2; i++) {                    /* bins */
        int32_t bx = gx + gw + 36 + i * 14;
        box(bx, 66, 11, 20, c);
        box(bx - 1, 64, 13, 2, edge);
    }
    for (i = 0; i < 6; i++) {                    /* steam from a grating */
        float a = ui.pass * 9.0f + (float)i * (1.0f / 6.0f), x;
        a -= fm_floorf(a);
        x = (float)gx + 18.0f + fm_sinf(a * 5.0f + (float)i) * 5.0f;
        ball(x, 82.0f - a * 34.0f, 2.0f + a * 6.0f, mix(mix(rgb(k->road), rgb(k->low), 5), rgb(k->low), (int)(a * 6.0f)));
    }
}

static void inside(const look_t *k)              /* the car round us: the roof, the mirror and its dice, the dashboard */
{
    uint16_t c = rgb(k->car), e = mix(c, rgb(k->low), 5), d = rgb(k->dial), dim = mix(c, d, 6);
    int32_t x, y, i;
    for (x = 0; x < 240; x++) {
        float u = ((float)x - 120.0f) * (1.0f / 120.0f), b = ((float)x - 74.0f) * (1.0f / 46.0f);
        int32_t t = 79 + (int32_t)(3.0f * u * u);
        if (b > -1.0f && b < 1.0f)
            t -= (int32_t)(6.0f * (1.0f - b * b * b * b));
        vspan(x, t, SH, c);
        vspan(x, t, t + 1, e);
    }
    for (y = 0; y < 80; y++) {                   /* the pillars */
        hspan(y, 0, 7 - y / 13, c);
        hspan(y, 233 + y / 13, 240, c);
    }
    for (i = 0; i < 2; i++) {                    /* the dials: the tempo, kicked by the drum; the level */
        float cx = i ? 92.0f : 56.0f, a = i ? ui.needle : ((float)en_bpm - 60.0f) * (1.0f / 90.0f) + ui.hv[HIT_KICK] * 0.10f;
        int j;
        for (j = 0; j < 9; j++) {
            float t = FM_PI * (1.0f + (float)j * (1.0f / 8.0f));
            box((int32_t)(cx + 13.0f * fm_cosf(t)), (int32_t)(91.0f + 13.0f * fm_sinf(t)), 1 + (j % 4 == 0), 2, j % 4 ? dim : d);
        }
        a = FM_PI * (1.06f + 0.88f * fm_clampf(en_playing ? a : 0.0f, 0.0f, 1.0f));
        for (j = 2; j < 12; j++)
            px_blend((int32_t)(cx + (float)j * fm_cosf(a)), SY + (int32_t)(91.5f + (float)j * fm_sinf(a)), RGB(255, 96, 64), 16u);
    }
    for (i = 30; i < 119; i++) {                 /* the wheel's rim */
        float q = (float)i + 0.5f - 74.0f, o = 46.0f * 46.0f - q * q, n = 42.0f * 42.0f - q * q;
        int32_t y0 = 117 - (int32_t)(o > 0.0f ? fm_sqrtf(o) : 0.0f), y1 = 117 - (int32_t)(n > 0.0f ? fm_sqrtf(n) : 0.0f);
        vspan(i, y0, y1, mix(c, rgb(k->low), 3));
        vspan(i, y0, y0 + 1, e);
    }
    for (i = 0; i < 3; i++)                      /* the vents */
        box(150, 84 + i * 3, 34, 1, e);
    box(196, 83, 26, 8, mix(c, d, 2));           /* the clock: a second hand for the beat */
    box(198 + (int32_t)(en_beats % 8u) * 3, 85, 1, 4, d);
    if (ui.shot != F_MIRROR) {
        float s = ui.dice;
        cv_round(152, SY - 1, 46, 11, 4, e);
        cv_round(154, SY, 42, 8, 3, mix(c, rgb(k->sky), 10));
        for (i = -1; i <= 1; i += 2)
            ball(172.0f + (float)i * 5.0f, 4.5f, 1.0f + ui.hv[HIT_BASS], mix(c, RGB(255, 246, 214), 7 + q16(ui.hv[HIT_BASS]) / 2));
        for (i = 0; i < 2; i++) {                /* the dice */
            int32_t dx = 172 + (int32_t)(s * (i ? 22.0f : 15.0f)) + (i ? 3 : -6), dy = (i ? 21 : 15);
            for (y = 10; y < dy; y++)
                hspan(y, 174 + (int32_t)((float)(dx + 3 - 174) * (float)(y - 10) / (float)(dy - 10)), 175 + (int32_t)((float)(dx + 3 - 174) * (float)(y - 10) / (float)(dy - 10)), e);
            box(dx, dy, 7, 7, mix(rgb(k->acc), c, i ? 5 : 7));
            box(dx + 1, dy + 1, 1, 1, c);
            box(dx + 5, dy + 5, 1, 1, c);
            box(dx + 3, dy + 3, 1, 1, c);
        }
    }
}

#ifdef PLAT_HOST
static int shot_host = -1;                       /* the simulator's "shotis N" */
#endif
static void picture(const look_t *k)
{
#ifdef PLAT_HOST
    if (shot_host >= 0)
        ui.shot = (uint8_t)(shot_host % NSHOT);
#endif
    windows_now(k);
    switch (ui.shot) {
    case F_STREET: street(k, (float)(ui.look_at & 7u) * 0.4f, 0); break;
    case F_DRIVE: street(k, ui.go, 1); break;
    case F_BLOCK: shot_block(k); break;
    case F_CROSS: shot_cross(k); break;
    case F_MIRROR: shot_mirror(k); break;
    case F_ALLEY: shot_alley(k); break;
    default: shot_city(k); break;
    }
    inside(k);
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
    picture(&LOOK[en_style_look(proj.style)]);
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
    case B_HOME: L("TUNE PAGE"); L("TEMPO, PLAYERS,"); L(" WAH, SWING"); break;
    case B_ENV: L("SOUND PAGE"); L("TONE, PHASER,"); L(" ECHO, ROOM"); break;
    case B_GLO: L("SETUP PAGE"); L("WIDTH, LENGTH, KEYS, LIGHTS"); break;
    case B_FX: L("MIX PAGE"); L("GROOVE, LEAD,"); L(" BAND, RHYTHM"); break;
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
static void sp_track_text(void)                  /* "Meter Running, in E minor, 98 BPM" */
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
        h = en_track_rand(0x53544B31u, proj.starts + 1u);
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

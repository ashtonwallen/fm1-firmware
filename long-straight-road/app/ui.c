/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * LONG STRAIGHT ROAD: ashtonwallen, 2026 */
/* LONG STRAIGHT ROAD's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen
 * reader). Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the next piece
 *   ARP            on to the piece's next part       REC    HOLD: this part goes round until it is let go
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Tunes (how often the tunes play; 0: none)
 *   HOME ENV GLO   the pages: Road, Sound, Setup     FX     Mix (SELECT steps through all four)
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           play along, on the guitar or the organ
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  its first settings */
#include "fastmath.h"

enum { V_ROAD, V_SOUND, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Road", "Sound", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_TUNES, P_FUZZ, P_LAYERS},
    {P_TONE, P_ECHO, P_ROOM, P_WARMTH},
    {P_WIDTH, P_LENGTH, P_KEYS, K_LEDS},
    {P_GUITAR, P_ORGSEQ, P_BASS, P_DRUMS},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Tunes", "Fuzz", "Layers"},
    {"Tone", "Echo", "Room", "Warmth"},
    {"Width", "Length", "Keys as", "Lights"},
    {"Guitar", "Keys", "Bass", "Drums"},
};

/* the screen's colours: a paper road map of the seventies: cream, brown ink, signal orange */
#define K_BG RGB(238, 228, 204)
#define K_PANEL RGB(222, 208, 176)
#define K_LINE RGB(200, 184, 152)
#define K_DIM RGB(122, 104, 84)
#define K_TEXT RGB(46, 38, 34)
#define K_ACC RGB(220, 84, 32)
#define K_RED RGB(176, 52, 30)
#define K_LOW RGB(200, 40, 28)                 /* the battery at one bar or none */
#define K_WHITE RGB(252, 248, 236)

#define NHIST 176                              /* the vapour trail's length on the screen (pixels) */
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
    uint32_t saved_track;              /* the piece the last save kept */
    char msg[2][28];
    uint32_t msg_until;
    int8_t touched;
    uint32_t touch_until;
    uint32_t frame;
    uint32_t sig[3];
    uint32_t keys_on;                  /* the keys sounding (played along), as MIDI notes, key bit */
    /* the road, eased toward what the band is doing */
    uint32_t draw_t, mile;             /* mile: whole beats travelled */
    float t, hv[NHITS], la[NLY], along, speed, lift, birdx, birdy, trail_x;   /* along: into the beat, 0..1 */
    uint8_t hits[NHITS];
    uint8_t trail_y[NHIST], trail_a[NHIST];
    uint16_t trail_at;
    float bloom[16];                   /* the flowers, lit by the guitar's notes */
    uint8_t bloom_i;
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
    en_skip();                                   /* on to a new piece */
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
        say("NEXT PIECE", 0);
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
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: Tunes, from any page */
        char t[12];
        turn(EN_ALGO, P_TUNES, e);
        en_param_text(P_TUNES, proj.par[P_TUNES], t);
        if (ui.view == V_ROAD) {
            ui.touched = 1;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("TUNES", t);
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
/* three bands: the header (28 px), the road (144), the knobs (68) */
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
            cv_text(10, 6, &FONT_B, en_style_name(proj.style), K_WHITE);
        } else {
            cv_text(6, 6, &FONT_S, en_style_name(proj.style), K_ACC);
        }
    }
    cv_blit(0, 0);
}

/* ---- the road: flat country under a low sun, seen from the road itself. It runs at the tempo: white posts go by on
 * the beat, a field is eight beats long. What the players do is in the land: the organ is the long clouds, the
 * sequencer a row of poplars, the guitar's notes open flowers, the slide guitar draws a vapour trail as high as it
 * plays, the tune is a bird; in the lifts the sun grows and throws its rays. Along the bottom the piece's parts.
 * Everything is flat shapes drawn as rows, so it costs little */
#define SC_H 131                                 /* the picture; under it the strip of parts */
#define HZ 59                                    /* the horizon */
#define VX 120                                   /* where the road meets it */
#define DEPTH 44.0f                              /* a thing d beats away stands DEPTH / d under the horizon */

typedef struct {
    uint8_t top[3], low[3], sun[3], far[3];      /* the sky above and at the horizon, the sun, the far land */
    uint8_t crop[4][3];                          /* the fields, in turn */
    uint8_t road[3], tree[3], bloom[3];
} look_t;
static const look_t LOOK[6] = {
    {{58, 132, 176}, {250, 226, 168}, {255, 244, 206}, {120, 146, 112},       /* rapeseed under a clear sky */
     {{246, 206, 44}, {118, 158, 66}, {232, 188, 36}, {86, 132, 62}}, {112, 108, 112}, {44, 92, 62}, {255, 250, 224}},
    {{98, 158, 170}, {246, 236, 204}, {255, 250, 224}, {134, 164, 132},       /* a soft green spring */
     {{142, 182, 88}, {196, 204, 118}, {112, 158, 86}, {170, 196, 128}}, {128, 122, 118}, {62, 112, 74}, {255, 252, 244}},
    {{126, 148, 158}, {246, 222, 180}, {255, 238, 200}, {148, 142, 118},      /* concrete and stubble */
     {{222, 190, 116}, {176, 146, 92}, {206, 170, 96}, {150, 148, 88}}, {172, 162, 148}, {88, 96, 66}, {250, 240, 214}},
    {{190, 76, 40}, {252, 196, 92}, {255, 236, 160}, {130, 72, 44},           /* a hot orange afternoon */
     {{212, 120, 40}, {142, 82, 42}, {232, 160, 54}, {108, 92, 42}}, {92, 74, 72}, {70, 58, 36}, {255, 226, 150}},
    {{34, 104, 112}, {250, 188, 110}, {255, 232, 176}, {80, 104, 88},         /* teal, over olive country */
     {{150, 148, 62}, {92, 118, 66}, {188, 164, 70}, {74, 98, 62}}, {88, 88, 94}, {28, 68, 60}, {252, 224, 168}},
    {{48, 66, 108}, {240, 156, 112}, {255, 216, 160}, {70, 78, 98},           /* blue hour */
     {{74, 104, 96}, {52, 82, 88}, {98, 118, 92}, {60, 78, 104}}, {62, 62, 78}, {26, 46, 62}, {250, 206, 150}},
};
static uint16_t c3(const uint8_t *c) { return RGB(c[0], c[1], c[2]); }
static uint16_t mix3(const uint8_t *a, const uint8_t *b, float t)
{
    return RGB((int)((float)a[0] + (float)(b[0] - a[0]) * t), (int)((float)a[1] + (float)(b[1] - a[1]) * t),
               (int)((float)a[2] + (float)(b[2] - a[2]) * t));
}

/* a row from x0 to x1, its two ends blended */
static void span(float x0, float x1, int32_t y, uint16_t c)
{
    int32_t a, b;
    if (x0 < 0.0f)
        x0 = 0.0f;
    if (x1 > 240.0f)
        x1 = 240.0f;
    if (x1 <= x0)
        return;
    a = (int32_t)x0;
    b = (int32_t)x1;
    if (a == b) {
        px_blend(a, y, c, (uint32_t)((x1 - x0) * 16.0f + 0.5f));
        return;
    }
    px_blend(a, y, c, (uint32_t)(((float)(a + 1) - x0) * 16.0f + 0.5f));
    if (b > a + 1)
        cv_rect(a + 1, y, b - a - 1, 1, c);
    px_blend(b, y, c, (uint32_t)((x1 - (float)b) * 16.0f + 0.5f));
}
/* a disc as rows (ymax: nothing from there down) */
static void rowdisc(float cx, float cy, float rx, float ry, uint16_t c, int32_t ymax)
{
    int32_t y, y1 = (int32_t)(cy + ry) + 1;
    for (y = (int32_t)(cy - ry); y <= y1 && y < ymax; y++) {
        float d = ((float)y + 0.5f - cy) / ry, w = 1.0f - d * d;
        if (w > 0.0f) {
            w = fm_sqrtf(w) * rx;
            span(cx - w, cx + w, y, c);
        }
    }
}

static void road_tick(float dt)
{
    static const float FALL[NHITS] = {7.0f, 6.0f, 12.0f, 8.0f, 7.0f, 7.0f, 4.0f, 5.0f};
    float want, e = fm_minf(dt * 2.5f, 1.0f);
    int i, body = en_playing && en_phase == PH_BODY;
    ui.t += dt;
    for (i = 0; i < NHITS; i++) {
        uint8_t n = en_hits[i];
        ui.hv[i] *= fm_maxf(1.0f - dt * FALL[i], 0.0f);
        if (n != ui.hits[i]) {
            ui.hv[i] = 1.0f;
            ui.hits[i] = n;
            if (i == HIT_CHIME) {
                ui.bloom_i = (uint8_t)((ui.bloom_i + 5u) & 15u);
                ui.bloom[ui.bloom_i] = 1.0f;
            }
        }
    }
    for (i = 0; i < 16; i++)
        ui.bloom[i] *= fm_maxf(1.0f - dt * 2.2f, 0.0f);
    for (i = 0; i < NLY; i++)
        ui.la[i] += ((en_playing && en_layer[i] ? 1.0f : 0.0f) - ui.la[i]) * fm_minf(dt * 0.9f, 1.0f);
    ui.lift += ((en_playing && en_section == S_LIFT ? 1.0f : 0.0f) - ui.lift) * fm_minf(dt * 0.8f, 1.0f);
    /* along the road: at the tempo, held in step with the beat; it rolls to a stop when nothing plays */
    want = body ? (float)en_bpm * (1.0f / 60.0f) : en_playing ? (float)en_bpm * (1.0f / 90.0f) : 0.0f;
    ui.speed += (want - ui.speed) * (body ? fm_minf(dt * 6.0f, 1.0f) : e * 0.5f);
    ui.along += ui.speed * dt;
    if (body) {
        float d = en_beat_pos - ui.along;
        d -= fm_floorf(d + 0.5f);
        ui.along += d * 0.25f;
    }
    while (ui.along >= 1.0f) {
        ui.along -= 1.0f;
        ui.mile++;
    }
    while (ui.along < 0.0f) {
        ui.along += 1.0f;
        ui.mile--;
    }
    /* the vapour trail grows from its left end; the bird goes where the tune is */
    ui.trail_x += dt * 22.0f;
    while (ui.trail_x >= 1.0f) {
        ui.trail_x -= 1.0f;
        ui.trail_at = (uint16_t)((ui.trail_at + 1u) % NHIST);
        ui.trail_y[ui.trail_at] = (uint8_t)fm_clampf((56.0f - (en_lead_pitch - 62.0f) * 0.95f) * 2.0f, 50.0f, 112.0f);
        ui.trail_a[ui.trail_at] = (uint8_t)(fm_clampf(en_lead_amp * 1.5f, 0.0f, 1.0f) * 15.0f);
    }
    if (en_tune_amp > 0.02f)
        ui.birdy += (fm_clampf(52.0f - (en_tune_pitch - 62.0f) * 0.95f, 24.0f, 54.0f) - ui.birdy) * fm_minf(dt * 5.0f, 1.0f);
    ui.birdx = 168.0f + 26.0f * fm_sinf(ui.t * 0.21f) + 6.0f * fm_sinf(ui.t * 0.57f);
}

static void draw_sky(const look_t *k)
{
    int32_t y;
    int i;
    float l = ui.lift, sy = (float)HZ - 9.0f - 3.0f * l, sr = 13.0f + 6.0f * l + 0.9f * l * ui.hv[HIT_KICK];
    float rays = ui.la[LY_RIDE] * 0.34f;
    for (y = 0; y < HZ; y++) {
        float t = (float)y * (1.0f / (float)HZ);
        cv_rect(0, y, 240, 1, mix3(k->top, k->low, fm_minf(t * t * (0.85f + 0.25f * l) + t * 0.15f, 1.0f)));
    }
    if (rays > 0.02f)                            /* the rays: wedges out from the sun, turning slowly */
        for (i = 0; i < 9; i++) {
            float a = ((float)i + 0.5f + 0.5f * fm_sinf(ui.t * 0.11f)) * (FM_PI / 9.0f), a1 = a + 0.14f, t0, t1;
            if (a < 0.16f || a1 > FM_PI - 0.10f)
                continue;
            t0 = fm_cosf(a) / fm_sinf(a);
            t1 = fm_cosf(a1) / fm_sinf(a1);
            for (y = 0; y < (int32_t)sy; y++) {
                float d = sy - (float)y, t = (float)y * (1.0f / (float)HZ);
                if (d > sr)
                    span((float)VX + d * t1, (float)VX + d * t0, y,
                         mix(mix3(k->top, k->low, fm_minf(t * t * 1.1f + t * 0.15f, 1.0f)), c3(k->sun), (int)(rays * 16.0f)));
            }
        }
    rowdisc((float)VX, sy, sr + 7.0f, sr + 7.0f, mix3(k->low, k->sun, 0.45f), HZ);
    rowdisc((float)VX, sy, sr, sr, c3(k->sun), HZ);
    if (ui.la[LY_ORGAN] > 0.03f) {               /* the organ: long flat clouds, lit from under */
        static const int16_t C[5][4] = {{20, 47, 74, 4}, {150, 42, 96, 5}, {64, 36, 52, 4}, {196, 51, 60, 3}, {2, 29, 44, 4}};
        int q = (int)(ui.la[LY_ORGAN] * (9.0f + 4.0f * l) + 0.5f);
        for (i = 0; i < 5; i++) {
            float x = (float)C[i][0] + ui.t * (0.5f + 0.16f * (float)i), w = (float)C[i][2];
            int j;
            x -= 300.0f * fm_floorf((x + 90.0f) * (1.0f / 300.0f));
            for (j = 0; j < C[i][3]; j++) {
                int32_t yy = C[i][1] + j;
                float in = j == 0 || j == C[i][3] - 1 ? 4.0f : 1.0f, t = (float)yy * (1.0f / (float)HZ);
                span(x + in, x + w - in, yy, mix(mix3(k->top, k->low, t * t), K_WHITE, q));
            }
        }
    }
    for (i = 0; i < NHIST; i++) {                /* the slide guitar's trail, fading as it gets older */
        int at = (ui.trail_at + NHIST - i) % NHIST, a = ui.trail_a[at] * (NHIST - i) / NHIST;
        int32_t x = 206 - i, h = ui.trail_y[at];
        if (a > 0) {
            px_blend(x, h >> 1, K_WHITE, (uint32_t)(h & 1 ? a * 3 / 4 : a));
            px_blend(x, (h >> 1) + 1, K_WHITE, (uint32_t)(h & 1 ? a : a * 3 / 4));
        }
    }
    for (i = 0; i < 60; i++) {                   /* the far edge of the land */
        float h = 2.6f + 1.6f * fm_sinf((float)i * 0.19f + 1.0f) + 0.9f * fm_sinf((float)i * 0.53f);
        int32_t n = (int32_t)fm_maxf(h, 1.0f);
        cv_rect(i * 4, HZ - n, 4, n + 1, c3(k->far));
    }
}

static void draw_land(const look_t *k)
{
    int32_t y;
    int prev = -1;
    uint16_t road = mix3(k->road, k->far, 0.0f), line = K_WHITE, far = c3(k->far);
    float w0 = ui.hv[HIT_BASS];
    for (y = HZ + 1; y < SC_H; y++) {
        float r = (float)(y - HZ), z = DEPTH / r + ui.along, hw = r * 0.60f + 0.7f, xl = (float)VX - hw, xr = (float)VX + hw, u;
        int zi = (int)z, fld = (int)((ui.mile + (uint32_t)zi) >> 3), side, haze = r < 12.0f ? 12 - (int)r : 0;
        for (side = 0; side < 2; side++) {
            uint32_t hh = hash(hash(2166136261u, (uint32_t)fld), (uint32_t)(side * 77 + 5));
            int n = (int)((hh >> 5) & 3u), edge = prev >= 0 && fld != prev;
            uint16_t a = c3(k->crop[n]), b = mix3(k->crop[n], k->far, 0.22f);
            float bw = r * 0.50f, x, end = side ? 240.0f : 0.0f, sg = side ? 1.0f : -1.0f;
            if (edge) {                          /* a hedge between two fields */
                a = b = mix3(k->tree, k->far, r < 20.0f ? 0.5f : 0.15f);
            } else if (haze) {
                a = mix(a, far, haze);
                b = mix(b, far, haze);
            }
            x = side ? xr : xl;
            if (r < 9.0f || edge) {              /* far off: one colour */
                cv_rect(side ? (int32_t)x : 0, y, side ? 240 - (int32_t)x : (int32_t)x + 1, 1, r < 9.0f && !edge ? mix(a, b, 8) : a);
                continue;
            }
            x += sg * r * 0.16f;                 /* the verge, then the rows of the crop */
            cv_rect(side ? (int32_t)xr : (int32_t)x, y, (int32_t)fm_fabsf(x - (side ? xr : xl)) + 2, 1, mix3(k->crop[1], k->tree, 0.35f));
            for (n = 0; side ? x < end : x > end; n++, x += sg * bw)
                cv_rect((int32_t)(side ? x : x - bw), y, (int32_t)bw + 1, 1, n & 1 ? b : a);
        }
        prev = fld;
        span(xl, xr, y, haze ? mix(road, far, haze / 2) : road);
        u = z * 2.0f;
        u -= fm_floorf(u);
        if (r > 4.0f) {                          /* the edge lines, the dashes down the middle */
            float lw = r * (0.018f + 0.010f * w0);
            span(xl + r * 0.05f, xl + r * 0.05f + lw + 0.4f, y, line);
            span(xr - r * 0.05f - lw - 0.4f, xr - r * 0.05f, y, line);
            if (u < 0.45f) {
                float dw = r * 0.018f + 0.35f + r * 0.012f * ui.hv[HIT_SNARE];
                span((float)VX - dw, (float)VX + dw, y, line);
            }
        }
    }
}

static void draw_roadside(const look_t *k)
{
    int n, i;
    float tr = ui.la[LY_SEQ], po = 1.0f;
    for (n = 9; n >= 0; n--) {
        uint32_t m = ui.mile + (uint32_t)n + 1u;
        float d = (float)(n + 1) - ui.along, r, x, h, w;
        if (tr > 0.15f) {                        /* the poplars, on the left: one lights with each note */
            float dt = d - 0.5f;
            if (dt > 0.52f) {
                int lit = ((m + ui.hits[HIT_SEQ]) & 3u) == 0u;
                r = DEPTH / dt;
                x = (float)VX - r * 1.34f;
                h = r * 1.25f * tr;
                w = r * 0.135f;
                if (x > -w && h > 1.5f) {
                    uint16_t c = mix(mix3(k->tree, k->far, fm_clampf((dt - 1.0f) * 0.13f, 0.0f, 0.75f)), c3(k->bloom),
                                     lit ? (int)(ui.hv[HIT_SEQ] * 6.0f) : 0);
                    int32_t y, y1 = (int32_t)((float)HZ + r);
                    for (y = (int32_t)((float)y1 - h * 0.12f); y <= y1 && y < SC_H; y++)
                        span(x - w * 0.13f, x + w * 0.13f, y, c);
                    rowdisc(x, (float)HZ + r - h * 0.36f, w, h * 0.28f, c, SC_H);   /* (fuller low down) */
                    rowdisc(x, (float)HZ + r - h * 0.55f, w * 0.80f, h * 0.45f, c, SC_H);
                }
            }
        }
        if (d < 0.36f)
            continue;
        r = DEPTH / d;                           /* a post each side */
        h = r * 0.44f;
        w = r * 0.030f + 0.35f;
        for (i = -1; i <= 1; i += 2) {
            int32_t y, y0 = (int32_t)((float)HZ + r - h), y1 = (int32_t)((float)HZ + r);
            x = (float)VX + (float)i * r * 0.72f;
            if (x < -w || x > 240.0f + w)
                continue;
            for (y = y0; y < y1 && y < SC_H; y++) {
                float f = (float)(y - y0) / h;
                uint16_t c = f > 0.20f && f < 0.42f ? K_TEXT : K_WHITE;
                if (f > 0.25f && f < 0.37f)
                    c = mix(K_ACC, K_WHITE, (int)(ui.hv[HIT_KICK] * po * 10.0f));
                span(x - w, x + w, y, c);
            }
        }
    }
    if (ui.la[LY_CHIME] > 0.03f)                 /* the flowers: the guitar's notes */
        for (n = 31; n >= 0; n--) {
            uint32_t hh, m = ui.mile + (uint32_t)(n >> 2) + 1u;
            float d = (float)(n >> 2) + 1.0f - ui.along - 0.25f * (float)(n & 3), r, x, s, b;
            if (d < 0.60f || d > 5.0f)
                continue;
            hh = hash(hash(2166136261u, m), (uint32_t)(n & 3) + 11u);
            r = DEPTH / d;
            x = (float)VX + (hh & 64u ? 1.0f : -1.0f) * r * (0.92f + (float)(hh >> 8 & 127u) * (1.1f / 127.0f));
            b = ui.bloom[(m * 4u + (uint32_t)n) & 15u];
            s = (r * 0.018f + 0.5f + r * 0.030f * b) * fm_minf(ui.la[LY_CHIME] * 1.3f, 1.0f);
            rowdisc(x, (float)HZ + r - r * 0.05f, s + 0.3f, s, b > 0.05f ? mix(c3(k->bloom), K_WHITE, (int)(b * 16.0f)) : c3(k->bloom), SC_H);
        }
    if (ui.la[LY_TUNE] > 0.05f) {                /* the bird: its wings beat with the notes */
        float f = ui.hv[HIT_TUNE], a = fm_clampf(ui.la[LY_TUNE] * 2.0f, 0.0f, 1.0f);
        float up = 2.6f * fm_sinf(ui.t * (3.0f + 1.0f * f)) + 4.0f * f, x = ui.birdx, y = ui.birdy;
        int j;
        for (j = -9; j <= 9; j++) {
            float t = (float)(j < 0 ? -j : j) * (1.0f / 9.0f), yy = y - up * t * (1.6f - t) * 1.0f + 1.6f * t * t;
            int32_t iy = (int32_t)yy;
            uint32_t q = (uint32_t)((yy - (float)iy) * 16.0f), z = (uint32_t)(a * 16.0f);
            px_blend((int32_t)x + j, iy, K_TEXT, (16u - q) * z / 16u);
            px_blend((int32_t)x + j, iy + 1, K_TEXT, z);
            if (t < 0.6f)
                px_blend((int32_t)x + j, iy + 2, K_TEXT, q * z / 16u);
        }
    }
}

static void shadow_text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t sh)
{
    cv_text(x + 1, y + 1, f, s, sh);
    cv_text(x, y, f, s, K_WHITE);
}
/* the piece's parts along the bottom: the lifts stand taller; what is done is filled */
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
        int x1, h = en_sckind[i] == S_LIFT ? 8 : en_sckind[i] == S_TUNE ? 5 : 3, w, y;
        acc += en_sclen[i];
        x1 = 8 + acc * 224 / tot;
        w = x1 - x - 1;
        y = SC_H + 11 - h;
        cv_rect(x, y, w < 1 ? 1 : w, h, K_LINE);
        if (at > x)
            cv_rect(x, y, at - x < w ? at - x : w, h, i == en_sc ? K_ACC : K_DIM);
        x = x1;
    }
    cv_rect(at - 1, SC_H + 2, 2, 10, K_TEXT);
}

static void draw_scene(void)
{
    const look_t *k = &LOOK[en_style_look(proj.style)];
    uint16_t sh = mix3(k->top, k->road, 0.55f);
    char t[16];
    cv_begin(240, MAIN_H, K_BG);
    draw_sky(k);
    draw_land(k);
    draw_roadside(k);
    shadow_text(8, 3, &FONT_S, en_title(en_song), sh);
    if (en_phase != PH_GAP) {
        cat_time(t, en_track_ms);
        shadow_text(232 - text_w(&FONT_S, t), 3, &FONT_S, t, sh);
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
    case B_HOME: L("ROAD PAGE"); L("TEMPO, TUNES, FUZZ, LAYERS"); break;
    case B_ENV: L("SOUND PAGE"); L("TONE, ECHO, ROOM, WARMTH"); break;
    case B_GLO: L("SETUP PAGE"); L("WIDTH, LENGTH, KEYS AS, LIGHTS"); break;
    case B_FX: L("MIX PAGE"); L("GUITAR, KEYS, BASS, DRUMS"); break;
    case B_EDIT: L("NEXT PIECE"); break;
    case B_ARP: L("NEXT PART OF THE PIECE"); break;
    case B_REC: L("HOLD: STAY IN THIS PART"); L("PRESS AGAIN TO MOVE ON"); break;
    case B_OCTDN: L("KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVE"); L("KEEP HOLDING: RESET"); L(" THIS PRESET"); break;
    case B_SEL: L("SELECT: PAGES"); L("PRESETS: CHOOSE A PRESET"); L("ALGORITHM: TUNES"); break;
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
    text_c(120, 18, &FONT_B, BTN_LABEL[ui.help - 1], K_WHITE);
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
    road_tick(dt);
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
        uint16_t bg = hot ? K_PANEL : K_BG, fill = hot ? K_ACC : mix(K_ACC, K_RED, 6);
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
 * most every 5 minutes; the count of power-ons at most hourly. Both at a quiet moment: a piece's ending or the gap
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
 * knob as it turns; a help card as it comes up; each new piece (its title, key, tempo); playing and paused; what a
 * button did (say). WHERE is the whole screen in two: the page and the header, then the piece and how far in. */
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
static void sp_track_text(void)                  /* "Kilometre 41, in A, 144 BPM" */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(en_title(en_song));
    sp_cat(", in ");
    sp_cat(EN_NOTE_NAME[en_key % 12]);
    if (en_minor)
        sp_cat(" minor");
    sp_cat(", ");
    sp_int(en_bpm);
    sp_cat(" BPM");
}
static void sp_record(void)                      /* WHERE's second part: the piece, the part it is in, how far */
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
                                         {"NEXT PART", 0}, {"PAUSED", 0}, {"PLAYING", 0}, {"HOLD", "ON"}, {"HOLD", "OFF"},
                                         {"SAVED", 0}, {"KEYS OCTAVE", "-2"}, {"KEYS OCTAVE", "-1"},
                                         {"KEYS OCTAVE", "0"}, {"KEYS OCTAVE", "+1"}, {"KEYS OCTAVE", "+2"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}, {"KEYS OCTAVE", "LOWEST"},
                                          {"KEYS OCTAVE", "HIGHEST"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    uint8_t keep_song = en_song, keep_key = en_key, keep_min = en_minor, keep_hold = en_hold_on;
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
    for (x = 0; x < 9; x++) {                    /* WHERE: playing, paused, unsaved, held, the parts of a piece */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_hold_on = (uint8_t)(x == 5);
        en_phase = (uint8_t)(x == 8 ? PH_GAP : PH_BODY);
        en_section = (uint8_t)(x % S_N);
        proj.style = (uint8_t)(x * 3 % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    for (x = 0; x < en_nsongs() * 12; x++) {     /* every piece in every key */
        en_song = (uint8_t)(x / 12);
        en_key = (uint8_t)(x % 12);
        en_minor = (uint8_t)(x / 12 % 3 == 2);
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    en_song = keep_song;
    en_key = keep_key;
    en_minor = keep_min;
    en_phase = keep_phase;
    en_section = keep_sec;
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
    for (x = 0; x <= 100; x += 5) {
        char o[12];
        en_param_text(P_TUNES, x, o);
        msg_text("TUNES", o, t);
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

/* ARRIVING: every power-on starts on another piece. The seed comes from what this start happens to read in its first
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
        h = en_track_rand(0x4C535231u, proj.starts + 1u);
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
    ui.birdy = 40.0f;
    ui.saved_t = plat_ms();
    ui.saved_track = 1u;                         /* (the piece the boot starts: nothing new to keep yet) */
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

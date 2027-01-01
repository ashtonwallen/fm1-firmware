/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOW JAM RADIO: ashtonwallen, 2027 */
/* SLOW JAM RADIO's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the next song
 *   REC            REPEAT: this song goes round      OCT- / OCT+   the keys' octave
 *   PRESETS        the preset (each kept as left)    ALGORITHM     Beat (how busy the drums are; 0: none)
 *   HOME ENV GLO   the pages: Play, Sound, Setup     FX     the Mix page (SELECT steps through them all)
 *   KNOB 1-4       the page's four values
 *   keys           play along, on the sound Keys names
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset back to
 *                  its recipe */
#include "fastmath.h"

enum { V_PLAY, V_SOUND, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Play", "Sound", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_BEAT, P_TONE, P_GLIDE},
    {P_ECHO, P_ROOM, P_SWING, P_CHORUS},
    {P_WIDTH, P_LENGTH, P_KEYS, K_LEDS},
    {P_MLEAD, P_MKEYS, P_MBASS, P_MDRUMS},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Beat", "Tone", "Glide"},
    {"Echo", "Room", "Swing", "Chorus"},
    {"Width", "Length", "Keys", "Lights"},
    {"Lead", "Keys", "Bass", "Drums"},
};

/* the screen's colours: a dark room, lamplight */
#define K_BG RGB(15, 11, 19)
#define K_PANEL RGB(44, 34, 50)
#define K_LINE RGB(70, 58, 80)
#define K_DIM RGB(158, 144, 166)
#define K_TEXT RGB(246, 236, 226)
#define K_ACC RGB(246, 168, 112)
#define K_ROSE RGB(224, 98, 124)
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
    /* the room, eased toward what plays */
    uint32_t draw_t;
    float hv[NHITS], part[4], needle[2], lamp, vol;
    uint8_t hits[NHITS];
    int8_t bg_look;                    /* the room drawn (-1: none yet) */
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
    en_skip();                                   /* on to a new song */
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
/* three bands: the header (28 px), the room (144), the knobs (68) */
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

/* ---- the room: a hi-fi on a sideboard in a dark room, a lamp on a dimmer beside it. The meters swing with the sound,
 * the four rows of lights under them are the mix's parts (lead, keys, bass, drums), the speakers move with the kick and
 * the bass, and the lamp comes up as the song fills out. Along the bottom the song's sections, the one playing filling
 * up. The room is drawn twice when a preset comes in, with the lamp out and full on; each frame mixes the two and adds
 * what moves */
#define IM_Y 20                                  /* the picture's first row, under the title */
#define IM_H 107
#define FORM_Y 129                               /* the song's sections */
#define TOP_Y 104                                /* the sideboard's top */
static uint16_t im_dark[240 * IM_H] PLAT_POOL, im_lit[240 * IM_H] PLAT_POOL;   /* (not byte-swapped) */
#define AMP_X 52
#define AMP_W 90
#define MET_Y 53
#define MET_W 36
#define MET_H 22
static const int16_t MET_X[2] = {58, 100};
#define ROW_X 63
#define ROW_Y 87
#define ROWS_N 11
#define SPK_W 36
static const int16_t SPK_X[2] = {8, 150};
#define WOOF_Y 83
#define LAMP_X 214
#define PLATE_X 146
#define PLATE_Y 25

/* a thing's light added to a pixel, a (0..1) of the colour r g b (in 5-6-5 steps) */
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

/* each preset's room: the wall, the lamp's light, the light from the street through the blinds, the meters, the wood, the
 * hi-fi's front; the lamp: a shade, a globe or a mushroom */
enum { LAMP_SHADE, LAMP_GLOBE, LAMP_DOME };
typedef struct {
    uint8_t wall[3], lamp[3], street[3], meter[3], wood[3], front[3], kind;
} look_t;
static const look_t LOOK[EN_NSTYLES] = {
    {{150, 108, 142}, {255, 176, 92}, {70, 100, 190}, {255, 206, 112}, {146, 88, 54}, {44, 42, 46}, LAMP_SHADE},
    {{178, 132, 100}, {255, 204, 138}, {96, 96, 150}, {255, 230, 176}, {176, 116, 64}, {190, 170, 136}, LAMP_DOME},
    {{100, 122, 176}, {196, 232, 150}, {60, 130, 170}, {150, 244, 138}, {110, 82, 66}, {38, 40, 46}, LAMP_GLOBE},
    {{196, 122, 130}, {255, 168, 122}, {110, 86, 170}, {134, 200, 255}, {140, 84, 62}, {178, 178, 184}, LAMP_SHADE},
    {{78, 138, 168}, {130, 216, 226}, {70, 80, 190}, {112, 186, 255}, {92, 66, 60}, {36, 38, 48}, LAMP_GLOBE},
    {{132, 130, 140}, {255, 226, 184}, {84, 112, 180}, {190, 226, 255}, {96, 62, 48}, {196, 196, 200}, LAMP_DOME},
    {{184, 172, 138}, {255, 222, 142}, {90, 120, 150}, {255, 216, 140}, {196, 152, 98}, {184, 176, 160}, LAMP_SHADE},
    {{198, 118, 78}, {255, 172, 84}, {100, 90, 160}, {255, 178, 84}, {150, 86, 46}, {184, 156, 116}, LAMP_DOME},
    {{180, 78, 78}, {255, 190, 96}, {120, 70, 150}, {168, 240, 130}, {118, 62, 44}, {40, 38, 40}, LAMP_SHADE},
    {{160, 152, 186}, {255, 210, 200}, {96, 120, 200}, {244, 240, 226}, {170, 140, 120}, {200, 200, 206}, LAMP_GLOBE},
    {{88, 98, 158}, {255, 118, 110}, {50, 120, 190}, {255, 128, 78}, {92, 64, 62}, {34, 34, 42}, LAMP_GLOBE},
    {{112, 152, 118}, {255, 196, 104}, {70, 110, 160}, {255, 222, 120}, {164, 106, 62}, {172, 156, 126}, LAMP_SHADE},
    {{140, 96, 186}, {214, 136, 255}, {60, 120, 200}, {116, 236, 214}, {104, 68, 78}, {42, 38, 52}, LAMP_DOME},
};
#define KEY_WALL 0xFFE0u                         /* what to light another way, by its colour in the drawing */
#define KEY_LAMP 0xF81Fu
#define KEY_METER 0x07FFu

static uint16_t rgb_of(const uint8_t *c, float k)
{
    int R = (int)((float)c[0] * k), G = (int)((float)c[1] * k), B = (int)((float)c[2] * k);
    R = R > 255 ? 255 : R, G = G > 255 ? 255 : G, B = B > 255 ? 255 : B;
    return RGB(R, G, B);
}

/* the things in the room, in their own colours */
static void paint_things(const look_t *L)
{
    uint16_t wood = rgb_of(L->wood, 1.0f), front = rgb_of(L->front, 1.0f), edge = rgb_of(L->front, 1.35f);
    int light = L->front[0] > 120, i, k;
    uint16_t dark = RGB(26, 24, 28), knob = light ? RGB(226, 222, 214) : RGB(104, 102, 108), mark = light ? dark : RGB(230, 226, 216);
    int32_t x, y;
    cv_rect(0, IM_Y, 240, TOP_Y - IM_Y, KEY_WALL);
    /* the dimmer on the wall */
    cv_round(PLATE_X, PLATE_Y, 11, 18, 2, RGB(226, 218, 200));
    cv_rect(PLATE_X + 5, PLATE_Y + 3, 1, 12, RGB(90, 84, 80));
    /* the sideboard: its top, two doors */
    cv_rect(0, TOP_Y, 240, 3, rgb_of(L->wood, 1.45f));
    cv_rect(0, TOP_Y + 3, 240, IM_Y + IM_H - TOP_Y - 3, wood);
    for (y = TOP_Y + 5; y < IM_Y + IM_H; y += 3)     /* the grain */
        for (x = (y * 37) % 23; x < 240; x += 23 + (x * 7 + y) % 19)
            cv_rect(x, y, 9 + (x + y) % 13, 1, rgb_of(L->wood, 0.90f));
    cv_rect(79, TOP_Y + 3, 1, 24, rgb_of(L->wood, 0.45f));
    cv_rect(160, TOP_Y + 3, 1, 24, rgb_of(L->wood, 0.45f));
    /* the speakers */
    for (k = 0; k < 2; k++) {
        x = SPK_X[k];
        cv_rect(x + 2, TOP_Y, SPK_W - 2, 1, rgb_of(L->wood, 0.5f));
        cv_round(x, 44, SPK_W, TOP_Y - 44, 2, rgb_of(L->wood, 0.80f));
        cv_rect(x + 3, 47, SPK_W - 6, TOP_Y - 50, RGB(46, 44, 50));
        disc((float)x + 18.0f, 58.0f, 7.0f, RGB(84, 82, 88));
        disc((float)x + 18.0f, 58.0f, 5.4f, RGB(36, 34, 40));
        disc((float)x + 18.0f, (float)WOOF_Y, 15.0f, RGB(104, 102, 108));
        disc((float)x + 18.0f, (float)WOOF_Y, 13.4f, RGB(30, 28, 34));
    }
    /* the amplifier, its meters; under it the unit with the lights and the volume */
    cv_rect(AMP_X + 2, TOP_Y, AMP_W - 2, 1, rgb_of(L->wood, 0.5f));
    cv_round(AMP_X, 48, AMP_W, 34, 2, front);
    cv_rect(AMP_X + 2, 48, AMP_W - 4, 1, edge);
    cv_round(AMP_X, 83, AMP_W, TOP_Y - 84, 2, front);
    cv_rect(AMP_X + 2, 83, AMP_W - 4, 1, edge);
    cv_rect(AMP_X + 6, TOP_Y - 1, 8, 1, dark);
    cv_rect(AMP_X + AMP_W - 14, TOP_Y - 1, 8, 1, dark);
    for (k = 0; k < 2; k++) {
        cv_round(MET_X[k] - 1, MET_Y - 1, MET_W + 2, MET_H + 2, 2, dark);
        cv_rect(MET_X[k], MET_Y, MET_W, MET_H, KEY_METER);
    }
    for (i = 0; i < 5; i++)
        cv_rect(AMP_X + 30 + i * 7, 78, 3, 2, i == 2 ? mark : knob);
    cv_round(ROW_X - 6, ROW_Y - 2, ROWS_N * 4 + 8, 18, 2, RGB(16, 15, 20));
    disc(126.0f, 93.5f, 8.0f, dark);
    disc(126.0f, 93.5f, 7.0f, knob);
    /* the lamp */
    if (L->kind == LAMP_SHADE) {
        for (y = 40; y < 64; y++) {
            int32_t w = 11 + (y - 40) / 3;
            cv_rect(LAMP_X - w, y, 2 * w, 1, KEY_LAMP);
        }
        cv_rect(LAMP_X - 1, 64, 3, 36, RGB(176, 150, 104));
        for (y = -8; y <= 8; y++)                /* (hard edges over the wall: its colour here is only a mark) */
            for (x = -8; x <= 8; x++)
                if (x * x + y * y <= 68)
                    cv_rect(LAMP_X + x, 89 + y, 1, 1, RGB(190, 182, 172));
        disc((float)LAMP_X - 2.0f, 86.0f, 2.2f, RGB(240, 234, 226));
        cv_round(LAMP_X - 8, TOP_Y - 4, 17, 4, 2, RGB(176, 150, 104));
    } else if (L->kind == LAMP_GLOBE) {
        for (y = -16; y <= 16; y++)
            for (x = -16; x <= 16; x++)
                if (x * x + y * y <= 16 * 16 + 8)
                    cv_rect(LAMP_X + x, 80 + y, 1, 1, KEY_LAMP);
        cv_round(LAMP_X - 9, TOP_Y - 9, 19, 9, 2, RGB(150, 128, 96));
    } else {
        for (y = 52; y < 70; y++) {
            float h = (float)(70 - y) / 18.0f;
            int32_t w = (int32_t)(21.0f * fm_sqrtf(1.0f - h * h) + 0.5f);
            cv_rect(LAMP_X - w, y, 2 * w + 1, 1, KEY_LAMP);
        }
        for (y = 70; y < TOP_Y; y++) {
            int32_t w = 3 + (y > 90 ? (y - 90) * (y - 90) / 26 : 0);
            cv_rect(LAMP_X - w, y, 2 * w + 1, 1, RGB(212, 204, 190));
        }
    }
}

static uint16_t dithered(float r, float g, float b, int32_t x, int32_t y)   /* 0..255 floats to 5-6-5, no bands */
{
    static const uint8_t BAY[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    float t = ((float)BAY[(y & 3) * 4 + (x & 3)] + 0.5f) * (1.0f / 16.0f);
    int R = (int)(r * (31.0f / 255.0f) + t), G = (int)(g * (63.0f / 255.0f) + t), B = (int)(b * (31.0f / 255.0f) + t);
    R = R > 31 ? 31 : R, G = G > 63 ? 63 : G, B = B > 31 ? 31 : B;
    return (uint16_t)(R << 11 | G << 5 | B);
}

static void bg_build(int look)
{
    const look_t *L = &LOOK[look];
    float ly = L->kind == LAMP_SHADE ? 54.0f : L->kind == LAMP_GLOBE ? 80.0f : 66.0f;
    int32_t x, y;
    int i;
    cv_begin(240, MAIN_H, K_BG);
    paint_things(L);
    for (y = IM_Y; y < IM_Y + IM_H; y++)
        for (x = 0; x < 240; x++) {
            uint32_t c = swap16(cv_px[y * 240 + x]), o = (uint32_t)((y - IM_Y) * 240 + x);
            float a[3], d[3], l[3], dx = (float)(x - LAMP_X), dy = (float)y - ly, lamp, st = 0.0f, top = 1.0f, halo = 0.0f;
            if (c == KEY_LAMP) {                 /* the lamp itself: brighter in its middle */
                float e = L->kind == LAMP_GLOBE ? 1.08f - 0.0020f * (dx * dx + dy * dy) : 1.06f - 0.030f * fm_fabsf(dx) + 0.004f * dy;
                for (i = 0; i < 3; i++) {
                    l[i] = (0.55f * (float)L->lamp[i] + 120.0f) * fm_clampf(e, 0.3f, 1.1f);
                    d[i] = 0.46f * (float)L->lamp[i] * fm_clampf(e, 0.3f, 1.1f);
                }
                im_dark[o] = dithered(d[0], d[1], d[2], x, y);
                im_lit[o] = dithered(l[0], l[1], l[2], x, y);
                continue;
            }
            for (i = 0; i < 2; i++) {            /* the meters' own light, on the front around them too */
                float mx = (float)(x - MET_X[i] - MET_W / 2), my = (float)(y - MET_Y - MET_H + 4), m2 = mx * mx + my * my * 1.6f;
                halo += 1.0f / (1.0f + m2 * 0.006f) * (c == KEY_METER ? 0.86f : 0.0f) + (m2 < 2400.0f ? 0.16f * (1.0f - m2 * (1.0f / 2400.0f)) : 0.0f);
            }
            if (c == KEY_METER) {
                for (i = 0; i < 3; i++)
                    l[i] = (float)L->meter[i] * fm_minf(halo, 1.0f);
                im_dark[o] = im_lit[o] = dithered(l[0], l[1], l[2], x, y);
                continue;
            }
            if (c == KEY_WALL) {
                float u = (float)x - 0.30f * (float)(y - IM_Y), v = (float)y + 0.16f * (float)x, e;
                a[0] = (float)L->wall[0], a[1] = (float)L->wall[1], a[2] = (float)L->wall[2];
                v -= 7.0f * (float)(int)(v * (1.0f / 7.0f));
                e = fm_clampf((u - 12.0f) * 0.12f, 0.0f, 1.0f) * fm_clampf((136.0f - u) * 0.06f, 0.0f, 1.0f);
                st = 0.62f * e * fm_clampf(1.9f - 0.8f * fm_fabsf(v - 3.5f), 0.0f, 1.0f);   /* the street, through the blinds */
                top = fm_clampf((float)(y - IM_Y) * (1.0f / 22.0f), 0.0f, 1.0f);
            } else {
                a[0] = (float)(c >> 11) * 8.2f, a[1] = (float)(c >> 5 & 63u) * 4.05f, a[2] = (float)(c & 31u) * 8.2f;
                st = 0.10f;
            }
            {                                    /* the lamp: a shade throws it up and down */
                float d2 = dx * dx + dy * dy * 1.25f, cone = 1.0f;
                if (L->kind == LAMP_SHADE && c == KEY_WALL)
                    cone = 0.42f + 0.58f * fm_clampf((fm_fabsf(dy) * 1.1f - fm_fabsf(dx) + 22.0f) * 0.05f, 0.0f, 1.0f);
                if (L->kind == LAMP_DOME)        /* (a dome only down, and softly) */
                    cone = fm_clampf(0.80f + 0.022f * (dy - 0.25f * fm_fabsf(dx)), 0.34f, 1.0f);
                lamp = cone * 1.25f / (1.0f + d2 * (1.0f / 2600.0f));
                if (y >= TOP_Y + 3)              /* the sideboard's front, out of the light */
                    lamp *= 0.95f - 0.022f * (float)(y - TOP_Y);
            }
            for (i = 0; i < 3; i++) {
                static const float AMB[3] = {0.13f, 0.14f, 0.19f};
                float s = a[i] * (1.0f / 255.0f), b = a[i] * AMB[i] + s * st * (float)L->street[i] + s * halo * (float)L->meter[i];
                d[i] = top * b;
                l[i] = top * (b + s * lamp * (float)L->lamp[i]);
            }
            im_dark[o] = dithered(d[0], d[1], d[2], x, y);
            im_lit[o] = dithered(l[0], l[1], l[2], x, y);
        }
    /* the meters' scales: an arc of marks, the last ones red */
    for (i = 0; i < 2; i++) {
        int k;
        for (k = 0; k < 9; k++) {
            float an = -0.80f + 0.20f * (float)k, sx = fm_sinf(an), sy = fm_cosf(an), r;
            uint16_t ink = k > 6 ? RGB(178, 36, 30) : RGB(60, 42, 30);
            for (r = 19.0f; r < 21.6f; r += 0.5f) {
                int32_t px = MET_X[i] + MET_W / 2 + (int32_t)fm_floorf(sx * r + 0.5f), py = MET_Y + MET_H + 1 - (int32_t)(sy * r + 0.5f);
                if (py >= MET_Y && py < MET_Y + MET_H && px >= MET_X[i] && px < MET_X[i] + MET_W)
                    im_dark[(py - IM_Y) * 240 + px] = im_lit[(py - IM_Y) * 240 + px] = ink;
            }
        }
    }
}

/* the room with the lamp at lv (0..1), into the canvas */
static void draw_room(float lv)
{
    uint32_t t0 = (uint32_t)(lv * 32.0f + 0.25f), t1 = (uint32_t)(lv * 32.0f + 0.75f), i, n = 240u * IM_H;
    uint16_t *q = cv_px + 240 * IM_Y;
    for (i = 0; i < n; i++) {
        uint32_t t = ((i ^ i / 240u) & 1u) ? t1 : t0, a = im_dark[i], b = im_lit[i];
        a = (a | a << 16) & 0x07E0F81Fu;
        b = (b | b << 16) & 0x07E0F81Fu;
        a = ((a * (32u - t) + b * t) >> 5) & 0x07E0F81Fu;
        q[i] = swap16((uint16_t)(a | a >> 16));
    }
}

static void draw_hifi(const look_t *L)
{
    static const uint8_t COL[4][3] = {{250, 178, 104}, {232, 110, 132}, {108, 168, 240}, {226, 222, 206}};
    int i, k;
    float mr = (float)L->meter[0] * (1.0f / 8.0f), mg = (float)L->meter[1] * 0.25f, mb = (float)L->meter[2] * (1.0f / 8.0f);
    for (i = 0; i < 2; i++) {                    /* the needles */
        float cx = (float)(MET_X[i] + MET_W / 2), a = -0.86f + 1.72f * ui.needle[i], s = fm_sinf(a), c = fm_cosf(a);
        glow(cx, (float)(MET_Y + MET_H), 20.0f, 0.18f * ui.needle[i], mr, mg, mb);
        rod(cx + s * 3.0f, 78.0f - c * 3.0f, cx + s * 20.0f, 78.0f - c * 20.0f, 0.45f, RGB(34, 22, 20), (float)(MET_Y + MET_H) - 1.0f);
    }
    for (i = 0; i < 4; i++) {                    /* a row of lights for each part */
        uint16_t full = RGB(COL[i][0], COL[i][1], COL[i][2]);
        int32_t y = ROW_Y + i * 4;
        float n = ui.part[i] * (float)ROWS_N;
        cv_rect(ROW_X - 4, y, 2, 2, mix(RGB(30, 28, 34), full, 10));
        for (k = 0; k < ROWS_N; k++)
            cv_rect(ROW_X + k * 4, y, 3, 2, mix(RGB(34, 32, 40), full, q16(n - (float)k)));
    }
    {                                            /* the volume: the FM-1's own MASTER knob */
        float a = -2.35f + 4.7f * ui.vol, s = fm_sinf(a), c = fm_cosf(a);
        rod(126.0f + s * 2.5f, 93.5f - c * 2.5f, 126.0f + s * 6.0f, 93.5f - c * 6.0f, 0.6f, L->front[0] > 120 ? RGB(40, 36, 40) : RGB(236, 230, 218), 999.0f);
    }
    cv_rect(AMP_X + 7, 78, 2, 2, en_playing ? RGB(255, 84, 60) : RGB(84, 30, 28));
}

static void draw_speakers(void)
{
    float push = 1.5f * ui.hv[HIT_KICK] + 1.2f * ui.part[2], hat = ui.hv[HIT_HAT];
    int k;
    for (k = 0; k < 2; k++) {
        float cx = (float)SPK_X[k] + 18.0f, cy = (float)WOOF_Y, r = 9.6f + push;
        uint16_t cone = mix(RGB(44, 41, 48), RGB(92, 84, 90), q16(0.22f + 0.5f * ui.lamp + 0.12f * push));
        disc(cx, cy, r, cone);
        disc(cx, cy, r - 1.6f, mix(cone, RGB(18, 16, 20), 5));
        disc(cx, cy, 4.2f + 0.5f * push, mix(cone, RGB(210, 200, 196), 3));
        disc(cx, 58.0f, 2.6f, mix(cone, RGB(236, 228, 220), q16(0.18f + 0.4f * hat)));
    }
}

/* a key's name as it is usually written: C# minor, but Db major */
static const char *key_name(void)
{
    int k = en_key % 12;
    return en_mode != MODE_MAJ && (k == 1 || k == 8) ? k == 1 ? "C#" : "G#" : EN_NOTE_NAME[k];
}

/* the song's title, its key and mode; where it is, and the time, on the right */
static void draw_top(void)
{
    char t[40], *e;
    int32_t w;
    cv_text(6, 0, &FONT_S, en_title(en_tune), en_playing ? K_TEXT : K_DIM);
    e = cat_s(t, key_name());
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

/* the sections along the bottom, as wide as they are long: the one playing fills as its bars go by */
static uint16_t sec_col(int s)
{
    static const uint8_t C[S_N][3] = {{128, 118, 142}, {236, 160, 104}, {240, 198, 110}, {226, 96, 124}, {112, 150, 232},
                                      {128, 118, 142}, {128, 118, 142}, {62, 56, 78}};
    const uint8_t *c = C[s >= 0 && s < S_N ? s : 0];
    return RGB(c[0], c[1], c[2]);
}
static void draw_form(void)
{
    int n = en_nsec, i, now = en_phase == PH_GAP ? n : en_phase == PH_END || en_section == S_END ? n : en_sec, tot = 0, at = 0;
    cv_rect(0, FORM_Y - 2, 240, MAIN_H - FORM_Y + 2, K_BG);
    if (n < 1 || n > EN_MAXSEC)
        return;
    for (i = 0; i < n; i++)
        tot += en_flen[i];
    if (tot < 1)
        return;
    for (i = 0; i < n; i++) {
        int32_t x = 4 + at * 232 / tot, w0;
        uint16_t c = sec_col(en_form[i]);
        at += en_flen[i];
        w0 = 4 + at * 232 / tot - x - 1;
        if (w0 < 2)
            w0 = 2;
        cv_round(x, FORM_Y + 2, w0, 9, 2, mix(K_BG, c, i < now ? 10 : 5));
        if (i == now) {
            float p = ((float)en_bar + (float)(en_step + 1) / (float)en_nstep) / (float)(en_nbar ? en_nbar : 1);
            int32_t f = (int32_t)(fm_clampf(p, 0.0f, 1.0f) * (float)w0 + 0.5f);
            cv_rect(x, FORM_Y, w0, 1, c);
            cv_rect(x, FORM_Y + 12, w0, 1, c);
            if (f > 0)
                cv_round(x, FORM_Y + 2, f, 9, 2, en_playing ? c : mix(K_BG, c, 10));
        }
    }
}

static void draw_scene(void)
{
    int look = en_style_look(proj.style) % EN_NSTYLES;
    int32_t y;
    if (ui.bg_look != look) {
        bg_build(look);
        ui.bg_look = (int8_t)look;
    }
    cv_begin(240, MAIN_H, K_BG);
    draw_room(ui.lamp);
    y = PLATE_Y + 12 - (int32_t)(ui.lamp * 10.0f + 0.5f);      /* the dimmer's slider, where the lamp is */
    cv_rect(PLATE_X + 3, y, 5, 3, mix(RGB(70, 62, 62), RGB(255, 236, 204), q16(0.25f + 0.75f * ui.lamp)));
    draw_speakers();
    draw_hifi(&LOOK[look]);
    draw_top();
    draw_form();
}

/* what moves, eased toward what plays */
static void scene_tick(float dt)
{
    float goal, lv;
    int i;
    for (i = 0; i < NHITS; i++) {
        uint8_t h = en_hits[i];
        if (h != ui.hits[i]) {
            ui.hits[i] = h;
            ui.hv[i] = 1.0f;
        } else {
            ui.hv[i] = fm_maxf(0.0f, ui.hv[i] - dt * 6.0f);
        }
    }
    for (i = 0; i < 4; i++) {
        lv = fm_clampf(en_part[i], 0.0f, 1.0f);
        ui.part[i] += (lv - ui.part[i]) * fm_minf(dt * (lv > ui.part[i] ? 16.0f : 6.0f), 1.0f);
    }
    for (i = 0; i < 2; i++) {
        lv = fm_clampf(i ? en_vu_r : en_vu_l, 0.0f, 1.0f);
        ui.needle[i] += (lv - ui.needle[i]) * fm_minf(dt * (lv > ui.needle[i] ? 9.0f : 5.0f), 1.0f);
    }
    /* the lamp: up as the song fills out, a little more with Tone; down low at rest */
    goal = !en_playing ? 0.10f : en_phase == PH_GAP ? 0.22f : 0.30f + 0.0062f * (float)en_heat + 0.0036f * (float)(proj.par[P_TONE] - 50);
    ui.lamp += (fm_clampf(goal, 0.06f, 1.0f) - ui.lamp) * fm_minf(dt * 0.9f, 1.0f);
    ui.vol += ((float)plat_master() * (1.0f / 4095.0f) - ui.vol) * fm_minf(dt * 8.0f, 1.0f);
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
    case B_HOME: L("THE PLAY PAGE"); L("TEMPO, BEAT, TONE, GLIDE"); L("FROM THE MIX: BACK"); break;
    case B_ENV: L("THE SOUND"); L("ECHO, ROOM, SWING,"); L(" CHORUS"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, LENGTH, KEYS,"); L(" LIGHTS"); break;
    case B_FX: L("THE MIX"); L("LEAD, KEYS, BASS, DRUMS"); L("SAME FOR EVERY PRESET"); L("HOME: BACK"); break;
    case B_EDIT: L("THE NEXT SONG:"); L("THIS ONE FADES OUT"); break;
    case B_REC: L("REPEAT: THIS SONG"); L(" GOES ROUND AGAIN"); L("PRESS AGAIN: IT ENDS"); break;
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
 * most every 5 minutes, at a quiet moment: a song's last chord or the break after it, or resting; after half an hour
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
 * knob as it turns; a help card as it comes up; each new song (its title, key, tempo); playing and paused; what a
 * button did (say). WHERE is the whole screen in two: the page and the header, then the song and where it is. */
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
static void sp_track_text(void)                  /* "Song 12, Ring Twice. E minor, 67 BPM" */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Song ");
    sp_int(en_track_no);
    sp_cat(", ");
    sp_cat(en_title(en_tune));
    sp_cat(". ");
    sp_cat(key_name());
    sp_cat(" ");
    sp_cat(en_mode_name(en_mode));
    sp_cat(", ");
    sp_int(en_bpm);
    sp_cat(" BPM");
}
static void sp_record(void)                      /* WHERE's second part: the song, its section, how far in */
{
    char t[12];
    sp_track_text();
    if (en_phase == PH_GAP) {
        sp_cat(". Between songs");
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
    for (x = 0; x < en_ntunes() * 2; x++) {      /* the songs: their titles, keys, modes and tempos */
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
        h = en_track_rand(0x534A5231u, proj.starts + 1u);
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

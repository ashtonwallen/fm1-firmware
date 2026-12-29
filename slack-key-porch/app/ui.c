/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLACK KEY PORCH: ashtonwallen, 2026 */
/* SLACK KEY PORCH's UI: the panel and the screen (from AMB-1's: its knobs, help cards, messages and screen reader).
 * Part of the unity build (after gfx.c and project.c); the host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   the next piece (a short close, then the quiet)
 *   REC            REPEAT: the piece plays on        OCT- / OCT+   the keys' octave
 *   PRESETS        the style (each kept as left)     ALGORITHM     Tone
 *   HOME ENV GLO FX   the pages: Song, Hands, Porch, Mix (SELECT steps through them)
 *   KNOB 1-4       the page's four values
 *   keys           play along on the guitar
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the style back to
 *                  its recipe */
#include "fastmath.h"

enum { V_SONG, V_HANDS, V_PORCH, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Song", "Hands", "Porch", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_FULL, P_TONE, P_LILT},
    {P_DYN, P_ORN, P_RING, P_RUBATO},
    {P_BODY, P_OUT, P_LENGTH, K_LEDS},
    {P_MEL, P_BASS, P_CHIME, P_PORCH},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Fullness", "Tone", "Lilt"},
    {"Dynamics", "Slides", "Ring", "Rubato"},
    {"Body", "Outdoors", "Length", "Lights"},
    {"Melody", "Bass", "Chimes", "Porch"},
};

/* the screen's colours: a porch at dusk: deep plum and indigo, lamp gold, a sea green */
#define K_BG RGB(14, 13, 26)
#define K_PANEL RGB(40, 36, 62)
#define K_LINE RGB(70, 64, 98)
#define K_DIM RGB(168, 160, 188)
#define K_TEXT RGB(250, 240, 222)
#define K_ACC RGB(255, 190, 104)
#define K_SOFT RGB(126, 206, 190)
#define K_LOW RGB(214, 84, 60)                 /* the battery at one bar or none */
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
    uint32_t saved_track;              /* the piece the last save kept */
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
static void set_style(int i)                    /* the style playing kept as it is; style i as it was left */
{
    project_style(i);
    project_apply();
    en_skip();                                   /* on to a new piece in the new style */
    if (!en_playing)
        en_play(1);
    sp_tp.playing = 1;
    say_as("STYLE", en_style_name(proj.style), 0);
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
            ui.saved_track = en_track_no;
            say("SAVED", 0);
        } else {
            warn("NOT SAVED", "FLASH ERROR");
        }
        break;
    default: break;
    }
}

/* MIDI in (USB and the TRS jack): notes play along on the guitar */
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
        ui.reset_done = 1;                       /* held: the style back to its recipe (not saved) */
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
/* three bands: the header (28 px), the porch (144), the knobs (68) */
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

/* the header: the style in a tag; on the right the battery, the tempo, REPEAT, unsaved */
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
        if (!en_playing) {                       /* resting: two bars */
            x -= 14;
            cv_rect(x, 9, 3, 10, K_DIM);
            cv_rect(x + 5, 9, 3, 10, K_DIM);
        }
        if (en_repeat_on) {
            x -= text_w(&FONT_XS, "REPEAT") + 14;
            cv_round(x, 7, text_w(&FONT_XS, "REPEAT") + 8, 15, 5, K_ACC);
            cv_text(x + 4, 7, &FONT_XS, "REPEAT", K_BG);
        }
        {                                        /* the style in its tag: the bold face, or the plain one if tight */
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

/* ---- the porch at dusk: the sky going from the last gold to stars as the piece goes on, the sea under a headland, and
 * across the porch rail the guitar's six strings (the first at the top), their open notes at the left. A plucked
 * string lights from the finger to the right in its part's colour (the melody gold, the bass ember red, the chimes
 * pale sea green, the keys violet), swings, and calms as it fades. A harmonic also lights a star. Outside: the surf's
 * white line running in and out with its sound, rain, or fireflies for the crickets. Over the sky: the piece, its
 * tuning, the chord now, large */
#define HORIZON 74
#define RAIL_Y 86                        /* the rail: the strings' board */
#define STR_Y0 94                        /* the first string; the sixth 45 px below */
#define STR_DY 9
#define NUT_X 22
#define SCALE_L 384.0f                   /* the fourteenth fret near the right edge */

static uint16_t part_col(int part)
{
    static const uint16_t C[4] = {RGB(255, 206, 110), RGB(244, 112, 66), RGB(150, 240, 220), RGB(196, 160, 255)};
    return C[part & 3];
}
static float fret_x(float f) { return (float)NUT_X + SCALE_L * (1.0f - fm_exp2f(-f * (1.0f / 12.0f))); }
static int32_t str_y(int s) { return STR_Y0 + (5 - s) * STR_DY; }   /* string 0 (the sixth) at the bottom */
static uint32_t shuffle(uint32_t v)              /* a scatter for stars, drops and fireflies */
{
    v = (v ^ 61u) ^ (v >> 16);
    v *= 9u;
    v ^= v >> 4;
    v *= 0x27D4EB2Du;
    return v ^ v >> 15;
}

static float str_amp[6], keys_amp;
static uint8_t str_part[6], str_fret[6], str_harm[6];
static void strings_now(void)                    /* each string's latest note, as loud as it is now */
{
    uint32_t now = en_now_ms, i, w = en_log_w;
    int s;
    keys_amp = 0.0f;
    for (s = 0; s < 6; s++)
        str_amp[s] = 0.0f;
    for (i = w > EN_NLOG ? w - EN_NLOG : 0u; i != w; i++) {
        en_logn_t l = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        float a, tau;
        uint32_t off;
        if (!l.on || (int32_t)(now - l.on) < 0)
            continue;
        tau = (l.tau ? (float)l.tau : 1000.0f) * 2.2f;
        off = l.off && (int32_t)(l.off - l.on) >= 0 && (int32_t)(now - l.off) >= 0 ? l.off : 0u;
        a = fm_sqrtf((float)l.vel * (1.0f / 127.0f)) * 1.25f;
        a *= off ? fm_expf(-(float)(off - l.on) / tau) * fm_expf(-(float)(now - off) / 110.0f)
                 : fm_expf(-(float)(now - l.on) / tau);
        if (l.str >= 6) {
            keys_amp = fm_maxf(keys_amp, a);
            continue;
        }
        str_amp[l.str] = a;                      /* (the latest on a string is what it plays) */
        str_part[l.str] = l.part;
        str_fret[l.str] = l.fret;
        str_harm[l.str] = l.harm;
    }
}

static void draw_sky(void)
{
    /* the dusk, in four steps: at the top, in the middle, at the horizon */
    static const uint16_t P[4][3] = {{RGB(46, 38, 82), RGB(150, 74, 96), RGB(255, 178, 96)},
                                     {RGB(34, 30, 74), RGB(112, 56, 104), RGB(240, 124, 92)},
                                     {RGB(22, 22, 58), RGB(58, 42, 92), RGB(150, 78, 112)},
                                     {RGB(10, 12, 36), RGB(22, 26, 62), RGB(48, 52, 96)}};
    uint32_t now = en_now_ms, i;
    float u = en_track_len_ms ? fm_clampf((float)en_track_ms / (float)en_track_len_ms, 0.0f, 1.0f) * 3.0f : 0.0f;
    int k = (int)u, y, t, x, amb = en_style_amb(proj.style), wet = proj.par[P_OUT] > 0 && proj.par[P_PORCH] > 0;
    uint16_t c[3], sea0, sea1;
    float sw = en_swell;
    if (k > 2)
        k = 2;
    t = q16(u - (float)k);
    for (i = 0; i < 3; i++)
        c[i] = mix(P[k][i], P[k + 1][i], t);
    if (amb == AM_RAIN && wet)
        for (i = 0; i < 3; i++)
            c[i] = mix(c[i], RGB(64, 68, 92), 7);
    for (y = 0; y < HORIZON; y++)
        cv_rect(0, y, 240, 1, y < 40 ? mix(c[0], c[1], y * 16 / 40) : mix(c[1], c[2], (y - 40) * 16 / (HORIZON - 40)));
    if (u < 1.5f) {                              /* the sun going down */
        float sy = (float)HORIZON - 9.0f + u * 14.0f;
        for (y = -11; y <= 11; y++)
            for (x = -11; x <= 11; x++) {
                float d = fm_sqrtf((float)(x * x + y * y));
                if (sy + (float)y < (float)HORIZON)
                    px_blend(66 + x, (int32_t)sy + y, RGB(255, 226, 160), (uint32_t)(fm_clampf(10.5f - d, 0.0f, 1.0f) * 15.0f));
            }
    }
    for (i = 0; i < 34u; i++) {                  /* the stars, out one by one */
        uint32_t h = shuffle(i * 77u + 5u);
        float a = fm_clampf((u - 1.2f) * 1.4f - (float)(i % 17u) * 0.09f, 0.0f, 1.0f);
        a *= 0.6f + 0.4f * fm_sin_turns((float)((now + h % 5000u) % 5000u) * 0.0002f);
        if (a > 0.0f && !(amb == AM_RAIN && wet))
            px_blend((int32_t)(h % 240u), (int32_t)(h >> 9) % 62, RGB(255, 246, 226), (uint32_t)(a * 13.0f));
    }
    for (i = en_log_w > 24u ? en_log_w - 24u : 0u; i != en_log_w; i++) {   /* a harmonic: a star of its own */
        en_logn_t l = *(const en_logn_t *)&EN_LOG[i % EN_NLOG];
        uint32_t age = now - l.on;
        if (l.harm && l.on && age < 3200u) {
            float a = (1.0f - (float)age / 3200.0f), r = 2.0f + 2.5f * a;
            int32_t sx = 118 + (int32_t)(l.str * 27u + l.note * 7u) % 112, sy = 34 + (int32_t)(5u - l.str % 6u) * 7;
            int q_ = (int)(a * 15.0f), d;
            for (d = 1; d <= (int)(r * 2.0f); d++) {
                uint32_t al = (uint32_t)(q_ * ((int)(r * 2.0f) + 1 - d) / ((int)(r * 2.0f) + 1));
                px_blend(sx + d, sy, RGB(190, 255, 240), al), px_blend(sx - d, sy, RGB(190, 255, 240), al);
                px_blend(sx, sy + d, RGB(190, 255, 240), al), px_blend(sx, sy - d, RGB(190, 255, 240), al);
            }
            disc((float)sx + 0.5f, (float)sy + 0.5f, 1.0f + a, mix(c[1], RGB(236, 255, 250), q_));
        }
    }
    /* the headland, two ridges */
    for (x = 118; x < 240; x++) {
        float v = (float)(x - 118) * (1.0f / 122.0f);
        int32_t h1 = (int32_t)(20.0f * v * (1.4f - 0.4f * v) + 2.5f * fm_sin_turns(v * 2.3f) + 1.2f * fm_sin_turns(v * 7.1f + 0.3f));
        int32_t h2 = (int32_t)(12.0f * (v - 0.35f) * 1.6f + 1.5f * fm_sin_turns(v * 4.0f + 0.2f));
        if (h1 > 0)
            cv_rect(x, HORIZON - h1, 1, h1, mix(c[1], K_BG, 9));
        if (h2 > 0)
            cv_rect(x, HORIZON - h2, 1, h2, mix(c[0], K_BG, 11));
    }
    /* the sea: the sky's colour lying on it, glints, the white line of the surf */
    sea0 = mix(c[2], RGB(18, 40, 70), 10), sea1 = mix(c[0], RGB(8, 20, 40), 10);
    for (y = HORIZON; y < RAIL_Y; y++)
        cv_rect(0, y, 240, 1, mix(sea0, sea1, (y - HORIZON) * 16 / (RAIL_Y - HORIZON)));
    for (i = 0; i < 26u; i++) {
        uint32_t h = shuffle(i * 131u + now / 700u * 7u);
        int32_t gx = u < 2.0f && i < 14u ? 66 + (int32_t)(h % 41u) - 20 : (int32_t)(h % 240u);
        cv_rect(gx, HORIZON + 1 + (int32_t)(i % 8u), 3 + (int32_t)(h >> 12) % 5, 1, mix(sea0, c[2], i < 14u ? 12 : 6));
    }
    if (amb == AM_SURF && wet)
        for (x = 0; x < 240; x++) {
            float w = fm_sin_turns((float)x * 0.011f + 0.1f) * 1.5f + fm_sin_turns((float)x * 0.037f) * 0.8f;
            int32_t yy = RAIL_Y - 2 - (int32_t)(sw * 6.0f + w * (0.3f + sw));
            uint32_t al = (uint32_t)(4.0f + 11.0f * sw);
            if (yy > HORIZON + 1 && yy < RAIL_Y) {
                px_blend(x, yy, RGB(240, 246, 244), al);
                px_blend(x, yy + 1, RGB(200, 224, 226), al / 2u);
            }
        }
    if (amb == AM_RAIN && wet)
        for (i = 0; i < 46u; i++) {
            uint32_t h = shuffle(i * 911u), per = 520u + h % 260u;
            int32_t ry = (int32_t)(((now + (h >> 7)) % per) * 96u / per) - 8, rx = (int32_t)((h >> 5) % 250u) - ry / 8, d;
            for (d = 0; d < 6; d++)
                if (ry + d < RAIL_Y)
                    px_blend(rx - d / 4, ry + d, RGB(190, 206, 228), 4u);
        }
    if (amb == AM_CRICKET && wet)
        for (i = 0; i < 7u; i++) {               /* fireflies, low over the rail */
            uint32_t h = shuffle(i * 37u + 3u);
            float ph = (float)((now + h % 9000u) % 9000u) * (1.0f / 9000.0f), a = fm_sin_turns(ph * 2.0f);
            float fx = (float)(h % 220u) + 10.0f + 9.0f * fm_sin_turns(ph), fy = 66.0f + (float)((h >> 9) % 14u) + 4.0f * fm_sin_turns(ph + 0.25f);
            if (a > 0.0f) {
                px_blend((int32_t)fx, (int32_t)fy, RGB(236, 255, 150), (uint32_t)(a * 15.0f));
                px_blend((int32_t)fx + 1, (int32_t)fy, RGB(236, 255, 150), (uint32_t)(a * 6.0f));
                px_blend((int32_t)fx - 1, (int32_t)fy, RGB(236, 255, 150), (uint32_t)(a * 6.0f));
                px_blend((int32_t)fx, (int32_t)fy - 1, RGB(236, 255, 150), (uint32_t)(a * 6.0f));
                px_blend((int32_t)fx, (int32_t)fy + 1, RGB(236, 255, 150), (uint32_t)(a * 6.0f));
            }
        }
}

static void draw_strings(void)
{
    uint32_t now = en_now_ms;
    int s, f, cap = en_capo;
    float glow = 0.0f, body = (float)proj.par[P_BODY] * 0.01f;
    uint16_t wood = mix(RGB(60, 32, 28), RGB(76, 54, 40), q16(body)), edge = mix(wood, RGB(232, 170, 110), 6);
    const char *nm = en_tuning_notes(en_tuning);
    char on[6][3];
    for (s = 0; s < 6; s++) {                    /* the open notes' names */
        int k = 0;
        while (*nm == ' ')
            nm++;
        while (*nm && *nm != ' ' && k < 2)
            on[s][k++] = *nm++;
        on[s][k] = 0;
        glow = fm_maxf(glow, str_amp[s]);
    }
    edge = mix(edge, K_ACC, q16(glow * 0.35f + keys_amp * 0.4f));
    cv_rect(0, RAIL_Y, 240, MAIN_H - RAIL_Y, wood);
    cv_rect(0, RAIL_Y, 240, 2, edge);
    for (f = 0; f < 4; f++)                      /* the grain */
        cv_rect(0, RAIL_Y + 9 + f * 13, 240, 1, mix(wood, K_BG, 3));
    for (f = 1; f <= 14; f++)
        cv_rect((int32_t)fret_x((float)f), RAIL_Y + 4, 1, MAIN_H - RAIL_Y - 5, mix(wood, RGB(214, 190, 160), f == 12 || f == 5 || f == 7 ? 9 : 5));
    cv_rect(NUT_X - 3, RAIL_Y + 4, 3, MAIN_H - RAIL_Y - 5, RGB(226, 212, 186));
    if (cap) {
        int32_t x = (int32_t)fret_x((float)cap) - 6;
        cv_round(x, RAIL_Y + 3, 5, MAIN_H - RAIL_Y - 4, 2, RGB(20, 20, 26));
        cv_rect(x + 1, RAIL_Y + 5, 1, MAIN_H - RAIL_Y - 8, RGB(150, 150, 168));
    }
    for (s = 0; s < 6; s++) {
        int32_t y = str_y(s), x, x0;
        float a = str_amp[s], fr = str_harm[s] ? 0.0f : (float)(cap + str_fret[s]), ph;
        int lit = q16(a * 2.0f), thick = s <= 2;
        uint16_t c = part_col(str_part[s]), base = thick ? RGB(170, 132, 96) : RGB(200, 196, 200);
        if (str_fret[s] == 0 && cap && !str_harm[s])
            fr = (float)cap;
        x0 = fr > 0.0f ? (int32_t)((fret_x(fr - 1.0f) + fret_x(fr)) * 0.5f) : NUT_X;
        ph = (float)(now % 100000u) * 0.05f + (float)s * 1.3f;
        cv_text(4, y - 6, &FONT_T, on[s], lit > 2 ? c : K_DIM);
        for (x = NUT_X; x < 240; x++) {
            int32_t yy = y;
            uint16_t col = base;
            if (x >= x0 && lit > 0) {            /* the vibrating length: a standing wave, widest in the middle */
                float u = (float)(x - x0) / (float)(256 - x0);
                float d = a * 2.4f * fm_sinf(FM_PI * u * (str_harm[s] ? 2.0f : 1.0f)) * fm_sinf(ph);
                yy = y + (int32_t)fm_floorf(d + 0.5f);
                col = mix(base, c, lit);
                px_blend(x, yy - 1, c, (uint32_t)lit / 3u);
                px_blend(x, yy + 1 + thick, c, (uint32_t)lit / 3u);
            }
            px_blend(x, yy, col, 16u);
            if (thick)
                px_blend(x, yy + 1, mix(col, K_BG, 5), 16u);
        }
        if (lit > 0) {                           /* the finger, the open string's nut, or the harmonic's touch */
            float cx = str_harm[s] ? fret_x((float)(str_fret[s] > 12 ? 12 : str_fret[s])) + 1.0f
                       : str_fret[s] > 0 ? (fret_x(fr - 1.0f) + fret_x(fr)) * 0.5f : (float)x0;
            disc(cx, (float)y + 0.5f, 2.6f + a * 2.0f, mix(wood, c, lit));
            disc(cx, (float)y + 0.5f, 1.3f + a, str_harm[s] ? wood : mix(c, RGB(255, 250, 236), lit / 2));
        }
    }
}

/* over the sky: the title; the kind of song, the key and tuning; where in the piece; the chord now, large */
static void draw_top(void)
{
    char t[56], *e, now_s[16], root[2];
    int32_t w, x;
    en_title(en_track_seed, en_idiom, t);
    if (t[0] >= 'a' && t[0] <= 'z')
        t[0] = (char)(t[0] - 32);
    cv_text(8, 1, &FONT_S, t, en_playing ? K_TEXT : K_DIM);
    e = cat_s(t, EN_NOTE_NAME[en_key % 12]);
    e = cat_s(e, ", ");
    e = cat_s(e, en_tuning_name(en_tuning));
    if (en_capo)
        cat_u(cat_s(e, ", capo "), en_capo);
    cv_text(8, 18, &FONT_XS, t, RGB(214, 204, 220));
    e = t;
    if (en_phase == PH_GAP)
        cat_s(t, "next");
    else {
        e = cat_s(e, en_section == 'V' ? "verse " : en_section == 'H' ? "hui" : en_section == 'T' ? "vamp"
                     : en_section == 'I' ? "intro" : "close");
        if (en_section == 'V') {
            e = cat_u(e, en_verse);
            *e++ = '/';
            e = cat_u(e, en_nverse);
        }
        e = cat_s(e, "  ");
        cat_time(e, en_track_ms);
    }
    w = text_w(&FONT_XS, t);
    cv_text(232 - w, 18, &FONT_XS, t, en_phase == PH_GAP ? K_ACC : RGB(214, 204, 220));
    if (!en_ch_w || en_phase == PH_GAP)
        return;
    {
        en_chl_t c = *(const en_chl_t *)&EN_CHL[(en_ch_w - 1u) % EN_NCH];
        en_chord_name(c.root, c.type, now_s);
        root[0] = now_s[0];                      /* (FONT_M has no small letters) */
        root[1] = 0;
        x = cv_text(8, 34, &FONT_M, root, en_playing ? K_TEXT : K_DIM);
        cv_text(x + 2, 36, &FONT_B, now_s + 1, en_playing ? K_ACC : K_DIM);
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
    case B_HOME: L("THE SONG"); L("TEMPO, FULLNESS,"); L(" TONE, LILT"); break;
    case B_ENV: L("THE HANDS"); L("DYNAMICS, SLIDES,"); L(" RING, RUBATO"); break;
    case B_GLO: L("THE PORCH"); L("BODY, OUTDOORS,"); L(" LENGTH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("MELODY, BASS,"); L(" CHIMES, PORCH:"); L(" OFF TO +6 DB"); break;
    case B_EDIT: L("THE NEXT PIECE:"); L("ANOTHER TUNE"); break;
    case B_REC: L("REPEAT: THIS PIECE"); L(" PLAYS ON"); L("AGAIN: ON TO THE NEXT"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY STYLE"); L("KEEP HOLDING: THE STYLE"); L(" BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE STYLE"); L("ALGORITHM: TONE"); break;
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
    h = hash(hash(hash(2166136261u, en_now_ms / 50u), en_log_w ^ en_ch_w << 16 ^ (uint32_t)en_section << 24),
             en_track_seed ^ (uint32_t)en_phase << 2 ^ (uint32_t)en_playing << 4 ^ (uint32_t)en_chord_pcs << 8 ^
                 (uint32_t)en_verse << 20 ^ (uint32_t)proj.par[P_BODY] << 24);
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, K_BG);
    strings_now();
    draw_sky();
    draw_strings();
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
 * most every 5 minutes; where the player is (the piece) at most hourly. Both at a quiet moment: a piece's close or
 * the quiet after it, or resting. SAVE saves at once */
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
 * knob as it turns; a help card as it comes up; each new piece (its title, idiom, key, tempo); playing and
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
static void sp_key(void)                         /* "A, taro patch, capo 2" */
{
    sp_cat(EN_NOTE_NAME[en_key % 12]);
    sp_cat(", ");
    sp_cat(en_tuning_name(en_tuning));
    if (en_capo) {
        sp_cat(", capo ");
        sp_int(en_capo);
    }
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
    sp_cat(". Style ");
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
static void sp_track_text(void)                  /* "Piece 12, the net shed waltz. Waltz in A, taro patch, capo 2, 92 BPM" */
{
    char t[40];
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Piece ");
    sp_int(en_track_no);
    sp_cat(", ");
    en_title(en_track_seed, en_idiom, t);
    sp_cat(t);
    sp_cat(". ");
    sp_cat(en_idiom_name(en_idiom));
    sp_cat(" in ");
    sp_key();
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
    sp_cat("STYLE ");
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
    uint32_t keep_no = en_track_no, keep_seed = en_track_seed;
    uint8_t keep_key = en_key, keep_mode = en_tuning, keep_rep = en_repeat_on, keep_idiom = en_idiom;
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
    for (x = 0; x < 8; x++) {                    /* WHERE: playing, paused, unsaved, repeat, the modes */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_repeat_on = (uint8_t)(x == 5);
        en_key = (uint8_t)(x * 5 % 12);
        en_tuning = (uint8_t)(x % TU_N);
        en_idiom = (uint8_t)(x % ID_N);
        proj.style = (uint8_t)(x * 3 % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    for (x = 0; x < 300; x++) {                  /* pieces: their titles, idioms, keys and tempos */
        en_track_no = (uint32_t)x + 1u;
        en_track_seed = en_track_rand(0x534C4B31u, (uint32_t)x + 1u);
        en_key = (uint8_t)(x % 12);
        en_tuning = (uint8_t)(x % TU_N);
        en_idiom = (uint8_t)(x / 5 % ID_N);
        sp_track_text();
        sp_print("TRACK", sp_buf);
    }
    en_track_no = keep_no;
    en_track_seed = keep_seed;
    en_key = keep_key;
    en_tuning = keep_mode;
    en_idiom = keep_idiom;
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
    ui.saved_track = proj.track_no + 1u;          /* the piece the boot starts: nothing new to keep yet */
    ui.act_t = plat_ms();
    lcd_fill(0, 0, 240, 240, K_BG);
    if (!en_playing)
        en_play(1);                              /* it plays from the start */
    sp_tp.playing = 1;
    sp_tp.play_t = plat_ms();
}

void ui_frame(void)
{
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

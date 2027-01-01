/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * SLOT CANYON: ashtonwallen, 2026 */
/* SLOT CANYON's UI: the panel and the screen (from AMB-1's by way of FELT PIANO, CAVE, GLASS HARP, WIND ORGAN and WHEAT
 * FIELD: its knobs, help cards, messages and screen reader). Part of the unity build (after gfx.c and project.c); the
 * host simulator includes it too.
 *
 *   PLAY           playing / resting                 EDIT   a strong gust now
 *   REC            the hour held still / running     ALGORITHM     the wind's hiss (the mix's Wind)
 *   PRESETS        the preset (each kept as left)
 *   HOME ENV GLO   the pages: Canyon, Stone, Setup   FX     the Mix page (HOME back); SELECT steps through all four
 *   KNOB 1-4       the page's four values            OCT- / OCT+   the keys' octave
 *   keys           a hollow on the chord tone nearest the note, while held
 *   SAVE           saves (it also saves by itself at a quiet moment: see autosave); held 1.5 s: the preset's knobs
 *                  back to its recipe */
#include "fastmath.h"

enum { V_CANYON, V_STONE, V_SETUP, V_MIX, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Canyon", "Stone", "Setup", "Mix"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_GLO, B_FX};
enum { K_LEDS = 100, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_WIND, P_GUSTS, P_LIGHT, P_DAY},
    {P_BREATH, P_TONE, P_LINES, P_ROOM},
    {P_WIDTH, P_SAND, P_TOUCH, K_LEDS},
    {P_MCANYON, P_MDEEP, P_MWIND, P_MECHO},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Wind", "Gusts", "Light", "Day"},
    {"Breath", "Tone", "Lines", "Room"},
    {"Width", "Sand", "Touch", "Lights"},
    {"Canyon", "Deep", "Wind", "Echo"},
};

/* the screen's colours: dusk in the stone, its lit edge, the sky in the gap */
#define K_BG RGB(20, 12, 24)
#define K_PANEL RGB(54, 32, 52)
#define K_LINE RGB(84, 58, 78)
#define K_DIM RGB(172, 144, 156)
#define K_TEXT RGB(250, 238, 226)
#define K_ACC RGB(255, 168, 92)
#define K_SOFT RGB(196, 160, 232)
#define K_LOW RGB(210, 92, 64)                 /* the battery at one bar or none */

static struct {
    uint8_t view;
    uint32_t btn, keys, btn_used;
    uint32_t enc_t[NE];
    uint8_t enc_run[NE];
    uint32_t down_t[NB];
    uint32_t turn_t;
    uint8_t help;                      /* a button's card is up: the button + 1 */
    uint8_t reset_done;
    uint8_t arrived;                   /* the first sound has been asked for */
    uint8_t dirty;                     /* the settings changed since the last save */
    uint32_t act_t, saved_t;           /* the last touch, the last save */
    char msg[2][28];
    uint32_t msg_until;
    int8_t touched;
    uint32_t touch_until;
    uint32_t frame;
    uint32_t sig[3];
    uint8_t key_note[NKEYS];           /* the note each key sent (its octave then) */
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
    say_as("SLOT CANYON", en_style_name(proj.style), 0);
    sp_style();
    mark_dirty();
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
        en_event(EV_GUST);
        say("A GUST", "COMES");
        sp_tp.playing = 1;                       /* (it plays, if it was resting) */
        break;
    case B_REC:
        proj.hold = !proj.hold;
        en_hold(proj.hold);
        mark_dirty();
        say(proj.hold ? "HOUR HELD" : "HOUR RUNS ON", 0);
        break;
    case B_PLAY:
        sp_tp.playing = !en_playing;
        sp_tp.play_t = plat_ms();
        if (en_playing) {
            en_play(0);
            say("RESTING", 0);
        } else {
            en_play(1);
            say("PLAYING", 0);
        }
        break;
    case B_OCTDN: case B_OCTUP: {
        int o = proj.oct + (b == B_OCTUP ? 1 : -1);
        char t[8];
        if (o < 0 || o > 4) {
            warn("KEYS OCTAVE", o < 0 ? "LOWEST" : "HIGHEST");
            break;
        }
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

/* MIDI in (USB and the TRS jack): notes sound hollows too, for as long as they are held */
static void midi_in(void)
{
    uint32_t pkt;
    while (plat_midi_in(&pkt, 0)) {
        uint32_t st = (pkt >> 8) & 0xF0u, n = (pkt >> 16) & 0x7Fu, v = pkt >> 24;
        if (st == 0x90u)
            en_note((int)n, (int)v);
        else if (st == 0x80u)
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
    for (i = 0; i < NKEYS; i++)                  /* a key: a hollow sounds while held (key 0 is F3) */
        if (ch >> i & 1u) {
            if (keys >> i & 1u) {
                int n = 53 + (int)i + (proj.oct - 2) * 12;
                ui.key_note[i] = (uint8_t)n;
                en_note(n, 100);
            } else {
                en_note(ui.key_note[i], 0);
            }
        }
    midi_in();
    if ((e = plat_enc(EN_SELECT)) != 0) {        /* SELECT: the pages */
        int v = (int)ui.view + (e > 0 ? 1 : -1);
        if (v >= 0 && v < NVIEWS)
            set_view(v);
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: the wind's hiss, from any page */
        char t[12];
        turn(EN_ALGO, P_MWIND, e);
        en_param_text(P_MWIND, proj.par[P_MWIND], t);
        if (ui.view == V_MIX) {
            ui.touched = 2;
            ui.touch_until = plat_ms() + 1200u;
        } else {
            say("WIND", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_style(proj.style + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                       /* held: the preset's knobs back to its recipe (not saved) */
        ui.btn_used |= 1u << B_SAVE;
        ui.help = 0;
        project_style_reset();
        {
            int p;
            for (p = 0; p < P_NPARAMS; p++)
                en_set(p, proj.par[p]);
        }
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
/* three bands: the header (28 px), the canyon (144), the knobs (68) */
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
/* a soft glow: a disc fading out from its centre, a (0..1) at the middle */
static void glow(float cx, float cy, float r, uint16_t c, float a)
{
    int32_t x0 = (int32_t)fm_floorf(cx - r), x1 = (int32_t)(cx + r + 1.0f);
    int32_t y0 = (int32_t)fm_floorf(cy - r), y1 = (int32_t)(cy + r + 1.0f), x, y;
    float k = 1.0f / (r * r);
    if (a <= 0.02f)
        return;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, d = 1.0f - (dx * dx + dy * dy) * k;
            if (d > 0.0f)
                px_blend(x, y, c, (uint32_t)(d * d * a * 16.0f));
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


static void chord_name(char *t) { cat_s(cat_s(t, EN_NOTE_NAME[en_chord_pc % 12]), en_chord_kind(en_chord_q, 0)); }

/* the header: the preset in a tag; on the right the battery, unsaved, the chord in a pill, the hour held, resting */
static void draw_header(void)
{
    char t[16];
    int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(hash(2166136261u, proj.style | (uint32_t)en_chord_pc << 8 | (uint32_t)en_playing << 16 |
                                                   (uint32_t)ui.dirty << 18 | (uint32_t)msg << 19 |
                                                   (uint32_t)en_chord_q << 20 | (uint32_t)(en_voices != 0) << 24 |
                                                   (uint32_t)proj.hold << 25),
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
        chord_name(t);                           /* the chord in the canyon */
        w = text_w(&FONT_S, t) + 10;
        x -= w;
        cv_round(x, 6, w, 17, 5, en_playing && en_voices ? K_SOFT : K_LINE);
        text_c(x + w / 2, 6, &FONT_S, t, K_BG);
        x -= 4;
        if (proj.hold) {                         /* the hour held */
            x -= text_w(&FONT_XS, "HOLD") + 2;
            cv_text(x, 8, &FONT_XS, "HOLD", K_ACC);
            x -= 4;
        }
        if (!en_playing) {                       /* resting: two bars */
            x -= 10;
            cv_rect(x, 9, 3, 10, K_DIM);
            cv_rect(x + 5, 9, 3, 10, K_DIM);
            x -= 4;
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

/* ---- the scene: the canyon from its mouth. Six curving walls, left and right in turn, each farther in than the last:
 * the bends, nearest first, in stripes of worn stone; between the last two the sky, and the sand path. Which wall a
 * pixel is on and how the light lies there are worked out once for each preset (wall_map); each frame only the colours
 * change (wall_pal), so a bend brightens as its note sounds. Over it the shaft of light, the dust, sand, and stars. */
static en_world_t uw;
static float smooth01(float x)
{
    x = fm_clampf(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

static uint16_t pc_col(int pc)                   /* a note's light: by its place in the octave, warm to cool */
{
    static const uint16_t C[12] = {
        RGB(255, 196, 120), RGB(255, 160, 110), RGB(255, 222, 130), RGB(244, 236, 140), RGB(196, 240, 150),
        RGB(140, 236, 180), RGB(120, 228, 224), RGB(136, 204, 255), RGB(166, 180, 255), RGB(204, 168, 255),
        RGB(244, 168, 224), RGB(255, 172, 164)};
    return C[(pc % 12 + 12) % 12];
}

/* the light through the day: the hour in quarters; the sky at the gap's top and bottom; the colour it gives the stone,
 * and how bright (0..16) */
static const struct {
    uint8_t q;
    uint16_t top, hor, light;
    uint8_t day;
} SKY[] = {
    {0, RGB(8, 10, 32), RGB(26, 32, 74), RGB(96, 112, 196), 3},
    {17, RGB(12, 16, 48), RGB(52, 50, 104), RGB(112, 116, 190), 4},
    {21, RGB(60, 74, 136), RGB(244, 160, 140), RGB(226, 150, 156), 8},
    {26, RGB(104, 156, 214), RGB(252, 222, 190), RGB(255, 206, 178), 12},
    {36, RGB(92, 168, 232), RGB(212, 234, 240), RGB(255, 226, 190), 14},
    {48, RGB(96, 176, 238), RGB(236, 240, 226), RGB(255, 232, 160), 16},
    {60, RGB(92, 164, 226), RGB(250, 232, 196), RGB(255, 216, 140), 15},
    {70, RGB(112, 136, 196), RGB(255, 206, 130), RGB(255, 180, 92), 14},
    {77, RGB(112, 82, 140), RGB(255, 142, 84), RGB(255, 136, 80), 11},
    {83, RGB(44, 38, 92), RGB(168, 84, 118), RGB(190, 104, 156), 7},
    {88, RGB(12, 14, 44), RGB(44, 42, 92), RGB(108, 110, 196), 4},
    {96, RGB(8, 10, 32), RGB(26, 32, 74), RGB(96, 112, 196), 3},
};
static struct {
    uint16_t top, hor, light;
    float day, hour, night;
} sk;
static void sky_now(void)
{
    int i = 0, t;
    float q = (float)uw.clock * (1.0f / 900.0f);
    while (i < (int)(sizeof SKY / sizeof SKY[0]) - 2 && q >= (float)SKY[i + 1].q)
        i++;
    t = (int)((q - (float)SKY[i].q) * 16.0f / (float)(SKY[i + 1].q - SKY[i].q));
    sk.top = mix(SKY[i].top, SKY[i + 1].top, t);
    sk.hor = mix(SKY[i].hor, SKY[i + 1].hor, t);
    sk.light = mix(SKY[i].light, SKY[i + 1].light, t);
    sk.day = ((float)SKY[i].day * (float)(16 - t) + (float)SKY[i + 1].day * (float)t) * (1.0f / 256.0f);
    sk.hour = q * 0.25f;
    sk.night = en_night(sk.hour);
}

/* each preset's stone: its shadow, its body, its lit face */
static const struct {
    uint16_t lo, mid, hi;
} ROCK[EN_NSTYLES] = {
    {RGB(46, 14, 48), RGB(190, 66, 44), RGB(255, 186, 104)},     /* Desert Varnish */
    {RGB(52, 26, 52), RGB(206, 112, 72), RGB(255, 224, 160)},    /* Cottonwood Leaf */
    {RGB(36, 18, 56), RGB(164, 74, 82), RGB(252, 190, 142)},     /* Petrified Dune */
    {RGB(62, 20, 60), RGB(214, 82, 96), RGB(255, 198, 170)},     /* Redbud */
    {RGB(24, 24, 58), RGB(146, 84, 92), RGB(244, 200, 156)},     /* Tinaja */
    {RGB(60, 22, 36), RGB(226, 104, 42), RGB(255, 222, 118)},    /* Two Liters Each */
    {RGB(64, 28, 40), RGB(216, 128, 74), RGB(255, 236, 176)},    /* Pour-Over */
    {RGB(40, 12, 34), RGB(178, 50, 34), RGB(255, 154, 72)},      /* Chockstone */
    {RGB(40, 18, 66), RGB(186, 88, 104), RGB(255, 198, 146)},    /* Crossbedding */
    {RGB(28, 16, 66), RGB(128, 72, 140), RGB(236, 186, 220)},    /* Datura */
    {RGB(50, 16, 40), RGB(200, 78, 30), RGB(255, 196, 86)},      /* Sidewinder */
    {RGB(56, 30, 54), RGB(220, 120, 84), RGB(255, 232, 186)},    /* Elbow Room */
    {RGB(32, 16, 54), RGB(168, 80, 74), RGB(255, 198, 128)},     /* Canteen */
};

#define NWALL 6
static const uint8_t BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
static uint8_t wmap[240 * MAIN_H] PLAT_POOL;     /* wall << 5 | light: wall 0 the sky, 1 the nearest .. 6 the deepest, 7 the sand */
static int16_t wedge[NWALL][MAIN_H];             /* each wall's edge, a row at a time */
static uint8_t wmap_of;                          /* the preset it was drawn for, + 1 */
static int32_t wmap_row;
/* the walls: where the edge is, its two curves (how far, how fast, where they start), where the wall meets the sand */
static const struct {
    float x, a1, w1, p1, a2, w2, p2;
    int16_t foot;
    int8_t side;
} WALL[NWALL] = {
    {37.0f, 15.0f, 0.034f, 2.3f, 5.0f, 0.085f, 0.4f, 170, 1},
    {202.0f, 17.0f, 0.036f, 5.0f, 5.5f, 0.080f, 2.0f, 156, -1},
    {80.0f, 14.0f, 0.042f, 0.5f, 5.0f, 0.097f, 1.2f, 139, 1},
    {164.0f, 13.0f, 0.046f, 3.4f, 4.5f, 0.110f, 4.1f, 131, -1},
    {109.0f, 9.0f, 0.052f, 2.0f, 3.5f, 0.130f, 0.9f, 124, 1},
    {131.0f, 7.0f, 0.060f, 4.6f, 3.0f, 0.140f, 3.0f, 120, -1},
};
#define SAND_Y 112                               /* where the path goes out of sight */
static void wall_map(void)                       /* a few rows a frame, so a change of preset costs nothing to hear */
{
    int32_t y, x;
    int i;
    const float seed = (float)proj.style * 1.37f;
    if (wmap_of != proj.style + 1u) {
        wmap_of = (uint8_t)(proj.style + 1u);
        wmap_row = 0;
        for (i = 0; i < NWALL; i++)
            for (y = 0; y < MAIN_H; y++) {
                float fy = (float)y, e = WALL[i].x, open = (float)(MAIN_H - y) * (1.0f / (float)MAIN_H);
                e += WALL[i].a1 * fm_sinf(fy * WALL[i].w1 + WALL[i].p1 + seed * (0.4f + 0.13f * (float)i));
                e += WALL[i].a2 * fm_sinf(fy * WALL[i].w2 + WALL[i].p2 + seed);
                e -= (float)WALL[i].side * (i < 4 ? 10.0f : 12.0f) * open * open * open;   /* (wider towards the sky) */
                wedge[i][y] = (int16_t)(e * 16.0f);
            }
    }
    for (i = 0; i < 48 && wmap_row < MAIN_H; i++, wmap_row++) {
        y = wmap_row;
        for (x = 0; x < 240; x++) {
            int w = 0, k, v;
            float s, d = 0.0f, fy = (float)y, fx = (float)x;
            for (k = 0; k < NWALL; k++) {
                float foot;
                d = ((float)wedge[k][y] * (1.0f / 16.0f) - fx) * (float)WALL[k].side;   /* (how far in from the edge) */
                foot = (float)WALL[k].foot + fm_minf(d, 60.0f) * 0.10f + 1.5f * fm_sinf(fx * 0.07f + (float)k);
                if (d >= 0.0f && fy < foot) {
                    w = k + 1;
                    break;
                }
            }
            if (w) {
                /* the stone: bright where it turns to the light at its edge, folds going down it, and the stripes, which
                 * follow the folds and sweep up towards the edge */
                float z = (float)k, sc = 1.0f + 0.22f * z, u = d * sc, lift, fold, st, rim;
                lift = 26.0f * fm_expf(-u * 0.040f) + 7.0f * fm_sinf(u * 0.055f + 1.3f * z + seed);
                fold = fm_sinf(u * 0.105f + 1.1f * fm_sinf(fy * 0.030f * sc + z * 2.1f + seed) + z);
                st = (fy + lift) * sc;
                s = 0.43f + 0.13f * fold;
                s += 0.105f * fm_sinf(st * 0.42f + 0.8f * fm_sinf(st * 0.071f + z)) + 0.060f * fm_sinf(st * 0.95f + 2.0f * z);
                s += 0.050f * fm_sinf(st * 0.13f + 1.7f * z);
                rim = fm_expf(-u * 0.085f);
                s += 0.36f * rim - 0.20f * fm_expf(-u * 0.55f);
                s += 0.20f * (1.0f - fy * (1.0f / 110.0f));      /* the light comes from above */
                s -= 0.22f * smooth01((fy - ((float)WALL[k].foot - 34.0f)) * (1.0f / 40.0f));
            } else if (y >= SAND_Y) {
                float n = (fy - (float)SAND_Y) * (1.0f / 32.0f);
                w = 7;
                s = 0.66f - 0.26f * n + 0.10f * fm_sinf(fy * (1.5f - 0.75f * n) + 2.2f * fm_sinf(fx * 0.045f) + seed);
            } else {
                s = fy * (1.0f / (float)SAND_Y);
            }
            v = (int)(fm_clampf(s, 0.0f, 0.999f) * 31.0f + ((float)BAYER[(y & 3) * 4 + (x & 3)] + 0.5f) * (1.0f / 16.0f));
            wmap[y * 240 + x] = (uint8_t)(w << 5 | (v > 31 ? 31 : v));
        }
    }
}

/* the frame's colours: the near walls in shadow, the deep ones glowing with the light that falls in there; a bend that
 * sounds is lit from inside, a little in its note's own colour */
static uint16_t wpal[256];
static uint16_t ramp(uint16_t a, uint16_t b, uint16_t c, float x) { return x < 0.5f ? mix(a, b, q16(x * 2.0f)) : mix(b, c, q16(x * 2.0f - 1.0f)); }
static void wall_pal(void)
{
    static const float DEEP[NWALL] = {0.50f, 0.60f, 0.72f, 0.84f, 0.96f, 1.06f};
    const int st = proj.style % EN_NSTYLES;
    const float n = sk.night, lum = 0.20f + 0.80f * sk.day;
    uint16_t lo = mix(ROCK[st].lo, RGB(10, 10, 34), q16(0.15f + 0.55f * n)), mid = mix(ROCK[st].mid, sk.light, 2 + (int)(n * 8.0f));
    uint16_t hi = mix(ROCK[st].hi, sk.light, 5 + (int)(n * 6.0f));
    int w, k;
    for (k = 0; k < 32; k++) {
        float s = (float)k * (1.0f / 31.0f);
        wpal[k] = swap16(mix(sk.top, sk.hor, q16(s * s)));
        wpal[7 << 5 | k] = swap16(ramp(lo, mix(mid, hi, 6), hi, fm_clampf(s * (0.25f + 0.75f * lum), 0.0f, 1.0f)));
    }
    for (w = 0; w < NWALL; w++) {
        float a = fm_minf(en_b_amp[NWALL - 1 - w], 1.1f), g = DEEP[w] * lum, e = a * (0.52f + 0.16f * n);
        uint16_t nc = mix(pc_col(en_b_note[NWALL - 1 - w]), RGB(255, 214, 140), 8 - (int)(n * 5.0f));
        for (k = 0; k < 32; k++) {
            float s = (float)k * (1.0f / 31.0f), x = s * g + e * (0.25f + 0.95f * s);
            uint16_t c = ramp(lo, mid, hi, fm_clampf(x, 0.0f, 1.0f));
            wpal[(w + 1) << 5 | k] = swap16(mix(c, nc, q16(a * (0.10f + 0.50f * s * s))));
        }
    }
}

static void draw_walls(void)
{
    const uint8_t *m = wmap;
    uint16_t *q = cv_px;
    int32_t i, y;
    wall_map();
    wall_pal();
    for (i = 0; i < 240 * MAIN_H; i++)
        q[i] = wpal[m[i]];
    for (i = 0; i < NWALL; i++)                  /* the edges, smoothed: a share of the wall in the pixel next to it */
        for (y = 0; y < MAIN_H; y++) {
            int32_t e = wedge[i][y], x = WALL[i].side > 0 ? e >> 4 : (e + 15) >> 4, o = x + WALL[i].side;
            uint32_t a = (uint32_t)(WALL[i].side > 0 ? e - x * 16 : x * 16 - e);
            const uint8_t *r = m + y * 240;
            if (x < 1 || x > 238 || r[x] >> 5 != i + 1 || (r[o] >> 5 && r[o] >> 5 <= i + 1))
                continue;
            px_blend(o, y, swap16(wpal[r[x]]), a);
        }
}
static int wall_at(int32_t x, int32_t y)         /* 0 the sky, 1..6 a wall, 7 the sand, -1 off the picture */
{
    return (uint32_t)x < 240u && (uint32_t)y < MAIN_H ? wmap[y * 240 + x] >> 5 : -1;
}

static void draw_stars(uint32_t now)
{
    int k;
    if (sk.night < 0.1f)
        return;
    for (k = 0; k < 150; k++) {
        uint32_t s = en_hash(0x53544152u, (uint32_t)k);
        int32_t x = 78 + (int32_t)(s % 92u), y = (int32_t)((s >> 9) % 108u);
        float tw = 0.55f + 0.45f * fm_sinf((float)((now / 16u + (s >> 7)) % 1000u) * 0.00628f * (float)(1u + (s & 3u)));
        if (wall_at(x, y) == 0)
            px_blend(x, y, RGB(228, 232, 255), (uint32_t)((4.0f + (float)(s >> 20 & 11u)) * tw * sk.night));
    }
}

/* the shaft of light: down through the gap, onto the place on the walls that the chord belongs to. By night the moon's,
 * thin and blue */
static void spot_of(float p, float *x, float *y)
{
    static const uint8_t X[EN_NC] = {44, 66, 92, 146, 182, 204, 160, 88}, Y[EN_NC] = {92, 74, 102, 84, 104, 72, 110, 112};
    int i = (int)p;
    float f = smooth01(p - (float)i);
    i &= EN_NC - 1;
    *x = (float)X[i] + ((float)X[(i + 1) & (EN_NC - 1)] - (float)X[i]) * f;
    *y = (float)Y[i] + ((float)Y[(i + 1) & (EN_NC - 1)] - (float)Y[i]) * f;
}
static void draw_shaft(uint32_t now)
{
    float x1, y1, x0, a, h = sk.hour;
    uint16_t c = mix(mix(sk.light, RGB(255, 250, 226), 9), RGB(176, 196, 255), q16(sk.night));
    uint16_t lit = mix(mix(ROCK[proj.style % EN_NSTYLES].hi, c, 8), RGB(150, 160, 226), q16(sk.night));
    int32_t y, x;
    int k;
    spot_of(en_light, &x1, &y1);
    x0 = 122.0f + (122.0f - x1) * 0.22f;
    a = 0.20f + 0.30f * sk.day * (0.55f + 0.45f * fm_clampf(en_noon(h) + 0.5f, 0.0f, 1.0f));
    a *= 1.0f - 0.55f * sk.night;
    for (y = 0; y < (int32_t)y1; y++) {
        float u = (float)y / y1, cx = x0 + (x1 - x0) * u, hw = 5.0f + 9.0f * u, k0 = a * (1.0f - 0.35f * u) * 16.0f;
        for (x = (int32_t)(cx - hw); x <= (int32_t)(cx + hw); x++) {
            float d = ((float)x - cx) / hw, e = 1.0f - d * d;
            if (e > 0.0f)
                px_blend(x, y, c, (uint32_t)(k0 * e + ((float)BAYER[(y & 3) * 4 + (x & 3)] + 0.5f) * (1.0f / 16.0f)));
        }
    }
    for (y = -11; y <= 11; y++)                  /* where it falls */
        for (x = -22; x <= 22; x++) {
            float dx = (float)x * (1.0f / 20.0f), dy = (float)y * (1.0f / 10.0f), e = 1.0f - dx * dx - dy * dy;
            int32_t px = (int32_t)x1 + x, py = (int32_t)y1 + y;
            if (e > 0.0f && (uint32_t)px < 240u && (uint32_t)py < MAIN_H) {   /* (the stripes show through) */
                float g = (float)(wmap[py * 240 + px] & 31u) * (1.0f / 31.0f);
                px_blend(px, py, lit, (uint32_t)(e * (0.25f + a * (0.5f + 1.5f * g)) * 16.0f + (float)BAYER[(py & 3) * 4 + (px & 3)] * (1.0f / 16.0f)));
            }
        }
    for (k = 0; k < 16; k++) {                   /* dust in it */
        uint32_t s = en_hash(0x44555354u, (uint32_t)k);
        float u = (float)((now / 4u + (s >> 3)) % 6000u) * (1.0f / 6000.0f), cx = x0 + (x1 - x0) * u;
        float dx = fm_sinf((float)(now % 62832u) * 0.0006f + (float)(s & 63u)) * (4.0f + 7.0f * u);
        float tw = 0.5f + 0.5f * fm_sinf((float)(now % 62832u) * 0.0021f + (float)(s >> 6 & 63u));
        px_blend((int32_t)(cx + dx), (int32_t)(u * y1), RGB(255, 252, 236), (uint32_t)(tw * (0.3f + a) * 12.0f));
    }
}

/* the small hollows: a round opening in the wall by the mouth, lit while its note sounds; the higher the note, the
 * higher up */
static void draw_hollows(void)
{
    int v;
    for (v = 0; v < EN_NV; v++) {
        float a = en_v_amp[v], x, y;
        uint16_t c;
        if (a < 0.03f)
            continue;
        c = pc_col(en_v_note[v]);
        if (en_v_role[v] == R_OWL) {             /* far off, over the rim */
            glow(122.0f + en_v_x[v] * 20.0f, 14.0f, 9.0f, RGB(190, 200, 255), 0.35f * a);
            continue;
        }
        x = 120.0f + en_v_x[v] * 118.0f;
        x = x < 9.0f ? 9.0f : x > 231.0f ? 231.0f : x;
        y = fm_clampf(112.0f - ((float)en_v_note[v] - 55.0f) * 2.7f, 24.0f, 122.0f);
        glow(x, y, 13.0f + 9.0f * a, c, 0.75f * a);
        disc(x, y, 2.2f + 1.0f * a, mix(c, RGB(255, 252, 240), q16(a)));
    }
}

/* the air: dust drawn in from the mouth and down the canyon as a gust goes; sand sinking down a wall */
static void draw_air(uint32_t now)
{
    int k;
    uint16_t c = mix(mix(sk.light, RGB(255, 244, 220), 8), RGB(150, 170, 220), q16(sk.night * 0.7f));
    for (k = 0; k < 34; k++) {
        uint32_t s = en_hash(0x41495220u, (uint32_t)k), per = 2600u + (s & 1023u), t = (now + (s >> 4)) % per;
        float u = (float)t / (float)per, p = 1.0f - (1.0f - u) * (1.0f - u), b = en_blow(p), ang = (float)(s >> 12 & 1023u) * 0.00614f;
        float r = 1.0f - 0.93f * p, x, y, tx, ty, len;
        int j, n;
        if (b < 0.06f)
            continue;
        x = 121.0f + r * 150.0f * fm_cosf(ang), y = 92.0f + r * 76.0f * fm_sinf(ang) + 3.0f * fm_sinf(u * 9.0f + ang);
        tx = (121.0f - x) * 0.12f, ty = (92.0f - y) * 0.12f;
        len = fm_sqrtf(tx * tx + ty * ty);
        n = (int)len + 1;
        for (j = 0; j <= n; j++) {
            float f = (float)j / (float)n;
            px_blend((int32_t)(x + tx * f), (int32_t)(y + ty * f), c, (uint32_t)(b * (1.0f - f) * (5.0f + 6.0f * r)));
        }
    }
    if (en_sand > 0.01f) {
        int i = en_sand_x < 0.0f ? 0 : 1;
        for (k = 0; k < 90; k++) {
            uint32_t s = en_hash(0x53414E44u, (uint32_t)k);
            float u = (float)((now + (s >> 5)) % (900u + (s & 255u))) / (float)(900u + (s & 255u));
            int32_t y = 20 + (int32_t)(u * u * 124.0f), x;
            if (y >= MAIN_H)
                continue;
            x = wedge[i][y] / 16 - WALL[i].side * (6 + (int32_t)(s >> 16 & 15u) + (int32_t)(u * 5.0f));
            px_blend(x, y, RGB(255, 226, 168), (uint32_t)(en_sand * 11.0f));
            px_blend(x, y + 1, RGB(255, 226, 168), (uint32_t)(en_sand * 6.0f));
        }
    }
}

static void text_sh(int32_t x, int32_t y, const char *s, uint16_t c)   /* small text over the stone, with a shadow */
{
    cv_text(x + 1, y + 1, &FONT_XS, s, RGB(20, 8, 24));
    cv_text(x, y, &FONT_XS, s, c);
}
static char *cat_clock(char *b)
{
    uint32_t h = uw.clock / 3600u, m = uw.clock / 60u % 60u;
    *b++ = (char)('0' + h / 10u);
    *b++ = (char)('0' + h % 10u);
    *b++ = ':';
    *b++ = (char)('0' + m / 10u);
    *b++ = (char)('0' + m % 10u);
    *b = 0;
    return b;
}
static int home_pc(void) { return ((en_style_tonic(proj.style) + en_key_off(uw.key)) % 12 + 12) % 12; }
static void draw_info(void)                      /* over the walls: the hour; the key */
{
    char t[40], *e;
    e = cat_clock(t);
    e = cat_s(e, "  ");
    cat_s(e, en_part_word(sk.hour));
    text_sh(6, 1, t, RGB(255, 246, 232));
    e = cat_s(t, EN_NOTE_NAME[home_pc()]);
    e = cat_s(e, " ");
    cat_s(e, en_style_scale(proj.style));
    text_sh(234 - text_w(&FONT_XS, t), 1, t, RGB(255, 246, 232));
}

static void draw_scene(void)
{
    uint32_t now = en_now_ms;
    en_world_get(&uw);
    sky_now();
    draw_walls();
    draw_stars(now);
    draw_shaft(now);
    draw_air(now);
    draw_hollows();
    draw_info();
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
    case B_HOME: L("THE CANYON"); L("WIND, GUSTS,"); L(" LIGHT, DAY"); break;
    case B_ENV: L("THE STONE"); L("BREATH, TONE, LINES, ROOM"); break;
    case B_GLO: L("THE SETUP"); L("WIDTH, SAND,"); L(" TOUCH, LIGHTS"); break;
    case B_FX: L("THE MIX"); L("CANYON, DEEP, WIND, ECHO"); L("HOME GOES BACK"); break;
    case B_EDIT: L("A STRONG GUST COMES"); L("IT WAKES EVERY BEND"); break;
    case B_REC: L("HOLDS THE HOUR"); L("THE GUSTS GO ON"); L("AGAIN: THE DAY RUNS ON"); break;
    case B_OCTDN: L("THE KEYS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE KEYS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES EVERY PRESET"); L("KEEP HOLDING: THIS PRESET'S"); L(" KNOBS BACK TO ITS RECIPE"); break;
    case B_SEL: L("SELECT TURNS THE PAGES"); L("PRESETS: THE PRESET"); L("ALGORITHM: WIND NOISE"); L("KEYS: PLAY THE HOLLOWS"); break;
    default: break;
    }
#undef L
    return n;
}

static void draw_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    cv_round(16, 10, 208, 124, 6, K_PANEL);
    cv_round(16, 10, 208, 26, 6, K_ACC);
    cv_rect(16, 30, 208, 6, K_ACC);
    text_c(120, 14, &FONT_B, BTN_LABEL[ui.help - 1], K_BG);
    for (k = 0; k < n; k++)
        text_c(120, 48 + k * 20, &FONT_S, l[k] + (l[k][0] == ' '), K_TEXT);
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
    ui.sig[1] = 0;
    cv_begin(240, MAIN_H, K_BG);
    draw_scene();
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


/* the lights: the page's button, PLAY, REC while the hour is held; the chord's notes on the keys */
static void leds(void)
{
    uint32_t b = 0, k = 0, i, pcs = en_chord_pcs;
    b |= 1u << VIEW_BTN[ui.view];
    if (en_playing)
        b |= 1u << B_PLAY;
    if (proj.hold)
        b |= 1u << B_REC;
    if (proj.leds && en_playing)
        for (i = 0; i < NKEYS; i++)
            if (pcs >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k | ui.keys);
}

/* AUTOSAVE (the flash wears, and a write can glitch the sound): the settings once the knobs have rested 10 s, at
 * most every 5 minutes; the world at most hourly. Both at a lull: only the deepest bends sounding, or resting. SAVE saves at
 * once */
#define AUTOSAVE_REST 10000u
#define AUTOSAVE_SETTINGS 300000u
#define AUTOSAVE_WORLD 3600000u
static int lull(void)
{
    if (!en_playing)
        return 1;
    return en_now_ms - en_quiet_ms < 200u;
}
static void autosave(void)
{
    uint32_t now = plat_ms(), since = now - ui.saved_t;
    int want;
    if (ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_REST || !lull())
        return;
    want = (ui.dirty && since >= AUTOSAVE_SETTINGS) || (en_playing && since >= AUTOSAVE_WORLD);
    if (!want)
        return;
    if (project_save() == 0)
        ui.dirty = 0;
    ui.saved_t = now;                            /* (a failed save waits its turn too) */
}

/* ------------------------------------------------------ screen reader --- */
/* The screen as text for a screen reader (announce.c; fm1-reader): a page once it settles, with its knobs; a
 * knob as it turns; a help card as it comes up; the preset as it changes; playing and resting; what a button did
 * (say). WHERE is the whole screen in two: the page and the header, then the scene. */
static struct {
    uint8_t view, help, started;
    int16_t val[4];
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
    sp_cat(sp_tp.playing ? ", playing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}

static void sp_record(void)                      /* WHERE's second part: the preset, its key, the chord, the hour, the wind */
{
    float h;
    sp_n = 0;
    sp_buf[0] = 0;
    en_world_get(&uw);
    h = (float)uw.clock * (1.0f / 3600.0f);
    sp_cat(en_style_name(proj.style));
    sp_cat(", ");
    sp_cat(en_style_scale(proj.style));
    sp_cat(" on ");
    sp_cat(EN_NOTE_NAME[home_pc()]);
    sp_cat(". Chord ");
    sp_cat(EN_NOTE_NAME[en_chord_pc % 12]);
    sp_cat(" ");
    sp_cat(en_chord_kind(en_chord_q, 1));
    sp_cat(". Hour ");
    sp_int(uw.clock / 3600u);
    sp_cat(", ");
    sp_cat(en_part_word(h));
    sp_cat(proj.hold ? ", held. Wind " : ". Wind ");
    sp_int((uint32_t)(en_wind * 100.0f + 0.5f));
    sp_cat(" percent");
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
    sp_cat("SLOT CANYON ");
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
        ann_say(en_playing ? "PLAYING" : "RESTING", 0, 0);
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
}


#ifdef PLAT_HOST
/* every page, knob value, help card, preset and message as a screen reader gets them (the "speakdump" command) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"A GUST", "COMES"}, {"HOUR HELD", 0}, {"HOUR RUNS ON", 0}, {"RESTING", 0}, {"PLAYING", 0}, {"SAVED", 0},
                                         {"KEYS OCTAVE", "-2"}, {"KEYS OCTAVE", "-1"}, {"KEYS OCTAVE", "0"},
                                         {"KEYS OCTAVE", "+1"}, {"KEYS OCTAVE", "+2"}};
    static const char *const WARN[][2] = {{"NOT SAVED", "FLASH ERROR"}, {"KEYS OCTAVE", "LOWEST"},
                                          {"KEYS OCTAVE", "HIGHEST"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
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
    for (x = 0; x < NSTYLES * 2; x++) {          /* WHERE: every preset, playing, resting, unsaved */
        ui.view = (uint8_t)(x % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        proj.style = (uint8_t)(x % NSTYLES);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_record();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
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
    for (x = 0; x <= 100; x++) {
        char o[12];
        en_param_text(P_MWIND, x, o);
        msg_text("WIND", o, t);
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
        h = en_hash(0x534C4F54u, proj.starts + 1u);
    h = en_hash(h ^ plat_master() << 12 ^ (uint32_t)plat_battery_raw(), ui.frame);
    if (ui.frame < ARRIVE_FRAMES)
        return;
    ui.arrived = 1;
    proj.starts++;                               /* (kept with the next save) */
#ifdef PLAT_HOST
    if (seed_host)
        h = seed_host;
#endif
    en_visit(h, proj.hold);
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


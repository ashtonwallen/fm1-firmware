/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * MURMURATION: ashtonwallen, 2026 */
/* The picture: a low horizon at the end of the day, water, reeds, and the flock the sound is made from. Part of the
 * unity build, inside ui.c (after its px_blend and friends).
 *
 * The sky is painted into a store of its own (240 x SKY_H, in the pool) and refreshed a row or two a frame, in
 * scattered order, as the light goes: the gradient, the sun's glow, streaks of cloud, the far trees. Each frame copies
 * it, puts the sun in it, lays the water under it (the sky upside down, darker, rippling) and draws the birds, each where the engine has it at
 * that moment; then the reeds. Two sizes: in the window between the header and the knobs, and, when nothing has been
 * touched for a while, over the whole screen, in two halves. */
#define SKY_H 200
#define HZN_W 120                        /* the horizon's row in the window, and on the whole screen */
#define HZN_F 198
static uint16_t sky[240 * SKY_H] __attribute__((section(".pool")));   /* byte-swapped, as the canvas */

typedef struct { float r, g, b; } rgb_t;
typedef struct {                         /* an evening's colours: top to horizon, as it begins and as it ends; the sun;
                                          * what its light does to the clouds */
    uint8_t e[4][3], l[4][3], sun[3], lit[3];
} eve_t;
static const eve_t EVES[] = {
    /* coral */
    {{{78, 92, 146}, {156, 126, 164}, {238, 152, 128}, {255, 208, 146}},
     {{34, 32, 70}, {78, 52, 102}, {170, 74, 92}, {240, 126, 82}}, {255, 232, 180}, {255, 176, 140}},
    /* rose */
    {{{98, 110, 166}, {168, 142, 182}, {234, 170, 172}, {255, 218, 184}},
     {{36, 34, 74}, {84, 60, 112}, {166, 90, 122}, {232, 140, 118}}, {255, 236, 204}, {255, 190, 178}},
    /* gold */
    {{{76, 112, 142}, {146, 160, 152}, {234, 196, 130}, {255, 224, 142}},
     {{26, 44, 68}, {66, 78, 96}, {168, 108, 76}, {244, 158, 78}}, {255, 240, 184}, {255, 206, 130}},
    /* pewter */
    {{{92, 110, 134}, {142, 150, 166}, {204, 190, 182}, {244, 216, 182}},
     {{34, 42, 60}, {70, 76, 100}, {132, 104, 114}, {214, 148, 116}}, {255, 236, 206}, {240, 200, 180}},
    /* violet */
    {{{74, 68, 132}, {142, 94, 162}, {228, 122, 142}, {255, 184, 124}},
     {{30, 22, 64}, {76, 38, 98}, {162, 56, 100}, {244, 108, 72}}, {255, 216, 160}, {255, 146, 140}},
};
static const uint8_t EVE_OF[NSTYLES] = {0, 1, 3, 2, 3, 4, 0, 1, 2, 3, 2, 4, 1};

static struct {
    uint8_t made, nz[32][32], tree[240];
    uint8_t style;
    uint32_t base, track, ord;           /* the start and the evening it was made for; the next row */
    rgb_t c[4], sun, lit;                /* the colours now, easing */
    float light, sx, cloud, gust, dim;   /* dim: 1 the sky as it is; 0 dark (between evenings) */
    uint8_t dark;                        /* 1 going down, 2 painting the new one, 0 coming up or up */
    int left;
} sc;

static uint32_t sc_hash(uint32_t a, uint32_t b)
{
    uint32_t h = a * 2654435761u ^ (b + 0x9E37u) * 0x85EBCA6Bu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    return h ^ h >> 13;
}
static rgb_t rgb_mix(rgb_t a, rgb_t b, float t)
{
    rgb_t c = {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
    return c;
}
static rgb_t rgb_of(const uint8_t *p)
{
    rgb_t c = {(float)p[0], (float)p[1], (float)p[2]};
    return c;
}
static uint16_t rgb_565(rgb_t c, float d)        /* d: a dither, 0..1 of a step */
{
    int r = (int)(c.r * (31.0f / 255.0f) + d), g = (int)(c.g * (63.0f / 255.0f) + d), b = (int)(c.b * (31.0f / 255.0f) + d);
    r = r > 31 ? 31 : r, g = g > 63 ? 63 : g, b = b > 31 ? 31 : b;
    return (uint16_t)(r << 11 | g << 5 | b);
}
static void ease(float *v, float t, float k) { *v += (t - *v) * k; }
static float sm(float x) { return x <= 0.0f ? 0.0f : x >= 1.0f ? 1.0f : x * x * (3.0f - 2.0f * x); }
/* a slow turning, m / 1048.576 a second, that never jumps */
static float sway(uint32_t ms, uint32_t m, float ph)
{
    return fm_sin_turns((float)(ms * m & 0xFFFFFu) * (1.0f / 1048576.0f) + ph);
}
static float sc_noise(float x, float y)          /* smooth noise 0..1, repeating every 32 */
{
    float fx = fm_floorf(x), fy = fm_floorf(y), u = x - fx, v = y - fy, a, b;
    uint32_t i = (uint32_t)(int32_t)fx, j = (uint32_t)(int32_t)fy;
    const uint8_t *p = sc.nz[j & 31u], *q = sc.nz[(j + 1u) & 31u];
    u = u * u * (3.0f - 2.0f * u);
    v = v * v * (3.0f - 2.0f * v);
    a = (float)p[i & 31u] + ((float)p[(i + 1u) & 31u] - (float)p[i & 31u]) * u;
    b = (float)q[i & 31u] + ((float)q[(i + 1u) & 31u] - (float)q[i & 31u]) * u;
    return (a + (b - a) * v) * (1.0f / 255.0f);
}
static float sun_y(void) { return (float)SKY_H - 44.0f + 62.0f * sc.light; }   /* it is down by three quarters */
static float streak(float x, float y, float dr)  /* long thin cloud */
{
    return 0.62f * sc_noise(x * 0.0125f + dr + y * 0.012f, y * 0.085f) +
           0.38f * sc_noise(x * 0.034f + dr * 1.7f + 9.0f, y * 0.21f + 5.0f);
}
static float cloud_at(float n) { return sm((n - sc.cloud) * 5.5f); }
static float cloud_env(float t) { return sm((t - 0.10f) * 4.0f) * sm((1.02f - t) * 7.0f); }
static float cloud_drift(void)                   /* slowly along; each evening its own clouds */
{
    return (float)(en_now_ms % 8000000u) * 4.0e-6f + (float)(sc.track >> 4 & 15u) * 2.0f;
}
static void sky_row(int y)
{
    static const uint8_t B4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    static const rgb_t DARK = {34, 18, 46};
    float t = (float)y * (1.0f / (float)(SKY_H - 1)), dr = cloud_drift(), hz, env, sy = sun_y(), dy;
    rgb_t c, tr;
    uint16_t *q = &sky[y * 240];
    int x;
    c = t < 0.42f ? rgb_mix(sc.c[0], sc.c[1], t * (1.0f / 0.42f))
        : t < 0.78f ? rgb_mix(sc.c[1], sc.c[2], (t - 0.42f) * (1.0f / 0.36f))
                    : rgb_mix(sc.c[2], sc.c[3], sm((t - 0.78f) * (1.0f / 0.22f)));
    tr = rgb_mix(sc.c[3], DARK, 0.80f);          /* the far trees: dark, a little of the sky in them */
    hz = t * t * t;
    hz *= hz;
    env = cloud_env(t);
    dy = (float)y - sy;
    for (x = 0; x < 240; x++) {
        float dx = (float)x - sc.sx, d2 = dx * dx + dy * dy * 1.3f, g, n, d;
        rgb_t p = c;
        if (y >= SKY_H - (int)sc.tree[x]) {
            q[x] = swap16(rgb_565(tr, (float)B4[y & 3][x & 3] * (1.0f / 16.0f)));
            continue;
        }
        g = (0.50f / (1.0f + d2 * (1.0f / 900.0f)) + 0.34f * hz / (1.0f + dx * dx * (1.0f / 8000.0f))) * (1.15f - 0.75f * sc.light);
        p = rgb_mix(p, sc.sun, g);
        n = streak((float)x, (float)y, dr);
        d = cloud_at(n) * env;
        if (d > 0.01f) {                         /* cloud: dark in itself, lit from under, warmer towards the sun */
            float un = fm_clampf((n - streak((float)x, (float)y + 3.0f, dr)) * 7.0f + 0.25f, 0.0f, 1.0f);
            rgb_t k = rgb_mix(p, DARK, 0.30f + 0.22f * sc.light);
            k = rgb_mix(k, sc.lit, un * (0.55f + g) * (1.0f - 0.55f * sc.light));
            p = rgb_mix(p, k, d * 0.85f);
        }
        q[x] = swap16(rgb_565(p, (float)B4[y & 3][x & 3] * (1.0f / 16.0f)));
    }
}
/* the light where the evening is; the sky's rows that are due */
static void sky_tick(void)
{
    const eve_t *e = &EVES[EVE_OF[proj.style % NSTYLES]];
    static const float DIM = 0.72f;
    float k = 0.012f;
    int i, n;
    if (sc.base != en_seed_base)                 /* a power-on's own place: painted at once */
        sc.made = 0;
    sc.base = en_seed_base;
    if (sc.made && !sc.dark && (sc.track != en_track_seed || sc.style != proj.style)) {
        sc.dark = 1;
        sc.style = proj.style;
    }
    if (sc.dark == 1) {
        sc.dim -= 0.04f;
        if (sc.dim > 0.0f)
            return;                              /* (the old sky as it goes down) */
        sc.dim = 0.0f;
        sc.dark = 2;
        sc.left = SKY_H;
    }
    if (!sc.made || sc.track != en_track_seed) {
        uint32_t h = en_track_seed, r = 1u;
        sc.track = h;
        sc.cloud = 0.44f + 0.14f * (float)(h >> 8 & 255u) * (1.0f / 255.0f);
        if (!sc.made) {
            for (i = 0; i < 1024; i++) {
                r = r * 1664525u + 1013904223u;
                sc.nz[i >> 5][i & 31] = (uint8_t)(r >> 24);
            }
            sc.sx = 60.0f + (float)(h >> 16 & 127u);
        }
        for (i = 0; i < 240; i++) {              /* the far trees: low scrub, a few clumps */
            float a = sc_noise((float)i * 0.045f + (float)(h & 15u), 3.5f), b = sc_noise((float)i * 0.19f, 8.5f);
            sc.tree[i] = (uint8_t)(2.3f + 5.5f * sm((a - 0.50f) * 2.2f) + 1.6f * b);
        }
    }
    if (!sc.made || sc.dark)
        k = 1.0f;
    for (i = 0; i < 4; i++) {
        float l = en_light;
        rgb_t a = rgb_mix(rgb_of(e->e[i]), rgb_of(e->l[i]), sm(l));
        float dim = 1.0f - (1.0f - DIM) * sm((l - 0.78f) * 4.5f) * (i < 3 ? 1.0f : 0.6f);
        a.r *= dim, a.g *= dim, a.b *= dim;
        sc.c[i] = rgb_mix(sc.c[i], a, k);
    }
    sc.sun = rgb_mix(sc.sun, rgb_of(e->sun), k);
    sc.lit = rgb_mix(sc.lit, rgb_of(e->lit), k);
    ease(&sc.light, en_light, k);
    n = !sc.made ? SKY_H : sc.dark ? 12 : en_light > 0.74f ? 3 : 1;
    if (!sc.made) {
        sc.dim = 1.0f;
        sc.dark = 0;
        sc.style = proj.style;
    }
    for (i = 0; i < n; i++) {
        sky_row((int)(sc.ord * 77u % SKY_H));
        sc.ord++;
    }
    sc.made = 1;
    if (sc.dark) {
        sc.left -= n;
        if (sc.left <= 0)
            sc.dark = 0;
    } else if (sc.dim < 1.0f)
        sc.dim = fm_minf(sc.dim + 0.011f, 1.0f);
}

/* the canvas, its old picture sent, not cleared (every pixel is drawn) */
static void sc_begin(uint32_t h)
{
    lcd_sync();
    cv_w = 240;
    cv_h = h;
    cv_oy = cv_y0 = 0;
    cv_y1 = (int32_t)h;
}
/* a soft light: a bright middle, a glow falling off to r */
static void glow(float cx, float cy, float r, uint16_t c, float a)
{
    int32_t x, y, x0 = (int32_t)(cx - r), x1 = (int32_t)(cx + r + 1.0f), y0 = (int32_t)(cy - r),
            y1 = (int32_t)(cy + r + 1.0f);
    float ir = 1.0f / (r * r);
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, d = 1.0f - (dx * dx + dy * dy) * ir;
            if (d > 0.0f)
                px_blend(x, y, c, (uint32_t)q16(a * d * d));
        }
}
/* a pixel's blend with both halves of it at once, a 0..32 */
static inline void px_mix(uint16_t *q, uint32_t c, uint32_t a)
{
    uint32_t b = swap16(*q), n = 32u - a;
    *q = swap16((((b & 0xF81Fu) * n + (c & 0xF81Fu) * a) >> 5 & 0xF81Fu) | (((b & 0x07E0u) * n + (c & 0x07E0u) * a) >> 5 & 0x07E0u));
}
/* a dot anywhere between pixels: shared out over the four it touches */
static void dot(float x, float y, uint16_t c, float a)
{
    int32_t ix = (int32_t)(x + 8.0f) - 8, iy = (int32_t)(y + 8.0f) - 8 + cv_oy, v, w, k;
    uint16_t *q;
    if (iy < cv_y0 || iy + 1 >= cv_y1 || ix < 0 || ix >= 239) {
        if (iy + 1 < cv_y0 || iy >= cv_y1 || ix < -1 || ix >= 240)
            return;
        a *= 16.0f;                              /* over an edge: a pixel at a time */
        x -= (float)ix;
        y -= (float)(iy - cv_oy);
        iy -= cv_oy;
        px_blend(ix, iy, c, (uint32_t)(a * (1.0f - x) * (1.0f - y) + 0.5f));
        px_blend(ix + 1, iy, c, (uint32_t)(a * x * (1.0f - y) + 0.5f));
        px_blend(ix, iy + 1, c, (uint32_t)(a * (1.0f - x) * y + 0.5f));
        px_blend(ix + 1, iy + 1, c, (uint32_t)(a * x * y + 0.5f));
        return;
    }
    k = (int32_t)(a * 32.0f + 0.5f);
    v = (int32_t)((x - (float)ix) * (float)k + 0.5f);              /* of k: to the right; of each, to the row below */
    w = (int32_t)((y - (float)(iy - cv_oy)) * 32.0f + 0.5f);
    q = &cv_px[iy * 240 + ix];
    k -= v;
    ix = k * w >> 5;
    px_mix(q, c, (uint32_t)(k - ix));
    px_mix(q + 240, c, (uint32_t)ix);
    ix = v * w >> 5;
    px_mix(q + 1, c, (uint32_t)(v - ix));
    px_mix(q + 241, c, (uint32_t)ix);
}
static void hdot(float x, int32_t y, uint16_t c, float a)        /* the same on a whole row: two pixels */
{
    int32_t ix = (int32_t)(x + 8.0f) - 8;
    float u = x - (float)ix;
    a = a * 16.0f;
    px_blend(ix, y, c, (uint32_t)(a * (1.0f - u) + 0.5f));
    px_blend(ix + 1, y, c, (uint32_t)(a * u + 0.5f));
}

static struct { float x, y, s, a, w, f; } bp[EN_NBIRD];   /* the birds as the screen has them, this frame */
static float bp_hz, bp_ys;
static void birds_look(float hz, float ys, uint32_t ms)   /* where they all are, once a frame */
{
    int i;
    bp_hz = hz;
    bp_ys = ys;
    for (i = 0; i < EN_NBIRD; i++) {
        en_bird_t b = EN_BIRD[i];
        float s = 1.0f / (1.0f + 0.32f * fm_clampf(b.z, -1.0f, 1.6f)), bk = EN_BANK[i / EN_PERSEC];
        bp[i].x = 120.0f + b.x * s * 95.0f;
        bp[i].y = hz - b.y * s * ys;
        bp[i].s = s;
        bp[i].a = (float)EN_UP[i] * (1.0f / 16.0f) * fm_minf(0.62f + 0.55f * (s - 0.75f) + 0.35f * bk, 1.0f);
        bp[i].w = s * (0.95f + 0.75f * bk);
        bp[i].f = (i & 1 ? 1.0f : -1.0f) * sway(ms, 3900u + (uint32_t)(i * 37 % 800), (float)i * 0.171f) * s * 0.85f;
    }
}
static void birds(void)
{
    static const uint16_t INK = RGB(12, 5, 16);
    int i;
    for (i = 0; i < EN_NBIRD; i++) {
        int j = i + 3 - (i % EN_PERSEC >= EN_PERSEC - 3 ? EN_PERSEC : 0), k = i + EN_PERSEC, m = i + 8 - (i % EN_PERSEC >= EN_PERSEC - 8 ? EN_PERSEC : 0);
        float x = bp[i].x, y = bp[i].y, a = bp[i].a, w = bp[i].w;
        if (a < 0.03f)
            continue;
        dot(x, y, INK, fm_minf(a * 1.35f, 1.0f));                /* a body, two wings beating */
        dot(x - w, y - 0.3f + bp[i].f, INK, a * 0.62f);
        dot(x + w, y - 0.3f + bp[i].f, INK, a * 0.62f);
        /* the birds behind it: two between it and its neighbours, one towards the next of the flock */
        dot(x * 0.42f + bp[m].x * 0.58f - 1.3f * bp[j].f, y * 0.42f + bp[m].y * 0.58f - 1.2f * bp[i].f, INK, a * bp[m].a * 0.62f);
        dot(x * 0.55f + bp[j].x * 0.45f + bp[i].f, y * 0.55f + bp[j].y * 0.45f + 1.7f * bp[j].f, INK, a * bp[j].a * 0.72f);
        if (k < EN_NBIRD) {
            float u = 0.25f + 0.5f * (float)(i * 7 % 13) * (1.0f / 13.0f);
            dot(x + (bp[k].x - x) * u - 1.5f * bp[i].f, y + (bp[k].y - y) * u + 1.5f * bp[k].f, INK, a * bp[k].a * 0.62f);
        }
        if (i & 1)                               /* in the water, faintly */
            dot(x, bp_hz + 2.0f + (bp_hz - y) * 0.20f, INK, a * 0.16f);
    }
}
static uint16_t inst_col(int i)
{
    static const uint16_t C[I_N] = {RGB(226, 240, 255), RGB(255, 206, 132), RGB(255, 190, 170), RGB(255, 246, 214)};
    return C[(unsigned)i < I_N ? i : 0];
}
static void glints(uint32_t ms)                  /* each glassy note: the bird it belongs to catches the light */
{
    int i;
    for (i = 0; i < EN_NGLINT; i++) {
        en_glint_t g = *(const en_glint_t *)&EN_GLINT[i];
        float t, a, x, y;
        uint16_t c = inst_col(g.inst);
        if (!g.ms || ms - g.ms > 2200u)
            continue;
        t = (float)(ms - g.ms) * 0.001f;
        a = (0.55f + 0.0045f * (float)g.vel) * fm_expf(-1.5f * t) * (1.0f - t * (1.0f / 2.2f));
        if (g.bird == EN_KEYBIRD) {              /* a key: a star over the flock */
            x = 20.0f + (float)(g.note * 7 % 200);
            y = bp_hz - bp_ys * (1.02f + 0.012f * (float)(g.note % 12));
        } else {
            x = bp[g.bird % EN_NBIRD].x;
            y = bp[g.bird % EN_NBIRD].y;
        }
        glow(x, y, 4.5f + 5.0f * fm_minf(t * 5.0f, 1.0f), c, a * 0.85f);
        dot(x - 0.5f, y - 0.5f, RGB(255, 255, 255), fm_minf(a * 1.8f, 1.0f));
    }
}

static void sun(int32_t hz)                      /* the sun, behind the clouds and the trees */
{
    float sy = sun_y(), dr = cloud_drift();
    int32_t x, y, x0 = (int32_t)sc.sx - 11, y0 = (int32_t)sy - 11, dy = hz - SKY_H;
    for (y = y0; y < y0 + 23 && y < SKY_H; y++)
        for (x = x0; x < x0 + 23; x++) {
            float u = (float)x - sc.sx, v = (float)y - sy, a = 9.6f - fm_sqrtf(u * u + v * v);
            if (a <= 0.0f || (uint32_t)x >= 240u || y >= SKY_H - (int32_t)sc.tree[x])
                continue;
            a = fm_minf(a, 1.0f) * sm(sc.dim) * (1.0f - 0.8f * cloud_at(streak((float)x, (float)y, dr)) * cloud_env((float)y * (1.0f / (float)SKY_H)));
            px_blend(x, y + dy, rgb_565(sc.sun, 0.5f), (uint32_t)(a * 16.0f));
        }
}
/* between evenings everything goes over into one dark colour: m 32 as it is, 0 dark */
static uint32_t dim_of(void) { return (uint32_t)(32.0f * sm(sc.dim) + 0.5f); }
static uint32_t dimmed(uint32_t c, uint32_t m)
{
    const uint32_t D = RGB(30, 19, 38), n = 32u - m;
    return (((c & 0xF81Fu) * m + (D & 0xF81Fu) * n + 0x8010u) >> 5 & 0xF81Fu) |
           (((c & 0x07E0u) * m + (D & 0x07E0u) * n + 0x200u) >> 5 & 0x07E0u);
}
static void stars(int32_t hz, uint32_t ms)       /* the first few, at the very end of an evening */
{
    float a = sm((sc.light - 0.90f) * 10.0f) * sm(sc.dim);
    int i;
    if (a < 0.05f)
        return;
    for (i = 0; i < 16; i++) {
        uint32_t h = sc_hash((uint32_t)i, sc.track);
        int32_t y = (int32_t)(h >> 8 & 127u);
        float b = a * (0.5f - 0.0032f * (float)y) * (0.8f + 0.2f * sway(ms, 300u + (h >> 20 & 255u), (float)i * 0.37f));
        px_blend((int32_t)(h % 240u), hz - SKY_H + 2 + y, RGB(255, 244, 236), (uint32_t)(16.0f * (i < 4 ? 1.7f * b : b)));
    }
}
static void water(int32_t y0, int32_t n, uint32_t ms)     /* n rows from y0: the sky, upside down */
{
    int32_t j, x, y;
    uint32_t m = dim_of();
    for (j = 0; j < n; j++) {
        float d = (float)j;
        int32_t src = SKY_H - 1 - (int32_t)(d * 2.1f), wob;
        const uint16_t *p;
        uint16_t *q;
        y = y0 + j + cv_oy;
        if (y < cv_y0 || y >= cv_y1)
            continue;
        wob = (int32_t)(fm_sin_turns(d * 0.13f - (float)(ms * 260u & 0xFFFFFu) * (1.0f / 1048576.0f)) * (0.8f + d * 0.06f) +
                        sway(ms, 420u, d * 0.31f) * 0.9f + 20.0f) - 20;
        p = &sky[(src < 0 ? 0 : src) * 240];
        q = &cv_px[y * 240];
        for (x = 0; x < 240; x++) {
            int32_t u = x + wob;
            uint32_t c = swap16(p[u < 0 ? 0 : u > 239 ? 239 : u]);
            c = (c >> 1 & 0x7BEFu) + (c >> 2 & 0x3807u) + (c >> 3 & 0x00E0u) + (c >> 4 & 0x0060u);   /* darker */
            if (m < 32u)
                c = dimmed(c, m);
            q[x] = swap16(c);
        }
        if (m > 24u) {                           /* a few bright ripples under the light */
            uint32_t h = sc_hash((uint32_t)j, ms / 700u), k;
            for (k = 0; k < 2u; k++, h = h * 69069u + 1u) {
                int32_t gx = (int32_t)sc.sx + (int32_t)(((float)(h >> 16 & 255u) * (1.0f / 128.0f) - 1.0f) * (16.0f + d * 1.6f));
                int32_t ln = 3 + (int32_t)(h >> 8 & 3u) + j / 6;
                for (x = 0; x < ln; x++)
                    px_blend(gx + x, y0 + j, rgb_565(sc.sun, 0.5f), (uint32_t)(5.0f - 3.5f * sc.light));
            }
        }
    }
}
/* the near bank and its reeds, swaying; they stir when the flock drops in among them */
static void reeds(int32_t base, int32_t bottom, float tall, int n, uint32_t ms)
{
    static const uint16_t BANK = RGB(22, 13, 26), BLADE = RGB(28, 16, 30), HEAD = RGB(52, 28, 34);
    static float up0;
    int32_t x, y;
    int i;
    ease(&sc.gust, fm_minf(fm_fabsf(en_up - up0) * 26.0f, 1.0f), 0.06f);
    up0 = en_up;
    if (base - (int32_t)tall - 4 + cv_oy >= cv_y1)
        return;
    for (x = 0; x < 240; x++) {
        int32_t t = base + (int32_t)(3.0f * sc_noise((float)x * 0.06f, 20.5f));
        for (y = t; y < bottom; y++)
            cv_pset(x, y, BANK);
    }
    for (i = 0; i < n; i++) {
        uint32_t h = sc_hash((uint32_t)i, 77u);
        float x0 = -4.0f + 248.0f * ((float)i + (float)(h & 255u) * (1.0f / 255.0f)) / (float)n, sd, hh, sw, ln;
        int k, top;
        sd = fm_fabsf(x0 - 120.0f) * (1.0f / 120.0f);          /* taller at the sides: the sky stays open */
        sw = (float)(h >> 8 & 255u) * (1.0f / 255.0f);
        hh = tall * (0.26f + 0.74f * sd * sd) * (0.42f + 0.58f * sw);
        sw = (1.0f + 1.4f * sc.gust) * (sway(ms, 130u, x0 * 0.006f) * 2.4f + sway(ms, 410u, x0 * 0.021f + 0.3f) * (0.7f + 2.0f * sc.gust));
        ln = ((float)(h >> 16 & 255u) * (1.0f / 255.0f) - 0.5f) * (0.22f * hh + 5.0f);
        top = (int)hh;
        for (k = 0; k < top; k++) {
            float u = (float)k / hh, bx = x0 + (ln + sw * hh * 0.045f) * u * u;
            hdot(bx, base + 2 - k, BLADE, u > 0.8f ? 0.8f : 1.0f);
            if (u < 0.45f && (i & 1))
                px_blend((int32_t)bx + 1, base + 2 - k, BLADE, 9u);
            if (hh > 26.0f && (h >> 24 & 3u) == 0u && k >= top - 8 && k < top - 1) {           /* reedmace */
                px_blend((int32_t)(bx + 0.5f), base + 2 - k, HEAD, 16u);
                px_blend((int32_t)(bx + 0.5f) - 1, base + 2 - k, HEAD, 12u);
                px_blend((int32_t)(bx + 0.5f) + 1, base + 2 - k, HEAD, 12u);
            } else if (hh > 12.0f && (h >> 24 & 3u) == 1u && u > 0.72f) {                      /* a plume */
                float w = 2.4f * (1.0f - u) * 3.5f;
                hdot(bx + 0.9f + w * 0.5f, base + 2 - k, BLADE, 0.5f);
                hdot(bx + 0.9f + w, base + 3 - k, BLADE, 0.3f);
            }
        }
    }
}
/* a row of sky into the canvas, darkened while an evening goes over into the next */
static void sky_copy(int32_t cy, const uint16_t *p)
{
    uint16_t *q = &cv_px[cy * 240];
    uint32_t m = dim_of(), x;
    if (m >= 32u) {
        memcpy(q, p, 480u);
        return;
    }
    for (x = 0; x < 240u; x++)
        q[x] = swap16(dimmed(swap16(p[x]), m));
}
/* everything of it that falls in the canvas: the horizon at row hz, `bottom` rows in all */
static void scene(int32_t hz, int32_t bottom, int32_t water_n, float tall, int nreed, uint32_t ms)
{
    int32_t y0 = -cv_oy, y1 = y0 + (int32_t)cv_h, top = hz - SKY_H, a = y0 > top ? y0 : top, b = y1 < hz ? y1 : hz;
    int32_t y;
    for (y = a; y < b; y++)
        sky_copy(y + cv_oy, &sky[(y - top) * 240]);
    for (y = y0; y < top && y < y1; y++)         /* (over the sky's top row: more of it) */
        sky_copy(y + cv_oy, &sky[(y & 3) * 240]);
    stars(hz, ms);
    sun(hz);
    water(hz, water_n, ms);
    birds();
    glints(ms);
    reeds(hz + water_n - 3, bottom, tall, nreed, ms);
}

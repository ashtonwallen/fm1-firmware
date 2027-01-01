/* SPDX-License-Identifier: MPL-2.0
 * LONG ORBIT: ashtonwallen, 2027 */
/* The picture: a star, a long thin ellipse round it seen at a slant, and the comet on it, where the engine has it. Part
 * of the unity build, inside ui.c (after its px_blend and friends).
 *
 * Everything is light on black, so everything adds: px_add puts a little of a colour over what is there, dithered
 * because 16 bits would show steps in a soft glow. The view comes in towards the star as the comet does. The comet's
 * tail points away from the star and grows on the way in; each note of the tail's broken chords is a spark that runs
 * down it. A single note is a ring from the comet, a planet's note a ring from the planet. Each planet has an arc behind
 * it, where it has been, and meets the comet where the engine says.
 *
 * Two sizes: in the window between the header and the knobs, and, when nothing has been touched for a while, over the
 * whole screen, in two halves. */

typedef struct { uint32_t r, g, b; } lum_t;      /* a colour in the canvas's steps, x 256 */
static const struct { uint8_t star[3], tail[3]; } TINT[NSTYLES] = {
    {{255, 214, 150}, {150, 200, 255}}, {{206, 222, 255}, {120, 236, 220}}, {{255, 232, 170}, {206, 218, 255}},
    {{255, 240, 222}, {188, 192, 206}}, {{255, 178, 112}, {188, 162, 255}}, {{255, 204, 146}, {206, 194, 170}},
    {{255, 236, 190}, {140, 222, 190}}, {{255, 220, 184}, {255, 188, 160}}, {{255, 146, 104}, {170, 192, 242}},
    {{255, 206, 112}, {240, 210, 150}}, {{255, 244, 228}, {255, 200, 124}}, {{255, 192, 120}, {150, 220, 242}},
    {{232, 212, 255}, {180, 152, 255}},
};
static const uint8_t PLANET_C[8][3] = {{196, 176, 150}, {150, 176, 206}, {206, 158, 128}, {166, 196, 178},
                                       {214, 198, 152}, {176, 160, 200}, {140, 190, 200}, {204, 204, 212}};

#define NSEG 96                                  /* the ellipse's pieces */
#define GLOW_N 64
static uint8_t glow_t[GLOW_N][GLOW_N] __attribute__((section(".pool")));   /* a quarter of a soft light, 0..255 */
static float seg_c[NSEG + 1], seg_s[NSEG + 1];
static struct {
    uint8_t made, style;
    float dim;                                   /* 1, or on its way down and up between places */
    float n;                                     /* how near, easing: the view follows it */
    float cx, cy, sx, sy;                        /* the view: where the plane's zero falls, a unit across and down */
    float co, si;                                /* the plane turned */
    float hx, hy;                                /* the comet: in the plane, and on the screen */
    float px, py, vx, vy, near_, e;
    float tl[3];                                 /* the tail: which way it goes, in the plane, and how far */
    lum_t star, tail, path, arc;
    uint32_t u;
} sc;

static float sm(float x) { return x <= 0.0f ? 0.0f : x >= 1.0f ? 1.0f : x * x * (3.0f - 2.0f * x); }
/* a slow turning, m / 1048.576 a second, that never jumps */
static float sway(uint32_t ms, uint32_t m, float ph)
{
    return fm_sin_turns((float)(ms * m & 0xFFFFFu) * (1.0f / 1048576.0f) + ph);
}
static lum_t lum(const uint8_t *c, float k)
{
    lum_t l = {(uint32_t)((float)c[0] * k * (31.0f * 256.0f / 255.0f)), (uint32_t)((float)c[1] * k * (63.0f * 256.0f / 255.0f)),
               (uint32_t)((float)c[2] * k * (31.0f * 256.0f / 255.0f))};
    return l;
}
static lum_t lum_mix(lum_t a, lum_t b, float t)
{
    lum_t c = {(uint32_t)((float)a.r + ((float)b.r - (float)a.r) * t), (uint32_t)((float)a.g + ((float)b.g - (float)a.g) * t),
               (uint32_t)((float)a.b + ((float)b.b - (float)a.b) * t)};
    return c;
}

/* light on a pixel, a 0..256 */
static inline void add_q(uint16_t *q, int32_t x, int32_t y, const lum_t *c, uint32_t a)
{
    static const uint16_t B4[4][4] = {{0x0800, 0x8800, 0x2800, 0xA800}, {0xC800, 0x4800, 0xE800, 0x6800},
                                      {0x3800, 0xB800, 0x1800, 0x9800}, {0xF800, 0x7800, 0xD800, 0x5800}};
    uint32_t v = swap16(*q), d = B4[y & 3][x & 3], r, g, b;
    r = (v >> 11) + ((c->r * a + d) >> 16);
    g = ((v >> 5) & 63u) + ((c->g * a + d) >> 16);
    b = (v & 31u) + ((c->b * a + d) >> 16);
    r = r > 31u ? 31u : r, g = g > 63u ? 63u : g, b = b > 31u ? 31u : b;
    *q = swap16(r << 11 | g << 5 | b);
}
static inline void px_add(int32_t x, int32_t y, const lum_t *c, uint32_t a)
{
    int32_t yy = y + cv_oy;
    if ((uint32_t)x < 240u && yy >= cv_y0 && yy < cv_y1)
        add_q(&cv_px[yy * 240 + x], x, y, c, a);
}
/* a thin line of light, its strength going from a0 to a1 (0..1) */
static void ray(float x0, float y0, float x1, float y1, const lum_t *c, float a0, float a1)
{
    float dx = x1 - x0, dy = y1 - y0, t, g, a, da, lo = y0 < y1 ? y0 : y1, hi = y0 < y1 ? y1 : y0;
    int32_t i, n, p;
    if (hi + 2.0f < (float)(cv_y0 - cv_oy) || lo - 2.0f > (float)(cv_y1 - cv_oy) || (x0 < -2.0f && x1 < -2.0f) ||
        (x0 > 242.0f && x1 > 242.0f) || (a0 < 0.004f && a1 < 0.004f))
        return;
    if (fm_fabsf(dx) >= fm_fabsf(dy)) {
        if (dx < 0.0f) {
            t = x0, x0 = x1, x1 = t, t = y0, y0 = y1, y1 = t, t = a0, a0 = a1, a1 = t;
            dx = -dx, dy = -dy;
        }
        if (dx < 0.01f)
            return;
        g = dy / dx;
        p = (int32_t)fm_floorf(x0 + 0.5f);
        n = (int32_t)fm_floorf(x1 + 0.5f) - p;
        y0 += g * ((float)p - x0);
        da = (a1 - a0) * 256.0f / dx, a = a0 * 256.0f;
        for (i = 0; i < n; i++, y0 += g, a += da) {
            int32_t f = (int32_t)(y0 + 64.0f) - 64;
            float u = y0 - (float)f;
            px_add(p + i, f, c, (uint32_t)(a * (1.0f - u)));
            px_add(p + i, f + 1, c, (uint32_t)(a * u));
        }
    } else {
        if (dy < 0.0f) {
            t = x0, x0 = x1, x1 = t, t = y0, y0 = y1, y1 = t, t = a0, a0 = a1, a1 = t;
            dx = -dx, dy = -dy;
        }
        g = dx / dy;
        p = (int32_t)fm_floorf(y0 + 0.5f);
        n = (int32_t)fm_floorf(y1 + 0.5f) - p;
        x0 += g * ((float)p - y0);
        da = (a1 - a0) * 256.0f / dy, a = a0 * 256.0f;
        for (i = 0; i < n; i++, x0 += g, a += da) {
            int32_t f = (int32_t)(x0 + 64.0f) - 64;
            float u = x0 - (float)f;
            px_add(f, p + i, c, (uint32_t)(a * (1.0f - u)));
            px_add(f + 1, p + i, c, (uint32_t)(a * u));
        }
    }
}
static void spot(float x, float y, const lum_t *c, float a)      /* a dot anywhere between pixels */
{
    int32_t ix = (int32_t)(x + 64.0f) - 64, iy = (int32_t)(y + 64.0f) - 64;
    float u = x - (float)ix, v = y - (float)iy;
    a *= 256.0f;
    px_add(ix, iy, c, (uint32_t)(a * (1.0f - u) * (1.0f - v)));
    px_add(ix + 1, iy, c, (uint32_t)(a * u * (1.0f - v)));
    px_add(ix, iy + 1, c, (uint32_t)(a * (1.0f - u) * v));
    px_add(ix + 1, iy + 1, c, (uint32_t)(a * u * v));
}
/* a soft light, r pixels to nothing. Its strengths are worked out once for the 256 steps of the glow, all three colours
 * in one word with four bits of fraction and a spare bit each, so a pixel is an add */
#define HP(r, g, b) ((uint32_t)(r) << 21 | (uint32_t)(g) << 10 | (uint32_t)(b))
static void halo(float x, float y, float r, const lum_t *c, float a)
{
    static const uint8_t B4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    static uint32_t tab[256];
    int32_t y0 = (int32_t)(y - r), y1 = (int32_t)(y + r) + 1, i, j, z0 = 256;
    float k = (float)GLOW_N / r;
    uint32_t m = (uint32_t)(fm_clampf(a, 0.0f, 2.0f) * 257.0f), dt[4];
    if (r < 1.0f || !m)
        return;
    for (i = 0; i < 256; i++) {
        uint32_t w = (uint32_t)i * m >> 8, cr = c->r * w >> 12, cg = c->g * w >> 12, cb = c->b * w >> 12;
        tab[i] = HP(cr > 496u ? 496u : cr, cg > 1008u ? 1008u : cg, cb > 496u ? 496u : cb);
        if (z0 == 256 && tab[i])
            z0 = i;                              /* (fainter than this adds nothing) */
    }
    y0 = y0 < cv_y0 - cv_oy ? cv_y0 - cv_oy : y0, y1 = y1 > cv_y1 - cv_oy - 1 ? cv_y1 - cv_oy - 1 : y1;
    for (j = y0; j <= y1; j++) {
        float dy = (float)j - y, w = r * r - dy * dy;
        int32_t v = (int32_t)(fm_fabsf(dy) * k), h = (int32_t)(k * 65536.0f), ux, x0, x1;
        const uint8_t *g;
        uint16_t *q;
        if (v >= GLOW_N || w <= 0.0f)
            continue;
        w = fm_sqrtf(w);
        x0 = (int32_t)(x - w), x1 = (int32_t)(x + w) + 1;
        x0 = x0 < 0 ? 0 : x0, x1 = x1 > 239 ? 239 : x1;
        ux = (int32_t)(((float)x0 - x) * k * 65536.0f);
        q = &cv_px[(j + cv_oy) * 240 + x0];
        g = glow_t[v];
        for (i = 0; i < 4; i++)
            dt[i] = HP(B4[j & 3][i], B4[j & 3][i], B4[j & 3][i]);
        for (i = x0; i <= x1; i++, q++, ux += h) {
            int32_t o = (ux < 0 ? -ux : ux) >> 16;
            uint32_t z, p, n;
            if (o >= GLOW_N || (int32_t)(z = g[o]) < z0)
                continue;
            p = swap16(*q);
            n = HP((p >> 11) << 4, (p >> 5 & 63u) << 4, (p & 31u) << 4) + tab[z] + dt[i & 3];
            if (n & HP(512, 1024, 512)) {        /* past full: full */
                if (n & HP(512, 0, 0))
                    n = (n | HP(511, 0, 0)) & ~HP(512, 0, 0);
                if (n & HP(0, 1024, 0))
                    n = (n | HP(0, 1023, 0)) & ~HP(0, 1024, 0);
                if (n & HP(0, 0, 512))
                    n = (n | HP(0, 0, 511)) & ~HP(0, 0, 512);
            }
            *q = swap16((n >> 25 & 31u) << 11 | (n >> 14 & 63u) << 5 | (n >> 4 & 31u));
        }
    }
}
static void ring(float x, float y, float r, const lum_t *c, float a)   /* lying in the plane of the orbits */
{
    int i;
    float x0 = x + r, y0 = y, q = sc.sy / sc.sx;
    for (i = 4; i <= NSEG; i += 4) {
        float x1 = x + seg_c[i] * r, y1 = y + seg_s[i] * r * q;
        ray(x0, y0, x1, y1, c, a, a);
        x0 = x1, y0 = y1;
    }
}
static void on_screen(float x, float y, float *sx, float *sy)    /* a point of the plane (the star is its zero) */
{
    *sx = sc.cx + (x * sc.co - y * sc.si) * sc.sx;
    *sy = sc.cy - (x * sc.si + y * sc.co) * sc.sy;
}

/* where everything is, once a frame: u the comet's place (the engine's, or where ALGORITHM has wound it) */
static void look(uint32_t u, float ox, float oy, float big)   /* ox, oy: the view's middle; big: how far it comes in */
{
    float x, c, s, e = en_ecc, b, w, scl, mx, my, d, om, want;
    int i, j;
    if (!sc.made) {
        for (i = 0; i <= NSEG; i++) {
            seg_c[i] = fm_cosf(FM_TWO_PI * (float)i / (float)NSEG);
            seg_s[i] = fm_sinf(FM_TWO_PI * (float)i / (float)NSEG);
        }
        for (j = 0; j < GLOW_N; j++)             /* the square of a bell: a bright middle, a long soft foot */
            for (i = 0; i < GLOW_N; i++) {
                float t = (float)(i * i + j * j) * (1.0f / (float)(GLOW_N * GLOW_N)), k = 1.0f - t;
                glow_t[j][i] = (uint8_t)(t >= 1.0f ? 0.0f : 255.0f * k * k * (0.16f + 0.84f / (1.0f + 46.0f * t)));
            }
        sc.made = 1;
        sc.style = proj.style;
        sc.n = en_near_of(u, e);
    }
    /* between places the picture goes dark and comes back */
    want = en_fading ? 0.0f : 1.0f;
    sc.dim += fm_clampf(want - sc.dim, -0.06f, 0.025f);
    if (sc.dim < 0.08f || !en_fading)
        sc.style = proj.style;
    sc.e = e;
    sc.u = u;
    x = en_kepler(u, e);
    c = fm_cosf(x), s = fm_sinf(x);
    b = fm_sqrtf(1.0f - e * e);
    sc.near_ = 0.5f + 0.5f * c;
    sc.px = c - e, sc.py = b * s;
    d = 1.0f / (1.0f - e * c);
    sc.vx = -s * d, sc.vy = b * c * d;
    if (sc.dim < 0.1f)
        sc.n = sc.near_;
    sc.n += (sc.near_ - sc.n) * 0.06f;
    w = sm((sc.n - 0.04f) * 1.06f);
    om = -0.49f + 0.07f * sway(en_now_ms, 5u, 0.1f) + 0.20f * w;
    sc.co = fm_cosf(om), sc.si = fm_sinf(om);
    scl = 106.0f + 128.0f * w * big;
    sc.sx = scl;
    sc.sy = scl * (0.47f + 0.03f * sway(en_now_ms, 7u, 0.6f));
    mx = -e + (e + sc.px * 0.42f + 0.02f) * w, my = sc.py * 0.42f * w;     /* the middle of the view: the ellipse's, or between
                                                                            * the comet and the star */
    sc.cx = ox - (mx * sc.co - my * sc.si) * sc.sx;
    sc.cy = oy + (mx * sc.si + my * sc.co) * sc.sy;
    on_screen(sc.px, sc.py, &sc.hx, &sc.hy);
    d = 1.0f / fm_sqrtf(sc.px * sc.px + sc.py * sc.py);
    sc.tl[0] = sc.px * d, sc.tl[1] = sc.py * d;
    sc.tl[2] = 0.03f + (0.74f * fm_powf(sc.near_, 1.2f) + 0.14f * en_tail * sc.near_) * (1.0f - 0.28f * w);
    sc.star = lum(TINT[sc.style].star, sc.dim);
    sc.tail = lum(TINT[sc.style].tail, sc.dim);
}
static void tail_at(float t, float side, float *x, float *y)     /* a point of the tail: t along it, side -1..1 across */
{
    float l = sc.tl[2] * t, w = side * (0.016f + 0.20f * l) * (1.0f - 0.25f * t), bend = -0.20f * t * l;
    float vn = 1.0f / fm_sqrtf(sc.vx * sc.vx + sc.vy * sc.vy);
    on_screen(sc.px + sc.tl[0] * l - sc.tl[1] * w + sc.vx * vn * bend, sc.py + sc.tl[1] * l + sc.tl[0] * w + sc.vy * vn * bend, x, y);
}

static void far_stars(void)
{
    static const uint8_t W[3] = {190, 204, 232};
    lum_t c = lum(W, 0.35f + 0.65f * sc.dim);
    float mx = (sc.cx - 120.0f) * 0.035f, my = (sc.cy - 80.0f) * 0.035f;
    uint32_t i, h = 0x1F2E3D4Cu;
    for (i = 0; i < 58u; i++) {
        float x, y, a;
        h = en_rand(0x57A25u, i);
        x = (float)(h & 1023u) * 0.25f - 8.0f + mx;
        y = (float)(h >> 10 & 1023u) * 0.25f - 8.0f + my;
        a = 0.14f + 0.44f * (float)(h >> 20 & 15u) * (float)(h >> 24 & 15u) * (1.0f / 225.0f);
        if (i % 9u == 0u)                        /* a few of them waver */
            a *= 0.75f + 0.25f * sway(en_now_ms, 90u + i, (float)i * 0.13f);
        spot(x, y, &c, a);
    }
}
static void path(void)                           /* the comet's: brighter where it has just been */
{
    float e = sc.e, b = fm_sqrtf(1.0f - e * e), x0, y0, a0 = 0.0f, m = (float)(sc.u >> 8) * (1.0f / 16777216.0f) - 0.5f;
    int i;
    on_screen(1.0f - e, 0.0f, &x0, &y0);
    for (i = 0; i <= NSEG; i++) {
        float x1, y1, t = (float)i * (1.0f / (float)NSEG) - e * seg_s[i] * (1.0f / FM_TWO_PI), g = m - t, a1;   /* its place, so how long ago */
        g -= fm_floorf(g);
        a1 = 0.10f + 0.34f * (1.0f - g) * (1.0f - g) * (1.0f - g) * (g < 0.998f ? 1.0f : 0.3f);
        on_screen(seg_c[i] - e, b * seg_s[i], &x1, &y1);
        if (i)
            ray(x0, y0, x1, y1, &sc.tail, fm_fabsf(a1 - a0) > 0.2f ? fm_minf(a0, a1) : a0, a1);
        x0 = x1, y0 = y1, a0 = a1;
    }
}
static float planet_lit[EN_NPLANET];
static void planets(int front)                   /* those behind the star first, then those before it */
{
    int i, k;
    float r0 = sc.sx * (1.0f / 106.0f), edge = (float)(sc.u >> 8) * (1.0f / 16777216.0f);
    edge = sm(fm_minf(edge, 1.0f - edge) * 50.0f);   /* at the far end the next lap's take their places, unseen */
    for (i = 0; i < EN_NPLANET; i++) {
        float r = EN_PLANET[i].r, x = EN_PLANET[i].mx * r, y = EN_PLANET[i].my * r, t, c, s, sx, sy, qx, qy, pr, lx, ly, ld, a;
        int32_t ix, iy;
        lum_t pc;
        if (r <= 0.0f)
            continue;
        t = (float)(int32_t)(sc.u - EN_PLANET[i].u) * (1.0f / 4294967296.0f);      /* since the comet met it, in laps */
        if (sc.u >= EN_PLANET[i].u && t < 0.0f)
            t += 1.0f;
        else if (sc.u < EN_PLANET[i].u && t > 0.0f)
            t -= 1.0f;
        t /= r * fm_sqrtf(r);                    /* a planet's year, by its distance */
        t -= fm_floorf(t);
        c = fm_sin_turns(t + 0.25f), s = fm_sin_turns(t);
        t = x * c - y * s, y = x * s + y * c, x = t;
        if ((x * sc.si + y * sc.co < 0.0f) != front)
            continue;
        a = edge * sc.dim;
        on_screen(x, y, &sx, &sy);
        {                                        /* its arc */
            const float ac = 0.99144f, as = -0.13053f;   /* 7.5 degrees back */
            float ax = x, ay = y, x0 = sx, y0 = sy, g = 0.30f + 0.5f * planet_lit[i];
            lum_t lc = lum(PLANET_C[EN_PLANET[i].kind & 7], a * 0.75f);
            for (k = 0; k < 17; k++) {
                float bx = ax * ac - ay * as, by = ax * as + ay * ac, x1, y1, g1 = g * 0.84f;
                on_screen(bx, by, &x1, &y1);
                ray(x0, y0, x1, y1, &lc, g, g1);
                ax = bx, ay = by, x0 = x1, y0 = y1, g = g1;
            }
        }
        /* the planet: a ball lit from the star's side */
        pr = (0.85f + 0.42f * (float)EN_PLANET[i].size) * (0.40f + 0.68f * r0);
        on_screen(0.0f, 0.0f, &qx, &qy);
        lx = qx - sx, ly = qy - sy;
        ld = 1.0f / (fm_sqrtf(lx * lx + ly * ly) + 0.01f);
        lx *= ld, ly *= ld;
        pc = lum(PLANET_C[EN_PLANET[i].kind & 7], a);
        if (planet_lit[i] > 0.01f)
            halo(sx, sy, 7.0f + 9.0f * r0, &pc, 0.55f * planet_lit[i]);
        for (iy = (int32_t)(sy - pr - 1.0f); iy <= (int32_t)(sy + pr + 1.5f); iy++)
            for (ix = (int32_t)(sx - pr - 1.0f); ix <= (int32_t)(sx + pr + 1.5f); ix++) {
                float dx = (float)ix - sx, dy = (float)iy - sy, d = fm_sqrtf(dx * dx + dy * dy), cover = fm_clampf(pr - d + 0.5f, 0.0f, 1.0f), l;
                if (cover <= 0.0f)
                    continue;
                l = fm_clampf(0.55f + 0.75f * (dx * lx + dy * ly) / (pr + 0.3f), 0.10f, 1.0f);
                px_blend(ix, iy, 0, (uint32_t)(cover * 16.0f));
                px_add(ix, iy, &pc, (uint32_t)(256.0f * cover * fm_minf(l + 0.4f * planet_lit[i], 1.0f)));
            }
    }
}
static void star(void)
{
    static const uint8_t HOT[3] = {255, 250, 240};
    float x, y, k = fm_sqrtf(sc.sx * (1.0f / 106.0f)), vu = fm_minf(en_vu_l + en_vu_r, 1.6f);
    lum_t hot = lum(HOT, sc.dim);
    on_screen(0.0f, 0.0f, &x, &y);
    halo(x, y, (27.0f + 20.0f * sc.n) * k * (1.0f + 0.03f * sway(en_now_ms, 130u, 0.0f)), &sc.star, 0.52f + 0.20f * vu * (0.4f + 0.6f * sc.n));
    halo(x, y, (7.0f + 1.5f * sc.n) * k, &sc.star, 1.5f);
    halo(x, y, 4.2f * k, &hot, 1.9f);
}
static void comet(uint32_t ms)
{
    static const uint8_t HOT[3] = {240, 248, 255};
    enum { NRAY = 13, NS = 9, NPUFF = 5 };
    lum_t hot = lum(HOT, sc.dim);
    float str = 0.05f + 0.34f * sm(sc.near_ * 1.5f) + 0.14f * en_tail * sc.near_, k = sc.sx * (1.0f / 106.0f), r;
    int i, j;
    if (sc.near_ > 0.10f)                        /* the tail: a soft body, widening and fading */
        for (i = 1; i <= NPUFF; i++) {
            float t = (float)i * (1.0f / (float)(NPUFF + 1)), x1, y1;
            tail_at(t * 0.92f, 0.0f, &x1, &y1);
            halo(x1, y1, 5.0f + sc.sx * sc.tl[2] * (0.05f + 0.15f * t), &sc.tail, str * (1.0f - t) * (0.62f + 0.12f * sway(ms, 50u + (uint32_t)i * 9u, (float)i * 0.3f)));
        }
    for (i = 0; i < NRAY; i++) {                 /* and a fan of fine lines, each its own length, wavering a little */
        float side = ((float)i - 6.0f) * (1.0f / 6.0f), x0, y0, a0, lg = 0.72f + 0.28f * sway(ms, 31u + (uint32_t)(i * 7 % 11) * 4u, (float)i * 0.37f);
        float a = str * (1.0f - 0.72f * side * side) * (0.72f + 0.28f * sway(ms, 64u + (uint32_t)(i * 5 % 9) * 6u, (float)i * 0.61f));
        side += 0.07f * sway(ms, 40u + (uint32_t)i * 3u, (float)i * 0.23f);
        x0 = sc.hx, y0 = sc.hy, a0 = a * 0.55f;
        for (j = 1; j <= NS; j++) {
            float t = (float)j * (1.0f / (float)NS), x1, y1, a1 = a * (1.0f - t) * (1.15f - 0.5f * t);
            tail_at(t * lg, side, &x1, &y1);
            ray(x0, y0, x1, y1, &sc.tail, a0, a1);
            x0 = x1, y0 = y1, a0 = a1;
        }
    }
    if (sc.style == 12) {                        /* (Antitail: the short spike that seems to point at the star) */
        float x1, y1, l = sc.tl[2] * 0.30f;
        on_screen(sc.px - sc.tl[0] * l, sc.py - sc.tl[1] * l, &x1, &y1);
        ray(sc.hx, sc.hy, x1, y1, &sc.tail, str * 1.2f, 0.0f);
        ray(sc.hx, sc.hy + 1.0f, x1, y1, &sc.tail, str * 0.8f, 0.0f);
    }
    r = (4.5f + 8.5f * sc.near_) * (0.6f + 0.4f * k);
    halo(sc.hx, sc.hy, r, &sc.tail, 0.75f + 0.5f * sc.near_);
    halo(sc.hx, sc.hy, 2.4f + 1.2f * sc.near_, &hot, 1.7f);
}
#define SPARK(i) (*(const en_spark_t *)&EN_SPARK[(en_spark_w - 1u - (i)) % EN_NSPARK])      /* the i-th last note */
static void planets_hear(uint32_t ms)            /* a planet's note lights it */
{
    uint32_t i;
    for (i = 0; i < EN_NPLANET; i++)
        planet_lit[i] *= 0.94f;
    for (i = 0; i < EN_NSPARK; i++) {
        en_spark_t s = SPARK(i);
        uint32_t age = ms - s.ms;
        if (!s.ms || age > 2400u)
            break;
        if (s.who) {
            float a = fm_minf((1.0f - (float)age * (1.0f / 2400.0f)) * (0.5f + (float)s.vel * (1.0f / 127.0f)), 1.0f);
            uint32_t p = (s.who - 1u) % EN_NPLANET;
            planet_lit[p] = planet_lit[p] > a ? planet_lit[p] : a;
        }
    }
}
static void notes(uint32_t ms)                   /* what has just sounded: sparks down the tail, rings */
{
    uint32_t i;
    lum_t hot = lum_mix(sc.tail, sc.star, 0.35f), ring_c = lum_mix(sc.tail, sc.star, 0.5f);
    for (i = 0; i < EN_NSPARK; i++) {
        en_spark_t s = SPARK(i);
        float t, v = (float)s.vel * (1.0f / 127.0f), x, y;
        uint32_t age = ms - s.ms;
        if (!s.ms || age > 4200u)
            break;
        if (s.who)
            continue;
        if (s.part == PT_TAIL) {
            if (age > 3000u)
                continue;
            t = (float)age * (1.0f / 3000.0f);
            tail_at(0.04f + 0.96f * t * (1.6f - 0.6f * t), fm_clampf(((float)s.note - 70.0f) * (1.0f / 15.0f), -1.0f, 1.0f) * 0.95f, &x, &y);
            spot(x, y, &hot, fm_minf((1.0f - t) * (0.55f + 1.6f * v), 1.0f));
            if (sc.n > 0.4f)
                spot(x + 0.7f, y + 0.5f, &hot, (1.0f - t) * v);
            continue;
        }
        t = (float)age * (1.0f / 4200.0f);       /* the tune, a single note, the keys: a ring; a slow pad note: from the star */
        x = sc.hx, y = sc.hy;
        if (s.part == PT_PAD)
            on_screen(0.0f, 0.0f, &x, &y);
        ring(x, y, 4.0f + (22.0f + 12.0f * sc.n) * t * (2.0f - t), &ring_c, (1.0f - t) * (1.0f - t) * (0.16f + 0.55f * v));
    }
}

/* the canvas with its old picture sent, black */
static void sc_begin(uint32_t h) { cv_begin(240, h, 0); }
static void scene(uint32_t ms)
{
    far_stars();
    path();
    planets(0);
    star();
    planets(1);
    comet(ms);
    notes(ms);
}

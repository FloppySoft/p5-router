#include "ps_logo_3d.h"

#include <stdbool.h>
#include <string.h>

/* Fixed-point scale: 127 ~= 1.0 (int32_t math avoids float/libm flash bloat) */
#define FP_ONE 127

/* Quarter-wave sine table (0..64 -> 0..127), 65 bytes total in .rodata */
static const int8_t SIN_Q[65] = {
      0,   3,   6,   9,  12,  16,  19,  22,  25,  28,  31,  34,  37,  40,  43,  46,
     49,  51,  54,  57,  60,  63,  65,  68,  71,  73,  76,  78,  81,  83,  85,  88,
     90,  92,  94,  96,  98, 100, 102, 104, 106, 107, 109, 111, 112, 113, 115, 116,
    117, 118, 120, 121, 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127, 127,
    127
};

static int32_t fp_sin(uint8_t a) {
    if (a < 64u)  return  (int32_t)SIN_Q[a];
    if (a < 128u) return  (int32_t)SIN_Q[128u - a];
    if (a < 192u) return -(int32_t)SIN_Q[a - 128u];
    return -(int32_t)SIN_Q[256u - a];
}

static int32_t fp_cos(uint8_t a) {
    return fp_sin((uint8_t)(a + 64u));
}

typedef struct {
    int16_t x, y;
} pt2_t;

/*
 * Classic PlayStation logo geometry (derived from 2D top-down unprojection):
 *   - Upright 'P' stands in plane z = P_Z_CENTER, flush with the starting end
 *     of the bottom bar of 'S' so its bottom edge aligns with S in perspective.
 *   - Flat 'S' lies on ground plane y = 0 with three parallel bars along Z and
 *     two opposing semicircular U-turns (13 bowtie-free quads, centered at 0,0).
 */
#define P_Z_CENTER   14
#define P_THICK_HALF  1
#define S_THICK_Y     0
#define PIVOT_X       9   /* Bottom-left corner of P's stem stays pinned at screen center */
#define PIVOT_Z      P_Z_CENTER

static const int8_t P_STEM[4][2] = {
    {  9,  0 }, {  9, 36 }, { 17, 32 }, { 17,  0 }
};

/* Each quad is 4 (x, y) pairs in the P upright plane (z = P_Z_CENTER) */
static const int8_t P_BOWL[][4][2] = {
    { { 17, 32 }, { 22, 29 }, { 20, 24 }, { 17, 26 } },
    { { 22, 29 }, { 26, 24 }, { 22, 21 }, { 20, 24 } },
    { { 26, 24 }, { 27, 19 }, { 22, 19 }, { 22, 21 } },
    { { 27, 19 }, { 25, 16 }, { 21, 17 }, { 22, 19 } },
    { { 25, 16 }, { 20, 15 }, { 18, 18 }, { 21, 17 } },
    { { 20, 15 }, { 17, 16 }, { 17, 19 }, { 18, 18 } },
};

/* Flat 'S' ribbon on y = 0: 3 parallel bars along Z + 2 smooth 180-deg U-turns */
static const int8_t S_QUADS[][4][2] = {
    /* Top-left bar */
    { { -16, -11 }, { -10, -11 }, { -10,  10 }, { -16,  10 } },
    /* Left rounded U-turn (5 quads) */
    { { -16,  10 }, { -14,  16 }, {  -9,  12 }, { -10,  10 } },
    { { -14,  16 }, {  -9,  19 }, {  -7,  13 }, {  -9,  12 } },
    { {  -9,  19 }, {  -3,  19 }, {  -5,  13 }, {  -7,  13 } },
    { {  -3,  19 }, {   1,  16 }, {  -4,  12 }, {  -5,  13 } },
    { {   1,  16 }, {   3,  10 }, {  -3,  10 }, {  -4,  12 } },
    /* Center spine bar */
    { {  -3,  10 }, {   3,  10 }, {   3, -10 }, {  -3, -10 } },
    /* Right rounded U-turn (5 quads) */
    { {  -3, -10 }, {  -1, -16 }, {   4, -12 }, {   3, -10 } },
    { {  -1, -16 }, {   3, -19 }, {   5, -13 }, {   4, -12 } },
    { {   3, -19 }, {   9, -19 }, {   7, -13 }, {   5, -13 } },
    { {   9, -19 }, {  14, -16 }, {   9, -12 }, {   7, -13 } },
    { {  14, -16 }, {  16, -10 }, {  10, -10 }, {   9, -12 } },
    /* Bottom-right bar (ends flush at z = P_Z_CENTER under P's stem) */
    { {  10, -10 }, {  16, -10 }, {  16,  14 }, {  10,  14 } },
};

static inline void fb_set_px(uint8_t fb[PS_LOGO_FB_SIZE], int x, int y, uint8_t color) {
    if (x < 0 || x >= (int)PS_LOGO_WIDTH || y < 0 || y >= (int)PS_LOGO_HEIGHT) {
        return;
    }
    uint8_t page = (uint8_t)(y >> 3);
    uint8_t bit = (uint8_t)(1u << (y & 7));
    uint16_t idx = (uint16_t)(page * PS_LOGO_WIDTH + (uint32_t)x);
    if (color) {
        fb[idx] |= bit;
    } else {
        fb[idx] &= (uint8_t)(~bit);
    }
}

/*
 * Camera transform:
 *   1. Rotate around vertical Y axis by `angle` (0..255)
 *   2. Tilt slightly downward (~24 deg pitch, sin=52/127, cos=116/127)
 *   3. Subtle perspective projection scaled to fill 72x40 cleanly
 */
static pt2_t project_pt(int32_t x, int32_t y, int32_t z, int32_t ca, int32_t sa) {
    /* Shift pivot to P's bottom-left stem corner so P stays anchored on screen */
    int32_t px = x - PIVOT_X;
    int32_t pz = z - PIVOT_Z;
    int32_t yc = y - 14;

    /* Y-axis turntable rotation */
    int32_t rx = (px * ca + pz * sa) / FP_ONE;
    int32_t rz = (-px * sa + pz * ca) / FP_ONE;

    /* Fixed camera pitch (~25 deg looking down from above-front) */
    const int32_t cp = 115;
    const int32_t sp = 54;
    int32_t ty = (yc * cp - rz * sp) / FP_ONE;
    int32_t tz = (yc * sp + rz * cp) / FP_ONE;

    /* Perspective scale: viewer at distance d = 140; full-height hero pose centered */
    int32_t denom = 140 - tz;
    if (denom < 40) {
        denom = 40;
    }
    pt2_t out;
    out.x = (int16_t)(32 + (rx * 144) / denom);
    out.y = (int16_t)(22 - (ty * 144) / denom);
    return out;
}

static int32_t edge_fn(pt2_t a, pt2_t b, int32_t px, int32_t py) {
    return (px - a.x) * (b.y - a.y) - (py - a.y) * (b.x - a.x);
}

/* Draws a filled triangle; mode: 0=black, 1=solid white, 2=50% checkerboard dither */
static void fill_tri(uint8_t fb[PS_LOGO_FB_SIZE], pt2_t v0, pt2_t v1, pt2_t v2, uint8_t mode) {
    int16_t minx = v0.x;
    if (v1.x < minx) minx = v1.x;
    if (v2.x < minx) minx = v2.x;
    int16_t maxx = v0.x;
    if (v1.x > maxx) maxx = v1.x;
    if (v2.x > maxx) maxx = v2.x;
    int16_t miny = v0.y;
    if (v1.y < miny) miny = v1.y;
    if (v2.y < miny) miny = v2.y;
    int16_t maxy = v0.y;
    if (v1.y > maxy) maxy = v1.y;
    if (v2.y > maxy) maxy = v2.y;

    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= (int16_t)PS_LOGO_WIDTH) maxx = (int16_t)(PS_LOGO_WIDTH - 1);
    if (maxy >= (int16_t)PS_LOGO_HEIGHT) maxy = (int16_t)(PS_LOGO_HEIGHT - 1);

    int32_t area = edge_fn(v0, v1, v2.x, v2.y);
    if (area == 0) {
        return;
    }

    for (int32_t y = miny; y <= maxy; y++) {
        for (int32_t x = minx; x <= maxx; x++) {
            int32_t w0 = edge_fn(v1, v2, x, y);
            int32_t w1 = edge_fn(v2, v0, x, y);
            int32_t w2 = edge_fn(v0, v1, x, y);
            bool inside = (area > 0) ? (w0 >= 0 && w1 >= 0 && w2 >= 0)
                                     : (w0 <= 0 && w1 <= 0 && w2 <= 0);
            if (!inside) {
                continue;
            }
            if (mode == 2u) {
                if (((x ^ y) & 1) == 0) {
                    fb_set_px(fb, (int)x, (int)y, 1u);
                }
            } else {
                fb_set_px(fb, (int)x, (int)y, mode);
            }
        }
    }
}

static void fill_quad(uint8_t fb[PS_LOGO_FB_SIZE], pt2_t p0, pt2_t p1, pt2_t p2, pt2_t p3, uint8_t mode) {
    fill_tri(fb, p0, p1, p2, mode);
    fill_tri(fb, p0, p2, p3, mode);
}

static void draw_p_layer(uint8_t fb[PS_LOGO_FB_SIZE],
                         int32_t z_off,
                         int32_t ca,
                         int32_t sa,
                         uint8_t mode) {
    pt2_t s0 = project_pt(P_STEM[0][0], P_STEM[0][1], z_off, ca, sa);
    pt2_t s1 = project_pt(P_STEM[1][0], P_STEM[1][1], z_off, ca, sa);
    pt2_t s2 = project_pt(P_STEM[2][0], P_STEM[2][1], z_off, ca, sa);
    pt2_t s3 = project_pt(P_STEM[3][0], P_STEM[3][1], z_off, ca, sa);
    fill_quad(fb, s0, s1, s2, s3, mode);

    const size_t n_bowl = sizeof(P_BOWL) / sizeof(P_BOWL[0]);
    for (size_t i = 0; i < n_bowl; i++) {
        pt2_t q0 = project_pt(P_BOWL[i][0][0], P_BOWL[i][0][1], z_off, ca, sa);
        pt2_t q1 = project_pt(P_BOWL[i][1][0], P_BOWL[i][1][1], z_off, ca, sa);
        pt2_t q2 = project_pt(P_BOWL[i][2][0], P_BOWL[i][2][1], z_off, ca, sa);
        pt2_t q3 = project_pt(P_BOWL[i][3][0], P_BOWL[i][3][1], z_off, ca, sa);
        fill_quad(fb, q0, q1, q2, q3, mode);
    }
}

/* Solid 3D side walls of extruded P so edge-on 90/270 deg never vanish */
static void draw_p_sides(uint8_t fb[PS_LOGO_FB_SIZE],
                         int32_t z0,
                         int32_t z1,
                         int32_t ca,
                         int32_t sa,
                         uint8_t mode) {
    /* Left vertical stem wall, inner stem wall, slanted top cap, outer bowl rim */
    static const int8_t WALLS[][2][2] = {
        { {  9,  0 }, {  9, 36 } },
        { { 17,  0 }, { 17, 32 } },
        { {  9, 36 }, { 17, 32 } },
        { { 26, 16 }, { 26, 26 } },
    };
    const size_t n = sizeof(WALLS) / sizeof(WALLS[0]);
    for (size_t i = 0; i < n; i++) {
        pt2_t a = project_pt(WALLS[i][0][0], WALLS[i][0][1], z0, ca, sa);
        pt2_t b = project_pt(WALLS[i][1][0], WALLS[i][1][1], z0, ca, sa);
        pt2_t c = project_pt(WALLS[i][1][0], WALLS[i][1][1], z1, ca, sa);
        pt2_t d = project_pt(WALLS[i][0][0], WALLS[i][0][1], z1, ca, sa);
        fill_quad(fb, a, b, c, d, mode);
    }
}

/* Clears a 1-px dark halo around P (masking out S where P stands in front of/on S) */
static void erase_p_halo(uint8_t fb[PS_LOGO_FB_SIZE], const uint8_t p_mask[PS_LOGO_FB_SIZE]) {
    for (int y = 0; y < (int)PS_LOGO_HEIGHT; y++) {
        for (int x = 0; x < (int)PS_LOGO_WIDTH; x++) {
            uint8_t page = (uint8_t)(y >> 3);
            uint8_t bit = (uint8_t)(1u << (y & 7));
            if (!(p_mask[page * PS_LOGO_WIDTH + (uint32_t)x] & bit)) {
                continue;
            }
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    fb_set_px(fb, x + dx, y + dy, 0u);
                }
            }
        }
    }
}

void ps_logo_3d_render(uint8_t angle, uint8_t fb[PS_LOGO_FB_SIZE]) {
    if (!fb) {
        return;
    }
    memset(fb, 0, PS_LOGO_FB_SIZE);

    int32_t ca = fp_cos(angle);
    int32_t sa = fp_sin(angle);

    /* 1. Draw flat 'S' lying on the ground plane (y=0) with 50% stipple dither */
    const size_t n_s = sizeof(S_QUADS) / sizeof(S_QUADS[0]);
    for (size_t i = 0; i < n_s; i++) {
        pt2_t q0 = project_pt(S_QUADS[i][0][0], S_THICK_Y, S_QUADS[i][0][1], ca, sa);
        pt2_t q1 = project_pt(S_QUADS[i][1][0], S_THICK_Y, S_QUADS[i][1][1], ca, sa);
        pt2_t q2 = project_pt(S_QUADS[i][2][0], S_THICK_Y, S_QUADS[i][2][1], ca, sa);
        pt2_t q3 = project_pt(S_QUADS[i][3][0], S_THICK_Y, S_QUADS[i][3][1], ca, sa);
        fill_quad(fb, q0, q1, q2, q3, 2u);
    }

    /* 2. Build solid extruded upright 'P' mask (front/back faces + 3D side walls) */
    uint8_t p_mask[PS_LOGO_FB_SIZE];
    memset(p_mask, 0, sizeof(p_mask));
    draw_p_layer(p_mask, P_Z_CENTER - P_THICK_HALF, ca, sa, 1u);
    draw_p_layer(p_mask, P_Z_CENTER + P_THICK_HALF, ca, sa, 1u);
    draw_p_sides(p_mask, P_Z_CENTER - P_THICK_HALF, P_Z_CENTER + P_THICK_HALF, ca, sa, 1u);

    /* 3. Carve crisp 1-px black seam between P and S, then blit solid white P on top */
    erase_p_halo(fb, p_mask);
    for (size_t i = 0; i < PS_LOGO_FB_SIZE; i++) {
        fb[i] |= p_mask[i];
    }
}
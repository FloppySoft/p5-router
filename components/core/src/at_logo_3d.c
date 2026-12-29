#include "at_logo_3d.h"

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
 * Airtrap 'AT' 3D geometry (same iconic two-tone extruded seam aesthetic):
 *   - Upright solid 'A' stands in plane z = A_Z_CENTER, rising flush from
 *     the front end of the flat 'T' stem.
 *   - Flat stippled 'T' lies on ground plane y = 0 with a broad horizontal
 *     crossbar at the back and a center stem running forward under 'A'.
 */
#define A_Z_CENTER    10
#define A_THICK_HALF   1
#define T_THICK_Y      0
#define PIVOT_X        0
#define PIVOT_Z        2

/* Upright 'A' front/back face quads in the XY plane (z = A_Z_CENTER) */
static const int8_t A_QUADS[][4][2] = {
    /* Left slanted leg (hollow triangular counter above crossbar) */
    { { -14,  0 }, {  -3, 35 }, {   1, 35 }, {  -9,  0 } },
    /* Right slanted leg */
    { {   9,  0 }, {  -1, 35 }, {   3, 35 }, {  14,  0 } },
    /* Center horizontal crossbar */
    { {  -8, 10 }, {  -6, 15 }, {   6, 15 }, {   8, 10 } },
};

/* Extruded outer & inner side walls of 'A' so edge-on angles stay solid */
static const int8_t A_WALLS[][2][2] = {
    { { -14,  0 }, {  -3, 35 } }, /* Left outer slope */
    { {  14,  0 }, {   3, 35 } }, /* Right outer slope */
    { {  -3, 35 }, {   3, 35 } }, /* Flat apex cap */
    { {  -9,  0 }, {  -4, 15 } }, /* Left inner leg */
    { {   9,  0 }, {   4, 15 } }, /* Right inner leg */
    { {  -8, 10 }, {   8, 10 } }, /* Crossbar bottom */
    { {  -6, 15 }, {   6, 15 } }, /* Crossbar top */
};

/* Flat 'T' ribbon on ground plane y = 0: broad crossbar + center stem */
static const int8_t T_QUADS[][4][2] = {
    /* Horizontal crossbar of 'T' (wide along X, rear along -Z) */
    { { -22, -20 }, {  22, -20 }, {  22, -10 }, { -22, -10 } },
    /* Vertical stem of 'T' (extends forward to meet A's base) */
    { {  -5, -10 }, {   5, -10 }, {   5,  14 }, {  -5,  14 } },
};

static inline void fb_set_px(uint8_t fb[AT_LOGO_FB_SIZE], int x, int y, uint8_t color) {
    if (x < 0 || x >= (int)AT_LOGO_WIDTH || y < 0 || y >= (int)AT_LOGO_HEIGHT) {
        return;
    }
    uint8_t page = (uint8_t)(y >> 3);
    uint8_t bit = (uint8_t)(1u << (y & 7));
    uint16_t idx = (uint16_t)(page * AT_LOGO_WIDTH + (uint32_t)x);
    if (color) {
        fb[idx] |= bit;
    } else {
        fb[idx] &= (uint8_t)(~bit);
    }
}

static pt2_t project_pt(int32_t x, int32_t y, int32_t z, int32_t ca, int32_t sa) {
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

    int32_t denom = 140 - tz;
    if (denom < 40) {
        denom = 40;
    }
    pt2_t out;
    out.x = (int16_t)(36 + (rx * 138) / denom);
    out.y = (int16_t)(22 - (ty * 138) / denom);
    return out;
}

static int32_t edge_fn(pt2_t a, pt2_t b, int32_t px, int32_t py) {
    return (px - a.x) * (b.y - a.y) - (py - a.y) * (b.x - a.x);
}

/* Draws a filled triangle; mode: 0=black, 1=solid white, 2=50% checkerboard dither */
static void fill_tri(uint8_t fb[AT_LOGO_FB_SIZE], pt2_t v0, pt2_t v1, pt2_t v2, uint8_t mode) {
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
    if (maxx >= (int16_t)AT_LOGO_WIDTH) maxx = (int16_t)(AT_LOGO_WIDTH - 1);
    if (maxy >= (int16_t)AT_LOGO_HEIGHT) maxy = (int16_t)(AT_LOGO_HEIGHT - 1);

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

static void fill_quad(uint8_t fb[AT_LOGO_FB_SIZE], pt2_t p0, pt2_t p1, pt2_t p2, pt2_t p3, uint8_t mode) {
    fill_tri(fb, p0, p1, p2, mode);
    fill_tri(fb, p0, p2, p3, mode);
}

static void draw_a_layer(uint8_t fb[AT_LOGO_FB_SIZE], int32_t z_off, int32_t ca, int32_t sa, uint8_t mode) {
    const size_t n = sizeof(A_QUADS) / sizeof(A_QUADS[0]);
    for (size_t i = 0; i < n; i++) {
        pt2_t q0 = project_pt(A_QUADS[i][0][0], A_QUADS[i][0][1], z_off, ca, sa);
        pt2_t q1 = project_pt(A_QUADS[i][1][0], A_QUADS[i][1][1], z_off, ca, sa);
        pt2_t q2 = project_pt(A_QUADS[i][2][0], A_QUADS[i][2][1], z_off, ca, sa);
        pt2_t q3 = project_pt(A_QUADS[i][3][0], A_QUADS[i][3][1], z_off, ca, sa);
        fill_quad(fb, q0, q1, q2, q3, mode);
    }
}

static void draw_a_sides(uint8_t fb[AT_LOGO_FB_SIZE], int32_t z0, int32_t z1, int32_t ca, int32_t sa, uint8_t mode) {
    const size_t n = sizeof(A_WALLS) / sizeof(A_WALLS[0]);
    for (size_t i = 0; i < n; i++) {
        pt2_t a = project_pt(A_WALLS[i][0][0], A_WALLS[i][0][1], z0, ca, sa);
        pt2_t b = project_pt(A_WALLS[i][1][0], A_WALLS[i][1][1], z0, ca, sa);
        pt2_t c = project_pt(A_WALLS[i][1][0], A_WALLS[i][1][1], z1, ca, sa);
        pt2_t d = project_pt(A_WALLS[i][0][0], A_WALLS[i][0][1], z1, ca, sa);
        fill_quad(fb, a, b, c, d, mode);
    }
}

/* Clears a 1-px dark halo around 'A' so it separates crisply from the flat 'T' */
static void erase_a_halo(uint8_t fb[AT_LOGO_FB_SIZE], const uint8_t a_mask[AT_LOGO_FB_SIZE]) {
    for (int y = 0; y < (int)AT_LOGO_HEIGHT; y++) {
        for (int x = 0; x < (int)AT_LOGO_WIDTH; x++) {
            uint8_t page = (uint8_t)(y >> 3);
            uint8_t bit = (uint8_t)(1u << (y & 7));
            if (!(a_mask[page * AT_LOGO_WIDTH + (uint32_t)x] & bit)) {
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

void at_logo_3d_render(uint8_t angle, uint8_t fb[AT_LOGO_FB_SIZE]) {
    if (!fb) {
        return;
    }
    memset(fb, 0, AT_LOGO_FB_SIZE);

    int32_t ca = fp_cos(angle);
    int32_t sa = fp_sin(angle);

    /* 1. Draw flat 'T' lying on ground plane (y=0) with 50% stipple dither */
    const size_t n_t = sizeof(T_QUADS) / sizeof(T_QUADS[0]);
    for (size_t i = 0; i < n_t; i++) {
        pt2_t q0 = project_pt(T_QUADS[i][0][0], T_THICK_Y, T_QUADS[i][0][1], ca, sa);
        pt2_t q1 = project_pt(T_QUADS[i][1][0], T_THICK_Y, T_QUADS[i][1][1], ca, sa);
        pt2_t q2 = project_pt(T_QUADS[i][2][0], T_THICK_Y, T_QUADS[i][2][1], ca, sa);
        pt2_t q3 = project_pt(T_QUADS[i][3][0], T_THICK_Y, T_QUADS[i][3][1], ca, sa);
        fill_quad(fb, q0, q1, q2, q3, 2u);
    }

    /* 2. Build solid extruded upright 'A' mask */
    uint8_t a_mask[AT_LOGO_FB_SIZE];
    memset(a_mask, 0, sizeof(a_mask));
    draw_a_layer(a_mask, A_Z_CENTER - A_THICK_HALF, ca, sa, 1u);
    draw_a_layer(a_mask, A_Z_CENTER + A_THICK_HALF, ca, sa, 1u);
    draw_a_sides(a_mask, A_Z_CENTER - A_THICK_HALF, A_Z_CENTER + A_THICK_HALF, ca, sa, 1u);

    /* 3. Carve crisp 1-px black seam between A and T, then blit solid white A */
    erase_a_halo(fb, a_mask);
    for (size_t i = 0; i < AT_LOGO_FB_SIZE; i++) {
        fb[i] |= a_mask[i];
    }
}

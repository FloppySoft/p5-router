#include "boot_splash.h"

#include <string.h>

#define SPRITE_W 40u

/* 40x40 SSD1306 page-major sprites (5 pages x 40 cols): open vs mid-speech mouth */
static const uint8_t k_ackbar_open[BOOT_SPLASH_PAGES][SPRITE_W] = {
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xE0, 0xF0, 0xF8, 0xEC, 0xFC, 0x7C, 0xFE, 0xF6, 0xFE, 0xFE, 0x7E, 0xFC, 0xDC, 0xFC, 0xF8, 0xF0, 0xE0, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
    { 0x00, 0x00, 0x00, 0xC0, 0x30, 0x98, 0x58, 0x6C, 0x6C, 0x6C, 0x5E, 0x97, 0x37, 0xCF, 0x3D, 0xFF, 0xFF, 0x3F, 0x1F, 0xFF, 0xFD, 0xFF, 0x1F, 0x3F, 0xFF, 0xFF, 0x3D, 0xCF, 0x37, 0x97, 0x5E, 0x6C, 0x6C, 0x6C, 0x58, 0x98, 0x30, 0xC0, 0x00, 0x00 },
    { 0x00, 0x00, 0x00, 0x03, 0x0C, 0x19, 0x1A, 0x36, 0x36, 0x76, 0xFE, 0xAD, 0x4E, 0x23, 0x34, 0x17, 0x10, 0x08, 0x08, 0x08, 0x0B, 0x08, 0x08, 0x08, 0x10, 0x17, 0x34, 0x23, 0x4E, 0xAD, 0xFE, 0x76, 0x36, 0x36, 0x1A, 0x19, 0x0C, 0x03, 0x00, 0x00 },
    { 0x00, 0x00, 0x80, 0xC0, 0xC0, 0xE0, 0xF0, 0xF0, 0xF8, 0x78, 0x19, 0x05, 0xE4, 0xFC, 0x3C, 0xCC, 0xFE, 0xFE, 0x0E, 0xFE, 0xFE, 0x0E, 0xFE, 0xFE, 0xFE, 0x0C, 0xFC, 0xFC, 0xC4, 0x05, 0x19, 0x78, 0xF8, 0xF0, 0xF0, 0xE0, 0xC0, 0xC0, 0x80, 0x00 },
    { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFD, 0xFB, 0xF6, 0xEC, 0xD8, 0xD1, 0xB3, 0xBC, 0xBF, 0x5F, 0x40, 0x5F, 0x5F, 0x3F, 0x5F, 0x50, 0x5F, 0x5F, 0xBF, 0xB0, 0xBF, 0xD1, 0xD8, 0xEC, 0xF6, 0xFB, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
};

static const uint8_t k_ackbar_shut[BOOT_SPLASH_PAGES][SPRITE_W] = {
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xE0, 0xF0, 0xF8, 0xEC, 0xFC, 0x7C, 0xFE, 0xF6, 0xFE, 0xFE, 0x7E, 0xFC, 0xDC, 0xFC, 0xF8, 0xF0, 0xE0, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
    { 0x00, 0x00, 0x00, 0xC0, 0x30, 0x98, 0x58, 0x6C, 0x6C, 0x6C, 0x5E, 0x97, 0x37, 0xCF, 0x3D, 0xFF, 0xFF, 0x3F, 0x1F, 0xFF, 0xFD, 0xFF, 0x1F, 0x3F, 0xFF, 0xFF, 0x3D, 0xCF, 0x37, 0x97, 0x5E, 0x6C, 0x6C, 0x6C, 0x58, 0x98, 0x30, 0xC0, 0x00, 0x00 },
    { 0x00, 0x00, 0x00, 0x03, 0x0C, 0x19, 0x1A, 0x36, 0x36, 0x76, 0xFE, 0x2D, 0x0E, 0x13, 0x4C, 0x0F, 0x08, 0x24, 0x24, 0x24, 0x27, 0x24, 0x24, 0x24, 0x08, 0x0F, 0x4C, 0x13, 0x0E, 0x2D, 0xFE, 0x76, 0x36, 0x36, 0x1A, 0x19, 0x0C, 0x03, 0x00, 0x00 },
    { 0x00, 0x00, 0x80, 0xC0, 0xC0, 0xE0, 0xF0, 0xF0, 0xF8, 0x78, 0x19, 0x05, 0xE6, 0xFF, 0x3F, 0xCF, 0xFF, 0xFF, 0x0F, 0xFF, 0xFF, 0x0F, 0xFF, 0xFF, 0xFF, 0x0F, 0xFF, 0xFF, 0xC6, 0x05, 0x19, 0x78, 0xF8, 0xF0, 0xF0, 0xE0, 0xC0, 0xC0, 0x80, 0x00 },
    { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFD, 0xFB, 0xF6, 0xEC, 0xD8, 0xD1, 0xB3, 0xBC, 0xBF, 0x5F, 0x40, 0x5F, 0x5F, 0x3F, 0x5F, 0x50, 0x5F, 0x5F, 0xBF, 0xB0, 0xBF, 0xD1, 0xD8, 0xEC, 0xF6, 0xFB, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },
};

typedef struct {
    char ch;
    uint8_t width;
    uint8_t cols[5];
} splash_glyph_t;

static const splash_glyph_t k_glyphs[] = {
    { 'I',  3, { 0x41, 0x7F, 0x41, 0x00, 0x00 } },
    { 'T',  5, { 0x01, 0x01, 0x7F, 0x01, 0x01 } },
    { '\'', 2, { 0x03, 0x07, 0x00, 0x00, 0x00 } },
    { 'S',  5, { 0x46, 0x49, 0x49, 0x49, 0x31 } },
    { 'A',  5, { 0x7E, 0x11, 0x11, 0x11, 0x7E } },
    { 'R',  5, { 0x7F, 0x09, 0x19, 0x29, 0x46 } },
    { 'P',  5, { 0x7F, 0x09, 0x09, 0x09, 0x06 } },
};

#if BOOT_SPLASH_HAS_REVEAL
/*
 * Compact bold lowercase glyphs for the Phase 2 "airtrap" reveal (row-major, 8 rows).
 * Total .rodata for the procedural reveal: 35 B glyphs + 16 B Bayer matrix = 51 B!
 */
typedef struct {
    char ch;
    uint8_t width;
    uint8_t rows[8]; /* LSB = leftmost column, bit 0..width-1 */
} reveal_glyph_t;

static const reveal_glyph_t k_reveal_glyphs[] = {
    { 'a', 4, { 0x00, 0x00, 0x07, 0x08, 0x0F, 0x09, 0x0F, 0x00 } },
    { 'i', 2, { 0x01, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00 } },
    { 'r', 4, { 0x00, 0x00, 0x0D, 0x03, 0x01, 0x01, 0x01, 0x00 } },
    { 't', 3, { 0x02, 0x02, 0x07, 0x02, 0x02, 0x02, 0x04, 0x00 } },
    { 'p', 4, { 0x00, 0x00, 0x07, 0x09, 0x09, 0x07, 0x01, 0x01 } },
};

/* Standard 4x4 Bayer ordered-dither threshold matrix (0..15), 16 bytes in .rodata */
static const uint8_t k_bayer4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 },
};
#endif /* BOOT_SPLASH_HAS_REVEAL */

static const splash_glyph_t *find_glyph(char c) {
    for (uint32_t i = 0; i < (uint32_t)(sizeof(k_glyphs) / sizeof(k_glyphs[0])); i++) {
        if (k_glyphs[i].ch == c) {
            return &k_glyphs[i];
        }
    }
    return NULL;
}

#if BOOT_SPLASH_HAS_REVEAL
static const reveal_glyph_t *find_reveal_glyph(char c) {
    for (uint32_t i = 0; i < (uint32_t)(sizeof(k_reveal_glyphs) / sizeof(k_reveal_glyphs[0])); i++) {
        if (k_reveal_glyphs[i].ch == c) {
            return &k_reveal_glyphs[i];
        }
    }
    return NULL;
}
#endif

static uint32_t measure_word(const char *word) {
    uint32_t width = 0;
    for (const char *p = word; *p != '\0'; p++) {
        const splash_glyph_t *g = find_glyph(*p);
        if (!g) {
            continue;
        }
        if (width > 0u) {
            width += 1u;
        }
        width += g->width;
    }
    return width;
}

static void draw_pixel(uint8_t fb[BOOT_SPLASH_FB_SIZE], uint32_t x, uint32_t y) {
    if (x >= BOOT_SPLASH_WIDTH || y >= BOOT_SPLASH_HEIGHT) {
        return;
    }
    fb[(y / 8u) * BOOT_SPLASH_WIDTH + x] |= (uint8_t)(1u << (y % 8u));
}

static void draw_word_right(uint8_t fb[BOOT_SPLASH_FB_SIZE], const char *word, uint32_t y0) {
    uint32_t ww = measure_word(word);
    uint32_t x = (ww <= BOOT_SPLASH_WIDTH) ? (BOOT_SPLASH_WIDTH - ww) : 0u;
    for (const char *p = word; *p != '\0'; p++) {
        const splash_glyph_t *g = find_glyph(*p);
        if (!g) {
            continue;
        }
        for (uint32_t gx = 0; gx < g->width; gx++) {
            uint8_t col = g->cols[gx];
            for (uint32_t gy = 0; gy < 7u; gy++) {
                if ((col >> gy) & 0x01u) {
                    draw_pixel(fb, x + gx, y0 + gy);
                }
            }
        }
        x += g->width + 1u;
    }
}

#if BOOT_SPLASH_HAS_REVEAL
/*
 * Tests whether (x, y) lies inside the scaled single-line "airtrap" cutout.
 * Scale: 2x horizontal, 3x vertical -> 62x24 px centered on 72x40 OLED (x0=5, y0=8).
 */
static bool airtrap_letter_at(uint32_t x, uint32_t y) {
    static const char k_word[] = "airtrap";
    const uint32_t scale_x = 2u;
    const uint32_t scale_y = 3u;
    const uint32_t gap = 2u;
    const uint32_t x0 = 5u;
    const uint32_t y0 = 8u;

    if (y < y0 || y >= y0 + (8u * scale_y) || x < x0) {
        return false;
    }
    uint32_t gy = (y - y0) / scale_y;
    uint32_t cx = x0;
    for (const char *p = k_word; *p != '\0'; p++) {
        const reveal_glyph_t *g = find_reveal_glyph(*p);
        if (!g) {
            continue;
        }
        uint32_t gw = g->width * scale_x;
        if (x >= cx && x < cx + gw) {
            uint32_t gx = (x - cx) / scale_x;
            return ((g->rows[gy] >> gx) & 0x01u) != 0u;
        }
        cx += gw + gap;
    }
    return false;
}

static void render_reveal_frame(uint32_t reveal_ms, uint8_t fb[BOOT_SPLASH_FB_SIZE]) {
    memset(fb, 0, BOOT_SPLASH_FB_SIZE);

    /* Radial diffuse spotlight sweeps left-to-right behind unlit black "airtrap" letters */
    const int32_t radius = 26;
    const int32_t r2 = radius * radius; /* 676 */
    const int32_t start_x = -radius;
    const int32_t span_x = (int32_t)BOOT_SPLASH_WIDTH + (2 * radius); /* 124 */
    int32_t lx = start_x + (int32_t)((reveal_ms * (uint32_t)span_x) / BOOT_SPLASH_REVEAL_MS);
    const int32_t ly = (int32_t)(BOOT_SPLASH_HEIGHT / 2u); /* 20 */

    for (uint32_t y = 0; y < BOOT_SPLASH_HEIGHT; y++) {
        int32_t dy = (int32_t)y - ly;
        int32_t dy2 = (dy * dy * 3) / 4; /* Slightly soft vertical diffusion */
        for (uint32_t x = 0; x < BOOT_SPLASH_WIDTH; x++) {
            int32_t dx = (int32_t)x - lx;
            int32_t d2 = (dx * dx) + dy2;
            if (d2 >= r2) {
                continue;
            }
            /* Keep "airtrap" letters strictly unlit (black) */
            if (airtrap_letter_at(x, y)) {
                continue;
            }
            /* Smooth ordered-dither intensity 0..16 (brightest center core, soft falloff) */
            uint32_t level = ((uint32_t)(r2 - d2) * 20u) / (uint32_t)r2;
            if (level > k_bayer4[y & 3u][x & 3u]) {
                draw_pixel(fb, x, y);
            }
        }
    }
}
#endif /* BOOT_SPLASH_HAS_REVEAL */

bool boot_splash_active(uint32_t elapsed_ms) {
    return elapsed_ms < BOOT_SPLASH_TOTAL_MS;
}

bool boot_splash_in_reveal(uint32_t elapsed_ms) {
#if BOOT_SPLASH_HAS_REVEAL
    return elapsed_ms >= BOOT_SPLASH_PHASE1_MS && elapsed_ms < BOOT_SPLASH_TOTAL_MS;
#else
    (void)elapsed_ms;
    return false;
#endif
}

uint8_t boot_splash_visible_cols(uint32_t elapsed_ms) {
    if (elapsed_ms >= BOOT_SPLASH_SLIDE_MS) {
        return BOOT_SPLASH_SPRITE_W;
    }
    return (uint8_t)((elapsed_ms * BOOT_SPLASH_SPRITE_W) / BOOT_SPLASH_SLIDE_MS);
}

uint8_t boot_splash_word_count(uint32_t elapsed_ms) {
    if (elapsed_ms < BOOT_SPLASH_FIRST_WORD_MS) {
        return 0u;
    }
    uint32_t after_first = elapsed_ms - BOOT_SPLASH_FIRST_WORD_MS;
    uint32_t count = 1u + (after_first / BOOT_SPLASH_WORD_STEP_MS);
    return (count > BOOT_SPLASH_WORD_COUNT) ? BOOT_SPLASH_WORD_COUNT : (uint8_t)count;
}

bool boot_splash_render(uint32_t elapsed_ms, uint8_t fb[BOOT_SPLASH_FB_SIZE]) {
    if (!fb || !boot_splash_active(elapsed_ms)) {
        return false;
    }

#if BOOT_SPLASH_HAS_REVEAL
    if (elapsed_ms >= BOOT_SPLASH_PHASE1_MS) {
        render_reveal_frame(elapsed_ms - BOOT_SPLASH_PHASE1_MS, fb);
        return true;
    }
#endif

    static const char *const k_words[BOOT_SPLASH_WORD_COUNT] = { "IT'S", "A", "TRAP" };
    static const uint32_t k_line_ys[BOOT_SPLASH_WORD_COUNT] = { 4u, 16u, 28u };

    uint8_t cols = boot_splash_visible_cols(elapsed_ms);
    uint8_t words = boot_splash_word_count(elapsed_ms);
    /* Initial (0 words) closed -> 1 ("IT'S") open -> 2 ("A") closed -> 3 ("TRAP") open */
    bool mouth_open = (words == 1u || words == 3u);
    const uint8_t (*sprite)[SPRITE_W] = mouth_open ? k_ackbar_open : k_ackbar_shut;

    memset(fb, 0, BOOT_SPLASH_FB_SIZE);
    if (cols > 0u) {
        uint32_t src_x = BOOT_SPLASH_SPRITE_W - cols;
        for (uint32_t p = 0; p < BOOT_SPLASH_PAGES; p++) {
            memcpy(&fb[p * BOOT_SPLASH_WIDTH], &sprite[p][src_x], cols);
        }
    }
    for (uint8_t i = 0; i < words; i++) {
        draw_word_right(fb, k_words[i], k_line_ys[i]);
    }
    return true;
}

#ifndef CORE_BOOT_SPLASH_H
#define CORE_BOOT_SPLASH_H

#include <stdbool.h>
#include <stdint.h>

#include "airtrap_profile.h"

#define BOOT_SPLASH_WIDTH          72u
#define BOOT_SPLASH_HEIGHT         40u
#define BOOT_SPLASH_PAGES          (BOOT_SPLASH_HEIGHT / 8u)
#define BOOT_SPLASH_FB_SIZE        (BOOT_SPLASH_WIDTH * BOOT_SPLASH_PAGES)

#define BOOT_SPLASH_SPRITE_W       40u
#define BOOT_SPLASH_SLIDE_MS       500u
#define BOOT_SPLASH_PRE_WORD_MS    500u
#define BOOT_SPLASH_FIRST_WORD_MS  (BOOT_SPLASH_SLIDE_MS + BOOT_SPLASH_PRE_WORD_MS)
#define BOOT_SPLASH_WORD_STEP_MS   250u
#define BOOT_SPLASH_HOLD_MS        500u
#define BOOT_SPLASH_WORD_COUNT     3u
#define BOOT_SPLASH_PHASE1_MS      (BOOT_SPLASH_FIRST_WORD_MS + ((BOOT_SPLASH_WORD_COUNT - 1u) * BOOT_SPLASH_WORD_STEP_MS) + BOOT_SPLASH_HOLD_MS)

/* Phase 2: 1000 ms diffuse white light reveal behind black "airtrap" letters */
#define BOOT_SPLASH_HAS_REVEAL     (PROFILE_BOOT_SPLASH_REVEAL ? 1u : 0u)
#if BOOT_SPLASH_HAS_REVEAL
#define BOOT_SPLASH_REVEAL_MS      1000u
#else
#define BOOT_SPLASH_REVEAL_MS      0u
#endif
#define BOOT_SPLASH_TOTAL_MS       (BOOT_SPLASH_PHASE1_MS + BOOT_SPLASH_REVEAL_MS)

/* Returns true while the non-blocking boot splash should still be shown. */
bool boot_splash_active(uint32_t elapsed_ms);

/* Returns true during Phase 2 ("airtrap" diffuse-light reveal). */
bool boot_splash_in_reveal(uint32_t elapsed_ms);

/* Returns how many rightmost columns of the 40 px portrait are visible (0..40). */
uint8_t boot_splash_visible_cols(uint32_t elapsed_ms);

/* Returns number of right-bound words visible at elapsed_ms (0..3). */
uint8_t boot_splash_word_count(uint32_t elapsed_ms);

/*
 * Renders the boot splash frame into a 72x40 SSD1306 page-major framebuffer:
 *   - Phase 1 (0..2000ms): Ackbar slides in from left and says "IT'S" "A" "TRAP"
 *   - Phase 2 (2000..3000ms): Single large line "airtrap" in unlit black pixels
 *     on a black background, revealed left-to-right by a procedural 4x4 Bayer
 *     ordered-dither diffuse white spotlight moving behind the letters.
 *
 * Returns true if active and fb was populated, false once finished or fb == NULL.
 */
bool boot_splash_render(uint32_t elapsed_ms, uint8_t fb[BOOT_SPLASH_FB_SIZE]);

#endif /* CORE_BOOT_SPLASH_H */

#ifndef CORE_AT_LOGO_3D_H
#define CORE_AT_LOGO_3D_H

#include <stdint.h>

#define AT_LOGO_WIDTH    72u
#define AT_LOGO_HEIGHT   40u
#define AT_LOGO_PAGES    (AT_LOGO_HEIGHT / 8u)
#define AT_LOGO_FB_SIZE  (AT_LOGO_WIDTH * AT_LOGO_PAGES)

/*
 * Renders a 3D rotating Airtrap ('AT') logo (solid extruded upright 'A'
 * standing on a stippled flat 'T' with a 1 px dark separation seam) into a
 * 72x40 SSD1306 page-major monochrome framebuffer (360 bytes).
 *
 * angle: 0..255 maps to 0..360 degrees around the vertical Y axis.
 * Zero heap allocation, zero libm/float dependency.
 */
void at_logo_3d_render(uint8_t angle, uint8_t fb[AT_LOGO_FB_SIZE]);

#endif /* CORE_AT_LOGO_3D_H */

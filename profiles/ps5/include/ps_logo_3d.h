#ifndef CORE_PS_LOGO_3D_H
#define CORE_PS_LOGO_3D_H

#include <stdint.h>

#define PS_LOGO_WIDTH    72u
#define PS_LOGO_HEIGHT   40u
#define PS_LOGO_PAGES    (PS_LOGO_HEIGHT / 8u)
#define PS_LOGO_FB_SIZE  (PS_LOGO_WIDTH * PS_LOGO_PAGES)

/*
 * Renders a 3D rotating PlayStation-style logo (solid upright 'P' standing on a
 * stippled flat 'S' with a 1 px dark separation seam) into a 72x40 SSD1306
 * page-major monochrome framebuffer (360 bytes).
 *
 * angle: 0..255 maps to 0..360 degrees around the vertical Y axis.
 * Zero heap allocation, zero libm/float dependency.
 */
void ps_logo_3d_render(uint8_t angle, uint8_t fb[PS_LOGO_FB_SIZE]);

#endif /* CORE_PS_LOGO_3D_H */
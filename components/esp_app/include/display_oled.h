#ifndef ESP_APP_DISPLAY_OLED_H
#define ESP_APP_DISPLAY_OLED_H

#include <stdbool.h>
#include "oled_viewmodel.h"

bool display_oled_init(void);
bool display_oled_is_present(void);
void display_oled_render(const oled_viewmodel_t *vm);
void display_oled_render_raw(const uint8_t fb[360]);
void display_oled_set_offsets(uint8_t col_offset, uint8_t row_offset);

#endif /* ESP_APP_DISPLAY_OLED_H */

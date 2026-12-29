#include "display_oled.h"
#include "board_config.h"

#if BOARD_OLED_ENABLED
#include <stdio.h>
#include <string.h>
#include "driver/i2c_master.h"
#include "esp_log.h"

static const char *TAG = "oled";
static i2c_master_bus_handle_t s_bus = NULL;
static i2c_master_dev_handle_t s_dev = NULL;
static bool s_ready = false;
static uint8_t s_flush_fails = 0u;
#define OLED_MAX_CONSECUTIVE_FAILS 5u

/* 72x40 monochrome framebuffer = 5 pages x 72 cols = 360 bytes */
#define OLED_PAGES (BOARD_OLED_HEIGHT / 8)
static uint8_t s_fb[OLED_PAGES * BOARD_OLED_WIDTH];
static uint8_t s_col_offset = BOARD_OLED_COL_OFFSET;
static uint8_t s_row_offset = BOARD_OLED_ROW_OFFSET;
static oled_viewmodel_t s_last_vm;
static bool s_has_last_vm = false;

/* Minimal 5x7 font subset for uppercase, digits, and punctuation used in viewmodel */
static const uint8_t *glyph_5x7(char c) {
    static const uint8_t g_space[5] = { 0x00, 0x00, 0x00, 0x00, 0x00 };
    static const uint8_t g_colon[5] = { 0x00, 0x36, 0x36, 0x00, 0x00 };
    static const uint8_t g_dash[5]  = { 0x08, 0x08, 0x08, 0x08, 0x08 };
    static const uint8_t g_dot[5]   = { 0x00, 0x60, 0x60, 0x00, 0x00 };
    static const uint8_t g_slash[5] = { 0x20, 0x10, 0x08, 0x04, 0x02 };
    static const uint8_t g_digits[10][5] = {
        { 0x3E, 0x51, 0x49, 0x45, 0x3E }, /* 0 */
        { 0x00, 0x42, 0x7F, 0x40, 0x00 }, /* 1 */
        { 0x42, 0x61, 0x51, 0x49, 0x46 }, /* 2 */
        { 0x21, 0x41, 0x45, 0x4B, 0x31 }, /* 3 */
        { 0x18, 0x14, 0x12, 0x7F, 0x10 }, /* 4 */
        { 0x27, 0x45, 0x45, 0x45, 0x39 }, /* 5 */
        { 0x3C, 0x4A, 0x49, 0x49, 0x30 }, /* 6 */
        { 0x01, 0x71, 0x09, 0x05, 0x03 }, /* 7 */
        { 0x36, 0x49, 0x49, 0x49, 0x36 }, /* 8 */
        { 0x06, 0x49, 0x49, 0x29, 0x1E }, /* 9 */
    };
    static const uint8_t g_upper[26][5] = {
        { 0x7E, 0x11, 0x11, 0x11, 0x7E }, /* A */
        { 0x7F, 0x49, 0x49, 0x49, 0x36 }, /* B */
        { 0x3E, 0x41, 0x41, 0x41, 0x22 }, /* C */
        { 0x7F, 0x41, 0x41, 0x22, 0x1C }, /* D */
        { 0x7F, 0x49, 0x49, 0x49, 0x41 }, /* E */
        { 0x7F, 0x09, 0x09, 0x09, 0x01 }, /* F */
        { 0x3E, 0x41, 0x49, 0x49, 0x7A }, /* G */
        { 0x7F, 0x08, 0x08, 0x08, 0x7F }, /* H */
        { 0x00, 0x41, 0x7F, 0x41, 0x00 }, /* I */
        { 0x20, 0x40, 0x41, 0x3F, 0x01 }, /* J */
        { 0x7F, 0x08, 0x14, 0x22, 0x41 }, /* K */
        { 0x7F, 0x40, 0x40, 0x40, 0x40 }, /* L */
        { 0x7F, 0x02, 0x0C, 0x02, 0x7F }, /* M */
        { 0x7F, 0x04, 0x08, 0x10, 0x7F }, /* N */
        { 0x3E, 0x41, 0x41, 0x41, 0x3E }, /* O */
        { 0x7F, 0x09, 0x09, 0x09, 0x06 }, /* P */
        { 0x3E, 0x41, 0x51, 0x21, 0x5E }, /* Q */
        { 0x7F, 0x09, 0x19, 0x29, 0x46 }, /* R */
        { 0x46, 0x49, 0x49, 0x49, 0x31 }, /* S */
        { 0x01, 0x01, 0x7F, 0x01, 0x01 }, /* T */
        { 0x3F, 0x40, 0x40, 0x40, 0x3F }, /* U */
        { 0x1F, 0x20, 0x40, 0x20, 0x1F }, /* V */
        { 0x3F, 0x40, 0x38, 0x40, 0x3F }, /* W */
        { 0x63, 0x14, 0x08, 0x14, 0x63 }, /* X */
        { 0x07, 0x08, 0x70, 0x08, 0x07 }, /* Y */
        { 0x61, 0x51, 0x49, 0x45, 0x43 }, /* Z */
    };
    if (c >= '0' && c <= '9') return g_digits[c - '0'];
    if (c >= 'A' && c <= 'Z') return g_upper[c - 'A'];
    if (c >= 'a' && c <= 'z') return g_upper[c - 'a'];
    if (c == ':') return g_colon;
    if (c == '-') return g_dash;
    if (c == '.') return g_dot;
    if (c == '/') return g_slash;
    return g_space;
}

static esp_err_t oled_cmd(const uint8_t *cmds, size_t len) {
    if (!s_dev) return ESP_ERR_INVALID_STATE;
    uint8_t buf[32];
    if (len + 1 > sizeof(buf)) return ESP_ERR_INVALID_SIZE;
    buf[0] = 0x00; /* Co=0, D/C#=0 (command) */
    memcpy(buf + 1, cmds, len);
    return i2c_master_transmit(s_dev, buf, len + 1, 50);
}

static bool oled_flush(void) {
    if (!s_ready) {
        return false;
    }
    bool ok = true;
    for (uint8_t page = 0; page < OLED_PAGES; page++) {
        uint8_t col = s_col_offset;
        uint8_t set_addr[3] = {
            (uint8_t)(0xB0u + page),
            (uint8_t)(col & 0x0Fu),
            (uint8_t)(0x10u | ((col >> 4) & 0x0Fu)),
        };
        if (oled_cmd(set_addr, sizeof(set_addr)) != ESP_OK) {
            ok = false;
        }
        uint8_t row[1 + BOARD_OLED_WIDTH];
        row[0] = 0x40; /* Data */
        memcpy(row + 1, s_fb + (page * BOARD_OLED_WIDTH), BOARD_OLED_WIDTH);
        if (i2c_master_transmit(s_dev, row, sizeof(row), 50) != ESP_OK) {
            ok = false;
        }
    }
    if (!ok) {
        s_flush_fails++;
        if (s_flush_fails >= OLED_MAX_CONSECUTIVE_FAILS) {
            ESP_LOGW(TAG, "OLED disconnected after %u failed flushes — switching to headless",
                     (unsigned)s_flush_fails);
            s_ready = false;
        } else {
            ESP_LOGW(TAG, "OLED I2C flush error (%u/%u)",
                     (unsigned)s_flush_fails, (unsigned)OLED_MAX_CONSECUTIVE_FAILS);
        }
    } else {
        s_flush_fails = 0u;
    }
    return ok;
}

bool display_oled_is_present(void) {
    return s_ready;
}

bool display_oled_init(void) {
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = BOARD_OLED_I2C_PORT,
        .sda_io_num = BOARD_OLED_SDA_GPIO,
        .scl_io_num = BOARD_OLED_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    if (i2c_new_master_bus(&bus_cfg, &s_bus) != ESP_OK) {
        ESP_LOGW(TAG, "I2C bus init failed — running headless");
        s_bus = NULL;
        return false;
    }

    if (i2c_master_probe(s_bus, BOARD_OLED_I2C_ADDR, 25) != ESP_OK) {
        ESP_LOGI(TAG, "No OLED detected at 0x%02X (SDA=%d, SCL=%d) — running headless",
                 BOARD_OLED_I2C_ADDR, BOARD_OLED_SDA_GPIO, BOARD_OLED_SCL_GPIO);
        i2c_del_master_bus(s_bus);
        s_bus = NULL;
        return false;
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = BOARD_OLED_I2C_ADDR,
        .scl_speed_hz = BOARD_OLED_I2C_FREQ_HZ,
    };
    if (i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev) != ESP_OK) {
        ESP_LOGW(TAG, "OLED device add failed — running headless");
        i2c_del_master_bus(s_bus);
        s_bus = NULL;
        s_dev = NULL;
        return false;
    }

    static const uint8_t init_seq[] = {
        0xAE,       /* Display OFF */
        0xD5, 0x80, /* Clock divide */
        0xA8, 0x27, /* MUX ratio 40 (0x27 = 39) */
        0xD3, (uint8_t)(BOARD_OLED_ROW_OFFSET & 0x3Fu), /* Pixel-exact vertical display offset */
        0xAD, 0x30, /* Internal IREF (per U8g2 u8x8_d_ssd1306_72x40) */
        0x40,       /* Start line 0 */
        0x8D, 0x14, /* Charge pump ON */
        0x20, 0x02, /* Page addressing mode */
        0xA1,       /* Segment remap */
        0xC8,       /* COM scan dec */
        0xDA, 0x12, /* COM pins */
        0x81, 0xCF, /* Contrast */
        0xD9, 0xF1, /* Pre-charge */
        0xDB, 0x40, /* VCOMH */
        0xA4,       /* Resume RAM */
        0xA6,       /* Normal display */
        0xAF,       /* Display ON */
    };
    if (oled_cmd(init_seq, sizeof(init_seq)) != ESP_OK) {
        ESP_LOGW(TAG, "OLED init command failed at 0x%02X (SDA=%d, SCL=%d) — running headless",
                 BOARD_OLED_I2C_ADDR, BOARD_OLED_SDA_GPIO, BOARD_OLED_SCL_GPIO);
        i2c_master_bus_rm_device(s_dev);
        i2c_del_master_bus(s_bus);
        s_dev = NULL;
        s_bus = NULL;
        return false;
    }

    s_ready = true;
    s_flush_fails = 0u;
    memset(s_fb, 0, sizeof(s_fb));
    oled_flush();
    ESP_LOGI(TAG, "OLED initialized at 0x%02X (%dx%d) col=%u row=%u",
             BOARD_OLED_I2C_ADDR, BOARD_OLED_WIDTH, BOARD_OLED_HEIGHT,
             (unsigned)s_col_offset, (unsigned)s_row_offset);
    return true;
}

void display_oled_set_offsets(uint8_t col_offset, uint8_t row_offset) {
    s_col_offset = col_offset;
    s_row_offset = (uint8_t)(row_offset & 0x3Fu);
    if (!s_ready) {
        return;
    }
    uint8_t cmds[2] = { 0xD3, s_row_offset };
    oled_cmd(cmds, sizeof(cmds));
    s_has_last_vm = false;
    oled_flush();
}

void display_oled_render(const oled_viewmodel_t *vm) {
    if (!s_ready || !vm) {
        return;
    }
    if (s_has_last_vm && memcmp(&s_last_vm, vm, sizeof(*vm)) == 0) {
        return;
    }
    memset(s_fb, 0, sizeof(s_fb));
    for (int line = 0; line < OLED_LINE_COUNT && line < OLED_PAGES; line++) {
        for (int col_ch = 0; col_ch < OLED_LINE_MAX_CHARS; col_ch++) {
            char c = vm->lines[line][col_ch];
            if (c == '\0') {
                break;
            }
            const uint8_t *g = glyph_5x7(c);
            int x = col_ch * 6;
            if (x + 5 >= BOARD_OLED_WIDTH) {
                break;
            }
            memcpy(&s_fb[line * BOARD_OLED_WIDTH + x], g, 5);
        }
        if ((vm->invert_mask & (uint8_t)(1u << line)) != 0u) {
            uint8_t *row_ptr = &s_fb[line * BOARD_OLED_WIDTH];
            for (int x = 0; x < BOARD_OLED_WIDTH; x++) {
                row_ptr[x] ^= 0xFFu;
            }
        }
    }
    if (oled_flush()) {
        s_last_vm = *vm;
        s_has_last_vm = true;
    }
}

void display_oled_render_raw(const uint8_t fb[360]) {
    if (!s_ready || !fb) {
        return;
    }
    memcpy(s_fb, fb, sizeof(s_fb));
    s_has_last_vm = false; /* Force telemetry redraw when returning to text mode */
    oled_flush();
}
#else /* !BOARD_OLED_ENABLED */
bool display_oled_init(void) { return false; }
bool display_oled_is_present(void) { return false; }
void display_oled_set_offsets(uint8_t col_offset, uint8_t row_offset) {
    (void)col_offset;
    (void)row_offset;
}
void display_oled_render(const oled_viewmodel_t *vm) { (void)vm; }
void display_oled_render_raw(const uint8_t fb[360]) { (void)fb; }
#endif /* BOARD_OLED_ENABLED */

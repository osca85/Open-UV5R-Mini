/\*
 \* ============================================================================
 \*  File      : nalin_fw_all_in_one_1_0_27_2.c
 \*  Project   : Open-UV5R-Mini Complete Embedded Custom Firmware (All-in-One)
 \*  Developer : nalin.k
 \*  Version   : 1.0.27.2(thai)
 \*  Build     : 1.0.27.2-n.k
 \*  Hardware  : Baofeng UV-5R Mini (HW V0.04 / V0.05 | BK4819 | 128x128 RGB565)
 \* ============================================================================
 \*/

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#ifdef \_\_cplusplus
extern "C" {
#endif

/\* ==========================================================================
 \* PART 1: FIRMWARE METADATA & HARDWARE CONSTANTS
 \* ========================================================================== \*/
#define FW_MODEL_NAME   "UV-5R MINI"
#define FW_HW_VER       "V0.04 / V0.05"
#define FW_RF_LCD_SPEC  "BK4819 128x128"
#define FW_DEV_NAME     "nalin.k"
#define FW_VERSION_STR  "1.0.27.2(thai)"
#define FW_BUILD_STR    "1.0.27.2-n.k"

#define SCREEN_W        128
#define SCREEN_H        128
  /\* ==========================================================================
 \* PART 8: SYSTEM ENTRY POINTS, PERIODIC LOOP & CONFLICT-FREE KEYPAD EVENTS
 \* ========================================================================== \*/
void nalin_ui_render(void) {
    const ui_palette_t \*pal = &PALETTES[g_ui.theme];
    vfo_state_t \*cur = &g_ui.vfo[g_ui.active_vfo];

    if (g_ui.screen == SCREEN_SYSINFO) {
        draw_sysinfo_screen(pal);
    } else if (g_ui.screen == SCREEN_RADAR) {
        draw_radar_screen(pal);
    } else if (cur->band == BAND_CW) {
        draw_cw_screen(pal);
    } else {
        draw_main_screen(pal);
    }
}

void nalin_ui_periodic_task(void) {
    g_ui.rssi_dbm = hal_get_rssi_dbm();

    int s_lvl = (g_ui.rssi_dbm + 125) / 8;
    if (s_lvl < 0) s_lvl = 0;
    if (s_lvl > 10) s_lvl = 10;
    g_ui.s_meter_level = (uint8_t)s_lvl;

    memmove(&g_ui.wave_buf[0], &g_ui.wave_buf[1], sizeof(g_ui.wave_buf) - 1);
    uint8_t amp = hal_get_audio_amplitude();
    int8_t sample = (int8_t)((amp % 18) - 9);
    g_ui.wave_buf[55] = g_ui.is_rx ? sample : 0;

    if (g_ui.screen == SCREEN_RADAR) {
        g_ui.radar_angle_deg = (g_ui.radar_angle_deg + 12) % 360;
        if (g_ui.rssi_dbm > g_ui.radar_peak_dbm) {
            g_ui.radar_peak_dbm = g_ui.rssi_dbm;
            g_ui.radar_peak_deg = g_ui.radar_angle_deg;
        }
        nalin_ui_render();
    } else if (g_ui.vfo[g_ui.active_vfo].band == BAND_CW) {
        if (!g_ui.is_tx) {
            cw_signal_edge(hal_is_squelch_open(), false);
        }
        cw_tick_update(g_ui.is_tx);
        nalin_ui_render();
    } else {
        nalin_ui_render();
    }
}

#define KEY_AB_SHORT      0x01
#define KEY_VM_SHORT      0x02
#define KEY_MENU_HOLD_5S  0x03
#define KEY_8_HOLD_1_2S   0x04
#define KEY_EXIT_SHORT    0x05
#define KEY_STAR_SHORT    0x06
#define KEY_CW_KEY_DOWN   0x10
#define KEY_CW_KEY_UP     0x11

void nalin_ui_on_boot(bool key_8_pressed) {
    g_ui.screen = key_8_pressed ? SCREEN_SYSINFO : SCREEN_MAIN;
    bk4819_set_frequency(g_ui.vfo[g_ui.active_vfo].freq_hz);
    nalin_ui_render();
}

void nalin_ui_handle_key(uint8_t key_event) {
    vfo_state_t \*cur = &g_ui.vfo[g_ui.active_vfo];

    if (cur->band == BAND_CW && g_ui.screen == SCREEN_MAIN) {
        if (key_event == KEY_CW_KEY_DOWN) {
            cw_signal_edge(true, true);
            nalin_ui_render();
            return;
        }
        if (key_event == KEY_CW_KEY_UP) {
            cw_signal_edge(false, true);
            nalin_ui_render();
            return;
        }
        if (key_event == KEY_STAR_SHORT) {
            g_ui.cw_rx_text[0] = '\\0';
            g_ui.cw_tx_text[0] = '\\0';
            nalin_ui_render();
            return;
        }
    }

    switch (key_event) {
        case KEY_AB_SHORT:
            g_ui.active_vfo ^= 1;
            bk4819_set_frequency(g_ui.vfo[g_ui.active_vfo].freq_hz);
            break;

        case KEY_VM_SHORT:
            cur->band = (radio_band_t)((cur->band + 1) % BAND_COUNT);
            if      (cur->band == BAND_VHF) cur->freq_hz = 162300000UL;
            else if (cur->band == BAND_HAM) cur->freq_hz = 145000000UL;
            else if (cur->band == BAND_AIR) cur->freq_hz = 124500000UL;
            else if (cur->band == BAND_MAR) cur->freq_hz = 156800000UL;
            else if (cur->band == BAND_PRC) cur->freq_hz = 51500000UL;
            else if (cur->band == BAND_UHF) cur->freq_hz = 416975000UL;
            else if (cur->band == BAND_CW)  cur->freq_hz = 144050000UL;
            bk4819_set_frequency(cur->freq_hz);
            break;

        case KEY_MENU_HOLD_5S:
            g_ui.theme = (nv_theme_t)((g_ui.theme + 1) % THEME_COUNT);
            break;

        case KEY_8_HOLD_1_2S:
            g_ui.radar_peak_dbm = -120;
            g_ui.screen = (g_ui.screen == SCREEN_RADAR) ? SCREEN_MAIN : SCREEN_RADAR;
            break;

        case KEY_EXIT_SHORT:
            g_ui.screen = SCREEN_MAIN;
            break;

        default:
            break;
    }

    nalin_ui_render();
}

#ifdef \_\_cplusplus
}
#endif

/\* ============================================================================
 \*  END OF FILE (EOF) - nalin_fw_all_in_one_1_0_27_2.c
 \* ============================================================================ \*/
/\* ==========================================================================
 \* PART 2: INTEGRATED HAL & DRIVER BRIDGE (เชื่อมต่อฮาร์ดแวร์ในตัวไฟล์)
 \* ========================================================================== \*/
\_\_attribute\_\_((weak)) void     st7735s_fill_rect(int x, int y, int w, int h, uint16_t color) { (void)x;(void)y;(void)w;(void)h;(void)color; }
\_\_attribute\_\_((weak)) void     st7735s_draw_pixel(int x, int y, uint16_t color) { (void)x;(void)y;(void)color; }
\_\_attribute\_\_((weak)) void     st7735s_draw_string(int x, int y, const char \*s, uint16_t fg, uint16_t bg, uint8_t scale) { (void)x;(void)y;(void)s;(void)fg;(void)bg;(void)scale; }
\_\_attribute\_\_((weak)) uint32_t board_millis(void) { static uint32_t t = 0; return (t += 20); }
\_\_attribute\_\_((weak)) uint16_t bk4819_read_reg(uint8_t reg) { (void)reg; return 0; }
\_\_attribute\_\_((weak)) void     bk4819_write_reg(uint8_t reg, uint16_t val) { (void)reg;(void)val; }
\_\_attribute\_\_((weak)) void     bk4819_set_frequency(uint32_t freq_hz) { (void)freq_hz; }
\_\_attribute\_\_((weak)) void     bk4819_tx_on(bool enable) { (void)enable; }
\_\_attribute\_\_((weak)) void     bk4819_beep_tone(bool enable, uint16_t freq_hz) { (void)enable;(void)freq_hz; }

static void hal_fill_rect(int x, int y, int w, int h, uint16_t color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    if (w <= 0 || h <= 0) return;
    st7735s_fill_rect(x, y, w, h, color);
}

static void hal_draw_pixel(int x, int y, uint16_t color) {
    if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H) {
        st7735s_draw_pixel(x, y, color);
    }
}

static void hal_draw_rect(int x, int y, int w, int h, uint16_t color) {
    hal_fill_rect(x, y, w, 1, color);
    hal_fill_rect(x, y + h - 1, w, 1, color);
    hal_fill_rect(x, y, 1, h, color);
    hal_fill_rect(x + w - 1, y, 1, h, color);
}

static void hal_draw_line(int x0, int y0, int x1, int y1, uint16_t color) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    while (1) {
        hal_draw_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 \* err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void hal_draw_circle(int x0, int y0, int r, uint16_t color) {
    int f = 1 - r;
    int ddF_x = 1;
    int ddF_y = -2 \* r;
    int x = 0;
    int y = r;
    hal_draw_pixel(x0, y0 + r, color);
    hal_draw_pixel(x0, y0 - r, color);
    hal_draw_pixel(x0 + r, y0, color);
    hal_draw_pixel(x0 - r, y0, color);
    while (x < y) {
        if (f >= 0) {
            y--;
            ddF_y += 2;
            f += ddF_y;
        }
        x++;
        ddF_x += 2;
        f += ddF_x;
        hal_draw_pixel(x0 + x, y0 + y, color);
        hal_draw_pixel(x0 - x, y0 + y, color);
        hal_draw_pixel(x0 + x, y0 - y, color);
        hal_draw_pixel(x0 - x, y0 - y, color);
        hal_draw_pixel(x0 + y, y0 + x, color);
        hal_draw_pixel(x0 - y, y0 + x, color);
        hal_draw_pixel(x0 + y, y0 - x, color);
        hal_draw_pixel(x0 - y, y0 - x, color);
    }
}

static void hal_draw_text(int x, int y, const char \*str, uint16_t fg, uint16_t bg, uint8_t size) {
    st7735s_draw_string(x, y, str, fg, bg, size);
}

static int8_t hal_get_rssi_dbm(void) {
    uint16_t reg67 = bk4819_read_reg(0x67);
    uint16_t raw = reg67 & 0x01FF;
    if (raw == 0) return -48;
    int dbm = ((int)raw / 2) - 160;
    if (dbm > -10) dbm = -10;
    if (dbm < -130) dbm = -130;
    return (int8_t)dbm;
}

static bool hal_is_squelch_open(void) {
    uint16_t reg0c = bk4819_read_reg(0x0C);
    return ((reg0c & 0x0002) != 0);
}
/\* ==========================================================================
 \* PART 3: COLOR PALETTES (NORMAL & NIGHT VISION THEMES - RGB565)
 \* ========================================================================== \*/
typedef enum {
    THEME_NORMAL = 0,
    THEME_NV_GREEN,
    THEME_NV_RED,
    THEME_NV_AMBER,
    THEME_COUNT
} nv_theme_t;

typedef struct {
    uint16_t bg;
    uint16_t text_main;
    uint16_t accent_cyan;
    uint16_t accent_amber;
    uint16_t rx_color;
    uint16_t tx_color;
    uint16_t wave_color;
    uint16_t grid_color;
    uint16_t badge_border;
} ui_palette_t;

static const ui_palette_t PALETTES[THEME_COUNT] = {
    { 0x0000, 0xFFFF, 0x07FF, 0xFD20, 0x07FF, 0xF800, 0x07E0, 0x18E3, 0xBDF7 }, // NORMAL
    { 0x0000, 0x07E0, 0x07E0, 0x07E0, 0x07E0, 0x03E0, 0x07E0, 0x0180, 0x05E0 }, // NV GREEN
    { 0x0000, 0xF800, 0xF800, 0xF800, 0xF800, 0x9800, 0xF800, 0x3000, 0xC800 }, // NV RED
    { 0x0000, 0xFD20, 0xFD20, 0xFD20, 0xFD20, 0xA140, 0xFD20, 0x3100, 0xCA00 }  // NV AMBER
};
/\* ==========================================================================
 \* PART 4: BANDS, SCREENS & RADIO CONTEXT STATE
 \* ========================================================================== \*/
typedef enum {
    BAND_VHF = 0, // 136.000 - 174.000 MHz (ย่านราชการ - เปิด TX ปกติ)
    BAND_HAM,     // 144.000 - 146.000 MHz (ย่านสมัครเล่น - เปิด TX ปกติ)
    BAND_AIR,     // 108.000 - 136.000 MHz (ย่านการบิน - RX-LOCK)
    BAND_MAR,     // 156.000 - 163.000 MHz (ย่านทางทะเล - RX-LOCK)
    BAND_PRC,     //  30.000 -  75.950 MHz (ย่าน PRC - RX-LOCK)
    BAND_UHF,     // 400.000 - 480.000 MHz (ย่าน UHF - เปิด TX ปกติ)
    BAND_CW,      // CW MORSE RX/TX MODE (เปิด TX ปกติ)
    BAND_COUNT
} radio_band_t;

typedef enum {
    SCREEN_MAIN = 0,
    SCREEN_RADAR,
    SCREEN_SYSINFO
} screen_mode_t;

typedef struct {
    uint16_t     ch_num;
    uint32_t     freq_hz;
    char         name[8];
    bool         is_channel_mode;
    bool         wide_fm;
    bool         high_power;
    uint8_t      squelch;
    bool         dual_offset;
    radio_band_t band;
} vfo_state_t;

typedef struct {
    vfo_state_t   vfo[2];
    uint8_t       active_vfo;
    uint8_t       s_meter_level;
    int8_t        rssi_dbm;
    uint8_t       batt_percent;
    float         batt_voltage;
    bool          is_tx;
    bool          is_rx;
    bool          dual_watch;
    nv_theme_t    theme;
    screen_mode_t screen;
    int8_t        wave_buf[56];
    uint16_t      used_channels;
    uint16_t      radar_angle_deg;
    int8_t        radar_peak_dbm;
    uint16_t      radar_peak_deg;
    char          cw_symbols[10];
    uint8_t       cw_sym_len;
    char          cw_rx_text[42];
    char          cw_tx_text[42];
    uint32_t      cw_last_edge_ms;
    bool          cw_key_down;
} radio_ui_ctx_t;

static radio_ui_ctx_t g_ui = {
    .vfo = {
        { .ch_num = 11, .freq_hz = 162300000UL, .name = "PANFA", .is_channel_mode = true,  .wide_fm = true, .high_power = true, .squelch = 3, .dual_offset = false, .band = BAND_VHF },
        { .ch_num = 2,  .freq_hz = 416975000UL, .name = "VIP.R", .is_channel_mode = false, .wide_fm = true, .high_power = true, .squelch = 3, .dual_offset = true,  .band = BAND_UHF }
    },
    .active_vfo      = 0,
    .s_meter_level   = 8,
    .rssi_dbm        = -48,
    .batt_percent    = 81,
    .batt_voltage    = 7.18f,
    .is_tx           = false,
    .is_rx           = true,
    .dual_watch      = true,
    .theme           = THEME_NORMAL,
    .screen          = SCREEN_MAIN,
    .used_channels   = 93,
    .radar_angle_deg = 0,
    .radar_peak_dbm  = -120,
    .radar_peak_deg  = 45
};
/\* ==========================================================================
 \* PART 5: BAND TX-LOCK & PTT CONTROL (ล็อกเฉพาะ PRC, AIR, MAR)
 \* ========================================================================== \*/
static bool is_band_rx_locked(radio_band_t b) {
    return (b == BAND_AIR || b == BAND_MAR || b == BAND_PRC);
}

void nalin_on_ptt_press(bool pressed) {
    vfo_state_t \*cur = &g_ui.vfo[g_ui.active_vfo];

    if (is_band_rx_locked(cur->band)) {
        g_ui.is_tx = false;
        bk4819_tx_on(false);
        return;
    }

    if (cur->band == BAND_CW) {
        return;
    }

    g_ui.is_tx = pressed;
    bk4819_tx_on(pressed);
}
/* ==========================================================================
 * PART 7: UI RENDERING SCREENS (MAIN UI, CW MORSE, RADAR, SYSTEM INFO)
 * ========================================================================== */
static const char* get_band_label(radio_band_t b) {
    switch (b) {
        case BAND_VHF: return "VHF";
        case BAND_HAM: return "HAM";
        case BAND_AIR: return "AIR";
        case BAND_MAR: return "MAR";
        case BAND_PRC: return "PRC";
        case BAND_UHF: return "UHF";
        case BAND_CW:  return "CW ";
        default:       return "VHF";
    }
}

static void draw_badge(int x, int y, const char *label, uint16_t fg, uint16_t bg, uint16_t border, bool filled) {
    int w = ((int)strlen(label) * 6) + 4;
    int h = 11;
    if (filled) {
        hal_fill_rect(x, y, w, h, border);
        hal_draw_text(x + 2, y + 2, label, bg, border, 1);
    } else {
        hal_fill_rect(x, y, w, h, bg);
        hal_draw_rect(x, y, w, h, border);
        hal_draw_text(x + 2, y + 2, label, fg, bg, 1);
    }
}

static void draw_top_bar(const ui_palette_t *pal) {
    hal_draw_text(2, 2, "S", pal->text_main, pal->bg, 1);
    hal_draw_text(14, 1, "1 3 5 7 9 +30", pal->text_main, pal->bg, 1);

    for (int i = 0; i < 10; i++) {
        uint16_t seg_col = pal->grid_color;
        if (i < g_ui.s_meter_level) {
            if (g_ui.theme == THEME_NORMAL) {
                seg_col = (i < 6) ? 0x07E0 : ((i < 8) ? 0xFFE0 : 0xF800);
            } else {
                seg_col = pal->text_main;
            }
        }
        hal_fill_rect(12 + (i * 8), 10, 6, 4, seg_col);
    }

    int bx = 102, by = 3;
    hal_draw_rect(bx, by, 22, 10, pal->text_main);
    hal_fill_rect(bx + 22, by + 3, 2, 4, pal->text_main);
    int bars = (g_ui.batt_percent + 19) / 20;
    if (bars > 5) bars = 5;
    for (int b = 0; b < bars; b++) {
        hal_fill_rect(bx + 2 + (b * 4), by + 2, 3, 6, (g_ui.theme == THEME_NORMAL) ? 0x07E0 : pal->text_main);
    }
}

static void draw_cw_screen(const ui_palette_t *pal) {
    vfo_state_t *cur = &g_ui.vfo[g_ui.active_vfo];
    hal_fill_rect(0, 0, SCREEN_W, SCREEN_H, pal->bg);
    draw_top_bar(pal);

    char hdr[24];
    snprintf(hdr, sizeof(hdr), "CW MORSE %lu.%03lu", cur->freq_hz / 1000000UL, (cur->freq_hz % 1000000UL) / 1000UL);
    hal_draw_text(2, 18, hdr, pal->accent_cyan, pal->bg, 1);

    hal_draw_rect(2, 29, 124, 15, pal->badge_border);
    hal_draw_text(5, 33, "KEY:", pal->accent_amber, pal->bg, 1);
    hal_draw_text(32, 33, g_ui.cw_symbols, pal->text_main, pal->bg, 1);

    hal_draw_text(2, 47, "RX DECODED:", pal->rx_color, pal->bg, 1);
    hal_draw_rect(2, 56, 124, 24, pal->grid_color);
    hal_draw_text(4, 59, g_ui.cw_rx_text, pal->text_main, pal->bg, 1);

    hal_draw_text(2, 83, "TX REPLY (PTT/#):", pal->tx_color, pal->bg, 1);
    hal_draw_rect(2, 92, 124, 22, pal->grid_color);
    hal_draw_text(4, 95, g_ui.cw_tx_text, pal->accent_amber, pal->bg, 1);

    hal_draw_text(2, 118, "*:CLR  V/M:BAND", pal->badge_border, pal->bg, 1);
}

static void draw_radar_screen(const ui_palette_t *pal) {
    hal_fill_rect(0, 0, SCREEN_W, SCREEN_H, pal->bg);
    hal_draw_text(4, 2, "TACTICAL SIG RADAR", pal->accent_amber, pal->bg, 1);

    int cx = 64, cy = 62, r_max = 42;
    hal_draw_circle(cx, cy, r_max, pal->badge_border);
    hal_draw_circle(cx, cy, r_max / 2, pal->grid_color);
    hal_draw_line(cx - r_max, cy, cx + r_max, cy, pal->grid_color);
    hal_draw_line(cx, cy - r_max, cx, cy + r_max, pal->grid_color);

    float rad = (float)g_ui.radar_angle_deg * 0.01745329f;
    int sx = cx + (int)(cosf(rad) * r_max);
    int sy = cy + (int)(sinf(rad) * r_max);
    hal_draw_line(cx, cy, sx, sy, pal->wave_color);

    int dist = (-g_ui.radar_peak_dbm - 40) / 2;
    if (dist < 5) dist = 5;
    if (dist > r_max - 4) dist = r_max - 4;
    float t_rad = (float)g_ui.radar_peak_deg * 0.01745329f;
    int tx = cx + (int)(cosf(t_rad) * dist);
    int ty = cy + (int)(sinf(t_rad) * dist);
    hal_fill_rect(tx - 2, ty - 2, 5, 5, pal->tx_color);

    char info[26];
    snprintf(info, sizeof(info), "BRG:%03u PK:%ddBm", g_ui.radar_peak_deg, g_ui.radar_peak_dbm);
    hal_draw_text(4, 108, info, pal->text_main, pal->bg, 1);
    hal_draw_text(4, 118, "8(HOLD)/EXIT: BACK", pal->accent_cyan, pal->bg, 1);
}

static void draw_main_screen(const ui_palette_t *pal) {
    hal_fill_rect(0, 0, SCREEN_W, SCREEN_H, pal->bg);
    draw_top_bar(pal);

    /* --- VFO [A] --- */
    vfo_state_t *va = &g_ui.vfo[0];
    hal_draw_text(2, 19, "[A]", (g_ui.active_vfo == 0) ? pal->text_main : pal->grid_color, pal->bg, 1);
    char buf[16];
    snprintf(buf, sizeof(buf), "%03u", va->ch_num);
    hal_draw_text(22, 19, buf, pal->accent_cyan, pal->bg, 1);
    snprintf(buf, sizeof(buf), "%lu.%03lu", va->freq_hz / 1000000UL, (va->freq_hz % 1000000UL) / 1000UL);
    hal_draw_text(44, 17, buf, pal->text_main, pal->bg, 2);
    hal_draw_text(26, 33, va->name, pal->accent_cyan, pal->bg, 1);

    int bx = 2, by = 42;
    draw_badge(bx, by, va->is_channel_mode ? "CH-A" : "VFO", pal->text_main, pal->bg, pal->accent_cyan, true); bx += 29;
    draw_badge(bx, by, "FM", pal->text_main, pal->bg, pal->badge_border, false); bx += 17;
    draw_badge(bx, by, va->wide_fm ? "W" : "N", pal->text_main, pal->bg, pal->badge_border, false); bx += 11;
    draw_badge(bx, by, va->high_power ? "H" : "L", pal->text_main, pal->bg, pal->badge_border, false); bx += 11;
    draw_badge(bx, by, get_band_label(va->band), pal->text_main, pal->bg, pal->badge_border, false); bx += 23;
    if (is_band_rx_locked(va->band)) {
        draw_badge(bx, by, "RXL", pal->tx_color, pal->bg, pal->tx_color, false);
    } else {
        snprintf(buf, sizeof(buf), "SQ%u", va->squelch);
        draw_badge(bx, by, buf, pal->text_main, pal->bg, pal->badge_border, false);
    }

    /* --- Center Waveform & Telemetry --- */
    hal_draw_text(2, 57, "RX", g_ui.is_rx ? pal->rx_color : pal->grid_color, pal->bg, 1);
    hal_draw_text(2, 70, "TX", g_ui.is_tx ? pal->tx_color : pal->grid_color, pal->bg, 1);
    int gx = 20, gy = 55, gw = 56, gh = 25;
    hal_draw_rect(gx, gy, gw, gh, pal->badge_border);
    hal_draw_line(gx + 1, gy + 12, gx + gw - 2, gy + 12, pal->grid_color);
    for (int i = 0; i < gw - 3; i++) {
        int y1 = gy + 12 + g_ui.wave_buf[i];
        int y2 = gy + 12 + g_ui.wave_buf[i + 1];
        if (y1 < gy + 1) y1 = gy + 1;
        if (y1 > gy + gh - 2) y1 = gy + gh - 2;
        if (y2 < gy + 1) y2 = gy + 1;
        if (y2 > gy + gh - 2) y2 = gy + gh - 2;
        hal_draw_line(gx + 1 + i, y1, gx + 2 + i, y2, pal->wave_color);
    }
    snprintf(buf, sizeof(buf), "%ddBm", g_ui.rssi_dbm);
    hal_draw_text(80, 57, buf, pal->text_main, pal->bg, 1);
    bool locked = is_band_rx_locked(g_ui.vfo[g_ui.active_vfo].band);
    hal_draw_text(82, 70, locked ? "RX-LK" : (g_ui.vfo[g_ui.active_vfo].high_power ? "HIGH" : "LOW "),
                  locked ? pal->tx_color : pal->accent_amber, pal->bg, 1);

    /* --- VFO [B] --- */
    vfo_state_t *vb = &g_ui.vfo[1];
    hal_draw_text(2, 86, "[B]", (g_ui.active_vfo == 1) ? pal->text_main : pal->grid_color, pal->bg, 1);
    snprintf(buf, sizeof(buf), "%03u", vb->ch_num);
    hal_draw_text(22, 86, buf, pal->accent_cyan, pal->bg, 1);
    snprintf(buf, sizeof(buf), "%lu.%03lu", vb->freq_hz / 1000000UL, (vb->freq_hz % 1000000UL) / 1000UL);
    hal_draw_text(44, 84, buf, pal->text_main, pal->bg, 2);
    hal_draw_text(26, 100, vb->name, pal->text_main, pal->bg, 1);

    bx = 2; by = 112;
    draw_badge(bx, by, vb->is_channel_mode ? "CH-B" : "VFO", pal->text_main, pal->bg, pal->accent_amber, true); bx += 23;
    draw_badge(bx, by, "FM", pal->text_main, pal->bg, pal->badge_border, false); bx += 17;
    draw_badge(bx, by, vb->wide_fm ? "W" : "N", pal->text_main, pal->bg, pal->badge_border, false); bx += 11;
    draw_badge(bx, by, vb->high_power ? "H" : "L", pal->text_main, pal->bg, pal->badge_border, false); bx += 11;
    draw_badge(bx, by, g_ui.dual_watch ? "DUAL" : "SNGL", pal->text_main, pal->bg, pal->badge_border, false); bx += 29;
    draw_badge(bx, by, get_band_label(vb->band), pal->text_main, pal->bg, pal->badge_border, false); bx += 23;
    draw_badge(bx, by, vb->dual_offset ? "DO" : "--", pal->text_main, pal->bg, pal->badge_border, false);
}

static void draw_sysinfo_screen(const ui_palette_t *pal) {
    hal_fill_rect(0, 0, SCREEN_W, SCREEN_H, pal->bg);
    hal_draw_text(4, 3, "SYSTEM INFO", pal->accent_cyan, pal->bg, 1);
    hal_draw_line(4, 13, 124, 13, pal->badge_border);

    char line[32];
    snprintf(line, sizeof(line), "MODEL  : %s", FW_MODEL_NAME);
    hal_draw_text(4, 17, line, pal->text_main, pal->bg, 1);

    snprintf(line, sizeof(line), "HW/VER : %s", FW_HW_VER);
    hal_draw_text(4, 28, line, pal->text_main, pal->bg, 1);

    snprintf(line, sizeof(line), "RF/LCD : %s", FW_RF_LCD_SPEC);
    hal_draw_text(4, 39, line, pal->text_main, pal->bg, 1);

    snprintf(line, sizeof(line), "DEV    : %s", FW_DEV_NAME);
    hal_draw_text(4, 51, line, pal->accent_amber, pal->bg, 1);

    snprintf(line, sizeof(line), "VERSION: %s", FW_VERSION_STR);
    hal_draw_text(4, 62, line, pal->text_main, pal->bg, 1);

    snprintf(line, sizeof(line), "BUILD  : %s", FW_BUILD_STR);
    hal_draw_text(4, 73, line, pal->text_main, pal->bg, 1);

    snprintf(line, sizeof(line), "BAT/CH : %.2fV %u%%|%uCH", g_ui.batt_voltage, g_ui.batt_percent, g_ui.used_channels);
    hal_draw_text(4, 85, line, pal->text_main, pal->bg, 1);

    hal_draw_text(4, 96, "RXLOCK : PRC/AIR/MAR", pal->wave_color, pal->bg, 1);
    hal_draw_text(4, 115, "EXIT: BACK", pal->accent_cyan, pal->bg, 1);
}
/\* ==========================================================================
 \* PART 8: SYSTEM ENTRY POINTS, PERIODIC LOOP & CONFLICT-FREE KEYPAD EVENTS
 \* ========================================================================== \*/
void nalin_ui_render(void) {
    const ui_palette_t \*pal = &PALETTES[g_ui.theme];
    vfo_state_t \*cur = &g_ui.vfo[g_ui.active_vfo];

    if (g_ui.screen == SCREEN_SYSINFO) {
        draw_sysinfo_screen(pal);
    } else if (g_ui.screen == SCREEN_RADAR) {
        draw_radar_screen(pal);
    } else if (cur->band == BAND_CW) {
        draw_cw_screen(pal);
    } else {
        draw_main_screen(pal);
    }
}

void nalin_ui_periodic_task(void) {
    g_ui.rssi_dbm = hal_get_rssi_dbm();

    int s_lvl = (g_ui.rssi_dbm + 125) / 8;
    if (s_lvl < 0) s_lvl = 0;
    if (s_lvl > 10) s_lvl = 10;
    g_ui.s_meter_level = (uint8_t)s_lvl;

    memmove(&g_ui.wave_buf[0], &g_ui.wave_buf[1], sizeof(g_ui.wave_buf) - 1);
    uint8_t amp = hal_get_audio_amplitude();
    int8_t sample = (int8_t)((amp % 18) - 9);
    g_ui.wave_buf[55] = g_ui.is_rx ? sample : 0;

    if (g_ui.screen == SCREEN_RADAR) {
        g_ui.radar_angle_deg = (g_ui.radar_angle_deg + 12) % 360;
        if (g_ui.rssi_dbm > g_ui.radar_peak_dbm) {
            g_ui.radar_peak_dbm = g_ui.rssi_dbm;
            g_ui.radar_peak_deg = g_ui.radar_angle_deg;
        }
        nalin_ui_render();
    } else if (g_ui.vfo[g_ui.active_vfo].band == BAND_CW) {
        if (!g_ui.is_tx) {
            cw_signal_edge(hal_is_squelch_open(), false);
        }
        cw_tick_update(g_ui.is_tx);
        nalin_ui_render();
    } else {
        nalin_ui_render();
    }
}

#define KEY_AB_SHORT      0x01
#define KEY_VM_SHORT      0x02
#define KEY_MENU_HOLD_5S  0x03
#define KEY_8_HOLD_1_2S   0x04
#define KEY_EXIT_SHORT    0x05
#define KEY_STAR_SHORT    0x06
#define KEY_CW_KEY_DOWN   0x10
#define KEY_CW_KEY_UP     0x11

void nalin_ui_on_boot(bool key_8_pressed) {
    g_ui.screen = key_8_pressed ? SCREEN_SYSINFO : SCREEN_MAIN;
    bk4819_set_frequency(g_ui.vfo[g_ui.active_vfo].freq_hz);
    nalin_ui_render();
}

void nalin_ui_handle_key(uint8_t key_event) {
    vfo_state_t \*cur = &g_ui.vfo[g_ui.active_vfo];

    if (cur->band == BAND_CW && g_ui.screen == SCREEN_MAIN) {
        if (key_event == KEY_CW_KEY_DOWN) {
            cw_signal_edge(true, true);
            nalin_ui_render();
            return;
        }
        if (key_event == KEY_CW_KEY_UP) {
            cw_signal_edge(false, true);
            nalin_ui_render();
            return;
        }
        if (key_event == KEY_STAR_SHORT) {
            g_ui.cw_rx_text[0] = '\\0';
            g_ui.cw_tx_text[0] = '\\0';
            nalin_ui_render();
            return;
        }
    }

    switch (key_event) {
        case KEY_AB_SHORT:
            g_ui.active_vfo ^= 1;
            bk4819_set_frequency(g_ui.vfo[g_ui.active_vfo].freq_hz);
            break;

        case KEY_VM_SHORT:
            cur->band = (radio_band_t)((cur->band + 1) % BAND_COUNT);
            if      (cur->band == BAND_VHF) cur->freq_hz = 162300000UL;
            else if (cur->band == BAND_HAM) cur->freq_hz = 145000000UL;
            else if (cur->band == BAND_AIR) cur->freq_hz = 124500000UL;
            else if (cur->band == BAND_MAR) cur->freq_hz = 156800000UL;
            else if (cur->band == BAND_PRC) cur->freq_hz = 51500000UL;
            else if (cur->band == BAND_UHF) cur->freq_hz = 416975000UL;
            else if (cur->band == BAND_CW)  cur->freq_hz = 144050000UL;
            bk4819_set_frequency(cur->freq_hz);
            break;

        case KEY_MENU_HOLD_5S:
            g_ui.theme = (nv_theme_t)((g_ui.theme + 1) % THEME_COUNT);
            break;

        case KEY_8_HOLD_1_2S:
            g_ui.radar_peak_dbm = -120;
            g_ui.screen = (g_ui.screen == SCREEN_RADAR) ? SCREEN_MAIN : SCREEN_RADAR;
            break;

        case KEY_EXIT_SHORT:
            g_ui.screen = SCREEN_MAIN;
            break;

        default:
            break;
    }

    nalin_ui_render();
}

#ifdef  __cplusplus

}
#endif

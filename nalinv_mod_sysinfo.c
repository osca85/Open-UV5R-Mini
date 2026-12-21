nalinv_main.c/* ============================================================================
 * FILE: nalinv_shared.h
 * PROJECT: nalin.k | VERSION: 1.0.27.1(thai) | BUILD: 1.0.27.1-n.k
 * DESCRIPTION: ไฟล์ส่วนหัวกลางสำหรับเชื่อมข้อมูล สี และฮาร์ดแวร์ทั้ง 4 โมดูล
 * ============================================================================ */
#ifndef NALINV_SHARED_H
#define NALINV_SHARED_H

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* 1. ข้อมูลรุ่นและผู้พัฒนา */
#define FW_APP_NAME      "nalin.k"
#define FW_VERSION_STR   "1.0.27.1(thai)"
#define FW_BUILD_STR     "1.0.27.1-n.k"

#ifndef BUILD_COUNT
#define BUILD_COUNT      1
#endif

#ifndef BUILD_DATE
#define BUILD_DATE       "21/12/26"
#endif

/* 2. พิกัดหน้าจอ 128x128 และชุดสี RGB565 */
#define SCREEN_W         128
#define SCREEN_H         128

#define COL_BLACK        0x0000
#define COL_WHITE        0xFFFF
#define COL_NAVY         0x001F
#define COL_CYAN         0x07FF
#define COL_GREEN        0x07E0
#define COL_YELLOW       0xFFE0
#define COL_RED          0xF800
#define COL_GRAY_DIM     0x4208
#define COL_GRID_DARK    0x18E3

#define COL_PHOS_GREEN   0x07E0
#define COL_PHOS_DIM     0x0260
#define COL_TAC_RED      0xF800
#define COL_TAC_DIM      0x4000

#define COL_MTX_GREEN_HEAD 0x47E8
#define COL_MTX_GREEN_MID  0x04E0
#define COL_MTX_GREEN_TAIL 0x0240
#define COL_MTX_GREEN_FADE 0x0120

#define COL_MTX_RED_HEAD   0xFA68
#define COL_MTX_RED_MID    0xA800
#define COL_MTX_RED_TAIL   0x5800
#define COL_MTX_RED_FADE   0x2800

/* 3. ขอบเขตย่านความถี่หลัก (HAM / VHF / UHF) และตั้งค่าหน้าจอ */
#define FREQ_HAM_MIN     144000000UL
#define FREQ_HAM_MAX     145000000UL
#define FREQ_VHF_MIN     136000000UL
#define FREQ_VHF_MAX     174000000UL
#define FREQ_UHF_MIN     400000000UL
#define FREQ_UHF_MAX     480000000UL

#define MATRIX_IDLE_TIMEOUT 35000
#define BRIGHTNESS_NORMAL   100
#define BRIGHTNESS_MATRIX   40

/* 4. โครงสร้างข้อมูลกลางของระบบ */
typedef enum { NV_NORMAL = 0, NV_PHOS_G, NV_TAC_RED, NV_COUNT } nv_theme_t;
typedef enum { BAND_HAM = 0, BAND_VHF, BAND_UHF, BAND_COUNT } band_mode_t;

typedef struct {
    char name[14];
    uint32_t freq_hz;
    band_mode_t band;
    bool is_wide;
    bool is_high_pwr;
    uint8_t squelch;
} vfo_channel_t;

typedef struct {
    vfo_channel_t vfo[2];
    uint8_t active_vfo;
    bool is_dual_watch;

    bool is_rx;
    bool is_tx;
    bool ptt_pressed;
    uint8_t rssi_level;
    uint8_t tx_pwr_level;
    int8_t rssi_dbm;
    uint8_t battery_bars;
    float batt_voltage;
    uint8_t batt_percent;
    uint16_t saved_ch_count;
    int8_t wave_buf[54];

    char keypad_buf[9];
    uint8_t keypad_idx;

    nv_theme_t nv_theme;
    bool matrix_enabled;
    bool menu_open;
    uint8_t menu_cursor;
    uint8_t save_toast_tmr;

    uint32_t keypad_idle_ms;
    bool is_matrix_active;
    int16_t rain_y[16];
    uint8_t rain_speed[16];
    char rain_char[16][4];
} ui_state_t;

extern ui_state_t sys;

/* 5. Hardware & Driver APIs */
extern void lcd_fill_rect(int x, int y, int w, int h, uint16_t color);
extern void lcd_draw_rect(int x, int y, int w, int h, uint16_t color);
extern void lcd_draw_line(int x0, int y0, int x1, int y1, uint16_t color);
extern void lcd_draw_text_factory(int x, int y, const char *str, uint16_t fg, uint16_t bg);
extern void lcd_draw_text_bold(int x, int y, const char *str, uint16_t fg, uint16_t bg);
extern void lcd_set_backlight(uint8_t percent);

extern void rf_set_frequency(uint32_t freq_hz);
extern void rf_set_bandwidth(bool is_wide);
extern void rf_set_tx_power(bool is_high);
extern void rf_set_tx_unlock(bool enable_all_bands);
extern void rf_start_tx(uint32_t freq_hz, bool is_high_pwr);
extern void rf_stop_tx_to_rx(uint32_t rx_freq_hz);
extern void rf_keep_rx_audio_active(void);

extern void audio_play_cw_sidetone(bool enable, uint16_t freq_hz);
extern bool rf_is_cw_carrier_active(void);

/* 6. จุดเชื่อมต่อระหว่างโมดูล */
uint16_t theme_col(uint16_t normal_col);
void sync_radio_hardware(vfo_channel_t *ch);

void sysinfo_open(void);
void sysinfo_close(void);
bool sysinfo_is_open(void);
bool sysinfo_handle_key(char key_char);
void sysinfo_render(void);

void tactical_radar_open(bool start_in_prc77);
void tactical_radar_close(void);
bool tactical_is_open(void);
bool tactical_intercept_ptt(bool is_ptt_pressed);
bool tactical_handle_key(char key_char);
void tactical_task_tick(uint32_t dt_ms);
void tactical_render(void);

void cw_morse_open(void);
void cw_morse_close(void);
bool cw_is_open(void);
bool cw_intercept_ptt(bool is_ptt_pressed);
bool cw_handle_key(char key_char);
void cw_task_tick(uint32_t dt_ms);
void cw_render(void);

#endif // NALINV_SHARED_H

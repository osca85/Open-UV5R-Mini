/*
 * ============================================================================
 * Project      : Open-UV5R-Mini Custom Embedded Firmware (Board-Integrated Build)
 * File Name    : src/custom/nalin_fw_entry_1_0_27_2.c
 * Version      : 1.0.27.2(thai)
 * Build ID     : 1.0.27.2-n.k
 * Developer    : nalin.k
 * Hardware     : Baofeng UV-5R Mini (NRFB Board V0.04 / V0.05, 128x128 RGB565)
 * Language     : 100% English Comments & Strings
 * ============================================================================
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include "board.h"
#include "variant.h"
#include "driver/gpio.h"
#include "driver/system.h"

/* ============================================================================
 * 1. FACTORY LCD & BK4819 DRIVER EXTERNS
 * ============================================================================ */
extern void     ST7735_DrawPixel(uint16_t x, uint16_t y, uint16_t color);
extern void     ST7735_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
extern void     UI_PrintStringSmall(const char *str, uint8_t x, uint8_t y, uint16_t fg, uint16_t bg);
extern void     UI_PrintStringBig(const char *str, uint8_t x, uint8_t y, uint16_t fg, uint16_t bg);

extern void     BK4819_WriteRegister(uint8_t reg, uint16_t data);
extern uint16_t BK4819_ReadRegister(uint8_t reg);
extern void     BK4819_SetFrequency(uint32_t freq_10hz);
extern void     BK4819_SetModulation(uint8_t mod); /* 0 = FM, 1 = AM */

__attribute__((weak)) bool ExtFlash_HasInstalledApps(void) { return false; }
__attribute__((weak)) void ExtFlash_LaunchAppManager(void) {}

void NalinFW_Entry_Boot(bool key8_held_at_boot);
void NalinFW_Entry_Loop(void);
bool NalinFW_Entry_Key(uint8_t key, uint16_t hold_ms, bool is_release);
bool NalinFW_Entry_TxCheck(void);

/* ============================================================================
 * 2. KEYPAD DEFINITIONS & DIRECT BOARD MATRIX SCANNER (board.h)
 * ============================================================================ */
#define KEY_NONE        0xFF
#define KEY_0           0
#define KEY_1           1
#define KEY_2           2
#define KEY_3           3
#define KEY_4           4
#define KEY_5           5
#define KEY_6           6
#define KEY_7           7
#define KEY_8           8
#define KEY_9           9
#define KEY_MENU        10
#define KEY_UP          11
#define KEY_DOWN        12
#define KEY_EXIT        13
#define KEY_STAR        14
#define KEY_F           15
#define KEY_PTT         16
#define KEY_VM          17
#define KEY_AB          18

static uint8_t ScanBoardKeypad(void)
{
    static const uint32_t rows[4] = { PIN_KEY_ROW0, PIN_KEY_ROW1, PIN_KEY_ROW2, PIN_KEY_ROW3 };
    static const uint32_t cols[4] = { PIN_KEY_COL0, PIN_KEY_COL1, PIN_KEY_COL2, PIN_KEY_COL3 };
    static const uint8_t  keymap[4][4] = {
        { KEY_1,    KEY_2,   KEY_3,    KEY_MENU },
        { KEY_4,    KEY_5,   KEY_6,    KEY_UP   },
        { KEY_7,    KEY_8,   KEY_9,    KEY_DOWN },
        { KEY_STAR, KEY_0,   KEY_F,    KEY_EXIT }
    };

    if (!GPIO_ReadBit(PIN_PTT)) {
        return KEY_PTT;
    }
    if (!GPIO_ReadBit(PIN_PTT2)) {
        return KEY_AB;
    }

    for (uint8_t r = 0; r < 4; r++) {
        GPIO_ConfigOutput(rows[r], false);
        for (volatile int d = 0; d < 16; d++) { __asm__ volatile("nop"); }
        for (uint8_t c = 0; c < 4; c++) {
            if (!GPIO_ReadBit(cols[c])) {
                GPIO_ConfigInput(rows[r], true);
                return keymap[r][c];
            }
        }
        GPIO_ConfigInput(rows[r], true);
    }
    return KEY_NONE;
}

/* ============================================================================
 * 3. SYSTEM ENUMERATIONS & STATE MACHINE
 * ============================================================================ */
typedef enum {
    SCREEN_MAIN_UI = 0,
    SCREEN_TAC_RADAR,
    SCREEN_CW_MORSE,
    SCREEN_SYS_INFO
} CustomScreen_t;

typedef enum {
    BAND_VHF = 0,   /* 136.000 - 174.000 MHz (FM, TX Allowed) */
    BAND_HAM,       /* 144.000 - 146.000 MHz (FM, TX Allowed) */
    BAND_UHF,       /* 400.000 - 480.000 MHz (FM, TX Allowed) */
    BAND_AIR,       /* 108.000 - 136.000 MHz (AM, RX-LOCK) */
    BAND_MAR,       /* 156.000 - 163.275 MHz (FM, RX-LOCK) */
    BAND_COUNT
} RadioBand_t;

typedef enum {
    NV_OFF = 0,
    NV_GREEN,
    NV_RED,
    NV_AMBER,
    NV_COUNT
} NightVision_t;

typedef struct {
    CustomScreen_t active_screen;
    RadioBand_t    current_band;
    NightVision_t  nv_mode;
    uint8_t        active_vfo;      /* 0 = VFO A, 1 = VFO B */
    uint32_t       vfo_freq[2];     /* Frequency in 10Hz units */
    bool           tx_locked;
    uint8_t        rssi_history[64];
    uint8_t        rssi_idx;
    char           morse_buf[32];
    uint8_t        morse_len;
    bool           initialized;
    uint8_t        last_key;
    uint32_t       key_down_ms;
} NalinState_t;

static volatile NalinState_t gState = {
    .active_screen = SCREEN_MAIN_UI,
    .current_band  = BAND_VHF,
    .nv_mode       = NV_OFF,
    .active_vfo    = 0,
    .vfo_freq      = { 16230000, 41697500 }, /* VFO A: 162.300 MHz, VFO B: 416.975 MHz */
    .tx_locked     = false,
    .rssi_idx      = 0,
    .morse_len     = 0,
    .initialized   = false,
    .last_key      = KEY_NONE,
    .key_down_ms   = 0
};

/* ============================================================================
 * 4. 8x8 BITMAP ICONS & RGB565 THEME ENGINE
 * ============================================================================ */
static const uint8_t ICON_AIRPLANE_8X8[8] = { 0x18, 0x18, 0x3C, 0xFF, 0xFF, 0x18, 0x3C, 0x00 };
static const uint8_t ICON_SAILBOAT_8X8[8] = { 0x10, 0x18, 0x1C, 0x1E, 0x1F, 0x10, 0xFF, 0x7E };

static uint16_t GetThemeColor(uint16_t normal_color)
{
    if (gState.nv_mode == NV_OFF || normal_color == 0x0000) return normal_color;
    switch (gState.nv_mode) {
        case NV_GREEN: return 0x07E0;
        case NV_RED:   return 0xF800;
        case NV_AMBER: return 0xFD20;
        default:       return normal_color;
    }
}

static void DrawIcon8x8(uint8_t x, uint8_t y, const uint8_t bitmap[8], uint16_t color)
{
    uint16_t c = GetThemeColor(color);
    for (uint8_t row = 0; row < 8; row++) {
        for (uint8_t col = 0; col < 8; col++) {
            if (bitmap[row] & (0x80 >> col)) {
                ST7735_DrawPixel(x + col, y + row, c);
            }
        }
    }
}

/* ============================================================================
 * 5. RF BAND, BOARD FRONT-END SWITCH & BK4819 VARIANT CONTROL
 * ============================================================================ */
static void ApplyBandConfiguration(RadioBand_t band)
{
    gState.current_band = band;
    switch (band) {
        case BAND_VHF:
            gState.vfo_freq[gState.active_vfo] = 16230000;
            gState.tx_locked = false;
            BK4819_SetModulation(0);
            break;
        case BAND_HAM:
            gState.vfo_freq[gState.active_vfo] = 14490000;
            gState.tx_locked = false;
            BK4819_SetModulation(0);
            break;
        case BAND_UHF:
            gState.vfo_freq[gState.active_vfo] = 41697500;
            gState.tx_locked = false;
            BK4819_SetModulation(0);
            break;
        case BAND_AIR:
            gState.vfo_freq[gState.active_vfo] = 12450000;
            gState.tx_locked = true;
            BK4819_SetModulation(1);
            break;
        case BAND_MAR:
            gState.vfo_freq[gState.active_vfo] = 15680000;
            gState.tx_locked = true;
            BK4819_SetModulation(0);
            break;
        default:
            break;
    }

    uint32_t f = gState.vfo_freq[gState.active_vfo];
    /* Board hardware RX front-end switch: High below 300 MHz (board.h) */
    if (f < 30000000u) {
        GPIO_SetBit(PIN_RX_FRONT);
    } else {
        GPIO_ClearBit(PIN_RX_FRONT);
    }

    BK4819_SetFrequency(f);
    VARIANT_RxBand(BK4819_WriteRegister, f);
    BK4819_WriteRegister(0x43, 0x3028);
}

/* ============================================================================
 * 6. SCREEN RENDERING ENGINE (128x128 RGB565)
 * ============================================================================ */
static void RenderStatusBar(void)
{
    uint16_t bg = GetThemeColor(0x1082);
    uint16_t fg = GetThemeColor(0xFFFF);
    ST7735_FillRect(0, 0, 128, 14, bg);

    const char *band_names[BAND_COUNT] = {"VHF", "HAM", "UHF", "AIR", "MAR"};
    UI_PrintStringSmall(band_names[gState.current_band], 2, 3, GetThemeColor(0x07FF), bg);

    if (gState.current_band == BAND_AIR) {
        DrawIcon8x8(28, 3, ICON_AIRPLANE_8X8, 0xFFE0);
    } else if (gState.current_band == BAND_MAR) {
        DrawIcon8x8(28, 3, ICON_SAILBOAT_8X8, 0x07FF);
    }

    if (gState.tx_locked) {
        UI_PrintStringSmall("RX-LOCK", 42, 3, GetThemeColor(0xF800), bg);
    } else {
        UI_PrintStringSmall("TX-RDY", 42, 3, GetThemeColor(0x07E0), bg);
    }

    if (gState.nv_mode != NV_OFF) {
        UI_PrintStringSmall("NV", 88, 3, GetThemeColor(0x07E0), bg);
    }

    for (uint8_t b = 0; b < 5; b++) {
        ST7735_FillRect(106 + (b * 4), 4, 3, 6, fg);
    }
}

static void RenderMainUI(void)
{
    uint16_t bg = 0x0000;
    ST7735_FillRect(0, 14, 128, 114, bg);
    RenderStatusBar();

    char freq_str[24];
    uint32_t fa = gState.vfo_freq[0];
    snprintf(freq_str, sizeof(freq_str), "%03lu.%03lu",
             (unsigned long)(fa / 100000), (unsigned long)((fa % 100000) / 100));
    uint16_t col_a = (gState.active_vfo == 0) ? GetThemeColor(0xFFE0) : GetThemeColor(0xBDF7);
    UI_PrintStringSmall(gState.active_vfo == 0 ? "[A] PANFA" : " A  PANFA", 4, 18, col_a, bg);
    UI_PrintStringBig(freq_str, 4, 28, col_a, bg);

    uint32_t fb = gState.vfo_freq[1];
    snprintf(freq_str, sizeof(freq_str), "%03lu.%03lu",
             (unsigned long)(fb / 100000), (unsigned long)((fb % 100000) / 100));
    uint16_t col_b = (gState.active_vfo == 1) ? GetThemeColor(0x07FF) : GetThemeColor(0xBDF7);
    UI_PrintStringSmall(gState.active_vfo == 1 ? "[B] VIP.R" : " B  VIP.R", 4, 52, col_b, bg);
    UI_PrintStringBig(freq_str, 4, 62, col_b, bg);

    uint16_t rssi_raw = BK4819_ReadRegister(0x67) & 0x01FF;
    if (rssi_raw > 95) {
        GPIO_SetBit(PIN_LED_RX);
    } else {
        GPIO_ClearBit(PIN_LED_RX);
    }

    uint8_t bars = (rssi_raw > 240) ? 12 : (rssi_raw / 20);
    UI_PrintStringSmall("S-METER", 4, 86, GetThemeColor(0xFFFF), bg);
    for (uint8_t i = 0; i < 12; i++) {
        uint16_t bar_col = (i < 8) ? 0x07E0 : 0xF800;
        uint16_t draw_col = (i < bars) ? GetThemeColor(bar_col) : GetThemeColor(0x2104);
        ST7735_FillRect(54 + (i * 6), 86, 4, 8, draw_col);
    }

    gState.rssi_history[gState.rssi_idx] = (uint8_t)(rssi_raw & 0x1F);
    gState.rssi_idx = (gState.rssi_idx + 1) & 0x3F;
    for (uint8_t x = 0; x < 64; x++) {
        uint8_t h = gState.rssi_history[(gState.rssi_idx + x) & 0x3F];
        if (h > 22) h = 22;
        ST7735_FillRect(x * 2, 124 - h, 1, h, GetThemeColor(0x07E0));
    }
}

static void RenderTacticalRadar(void)
{
    uint16_t bg = 0x0000;
    ST7735_FillRect(0, 0, 128, 128, bg);
    UI_PrintStringSmall("TACTICAL RSSI RADAR", 6, 2, GetThemeColor(0x07E0), bg);
    ST7735_FillRect(64, 18, 1, 96, GetThemeColor(0x03E0));
    ST7735_FillRect(16, 66, 96, 1, GetThemeColor(0x03E0));

    uint16_t rssi = BK4819_ReadRegister(0x67) & 0x01FF;
    char buf[24];
    snprintf(buf, sizeof(buf), "SIG:%03u  EXIT:BACK", (unsigned int)rssi);
    UI_PrintStringSmall(buf, 6, 116, GetThemeColor(0xFFE0), bg);

    uint8_t offset = (rssi > 200) ? 10 : (45 - (rssi / 5));
    ST7735_FillRect(64 + offset, 66 - (offset / 2), 4, 4, GetThemeColor(0xF800));
}

static void RenderSystemInfo(void)
{
    uint16_t bg = 0x0000;
    ST7735_FillRect(0, 0, 128, 128, bg);
    UI_PrintStringSmall("=== SYSTEM INFO ===", 6, 4, GetThemeColor(0x07FF), bg);
    UI_PrintStringSmall("MODEL: UV-5R MINI", 4, 20, GetThemeColor(0xFFFF), bg);
    UI_PrintStringSmall("FW: 1.0.27.2(thai)", 4, 34, GetThemeColor(0x07E0), bg);
    UI_PrintStringSmall("BUILD: 1.0.27.2-n.k", 4, 48, GetThemeColor(0xFFFF), bg);
    UI_PrintStringSmall("DEV: nalin.k", 4, 62, GetThemeColor(0xFFE0), bg);
    UI_PrintStringSmall("TARGET: NRFB V0.04/05", 4, 76, GetThemeColor(0xFFFF), bg);
    UI_PrintStringSmall("FILE: nalin_fw_entry", 4, 90, GetThemeColor(0xFFFF), bg);
    UI_PrintStringSmall("PRESS EXIT TO RETURN", 4, 112, GetThemeColor(0xF800), bg);
}

static void RenderCwMorse(void)
{
    uint16_t bg = 0x0000;
    ST7735_FillRect(0, 0, 128, 128, bg);
    UI_PrintStringSmall("CW MORSE RX/TX", 14, 4, GetThemeColor(0xFFE0), bg);
    UI_PrintStringSmall("KEY: #  CLR: *", 4, 20, GetThemeColor(0x07FF), bg);
    UI_PrintStringSmall((const char *)gState.morse_buf, 4, 48, GetThemeColor(0x07E0), bg);
    UI_PrintStringSmall("EXIT: MAIN SCREEN", 4, 112, GetThemeColor(0xFFFF), bg);
}

/* ============================================================================
 * 7. MANDATORY ENTRY HOOKS (CALLED FROM main.c & app.c)
 * ============================================================================ */
__attribute__((used))
void NalinFW_Entry_Boot(bool key8_held_at_boot)
{
    if (!gState.initialized) {
        gState.initialized = true;
        ApplyBandConfiguration(BAND_VHF);
    }
    gState.active_screen = key8_held_at_boot ? SCREEN_SYS_INFO : SCREEN_MAIN_UI;
    NalinFW_Entry_Loop();
}

__attribute__((used))
void NalinFW_Entry_Loop(void)
{
    if (!gState.initialized) {
        gState.initialized = true;
        ApplyBandConfiguration(BAND_VHF);
    }

    /* Integrated Matrix Keypad Polling */
    uint8_t cur_key = ScanBoardKeypad();
    uint32_t now_ms = SYSTEM_Ms();
    if (cur_key != KEY_NONE && gState.last_key == KEY_NONE) {
        gState.last_key = cur_key;
        gState.key_down_ms = now_ms;
    } else if (cur_key == KEY_NONE && gState.last_key != KEY_NONE) {
        uint16_t hold = (uint16_t)(now_ms - gState.key_down_ms);
        NalinFW_Entry_Key(gState.last_key, hold, true);
        gState.last_key = KEY_NONE;
    }

    switch (gState.active_screen) {
        case SCREEN_MAIN_UI:   RenderMainUI();      break;
        case SCREEN_TAC_RADAR: RenderTacticalRadar(); break;
        case SCREEN_CW_MORSE:  RenderCwMorse();     break;
        case SCREEN_SYS_INFO:  RenderSystemInfo();  break;
        default:               RenderMainUI();      break;
    }
}

__attribute__((used))
bool NalinFW_Entry_Key(uint8_t key, uint16_t hold_ms, bool is_release)
{
    if (key == KEY_EXIT && is_release && gState.active_screen != SCREEN_MAIN_UI) {
        gState.active_screen = SCREEN_MAIN_UI;
        return true;
    }
    if (key == KEY_PTT && gState.tx_locked) {
        return true;
    }
    if (gState.active_screen == SCREEN_CW_MORSE && is_release) {
        if (key == KEY_F && gState.morse_len < 30) {
            gState.morse_buf[gState.morse_len++] = (hold_ms > 250) ? '-' : '.';
            gState.morse_buf[gState.morse_len] = '\0';
            return true;
        }
        if (key == KEY_STAR) {
            gState.morse_len = 0;
            gState.morse_buf[0] = '\0';
            return true;
        }
    }
    /* Hold # (KEY_F) or V/M for 2500ms: Cycle Frequency Bands */
    if ((key == KEY_VM || key == KEY_F) && hold_ms >= 2500 && is_release) {
        ApplyBandConfiguration((RadioBand_t)((gState.current_band + 1) % BAND_COUNT));
        return true;
    }
    /* Hold MENU for 2500ms: Cycle Night Vision Themes */
    if (key == KEY_MENU && hold_ms >= 2500 && is_release) {
        gState.nv_mode = (NightVision_t)((gState.nv_mode + 1) % NV_COUNT);
        return true;
    }
    /* Hold KEY 8 for 1200ms: Toggle Tactical RSSI Radar */
    if (key == KEY_8 && hold_ms >= 1200 && is_release) {
        gState.active_screen = (gState.active_screen == SCREEN_TAC_RADAR) ? SCREEN_MAIN_UI : SCREEN_TAC_RADAR;
        return true;
    }
    /* Hold KEY 0 for 1500ms: Open CW Morse RX/TX */
    if (key == KEY_0 && hold_ms >= 1500 && is_release) {
        gState.active_screen = SCREEN_CW_MORSE;
        return true;
    }
    /* Hold KEY 9 for 2000ms: Launch External SPI Flash Apps */
    if (key == KEY_9 && hold_ms >= 2000 && is_release && ExtFlash_HasInstalledApps()) {
        ExtFlash_LaunchAppManager();
        return true;
    }
    /* Short Press PTT2 / A/B: Toggle Active VFO */
    if (key == KEY_AB && hold_ms < 500 && is_release && gState.active_screen == SCREEN_MAIN_UI) {
        gState.active_vfo ^= 1;
        ApplyBandConfiguration(gState.current_band);
        return true;
    }
    return false;
}

__attribute__((used))
bool NalinFW_Entry_TxCheck(void)
{
    return !gState.tx_locked;
}
/* EOF */

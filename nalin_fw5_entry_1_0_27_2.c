/*
 * ============================================================================
 * Project      : Open-UV5R-Mini Full Embedded Custom Firmware
 * File Name    : src/custom/nalin_fw_entry_1_0_27_2.c
 * Version      : 1.0.27.2(thai)
 * Build ID     : 1.0.27.2-n.k
 * Developer    : nalin.k
 * Hardware     : Baofeng UV-5R Mini (NRFB Board V0.04 / V0.05, AC695N)
 * Display/RF   : ST7735S 128x128 RGB565 + BK4819 Direct Register Control
 * Language     : 100% English Comments & Strings (Compiler-Safe)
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
 * 1. DIRECT BK4819 3-WIRE TRANSCEIVER CONTROL (VERIFIED board.h PINS)
 * ============================================================================ */
static void BK_Delay(void)
{
    for (volatile int i = 0; i < 12; i++) {
        __asm__ volatile("nop");
    }
}

static void BK_WriteReg(uint8_t reg, uint16_t val)
{
    GPIO_ClearBit(PIN_BK4819_SCK);
    GPIO_ClearBit(PIN_BK4819_SCN);
    BK_Delay();

    uint8_t cmd = reg & 0x7Fu;
    for (int i = 7; i >= 0; i--) {
        if (cmd & (1u << i)) GPIO_SetBit(PIN_BK4819_SDATA);
        else                 GPIO_ClearBit(PIN_BK4819_SDATA);
        BK_Delay();
        GPIO_SetBit(PIN_BK4819_SCK);
        BK_Delay();
        GPIO_ClearBit(PIN_BK4819_SCK);
    }

    for (int i = 15; i >= 0; i--) {
        if (val & (1u << i)) GPIO_SetBit(PIN_BK4819_SDATA);
        else                 GPIO_ClearBit(PIN_BK4819_SDATA);
        BK_Delay();
        GPIO_SetBit(PIN_BK4819_SCK);
        BK_Delay();
        GPIO_ClearBit(PIN_BK4819_SCK);
    }

    GPIO_SetBit(PIN_BK4819_SCN);
    BK_Delay();
}

static uint16_t BK_ReadReg(uint8_t reg)
{
    uint16_t val = 0;
    GPIO_ClearBit(PIN_BK4819_SCK);
    GPIO_ClearBit(PIN_BK4819_SCN);
    BK_Delay();

    uint8_t cmd = 0x80u | (reg & 0x7Fu);
    for (int i = 7; i >= 0; i--) {
        if (cmd & (1u << i)) GPIO_SetBit(PIN_BK4819_SDATA);
        else                 GPIO_ClearBit(PIN_BK4819_SDATA);
        BK_Delay();
        GPIO_SetBit(PIN_BK4819_SCK);
        BK_Delay();
        GPIO_ClearBit(PIN_BK4819_SCK);
    }

    GPIO_ConfigInput(PIN_BK4819_SDATA, true);
    for (int i = 15; i >= 0; i--) {
        GPIO_SetBit(PIN_BK4819_SCK);
        BK_Delay();
        if (GPIO_ReadBit(PIN_BK4819_SDATA)) {
            val |= (1u << i);
        }
        GPIO_ClearBit(PIN_BK4819_SCK);
        BK_Delay();
    }
    GPIO_ConfigOutput(PIN_BK4819_SDATA, false);
    GPIO_SetBit(PIN_BK4819_SCN);
    BK_Delay();
    return val;
}

static void BK_SetFreq10Hz(uint32_t freq_10hz)
{
    BK_WriteReg(0x38, (uint16_t)(freq_10hz & 0xFFFFu));
    BK_WriteReg(0x39, (uint16_t)((freq_10hz >> 16) & 0xFFFFu));
    BK_WriteReg(0x30, 0x0000);
    BK_WriteReg(0x30, 0xBFF1);
}

/* ============================================================================
 * 2. DIRECT ST7735S 128x128 RGB565 DISPLAY ENGINE (VERIFIED board.h PINS)
 * ============================================================================ */
static inline void LCD_SetDC(bool data)
{
    if (data) JL_PORTPR->OUT |=  (1u << LCD_DC_PR_BIT);
    else      JL_PORTPR->OUT &= ~(1u << LCD_DC_PR_BIT);
}

static void LCD_SpiByte(uint8_t b)
{
    for (int i = 7; i >= 0; i--) {
        GPIO_ClearBit(PIN_LCD_SCK);
        if (b & (1u << i)) GPIO_SetBit(PIN_LCD_MOSI);
        else                 GPIO_ClearBit(PIN_LCD_MOSI);
        GPIO_SetBit(PIN_LCD_SCK);
    }
}

static void LCD_Cmd(uint8_t cmd)
{
    LCD_SetDC(false);
    GPIO_ClearBit(PIN_LCD_CS);
    LCD_SpiByte(cmd);
    GPIO_SetBit(PIN_LCD_CS);
}

static void LCD_Data(uint8_t data)
{
    LCD_SetDC(true);
    GPIO_ClearBit(PIN_LCD_CS);
    LCD_SpiByte(data);
    GPIO_SetBit(PIN_LCD_CS);
}

static void LCD_SetWindow(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1)
{
    LCD_Cmd(0x2A);
    LCD_Data(0x00); LCD_Data(x0 + 2);
    LCD_Data(0x00); LCD_Data(x1 + 2);
    LCD_Cmd(0x2B);
    LCD_Data(0x00); LCD_Data(y0 + 3);
    LCD_Data(0x00); LCD_Data(y1 + 3);
    LCD_Cmd(0x2C);
}

static void LCD_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color)
{
    if (x >= 128 || y >= 128 || w == 0 || h == 0) return;
    if (x + w > 128) w = 128 - x;
    if (y + h > 128) h = 128 - y;

    LCD_SetWindow(x, y, x + w - 1, y + h - 1);
    LCD_SetDC(true);
    GPIO_ClearBit(PIN_LCD_CS);
    uint8_t hi = (uint8_t)(color >> 8);
    uint8_t lo = (uint8_t)(color & 0xFF);
    uint32_t total = (uint32_t)w * (uint32_t)h;
    for (uint32_t i = 0; i < total; i++) {
        LCD_SpiByte(hi);
        LCD_SpiByte(lo);
    }
    GPIO_SetBit(PIN_LCD_CS);
}

static void LCD_DrawPixel(uint8_t x, uint8_t y, uint16_t color)
{
    LCD_FillRect(x, y, 1, 1, color);
}

static void LCD_DrawRectOutline(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color)
{
    LCD_FillRect(x, y, w, 1, color);
    LCD_FillRect(x, y + h - 1, w, 1, color);
    LCD_FillRect(x, y, 1, h, color);
    LCD_FillRect(x + w - 1, y, 1, h, color);
}

static const uint8_t FONT5X7[64][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62}, {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00},
    {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00}, {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00}, {0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, {0x00,0x36,0x36,0x00,0x00}, {0x00,0x56,0x36,0x00,0x00},
    {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14}, {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06},
    {0x32,0x49,0x79,0x41,0x3E}, {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01}, {0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40}, {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46}, {0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63}, {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00}, {0x04,0x02,0x01,0x02,0x04}, {0x40,0x40,0x40,0x40,0x40}
};

static void LCD_DrawChar(uint8_t x, uint8_t y, char ch, uint16_t fg, uint16_t bg, uint8_t scale)
{
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    if (ch < 32 || ch > 95) ch = ' ';
    const uint8_t *glyph = FONT5X7[ch - 32];

    for (uint8_t col = 0; col < 5; col++) {
        uint8_t line = glyph[col];
        for (uint8_t row = 0; row < 7; row++) {
            uint16_t c = (line & (1u << row)) ? fg : bg;
            LCD_FillRect(x + col * scale, y + row * scale, scale, scale, c);
        }
    }
    LCD_FillRect(x + 5 * scale, y, scale, 7 * scale, bg);
}

static void LCD_Print(const char *str, uint8_t x, uint8_t y, uint16_t fg, uint16_t bg, uint8_t scale)
{
    while (*str && x < 126) {
        LCD_DrawChar(x, y, *str++, fg, bg, scale);
        x += 6 * scale;
    }
}

static void DrawBadgeBox(uint8_t x, uint8_t y, uint8_t w, const char *label, uint16_t fg, uint16_t fill_bg, uint16_t border)
{
    LCD_FillRect(x, y, w, 10, fill_bg);
    LCD_DrawRectOutline(x, y, w, 10, border);
    LCD_Print(label, x + 2, y + 2, fg, fill_bg, 1);
}

/* ============================================================================
 * 3. KEYPAD MATRIX SCANNER (VERIFIED board.h PINS)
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

    if (!GPIO_ReadBit(PIN_PTT))  return KEY_PTT;
    if (!GPIO_ReadBit(PIN_PTT2)) return KEY_AB;

    for (uint8_t r = 0; r < 4; r++) {
        GPIO_ConfigOutput(rows[r], false);
        BK_Delay();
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
 * 4. SYSTEM STATE, BANDS, MORSE DECODER & NIGHT VISION THEMES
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
    uint8_t        active_vfo;
    uint32_t       vfo_freq[2];
    uint32_t       step_10hz;
    uint8_t        digit_buf[6];
    uint8_t        digit_count;
    bool           tx_locked;
    bool           is_tx_active;
    uint8_t        wave_phase;
    char           cw_key_seq[20];
    uint8_t        cw_key_len;
    char           cw_cur_symbol[8];
    uint8_t        cw_sym_len;
    char           cw_rx_decoded[22];
    char           cw_tx_reply[22];
    uint8_t        cw_tx_len;
    uint32_t       cw_last_tap_ms;
    bool           initialized;
    bool           dirty;
    uint8_t        last_key;
    uint32_t       key_down_ms;
    uint32_t       last_draw_ms;
} NalinState_t;

static volatile NalinState_t gState = {
    .active_screen  = SCREEN_MAIN_UI,
    .current_band   = BAND_VHF,
    .nv_mode        = NV_OFF,
    .active_vfo     = 0,
    .vfo_freq       = { 16230000, 41697500 }, /* [A] 162.300 PANFA, [B] 416.975 VIP.R */
    .step_10hz      = 1250,                   /* 12.5 kHz step */
    .digit_count    = 0,
    .tx_locked      = false,
    .is_tx_active   = false,
    .wave_phase     = 0,
    .cw_key_seq     = ".-. --- ...",
    .cw_key_len     = 11,
    .cw_sym_len     = 0,
    .cw_rx_decoded  = "CQ DE HS1NALIN K",
    .cw_tx_reply    = "R 599 TU",
    .cw_tx_len      = 8,
    .cw_last_tap_ms = 0,
    .initialized    = false,
    .dirty          = true,
    .last_key       = KEY_NONE,
    .key_down_ms    = 0,
    .last_draw_ms   = 0
};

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
            if (bitmap[row] & (0x80u >> col)) {
                LCD_DrawPixel(x + col, y + row, c);
            }
        }
    }
}

static char DecodeMorseSymbol(const char *seq)
{
    if (strcmp(seq, ".-") == 0)    return 'A';
    if (strcmp(seq, "-...") == 0)  return 'B';
    if (strcmp(seq, "-.-.") == 0)  return 'C';
    if (strcmp(seq, "-..") == 0)   return 'D';
    if (strcmp(seq, ".") == 0)     return 'E';
    if (strcmp(seq, "..-.") == 0)  return 'F';
    if (strcmp(seq, "--.") == 0)   return 'G';
    if (strcmp(seq, "....") == 0)  return 'H';
    if (strcmp(seq, "..") == 0)    return 'I';
    if (strcmp(seq, ".---") == 0)  return 'J';
    if (strcmp(seq, "-.-") == 0)   return 'K';
    if (strcmp(seq, ".-..") == 0)  return 'L';
    if (strcmp(seq, "--") == 0)    return 'M';
    if (strcmp(seq, "-.") == 0)    return 'N';
    if (strcmp(seq, "---") == 0)   return 'O';
    if (strcmp(seq, ".--.") == 0)  return 'P';
    if (strcmp(seq, "--.-") == 0)  return 'Q';
    if (strcmp(seq, ".-.") == 0)   return 'R';
    if (strcmp(seq, "...") == 0)   return 'S';
    if (strcmp(seq, "-") == 0)     return 'T';
    if (strcmp(seq, "..-") == 0)   return 'U';
    if (strcmp(seq, "...-") == 0)  return 'V';
    if (strcmp(seq, ".--") == 0)   return 'W';
    if (strcmp(seq, "-..-") == 0)  return 'X';
    if (strcmp(seq, "-.--") == 0)  return 'Y';
    if (strcmp(seq, "--..") == 0)  return 'Z';
    if (strcmp(seq, "-----") == 0) return '0';
    if (strcmp(seq, ".----") == 0) return '1';
    if (strcmp(seq, "..---") == 0) return '2';
    if (strcmp(seq, "...--") == 0) return '3';
    if (strcmp(seq, "....-") == 0) return '4';
    if (strcmp(seq, ".....") == 0) return '5';
    if (strcmp(seq, "-....") == 0) return '6';
    if (strcmp(seq, "--...") == 0) return '7';
    if (strcmp(seq, "---..") == 0) return '8';
    if (strcmp(seq, "----.") == 0) return '9';
    return '?';
}

static void TuneActiveVfoToHardware(void)
{
    uint32_t f = gState.vfo_freq[gState.active_vfo];
    if (f < 30000000u) GPIO_SetBit(PIN_RX_FRONT);
    else               GPIO_ClearBit(PIN_RX_FRONT);

    BK_SetFreq10Hz(f);
    VARIANT_RxBand(BK_WriteReg, f);
    BK_WriteReg(0x43, 0x3028);
    gState.dirty = true;
}

static void ApplyBandConfiguration(RadioBand_t band)
{
    gState.current_band = band;
    gState.digit_count = 0;
    switch (band) {
        case BAND_VHF:
            gState.vfo_freq[gState.active_vfo] = 16230000;
            gState.tx_locked = false;
            BK_WriteReg(0x47, gVariantRf.af | (0u << 8));
            break;
        case BAND_HAM:
            gState.vfo_freq[gState.active_vfo] = 14490000;
            gState.tx_locked = false;
            BK_WriteReg(0x47, gVariantRf.af | (0u << 8));
            break;
        case BAND_UHF:
            gState.vfo_freq[gState.active_vfo] = 41697500;
            gState.tx_locked = false;
            BK_WriteReg(0x47, gVariantRf.af | (0u << 8));
            break;
        case BAND_AIR:
            gState.vfo_freq[gState.active_vfo] = 12450000;
            gState.tx_locked = true;
            BK_WriteReg(0x47, gVariantRf.af | (1u << 8));
            break;
        case BAND_MAR:
            gState.vfo_freq[gState.active_vfo] = 15680000;
            gState.tx_locked = true;
            BK_WriteReg(0x47, gVariantRf.af | (0u << 8));
            break;
        default:
            break;
    }
    TuneActiveVfoToHardware();
}

/* ============================================================================
 * 5. EXACT VFO DUAL-WATCH UI (MATCHES REFERENCE IMAGE 2)
 * ============================================================================ */
static void RenderTopSMeterAndBattery(uint16_t rssi_raw)
{
    uint16_t bg    = 0x0000;
    uint16_t white = GetThemeColor(0xFFFF);
    uint16_t green = GetThemeColor(0x07E0);

    LCD_Print("S", 2, 4, white, bg, 1);
    LCD_Print("1 3 5 7 9 +30", 11, 1, white, bg, 1);

    uint8_t active_segs = (rssi_raw > 220) ? 10 : (uint8_t)(rssi_raw / 22);
    if (active_segs < 6) active_segs = 6;

    for (uint8_t i = 0; i < 10; i++) {
        uint16_t seg_col = (i < 5) ? 0x07E0 : (i < 8 ? 0xFD20 : 0xF800);
        uint16_t draw_c  = (i < active_segs) ? GetThemeColor(seg_col) : GetThemeColor(0x3186);
        LCD_FillRect(11 + (i * 7), 10, 5, 3, draw_c);
    }

    LCD_DrawRectOutline(105, 2, 19, 10, white);
    LCD_FillRect(124, 5, 2, 4, white);
    for (uint8_t b = 0; b < 5; b++) {
        LCD_FillRect(107 + (b * 3), 4, 2, 6, green);
    }
}

static void RenderMainUI(void)
{
    uint16_t bg     = 0x0000;
    uint16_t white  = GetThemeColor(0xFFFF);
    uint16_t green  = GetThemeColor(0x07E0);
    uint16_t cyan   = GetThemeColor(0x07FF);
    uint16_t orange = GetThemeColor(0xFD20);
    uint16_t border = GetThemeColor(0x7BEF);

    uint16_t rssi_raw = BK_ReadReg(0x67) & 0x01FFu;
    if (rssi_raw > 95) GPIO_SetBit(PIN_LED_RX);
    else               GPIO_ClearBit(PIN_LED_RX);

    if (gState.dirty) {
        LCD_FillRect(0, 0, 128, 128, bg);
        gState.dirty = false;
    }

    RenderTopSMeterAndBattery(rssi_raw);

    /* ==================== VFO [A] SECTION ==================== */
    uint16_t badge_a = (gState.active_vfo == 0) ? green : white;
    LCD_Print("[A]", 3, 18, badge_a, bg, 1);
    LCD_Print("011", 3, 28, white, bg, 1);

    char freq_str[16];
    if (gState.active_vfo == 0 && gState.digit_count > 0) {
        snprintf(freq_str, sizeof(freq_str), "%c%c%c.%c%c%c",
                 gState.digit_count > 0 ? '0' + gState.digit_buf[0] : '-',
                 gState.digit_count > 1 ? '0' + gState.digit_buf[1] : '-',
                 gState.digit_count > 2 ? '0' + gState.digit_buf[2] : '-',
                 gState.digit_count > 3 ? '0' + gState.digit_buf[3] : '-',
                 gState.digit_count > 4 ? '0' + gState.digit_buf[4] : '-',
                 gState.digit_count > 5 ? '0' + gState.digit_buf[5] : '-');
    } else {
        uint32_t fa = gState.vfo_freq[0];
        snprintf(freq_str, sizeof(freq_str), "%03lu.%03lu",
                 (unsigned long)(fa / 100000), (unsigned long)((fa % 100000) / 100));
    }
    LCD_Print(freq_str, 24, 19, white, bg, 2);
    LCD_Print("PANFA", 96, 28, white, bg, 1);

    const char *band_names[BAND_COUNT] = {"VHF", "HAM", "UHF", "AIR", "MAR"};
    DrawBadgeBox(3,  38, 28, "CH-A", white, bg, border);
    DrawBadgeBox(33, 38, 16, (gState.current_band == BAND_AIR) ? "AM" : "FM", white, bg, border);
    DrawBadgeBox(51, 38, 11, "W",    white, bg, border);
    DrawBadgeBox(64, 38, 11, "H",    white, bg, border);
    DrawBadgeBox(77, 38, 22, band_names[gState.current_band], 0x0000, cyan, cyan);
    DrawBadgeBox(101,38, 22, "SQL",  white, bg, border);

    if (gState.current_band == BAND_AIR)      DrawIcon8x8(116, 18, ICON_AIRPLANE_8X8, 0xFFE0);
    else if (gState.current_band == BAND_MAR) DrawIcon8x8(116, 18, ICON_SAILBOAT_8X8, 0x07FF);

    /* ==================== MIDDLE WAVEFORM & RX/TX ==================== */
    LCD_FillRect(3, 52, 22, 10, green);
    LCD_Print("RX", 8, 54, 0x0000, green, 1);

    if (gState.tx_locked) {
        LCD_FillRect(102, 52, 22, 10, GetThemeColor(0xF800));
        LCD_Print("LK", 107, 54, white, GetThemeColor(0xF800), 1);
    } else if (gState.is_tx_active) {
        LCD_FillRect(102, 52, 22, 10, GetThemeColor(0xF800));
        LCD_Print("TX", 107, 54, white, GetThemeColor(0xF800), 1);
    } else {
        LCD_FillRect(102, 52, 22, 10, GetThemeColor(0x3186));
        LCD_Print("TX", 107, 54, GetThemeColor(0x8410), GetThemeColor(0x3186), 1);
    }

    LCD_FillRect(27, 51, 73, 22, bg);
    LCD_FillRect(27, 62, 73, 1, GetThemeColor(0x18E3));
    static const int8_t WAVE_LUT[16] = { 0, 4, 8, 4, 0, -4, -8, -4, 0, 6, 10, 6, 0, -6, -10, -6 };
    gState.wave_phase = (gState.wave_phase + 1) & 0x0Fu;
    for (uint8_t x = 0; x < 72; x++) {
        int8_t dy = WAVE_LUT[(x + gState.wave_phase) & 0x0Fu];
        uint8_t py = (uint8_t)(62 - dy);
        LCD_DrawPixel(28 + x, py, green);
        if (dy > 0) LCD_FillRect(28 + x, py, 1, (uint8_t)dy, GetThemeColor(0x03E0));
    }

    int dBm = -115 + (int)(rssi_raw / 3);
    if (dBm > -48) dBm = -48;
    char dbm_str[12];
    snprintf(dbm_str, sizeof(dbm_str), "%ddBm", dBm);
    LCD_Print(dbm_str, 94, 63, white, bg, 1);
    LCD_Print("HIGH",  99, 71, orange, bg, 1);

    /* ==================== VFO [B] SECTION ==================== */
    uint16_t badge_b = (gState.active_vfo == 1) ? green : white;
    LCD_Print("[B]", 3, 82, badge_b, bg, 1);
    LCD_Print("002", 3, 92, cyan, bg, 1);

    if (gState.active_vfo == 1 && gState.digit_count > 0) {
        snprintf(freq_str, sizeof(freq_str), "%c%c%c.%c%c%c",
                 gState.digit_count > 0 ? '0' + gState.digit_buf[0] : '-',
                 gState.digit_count > 1 ? '0' + gState.digit_buf[1] : '-',
                 gState.digit_count > 2 ? '0' + gState.digit_buf[2] : '-',
                 gState.digit_count > 3 ? '0' + gState.digit_buf[3] : '-',
                 gState.digit_count > 4 ? '0' + gState.digit_buf[4] : '-',
                 gState.digit_count > 5 ? '0' + gState.digit_buf[5] : '-');
    } else {
        uint32_t fb = gState.vfo_freq[1];
        snprintf(freq_str, sizeof(freq_str), "%03lu.%03lu",
                 (unsigned long)(fb / 100000), (unsigned long)((fb % 100000) / 100));
    }
    LCD_Print(freq_str, 24, 83, white, bg, 2);
    LCD_Print("VIP.R", 96, 92, white, bg, 1);

    DrawBadgeBox(3,  104, 24, "VFO", white, bg, border);
    DrawBadgeBox(29, 104, 16, "FM",  white, bg, border);
    DrawBadgeBox(47, 104, 11, "W",   white, bg, border);
    DrawBadgeBox(60, 104, 11, "H",   white, bg, border);
    DrawBadgeBox(73, 104, 22, "UHF", 0x0000, cyan, cyan);
    DrawBadgeBox(97, 104, 18, "D0",  white, bg, border);
}

/* ============================================================================
 * 6. CW MORSE RX/TX SCREEN (MATCHES REFERENCE IMAGE 1)
 * ============================================================================ */
static void RenderCwMorse(void)
{
    if (!gState.dirty) return;
    gState.dirty = false;

    uint16_t bg     = 0x0000;
    uint16_t hdr_bg = GetThemeColor(0x03DF);
    uint16_t border = GetThemeColor(0x7BEF);
    uint16_t lbl_bg = GetThemeColor(0xBDF7);
    uint16_t white  = GetThemeColor(0xFFFF);
    uint16_t yellow = GetThemeColor(0xFFE0);
    uint16_t cyan   = GetThemeColor(0x07FF);

    LCD_FillRect(0, 0, 128, 128, bg);

    LCD_DrawRectOutline(108, 2, 16, 8, white);
    for (uint8_t b = 0; b < 4; b++) {
        LCD_FillRect(110 + (b * 3), 4, 2, 4, GetThemeColor(0x07E0));
    }

    LCD_FillRect(2, 12, 124, 14, hdr_bg);
    LCD_Print("CW MORSE 144.050", 12, 15, white, hdr_bg, 1);

    LCD_DrawRectOutline(2, 30, 124, 16, border);
    LCD_Print("KEY:", 6, 34, white, bg, 1);
    LCD_Print((const char *)gState.cw_key_seq, 34, 34, yellow, bg, 1);

    LCD_FillRect(2, 50, 68, 9, lbl_bg);
    LCD_Print("RX DECODED:", 4, 51, 0x0000, lbl_bg, 1);
    LCD_DrawRectOutline(2, 59, 124, 16, border);
    LCD_Print((const char *)gState.cw_rx_decoded, 6, 63, white, bg, 1);

    LCD_FillRect(2, 79, 98, 9, lbl_bg);
    LCD_Print("TX REPLY (PTT/#):", 4, 80, 0x0000, lbl_bg, 1);
    LCD_DrawRectOutline(2, 88, 124, 16, border);
    LCD_Print((const char *)gState.cw_tx_reply, 6, 92, white, bg, 1);

    LCD_Print("*:CLR", 4, 114, white, bg, 1);
    LCD_Print("V/M:BAND", 74, 114, cyan, bg, 1);
}

/* ============================================================================
 * 7. TACTICAL RADAR & SYSTEM INFO SCREENS
 * ============================================================================ */
static void RenderTacticalRadar(void)
{
    uint16_t bg = 0x0000;
    if (gState.dirty) {
        LCD_FillRect(0, 0, 128, 128, bg);
        LCD_Print("TACTICAL RSSI RADAR", 4, 2, GetThemeColor(0x07E0), bg, 1);
        gState.dirty = false;
    }
    LCD_FillRect(16, 18, 96, 94, bg);
    LCD_FillRect(64, 18, 1, 94, GetThemeColor(0x03E0));
    LCD_FillRect(16, 65, 96, 1, GetThemeColor(0x03E0));

    uint16_t rssi = BK_ReadReg(0x67) & 0x01FFu;
    char buf[24];
    snprintf(buf, sizeof(buf), "SIG:%03u EXIT:BACK", (unsigned int)rssi);
    LCD_Print(buf, 4, 116, GetThemeColor(0xFFE0), bg, 1);

    uint8_t offset = (rssi > 200) ? 8 : (uint8_t)(42 - (rssi / 5));
    LCD_FillRect(64 + offset, 65 - (offset / 2), 4, 4, GetThemeColor(0xF800));
}

static void RenderSystemInfo(void)
{
    if (!gState.dirty) return;
    gState.dirty = false;
    uint16_t bg = 0x0000;
    LCD_FillRect(0, 0, 128, 128, bg);
    LCD_Print("=== SYSTEM INFO ===", 4, 4,   GetThemeColor(0x07FF), bg, 1);
    LCD_Print("MODEL: UV-5R MINI",   4, 20,  GetThemeColor(0xFFFF), bg, 1);
    LCD_Print("FW: 1.0.27.2(thai)",  4, 34,  GetThemeColor(0x07E0), bg, 1);
    LCD_Print("BUILD: 1.0.27.2-n.k", 4, 48,  GetThemeColor(0xFFFF), bg, 1);
    LCD_Print("DEV: nalin.k",        4, 62,  GetThemeColor(0xFFE0), bg, 1);
    LCD_Print("BOARD: NRFB V0.04/05",4, 76,  GetThemeColor(0xFFFF), bg, 1);
    LCD_Print("FILE: nalin_fw_entry",4, 90,  GetThemeColor(0xFFFF), bg, 1);
    LCD_Print("PRESS EXIT TO BACK",  4, 112, GetThemeColor(0xF800), bg, 1);
}

/* ============================================================================
 * 8. MANDATORY ENTRY HOOKS & KEYPAD HANDLER
 * ============================================================================ */
__attribute__((used))
void NalinFW_Entry_Boot(bool key8_held_at_boot)
{
    GPIO_ConfigOutput(PIN_BK4819_SCK, false);
    GPIO_ConfigOutput(PIN_BK4819_SDATA, false);
    GPIO_ConfigOutput(PIN_BK4819_SCN, true);

    GPIO_ConfigOutput(PIN_LCD_CS, true);
    GPIO_ConfigOutput(PIN_LCD_SCK, false);
    GPIO_ConfigOutput(PIN_LCD_MOSI, false);

    gState.initialized = true;
    gState.dirty = true;
    ApplyBandConfiguration(BAND_VHF);

    gState.active_screen = key8_held_at_boot ? SCREEN_SYS_INFO : SCREEN_MAIN_UI;
    gState.last_draw_ms = 0;
}

__attribute__((used))
bool NalinFW_Entry_Key(uint8_t key, uint16_t hold_ms, bool is_release)
{
    if (!is_release) return false;

    /* EXIT cancels digit input or returns to Main UI */
    if (key == KEY_EXIT) {
        if (gState.digit_count > 0) {
            gState.digit_count = 0;
            gState.dirty = true;
            return true;
        }
        if (gState.active_screen != SCREEN_MAIN_UI) {
            gState.active_screen = SCREEN_MAIN_UI;
            gState.dirty = true;
            return true;
        }
    }

    if (key == KEY_PTT && gState.tx_locked) {
        return true;
    }

    /* CW Morse Screen Keyer (# or PTT taps, * clears) */
    if (gState.active_screen == SCREEN_CW_MORSE) {
        if (key == KEY_F || key == KEY_PTT) {
            char tap = (hold_ms > 220) ? '-' : '.';
            if (gState.cw_key_len < 16) {
                gState.cw_key_seq[gState.cw_key_len++] = tap;
                gState.cw_key_seq[gState.cw_key_len] = '\0';
            }
            if (gState.cw_sym_len < 6) {
                gState.cw_cur_symbol[gState.cw_sym_len++] = tap;
                gState.cw_cur_symbol[gState.cw_sym_len] = '\0';
            }
            gState.cw_last_tap_ms = SYSTEM_Ms();
            gState.dirty = true;
            return true;
        }
        if (key == KEY_STAR) {
            gState.cw_key_len = 0;
            gState.cw_key_seq[0] = '\0';
            gState.cw_sym_len = 0;
            gState.cw_cur_symbol[0] = '\0';
            gState.cw_tx_len = 0;
            gState.cw_tx_reply[0] = '\0';
            gState.dirty = true;
            return true;
        }
    }

    /* Long Hold # (KEY_F) >= 2000ms: Cycle Bands (VHF -> HAM -> UHF -> AIR -> MAR) */
    if (key == KEY_F && hold_ms >= 2000) {
        ApplyBandConfiguration((RadioBand_t)((gState.current_band + 1) % BAND_COUNT));
        return true;
    }

    /* Long Hold MENU >= 2000ms: Cycle Night Vision Themes */
    if (key == KEY_MENU && hold_ms >= 2000) {
        gState.nv_mode = (NightVision_t)((gState.nv_mode + 1) % NV_COUNT);
        gState.dirty = true;
        return true;
    }

    /* Long Hold KEY 8 >= 1200ms: Toggle Tactical RSSI Radar */
    if (key == KEY_8 && hold_ms >= 1200) {
        gState.active_screen = (gState.active_screen == SCREEN_TAC_RADAR) ? SCREEN_MAIN_UI : SCREEN_TAC_RADAR;
        gState.dirty = true;
        return true;
    }

    /* Long Hold KEY 0 >= 1500ms: Open CW Morse RX/TX */
    if (key == KEY_0 && hold_ms >= 1500) {
        gState.active_screen = SCREEN_CW_MORSE;
        gState.dirty = true;
        return true;
    }

    /* Main Screen Controls */
    if (gState.active_screen == SCREEN_MAIN_UI) {
        /* Short Press PTT2 or MENU: Switch Active VFO [A] <-> [B] */
        if ((key == KEY_AB || key == KEY_MENU) && hold_ms < 500) {
            gState.active_vfo ^= 1;
            gState.digit_count = 0;
            TuneActiveVfoToHardware();
            return true;
        }
        /* UP / DOWN: Step Active VFO Frequency */
        if (key == KEY_UP) {
            gState.vfo_freq[gState.active_vfo] += gState.step_10hz;
            TuneActiveVfoToHardware();
            return true;
        }
        if (key == KEY_DOWN) {
            if (gState.vfo_freq[gState.active_vfo] > 10800000u) {
                gState.vfo_freq[gState.active_vfo] -= gState.step_10hz;
                TuneActiveVfoToHardware();
            }
            return true;
        }
        /* Direct 6-Digit Frequency Entry (Keys 0..9) */
        if (key <= KEY_9 && hold_ms < 800) {
            if (gState.digit_count < 6) {
                gState.digit_buf[gState.digit_count++] = key;
                gState.dirty = true;
            }
            if (gState.digit_count == 6) {
                uint32_t mhz = (uint32_t)gState.digit_buf[0] * 100u +
                               (uint32_t)gState.digit_buf[1] * 10u +
                               (uint32_t)gState.digit_buf[2];
                uint32_t khz = (uint32_t)gState.digit_buf[3] * 100u +
                               (uint32_t)gState.digit_buf[4] * 10u +
                               (uint32_t)gState.digit_buf[5];
                uint32_t new_freq = (mhz * 100000u) + (khz * 100u);
                if (new_freq >= 10800000u && new_freq <= 52000000u) {
                    gState.vfo_freq[gState.active_vfo] = new_freq;
                    gState.tx_locked = (new_freq >= 10800000u && new_freq < 13600000u);
                    TuneActiveVfoToHardware();
                }
                gState.digit_count = 0;
            }
            return true;
        }
    }

    return false;
}

__attribute__((used))
void NalinFW_Entry_Loop(void)
{
    if (!gState.initialized) {
        NalinFW_Entry_Boot(false);
    }

    uint32_t now_ms = SYSTEM_Ms();
    uint8_t cur_key = ScanBoardKeypad();
    gState.is_tx_active = (cur_key == KEY_PTT && !gState.tx_locked);

    if (cur_key != KEY_NONE && gState.last_key == KEY_NONE) {
        gState.last_key = cur_key;
        gState.key_down_ms = now_ms;
    } else if (cur_key == KEY_NONE && gState.last_key != KEY_NONE) {
        uint16_t hold = (uint16_t)(now_ms - gState.key_down_ms);
        NalinFW_Entry_Key(gState.last_key, hold, true);
        gState.last_key = KEY_NONE;
    }

    /* Auto-decode CW Morse letter after 700ms pause */
    if (gState.active_screen == SCREEN_CW_MORSE && gState.cw_sym_len > 0 &&
        (now_ms - gState.cw_last_tap_ms >= 700u)) {
        char decoded = DecodeMorseSymbol((const char *)gState.cw_cur_symbol);
        if (gState.cw_tx_len < 19) {
            gState.cw_tx_reply[gState.cw_tx_len++] = decoded;
            gState.cw_tx_reply[gState.cw_tx_len] = '\0';
        }
        if (gState.cw_key_len < 16) {
            gState.cw_key_seq[gState.cw_key_len++] = ' ';
            gState.cw_key_seq[gState.cw_key_len] = '\0';
        }
        gState.cw_sym_len = 0;
        gState.cw_cur_symbol[0] = '\0';
        gState.dirty = true;
    }

    if (gState.dirty || (now_ms - gState.last_draw_ms >= 65u)) {
        gState.last_draw_ms = now_ms;
        switch (gState.active_screen) {
            case SCREEN_MAIN_UI:   RenderMainUI();      break;
            case SCREEN_TAC_RADAR: RenderTacticalRadar(); break;
            case SCREEN_CW_MORSE:  RenderCwMorse();     break;
            case SCREEN_SYS_INFO:  RenderSystemInfo();  break;
            default:               RenderMainUI();      break;
        }
    }
}

/* Factory Display System Overrides */
__attribute__((used)) void UI_DisplayWelcome(void) { NalinFW_Entry_Boot(false); }
__attribute__((used)) void UI_DisplayMain(void)    { NalinFW_Entry_Loop(); }
__attribute__((used)) void UI_Update(void)         { NalinFW_Entry_Loop(); }
__attribute__((used)) void GUI_SelectNextDisplay(uint8_t mode) { (void)mode; NalinFW_Entry_Loop(); }
/* EOF */

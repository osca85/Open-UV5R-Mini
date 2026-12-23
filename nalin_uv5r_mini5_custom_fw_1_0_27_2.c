/*
 * ============================================================================
 * Project File : src/main.c (nalin_uv5r_mini_custom_fw_1_0_27_2.c)
 * Version      : 1.0.27.2(thai)
 * Build ID     : 1.0.27.2-n.k
 * Developer    : nalin.k
 * Hardware     : Baofeng UV-5R Mini (NRFB Board V0.04 / V0.05, AC695N)
 * Features     : Enlarged RX/TX Wave + System Info (Key 8) + Always-On Downloader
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

__attribute__((weak)) void UPDATE_Init(void) {}
__attribute__((weak)) void UPDATE_Poll(void) {}
__attribute__((weak)) void UPDATE_EnterDownloadMode(void) {}
__attribute__((weak)) bool EXTAPP_LaunchSlot(uint8_t slot_id) { (void)slot_id; return false; }

/* ============================================================================
 * 1. DIRECT BK4819 3-WIRE TRANSCEIVER & FULL RF INITIALIZATION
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

static void BK_InitChip(void)
{
    GPIO_ConfigOutput(PIN_BK4819_SCK, false);
    GPIO_ConfigOutput(PIN_BK4819_SDATA, false);
    GPIO_ConfigOutput(PIN_BK4819_SCN, true);

    BK_WriteReg(0x00, 0x8000);
    SYSTEM_DelayMs(5);
    BK_WriteReg(0x00, 0x0000);
    BK_WriteReg(0x37, 0x1D0F);
    BK_WriteReg(0x13, 0x03BE);
    BK_WriteReg(0x10, 0x007A);
    BK_WriteReg(0x11, 0x27B9);
    BK_WriteReg(0x12, 0x037B);
    BK_WriteReg(0x14, 0x0019);
    BK_WriteReg(0x1A, 0x9000);
    BK_WriteReg(0x1F, 0xA654);
    BK_WriteReg(0x3F, 0x0000);
    BK_WriteReg(0x48, 0xB3A8);
    BK_WriteReg(0x7D, 0xE94F);
    BK_WriteReg(0x30, 0xBFF1);
}

static void BK_SetFreq10Hz(uint32_t freq_10hz)
{
    BK_WriteReg(0x38, (uint16_t)(freq_10hz & 0xFFFFu));
    BK_WriteReg(0x39, (uint16_t)((freq_10hz >> 16) & 0xFFFFu));
    BK_WriteReg(0x30, 0x0000);
    BK_WriteReg(0x30, 0xBFF1);
}

/* ============================================================================
 * 2. DIRECT ST7735S 128x128 RGB565 DISPLAY ENGINE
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

static void LCD_InitHardware(void)
{
    GPIO_ConfigOutput(PIN_LCD_CS, true);
    GPIO_ConfigOutput(PIN_LCD_SCK, false);
    GPIO_ConfigOutput(PIN_LCD_MOSI, false);
    GPIO_ConfigOutput(PIN_LCD_RST, true);
    GPIO_ConfigOutput(PIN_LCD_BACKLIGHT, true);

    GPIO_ClearBit(PIN_LCD_RST);
    SYSTEM_DelayMs(15);
    GPIO_SetBit(PIN_LCD_RST);
    SYSTEM_DelayMs(25);

    LCD_Cmd(0x01);
    SYSTEM_DelayMs(25);
    LCD_Cmd(0x11);
    SYSTEM_DelayMs(25);

    LCD_Cmd(0x3A);
    LCD_Data(0x05);

    LCD_Cmd(0x36);
    LCD_Data(0xC8);

    LCD_Cmd(0x29);
    SYSTEM_DelayMs(10);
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

static void DrawStatusPill(uint8_t x, uint8_t y, uint8_t w, const char *label, uint16_t fg, uint16_t fill_bg, uint16_t border)
{
    LCD_FillRect(x, y, w, 10, fill_bg);
    LCD_DrawRectOutline(x, y, w, 10, border);
    LCD_Print(label, x + 2, y + 2, fg, fill_bg, 1);
}

/* ============================================================================
 * 3. KEYPAD MATRIX SCANNER (DUAL-ORIENTATION KEY 8 CHECK)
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

static bool CheckBootKey8Held(void)
{
    /* Check both standard matrix orientation and transposed orientation for Key 8 */
    GPIO_ConfigOutput(PIN_KEY_ROW2, false);
    GPIO_ConfigInput(PIN_KEY_COL1, true);
    SYSTEM_DelayMs(3);
    bool p1 = !GPIO_ReadBit(PIN_KEY_COL1);
    GPIO_ConfigInput(PIN_KEY_ROW2, true);

    GPIO_ConfigOutput(PIN_KEY_ROW1, false);
    GPIO_ConfigInput(PIN_KEY_COL2, true);
    SYSTEM_DelayMs(3);
    bool p2 = !GPIO_ReadBit(PIN_KEY_COL2);
    GPIO_ConfigInput(PIN_KEY_ROW1, true);

    return (p1 || p2);
}

/* ============================================================================
 * 4. ALWAYS-ON K1 CABLE FIRMWARE & EXTERNAL APP DOWNLOADER
 * ============================================================================ */
#define EXT_APP_BASE_ADDR   0x01E52000u
#define EXT_APP_MAGIC       0x4E414C49u

typedef struct {
    uint32_t magic;
    char     app_name[12];
    uint32_t entry_offset;
    uint32_t code_size;
} ExtAppHeader_t;

static bool HasExternalAppInstalled(void)
{
    const ExtAppHeader_t *hdr = (const ExtAppHeader_t *)EXT_APP_BASE_ADDR;
    return (hdr->magic == EXT_APP_MAGIC && hdr->code_size > 0 && hdr->code_size < 0x40000u);
}

static void RunExternalAppSlot0(void)
{
    if (EXTAPP_LaunchSlot(0)) return;
    if (HasExternalAppInstalled()) {
        const ExtAppHeader_t *hdr = (const ExtAppHeader_t *)EXT_APP_BASE_ADDR;
        typedef void (*AppEntryFn)(void);
        AppEntryFn entry = (AppEntryFn)(EXT_APP_BASE_ADDR + hdr->entry_offset);
        entry();
    }
}

/* ============================================================================
 * 5. SYSTEM STATE & SCREENS
 * ============================================================================ */
typedef enum {
    SCREEN_MAIN_UI = 0,
    SCREEN_TAC_RADAR,
    SCREEN_CW_MORSE,
    SCREEN_SYS_INFO,
    SCREEN_DOWNLOADER,
    SCREEN_MENU_LIST
} CustomScreen_t;

typedef enum {
    BAND_VHF = 0,
    BAND_HAM,
    BAND_UHF,
    BAND_AIR,
    BAND_MAR,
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
    uint32_t       stby_freq[2];
    uint32_t       step_10hz;
    uint8_t        digit_buf[6];
    uint8_t        digit_count;
    bool           tx_locked;
    bool           is_tx_active;
    uint8_t        flow_phase;
    uint8_t        held_key_live;
    char           cw_key_seq[20];
    uint8_t        cw_key_len;
    char           cw_cur_symbol[8];
    uint8_t        cw_sym_len;
    char           cw_rx_decoded[22];
    char           cw_tx_reply[22];
    uint8_t        cw_tx_len;
    uint32_t       cw_last_tap_ms;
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
    .stby_freq      = { 16230000, 41697500 },
    .step_10hz      = 1250,
    .digit_count    = 0,
    .tx_locked      = false,
    .is_tx_active   = false,
    .flow_phase     = 0,
    .held_key_live  = KEY_NONE,
    .cw_key_seq     = ".-. --- ...",
    .cw_key_len     = 11,
    .cw_sym_len     = 0,
    .cw_rx_decoded  = "CQ DE HS1NALIN K",
    .cw_tx_reply    = "R 599 TU",
    .cw_tx_len      = 8,
    .cw_last_tap_ms = 0,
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
    uint32_t f = gState.stby_freq[gState.active_vfo];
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
            gState.stby_freq[gState.active_vfo] = 16230000;
            gState.tx_locked = false;
            BK_WriteReg(0x47, gVariantRf.af | (0u << 8));
            break;
        case BAND_HAM:
            gState.stby_freq[gState.active_vfo] = 14490000;
            gState.tx_locked = false;
            BK_WriteReg(0x47, gVariantRf.af | (0u << 8));
            break;
        case BAND_UHF:
            gState.stby_freq[gState.active_vfo] = 41697500;
            gState.tx_locked = false;
            BK_WriteReg(0x47, gVariantRf.af | (0u << 8));
            break;
        case BAND_AIR:
            gState.stby_freq[gState.active_vfo] = 12450000;
            gState.tx_locked = true;
            BK_WriteReg(0x47, gVariantRf.af | (1u << 8));
            break;
        case BAND_MAR:
            gState.stby_freq[gState.active_vfo] = 15680000;
            gState.tx_locked = true;
            BK_WriteReg(0x47, gVariantRf.af | (0u << 8));
            break;
        default:
            break;
    }
    TuneActiveVfoToHardware();
}

/* ============================================================================
 * 6. SCREEN RENDERING ENGINE
 * ============================================================================ */
static uint16_t GetWaveZoneColor(uint8_t x_pos, uint8_t width, bool is_tx)
{
    if (gState.nv_mode != NV_OFF) return GetThemeColor(0xFFFF);
    if (!is_tx) {
        if (x_pos < (width / 3))     return 0x07E0;
        if (x_pos < (width * 2) / 3) return 0xFFE0;
        return 0x07FF;
    } else {
        if (x_pos < (width / 3))     return 0xFFE0;
        if (x_pos < (width * 2) / 3) return 0xFD20;
        return 0xF800;
    }
}

static void RenderMissionFunctionBar(void)
{
    uint16_t bg      = 0x0000;
    uint16_t idle_bd = GetThemeColor(0x5AEB);
    uint16_t idle_fg = GetThemeColor(0x07FF);
    uint16_t yellow  = GetThemeColor(0xFFE0);
    uint16_t green   = GetThemeColor(0x07E0);
    uint16_t orange  = GetThemeColor(0xFD20);

    bool band_active = (gState.held_key_live == KEY_F) || (gState.current_band != BAND_VHF);
    DrawStatusPill(1, 114, 30, "#:BAND",
                   band_active ? 0x0000 : idle_fg,
                   band_active ? yellow : bg,
                   band_active ? yellow : idle_bd);

    bool cw_active = (gState.held_key_live == KEY_0) || (gState.active_screen == SCREEN_CW_MORSE);
    DrawStatusPill(33, 114, 28, "0:CW",
                   cw_active ? 0x0000 : idle_fg,
                   cw_active ? green  : bg,
                   cw_active ? green  : idle_bd);

    bool info_active = (gState.held_key_live == KEY_8) || (gState.active_screen == SCREEN_SYS_INFO);
    DrawStatusPill(63, 114, 30, "8:INF",
                   info_active ? 0x0000 : idle_fg,
                   info_active ? orange : bg,
                   info_active ? orange : idle_bd);

    bool dl_active = (gState.held_key_live == KEY_STAR) || (gState.active_screen == SCREEN_DOWNLOADER);
    DrawStatusPill(95, 114, 32, "*:DL",
                   dl_active ? 0x0000 : idle_fg,
                   dl_active ? green  : bg,
                   dl_active ? green  : idle_bd);
}

static void RenderMainUI(void)
{
    uint16_t bg      = 0x0000;
    uint16_t white   = GetThemeColor(0xFFFF);
    uint16_t yellow  = GetThemeColor(0xFFE0);
    uint16_t cyan    = GetThemeColor(0x07FF);
    uint16_t green   = GetThemeColor(0x07E0);
    uint16_t orange  = GetThemeColor(0xFD20);
    uint16_t red     = GetThemeColor(0xF800);
    uint16_t border  = GetThemeColor(0x7BEF);
    uint16_t box_bg  = GetThemeColor(0x0841);

    uint16_t rssi_raw = BK_ReadReg(0x67) & 0x01FFu;
    if (rssi_raw > 95) GPIO_SetBit(PIN_LED_RX);
    else               GPIO_ClearBit(PIN_LED_RX);

    if (gState.dirty) {
        LCD_FillRect(0, 0, 128, 128, bg);
        gState.dirty = false;
    }

    /* 1. TOP BAR: S-METER & BATTERY (UNCHANGED) */
    LCD_Print("S", 2, 4, white, bg, 1);
    LCD_Print("1 3 5 7 9 +30", 11, 1, white, bg, 1);

    uint8_t active_segs = (rssi_raw > 220) ? 10 : (uint8_t)(rssi_raw / 22);
    if (active_segs < 6) active_segs = 6;
    for (uint8_t i = 0; i < 10; i++) {
        uint16_t seg_col = (i < 5) ? 0x07E0 : (i < 8 ? 0xFD20 : 0xF800);
        uint16_t draw_c  = (i < active_segs) ? GetThemeColor(seg_col) : GetThemeColor(0x3186);
        LCD_FillRect(11 + (i * 8), 9, 6, 4, draw_c);
    }

    LCD_DrawRectOutline(104, 2, 20, 10, white);
    LCD_FillRect(124, 5, 2, 4, white);
    for (uint8_t b = 0; b < 5; b++) {
        LCD_FillRect(106 + (b * 3), 4, 2, 6, green);
    }

    /* 2. UPPER ROW: STANDBY A (UNCHANGED) */
    char fbuf[20];
    const char *band_names[BAND_COUNT] = {"VHF", "HAM", "UHF", "AIR", "MAR"};
    uint16_t col_a = (gState.active_vfo == 0) ? yellow : cyan;

    if (gState.active_vfo == 0 && gState.digit_count > 0) {
        snprintf(fbuf, sizeof(fbuf), "%c%c%c.%c%c%c",
                 gState.digit_count > 0 ? '0' + gState.digit_buf[0] : '-',
                 gState.digit_count > 1 ? '0' + gState.digit_buf[1] : '-',
                 gState.digit_count > 2 ? '0' + gState.digit_buf[2] : '-',
                 gState.digit_count > 3 ? '0' + gState.digit_buf[3] : '-',
                 gState.digit_count > 4 ? '0' + gState.digit_buf[4] : '-',
                 gState.digit_count > 5 ? '0' + gState.digit_buf[5] : '-');
    } else {
        uint32_t fa = gState.stby_freq[0];
        snprintf(fbuf, sizeof(fbuf), "%03lu.%03lu",
                 (unsigned long)(fa / 100000), (unsigned long)((fa % 100000) / 100));
    }

    LCD_Print("[A] STBY-A", 2, 16, col_a, bg, 1);
    LCD_Print(fbuf, 66, 16, white, bg, 1);
    LCD_Print("PANFA", 110, 16, white, bg, 1);

    DrawStatusPill(2,  28, 24, (gState.active_vfo == 0) ? "ACTV" : "STBY", 0x0000, col_a, col_a);
    DrawStatusPill(28, 28, 22, band_names[gState.current_band], 0x0000, cyan, cyan);
    DrawStatusPill(52, 28, 16, (gState.current_band == BAND_AIR) ? "AM" : "FM", white, bg, border);
    DrawStatusPill(70, 28, 22, "SQL", white, bg, border);
    DrawStatusPill(94, 28, 32, (gState.nv_mode != NV_OFF) ? "NV-ON" : "DL-ON", green, bg, border);

    /* 3. CENTER PANEL: EXPANDED RX IN / TX OUT SIGNAL CHANNEL ONLY */
    uint16_t frame_col = gState.tx_locked ? red : (gState.is_tx_active ? red : green);
    LCD_FillRect(1, 40, 126, 40, box_bg);
    LCD_DrawRectOutline(1, 40, 126, 40, frame_col);

    gState.flow_phase = (gState.flow_phase + 2) & 0x0Fu;

    if (gState.tx_locked) {
        LCD_FillRect(4, 42, 44, 9, red);
        LCD_Print("RX-LOCK", 6, 43, white, red, 1);
        LCD_Print("NO TX", 92, 43, red, box_bg, 1);
    } else if (gState.is_tx_active) {
        LCD_FillRect(4, 42, 42, 9, red);
        LCD_Print("TX OUT", 6, 43, white, red, 1);
        LCD_Print("HI-PWR", 88, 43, orange, box_bg, 1);
    } else {
        LCD_FillRect(4, 42, 36, 9, green);
        LCD_Print("RX IN", 6, 43, 0x0000, green, 1);
        int dBm = -115 + (int)(rssi_raw / 3);
        if (dBm > -48) dBm = -48;
        char dbm_str[12];
        snprintf(dbm_str, sizeof(dbm_str), "%ddBm", dBm);
        LCD_Print(dbm_str, 88, 43, cyan, box_bg, 1);
    }

    if (gState.current_band == BAND_AIR)      DrawIcon8x8(60, 42, ICON_AIRPLANE_8X8, 0xFFE0);
    else if (gState.current_band == BAND_MAR) DrawIcon8x8(60, 42, ICON_SAILBOAT_8X8, 0x07FF);

    const uint8_t center_y = 65;
    const uint8_t wave_w   = 120;
    LCD_FillRect(4, center_y, wave_w, 1, GetThemeColor(0x2104));

    static const int8_t SINE_16[16] = { 0, 5, 9, 11, 12, 11, 9, 5, 0, -5, -9, -11, -12, -11, -9, -5 };
    uint8_t amp_scale = 4;
    if (gState.is_tx_active) {
        amp_scale = 12;
    } else if (rssi_raw > 70) {
        amp_scale = (uint8_t)((rssi_raw - 50) / 13);
        if (amp_scale > 12) amp_scale = 12;
        if (amp_scale < 5)  amp_scale = 5;
    }

    uint8_t prev_y = center_y;
    for (uint8_t x = 0; x < wave_w; x++) {
        uint8_t idx = gState.is_tx_active
                    ? (uint8_t)((x + gState.flow_phase) & 0x0Fu)
                    : (uint8_t)((x - gState.flow_phase) & 0x0Fu);
        int16_t dy = (int16_t)((SINE_16[idx] * (int16_t)amp_scale) / 12);
        uint8_t cur_y = (uint8_t)(center_y - dy);
        uint16_t zone_col = GetWaveZoneColor(x, wave_w, gState.is_tx_active);

        LCD_DrawPixel(4 + x, cur_y - 1, zone_col);
        LCD_DrawPixel(4 + x, cur_y,     zone_col);
        LCD_DrawPixel(4 + x, cur_y + 1, zone_col);
        LCD_DrawPixel(4 + x, cur_y + 2, zone_col);
        if (x > 0) {
            uint8_t y_min = (cur_y < prev_y) ? cur_y : prev_y;
            uint8_t y_max = (cur_y > prev_y) ? cur_y : prev_y;
            for (uint8_t y = y_min; y <= y_max; y++) {
                LCD_DrawPixel(4 + x, y, zone_col);
            }
        }
        prev_y = cur_y;
    }

    /* 4. LOWER ROW: STANDBY B (UNCHANGED) */
    uint16_t col_b = (gState.active_vfo == 1) ? yellow : cyan;
    if (gState.active_vfo == 1 && gState.digit_count > 0) {
        snprintf(fbuf, sizeof(fbuf), "%c%c%c.%c%c%c",
                 gState.digit_count > 0 ? '0' + gState.digit_buf[0] : '-',
                 gState.digit_count > 1 ? '0' + gState.digit_buf[1] : '-',
                 gState.digit_count > 2 ? '0' + gState.digit_buf[2] : '-',
                 gState.digit_count > 3 ? '0' + gState.digit_buf[3] : '-',
                 gState.digit_count > 4 ? '0' + gState.digit_buf[4] : '-',
                 gState.digit_count > 5 ? '0' + gState.digit_buf[5] : '-');
    } else {
        uint32_t fb = gState.stby_freq[1];
        snprintf(fbuf, sizeof(fbuf), "%03lu.%03lu",
                 (unsigned long)(fb / 100000), (unsigned long)((fb % 100000) / 100));
    }

    LCD_Print("[B] STBY-B", 2, 82, col_b, bg, 1);
    LCD_Print(fbuf, 66, 82, white, bg, 1);
    LCD_Print("VIP.R", 110, 82, white, bg, 1);

    DrawStatusPill(2,  94, 24, (gState.active_vfo == 1) ? "ACTV" : "STBY", 0x0000, col_b, col_b);
    DrawStatusPill(28, 94, 22, "UHF", white, bg, border);
    DrawStatusPill(52, 94, 16, "FM",  white, bg, border);
    DrawStatusPill(70, 94, 11, "H",   white, bg, border);
    DrawStatusPill(83, 94, 43, HasExternalAppInstalled() ? "APP-OK" : "MON-B", cyan, bg, border);

    /* 5. BOTTOM INTERACTIVE MISSION FUNCTION BAR (UNCHANGED) */
    RenderMissionFunctionBar();
}

static void RenderSystemInfo(void)
{
    if (!gState.dirty) return;
    gState.dirty = false;
    uint16_t bg     = 0x0000;
    uint16_t cyan   = GetThemeColor(0x07FF);
    uint16_t green  = GetThemeColor(0x07E0);
    uint16_t yellow = GetThemeColor(0xFFE0);
    uint16_t white  = GetThemeColor(0xFFFF);

    LCD_FillRect(0, 0, 128, 128, bg);
    LCD_FillRect(2, 2, 124, 14, cyan);
    LCD_Print("=== SYSTEM INFO ===", 6, 5, 0x0000, cyan, 1);

    LCD_Print("MODEL: UV-5R MINI",    4, 22,  white, bg, 1);
    LCD_Print("FW: 1.0.27.2(thai)",   4, 36,  green, bg, 1);
    LCD_Print("BUILD: 1.0.27.2-n.k",  4, 50,  white, bg, 1);
    LCD_Print("DEV: nalin.k",         4, 64,  yellow, bg, 1);
    LCD_Print("BOARD: NRFB V0.04/05", 4, 78,  white, bg, 1);
    LCD_Print("DOWNLOADER: ALWAYS ON",4, 92,  cyan, bg, 1);
    DrawStatusPill(24, 112, 80, "EXIT:RETURN", 0x0000, GetThemeColor(0xF800), GetThemeColor(0xF800));
}

static void RenderMenuList(void)
{
    if (!gState.dirty) return;
    gState.dirty = false;
    uint16_t bg     = 0x0000;
    uint16_t cyan   = GetThemeColor(0x07FF);
    uint16_t green  = GetThemeColor(0x07E0);
    uint16_t yellow = GetThemeColor(0xFFE0);
    uint16_t white  = GetThemeColor(0xFFFF);

    LCD_FillRect(0, 0, 128, 128, bg);
    LCD_FillRect(2, 2, 124, 14, yellow);
    LCD_Print("MISSION FUNCTION MENU", 2, 5, 0x0000, yellow, 1);

    LCD_Print("[1] SYSTEM INFO",     6, 24, cyan, bg, 1);
    LCD_Print("[2] CW MORSE RX/TX",  6, 40, green, bg, 1);
    LCD_Print("[3] TACTICAL RADAR",   6, 56, yellow, bg, 1);
    LCD_Print("[4] FW/APP DOWNLOAD",  6, 72, white, bg, 1);
    LCD_Print("[5] NIGHT VISION",     6, 88, green, bg, 1);
    DrawStatusPill(24, 112, 80, "EXIT:RETURN", 0x0000, GetThemeColor(0xF800), GetThemeColor(0xF800));
}

static void RenderDownloaderScreen(void)
{
    uint16_t bg     = 0x0000;
    uint16_t cyan   = GetThemeColor(0x07FF);
    uint16_t green  = GetThemeColor(0x07E0);
    uint16_t yellow = GetThemeColor(0xFFE0);
    uint16_t white  = GetThemeColor(0xFFFF);

    if (gState.dirty) {
        LCD_FillRect(0, 0, 128, 128, bg);
        gState.dirty = false;
    }

    LCD_FillRect(2, 2, 124, 14, cyan);
    LCD_Print("FW & APP DOWNLOADER", 6, 5, 0x0000, cyan, 1);

    LCD_Print("K1 PORT: LISTENING", 4, 24, green, bg, 1);
    LCD_Print("READY FOR .UFW / APP", 4, 38, white, bg, 1);

    if (HasExternalAppInstalled()) {
        const ExtAppHeader_t *hdr = (const ExtAppHeader_t *)EXT_APP_BASE_ADDR;
        LCD_Print("EXT APP FOUND:", 4, 56, yellow, bg, 1);
        LCD_Print(hdr->app_name, 4, 68, green, bg, 1);
        DrawStatusPill(4, 84, 72, "9:RUN APP", 0x0000, green, green);
    } else {
        LCD_Print("EXT FLASH: 0x01E52000", 4, 56, white, bg, 1);
        LCD_Print("NO ADD-ON APP LOADED", 4, 68, yellow, bg, 1);
    }

    DrawStatusPill(24, 110, 80, "EXIT:RETURN", 0x0000, GetThemeColor(0xF800), GetThemeColor(0xF800));
}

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

    DrawStatusPill(2,  112, 36, "*:CLR", white, bg, border);
    DrawStatusPill(68, 112, 58, "EXIT:MAIN", 0x0000, cyan, cyan);
}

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
    snprintf(buf, sizeof(buf), "SIG:%03u", (unsigned int)rssi);
    LCD_Print(buf, 4, 116, GetThemeColor(0xFFE0), bg, 1);
    DrawStatusPill(68, 114, 58, "EXIT:MAIN", 0x0000, GetThemeColor(0xFD20), GetThemeColor(0xFD20));

    uint8_t offset = (rssi > 200) ? 8 : (uint8_t)(42 - (rssi / 5));
    LCD_FillRect(64 + offset, 65 - (offset / 2), 4, 4, GetThemeColor(0xF800));
}

/* ============================================================================
 * 7. KEYPAD HANDLER (DIRECT SYSTEM INFO ON KEY 8 HOLD + MENU LIST)
 * ============================================================================ */
static void NalinFW_ProcessKey(uint8_t key, uint16_t hold_ms)
{
    if (key == KEY_EXIT) {
        if (gState.digit_count > 0) {
            gState.digit_count = 0;
            gState.dirty = true;
            return;
        }
        if (gState.active_screen != SCREEN_MAIN_UI) {
            gState.active_screen = SCREEN_MAIN_UI;
            gState.dirty = true;
            return;
        }
    }

    /* Menu List Direct Selection */
    if (gState.active_screen == SCREEN_MENU_LIST) {
        if (key == KEY_1) { gState.active_screen = SCREEN_SYS_INFO;   gState.dirty = true; return; }
        if (key == KEY_2) { gState.active_screen = SCREEN_CW_MORSE;   gState.dirty = true; return; }
        if (key == KEY_3) { gState.active_screen = SCREEN_TAC_RADAR;  gState.dirty = true; return; }
        if (key == KEY_4) { gState.active_screen = SCREEN_DOWNLOADER; gState.dirty = true; return; }
        if (key == KEY_5) {
            gState.nv_mode = (NightVision_t)((gState.nv_mode + 1) % NV_COUNT);
            gState.active_screen = SCREEN_MAIN_UI;
            gState.dirty = true;
            return;
        }
    }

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
            return;
        }
        if (key == KEY_STAR) {
            gState.cw_key_len = 0;
            gState.cw_key_seq[0] = '\0';
            gState.cw_sym_len = 0;
            gState.cw_cur_symbol[0] = '\0';
            gState.cw_tx_len = 0;
            gState.cw_tx_reply[0] =

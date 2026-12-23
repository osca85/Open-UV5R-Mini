#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#define FW_MODEL        "UV-5R MINI"
#define FW_HW_VER       "V0.04 / V0.05"
#define FW_RF_LCD       "BK4819 128x128"
#define FW_DEV          "nalin.k"
#define FW_VERSION      "1.0.27.2(thai)"
#define FW_BUILD        "1.0.27.2-n.k"
#define FW_RXLOCK_INFO  "PRC/AIR/MAR"

#define UART_BAUDRATE       115200
#define FLASH_APP_BASE_ADDR 0x08004000U
#define FLASH_MAX_SIZE      0x0003C000U
#define FLASH_SECTOR_SIZE   1024U
#define PKT_SYNC_1          0x55
#define PKT_SYNC_2          0xAA
#define CMD_PING            0x01
#define CMD_ERASE           0x02
#define CMD_WRITE_BLOCK     0x03
#define CMD_VERIFY_REBOOT   0x04
#define RESP_ACK            0x06
#define RESP_NAK            0x15

#define BK4819_REG_CTRL_00  0x00
#define BK4819_REG_PA_GAIN  0x36
#define BK4819_REG_FREQ_LO  0x38
#define BK4819_REG_FREQ_HI  0x39
#define BK4819_REG_AF_CTRL  0x47
#define BK4819_REG_TONE_1   0x71
#define BK4819_REG_RSSI     0x67

#define LCD_WIDTH           128
#define LCD_HEIGHT          128

typedef enum {
    SCREEN_MAIN_DUAL = 0,
    SCREEN_CW_MORSE,
    SCREEN_TACTICAL_RADAR,
    SCREEN_SYSTEM_INFO,
    SCREEN_FW_UPLOADER
} ScreenMode_t;

typedef enum {
    THEME_NORMAL = 0,
    THEME_PHOS_GREEN,
    THEME_TAC_RED,
    THEME_AMBER
} NightTheme_t;

typedef enum {
    BAND_VHF = 0,
    BAND_HAM,
    BAND_UHF,
    BAND_AIR,
    BAND_PRC,
    BAND_MAR
} BandType_t;

typedef enum {
    KEY_NONE = 0,
    KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9,
    KEY_MENU, KEY_UP, KEY_DOWN, KEY_EXIT, KEY_STAR, KEY_HASH, KEY_PTT
} KeyCode_t;

typedef struct {
    uint32_t   freq_hz;
    uint16_t   ch_num;
    char       name[9];
    bool       is_ch_mode;
    bool       is_wide;
    bool       high_power;
    uint8_t    sql_level;
    BandType_t band;
    bool       rx_locked;
} VFO_Channel_t;

typedef struct {
    ScreenMode_t  current_screen;
    NightTheme_t  theme;
    uint8_t       active_vfo;
    uint8_t       scan_vfo;
    VFO_Channel_t vfo[2];
    bool          dual_watch;
    bool          is_tx;
    bool          is_rx;
    bool          audio_unmuted;
    int16_t       rssi_dbm;
    uint8_t       s_meter;
    float         bat_voltage;
    uint8_t       bat_percent;
    uint8_t       total_channels;

    uint32_t      cw_freq_hz;
    char          cw_key_buf[16];
    char          cw_rx_text[24];
    char          cw_tx_text[24];
    uint32_t      ptt_press_time;
    uint32_t      cw_last_release_time;

    uint16_t      radar_angle;
    uint16_t      target_bearing;
    int16_t       peak_rssi_dbm;

    uint32_t      fw_bytes_written;
    uint32_t      fw_total_size;
    uint8_t       fw_progress_pct;
    char          fw_status_msg[24];
    bool          fw_crc_ok;
} RadioState_t;

static RadioState_t g_radio;
static uint16_t g_lcd_fb[LCD_WIDTH * LCD_HEIGHT];

/* 8x8 Mini Airplane Icon for Airband */
static const uint8_t ICON_AIRPLANE_8X8[8] = {
    0x18, /* ...XX... */
    0x18, /* ...XX... */
    0x3C, /* ..XXXX.. */
    0xFF, /* XXXXXXXX */
    0xFF, /* XXXXXXXX */
    0x18, /* ...XX... */
    0x3C, /* ..XXXX.. */
    0x7E  /* .XXXXXX. */
};

/* 8x8 Mini Sailboat / Ship Icon for Marine Band */
static const uint8_t ICON_MARINE_8X8[8] = {
    0x10, /* ...X.... */
    0x18, /* ...XX... */
    0x1C, /* ...XXX.. */
    0x1E, /* ...XXXX. */
    0x10, /* ...X.... */
    0xFF, /* XXXXXXXX */
    0x7E, /* .XXXXXX. */
    0x3C  /* ..XXXX.. */
};

/* Minimal 5x7 ASCII Font Table (32 to 95) */
static const uint8_t FONT_5X7[][5] = {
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

uint16_t Theme_Color(uint16_t normal_rgb565) {
    switch (g_radio.theme) {
        case THEME_PHOS_GREEN:
            if (normal_rgb565 == 0x0000) return 0x0000;
            if (normal_rgb565 == 0xFFFF) return 0x07E0;
            return 0x0540;
        case THEME_TAC_RED:
            if (normal_rgb565 == 0x0000) return 0x0000;
            if (normal_rgb565 == 0xFFFF) return 0xF800;
            return 0xA000;
        case THEME_AMBER:
            if (normal_rgb565 == 0x0000) return 0x0000;
            if (normal_rgb565 == 0xFFFF) return 0xFD20;
            return 0xB300;
        default:
            return normal_rgb565;
    }
}

#define C_BLACK   0x0000
#define C_WHITE   Theme_Color(0xFFFF)
#define C_GREEN   Theme_Color(0x07E0)
#define C_CYAN    Theme_Color(0x07FF)
#define C_ORANGE  Theme_Color(0xFD20)
#define C_RED     Theme_Color(0xF800)
#define C_GRAY    Theme_Color(0x7BEF)
#define C_DARK    Theme_Color(0x2104)

__attribute__((weak)) void     ST7735_WriteFrameBuffer(const uint16_t *fb, uint32_t len) { (void)fb; (void)len; }
__attribute__((weak)) void     ST7735_Init(void) {}
__attribute__((weak)) void     BK4819_WriteReg(uint8_t reg, uint16_t val) { (void)reg; (void)val; }
__attribute__((weak)) uint16_t BK4819_ReadReg(uint8_t reg) { (void)reg; return 0x0090U; }
__attribute__((weak)) void     RF_SetPaBias(bool tx_enable, bool high_power, bool is_uhf) { (void)tx_enable; (void)high_power; (void)is_uhf; }
__attribute__((weak)) void     RF_SetAntSwitch(bool tx_mode) { (void)tx_mode; }
__attribute__((weak)) void     AF_SpeakerMute(bool mute) { (void)mute; }
__attribute__((weak)) uint16_t ADC_ReadBatteryMv(void) { return 7180U; }
__attribute__((weak)) KeyCode_t KEYPAD_Scan(void) { return KEY_NONE; }
__attribute__((weak)) bool     KEYPAD_IsLongPress(void) { return false; }
__attribute__((weak)) bool     KEYPAD_IsReleased(void) { return false; }
__attribute__((weak)) uint32_t SYS_GetTickMs(void) { static uint32_t t = 0; t += 20U; return t; }
__attribute__((weak)) void     SYS_YieldWatchdog(void) {}
__attribute__((weak)) void     SYS_Reboot(void) {}
__attribute__((weak)) bool     HAL_IsKey8PressedAtBoot(void) { return false; }
__attribute__((weak)) bool     HAL_IsMenuPressedAtBoot(void) { return false; }
__attribute__((weak)) void     UART_Init(uint32_t baudrate) { (void)baudrate; }
__attribute__((weak)) bool     UART_Available(void) { return false; }
__attribute__((weak)) uint8_t  UART_ReadByte(void) { return 0; }
__attribute__((weak)) void     UART_WriteByte(uint8_t data) { (void)data; }
__attribute__((weak)) void     FLASH_Unlock(void) {}
__attribute__((weak)) void     FLASH_Lock(void) {}
__attribute__((weak)) bool     FLASH_EraseSector(uint32_t addr) { (void)addr; return true; }
__attribute__((weak)) bool     FLASH_WriteBytes(uint32_t addr, const uint8_t *buf, uint16_t len) { (void)addr; (void)buf; (void)len; return true; }

/* Framebuffer Pixel & Graphic Primitives */
void GFX_PutPixel(int16_t x, int16_t y, uint16_t color) {
    if (x >= 0 && x < LCD_WIDTH && y >= 0 && y < LCD_HEIGHT) {
        g_lcd_fb[(uint16_t)y * LCD_WIDTH + (uint16_t)x] = color;
    }
}

void GFX_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color) {
    for (uint8_t dy = 0; dy < h; dy++) {
        for (uint8_t dx = 0; dx < w; dx++) {
            GFX_PutPixel((int16_t)(x + dx), (int16_t)(y + dy), color);
        }
    }
}

void GFX_DrawRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color) {
    if (w == 0 || h == 0) return;
    GFX_FillRect(x, y, w, 1, color);
    GFX_FillRect(x, (uint8_t)(y + h - 1), w, 1, color);
    GFX_FillRect(x, y, 1, h, color);
    GFX_FillRect((uint8_t)(x + w - 1), y, 1, h, color);
}

void GFX_DrawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
    int16_t dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int16_t sx = (x0 < x1) ? 1 : -1;
    int16_t dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
    int16_t sy = (y0 < y1) ? 1 : -1;
    int16_t err = dx + dy;
    while (1) {
        GFX_PutPixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int16_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void GFX_DrawCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color) {
    int16_t x = r;
    int16_t y = 0;
    int16_t err = 0;
    while (x >= y) {
        GFX_PutPixel(x0 + x, y0 + y, color);
        GFX_PutPixel(x0 + y, y0 + x, color);
        GFX_PutPixel(x0 - y, y0 + x, color);
        GFX_PutPixel(x0 - x, y0 + y, color);
        GFX_PutPixel(x0 - x, y0 - y, color);
        GFX_PutPixel(x0 - y, y0 - x, color);
        GFX_PutPixel(x0 + y, y0 - x, color);
        GFX_PutPixel(x0 + x, y0 - y, color);
        y += 1;
        err += 1 + 2 * y;
        if (2 * (err - x) + 1 > 0) {
            x -= 1;
            err += 1 - 2 * x;
        }
    }
}

void GFX_DrawIcon8x8(uint8_t x, uint8_t y, const uint8_t *bitmap, uint16_t color) {
    for (uint8_t row = 0; row < 8; row++) {
        uint8_t bits = bitmap[row];
        for (uint8_t col = 0; col < 8; col++) {
            if (bits & (0x80U >> col)) {
                GFX_PutPixel((int16_t)(x + col), (int16_t)(y + row), color);
            }
        }
    }
}

void GFX_DrawChar(uint8_t x, uint8_t y, char c, uint16_t fg, uint16_t bg, uint8_t size) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c < 32 || c > 95) c = ' ';
    const uint8_t *glyph = FONT_5X7[c - 32];
    for (uint8_t col = 0; col < 5; col++) {
        uint8_t line = glyph[col];
        for (uint8_t row = 0; row < 7; row++) {
            uint16_t col_val = (line & (1U << row)) ? fg : bg;
            if (size == 1) {
                GFX_PutPixel((int16_t)(x + col), (int16_t)(y + row), col_val);
            } else {
                GFX_FillRect((uint8_t)(x + col * size), (uint8_t)(y + row * size), size, size, col_val);
            }
        }
    }
}

void GFX_DrawString(uint8_t x, uint8_t y, const char *str, uint16_t fg, uint16_t bg, uint8_t size) {
    uint8_t cx = x;
    while (*str) {
        GFX_DrawChar(cx, y, *str, fg, bg, size);
        cx = (uint8_t)(cx + (6 * size));
        str++;
    }
}

void GFX_PushToHardwareLCD(void) {
    ST7735_WriteFrameBuffer(g_lcd_fb, LCD_WIDTH * LCD_HEIGHT);
}

/* BK4819 RF Transceiver Driver */
void RF_TuneFrequency(uint32_t freq_hz, bool is_wide) {
    uint32_t freq_word = freq_hz / 10U;
    BK4819_WriteReg(BK4819_REG_FREQ_LO, (uint16_t)(freq_word & 0xFFFFU));
    BK4819_WriteReg(BK4819_REG_FREQ_HI, (uint16_t)((freq_word >> 16) & 0xFFFFU));
    BK4819_WriteReg(0x43, is_wide ? 0x3028U : 0x2018U);
    BK4819_WriteReg(BK4819_REG_CTRL_00, 0x0000U);
    BK4819_WriteReg(BK4819_REG_CTRL_00, 0x0001U);
}

void RF_SetTransmitState(bool enable, bool high_power, uint32_t freq_hz) {
    if (enable) {
        bool is_uhf = (freq_hz >= 300000000U);
        AF_SpeakerMute(true);
        g_radio.audio_unmuted = false;
        RF_SetAntSwitch(true);
        RF_SetPaBias(true, high_power, is_uhf);
        BK4819_WriteReg(BK4819_REG_PA_GAIN, high_power ? 0x80FFU : 0x807FU);
        BK4819_WriteReg(0x30, 0xC1FEU);
    } else {
        BK4819_WriteReg(BK4819_REG_PA_GAIN, 0x0000U);
        BK4819_WriteReg(0x30, 0xBFF1U);
        RF_SetPaBias(false, false, false);
        RF_SetAntSwitch(false);
    }
}

void RF_PlayCwTone(uint16_t tone_hz, bool enable) {
    if (enable) {
        uint16_t tone_word = (uint16_t)((tone_hz * 103244ULL) / 1000000ULL);
        BK4819_WriteReg(BK4819_REG_TONE_1, (uint16_t)(0x8000U | tone_word));
        BK4819_WriteReg(BK4819_REG_AF_CTRL, 0x6140U);
        AF_SpeakerMute(false);
    } else {
        BK4819_WriteReg(BK4819_REG_TONE_1, 0x0000U);
        BK4819_WriteReg(BK4819_REG_AF_CTRL, 0x6040U);
    }
}

int16_t RF_SampleRssiDbm(void) {
    uint16_t raw = BK4819_ReadReg(BK4819_REG_RSSI) & 0x01FFU;
    int16_t dbm = (int16_t)((raw / 2) - 160);
    if (dbm > -20) dbm = -20;
    if (dbm < -135) dbm = -135;
    return dbm;
}

uint8_t RF_DbmToSMeter(int16_t dbm) {
    if (dbm >= -45) return 9;
    if (dbm >= -55) return 8;
    if (dbm >= -65) return 7;
    if (dbm >= -75) return 6;
    if (dbm >= -85) return 5;
    if (dbm >= -95) return 4;
    if (dbm >= -105) return 3;
    if (dbm >= -115) return 2;
    if (dbm >= -122) return 1;
    return 0;
}

void Radio_UpdateBandAndLock(VFO_Channel_t *v) {
    uint32_t f = v->freq_hz;
    if (f >= 108000000U && f < 136000000U) {
        v->band = BAND_AIR;
        v->rx_locked = true;
    } else if (f >= 30000000U && f < 88000000U) {
        v->band = BAND_PRC;
        v->rx_locked = true;
    } else if ((f >= 156000000U && f <= 162025000U) && (strcmp(v->name, "MARINE") == 0)) {
        v->band = BAND_MAR;
        v->rx_locked = true;
    } else if (f >= 144000000U && f <= 146000000U) {
        v->band = BAND_HAM;
        v->rx_locked = false;
    } else if (f >= 136000000U && f <= 174000000U) {
        v->band = BAND_VHF;
        v->rx_locked = false;
    } else if (f >= 400000000U && f <= 480000000U) {
        v->band = BAND_UHF;
        v->rx_locked = false;
    } else {
        v->band = BAND_VHF;
        v->rx_locked = false;
    }
}

void Radio_Init(bool boot_with_key8, bool boot_with_menu) {
    memset(&g_radio, 0, sizeof(RadioState_t));

    if (boot_with_menu) {
        g_radio.current_screen = SCREEN_FW_UPLOADER;
    } else if (boot_with_key8) {
        g_radio.current_screen = SCREEN_SYSTEM_INFO;
    } else {
        g_radio.current_screen = SCREEN_MAIN_DUAL;
    }

    g_radio.theme          = THEME_NORMAL;
    g_radio.active_vfo     = 0;
    g_radio.scan_vfo       = 0;
    g_radio.dual_watch     = true;
    g_radio.bat_voltage    = 7.18f;
    g_radio.bat_percent    = 81;
    g_radio.total_channels = 93;
    g_radio.rssi_dbm       = -48;
    g_radio.s_meter        = 7;

    g_radio.vfo[0].freq_hz    = 162300000U;
    g_radio.vfo[0].ch_num     = 11;
    strcpy(g_radio.vfo[0].name, "PANFA");
    g_radio.vfo[0].is_ch_mode = true;
    g_radio.vfo[0].is_wide    = true;
    g_radio.vfo[0].high_power = true;
    g_radio.vfo[0].sql_level  = 3;
    Radio_UpdateBandAndLock(&g_radio.vfo[0]);

    g_radio.vfo[1].freq_hz    = 416975000U;
    g_radio.vfo[1].ch_num     = 2;
    strcpy(g_radio.vfo[1].name, "VIP.R");
    g_radio.vfo[1].is_ch_mode = false;
    g_radio.vfo[1].is_wide    = true;
    g_radio.vfo[1].high_power = true;
    g_radio.vfo[1].sql_level  = 3;
    Radio_UpdateBandAndLock(&g_radio.vfo[1]);

    g_radio.cw_freq_hz = 144050000U;
    strcpy(g_radio.cw_key_buf, ".-.. --- ...");
    strcpy(g_radio.cw_rx_text, "CQ DE HS1NALIN K");
    strcpy(g_radio.cw_tx_text, "R 599 TU");

    g_radio.target_bearing = 45;
    g_radio.peak_rssi_dbm  = -48;

    g_radio.fw_total_size = FLASH_MAX_SIZE;
    strcpy(g_radio.fw_status_msg, "READY (K1 UART)");
}

uint32_t Uploader_CalcCRC32(const uint8_t *data, uint32_t length) {
    uint32_t crc = 0xFFFFFFFFU;
    for (uint32_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (uint8_t j = 0; j < 8; j++) {
            crc = (crc >> 1) ^ (0xEDB88320U & -(crc & 1U));
        }
    }
    return ~crc;
}

void Uploader_ProcessUART(void) {
    static uint8_t rx_buf[264];
    static uint16_t rx_idx = 0;
    static uint8_t state = 0;

    if (g_radio.current_screen != SCREEN_FW_UPLOADER) {
        return;
    }

    while (UART_Available()) {
        uint8_t b = UART_ReadByte();

        if (state == 0) {
            if (b == PKT_SYNC_1) state = 1;
        } else if (state == 1) {
            if (b == PKT_SYNC_2) {
                RF_SetTransmitState(false, false, 0U);
                rx_idx = 0;
                state = 2;
            } else {
                state = 0;
            }
        } else if (state == 2) {
            rx_buf[rx_idx++] = b;
            if (rx_idx >= 3) {
                uint16_t payload_len = (uint16_t)(rx_buf[1] | (rx_buf[2] << 8));
                uint16_t total_pkt_len = (uint16_t)(8 + payload_len);
                if (total_pkt_len > sizeof(rx_buf)) {
                    state = 0;
                    UART_WriteByte(RESP_NAK);
                    continue;
                }
                if (rx_idx >= total_pkt_len) {
                    uint8_t chk = 0;
                    for (uint16_t k = 0; k < total_pkt_len - 1; k++) chk ^= rx_buf[k];

                    if (chk != rx_buf[total_pkt_len - 1]) {
                        UART_WriteByte(RESP_NAK);
                        state = 0;
                        continue;
                    }

                    uint8_t cmd = rx_buf[0];
                    uint32_t addr = (uint32_t)rx_buf[3] |
                                    ((uint32_t)rx_buf[4] << 8) |
                                    ((uint32_t)rx_buf[5] << 16) |
                                    ((uint32_t)rx_buf[6] << 24);

                    if (cmd == CMD_PING) {
                        strcpy(g_radio.fw_status_msg, "LINKED: 115200");
                        UART_WriteByte(RESP_ACK);
                    } else if (cmd == CMD_ERASE) {
                        strcpy(g_radio.fw_status_msg, "ERASING FLASH...");
                        FLASH_Unlock();
                        for (uint32_t a = FLASH_APP_BASE_ADDR; a < (FLASH_APP_BASE_ADDR + FLASH_MAX_SIZE); a += FLASH_SECTOR_SIZE) {
                            FLASH_EraseSector(a);
                            SYS_YieldWatchdog();
                        }
                        FLASH_Lock();
                        g_radio.fw_bytes_written = 0;
                        g_radio.fw_progress_pct  = 0;
                        strcpy(g_radio.fw_status_msg, "ERASE COMPLETE");
                        UART_WriteByte(RESP_ACK);
                    } else if (cmd == CMD_WRITE_BLOCK) {
                        if (addr >= FLASH_APP_BASE_ADDR && (addr + payload_len) <= (FLASH_APP_BASE_ADDR + FLASH_MAX_SIZE)) {
                            FLASH_Unlock();
                            bool ok = FLASH_WriteBytes(addr, &rx_buf[7], payload_len);
                            FLASH_Lock();
                            if (ok) {
                                g_radio.fw_bytes_written += payload_len;
                                g_radio.fw_progress_pct = (uint8_t)((g_radio.fw_bytes_written * 100U) / g_radio.fw_total_size);
                                if (g_radio.fw_progress_pct > 100) g_radio.fw_progress_pct = 100;
                                strcpy(g_radio.fw_status_msg, "WRITING BIN...");
                                UART_WriteByte(RESP_ACK);
                            } else {
                                strcpy(g_radio.fw_status_msg, "WRITE ERROR!");
                                UART_WriteByte(RESP_NAK);
                            }
                        } else {
                            UART_WriteByte(RESP_NAK);
                        }
                    } else if (cmd == CMD_VERIFY_REBOOT) {
                        uint32_t expected_crc = (uint32_t)rx_buf[7] |
                                                ((uint32_t)rx_buf[8] << 8) |
                                                ((uint32_t)rx_buf[9] << 16) |
                                                ((uint32_t)rx_buf[10] << 24);
                        uint32_t actual_crc = Uploader_CalcCRC32((const uint8_t *)FLASH_APP_BASE_ADDR, g_radio.fw_bytes_written);
                        if (expected_crc == actual_crc || expected_crc == 0) {
                            g_radio.fw_crc_ok = true;
                            g_radio.fw_progress_pct = 100;
                            strcpy(g_radio.fw_status_msg, "OK! REBOOTING...");
                            UART_WriteByte(RESP_ACK);
                            SYS_Reboot();
                        } else {
                            g_radio.fw_crc_ok = false;
                            strcpy(g_radio.fw_status_msg, "CRC32 MISMATCH!");
                            UART_WriteByte(RESP_NAK);
                        }
                    }
                    state = 0;
                }
            }
        }
    }
}

/* UI Screens Rendering */
void UI_DrawTopBar(void) {
    GFX_DrawString(4, 2, "S 1 3 5 7 9 +30", C_WHITE, C_BLACK, 1);
    for (int i = 0; i < 9; i++) {
        uint16_t bar_col = (i < g_radio.s_meter) ? ((i >= 7) ? C_ORANGE : C_GREEN) : C_DARK;
        GFX_FillRect((uint8_t)(4 + (i * 9)), 11, 7, 3, bar_col);
    }
    GFX_DrawRect(102, 2, 22, 10, C_WHITE);
    GFX_FillRect(124, 5, 2, 4, C_WHITE);
    uint8_t bars = (uint8_t)((g_radio.bat_percent + 19U) / 20U);
    for (int b = 0; b < 5; b++) {
        if (b < bars) GFX_FillRect((uint8_t)(104 + (b * 4)), 4, 3, 6, C_GREEN);
    }
}

void UI_DrawBadge(uint8_t x, uint8_t y, const char *txt, uint16_t fg, uint16_t border) {
    uint8_t w = (uint8_t)((strlen(txt) * 6U) + 4U);
    GFX_DrawRect(x, y, w, 10, border);
    GFX_DrawString((uint8_t)(x + 2), (uint8_t)(y + 2), txt, fg, C_BLACK, 1);
}

void UI_DrawVFOBlock(uint8_t idx, uint8_t y_offset) {
    VFO_Channel_t *v = &g_radio.vfo[idx];
    char buf[20];
    bool is_sel = (g_radio.active_vfo == idx);

    GFX_DrawString(4, y_offset, (idx == 0) ? "[A]" : "[B]", is_sel ? C_CYAN : C_GRAY, C_BLACK, 1);
    sprintf(buf, "%03u", (unsigned int)v->ch_num);
    GFX_DrawString(4, (uint8_t)(y_offset + 10), buf, C_WHITE, C_BLACK, 1);

    uint32_t mhz = v->freq_hz / 1000000U;
    uint32_t khz = (v->freq_hz % 1000000U) / 1000U;
    sprintf(buf, "%03lu.%03lu", (unsigned long)mhz, (unsigned long)khz);
    GFX_DrawString(26, (uint8_t)(y_offset + 2), buf, C_WHITE, C_BLACK, 2);

    GFX_DrawString(92, (uint8_t)(y_offset + 10), v->name, C_WHITE, C_BLACK, 1);

    uint8_t bx = 4;
    uint8_t by = (uint8_t)(y_offset + 21);
    UI_DrawBadge(bx, by, v->is_ch_mode ? (idx == 0 ? "CH-A" : "CH-B") : "VFO", C_WHITE, C_GRAY);
    bx = (uint8_t)(bx + 28);
    UI_DrawBadge(bx, by, "FM", C_WHITE, C_GRAY);
    bx = (uint8_t)(bx + 17);
    UI_DrawBadge(bx, by, v->is_wide ? "W" : "N", C_WHITE, C_GRAY);
    bx = (uint8_t)(bx + 11);
    UI_DrawBadge(bx, by, v->high_power ? "H" : "L", C_WHITE, C_GRAY);
    bx = (uint8_t)(bx + 11);

    /* Band Badge: Mini Airplane Icon for AIR, Mini Ship Icon for MAR */
    if (v->band == BAND_AIR) {
        GFX_DrawRect(bx, by, 12, 10, C_CYAN);
        GFX_DrawIcon8x8((uint8_t)(bx + 2), (uint8_t)(by + 1), ICON_AIRPLANE_8X8, C_CYAN);
        bx = (uint8_t)(bx + 14);
    } else if (v->band == BAND_MAR) {
        GFX_DrawRect(bx, by, 12, 10, C_CYAN);
        GFX_DrawIcon8x8((uint8_t)(bx + 2), (uint8_t)(by + 1), ICON_MARINE_8X8, C_CYAN);
        bx = (uint8_t)(bx + 14);
    } else {
        const char *band_str = "VHF";
        if (v->band == BAND_HAM) band_str = "HAM";
        else if (v->band == BAND_UHF) band_str = "UHF";
        else if (v->band == BAND_PRC) band_str = "PRC";
        UI_DrawBadge(bx, by, band_str, C_WHITE, C_GRAY);
        bx = (uint8_t)(bx + 23);
    }

    if (v->rx_locked) {
        UI_DrawBadge(bx, by, "RXL", C_RED, C_RED);
    } else if (idx == 1 && g_radio.dual_watch) {
        UI_DrawBadge(bx, by, "DUAL", C_WHITE, C_GRAY);
    } else {
        sprintf(buf, "SQ%u", (unsigned int)v->sql_level);
        UI_DrawBadge(bx, by, buf, C_WHITE, C_GRAY);
    }
}

void UI_RenderMainDual(void) {
    GFX_FillRect(0, 0, 128, 128, C_BLACK);
    UI_DrawTopBar();
    UI_DrawVFOBlock(0, 18);

    uint8_t mid_y = 56;
    GFX_DrawString(4, (uint8_t)(mid_y + 4), "RX", g_radio.is_rx ? C_GREEN : C_GRAY, C_BLACK, 1);

    for (uint8_t x = 22; x < 84; x = (uint8_t)(x + 3)) {
        uint8_t h = (g_radio.is_rx || g_radio.is_tx) ? (uint8_t)(2U + ((x * 7U + SYS_GetTickMs() / 30U) % 12U)) : 2U;
        GFX_DrawLine(x, (int16_t)(mid_y + 8 - h), x, (int16_t)(mid_y + 8 + h), C_GREEN);
    }

    VFO_Channel_t *cur = &g_radio.vfo[g_radio.active_vfo];
    if (cur->rx_locked) {
        GFX_DrawString(92, (uint8_t)(mid_y + 4), "RX-LK", C_RED, C_BLACK, 1);
    } else {
        char dbm_buf[16];
        GFX_DrawString(96, (uint8_t)(mid_y - 2), "TX", g_radio.is_tx ? C_RED : C_ORANGE, C_BLACK, 1);
        sprintf(dbm_buf, "%ddBm", (int)g_radio.rssi_dbm);
        GFX_DrawString(86, (uint8_t)(mid_y + 6), dbm_buf, C_WHITE, C_BLACK, 1);
        GFX_DrawString(92, (uint8_t)(mid_y + 14), cur->high_power ? "HIGH" : "LOW", C_WHITE, C_BLACK, 1);
    }

    UI_DrawVFOBlock(1, 78);
    GFX_DrawRect(2, 114, 124, 12, C_DARK);
}

void UI_RenderCWMorse(void) {
    char buf[32];
    GFX_FillRect(0, 0, 128, 128, C_BLACK);
    sprintf(buf, "CW MORSE %03lu.%03lu", (unsigned long)(g_radio.cw_freq_hz / 1000000U), (unsigned long)((g_radio.cw_freq_hz % 1000000U) / 1000U));
    GFX_DrawString(4, 4, buf, C_CYAN, C_BLACK, 1);
    GFX_DrawRect(102, 3, 22, 9, C_WHITE);
    GFX_FillRect(104, 5, 17, 5, C_GREEN);

    GFX_DrawRect(4, 16, 120, 16, C_GRAY);
    sprintf(buf, "KEY: %s", g_radio.cw_key_buf);
    GFX_DrawString(8, 20, buf, C_WHITE, C_BLACK, 1);

    GFX_DrawString(4, 36, "RX DECODED:", C_GRAY, C_BLACK, 1);
    GFX_DrawRect(4, 46, 120, 22, C_GRAY);
    GFX_DrawString(8, 53, g_radio.cw_rx_text, C_GREEN, C_BLACK, 1);

    GFX_DrawString(4, 72, "TX REPLY (PTT/#):", C_GRAY, C_BLACK, 1);
    GFX_DrawRect(4, 82, 120, 22, C_GRAY);
    GFX_DrawString(8, 89, g_radio.cw_tx_text, C_ORANGE, C_BLACK, 1);

    GFX_DrawString(6, 112, "*:CLR", C_WHITE, C_BLACK, 1);
    GFX_DrawString(64, 112, "V/M:BAND", C_WHITE, C_BLACK, 1);
}

void UI_RenderTacticalRadar(void) {
    char buf[32];
    GFX_FillRect(0, 0, 128, 128, C_BLACK);
    GFX_DrawString(10, 4, "TACTICAL SIG RADAR", C_ORANGE, C_BLACK, 1);

    int16_t cx = 64;
    int16_t cy = 58;
    GFX_DrawCircle(cx, cy, 38, C_GREEN);
    GFX_DrawCircle(cx, cy, 25, C_DARK);
    GFX_DrawCircle(cx, cy, 12, C_DARK);
    GFX_DrawLine((int16_t)(cx - 38), cy, (int16_t)(cx + 38), cy, C_DARK);
    GFX_DrawLine(cx, (int16_t)(cy - 38), cx, (int16_t)(cy + 38), C_DARK);

    float rad = ((float)g_radio.radar_angle * 3.14159f) / 180.0f;
    GFX_DrawLine(cx, cy, (int16_t)(cx + (int)(sinf(rad) * 37.0f)), (int16_t)(cy - (int)(cosf(rad) * 37.0f)), C_GREEN);

    float t_rad = ((float)g_radio.target_bearing * 3.14159f) / 180.0f;
    uint8_t tx = (uint8_t)(cx + (int)(sinf(t_rad) * 24.0f));
    uint8_t ty = (uint8_t)(cy - (int)(cosf(t_rad) * 24.0f));
    GFX_FillRect((uint8_t)(tx - 2), (uint8_t)(ty - 2), 5, 5, C_ORANGE);

    sprintf(buf, "BRG:%03u   PK:%ddBm", (unsigned int)g_radio.target_bearing, (int)g_radio.peak_rssi_dbm);
    GFX_DrawString(6, 102, buf, C_WHITE, C_BLACK, 1);
    GFX_DrawString(12, 114, "8(HOLD)/EXIT: BACK", C_CYAN, C_BLACK, 1);
}

void UI_RenderSystemInfo(void) {
    char buf[36];
    GFX_FillRect(0, 0, 128, 128, C_BLACK);
    GFX_DrawString(28, 4, "SYSTEM INFO", C_CYAN, C_BLACK, 1);
    GFX_DrawLine(4, 14, 124, 14, C_GRAY);

    GFX_DrawString(4, 20, "MODEL  : " FW_MODEL, C_WHITE, C_BLACK, 1);
    GFX_DrawString(4, 31, "HW/VER : " FW_HW_VER, C_WHITE, C_BLACK, 1);
    GFX_DrawString(4, 42, "RF/LCD : " FW_RF_LCD, C_WHITE, C_BLACK, 1);
    GFX_DrawString(4, 53, "DEV    : " FW_DEV, C_GREEN, C_BLACK, 1);
    GFX_DrawString(4, 64, "VERSION: " FW_VERSION, C_WHITE, C_BLACK, 1);
    GFX_DrawString(4, 75, "BUILD  : " FW_BUILD, C_WHITE, C_BLACK, 1);

    sprintf(buf, "BAT/CH : %.2fV %u%% | %uCH", (double)g_radio.bat_voltage, (unsigned int)g_radio.bat_percent, (unsigned int)g_radio.total_channels);
    GFX_DrawString(4, 86, buf, C_WHITE, C_BLACK, 1);
    GFX_DrawString(4, 97, "RXLOCK : " FW_RXLOCK_INFO, C_ORANGE, C_BLACK, 1);

    GFX_DrawLine(4, 109, 124, 109, C_GRAY);
    GFX_DrawString(34, 114, "EXIT: BACK", C_CYAN, C_BLACK, 1);
}

void UI_RenderFirmwareUploader(void) {
    char buf[36];
    GFX_FillRect(0, 0, 128, 128, C_BLACK);
    GFX_DrawString(14, 4, "FIRMWARE UPLOADER", C_ORANGE, C_BLACK, 1);
    GFX_DrawLine(4, 14, 124, 14, C_GRAY);

    GFX_DrawString(4, 22, "PORT  : K1 UART0", C_WHITE, C_BLACK, 1);
    GFX_DrawString(4, 34, "BAUD  : 115200 8N1", C_WHITE, C_BLACK, 1);
    GFX_DrawString(4, 46, "STATUS:", C_GRAY, C_BLACK, 1);
    GFX_DrawString(4, 56, g_radio.fw_status_msg, C_CYAN, C_BLACK, 1);

    GFX_DrawRect(4, 72, 120, 14, C_WHITE);
    uint8_t fill_w = (uint8_t)((g_radio.fw_progress_pct * 116U) / 100U);
    if (fill_w > 0) {
        GFX_FillRect(6, 74, fill_w, 10, C_GREEN);
    }

    sprintf(buf, "%3u%% (%lu B)", (unsigned int)g_radio.fw_progress_pct, (unsigned long)g_radio.fw_bytes_written);
    GFX_DrawString(16, 90, buf, C_WHITE, C_BLACK, 1);

    GFX_DrawLine(4, 109, 124, 109, C_GRAY);
    GFX_DrawString(28, 114, "EXIT: CANCEL", C_RED, C_BLACK, 1);
}

char CW_DecodeSymbol(const char *morse) {
    if (strcmp(morse, ".-") == 0)   return 'A';
    if (strcmp(morse, "-...") == 0) return 'B';
    if (strcmp(morse, "-.-.") == 0) return 'C';
    if (strcmp(morse, "-..") == 0)  return 'D';
    if (strcmp(morse, ".") == 0)    return 'E';
    if (strcmp(morse, "..-.") == 0) return 'F';
    if (strcmp(morse, "--.") == 0)  return 'G';
    if (strcmp(morse, "....") == 0) return 'H';
    if (strcmp(morse, "..") == 0)   return 'I';
    if (strcmp(morse, ".---") == 0) return 'J';
    if (strcmp(morse, "-.-") == 0)  return 'K';
    if (strcmp(morse, ".-..") == 0) return 'L';
    if (strcmp(morse, "--") == 0)   return 'M';
    if (strcmp(morse, "-.") == 0)   return 'N';
    if (strcmp(morse, "---") == 0)  return 'O';
    if (strcmp(morse, ".--.") == 0) return 'P';
    if (strcmp(morse, "--.-") == 0) return 'Q';
    if (strcmp(morse, ".-.") == 0)  return 'R';
    if (strcmp(morse, "...") == 0)  return 'S';
    if (strcmp(morse, "-") == 0)    return 'T';
    if (strcmp(morse, "..-") == 0)  return 'U';
    if (strcmp(morse, "...-") == 0) return 'V';
    if (strcmp(morse, ".--") == 0)  return 'W';
    if (strcmp(morse, "-..-") == 0) return 'X';
    if (strcmp(morse, "-.--") == 0) return 'Y';
    if (strcmp(morse, "--..") == 0) return 'Z';
    return '?';
}

void Radio_HandleKey(KeyCode_t key, bool is_long_press, bool is_released) {
    if (key == KEY_NONE) return;

    if (key == KEY_MENU && is_long_press && g_radio.current_screen != SCREEN_FW_UPLOADER) {
        g_radio.theme = (NightTheme_t)((g_radio.theme + 1) % 4);
        return;
    }

    if (key == KEY_8 && is_long_press && g_radio.current_screen != SCREEN_FW_UPLOADER) {
        if (g_radio.current_screen == SCREEN_TACTICAL_RADAR) {
            g_radio.current_screen = SCREEN_MAIN_DUAL;
        } else {
            g_radio.current_screen = SCREEN_TACTICAL_RADAR;
        }
        return;
    }

    switch (g_radio.current_screen) {
        case SCREEN_FW_UPLOADER:
            if (key == KEY_EXIT && !is_released && g_radio.fw_bytes_written == 0) {
                g_radio.current_screen = SCREEN_MAIN_DUAL;
            }
            break;

        case SCREEN_SYSTEM_INFO:
        case SCREEN_TACTICAL_RADAR:
            if (key == KEY_EXIT && !is_released) {
                g_radio.current_screen = SCREEN_MAIN_DUAL;
            }
            break;

        case SCREEN_CW_MORSE:
            if (key == KEY_EXIT && !is_released) {
                RF_PlayCwTone(700U, false);
                RF_SetTransmitState(false, false, 0U);
                g_radio.is_tx = false;
                g_radio.current_screen = SCREEN_MAIN_DUAL;
                RF_TuneFrequency(g_radio.vfo[g_radio.active_vfo].freq_hz, g_radio.vfo[g_radio.active_vfo].is_wide);
            } else if (key == KEY_STAR && !is_released) {
                g_radio.cw_key_buf[0] = '\0';
                g_radio.cw_rx_text[0] = '\0';
            } else if (key == KEY_1 && !is_released) {
                g_radio.cw_freq_hz = (g_radio.cw_freq_hz == 144050000U) ? 7030000U : 144050000U;
                RF_TuneFrequency(g_radio.cw_freq_hz, false);
            } else if (key == KEY_PTT || key == KEY_HASH) {
                if (!is_released && g_radio.ptt_press_time == 0) {
                    g_radio.ptt_press_time = SYS_GetTickMs();
                    g_radio.is_tx = true;
                    RF_SetTransmitState(true, true, g_radio.cw_freq_hz);
                    RF_PlayCwTone(700U, true);
                } else if (is_released && g_radio.ptt_press_time > 0) {
                    uint32_t dur = SYS_GetTickMs() - g_radio.ptt_press_time;
                    g_radio.ptt_press_time = 0;
                    g_radio.cw_last_release_time = SYS_GetTickMs();
                    g_radio.is_tx = false;
                    RF_PlayCwTone(700U, false);
                    RF_SetTransmitState(false, false, 0U);

                    size_t len = strlen(g_radio.cw_key_buf);
                    if (len < 14) {
                        strcat(g_radio.cw_key_buf, (dur < 180U) ? "." : "-");
                    }
                }
            }
            break;

        case SCREEN_MAIN_DUAL:
        default:
            if (key == KEY_EXIT && !is_released && !g_radio.is_tx) {
                g_radio.active_vfo = (g_radio.active_vfo == 0) ? 1 : 0;
                g_radio.scan_vfo = g_radio.active_vfo;
                RF_TuneFrequency(g_radio.vfo[g_radio.active_vfo].freq_hz, g_radio.vfo[g_radio.active_vfo].is_wide);
            } else if (key == KEY_STAR && is_long_press && !g_radio.is_tx) {
                g_radio.current_screen = SCREEN_CW_MORSE;
                g_radio.cw_key_buf[0] = '\0';
                RF_TuneFrequency(g_radio.cw_freq_hz, false);
            } else if (key == KEY_1 && !is_released && !g_radio.is_tx) {
                VFO_Channel_t *v = &g_radio.vfo[g_radio.active_vfo];
                if (v->band == BAND_VHF) {
                    v->freq_hz = 124500000U;
                    strcpy(v->name, "AIRBAND");
                } else if (v->band == BAND_AIR) {
                    v->freq_hz = 156800000U;
                    strcpy(v->name, "MARINE");
                } else if (v->band == BAND_MAR) {
                    v->freq_hz = 51500000U;
                    strcpy(v->name, "PRC-77");
                } else if (v->band == BAND_PRC) {
                    v->freq_hz = 145000000U;
                    strcpy(v->name, "HAM");
                } else if (v->band == BAND_HAM) {
                    v->freq_hz = 416975000U;
                    strcpy(v->name, "VIP.R");
                } else {
                    v->freq_hz = 162300000U;
                    strcpy(v->name, "PANFA");
                }
                Radio_UpdateBandAndLock(v);
                RF_TuneFrequency(v->freq_hz, v->is_wide);
            } else if ((key == KEY_UP || key == KEY_DOWN) && !is_released && !g_radio.is_tx) {
                VFO_Channel_t *v = &g_radio.vfo[g_radio.active_vfo];
                if (key == KEY_UP) {
                    v->freq_hz += 12500U;
                } else if (v->freq_hz > 12500U) {
                    v->freq_hz -= 12500U;
                }
                Radio_UpdateBandAndLock(v);
                RF_TuneFrequency(v->freq_hz, v->is_wide);
            } else if (key == KEY_PTT) {
                VFO_Channel_t *v = &g_radio.vfo[g_radio.active_vfo];
                if (!is_released) {
                    if (v->rx_locked) {
                        g_radio.is_tx = false;
                    } else if (!g_radio.is_tx) {
                        g_radio.is_tx = true;
                        RF_TuneFrequency(v->freq_hz, v->is_wide);
                        RF_SetTransmitState(true, v->high_power, v->freq_hz);
                    }
                } else if (g_radio.is_tx) {
                    g_radio.is_tx = false;
                    RF_SetTransmitState(false, false, 0U);
                }
            }
            break;
    }
}

void Radio_UpdateReceiverLogic(uint32_t now) {
    static uint32_t last_dw_tick = 0;
    static uint32_t last_bat_tick = 0;

    if (now - last_bat_tick >= 2000U) {
        last_bat_tick = now;
        uint16_t mv = ADC_ReadBatteryMv();
        g_radio.bat_voltage = (float)mv / 1000.0f;
        if (mv >= 8200U) {
            g_radio.bat_percent = 100;
        } else if (mv <= 6200U) {
            g_radio.bat_percent = 5;
        } else {
            g_radio.bat_percent = (uint8_t)(((mv - 6200U) * 95U) / 2000U + 5U);

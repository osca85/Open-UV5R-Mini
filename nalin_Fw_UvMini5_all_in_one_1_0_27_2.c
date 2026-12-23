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
    VFO_Channel_t vfo[2];
    bool          dual_watch;
    bool          is_tx;
    bool          is_rx;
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

extern void     LCD_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color);
extern void     LCD_DrawRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color);
extern void     LCD_DrawLine(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint16_t color);
extern void     LCD_DrawCircle(uint8_t x0, uint8_t y0, uint8_t r, uint16_t color);
extern void     LCD_DrawString(uint8_t x, uint8_t y, const char *str, uint16_t fg, uint16_t bg, uint8_t size);
extern void     BK4819_SetFrequency(uint32_t freq_hz);
extern void     BK4819_SetTxPower(bool enable, bool high_power);
extern void     BK4819_PlayTone(uint16_t freq_hz, bool enable);
extern int16_t  BK4819_ReadRSSI(void);
extern uint32_t SYS_GetTickMs(void);
extern void     SYS_Reboot(void);
extern bool     HAL_IsKey8PressedAtBoot(void);
extern bool     HAL_IsMenuPressedAtBoot(void);

extern void     UART_Init(uint32_t baudrate);
extern bool     UART_Available(void);
extern uint8_t  UART_ReadByte(void);
extern void     UART_WriteByte(uint8_t data);
extern void     FLASH_Unlock(void);
extern void     FLASH_Lock(void);
extern bool     FLASH_EraseSector(uint32_t addr);
extern bool     FLASH_WriteBytes(uint32_t addr, const uint8_t *buf, uint16_t len);

typedef enum {
    KEY_NONE = 0,
    KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9,
    KEY_MENU, KEY_UP, KEY_DOWN, KEY_EXIT, KEY_STAR, KEY_HASH, KEY_PTT
} KeyCode_t;

void Radio_UpdateBandAndLock(VFO_Channel_t *v) {
    uint32_t f = v->freq_hz;
    if (f >= 108000000 && f < 136000000) {
        v->band = BAND_AIR;
        v->rx_locked = true;
    } else if (f >= 30000000 && f < 88000000) {
        v->band = BAND_PRC;
        v->rx_locked = true;
    } else if ((f >= 156000000 && f <= 162025000) && (strcmp(v->name, "MARINE") == 0)) {
        v->band = BAND_MAR;
        v->rx_locked = true;
    } else if (f >= 144000000 && f <= 146000000) {
        v->band = BAND_HAM;
        v->rx_locked = false;
    } else if (f >= 136000000 && f <= 174000000) {
        v->band = BAND_VHF;
        v->rx_locked = false;
    } else if (f >= 400000000 && f <= 480000000) {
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
    g_radio.dual_watch     = true;
    g_radio.bat_voltage    = 7.18f;
    g_radio.bat_percent    = 81;
    g_radio.total_channels = 93;
    g_radio.rssi_dbm       = -48;
    g_radio.s_meter        = 7;

    g_radio.vfo[0].freq_hz    = 162300000;
    g_radio.vfo[0].ch_num     = 11;
    strcpy(g_radio.vfo[0].name, "PANFA");
    g_radio.vfo[0].is_ch_mode = true;
    g_radio.vfo[0].is_wide    = true;
    g_radio.vfo[0].high_power = true;
    g_radio.vfo[0].sql_level  = 3;
    Radio_UpdateBandAndLock(&g_radio.vfo[0]);

    g_radio.vfo[1].freq_hz    = 416975000;
    g_radio.vfo[1].ch_num     = 2;
    strcpy(g_radio.vfo[1].name, "VIP.R");
    g_radio.vfo[1].is_ch_mode = false;
    g_radio.vfo[1].is_wide    = true;
    g_radio.vfo[1].high_power = true;
    g_radio.vfo[1].sql_level  = 3;
    Radio_UpdateBandAndLock(&g_radio.vfo[1]);

    g_radio.cw_freq_hz = 144050000;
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

    while (UART_Available()) {
        uint8_t b = UART_ReadByte();

        if (state == 0) {
            if (b == PKT_SYNC_1) state = 1;
        } else if (state == 1) {
            if (b == PKT_SYNC_2) {
                g_radio.current_screen = SCREEN_FW_UPLOADER;
                BK4819_SetTxPower(false, false);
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

void UI_DrawTopBar(void) {
    LCD_DrawString(4, 2, "S 1 3 5 7 9 +30", C_WHITE, C_BLACK, 1);
    for (int i = 0; i < 9; i++) {
        uint16_t bar_col = (i < g_radio.s_meter) ? ((i >= 7) ? C_ORANGE : C_GREEN) : C_DARK;
        LCD_FillRect(4 + (i * 9), 11, 7, 3, bar_col);
    }
    LCD_DrawRect(102, 2, 22, 10, C_WHITE);
    LCD_FillRect(124, 5, 2, 4, C_WHITE);
    uint8_t bars = (g_radio.bat_percent + 19) / 20;
    for (int b = 0; b < 5; b++) {
        if (b < bars) LCD_FillRect(104 + (b * 4), 4, 3, 6, C_GREEN);
    }
}

void UI_DrawBadge(uint8_t x, uint8_t y, const char *txt, uint16_t fg, uint16_t border) {
    uint8_t w = (uint8_t)((strlen(txt) * 6) + 4);
    LCD_DrawRect(x, y, w, 10, border);
    LCD_DrawString(x + 2, y + 2, txt, fg, C_BLACK, 1);
}

void UI_DrawVFOBlock(uint8_t idx, uint8_t y_offset) {
    VFO_Channel_t *v = &g_radio.vfo[idx];
    char buf[16];
    bool is_sel = (g_radio.active_vfo == idx);

    LCD_DrawString(4, y_offset, (idx == 0) ? "[A]" : "[B]", is_sel ? C_CYAN : C_GRAY, C_BLACK, 1);
    sprintf(buf, "%03d", v->ch_num);
    LCD_DrawString(4, y_offset + 10, buf, C_WHITE, C_BLACK, 1);

    uint32_t mhz = v->freq_hz / 1000000;
    uint32_t khz = (v->freq_hz % 1000000) / 1000;
    sprintf(buf, "%03lu.%03lu", (unsigned long)mhz, (unsigned long)khz);
    LCD_DrawString(26, y_offset + 2, buf, C_WHITE, C_BLACK, 2);

    LCD_DrawString(92, y_offset + 10, v->name, C_WHITE, C_BLACK, 1);

    uint8_t bx = 4, by = y_offset + 21;
    UI_DrawBadge(bx, by, v->is_ch_mode ? (idx == 0 ? "CH-A" : "CH-B") : "VFO", C_WHITE, C_GRAY); bx += 28;
    UI_DrawBadge(bx, by, "FM", C_WHITE, C_GRAY); bx += 17;
    UI_DrawBadge(bx, by, v->is_wide ? "W" : "N", C_WHITE, C_GRAY); bx += 11;
    UI_DrawBadge(bx, by, v->high_power ? "H" : "L", C_WHITE, C_GRAY); bx += 11;

    const char *band_str = "VHF";
    if (v->band == BAND_HAM) band_str = "HAM";
    else if (v->band == BAND_UHF) band_str = "UHF";
    else if (v->band == BAND_AIR) band_str = "AIR";
    else if (v->band == BAND_PRC) band_str = "PRC";
    else if (v->band == BAND_MAR) band_str = "MAR";
    UI_DrawBadge(bx, by, band_str, C_WHITE, C_GRAY); bx += 23;

    if (v->rx_locked) {
        UI_DrawBadge(bx, by, "RXL", C_RED, C_RED);
    } else if (idx == 1 && g_radio.dual_watch) {
        UI_DrawBadge(bx, by, "DUAL", C_WHITE, C_GRAY);
    } else {
        sprintf(buf, "SQ%d", v->sql_level);
        UI_DrawBadge(bx, by, buf, C_WHITE, C_GRAY);
    }
}

void UI_RenderMainDual(void) {
    LCD_FillRect(0, 0, 128, 128, C_BLACK);
    UI_DrawTopBar();
    UI_DrawVFOBlock(0, 18);

    uint8_t mid_y = 56;
    LCD_DrawString(4, mid_y + 4, "RX", g_radio.is_rx ? C_GREEN : C_GRAY, C_BLACK, 1);

    for (int x = 22; x < 84; x += 3) {
        uint8_t h = (g_radio.is_rx || g_radio.is_tx) ? (uint8_t)(2 + ((x * 7 + SYS_GetTickMs() / 30) % 12)) : 2;
        LCD_DrawLine(x, (uint8_t)(mid_y + 8 - h), x, (uint8_t)(mid_y + 8 + h), C_GREEN);
    }

    VFO_Channel_t *cur = &g_radio.vfo[g_radio.active_vfo];
    if (cur->rx_locked) {
        LCD_DrawString(92, mid_y + 4, "RX-LK", C_RED, C_BLACK, 1);
    } else {
        char dbm_buf[12];
        LCD_DrawString(96, mid_y - 2, "TX", g_radio.is_tx ? C_RED : C_ORANGE, C_BLACK, 1);
        sprintf(dbm_buf, "%ddBm", g_radio.rssi_dbm);
        LCD_DrawString(86, mid_y + 6, dbm_buf, C_WHITE, C_BLACK, 1);
        LCD_DrawString(92, mid_y + 14, cur->high_power ? "HIGH" : "LOW", C_WHITE, C_BLACK, 1);
    }

    UI_DrawVFOBlock(1, 78);
    LCD_DrawRect(2, 114, 124, 12, C_DARK);
}

void UI_RenderCWMorse(void) {
    char buf[28];
    LCD_FillRect(0, 0, 128, 128, C_BLACK);
    sprintf(buf, "CW MORSE %03lu.%03lu", (unsigned long)(g_radio.cw_freq_hz / 1000000), (unsigned long)((g_radio.cw_freq_hz % 1000000) / 1000));
    LCD_DrawString(4, 4, buf, C_CYAN, C_BLACK, 1);
    LCD_DrawRect(102, 3, 22, 9, C_WHITE);
    LCD_FillRect(104, 5, 17, 5, C_GREEN);

    LCD_DrawRect(4, 16, 120, 16, C_GRAY);
    sprintf(buf, "KEY: %s", g_radio.cw_key_buf);
    LCD_DrawString(8, 20, buf, C_WHITE, C_BLACK, 1);

    LCD_DrawString(4, 36, "RX DECODED:", C_GRAY, C_BLACK, 1);
    LCD_DrawRect(4, 46, 120, 22, C_GRAY);
    LCD_DrawString(8, 53, g_radio.cw_rx_text, C_GREEN, C_BLACK, 1);

    LCD_DrawString(4, 72, "TX REPLY (PTT/#):", C_GRAY, C_BLACK, 1);
    LCD_DrawRect(4, 82, 120, 22, C_GRAY);
    LCD_DrawString(8, 89, g_radio.cw_tx_text, C_ORANGE, C_BLACK, 1);

    LCD_DrawString(6, 112, "*:CLR", C_WHITE, C_BLACK, 1);
    LCD_DrawString(64, 112, "V/M:BAND", C_WHITE, C_BLACK, 1);
}

void UI_RenderTacticalRadar(void) {
    char buf[28];
    LCD_FillRect(0, 0, 128, 128, C_BLACK);
    LCD_DrawString(10, 4, "TACTICAL SIG RADAR", C_ORANGE, C_BLACK, 1);

    uint8_t cx = 64, cy = 58;
    LCD_DrawCircle(cx, cy, 38, C_GREEN);
    LCD_DrawCircle(cx, cy, 25, C_DARK);
    LCD_DrawCircle(cx, cy, 12, C_DARK);
    LCD_DrawLine(cx - 38, cy, cx + 38, cy, C_DARK);
    LCD_DrawLine(cx, cy - 38, cx, cy + 38, C_DARK);

    float rad = (g_radio.radar_angle * 3.14159f) / 180.0f;
    LCD_DrawLine(cx, cy, (uint8_t)(cx + (int)(sinf(rad) * 37)), (uint8_t)(cy - (int)(cosf(rad) * 37)), C_GREEN);

    float t_rad = (g_radio.target_bearing * 3.14159f) / 180.0f;
    uint8_t tx = (uint8_t)(cx + (int)(sinf(t_rad) * 24));
    uint8_t ty = (uint8_t)(cy - (int)(cosf(t_rad) * 24));
    LCD_FillRect(tx - 2, ty - 2, 5, 5, C_ORANGE);

    sprintf(buf, "BRG:%03d   PK:%ddBm", g_radio.target_bearing, g_radio.peak_rssi_dbm);
    LCD_DrawString(6, 102, buf, C_WHITE, C_BLACK, 1);
    LCD_DrawString(12, 114, "8(HOLD)/EXIT: BACK", C_CYAN, C_BLACK, 1);
}

void UI_RenderSystemInfo(void) {
    char buf[32];
    LCD_FillRect(0, 0, 128, 128, C_BLACK);
    LCD_DrawString(28, 4, "SYSTEM INFO", C_CYAN, C_BLACK, 1);
    LCD_DrawLine(4, 14, 124, 14, C_GRAY);

    LCD_DrawString(4, 20, "MODEL  : " FW_MODEL, C_WHITE, C_BLACK, 1);
    LCD_DrawString(4, 31, "HW/VER : " FW_HW_VER, C_WHITE, C_BLACK, 1);
    LCD_DrawString(4, 42, "RF/LCD : " FW_RF_LCD, C_WHITE, C_BLACK, 1);
    LCD_DrawString(4, 53, "DEV    : " FW_DEV, C_GREEN, C_BLACK, 1);
    LCD_DrawString(4, 64, "VERSION: " FW_VERSION, C_WHITE, C_BLACK, 1);
    LCD_DrawString(4, 75, "BUILD  : " FW_BUILD, C_WHITE, C_BLACK, 1);

    sprintf(buf, "BAT/CH : %.2fV %d%% | %dCH", (double)g_radio.bat_voltage, g_radio.bat_percent, g_radio.total_channels);
    LCD_DrawString(4, 86, buf, C_WHITE, C_BLACK, 1);
    LCD_DrawString(4, 97, "RXLOCK : " FW_RXLOCK_INFO, C_ORANGE, C_BLACK, 1);

    LCD_DrawLine(4, 109, 124, 109, C_GRAY);
    LCD_DrawString(34, 114, "EXIT: BACK", C_CYAN, C_BLACK, 1);
}

void UI_RenderFirmwareUploader(void) {
    char buf[32];
    LCD_FillRect(0, 0, 128, 128, C_BLACK);
    LCD_DrawString(14, 4, "FIRMWARE UPLOADER", C_ORANGE, C_BLACK, 1);
    LCD_DrawLine(4, 14, 124, 14, C_GRAY);

    LCD_DrawString(4, 22, "PORT  : K1 UART0", C_WHITE, C_BLACK, 1);
    LCD_DrawString(4, 34, "BAUD  : 115200 8N1", C_WHITE, C_BLACK, 1);
    LCD_DrawString(4, 46, "STATUS:", C_GRAY, C_BLACK, 1);
    LCD_DrawString(4, 56, g_radio.fw_status_msg, C_CYAN, C_BLACK, 1);

    LCD_DrawRect(4, 72, 120, 14, C_WHITE);
    uint8_t fill_w = (uint8_t)((g_radio.fw_progress_pct * 116U) / 100U);
    if (fill_w > 0) {
        LCD_FillRect(6, 74, fill_w, 10, C_GREEN);
    }

    sprintf(buf, "%3d%% (%lu B)", g_radio.fw_progress_pct, (unsigned long)g_radio.fw_bytes_written);
    LCD_DrawString(16, 90, buf, C_WHITE, C_BLACK, 1);

    LCD_DrawLine(4, 109, 124, 109, C_GRAY);
    LCD_DrawString(28, 114, "EXIT: CANCEL", C_RED, C_BLACK, 1);
}

char CW_DecodeSymbol(const char *morse) {
    if (strcmp(morse, ".-") == 0)   return 'A';
    if (strcmp(morse, "-...") == 0) return 'B';
    if (strcmp(morse, "-.-.") == 0) return 'C';
    if (strcmp(morse, "-..") == 0)  return 'D';
    if (strcmp(morse, ".") == 0)    return 'E';
    if (strcmp(morse, ".-..") == 0) return 'L';
    if (strcmp(morse, "--") == 0)   return 'M';
    if (strcmp(morse, "-.") == 0)   return 'N';
    if (strcmp(morse, "---") == 0)  return 'O';
    if (strcmp(morse, "--.-") == 0) return 'Q';
    if (strcmp(morse, ".-.") == 0)  return 'R';
    if (strcmp(morse, "...") == 0)  return 'S';
    if (strcmp(morse, "-") == 0)    return 'T';
    if (strcmp(morse, "..-") == 0)  return 'U';
    return '?';
}

void Radio_HandleKey(KeyCode_t key, bool is_long_press, bool is_released) {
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
                BK4819_PlayTone(700, false);
                g_radio.current_screen = SCREEN_MAIN_DUAL;
            } else if (key == KEY_STAR && !is_released) {
                g_radio.cw_key_buf[0] = '\0';
                g_radio.cw_rx_text[0] = '\0';
            } else if (key == KEY_1 && !is_released) {
                g_radio.cw_freq_hz = (g_radio.cw_freq_hz == 144050000) ? 7030000 : 144050000;
                BK4819_SetFrequency(g_radio.cw_freq_hz);
            } else if (key == KEY_PTT || key == KEY_HASH) {
                if (!is_released && g_radio.ptt_press_time == 0) {
                    g_radio.ptt_press_time = SYS_GetTickMs();
                    BK4819_PlayTone(700, true);
                    BK4819_SetTxPower(true, true);
                } else if (is_released && g_radio.ptt_press_time > 0) {
                    uint32_t dur = SYS_GetTickMs() - g_radio.ptt_press_time;
                    g_radio.ptt_press_time = 0;
                    BK4819_PlayTone(700, false);
                    BK4819_SetTxPower(false, false);

                    size_t len = strlen(g_radio.cw_key_buf);
                    if (len < 14) {
                        strcat(g_radio.cw_key_buf, (dur < 180) ? "." : "-");
                    }
                }
            }
            break;

        case SCREEN_MAIN_DUAL:
        default:
            if (key == KEY_EXIT && !is_released) {
                g_radio.active_vfo = (g_radio.active_vfo == 0) ? 1 : 0;
                BK4819_SetFrequency(g_radio.vfo[g_radio.active_vfo].freq_hz);
            } else if (key == KEY_STAR && is_long_press) {
                g_radio.current_screen = SCREEN_CW_MORSE;
                BK4819_SetFrequency(g_radio.cw_freq_hz);
            } else if ((key == KEY_UP || key == KEY_DOWN) && !is_released) {
                VFO_Channel_t *v = &g_radio.vfo[g_radio.active_vfo];
                v->freq_hz += (key == KEY_UP) ? 12500 : -12500;
                Radio_UpdateBandAndLock(v);
                BK4819_SetFrequency(v->freq_hz);
            } else if (key == KEY_PTT) {
                VFO_Channel_t *v = &g_radio.vfo[g_radio.active_vfo];
                if (!is_released) {
                    if (v->rx_locked) {
                        g_radio.is_tx = false;
                    } else {
                        g_radio.is_tx = true;
                        BK4819_SetTxPower(true, v->high_power);
                    }
                } else {
                    g_radio.is_tx = false;
                    BK4819_SetTxPower(false, false);
                }
            }
            break;
    }
}

void Firmware_MainLoop(void) {
    static uint32_t last_radar_tick = 0;
    uint32_t now = SYS_GetTickMs();

    Uploader_ProcessUART();

    if (g_radio.current_screen != SCREEN_FW_UPLOADER) {
        g_radio.rssi_dbm = BK4819_ReadRSSI();
        g_radio.is_rx    = (g_radio.rssi_dbm > -115 && !g_radio.is_tx);
    }

    if (g_radio.current_screen == SCREEN_TACTICAL_RADAR && (now - last_radar_tick > 40)) {
        last_radar_tick = now;
        g_radio.radar_angle = (g_radio.radar_angle + 6) % 360;
        if (g_radio.rssi_dbm > g_radio.peak_rssi_dbm) {
            g_radio.peak_rssi_dbm  = g_radio.rssi_dbm;
            g_radio.target_bearing = g_radio.radar_angle;
        }
    }

    switch (g_radio.current_screen) {
        case SCREEN_FW_UPLOADER:    UI_RenderFirmwareUploader(); break;
        case SCREEN_CW_MORSE:       UI_RenderCWMorse();          break;
        case SCREEN_TACTICAL_RADAR: UI_RenderTacticalRadar();    break;
        case SCREEN_SYSTEM_INFO:    UI_RenderSystemInfo();       break;
        case SCREEN_MAIN_DUAL:
        default:                    UI_RenderMainDual();         break;
    }
}

int main(void) {
    bool boot_key8 = HAL_IsKey8PressedAtBoot();
    bool boot_menu = HAL_IsMenuPressedAtBoot();

    UART_Init(UART_BAUDRATE);
    Radio_Init(boot_key8, boot_menu);

    if (g_radio.current_screen != SCREEN_FW_UPLOADER) {
        BK4819_SetFrequency(g_radio.vfo[g_radio.active_vfo].freq_hz);
    }

    while (1) {
        Firmware_MainLoop();
    }

    return 0;
}

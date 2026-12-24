/*
 * Project: Open-UV5R-Mini Custom Firmware (Full Embedded)
 * Target Hardware: Baofeng UV-5R Mini / UV Mini 5 (Board NRFB V0.04 / V0.05)
 * Display: 128x128 RGB565 (ST7735S) | RF IC: BK4819
 * Version: 1.0.27.2(thai) | Build: 1.0.27.2-n.k
 * Developer: nalin.k
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>

/* Hardware Abstraction Layer (HAL) Headers */
#include "board.h"
#include "variant.h"
#include "driver/gpio.h"
#include "driver/system.h"
#include "driver/st7735s.h"
#include "driver/bk4819.h"
#include "driver/keyboard.h"

/* Firmware Metadata */
#define FW_MODEL_NAME   "UV-5R MINI"
#define FW_VERSION      "1.0.27.2(thai)"
#define FW_BUILD        "1.0.27.2-n.k"
#define FW_DEVELOPER    "nalin.k"
#define HW_BOARD_REV    "NRFB V0.04/05"

/* Screen Dimensions */
#define LCD_W           128
#define LCD_H           128

/* RGB565 Color Palette */
#define COL_BLACK       0x0000
#define COL_WHITE       0xFFFF
#define COL_CYAN        0x07FF
#define COL_GREEN       0x07E0
#define COL_RED         0xF800
#define COL_AMBER       0xFD20
#define COL_DARKGRAY    0x2104
#define COL_NAVY        0x000F

/* Operating Bands */
typedef enum {
    BAND_VHF = 0,   // 136.000 - 174.000 MHz (TX Allowed)
    BAND_HAM,       // 144.000 - 146.000 MHz (TX Allowed)
    BAND_AIR,       // 108.000 - 136.000 MHz (RX-LOCK)
    BAND_MAR,       // 156.000 - 163.000 MHz (RX-LOCK)
    BAND_UHF,       // 400.000 - 480.000 MHz (TX Allowed)
    BAND_CW,        // CW Morse Mode
    BAND_COUNT
} RadioBand_t;

/* UI Screens */
typedef enum {
    SCREEN_MAIN = 0,
    SCREEN_RADAR,
    SCREEN_SYSINFO
} ScreenMode_t;

/* Night Vision Themes */
typedef enum {
    THEME_NORMAL = 0,
    THEME_NV_GREEN,
    THEME_NV_RED,
    THEME_NV_AMBER,
    THEME_COUNT
} Theme_t;

/* VFO Structure */
typedef struct {
    uint32_t freq_hz;
    char name[8];
    RadioBand_t band;
    bool rx_locked;
} VFO_State_t;

/* Global Firmware State */
static VFO_State_t vfo[2] = {
    { 162300000, "PANFA", BAND_VHF, false },
    { 416975000, "VIP.R", BAND_UHF, false }
};

static uint8_t active_vfo = 0;
static ScreenMode_t current_screen = SCREEN_MAIN;
static Theme_t current_theme = THEME_NORMAL;
static bool is_tx = false;
static bool is_rx = false;
static int16_t current_rssi_dbm = -120;
static uint8_t battery_bars = 5;

/* Waveform & Radar Buffers */
static uint8_t wave_buf[96];
static uint8_t radar_angle = 0;

/* CW Morse Buffer */
static char cw_text[17] = "READY";
static uint8_t cw_idx = 0;
static uint32_t cw_press_start = 0;

/* Keypad Debounce & Hold Timers */
static uint8_t last_key = KEY_NONE;
static uint32_t key_hold_ms = 0;
static bool hold_triggered = false;

/* Theme Color Mapper */
static uint16_t Theme_Color(uint16_t base_col) {
    if (base_col == COL_BLACK) return COL_BLACK;
    switch (current_theme) {
        case THEME_NV_GREEN: return COL_GREEN;
        case THEME_NV_RED:   return COL_RED;
        case THEME_NV_AMBER: return COL_AMBER;
        default:             return base_col;
    }
}

/* Band Configuration & RX-LOCK Logic */
static void Apply_Band_Preset(uint8_t idx, RadioBand_t band) {
    vfo[idx].band = band;
    switch (band) {
        case BAND_VHF:
            vfo[idx].freq_hz = 162300000;
            strcpy(vfo[idx].name, "PANFA");
            vfo[idx].rx_locked = false;
            break;
        case BAND_HAM:
            vfo[idx].freq_hz = 145000000;
            strcpy(vfo[idx].name, "HAM2M");
            vfo[idx].rx_locked = false;
            break;
        case BAND_AIR:
            vfo[idx].freq_hz = 118100000;
            strcpy(vfo[idx].name, "AIR-T");
            vfo[idx].rx_locked = true; // Strict RX-LOCK
            break;
        case BAND_MAR:
            vfo[idx].freq_hz = 156800000;
            strcpy(vfo[idx].name, "CH-16");
            vfo[idx].rx_locked = true; // Strict RX-LOCK
            break;
        case BAND_UHF:
            vfo[idx].freq_hz = 416975000;
            strcpy(vfo[idx].name, "VIP.R");
            vfo[idx].rx_locked = false;
            break;
        case BAND_CW:
            vfo[idx].freq_hz = 144050000;
            strcpy(vfo[idx].name, "CW-TX");
            vfo[idx].rx_locked = false;
            break;
        default:
            break;
    }
    BK4819_SetFrequency(vfo[idx].freq_hz);
}

/* Hardware RF Polling */
static void RF_Update_Status(void) {
    uint16_t raw_rssi = BK4819_GetRSSI();
    current_rssi_dbm = (int16_t)(raw_rssi / 2) - 160;
    if (current_rssi_dbm > -30) current_rssi_dbm = -30;
    if (current_rssi_dbm < -130) current_rssi_dbm = -130;

    is_rx = (!is_tx && (current_rssi_dbm > -112));

    /* Update Audio/RSSI Waveform Buffer */
    for (int i = 0; i < 95; i++) {
        wave_buf[i] = wave_buf[i + 1];
    }
    uint8_t amp = (uint8_t)((current_rssi_dbm + 130) / 4);
    if (amp > 24) amp = 24;
    wave_buf[95] = amp;
}

/* Draw Top Status Bar (S-Meter + Battery) */
static void Draw_Top_Bar(void) {
    ST7735_FillRect(0, 0, LCD_W, 14, COL_BLACK);

    /* Segmented S-Meter */
    int bars = (current_rssi_dbm + 130) / 10;
    if (bars < 0) bars = 0;
    if (bars > 9) bars = 9;

    for (int i = 0; i < 9; i++) {
        uint16_t c = (i < 6) ? COL_GREEN : ((i < 8) ? COL_AMBER : COL_RED);
        if (i >= bars) c = COL_DARKGRAY;
        ST7735_FillRect(4 + (i * 8), 4, 6, 7, Theme_Color(c));
    }

    /* 5-Bar Battery Icon */
    ST7735_DrawRect(98, 3, 24, 9, Theme_Color(COL_WHITE));
    ST7735_FillRect(122, 5, 2, 5, Theme_Color(COL_WHITE));
    for (int b = 0; b < battery_bars; b++) {
        ST7735_FillRect(100 + (b * 4), 5, 3, 5, Theme_Color(COL_GREEN));
    }
}

/* Draw Single VFO Block */
static void Draw_VFO_Block(uint8_t idx, uint8_t y_pos) {
    bool sel = (active_vfo == idx);
    uint16_t border = sel ? Theme_Color(COL_CYAN) : COL_DARKGRAY;
    ST7735_DrawRect(2, y_pos, LCD_W - 4, 34, border);

    /* VFO Tag [A] or [B] */
    char tag[4];
    sprintf(tag, "[%c]", (idx == 0) ? 'A' : 'B');
    ST7735_DrawString(6, y_pos + 4, tag, sel ? Theme_Color(COL_CYAN) : Theme_Color(COL_WHITE), 1);

    /* Channel Name */
    ST7735_DrawString(30, y_pos + 4, vfo[idx].name, Theme_Color(COL_AMBER), 1);

    /* Band / Lock Badge */
    const char *b_names[] = {"VHF", "HAM", "AIR", "MAR", "UHF", "CW "};
    ST7735_DrawString(96, y_pos + 4, b_names[vfo[idx].band],
                      vfo[idx].rx_locked ? Theme_Color(COL_RED) : Theme_Color(COL_GREEN), 1);

    /* Large Frequency Digits (e.g. 162.300) */
    char freq_str[12];
    uint32_t mhz = vfo[idx].freq_hz / 1000000;
    uint32_t khz = (vfo[idx].freq_hz % 1000000) / 1000;
    sprintf(freq_str, "%03lu.%03lu", (unsigned long)mhz, (unsigned long)khz);
    ST7735_DrawString(10, y_pos + 16, freq_str, Theme_Color(COL_WHITE), 2);
}

/* Draw Center Waveform & Status Strip */
static void Draw_Waveform_Panel(void) {
    uint8_t y0 = 52;
    ST7735_FillRect(2, y0, LCD_W - 4, 36, COL_NAVY);
    ST7735_DrawRect(2, y0, LCD_W - 4, 36, Theme_Color(COL_DARKGRAY));

    /* Status Indicator: RX / TX / LOCK */
    if (vfo[active_vfo].rx_locked && GPIO_ReadPin(PIN_PTT) == 0) {
        ST7735_DrawString(6, y0 + 3, "RX-LOCK", Theme_Color(COL_RED), 1);
    } else if (is_tx) {
        ST7735_DrawString(6, y0 + 3, "TX HIGH", Theme_Color(COL_RED), 1);
    } else if (is_rx) {
        ST7735_DrawString(6, y0 + 3, "RX BUSY", Theme_Color(COL_GREEN), 1);
    } else {
        ST7735_DrawString(6, y0 + 3, "STBY", Theme_Color(COL_CYAN), 1);
    }

    /* Live dBm Readout */
    char dbm_str[12];
    sprintf(dbm_str, "%ddBm", current_rssi_dbm);
    ST7735_DrawString(78, y0 + 3, dbm_str, Theme_Color(COL_WHITE), 1);

    /* CW Overlay or Oscilloscope Waveform */
    if (vfo[active_vfo].band == BAND_CW) {
        ST7735_DrawString(6, y0 + 18, cw_text, Theme_Color(COL_GREEN), 1);
    } else {
        for (int i = 1; i < 96; i++) {
            uint8_t y1 = (y0 + 33) - wave_buf[i - 1];
            uint8_t y2 = (y0 + 33) - wave_buf[i];
            ST7735_DrawLine(16 + i - 1, y1, 16 + i, y2, Theme_Color(COL_GREEN));
        }
    }
}

/* Render Main Screen */
static void Render_Main_UI(void) {
    Draw_Top_Bar();
    Draw_VFO_Block(0, 16);   // Top VFO [A]
    Draw_Waveform_Panel();   // Center Waveform
    Draw_VFO_Block(1, 90);   // Bottom VFO [B]
}

/* Render Tactical RSSI Radar (Hold Key 8 for 1.2s) */
static void Render_Radar_UI(void) {
    ST7735_FillScreen(COL_BLACK);
    ST7735_DrawString(16, 4, "TACTICAL RADAR", Theme_Color(COL_GREEN), 1);

    /* Concentric Circles */
    ST7735_DrawCircle(64, 68, 48, Theme_Color(COL_DARKGRAY));
    ST7735_DrawCircle(64, 68, 32, Theme_Color(COL_DARKGRAY));
    ST7735_DrawCircle(64, 68, 16, Theme_Color(COL_DARKGRAY));

    /* Radar Sweep Line */
    radar_angle = (radar_angle + 12) % 360;
    int16_t rx = 64 + (int16_t)(46 * BK4819_CosApprox(radar_angle));
    int16_t ry = 68 + (int16_t)(46 * BK4819_SinApprox(radar_angle));
    ST7735_DrawLine(64, 68, rx, ry, Theme_Color(COL_GREEN));

    /* Signal Blip Distance Based on RSSI */
    int dist = (-current_rssi_dbm - 30) / 2;
    if (dist < 4) dist = 4;
    if (dist > 44) dist = 44;
    ST7735_FillCircle(64, 68 - dist, 3, Theme_Color(COL_RED));

    char info[20];
    sprintf(info, "RSSI: %d dBm", current_rssi_dbm);
    ST7735_DrawString(24, 118, info, Theme_Color(COL_WHITE), 1);
}

/* Render System Info Screen (Hold Key 8 at Boot) */
static void Render_SysInfo_UI(void) {
    ST7735_FillScreen(COL_BLACK);
    ST7735_DrawRect(2, 2, 124, 124, Theme_Color(COL_CYAN));
    ST7735_DrawString(18, 12, "SYSTEM INFO", Theme_Color(COL_CYAN), 1);
    ST7735_DrawString(10, 32, "MODEL: " FW_MODEL_NAME, Theme_Color(COL_WHITE), 1);
    ST7735_DrawString(10, 48, "VER  : " FW_VERSION, Theme_Color(COL_GREEN), 1);
    ST7735_DrawString(10, 64, "BUILD: " FW_BUILD, Theme_Color(COL_AMBER), 1);
    ST7735_DrawString(10, 80, "DEV  : " FW_DEVELOPER, Theme_Color(COL_WHITE), 1);
    ST7735_DrawString(10, 96, "BOARD: " HW_BOARD_REV, Theme_Color(COL_CYAN), 1);
    ST7735_DrawString(14, 112, "[EXIT] TO RETURN", Theme_Color(COL_RED), 1);
}

/* Non-Conflicting Keypad & PTT Handler */
static void Process_Controls(uint32_t dt_ms) {
    uint8_t key = KEYBOARD_Scan();
    bool ptt_pressed = (GPIO_ReadPin(PIN_PTT) == 0);

    /* PTT & CW Keyer Handling */
    if (vfo[active_vfo].band == BAND_CW && (ptt_pressed || key == KEY_HASH)) {
        if (cw_press_start == 0) {
            cw_press_start = SYSTEM_GetTickMs();
            BK4819_TxOn(true);
            is_tx = true;
        }
    } else {
        if (cw_press_start > 0) {
            uint32_t dur = SYSTEM_GetTickMs() - cw_press_start;
            BK4819_TxOn(false);
            is_tx = false;
            cw_press_start = 0;
            if (cw_idx < 15) {
                cw_text[cw_idx++] = (dur < 180) ? '.' : '-';
                cw_text[cw_idx] = '\0';
            }
        }
        /* Normal Voice PTT with RX-LOCK Guard */
        if (ptt_pressed && !vfo[active_vfo].rx_locked) {
            if (!is_tx) {
                BK4819_TxOn(true);
                is_tx = true;
            }
        } else if (is_tx) {
            BK4819_TxOn(false);
            is_tx = false;
        }
    }

    /* Key Hold & Short-Press State Machine */
    if (key != KEY_NONE) {
        if (key == last_key) {
            key_hold_ms += dt_ms;
            if (!hold_triggered) {
                /* Hold MENU for 5.0s -> Cycle Night Vision Theme */
                if (key == KEY_MENU && key_hold_ms >= 5000) {
                    current_theme = (Theme_t)((current_theme + 1) % THEME_COUNT);
                    ST7735_FillScreen(COL_BLACK);
                    hold_triggered = true;
                }
                /* Hold Key 8 for 1.2s -> Toggle Tactical Radar */
                else if (key == KEY_8 && key_hold_ms >= 1200) {
                    current_screen = (current_screen == SCREEN_RADAR) ? SCREEN_MAIN : SCREEN_RADAR;
                    ST7735_FillScreen(COL_BLACK);
                    hold_triggered = true;
                }
            }
        } else {
            last_key = key;
            key_hold_ms = 0;
            hold_triggered = false;
        }
    } else {
        /* Execute Short Press on Key Release */
        if (last_key != KEY_NONE && !hold_triggered) {
            switch (last_key) {
                case KEY_AB:
                    active_vfo ^= 1;
                    BK4819_SetFrequency(vfo[active_vfo].freq_hz);
                    break;
                case KEY_VM: {
                    RadioBand_t next_band = (RadioBand_t)((vfo[active_vfo].band + 1) % BAND_COUNT);
                    Apply_Band_Preset(active_vfo, next_band);
                    break;
                }
                case KEY_STAR:
                    if (vfo[active_vfo].band == BAND_CW) {
                        cw_idx = 0;
                        strcpy(cw_text, "");
                    }
                    break;
                case KEY_EXIT:
                    if (current_screen != SCREEN_MAIN) {
                        current_screen = SCREEN_MAIN;
                        ST7735_FillScreen(COL_BLACK);
                    }
                    break;
                default:
                    break;
            }
        }
        last_key = KEY_NONE;
        key_hold_ms = 0;
        hold_triggered = false;
    }
}

/* Main Firmware Entry Point */
int main(void) {
    SYSTEM_Init();
    BOARD_Init();
    ST7735_Init();
    BK4819_Init();

    ST7735_FillScreen(COL_BLACK);

    /* Check Boot-Time Key 8 Hold for System Info */
    if (KEYBOARD_Scan() == KEY_8) {
        current_screen = SCREEN_SYSINFO;
    } else {
        BK4819_SetFrequency(vfo[active_vfo].freq_hz);
    }

    while (1) {
        RF_Update_Status();
        Process_Controls(20);

        if (current_screen == SCREEN_MAIN) {
            Render_Main_UI();
        } else if (current_screen == SCREEN_RADAR) {
            Render_Radar_UI();
        } else {
            Render_SysInfo_UI();
        }

        SYSTEM_DelayMs(20);
    }
    return 0;
}
/* EOF */

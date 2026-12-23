/**
 * Target: Baofeng UV-5R Mini (NRFB Board, 128x128 RGB565, BK4819)
 * Integration: Embedded Hook into Factory Firmware (Non-destructive key mapping)
 * Version: 1.0.27.2(thai) | Build: 1.0.27.2-n.k | Dev: nalin.k
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

// =========================================================================
// 1. Hardware & Factory API Externs (เชื่อมกับฟังก์ชันเดิมของโรงงาน)
// =========================================================================
#define LCD_W 128
#define LCD_H 128

// สีมาตรฐาน RGB565
#define C_BLACK   0x0000
#define C_WHITE   0xFFFF
#define C_GREEN   0x07E0
#define C_PHOS_G  0x07E0 // Phosphor Green (Night Vision)
#define C_RED     0xF800
#define C_AMBER   0xFD20
#define C_CYAN    0x07FF
#define C_GRAY    0x4208
#define C_DARK    0x2104

// ฟังก์ชันวาดภาพของโรงงาน (เปลี่ยนชื่อให้ตรงกับ LCD Driver ในซอร์สโค้ดหลัก)
extern void LCD_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color);
extern void LCD_DrawRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color);
extern void LCD_DrawLine(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint16_t color);
extern void LCD_DrawCircle(uint8_t x0, uint8_t y0, uint8_t r, uint16_t color);
extern void LCD_DrawText(uint8_t x, uint8_t y, const char* str, uint16_t fg, uint16_t bg, uint8_t size);

// ฟังก์ชันอ่านสถานะจากระบบโรงงานและชิป BK4819 (พร้อมต่อยอดภาค RF)
extern uint8_t  Factory_GetActiveVFO(void);       // 0 = A, 1 = B
extern uint32_t Factory_GetVFOFreq(uint8_t vfo);   // ความถี่หน่วย Hz
extern uint16_t Factory_GetChannelNum(uint8_t vfo);
extern const char* Factory_GetChannelName(uint8_t vfo);
extern bool     Factory_IsTX(void);
extern uint16_t RF_GetRSSI(void);                  // ค่า dBm / RSSI จาก BK4819
extern uint8_t  RF_GetAudioWave(uint8_t idx);      // ค่าคลื่นเสียง 0-16 สำหรับวาดกราฟ
extern uint8_t  System_GetBattPercent(void);       // 0 - 100%
extern uint16_t System_GetBattVoltageMV(void);     // เช่น 7180 = 7.18V

// =========================================================================
// 2. โครงสร้างสถานะหน้าจอและการตั้งค่า (State & Theme)
// =========================================================================
typedef enum {
    UI_MODE_FACTORY_DEFAULT = 0, // หน้าจอเดิมโรงงาน (หากต้องการสลับกลับ)
    UI_MODE_DUAL_WATCH,          // ภาพที่ 1 & 2: Main Dual-Watch & RX-Locked Bands
    UI_MODE_CW_MORSE,            // ภาพที่ 3: CW Morse RX/TX Keyer
    UI_MODE_TACTICAL_RADAR,      // ภาพที่ 4: Tactical Signal Radar
    UI_MODE_SYS_INFO             // ภาพที่ 6: System Info
} CustomUIMode_t;

typedef enum {
    BAND_VHF = 0,
    BAND_UHF,
    BAND_HAM,
    BAND_AIR, // RX-LOCK
    BAND_MAR, // RX-LOCK
    BAND_PRC  // RX-LOCK
} RadioBand_t;

typedef struct {
    CustomUIMode_t screen_mode;
    bool night_vision_green;     // ภาพที่ 5: Night Vision Theme (PHOS-G)
    RadioBand_t vfo_band[2];
    bool rx_locked[2];
    // ข้อมูลสำหรับหน้า CW Morse
    char cw_key_buf[16];
    char cw_rx_decoded[20];
    char cw_tx_reply[20];
    // ข้อมูลสำหรับหน้า Radar
    uint16_t radar_bearing;
    int16_t  radar_peak_dbm;
} CustomUIState_t;

static CustomUIState_t g_ui = {
    .screen_mode = UI_MODE_DUAL_WATCH,
    .night_vision_green = false,
    .vfo_band = { BAND_VHF, BAND_UHF },
    .rx_locked = { false, false },
    .cw_key_buf = ".-. --- ...",
    .cw_rx_decoded = "CQ DE HS1NALIN K",
    .cw_tx_reply = "R 599 TU",
    .radar_bearing = 45,
    .radar_peak_dbm = -48
};

// ฟิลเตอร์แปลงสีอัตโนมัติเมื่อเปิดโหมด Night Vision (ภาพที่ 5)
static uint16_t ThemeColor(uint16_t color) {
    if (!g_ui.night_vision_green || color == C_BLACK) return color;
    if (color == C_DARK || color == C_GRAY) return 0x0200; // เขียวเข้มสำหรับพื้นหลังกล่อง
    return C_PHOS_G;
}

// =========================================================================
// 3. ฟังก์ชันวาดส่วนประกอบย่อย (Widgets ตามภาพตัวอย่าง)
// =========================================================================
static void DrawBadge(uint8_t x, uint8_t y, const char* txt, uint16_t text_c, uint16_t border_c, bool filled) {
    uint8_t w = (strlen(txt) * 6) + 4;
    uint16_t bc = ThemeColor(border_c);
    uint16_t tc = ThemeColor(text_c);
    if (filled) {
        LCD_FillRect(x, y, w, 10, bc);
        LCD_DrawText(x + 2, y + 1, txt, C_BLACK, bc, 1);
    } else {
        LCD_DrawRect(x, y, w, 10, bc);
        LCD_DrawText(x + 2, y + 1, txt, tc, C_BLACK, 1);
    }
}

static void DrawTopSMeterAndBatt(uint8_t batt_pct, uint16_t rssi) {
    // สเกล S 1 3 5 7 9 +30 (ภาพที่ 1, 2, 5)
    LCD_DrawText(4, 2, "S 1 3 5 7 9 +30", ThemeColor(C_WHITE), C_BLACK, 1);
    uint8_t active_bars = (rssi > 100) ? 10 : (rssi / 10);
    for (uint8_t i = 0; i < 10; i++) {
        uint16_t c = (i < 7) ? C_GREEN : (i < 9 ? C_AMBER : C_RED);
        LCD_FillRect(4 + (i * 9), 11, 7, 4, (i < active_bars) ? ThemeColor(c) : ThemeColor(C_DARK));
    }

    // ไอคอนแบตเตอรี่มุมขวาบน (5 ขีด)
    LCD_DrawRect(102, 3, 20, 10, ThemeColor(C_WHITE));
    LCD_FillRect(122, 6, 2, 4, ThemeColor(C_WHITE));
    uint8_t bars = (batt_pct + 19) / 20;
    for (uint8_t b = 0; b < bars && b < 5; b++) {
        LCD_FillRect(104 + (b * 3), 5, 2, 6, ThemeColor(C_GREEN));
    }
}

static const char* GetBandString(RadioBand_t b) {
    switch (b) {
        case BAND_VHF: return "VHF";
        case BAND_UHF: return "UHF";
        case BAND_HAM: return "HAM";
        case BAND_AIR: return "AIR";
        case BAND_MAR: return "MAR";
        case BAND_PRC: return "PRC";
        default:       return "VHF";
    }
}

// =========================================================================
// 4. ฟังก์ชันวาดหน้าจอทั้ง 6 รูปแบบตามภาพตัวอย่าง
// =========================================================================

// [ภาพที่ 1, 2, 5] MAIN DUAL-WATCH / RX-LOCKED BANDS / NIGHT VISION
static void Render_DualWatch(void) {
    char buf[24];
    uint8_t active = Factory_GetActiveVFO();
    bool is_tx = Factory_IsTX();
    uint16_t rssi = RF_GetRSSI();

    LCD_FillRect(0, 0, LCD_W, LCD_H, C_BLACK);
    DrawTopSMeterAndBatt(System_GetBattPercent(), rssi);

    // --- VFO [A] (ส่วนบน y=19..56) ---
    uint32_t fA = Factory_GetVFOFreq(0);
    LCD_DrawText(4, 19, "[A]", ThemeColor(active == 0 ? C_GREEN : C_WHITE), C_BLACK, 1);
    snprintf(buf, sizeof(buf), "%03u", Factory_GetChannelNum(0));
    LCD_DrawText(4, 28, buf, ThemeColor(C_CYAN), C_BLACK, 1);

    snprintf(buf, sizeof(buf), "%03lu.%03lu", fA / 1000000, (fA % 1000000) / 1000);
    LCD_DrawText(26, 20, buf, ThemeColor(C_WHITE), C_BLACK, 2);
    LCD_DrawText(94, 24, Factory_GetChannelName(0), ThemeColor(C_WHITE), C_BLACK, 1);

    // แถบป้ายสถานะ VFO A
    DrawBadge(4,  40, active == 0 ? "CH-A" : "VFO", C_WHITE, C_GRAY, false);
    DrawBadge(34, 40, "FM", C_WHITE, C_GRAY, false);
    DrawBadge(52, 40, "W",  C_WHITE, C_GRAY, false);
    DrawBadge(66, 40, "H",  C_WHITE, C_GRAY, false);
    DrawBadge(80, 40, GetBandString(g_ui.vfo_band[0]), C_CYAN, C_GRAY, false);
    if (g_ui.rx_locked[0]) {
        DrawBadge(104, 40, "RXL", C_WHITE, C_RED, true);
    } else {
        DrawBadge(104, 40, "SQL", C_WHITE, C_GRAY, false);
    }

    // --- แถบกลาง RX / Waveform / TX / RX-LK (y=55..82) ---
    LCD_DrawLine(0, 54, 128, 54, ThemeColor(C_DARK));
    DrawBadge(4, 62, "RX", C_WHITE, !is_tx ? C_GREEN : C_DARK, !is_tx);

    // กราฟคลื่นเสียงตรงกลาง (x=26..90)
    LCD_DrawLine(26, 67, 90, 67, ThemeColor(C_DARK));
    for (uint8_t x = 0; x < 32; x++) {
        uint8_t amp = RF_GetAudioWave(x) & 0x0F;
        LCD_DrawLine(27 + (x * 2), 67 - amp, 27 + (x * 2), 67 + amp, ThemeColor(C_GREEN));
    }

    // ด้านขวาแถบกลาง: แสดง TX/-48dBm/HIGH หรือ RX-LK (ภาพที่ 2)
    if (g_ui.rx_locked[active]) {
        DrawBadge(94, 62, "RX-LK", C_WHITE, C_RED, true);
    } else {
        DrawBadge(96, 56, "TX", C_WHITE, is_tx ? C_RED : C_DARK, is_tx);
        snprintf(buf, sizeof(buf), "-%udBm", 120 - (rssi % 80));
        LCD_DrawText(92, 67, buf, ThemeColor(C_WHITE), C_BLACK, 1);
        LCD_DrawText(96, 75, "HIGH", ThemeColor(C_AMBER), C_BLACK, 1);
    }
    LCD_DrawLine(0, 84, 128, 84, ThemeColor(C_DARK));

    // --- VFO [B] (ส่วนล่าง y=88..124) ---
    uint32_t fB = Factory_GetVFOFreq(1);
    LCD_DrawText(4, 88, "[B]", ThemeColor(active == 1 ? C_GREEN : C_WHITE), C_BLACK, 1);
    snprintf(buf, sizeof(buf), "%03u", Factory_GetChannelNum(1));
    LCD_DrawText(4, 97, buf, ThemeColor(C_CYAN), C_BLACK, 1);

    snprintf(buf, sizeof(buf), "%03lu.%03lu", fB / 1000000, (fB % 1000000) / 1000);
    LCD_DrawText(26, 89, buf, ThemeColor(C_WHITE), C_BLACK, 2);
    LCD_DrawText(94, 93, Factory_GetChannelName(1), ThemeColor(C_WHITE), C_BLACK, 1);

    // แถบป้ายสถานะ VFO B
    DrawBadge(4,  110, "VFO", C_WHITE, C_GRAY, false);
    DrawBadge(28, 110, "FM",  C_WHITE, C_GRAY, false);
    DrawBadge(46, 110, "W",   C_WHITE, C_GRAY, false);
    DrawBadge(60, 110, "H",   C_WHITE, C_GRAY, false);
    DrawBadge(74, 110, GetBandString(g_ui.vfo_band[1]), C_CYAN, C_GRAY, false);
    if (g_ui.rx_locked[1]) {
        DrawBadge(102, 110, "RXL", C_WHITE, C_RED, true);
    } else {
        DrawBadge(102, 110, "D0", C_WHITE, C_GRAY, false);
    }
}

// [ภาพที่ 3] CW MORSE RX/TX KEYER
static void Render_CWMorse(void) {
    char buf[24];
    uint32_t freq = Factory_GetVFOFreq(Factory_GetActiveVFO());
    LCD_FillRect(0, 0, LCD_W, LCD_H, C_BLACK);

    // หัวข้อแถบฟ้าด้านบน + แบตเตอรี่
    LCD_FillRect(2, 2, 96, 14, ThemeColor(0x03EF));
    snprintf(buf, sizeof(buf), "CW MORSE %03lu.%03lu", freq / 1000000, (freq % 1000000) / 1000);
    LCD_DrawText(5, 5, buf, ThemeColor(C_WHITE), ThemeColor(0x03EF), 1);
    DrawTopSMeterAndBatt(System_GetBattPercent(), 0);
    LCD_FillRect(0, 0, 100, 16, C_BLACK); // เคลียร์ทับ S-meter ด้านบน
    LCD_FillRect(2, 2, 96, 14, ThemeColor(0x03EF));
    LCD_DrawText(5, 5, buf, ThemeColor(C_WHITE), ThemeColor(0x03EF), 1);

    // ช่อง KEY
    LCD_DrawRect(2, 20, 124, 16, ThemeColor(C_GRAY));
    snprintf(buf, sizeof(buf), "KEY: %s", g_ui.cw_key_buf);
    LCD_DrawText(6, 24, buf, ThemeColor(C_AMBER), C_BLACK, 1);

    // กล่อง RX DECODED
    LCD_DrawText(4, 40, "RX DECODED:", ThemeColor(C_GRAY), C_BLACK, 1);
    LCD_DrawRect(2, 50, 124, 22, ThemeColor(C_GRAY));
    LCD_DrawText(6, 57, g_ui.cw_rx_decoded, ThemeColor(C_WHITE), C_BLACK, 1);

    // กล่อง TX REPLY (PTT/#)
    LCD_DrawText(4, 76, "TX REPLY (PTT/#):", ThemeColor(C_GRAY), C_BLACK, 1);
    LCD_DrawRect(2, 86, 124, 22, ThemeColor(C_GRAY));
    LCD_DrawText(6, 93, g_ui.cw_tx_reply, ThemeColor(C_WHITE), C_BLACK, 1);

    // แถบคำแนะนำด้านล่าง
    LCD_DrawText(4, 114, "*:CLR", ThemeColor(C_WHITE), C_BLACK, 1);
    LCD_DrawText(68, 114, "V/M:BAND", ThemeColor(C_CYAN), C_BLACK, 1);
}

// [ภาพที่ 4] TACTICAL SIGNAL RADAR
static void Render_TacticalRadar(void) {
    char buf[24];
    LCD_FillRect(0, 0, LCD_W, LCD_H, C_BLACK);
    LCD_DrawText(10, 4, "TACTICAL SIG RADAR", ThemeColor(C_AMBER), C_BLACK, 1);

    // วงกลมเรดาร์และเส้นกากบาทตรงกลาง (cx=64, cy=58)
    uint8_t cx = 64, cy = 58;
    LCD_DrawCircle(cx, cy, 38, ThemeColor(C_GREEN));
    LCD_DrawCircle(cx, cy, 24, ThemeColor(C_DARK));
    LCD_DrawCircle(cx, cy, 12, ThemeColor(C_DARK));
    LCD_DrawLine(cx - 40, cy, cx + 40, cy, ThemeColor(C_GREEN));
    LCD_DrawLine(cx, cy - 40, cx, cy + 40, ThemeColor(C_GREEN));

    // เส้นกวาดเรดาร์ + จุดเป้าหมาย (Target Blip)
    LCD_DrawLine(cx, cy, cx + 26, cy - 26, ThemeColor(C_PHOS_G));
    LCD_FillRect(cx + 16, cy - 18, 5, 5, ThemeColor(C_WHITE));

    // ค่า BRG และ PK ด้านล่าง
    snprintf(buf, sizeof(buf), "BRG:%03u", g_ui.radar_bearing);
    LCD_DrawText(6, 102, buf, ThemeColor(C_WHITE), C_BLACK, 1);
    snprintf(buf, sizeof(buf), "PK:%ddBm", g_ui.radar_peak_dbm);
    LCD_DrawText(68, 102, buf, ThemeColor(C_AMBER), C_BLACK, 1);
    LCD_DrawText(6, 114, "8(HOLD)/EXIT: BACK", ThemeColor(C_CYAN), C_BLACK, 1);
}

// [ภาพที่ 6] SYSTEM INFO
static void Render_SysInfo(void) {
    char buf[28];
    LCD_FillRect(0, 0, LCD_W, LCD_H, C_BLACK);

    // หัวข้อแถบฟ้า
    LCD_FillRect(2, 2, 124, 15, ThemeColor(0x03EF));
    LCD_DrawText(32, 6, "SYSTEM INFO", ThemeColor(C_WHITE), ThemeColor(0x03EF), 1);

    LCD_DrawText(4, 22, "MODEL  : UV-5R MINI", ThemeColor(C_WHITE), C_BLACK, 1);
    LCD_DrawText(4, 33, "HW/VER : V0.04 / V0.05", ThemeColor(C_WHITE), C_BLACK, 1);
    LCD_DrawText(4, 44, "RF/LCD : BK4819 128x128", ThemeColor(C_WHITE), C_BLACK, 1);
    LCD_DrawText(4, 55, "DEV    : nalin.k", ThemeColor(C_WHITE), C_BLACK, 1);
    LCD_DrawText(4, 66, "VERSION: 1.0.27.2(thai)", ThemeColor(C_WHITE), C_BLACK, 1);
    LCD_DrawText(4, 77, "BUILD  : 1.0.27.2-n.k", ThemeColor(C_WHITE), C_BLACK, 1);

    uint16_t mv = System_GetBattVoltageMV();
    snprintf(buf, sizeof(buf), "BAT/CH : %u.%02uV %u%% | 93CH", mv / 1000, (mv % 1000) / 10, System_GetBattPercent());
    LCD_DrawText(4, 88, buf, ThemeColor(C_WHITE), C_BLACK, 1);
    LCD_DrawText(4, 99, "RXLOCK : PRC/AIR/MAR", ThemeColor(C_AMBER), C_BLACK, 1);

    LCD_DrawLine(0, 110, 128, 110, ThemeColor(C_DARK));
    LCD_DrawText(4, 114, "EXIT: BACK", ThemeColor(C_CYAN), C_BLACK, 1);
}

// =========================================================================
// 5. Public Hooks สำหรับฝังลงใน Main Loop และ Keypad Handler ของโรงงาน
// =========================================================================

// เรียกใน Boot Sequence ของโรงงาน (ตรวจสอบการกดปุ่ม 8 ค้างตอนเปิดเครื่อง)
void CustomUI_OnBoot(bool key8_held) {
    if (key8_held) {
        g_ui.screen_mode = UI_MODE_SYS_INFO;
    } else {
        g_ui.screen_mode = UI_MODE_DUAL_WATCH;
    }
}

// เรียกในลูปวาดหน้าจอหลักของโรงงาน (แทนที่การวาดหน้าจอปกติเมื่อเปิดใช้งาน Custom UI)
bool CustomUI_RenderTask(void) {
    switch (g_ui.screen_mode) {
        case UI_MODE_DUAL_WATCH:     Render_DualWatch();     return true;
        case UI_MODE_CW_MORSE:       Render_CWMorse();       return true;
        case UI_MODE_TACTICAL_RADAR: Render_TacticalRadar(); return true;
        case UI_MODE_SYS_INFO:       Render_SysInfo();       return true;
        default:                     return false; // คืนค่า false ให้โรงงานวาดหน้าจอเดิม
    }
}

// เรียกจาก Keypad Handler ของโรงงาน (คืนค่า true ถ้าจัดการปุ่มแล้ว, false ถ้าให้โรงงานทำงานตามปกติ)
bool CustomUI_HandleKey(uint8_t key_code, bool is_long_press) {
    // ปุ่ม EXIT ใช้กลับหน้าหลัก Dual-Watch จากหน้าย่อย
    if (key_code == 13 /* KEY_EXIT */ && g_ui.screen_mode != UI_MODE_DUAL_WATCH) {
        g_ui.screen_mode = UI_MODE_DUAL_WATCH;
        return true;
    }

    // กด MENU ค้าง (Long Press) สลับธีม Night Vision (ภาพที่ 5) โดยไม่กวนปุ่ม MENU กดสั้นของโรงงาน
    if (key_code == 10 /* KEY_MENU */ && is_long_press) {
        g_ui.night_vision_green = !g_ui.night_vision_green;
        return true;
    }

    // กดเลข 8 ค้าง (Long Press) เข้า Tactical Signal Radar (ภาพที่ 4)
    if (key_code == 8 /* KEY_8 */ && is_long_press) {
        g_ui.screen_mode = (g_ui.screen_mode == UI_MODE_TACTICAL_RADAR) ? UI_MODE_DUAL_WATCH : UI_MODE_TACTICAL_RADAR;
        return true;
    }

    // หากอยู่ในหน้า CW Morse (ภาพที่ 3)
    if (g_ui.screen_mode == UI_MODE_CW_MORSE) {
        if (key_code == 14 /* KEY_STAR */) {
            memset(g_ui.cw_key_buf, 0, sizeof(g_ui.cw_key_buf));
            return true;
        }
        if (key_code == 15 /* KEY_HASH */) {
            size_t len = strlen(g_ui.cw_key_buf);
            if (len < sizeof(g_ui.cw_key_buf) - 1) {
                g_ui.cw_key_buf[len] = '.';
                g_ui.cw_key_buf[len + 1] = '\0';
            }
            return true;
        }
    }

    // ปุ่มอื่นๆ ทั้งหมด (ตัวเลข 0-9 กดสั้น, MENU กดสั้น, UP, DOWN, A/B, PTT) ส่งคืนให้ระบบโรงงานทำงานตามปกติ
    return false;
}

// API สำหรับให้ชุดคำสั่งภาครับ-ภาคส่ง (RF Module) ที่จะเพิ่มทีหลังเรียกอัปเดตสถานะหน้าจอ
void CustomUI_SetBandAndLock(uint8_t vfo, RadioBand_t band, bool rx_locked) {
    if (vfo < 2) {
        g_ui.vfo_band[vfo] = band;
        g_ui.rx_locked[vfo] = rx_locked;
    }
}

void CustomUI_SetScreenMode(CustomUIMode_t mode) {
    g_ui.screen_mode = mode;
}

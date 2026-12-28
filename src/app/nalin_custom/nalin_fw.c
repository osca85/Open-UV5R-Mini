/* ============================================================================
 * Project: Open-UV5R-Mini | Custom App: src/app/nalin_custom/nalin_fw.c
 * Ver: 1.0.27.2(thai) | Build: 1.0.27.2-n.k | Dev: nalin.k
 * ============================================================================ */
#include "app/apps.h"
#include "driver/backlight.h"
#include "driver/bk4819.h"
#include "ui/screen_apps.h"

#define COL_BLACK  0x0000u
#define COL_GREEN  0x07E0u
#define COL_DGREEN 0x0320u
#define COL_CYAN   0x07FFu
#define COL_RED    0xF800u
#define COL_GOLD   0xFEA0u

static uint16_t s_ms;
static uint8_t  s_sweep;
static uint8_t  s_nv_mode;
static uint8_t  s_tgt_x, s_tgt_y, s_tgt_life;

/* ตารางจุดวงกลมเส้นทึบบนกริด 21x19 (ไม่มีเส้นประ) */
static const int8_t COS_TBL[16] = { 8, 7, 6, 3, 0, -3, -6, -7, -8, -7, -6, -3, 0, 3, 6, 7 };
static const int8_t SIN_TBL[16] = { 0, 3, 6, 7, 8, 7, 6, 3, 0, -3, -6, -7, -8, -7, -6, -3 };

static void radar_enter(void)
{
    s_ms = 0;
    s_sweep = 0;
    s_tgt_life = 0;
    UI_GameFrame("TAC RADAR");
}

static void radar_leave(void)
{
    BACKLIGHT_NightVision(false);
}

static AppsResult_t radar_key(KEY_Code_t k)
{
    if (k == KEY_EXIT) return APPS_EXIT;
    if (k == KEY_0) {
        s_nv_mode ^= 1u;
        BACKLIGHT_NightVision(s_nv_mode != 0);
    } else if (k == KEY_UP) {
        APP_Step(+1);
    } else if (k == KEY_DOWN) {
        APP_Step(-1);
    }
    return APPS_STAY;
}

static AppsResult_t radar_tick(bool full)
{
    s_ms = (uint16_t)(s_ms + APP_TICK_MS);
    if (!full && s_ms < 120u) return APPS_STAY;
    s_ms = 0;

    if (full) UI_GameFrame("TAC RADAR");

    const uint8_t cx = 10, cy = 9;
    /* ล้างพื้นที่จอเรดาร์ */
    for (uint8_t y = 0; y < UI_GAME_H; y++) {
        for (uint8_t x = 0; x < UI_GAME_W; x++) {
            UI_GameCell(x, y, COL_BLACK);
        }
    }

    /* วาดวงกลมเรดาร์เส้นทึบ 2 ชั้น (รัศมี 4 และ 8 ช่อง) */
    for (uint8_t i = 0; i < 16; i++) {
        UI_GameCell((uint8_t)(cx + COS_TBL[i] / 2), (uint8_t)(cy + SIN_TBL[i] / 2), COL_DGREEN);
        UI_GameCell((uint8_t)(cx + COS_TBL[i]),     (uint8_t)(cy + SIN_TBL[i]),     COL_GREEN);
    }

    /* วาดเส้นกวาดเรดาร์หมุน 16 ทิศทาง */
    s_sweep = (uint8_t)((s_sweep + 1u) & 0x0Fu);
    for (uint8_t r = 1; r <= 8; r++) {
        uint8_t sx = (uint8_t)(cx + (COS_TBL[s_sweep] * r) / 8);
        uint8_t sy = (uint8_t)(cy + (SIN_TBL[s_sweep] * r) / 8);
        UI_GameCell(sx, sy, COL_CYAN);
    }

    /* อ่านความแรงสัญญาณ RSSI จริงจากชิป BK4819 เพื่อแสดงจุดแดงเป้าหมาย */
    int16_t dbm = BK4819_RssiDbm();
    if (dbm > -112) {
        int16_t dist = (int16_t)((-45 - dbm) / 9);
        if (dist < 1) dist = 1;
        if (dist > 8) dist = 8;
        s_tgt_x = (uint8_t)(cx + (COS_TBL[s_sweep] * dist) / 8);
        s_tgt_y = (uint8_t)(cy + (SIN_TBL[s_sweep] * dist) / 8);
        s_tgt_life = 12;
    }

    if (s_tgt_life > 0) {
        s_tgt_life--;
        UI_GameCell(s_tgt_x, s_tgt_y, COL_RED);
    }

    /* แสดงค่าความแรงสัญญาณ dBm ด้านล่างจอ */
    char line[22];
    char *p = line;
    *p++ = 'S'; *p++ = 'I'; *p++ = 'G'; *p++ = ':'; *p++ = ' ';
    p = APPS_PutInt(p, dbm);
    *p++ = ' '; *p++ = 'd'; *p++ = 'B'; *p++ = 'm'; *p = 0;
    UI_GameScore(line);

    return APPS_STAY;
}

const AppDef_t APP_NALIN_RADAR = {
    "TAC RADAR", radar_enter, radar_key, radar_tick, radar_leave,
    false, true, "UP/DN:STEP 0:NV\nEXIT:BACK", 0
};

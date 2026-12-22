/* nalinv_shared.h - nalin.k | VERSION: 1.0.27.2(thai) | BUILD: 1.0.27.2-n.k */
#ifndef NALINV_SHARED_H
#define NALINV_SHARED_H

#include <stdbool.h>
typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;

#define FW_APP_NAME    "nalin.k"
#define FW_VERSION_STR "1.0.27.2(thai)"
#define FW_BUILD_STR   "1.0.27.2-n.k"

#define COL_BLACK   0x0000
#define COL_WHITE   0xFFFF
#define COL_GREEN   0x07E0
#define COL_RED     0xF800
#define COL_AMBER   0xFD20
#define COL_CYAN    0x07FF

typedef struct {
    bool menu_open;
    bool night_vision;
    uint8_t menu_idx;
    uint16_t save_toast_tmr;
    uint32_t morse_wpm;
} nalin_sys_t;

extern nalin_sys_t nalin_sys;

uint16_t nalin_theme_col(uint16_t col);
void nalin_filled_badge(int x, int y, int w, const char *txt, uint16_t col);
void nalin_draw_vband_scope(void);
void nalin_draw_menu(void);
void nalin_mod_morse_init(void);
void nalin_mod_morse_send(const char *msg);
void nalin_mod_sysinfo_draw(void);
void nalin_mod_tactical_toggle_nv(void);

#endif

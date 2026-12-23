/* nalinv_main.c - Core UI & Menu for nalin.k */
#include "nalinv_shared.h"

nalin_sys_t nalin_sys = {
    .menu_open = false,
    .night_vision = false,
    .menu_idx = 0,
    .save_toast_tmr = 0,
    .morse_wpm = 15
};

uint16_t nalin_theme_col(uint16_t col) {
    if (nalin_sys.night_vision) {
        return COL_RED;
    }
    return col;
}

void nalin_filled_badge(int x, int y, int w, const char *txt, uint16_t col) {
    (void)x; (void)y; (void)w; (void)txt; (void)col;
}

void nalin_draw_vband_scope(void) {
}

void nalin_draw_menu(void) {
    if (!nalin_sys.menu_open) return;
}

/* Airband AM Display & RX-Only Handler for 108-137 MHz */
bool nalin_is_airband_am(uint32_t freq_hz) {
    return (freq_hz >= 108000000UL && freq_hz <= 137000000UL);
}

void nalin_draw_airband_info(int x, int y, uint32_t freq_hz) {
    if (nalin_is_airband_am(freq_hz)) {
        // Draw AM badge and Airband indicator
        nalin_filled_badge(x, y, 24, "AM", COL_AMBER);
    }
}

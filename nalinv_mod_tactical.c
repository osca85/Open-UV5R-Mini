/* nalinv_mod_tactical.c - Tactical & Night Vision */
#include "nalinv_shared.h"

void nalin_mod_tactical_toggle_nv(void) {
    nalin_sys.night_vision = !nalin_sys.night_vision;
    nalin_sys.save_toast_tmr = 30;
}

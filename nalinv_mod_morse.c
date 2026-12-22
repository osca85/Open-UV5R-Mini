/* nalinv_mod_morse.c - CW Morse Module */
#include "nalinv_shared.h"

void nalin_mod_morse_init(void) {
    nalin_sys.morse_wpm = 15;
}

void nalin_mod_morse_send(const char *msg) {
    (void)msg;
}

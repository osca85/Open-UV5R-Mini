__attribute__((used))
void NalinFW_Entry_Boot(bool key8_held_at_boot)
{
    GPIO_ConfigOutput(PIN_BK4819_SCK, false);
    GPIO_ConfigOutput(PIN_BK4819_SDATA, false);
    GPIO_ConfigOutput(PIN_BK4819_SCN, true);

    GPIO_ConfigOutput(PIN_LCD_CS, true);
    GPIO_ConfigOutput(PIN_LCD_SCK, false);
    GPIO_ConfigOutput(PIN_LCD_MOSI, false);

    gState.initialized = true;
    gState.dirty = true;
    ApplyBandConfiguration(BAND_VHF);

    gState.active_screen = key8_held_at_boot ? SCREEN_SYS_INFO : SCREEN_MAIN_UI;
    gState.last_draw_ms = 0;
}

__attribute__((used))
bool NalinFW_Entry_Key(uint8_t key, uint16_t hold_ms, bool is_release)
{
    if (!is_release) return false;

    /* EXIT cancels digit input or returns to Main UI */
    if (key == KEY_EXIT) {
        if (gState.digit_count > 0) {
            gState.digit_count = 0;
            gState.dirty = true;
            return true;
        }
        if (gState.active_screen != SCREEN_MAIN_UI) {
            gState.active_screen = SCREEN_MAIN_UI;
            gState.dirty = true;
            return true;
        }
    }

    if (key == KEY_PTT && gState.tx_locked) {
        return true;
    }

    /* CW Morse Screen Keyer (# or PTT taps, * clears) */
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
            return true;
        }
        if (key == KEY_STAR) {
            gState.cw_key_len = 0;
            gState.cw_key_seq[0] = '\0';
            gState.cw_sym_len = 0;
            gState.cw_cur_symbol[0] = '\0';
            gState.cw_tx_len = 0;
            gState.cw_tx_reply[0] = '\0';
            gState.dirty = true;
            return true;
        }
    }

    /* Long Hold # (KEY_F) >= 2000ms: Cycle Bands (VHF -> HAM -> UHF -> AIR -> MAR) */
    if (key == KEY_F && hold_ms >= 2000) {
        ApplyBandConfiguration((RadioBand_t)((gState.current_band + 1) % BAND_COUNT));
        return true;
    }

    /* Long Hold MENU >= 2000ms: Cycle Night Vision Themes */
    if (key == KEY_MENU && hold_ms >= 2000) {
        gState.nv_mode = (NightVision_t)((gState.nv_mode + 1) % NV_COUNT);
        gState.dirty = true;
        return true;
    }

    /* Long Hold KEY 8 >= 1200ms: Toggle Tactical RSSI Radar */
    if (key == KEY_8 && hold_ms >= 1200) {
        gState.active_screen = (gState.active_screen == SCREEN_TAC_RADAR) ? SCREEN_MAIN_UI : SCREEN_TAC_RADAR;
        gState.dirty = true;
        return true;
    }

    /* Long Hold KEY 0 >= 1500ms: Open CW Morse RX/TX */
    if (key == KEY_0 && hold_ms >= 1500) {
        gState.active_screen = SCREEN_CW_MORSE;
        gState.dirty = true;
        return true;
    }

    /* Main Screen Controls */
    if (gState.active_screen == SCREEN_MAIN_UI) {
        /* Short Press PTT2 or MENU: Switch Active VFO [A] <-> [B] */
        if ((key == KEY_AB || key == KEY_MENU) && hold_ms < 500) {
            gState.active_vfo ^= 1;
            gState.digit_count = 0;
            TuneActiveVfoToHardware();
            return true;
        }
        /* UP / DOWN: Step Active VFO Frequency */
        if (key == KEY_UP) {
            gState.vfo_freq[gState.active_vfo] += gState.step_10hz;
            TuneActiveVfoToHardware();
            return true;
        }
        if (key == KEY_DOWN) {
            if (gState.vfo_freq[gState.active_vfo] > 10800000u) {
                gState.vfo_freq[gState.active_vfo] -= gState.step_10hz;
                TuneActiveVfoToHardware();
            }
            return true;
        }
        /* Direct 6-Digit Frequency Entry (Keys 0..9) */
        if (key <= KEY_9 && hold_ms < 800) {
            if (gState.digit_count < 6) {
                gState.digit_buf[gState.digit_count++] = key;
                gState.dirty = true;
            }
            if (gState.digit_count == 6) {
                uint32_t mhz = (uint32_t)gState.digit_buf[0] * 100u +
                               (uint32_t)gState.digit_buf[1] * 10u +
                               (uint32_t)gState.digit_buf[2];
                uint32_t khz = (uint32_t)gState.digit_buf[3] * 100u +
                               (uint32_t)gState.digit_buf[4] * 10u +
                               (uint32_t)gState.digit_buf[5];
                uint32_t new_freq = (mhz * 100000u) + (khz * 100u);
                if (new_freq >= 10800000u && new_freq <= 52000000u) {
                    gState.vfo_freq[gState.active_vfo] = new_freq;
                    gState.tx_locked = (new_freq >= 10800000u && new_freq < 13600000u);
                    TuneActiveVfoToHardware();
                }
                gState.digit_count = 0;
            }
            return true;
        }
    }

    return false;
}

__attribute__((used))
void NalinFW_Entry_Loop(void)
{
    if (!gState.initialized) {
        NalinFW_Entry_Boot(false);
    }

    uint32_t now_ms = SYSTEM_Ms();
    uint8_t cur_key = ScanBoardKeypad();
    gState.is_tx_active = (cur_key == KEY_PTT && !gState.tx_locked);

    if (cur_key != KEY_NONE && gState.last_key == KEY_NONE) {
        gState.last_key = cur_key;
        gState.key_down_ms = now_ms;
    } else if (cur_key == KEY_NONE && gState.last_key != KEY_NONE) {
        uint16_t hold = (uint16_t)(now_ms - gState.key_down_ms);
        NalinFW_Entry_Key(gState.last_key, hold, true);
        gState.last_key = KEY_NONE;
    }

    /* Auto-decode CW Morse letter after 700ms pause */
    if (gState.active_screen == SCREEN_CW_MORSE && gState.cw_sym_len > 0 &&
        (now_ms - gState.cw_last_tap_ms >= 700u)) {
        char decoded = DecodeMorseSymbol((const char *)gState.cw_cur_symbol);
        if (gState.cw_tx_len < 19) {
            gState.cw_tx_reply[gState.cw_tx_len++] = decoded;
            gState.cw_tx_reply[gState.cw_tx_len] = '\0';
        }
        if (gState.cw_key_len < 16) {
            gState.cw_key_seq[gState.cw_key_len++] = ' ';
            gState.cw_key_seq[gState.cw_key_len] = '\0';
        }
        gState.cw_sym_len = 0;
        gState.cw_cur_symbol[0] = '\0';
        gState.dirty = true;
    }

    if (gState.dirty || (now_ms - gState.last_draw_ms >= 65u)) {
        gState.last_draw_ms = now_ms;
        switch (gState.active_screen) {
            case SCREEN_MAIN_UI:   RenderMainUI();      break;
            case SCREEN_TAC_RADAR: RenderTacticalRadar(); break;
            case SCREEN_CW_MORSE:  RenderCwMorse();     break;
            case SCREEN_SYS_INFO:  RenderSystemInfo();  break;
            default:               RenderMainUI();      break;
        }
    }
}

/* Factory Display System Overrides */
__attribute__((used)) void UI_DisplayWelcome(void) { NalinFW_Entry_Boot(false); }
__attribute__((used)) void UI_DisplayMain(void)    { NalinFW_Entry_Loop(); }
__attribute__((used)) void UI_Update(void)         { NalinFW_Entry_Loop(); }
__attribute__((used)) void GUI_SelectNextDisplay(uint8_t mode) { (void)mode; NalinFW_Entry_Loop(); }
/* EOF */

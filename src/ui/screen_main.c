unsigned char g_sng_toggle = 0;
/* Open-UV5R-Mini: Stable TX + Bright NV + Green Radar + Gov/Ham/UHF450 + SYSTEM INFO (nalin.k) */
#include "ui/screen_main.h"
#include "driver/st7735s.h"
#include "ui/helper.h"
#include "ui/icons.h"
#include "ui/status.h"
#include "ui/theme.h"
#include "ui/userfont.h"
#include "ui/font9x12.h"
#include "ui/font6x6.h"

uint8_t g_nv_mode = 0;
uint8_t g_tac_view = 0;
uint8_t g_sysinfo_mode = 0;

static bool s_has_shown = false;
static uint8_t s_last_nv = 0xFF;

void UI_ForceRedraw(void)
{
	s_has_shown = false;
}

void UI_ToggleNightVision(void)
{
	g_nv_mode = (g_nv_mode == 0u) ? 1u : 0u;
	s_last_nv = 0xFF;
	s_has_shown = false;
}

void UI_CycleNightVisionColor(void)
{
	if (g_nv_mode > 0u) {
		g_nv_mode = (g_nv_mode == 1u) ? 2u : 1u;
		s_last_nv = 0xFF;
		s_has_shown = false;
	}
}

void UI_CycleTacticalMode(void)
{
	g_tac_view = (g_tac_view == 1u) ? 0u : 1u;
	g_sysinfo_mode = (g_tac_view == 3u) ? 1u : 0u;
	s_has_shown = false;
}

void UI_SetSystemInfo(uint8_t enable)
{
	g_sysinfo_mode = enable;
	g_tac_view = enable ? 3u : 0u;
	s_has_shown = false;
}

typedef struct {
	uint16_t bg;
	uint16_t panel;
	uint16_t border;
	uint16_t text;
	uint16_t accent;
	uint16_t rx;
	uint16_t warn;
	uint16_t tx;
	uint16_t dim;
} ThemePalette_t;

static const ThemePalette_t PALETTES[4] = {
	{ 0x0841, 0x18E3, 0x52AA, 0xFFFF, 0x1C97, 0x46EC, 0xFD20, 0x07E0, 0x39E7 },
	{ 0x0220, 0x03E0, 0x07E0, 0x87F0, 0x05A0, 0xB7F6, 0xDFE0, 0x07E0, 0x0480 },
	{ 0x3800, 0x0320, 0xB800, 0xFD2A, 0xA800, 0xFEA0, 0xFFE0, 0x07E0, 0x7000 },
	{ 0x3980, 0x6280, 0xBCE0, 0xFF6A, 0xAC80, 0xFFE0, 0xFFFF, 0xFC00, 0x7300 }
};

static UiMain_t s_shown;
static uint8_t s_last_view = 0xFF;
static uint8_t s_last_sys = 0xFF;
static uint8_t s_wave_tick = 0;

static const uint8_t ICON_PLANE[8] = { 0x18, 0x18, 0x3C, 0xFF, 0xFF, 0x18, 0x3C, 0x18 };
static const uint8_t ICON_SHIP[8]  = { 0x08, 0x1C, 0x1C, 0x08, 0xFF, 0x7E, 0x3C, 0x00 };

static const int8_t ECG_LUT[64] = {
     0,  0,  2,  3,  2,  0,  0, -3, 10, -8,  4,  0,  0,  3,  4,  2,
     0,  0,  0, -2,  8, -6,  3,  0,  1,  2,  1,  0, -3, 10, -9,  5,
     0,  0,  2,  3,  1,  0, -2,  9, -7,  4,  0,  0,  3,  4,  2,  0,
     0, -3, 10, -8,  3,  0,  2,  3,  1,  0, -2,  7, -5,  2,  0,  0
};

static const int8_t SIN16[16] = { 0, 12, 22, 29, 32, 29, 22, 12, 0, -12, -22, -29, -32, -29, -22, -12 };
static const int8_t COS16[16] = { -32, -29, -22, -12, 0, 12, 22, 29, 32, 29, 22, 12, 0, -12, -22, -29 };

static uint8_t s_radar_angle = 0;
static int8_t s_radar_peaks[16];
static uint8_t s_cw_ticks = 0;
static uint8_t s_cw_gap = 0;
static uint8_t s_cw_code = 1;
static char s_cw_buf[19] = "READY CW RX...    ";

static bool str_eq(const char *a, const char *b)
{
	while (*a && *b) {
		if (*a++ != *b++) return false;
	}
	return (*a == *b);
}

static bool side_eq(const UiSide_t *a, const UiSide_t *b)
{
	return a->freq == b->freq &&
	       a->state == b->state &&
	       a->meter == b->meter &&
	       a->squelch == b->squelch &&
	       a->high_power == b->high_power &&
	       a->narrow == b->narrow &&
	       a->am == b->am &&
	       a->wfm == b->wfm &&
	       a->rx_only == b->rx_only &&
	       str_eq(a->label, b->label);
}

static char decode_morse(uint8_t code)
{
	switch (code) {
	case 0x05: return 'A'; case 0x18: return 'B'; case 0x1A: return 'C'; case 0x0C: return 'D';
	case 0x02: return 'E'; case 0x12: return 'F'; case 0x0E: return 'G'; case 0x10: return 'H';
	case 0x04: return 'I'; case 0x17: return 'J'; case 0x0D: return 'K'; case 0x14: return 'L';
	case 0x07: return 'M'; case 0x06: return 'N'; case 0x0F: return 'O'; case 0x16: return 'P';
	case 0x1D: return 'Q'; case 0x0A: return 'R'; case 0x08: return 'S'; case 0x03: return 'T';
	case 0x09: return 'U'; case 0x11: return 'V'; case 0x0B: return 'W'; case 0x19: return 'X';
	case 0x1B: return 'Y'; case 0x1C: return 'Z';
	case 0x3F: return '0'; case 0x2F: return '1'; case 0x27: return '2'; case 0x23: return '3';
	case 0x21: return '4'; case 0x20: return '5'; case 0x30: return '6'; case 0x38: return '7';
	case 0x3C: return '8'; case 0x3E: return '9';
	default: return '?';
	}
}

static void push_cw_char(char ch)
{
	for (uint8_t i = 0; i < 17; i++) s_cw_buf[i] = s_cw_buf[i + 1];
	s_cw_buf[17] = ch;
	s_cw_buf[18] = 0;
}

static void draw_icon8x8(const uint8_t *bmp, uint8_t x, uint8_t y, uint16_t fg, uint16_t bg)
{
	for (uint8_t r = 0; r < 8; r++) {
		uint8_t row = bmp[r];
		for (uint8_t c = 0; c < 8; c++) {
			uint16_t col = (row & (0x80u >> c)) ? fg : bg;
			ST7735S_FillRect((uint8_t)(x + c), (uint8_t)(y + r), 1, 1, col);
		}
	}
}

char *UI_FormatFreq(char *b, uint32_t f)
{
	uint32_t mhz = f / 100000u, rest = f % 100000u;
	char *p = b;

	if (mhz >= 1000) *p++ = (char)('0' + mhz / 1000);
	*p++ = mhz >= 100 ? (char)('0' + mhz / 100 % 10) : ' ';
	*p++ = (char)('0' + mhz / 10 % 10);
	*p++ = (char)('0' + mhz % 10);
	*p++ = '.';
	for (uint32_t d = 10000u; d > (mhz >= 1000 ? 1u : 0u); d /= 10)
		*p++ = (char)('0' + rest / d % 10);
	*p = 0;
	return b;
}

static const char *classify_special_band(uint32_t freq_hz, bool *is_locked, uint8_t *icon_type)
{
*is_locked = false;
*icon_type = 0;
if (freq_hz >= 10800000 && freq_hz < 13600000) { *icon_type = 1; return "AIR"; }
if (freq_hz >= 15600000 && freq_hz <= 16202500) { *icon_type = 2; return "MAR"; }
if (freq_hz >= 14400000 && freq_hz <= 14600000) return "HAM";
if (freq_hz >= 13600000 && freq_hz < 17400000) return "GOV-V";
if (freq_hz >= 40000000 && freq_hz <= 52000000) return "GOV-U";
return "OPEN";
}
static void draw_box_tag(uint8_t x, uint8_t y, uint8_t w, const char *txt, uint16_t fill, uint16_t fg, uint16_t border)
{
	ST7735S_FillRect(x, y, w, 9, fill);
	ST7735S_FillRect(x, y, w, 1, border);
	ST7735S_FillRect(x, (uint8_t)(y + 8), w, 1, border);
	ST7735S_FillRect(x, y, 1, 9, border);
	ST7735S_FillRect((uint8_t)(x + w - 1), y, 1, 9, border);

	uint8_t n = 0;
	while (txt[n]) n++;
	uint8_t tx = (w > n * 6u) ? (uint8_t)(x + (w - n * 6u) / 2u) : (uint8_t)(x + 1u);
	UI_PrintString6x6(txt, tx, (uint8_t)(y + 2), fg, fill);
}

static void draw_sysinfo_view(const UiMain_t *v, bool full)
{
	uint16_t bg = 0x0000;
	uint16_t cyan = 0x5FE8;
	uint16_t white = 0xFFFF;
	uint16_t gold = 0xFD20;
	uint16_t green = 0x46EC;

	if (full) {
		ST7735S_FillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, bg);
		UI_PrintString6x6("SYSTEM INFO", 31, 6, cyan, bg);
		ST7735S_FillRect(6, 15, 116, 1, 0x39E7);

		UI_PrintString6x6("MODEL : UV-5R MINI", 4, 21, white, bg);
		UI_PrintString6x6("HW/VER: V0.04 / V0.05", 4, 32, white, bg);
		UI_PrintString6x6("RF/LCD: BK4819 128x128", 4, 43, white, bg);
		UI_PrintString6x6("DEV   : nalin.k", 4, 54, gold, bg);
		UI_PrintString6x6("VERSION: 1.0.27.2(thai)", 4, 65, white, bg);
		UI_PrintString6x6("BUILD : 1.0.27.2-n.k", 4, 76, white, bg);
		UI_PrintString6x6("TX  : ALL BAND OPEN", 4, 98, green, bg);
		UI_PrintString6x6("PRESS EXIT: BACK", 16, 114, cyan, bg);
	}

	uint8_t pct = (v->battery <= 4u) ? (uint8_t)(v->battery * 25u) : v->battery;
	if (pct > 100u) pct = 100u;
	uint16_t mv = (uint16_t)(640u + (pct * 200u) / 100u);

	char bat_line[24] = "BAT/CH: 7.40V 100% 93CH";
	bat_line[8]  = (char)('0' + (mv / 100u) % 10u);
	bat_line[10] = (char)('0' + (mv / 10u) % 10u);
	bat_line[11] = (char)('0' + mv % 10u);
	bat_line[14] = (pct >= 100u) ? '1' : ' ';
	bat_line[15] = (pct >= 10u) ? (char)('0' + (pct / 10u) % 10u) : ' ';
	bat_line[16] = (char)('0' + pct % 10u);
	UI_PrintString6x6(bat_line, 4, 87, white, bg);
}

static void draw_top_bar(const UiMain_t *v, const ThemePalette_t *p, bool full)
{
	if (full) {
		ST7735S_FillRect(0, 0, LCD_WIDTH, 14, p->bg);
		ST7735S_FillRect(2, 13, 124, 1, p->border);
	}

	if (!v->single) {
		ST7735S_FillRect(2, 2, 48, 9, p->rx);
		UI_PrintString6x6("DUALBAND", 2, 3, p->bg, p->rx);
	} else {
		ST7735S_FillRect(2, 2, 48, 9, p->bg);
	}

	uint32_t act_freq = v->side[v->active].freq;
	if (act_freq >= 10800000u && act_freq < 13600000u) {
		ST7735S_FillRect(53, 2, 22, 9, p->warn);
		UI_PrintString6x6("AIR", 55, 3, p->bg, p->warn);
	} else if (act_freq >= 15600000u && act_freq <= 16300000u) {
		ST7735S_FillRect(53, 2, 22, 9, p->rx);
		UI_PrintString6x6("MAR", 55, 3, p->bg, p->rx);
	} else {
		ST7735S_FillRect(53, 2, 22, 9, p->bg);
	}

	if (g_nv_mode > 0) {
		ST7735S_FillRect(78, 2, 20, 9, p->warn);
		UI_PrintString6x6("NV", 82, 3, p->bg, p->warn);
	} else {
		ST7735S_FillRect(78, 2, 20, 9, p->bg);
	}

	ST7735S_FillRect(104, 2, 21, 9, p->bg);
	ST7735S_FillRect(104, 2, 21, 1, p->text);
	ST7735S_FillRect(104, 10, 21, 1, p->text);
	ST7735S_FillRect(104, 2, 1, 9, p->text);
	ST7735S_FillRect(124, 2, 1, 9, p->text);
	ST7735S_FillRect(125, 4, 2, 5, p->text);

	uint8_t level = v->battery;
	if (level > 4u) level = (uint8_t)(level / 25u);
	if (level > 4u) level = 4u;
	uint16_t bat_col = v->battery_low ? p->tx : p->rx;
	for (uint8_t i = 0; i < 4; i++) {
		uint16_t c = (i < level) ? bat_col : p->bg;
		ST7735S_FillRect((uint8_t)(106 + i * 4 + (i > 0 ? 1 : 0)), 4, 3, 5, c);
	}
}

static void draw_vfo_block(const UiMain_t *v, const ThemePalette_t *p, uint8_t side, uint8_t y, bool full)
{
	const UiSide_t *s = &v->side[side];
	bool is_active = (v->active == side);
	char fbuf[12];

	if (full) ST7735S_FillRect(0, y, LCD_WIDTH, 31, p->bg);

	uint16_t tag_c = is_active ? ((side == 0) ? p->rx : p->warn) : p->text;
	UI_PrintString6x6(side == 0 ? "[A]" : "[B]", 2, y, tag_c, p->bg);

	char ch_title[16];
	const char *src_name = s->label[0] ? s->label : (side == 0 ? "VFO-A" : "VFO-B");
	uint8_t j = 0;
	while (src_name[j] && j < 14) {
		ch_title[j] = src_name[j];
		j++;
	}
	while (j < 14) {
		ch_title[j++] = ' ';
	}
	ch_title[14] = 0;
	UI_PrintString6x6(ch_title, 22, y, is_active ? p->rx : p->text, p->bg);

	bool is_locked = false;
	uint8_t icon_type = 0;
	const char *band_tag = classify_special_band(s->freq, &is_locked, &icon_type);

	if (icon_type == 1) {
		draw_icon8x8(ICON_PLANE, 116, y, p->warn, p->bg);
	} else if (icon_type == 2) {
		draw_icon8x8(ICON_SHIP, 116, y, p->rx, p->bg);
	} else {
		ST7735S_FillRect(116, y, 8, 8, p->bg);
	}

	uint16_t fc = (s->state == UI_STATE_TX) ? 0xF800 : (s->state == UI_STATE_RX) ? p->rx : (g_nv_mode ? p->text : 0xFFE0);
if (is_active && v->entry[0]) {
UI_PrintString(v->entry, 16, (uint8_t)(y + 8), p->warn, p->bg, 1); UI_PrintString(v->entry, 17, (uint8_t)(y + 8), p->warn, p->bg, 1);
} else {
const char *freq_str = UI_FormatFreq(fbuf, s->freq);
char std_freq[12];
unsigned k = 0;
for (unsigned i = 0; freq_str[i] && k < 10; i++) {
if (freq_str[i] != ' ') std_freq[k++] = freq_str[i];
}
while (k < 10) std_freq[k++] = ' ';
std_freq[10] = 0;
UI_PrintString(std_freq, 16, (uint8_t)(y + 8), fc, p->bg, 1); UI_PrintString(std_freq, 17, (uint8_t)(y + 8), fc, p->bg, 1);
}

	const char *b0 = (side == 0) ? (s->label[0] ? "MEM-A" : "VFO-A") : (s->label[0] ? "MEM-B" : "VFO-B");
	const char *b1 = s->wfm ? "WFM" : (s->am ? "AM" : "FM");
	const char *b2 = s->narrow ? "N" : "W";
	const char *b3 = s->high_power ? "H" : "L";
	char b5[4] = "SQ0";
	b5[2] = (char)('0' + (s->squelch % 10u));

	const char *btns[6] = { b0, b1, b2, b3, band_tag, b5 };
	const uint8_t widths[6] = { 31, 16, 10, 10, 31, 20 };
	uint8_t bx = 2;

	for (uint8_t i = 0; i < 6; i++) {
		uint16_t bg = (i == 4 && (is_active || icon_type > 0)) ? p->accent : p->panel;
		draw_box_tag(bx, (uint8_t)(y + 21), widths[i], btns[i], bg, p->text, p->border);
		bx = (uint8_t)(bx + widths[i] + 1);
	}
}

static void draw_mid_scope(const UiMain_t *v, const ThemePalette_t *p, bool full)
{
	const UiSide_t *act = &v->side[v->active];
	bool rx_a = (v->side[0].state == UI_STATE_RX);
	bool rx_b = (v->side[1].state == UI_STATE_RX);
	bool is_rx = (rx_a || rx_b);
	bool is_tx = (v->side[0].state == UI_STATE_TX || v->side[1].state == UI_STATE_TX);
	bool is_locked = false;
	uint8_t icon_type = 0;
	classify_special_band(act->freq, &is_locked, &icon_type);
	bool tx_locked = is_locked;
	uint8_t y = 48;

	if (full) {
		ST7735S_FillRect(0, y, LCD_WIDTH, 24, p->bg);
		ST7735S_FillRect(2, y, 124, 1, p->border);
		ST7735S_FillRect(2, (uint8_t)(y + 23), 124, 1, p->border);
	}

	bool state_changed = full ||
	                     (v->side[0].state != s_shown.side[0].state) ||
	                     (v->side[1].state != s_shown.side[1].state) ||
	                     (v->active != s_shown.active) ||
	                     (act->freq != s_shown.side[s_shown.active].freq) ||
	                     (act->high_power != s_shown.side[s_shown.active].high_power);

	if (state_changed) {
		uint16_t rx_bg = is_rx ? p->rx : 0x0320;
		uint16_t rx_fg = is_rx ? p->bg : p->text;
		const char *rx_lbl = rx_a ? "RXA" : (rx_b ? "RXB" : "RX ");
		ST7735S_FillRect(2, (uint8_t)(y + 2), 19, 9, rx_bg);
		UI_PrintString6x6(rx_lbl, 3, (uint8_t)(y + 4), rx_fg, rx_bg);

		uint16_t tx_bg = is_tx ? p->tx : (tx_locked ? p->warn : 0x0320);
		uint16_t tx_fg = (tx_locked && !is_tx) ? p->bg : p->text;
		const char *tx_label = is_tx ? (act->high_power ? "TX-H" : "TX-L") : (tx_locked ? "LOCK" : "TX");
		uint8_t tx_x = (is_tx || (tx_locked && !is_tx)) ? 97u : 103u;
		ST7735S_FillRect(93, (uint8_t)(y + 2), 32, 8, tx_bg);
		UI_PrintString6x6(tx_label, tx_x, (uint8_t)(y + 3), tx_fg, tx_bg);
		UI_PrintString6x6(act->high_power ? "HIGH" : "LOW ", 96, (uint8_t)(y + 17), act->high_power ? p->warn : p->rx, p->bg);
	}

	uint8_t wx = 22, ww = 68, wy_mid = (uint8_t)(y + 12);
	if (is_rx || is_tx) {
		s_wave_tick = (uint8_t)((s_wave_tick + 2u) & 63u);
		uint16_t wave_col = is_tx ? 0xF800 : 0x04FF;
		int8_t d0 = ECG_LUT[s_wave_tick & 63u];
		if (is_tx) { int16_t amp = (int16_t)d0 * 2; d0 = (amp > 9) ? 9 : ((amp < -9) ? -9 : (int8_t)amp); }
		int8_t prev_y = (int8_t)(wy_mid - d0);

		for (uint8_t i = 0; i < ww; i++) {
			ST7735S_FillRect((uint8_t)(wx + i), (uint8_t)(y + 2), 1, 20, p->bg);
			int8_t dy = ECG_LUT[(i + s_wave_tick) & 63u];
			if (is_tx) { int16_t amp = (int16_t)dy * 2; dy = (amp > 9) ? 9 : ((amp < -9) ? -9 : (int8_t)amp); }
			int8_t cur_y = (int8_t)(wy_mid - dy);

			uint8_t y_top = (cur_y < prev_y) ? (uint8_t)cur_y : (uint8_t)prev_y;
			uint8_t h_seg = (cur_y < prev_y) ? (uint8_t)(prev_y - cur_y + 1) : (uint8_t)(cur_y - prev_y + 1);
			if (y_top < (uint8_t)(y + 2)) y_top = (uint8_t)(y + 2);
			if (y_top + h_seg > (uint8_t)(y + 22)) h_seg = (uint8_t)(y + 22 - y_top);

static const int8_t W16[16]={0,1,2,1,0,-2,9,-7,2,0,1,3,2,1,0,0}; uint8_t hd=(uint8_t)((s_wave_tick*2u)%ww); uint8_t px=is_tx?(uint8_t)(wx+i):(uint8_t)(wx+ww-1u-i); int8_t wv=W16[(i+(s_wave_tick>>2))&15u]; uint8_t wy=(uint8_t)(wy_mid-wv); if(i==hd){ST7735S_FillRect((uint8_t)(px>0?px-1:px),(uint8_t)(wy-1),3,3,0xFFFF);}else if(i<hd){uint8_t pwy=(i>0)?(uint8_t)(wy_mid-W16[(i-1u)&15u]):wy_mid; uint8_t yt=(wy<pwy)?wy:pwy; uint8_t hs=(wy<pwy)?(uint8_t)(pwy-wy+2):(uint8_t)(wy-pwy+2); ST7735S_FillRect(px,yt,1,hs,wave_col);}
			prev_y = cur_y;
		}
	} else if (state_changed) {
		ST7735S_FillRect(wx, (uint8_t)(y + 2), ww, 20, p->bg);
	}

	if (state_changed || act->meter != s_shown.side[s_shown.active].meter) {
		char dbm[8] = "-120dB";
		if (act->meter > 0) {
			int val = 120 - (act->meter * 6);
			if (val < 30) val = 30;
			dbm[1] = (val >= 100) ? '1' : ' ';
			dbm[2] = (char)('0' + (val / 10) % 10);
			dbm[3] = (char)('0' + val % 10);
		}
		UI_PrintString6x6(dbm, 91, (uint8_t)(y + 11), p->text, p->bg);
	}
}

static void draw_single_full_view(const UiMain_t *v, const ThemePalette_t *p, bool full) { static const int8_t W16[16]={0,1,2,1,0,-2,9,-7,2,0,1,3,2,1,0,0}; const UiSide_t *act = &v->side[v->active]; char fbuf[12]; bool is_tx = (act->state == UI_STATE_TX), is_rx = (act->state == UI_STATE_RX); bool is_air = (act->freq >= 10800000u && act->freq < 13600000u); bool is_mar = (act->freq >= 15600000u && act->freq <= 16202500u); bool nv = (g_nv_mode > 0); uint16_t nvc = (g_nv_mode == 2) ? 0xF800 : ((g_nv_mode == 3) ? 0x04FF : 0x87F0); if (full) { ST7735S_FillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, 0x0000); UI_PrintString6x6("S 1 3 5 7 9 +30", 2, 2, nv ? nvc : 0xFFFF, 0x0000); ST7735S_FillRect(106, 3, 18, 8, nv ? nvc : 0xFFFF); ST7735S_FillRect(124, 5, 2, 4, nv ? nvc : 0xFFFF); ST7735S_FillRect(108, 5, 14, 4, nv ? nvc : 0x07E0); } int16_t m = act->meter; for (uint8_t b = 0; b < 10; b++) { uint16_t bc = (b < m) ? ((b < 6) ? 0x07E0 : ((b < 8) ? 0xFFE0 : 0xF800)) : 0x2104; ST7735S_FillRect((uint8_t)(12 + b * 6), 9, 5, 3, nv ? (b < m ? nvc : 0x0000) : bc); } static uint32_t s_last_sfreq = 0; static uint16_t s_last_sfc = 0; uint16_t fc = nv ? nvc : (is_tx ? 0xF800 : 0x04FF); if (full || s_last_sfreq != act->freq || s_last_sfc != fc || v->entry[0]) { s_last_sfreq = act->freq; s_last_sfc = fc; ST7735S_FillRect(2, 15, 124, 15, 0x0000); uint16_t hbrd = nv ? nvc : 0x4208; ST7735S_FillRect(2, 15, 124, 1, hbrd); ST7735S_FillRect(2, 30, 124, 1, hbrd); ST7735S_FillRect(2, 15, 1, 16, hbrd); ST7735S_FillRect(125, 15, 1, 16, hbrd); UI_PrintString6x6((act->label[0] != 0) ? "[MR]" : "[VFO]", 5, 19, nv ? nvc : 0xFFFF, 0x0000); const char *b_str = is_air ? "AIR" : (is_mar ? "MAR" : ((act->freq >= 40000000u) ? "UHF" : "VHF")); UI_PrintString6x6(b_str, 105, 19, nv ? nvc : (is_air ? 0x07FF : (is_mar ? 0x87F0 : 0x07E0)), 0x0000); UI_PrintString6x6(act->label[0] ? act->label : "SINGLE MAIN", 36, 19, nv ? nvc : 0xFFFF, 0x0000); ST7735S_FillRect(4, 33, 120, 18, 0x0000); const char *fstr = v->entry[0] ? v->entry : UI_FormatFreq(fbuf, act->freq); char cf[12]; uint8_t k = 0; for (uint8_t i = 0; fstr[i] && k < 10; i++) if (fstr[i] != ' ') cf[k++] = fstr[i]; cf[k] = 0; UI_PrintString(cf, 12, 34, v->entry[0] ? p->warn : fc, 0x0000, 2); UI_PrintString(cf, 13, 34, v->entry[0] ? p->warn : fc, 0x0000, 2); } uint8_t gx = 6, gy = 54, gw = 116, gh = 52, ym = (uint8_t)(gy + 26); uint16_t wcol = nv ? nvc : (is_tx ? 0xF800 : 0x04FF); uint16_t g_brd = (g_nv_mode == 2) ? 0xF800 : ((g_nv_mode == 3) ? 0x04FF : 0x07E0); uint16_t g_bg = nv ? 0x0000 : 0x0100; uint16_t g_ln = (g_nv_mode == 2) ? 0x4000 : ((g_nv_mode == 3) ? 0x0110 : ((g_nv_mode == 1) ? 0x0200 : 0x0320)); ST7735S_FillRect(gx, gy, gw, 1, g_brd); ST7735S_FillRect(gx, (uint8_t)(gy + gh - 1), gw, 1, g_brd); ST7735S_FillRect(gx, gy, 1, gh, g_brd); ST7735S_FillRect((uint8_t)(gx + gw - 1), gy, 1, gh, g_brd); static uint8_t s_single_hd = 0; static bool s_was_act = false; if (is_tx || is_rx) { uint8_t prev_hd = s_single_hd; if (!s_was_act) { s_single_hd = 0; prev_hd = 0; ST7735S_FillRect((uint8_t)(gx + 1), (uint8_t)(gy + 1), (uint8_t)(gw - 2), (uint8_t)(gh - 2), g_bg); ST7735S_FillRect((uint8_t)(gx + 1), ym, (uint8_t)(gw - 2), 1, g_ln); } else { s_single_hd = (uint8_t)((s_single_hd + 3u) % (gw - 2u)); if (s_single_hd < prev_hd) { prev_hd = 0; } } s_was_act = true; uint8_t start_i = 0u; for (uint8_t i = start_i; i <= s_single_hd && i < gw - 2u; i++) { uint8_t px = is_tx ? (uint8_t)(gx + 1 + i) : (uint8_t)(gx + gw - 2 - i); ST7735S_FillRect(px, (uint8_t)(gy + 1), 1, (uint8_t)(gh - 2), g_bg); ST7735S_FillRect(px, ym, 1, 1, g_ln); int8_t wv = W16[i & 15u]; uint8_t wy = (uint8_t)(ym - ((wv * 7) / 4)); uint8_t pwy = (i > 0) ? (uint8_t)(ym - ((W16[(i - 1u) & 15u] * 7) / 4)) : ym; if (i == s_single_hd) { ST7735S_FillRect((uint8_t)(px > gx + 1 ? px - 1 : px), (uint8_t)(wy - 1), 3, 3, 0xFFFF); } else { uint8_t yt = (wy < pwy) ? wy : pwy; uint8_t hs = (wy < pwy) ? (uint8_t)(pwy - wy + 2) : (uint8_t)(wy - pwy + 2); ST7735S_FillRect(px, yt, 1, hs, wcol); } } } else if (full || s_was_act) { s_was_act = false; s_single_hd = 0; ST7735S_FillRect((uint8_t)(gx + 1), (uint8_t)(gy + 1), (uint8_t)(gw - 2), (uint8_t)(gh - 2), g_bg); ST7735S_FillRect((uint8_t)(gx + 1), ym, (uint8_t)(gw - 2), 1, g_ln); ST7735S_FillRect((uint8_t)(gx + 1), (uint8_t)(gy + 13), (uint8_t)(gw - 2), 1, g_ln); ST7735S_FillRect((uint8_t)(gx + 1), (uint8_t)(gy + 39), (uint8_t)(gw - 2), 1, g_ln); for (uint8_t vx = (uint8_t)(gx + 14); vx < gx + gw - 2; vx += 14) { ST7735S_FillRect(vx, (uint8_t)(gy + 1), 1, (uint8_t)(gh - 2), g_ln); } } if (full) { static const char *TAGS[4]={"NV","CW","MTX","RDR"}; static const uint16_t GCOL[4]={0x443F,0xEA43,0xFBC0,0x354A}; bool act_t[4]={(g_nv_mode>0),(g_tac_view==2u),(g_tac_view==3u),(g_tac_view==1u)}; for(uint8_t t=0;t<4;t++){ if(t==3 && g_tac_view==1u) continue; uint8_t tx=(uint8_t)(2+t*32); uint16_t c=nv?nvc:(act_t[t]?GCOL[t]:0x8410); ST7735S_FillRect(tx,112,30,14,0x0000); ST7735S_FillRect(tx,112,30,1,c); ST7735S_FillRect(tx,125,30,1,c); ST7735S_FillRect(tx,112,1,14,c); ST7735S_FillRect((uint8_t)(tx+29),112,1,14,c); UI_PrintString6x6(TAGS[t],(uint8_t)(tx+6),116,c,0x0000); } } } static void (const UiMain_t *v, const ThemePalette_t *p, bool full) { (void)v; (void)p; static uint8_t col_y[16]; static uint8_t s_div = 0; if (full) { ST7735S_FillRect(0, 14, LCD_WIDTH, 114, 0x0000); for (uint8_t c = 0; c < 16; c++) col_y[c] = (uint8_t)((c * 13u) & 63u); } if (++s_div < 3u) return; s_div = 0; for (uint8_t c = 0; c < 16; c++) { uint8_t x = (uint8_t)(c * 8u + 1u); uint8_t y = (uint8_t)(16u + (col_y[c] % 104u)); uint8_t ty = (uint8_t)(16u + ((col_y[c] + 80u) % 104u)); ST7735S_FillRect(x, ty, 6, 8, 0x0000); char ch[2] = { (char)(0x30 + ((c + col_y[c]) % 42)), 0 }; UI_PrintString6x6(ch, x, y, 0x87F0, 0x0000); col_y[c] = (uint8_t)((col_y[c] + 8u) % 104u); } } static void draw_morse_view(const UiMain_t *v, const ThemePalette_t *p, bool full) { (void)p; const UiSide_t *act=&v->side[v->active]; if(full){ ST7735S_FillRect(0,14,LCD_WIDTH,114,0x0000); UI_PrintString6x6("CW MORSE [EXIT]",4,16,0x87F0,0x0000); } UI_PrintString6x6((act->state==UI_STATE_RX)?"RX: .-.. --- ...- .":"TX/RX READY",10,56,0x07E0,0x0000); } static void draw_radar_view(const UiMain_t *v, const ThemePalette_t *p, bool full) { static const int8_t S64[64]={0,6,12,18,24,30,36,41,45,49,53,56,59,61,63,64,64,64,63,61,59,56,53,49,45,41,36,30,24,18,12,6,0,-6,-12,-18,-24,-30,-36,-41,-45,-49,-53,-56,-59,-61,-63,-64,-64,-64,-63,-61,-59,-56,-53,-49,-45,-41,-36,-30,-24,-18,-12,-6}; (void)p; const UiSide_t *act=&v->side[v->active]; bool is_act=(act->state==UI_STATE_RX || act->state==UI_STATE_TX); uint8_t cx=64, cy=71; static uint8_t s_rang=0, s_ring=0, s_lock_x=84, s_lock_y=52; static int16_t s_peak_m=-1; if(full){ s_peak_m=-1; s_lock_x=84; s_lock_y=52; ST7735S_FillRect(0,14,LCD_WIDTH,114,0x0000); UI_PrintString6x6("TAC-RADAR [EXIT]",4,16,0x87F0,0x0000); ST7735S_FillRect(12,cy,105,1,0x0320); ST7735S_FillRect(cx,19,1,105,0x0320); for(uint16_t a=0;a<360;a++){ uint8_t idx=(uint8_t)((a*64u)/360u); int16_t sn=S64[idx], cs=S64[(idx+16u)&63u]; uint8_t r[3]={18,35,52}; for(uint8_t k=0;k<3;k++){ ST7735S_FillRect((uint8_t)(cx+(cs*r[k])/64),(uint8_t)(cy+(sn*r[k])/64),1,1,0x07E0); } } } if(is_act){ int16_t cm=(act->meter>0)?act->meter:1; if(cm>s_peak_m){ s_peak_m=cm; uint8_t dist=(uint8_t)((cm>=8)?14:((cm>=4)?28:42)); uint8_t ang=(uint8_t)((act->freq/100u)&63u); uint8_t nx=(uint8_t)(cx+(S64[(ang+16u)&63u]*dist)/64), ny=(uint8_t)(cy+(S64[ang]*dist)/64); if(nx!=s_lock_x || ny!=s_lock_y){ ST7735S_FillRect((uint8_t)(s_lock_x-11),(uint8_t)(s_lock_y-11),23,23,0x0000); s_lock_x=nx; s_lock_y=ny; } } } uint8_t tx=s_lock_x, ty=s_lock_y; uint8_t old_a=s_rang; s_rang=(uint8_t)((s_rang+1u)&63u); int16_t osn=S64[old_a], ocs=S64[(old_a+16u)&63u]; for(uint8_t r=2;r<52;r++){ uint8_t ox=(uint8_t)(cx+(ocs*r)/64), oy=(uint8_t)(cy+(osn*r)/64); if(ox>=tx-11 && ox<=tx+11 && oy>=ty-11 && oy<=ty+11) continue; uint16_t rc=(r==18||r==35)?0x07E0:((ox==cx||oy==cy)?0x0320:0x0000); ST7735S_FillRect(ox,oy,1,1,rc); } int16_t nsn=S64[s_rang], ncs=S64[(s_rang+16u)&63u]; for(uint8_t r=2;r<52;r++){ uint8_t nx=(uint8_t)(cx+(ncs*r)/64), ny=(uint8_t)(cy+(nsn*r)/64); if(nx>=tx-11 && nx<=tx+11 && ny>=ty-11 && ny<=ty+11) continue; ST7735S_FillRect(nx,ny,1,1,0x87F0); } ST7735S_FillRect((uint8_t)(tx-11),(uint8_t)(ty-11),23,23,0x0000); ST7735S_FillRect(12,cy,105,1,0x0320); ST7735S_FillRect(cx,19,1,105,0x0320); for(uint8_t k=0;k<3;k++){ uint8_t rr=(uint8_t)(18+k*17); for(uint16_t a=0;a<360;a++){ uint8_t id=(uint8_t)((a*64u)/360u); uint8_t px=(uint8_t)(cx+(S64[(id+16u)&63u]*rr)/64), py=(uint8_t)(cy+(S64[id]*rr)/64); ST7735S_FillRect(px,py,1,1,0x07E0); } } ST7735S_FillRect((uint8_t)(cx-1),(uint8_t)(cy-1),3,3,0x87F0); ST7735S_FillRect((uint8_t)(tx-1),(uint8_t)(ty-1),3,3,0xF800); if(is_act){ s_ring=(uint8_t)((s_ring+1u)%8u); uint8_t rad=(uint8_t)(3+s_ring); uint16_t rcol=(act->state==UI_STATE_TX)?0xF800:0xFFE0; for(uint8_t a=0;a<64;a++){ ST7735S_FillRect((uint8_t)(tx+(S64[(a+16u)&63u]*rad)/64),(uint8_t)(ty+(S64[a]*rad)/64),1,1,rcol); } } else { s_ring=0; } } static void draw_main(const UiMain_t *v, const ThemePalette_t *p, bool full) { if (!v || !p) return; if (g_tac_view == 1u) { draw_radar_view(v, p, full); return; } if (g_tac_view == 2u) { draw_morse_view(v, p, full); return; } if (g_tac_view == 3u) { view(v, p, full); return; } static bool l_sng=false; if(v->single != l_sng){ l_sng=v->single; full=true; } static unsigned char l_sng2=0; unsigned char cur_sng = (g_sng_toggle) ? 1u : 0u; if(cur_sng != l_sng2){ l_sng2=cur_sng; full=true; } if(cur_sng){ draw_single_full_view(v, p, full); return; } static const int8_t W16[16]={0,1,2,1,0,-2,9,-7,2,0,1,3,2,1,0,0}; bool nv=(g_nv_mode>0); uint16_t bg=nv?0x0000:p->bg; uint16_t nvc=(g_nv_mode==2)?0xF800:((g_nv_mode==3)?0x04FF:0x87F0); static uint8_t l_nv=255, l_tac=255; static int16_t l_m=-1; static uint32_t l_f[2]={0,0}; static uint8_t l_st[2]={255,255}; static uint8_t l_act=255; static char l_ent[12]=""; if(full || l_nv!=g_nv_mode || l_tac!=g_tac_view){ full=true; l_nv=g_nv_mode; l_tac=g_tac_view; l_m=-1; l_f[0]=0; l_f[1]=0; l_st[0]=255; l_st[1]=255; l_act=255; ST7735S_FillRect(0,0,LCD_WIDTH,LCD_HEIGHT,bg); UI_PrintString6x6("S 1 3 5 7 9 +30",2,2,nv?nvc:0xFFFF,bg); ST7735S_FillRect(106,3,18,8,nv?nvc:0xFFFF); ST7735S_FillRect(124,5,2,4,nv?nvc:0xFFFF); ST7735S_FillRect(108,5,14,4,nv?nvc:0x07E0); } int16_t m=v->side[v->active].meter; if(full || m!=l_m){ l_m=m; for(uint8_t b=0;b<10;b++){ uint16_t bc=(b<m)?((b<6)?0x07E0:((b<8)?0xFFE0:0xF800)):0x2104; ST7735S_FillRect((uint8_t)(12+b*6),9,5,3,nv?(b<m?nvc:0x0000):bc); } } bool ent_chg=(l_ent[0]!=v->entry[0] || l_ent[1]!=v->entry[1] || l_ent[2]!=v->entry[2]); l_ent[0]=v->entry[0]; l_ent[1]=v->entry[1]; l_ent[2]=v->entry[2]; for(uint8_t idx=0;idx<2;idx++){ const UiSide_t *s=&v->side[idx]; uint8_t y=(idx==0)?15:76; bool act_s=(v->active==idx); uint8_t st_pack=(uint8_t)((s->state<<2)|(s->high_power?2:0)|(s->narrow?1:0)); if(full || l_f[idx]!=s->freq || l_st[idx]!=st_pack || l_act!=v->active || (act_s && ent_chg)){ l_f[idx]=s->freq; l_st[idx]=st_pack; bool is_tx=(s->state==UI_STATE_TX), is_rx=(s->state==UI_STATE_RX); uint16_t fc=nv?nvc:(is_tx?0xF800:(is_rx?0x04FF:0xFFFF)); ST7735S_FillRect(0,y,128,30,bg); UI_PrintString6x6(idx==0?"[A]":"[B]",2,(uint8_t)(y+2),nv?nvc:(act_s?0x07E0:0x8410),bg); char cnum[4]="001"; cnum[2]=(char)('1'+idx); UI_PrintString6x6(cnum,2,(uint8_t)(y+11),nv?nvc:0x07FF,bg); char fb[12], cf[12]; const char *fs=(act_s && v->entry[0])?v->entry:UI_FormatFreq(fb,s->freq); uint8_t k=0; for(uint8_t i=0;fs[i]&&k<8;i++) if(fs[i]!=' ') cf[k++]=fs[i]; cf[k]=0; UI_PrintString(cf,22,(uint8_t)(y+2),fc,bg,2); UI_PrintString6x6(s->label[0]?s->label:(idx==0?"VFO-A":"VFO-B"),96,(uint8_t)(y+10),nv?nvc:0xFFFF,bg); bool air=(s->freq>=10800000u && s->freq<13600000u), mar=(s->freq>=15600000u && s->freq<=16202500u); const char *bt=air?"AIR":(mar?"MAR":((s->freq>=40000000u)?"UHF":"VHF")); const char *st6 = v->locked ? "LCK" : (v->dual_watch ? "DW " : "SQL"); const char *tags[6]={(s->label[0]?"MR":"VFO"),(air?"AM":"FM"),(s->narrow?"N":"W"),(s->high_power?"H":"L"),bt,st6}; for(uint8_t t=0;t<6;t++){ uint8_t tx=(uint8_t)(2+t*21); uint16_t bcol=nv?nvc:0x4208; if(!nv){ if(t==0) bcol=s->label[0]?0xFFE0:0x07E0; else if(t==1 && air) bcol=0x07FF; else if(t==3) bcol=s->high_power?0xFD20:0x87F0; else if(t==4) bcol=air?0x07FF:(mar?0x87F0:0x04FF); else if(t==5) { if(v->locked) bcol=0xF800; else if(v->dual_watch) bcol=0xFFE0; else if(is_rx) bcol=0x07E0; } } ST7735S_FillRect(tx,(uint8_t)(y+20),19,9,0x0000); ST7735S_FillRect(tx,(uint8_t)(y+20),19,1,bcol); ST7735S_FillRect(tx,(uint8_t)(y+28),19,1,bcol); ST7735S_FillRect(tx,(uint8_t)(y+20),1,9,bcol); ST7735S_FillRect((uint8_t)(tx+18),(uint8_t)(y+20),1,9,bcol); UI_PrintString6x6(tags[t],(uint8_t)(tx+1),(uint8_t)(y+22),bcol,0x0000); } } } l_act=v->active; const UiSide_t *act=&v->side[v->active]; bool is_tx=(act->state==UI_STATE_TX), is_rx=(act->state==UI_STATE_RX); uint8_t gx=24, gy=47, gw=74, gh=26, ym=(uint8_t)(gy+13); uint16_t gbrd=(g_nv_mode==2)?0xF800:((g_nv_mode==3)?0x04FF:0x07E0); uint16_t gbg=nv?0x0000:0x0100; uint16_t gln=(g_nv_mode==2)?0x4000:((g_nv_mode==3)?0x0110:((g_nv_mode==1)?0x0200:0x0320)); uint16_t wcol=nv?nvc:(is_tx?0xF800:0x04FF); static uint8_t l_rxtx=255; uint8_t rxtx_st=(uint8_t)((is_rx?2:0)|(is_tx?1:0)|(act->high_power?4:0)); if(full || l_rxtx!=rxtx_st){ l_rxtx=rxtx_st; ST7735S_FillRect(2,48,18,10,0x0000); ST7735S_FillRect(2,48,18,1,nv?nvc:(is_rx?0x07E0:0x4208)); ST7735S_FillRect(2,57,18,1,nv?nvc:(is_rx?0x07E0:0x4208)); UI_PrintString6x6("RX",5,50,nv?nvc:(is_rx?0x07E0:0x8410),0x0000); ST7735S_FillRect(102,48,24,10,0x0000); ST7735S_FillRect(102,48,24,1,nv?nvc:(is_tx?0xF800:0x4208)); ST7735S_FillRect(102,57,24,1,nv?nvc:(is_tx?0xF800:0x4208)); UI_PrintString6x6("TX",108,50,nv?nvc:(is_tx?0xF800:0x8410),0x0000); UI_PrintString6x6(act->high_power?"HIGH":"LOW ",101,62,nv?nvc:0xFFE0,bg); ST7735S_FillRect(gx,gy,gw,1,gbrd); ST7735S_FillRect(gx,(uint8_t)(gy+gh-1),gw,1,gbrd); ST7735S_FillRect(gx,gy,1,gh,gbrd); ST7735S_FillRect((uint8_t)(gx+gw-1),gy,1,gh,gbrd); } static uint8_t s_dhd=0; static bool s_dwas=false; if(is_tx||is_rx){ uint8_t phd=s_dhd; if(!s_dwas){ s_dhd=0; phd=0; ST7735S_FillRect((uint8_t)(gx+1),(uint8_t)(gy+1),(uint8_t)(gw-2),(uint8_t)(gh-2),gbg); ST7735S_FillRect((uint8_t)(gx+1),ym,(uint8_t)(gw-2),1,gln); } else { s_dhd=(uint8_t)((s_dhd+3u)%(gw-2u)); if(s_dhd<phd){ phd=0; } } s_dwas=true; uint8_t si=0u; for(uint8_t i=si;i<=s_dhd && i<gw-2u;i++){ uint8_t px=is_tx?(uint8_t)(gx+1+i):(uint8_t)(gx+gw-2-i); ST7735S_FillRect(px,(uint8_t)(gy+1),1,(uint8_t)(gh-2),gbg); ST7735S_FillRect(px,ym,1,1,gln); int8_t wv=W16[i&15u]; uint8_t wy=(uint8_t)(ym-wv); uint8_t pwy=(i>0)?(uint8_t)(ym-W16[(i-1u)&15u]):ym; if(i==s_dhd){ ST7735S_FillRect((uint8_t)(px>gx+1?px-1:px),(uint8_t)(wy-1),3,3,0xFFFF); } else { uint8_t yt=(wy<pwy)?wy:pwy; uint8_t hs=(wy<pwy)?(uint8_t)(pwy-wy+2):(uint8_t)(wy-pwy+2); ST7735S_FillRect(px,yt,1,hs,wcol); } } } else if(full||s_dwas){ s_dwas=false; s_dhd=0; ST7735S_FillRect((uint8_t)(gx+1),(uint8_t)(gy+1),(uint8_t)(gw-2),(uint8_t)(gh-2),gbg); ST7735S_FillRect((uint8_t)(gx+1),ym,(uint8_t)(gw-2),1,gln); } if(full){ static const char *TAGS[4]={"NV","CW","MTX","RDR"}; static const uint16_t GCOL[4]={0x443F,0xEA43,0xFBC0,0x354A}; bool act_t[4]={(g_nv_mode>0),(g_tac_view==2u),(g_tac_view==3u),(g_tac_view==1u)}; for(uint8_t t=0;t<4;t++){ if(t==3 && g_tac_view==1u) continue; uint8_t tx=(uint8_t)(2+t*32); uint16_t c=nv?nvc:(act_t[t]?GCOL[t]:0x8410); ST7735S_FillRect(tx,112,30,14,0x0000); ST7735S_FillRect(tx,112,30,1,c); ST7735S_FillRect(tx,125,30,1,c); ST7735S_FillRect(tx,112,1,14,c); ST7735S_FillRect((uint8_t)(tx+29),112,1,14,c); UI_PrintString6x6(TAGS[t],(uint8_t)(tx+6),116,c,0x0000); } } } void UI_MainDraw(const UiMain_t *v, bool full) { static const ThemePalette_t pal = {0}; draw_main(v, &pal, full); }			dbm[1] = (val >= 100) ? '1' : ' ';
			dbm[2] = (char)('0' + (val / 10) % 10);
			dbm[3] = (char)('0' + val % 10);
		}
		UI_PrintString6x6(dbm, 91, (uint8_t)(y + 11), p->text, p->bg);
	}
}

static void draw_single_full_view(const UiMain_t *v, const ThemePalette_t *p, bool full) {
	static const int8_t W16[16]={0,1,2,1,0,-2,9,-7,2,0,1,3,2,1,0,0};
	const UiSide_t *act = &v->side[v->active];
	char fbuf[12];
	bool is_tx = (act->state == UI_STATE_TX), is_rx = (act->state == UI_STATE_RX);
	bool is_air = (act->freq >= 10800000u && act->freq < 13600000u);
	bool is_mar = (act->freq >= 15600000u && act->freq <= 16202500u);
	bool nv = (g_nv_mode > 0);
	uint16_t nvc = (g_nv_mode == 2) ? 0xF800 : ((g_nv_mode == 3) ? 0x04FF : 0x87F0);
	if (full) {
		ST7735S_FillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, 0x0000);
		UI_PrintString6x6("S 1 3 5 7 9 +30", 2, 2, nv ? nvc : 0xFFFF, 0x0000);
		ST7735S_FillRect(106, 3, 18, 8, nv ? nvc : 0xFFFF);
		ST7735S_FillRect(124, 5, 2, 4, nv ? nvc : 0xFFFF);
		ST7735S_FillRect(108, 5, 14, 4, nv ? nvc : 0x07E0);
	}
	int16_t m = act->meter;
	for (uint8_t b = 0; b < 10; b++) {
		uint16_t bc = (b < m) ? ((b < 6) ? 0x07E0 : ((b < 8) ? 0xFFE0 : 0xF800)) : 0x2104;
		ST7735S_FillRect((uint8_t)(12 + b * 6), 9, 5, 3, nv ? (b < m ? nvc : 0x0000) : bc);
	}
	static uint32_t s_last_sfreq = 0;
	static uint16_t s_last_sfc = 0;
	uint16_t fc = nv ? nvc : (is_tx ? 0xF800 : 0x04FF);
	if (full || s_last_sfreq != act->freq || s_last_sfc != fc || v->entry[0]) {
		s_last_sfreq = act->freq;
		s_last_sfc = fc;
		ST7735S_FillRect(2, 15, 124, 15, 0x0000);
		uint16_t hbrd = nv ? nvc : 0x4208;
		ST7735S_FillRect(2, 15, 124, 1, hbrd);
		ST7735S_FillRect(2, 30, 124, 1, hbrd);
		ST7735S_FillRect(2, 15, 1, 16, hbrd);
		ST7735S_FillRect(125, 15, 1, 16, hbrd);
		UI_PrintString6x6((act->label[0] != 0) ? "[MR]" : "[VFO]", 5, 19, nv ? nvc : 0xFFFF, 0x0000);
		const char *b_str = is_air ? "AIR" : (is_mar ? "MAR" : ((act->freq >= 40000000u) ? "UHF" : "VHF"));
		UI_PrintString6x6(b_str, 105, 19, nv ? nvc : (is_air ? 0x07FF : (is_mar ? 0x87F0 : 0x07E0)), 0x0000);
		UI_PrintString6x6(act->label[0] ? act->label : "SINGLE MAIN", 36, 19, nv ? nvc : 0xFFFF, 0x0000);
		ST7735S_FillRect(4, 33, 120, 18, 0x0000);
		const char *fstr = v->entry[0] ? v->entry : UI_FormatFreq(fbuf, act->freq);
		char cf[12];
		uint8_t k = 0;
		for (uint8_t i = 0; fstr[i] && k < 10; i++)
			if (fstr[i] != ' ') cf[k++] = fstr[i];
		cf[k] = 0;
		UI_PrintString(cf, 12, 34, v->entry[0] ? p->warn : fc, 0x0000, 2);
		UI_PrintString(cf, 13, 34, v->entry[0] ? p->warn : fc, 0x0000, 2);
	}
	uint8_t gx = 6, gy = 54, gw = 116, gh = 52, ym = (uint8_t)(gy + 26);
	uint16_t wcol = nv ? nvc : (is_tx ? 0xF800 : 0x04FF);
	uint16_t g_brd = (g_nv_mode == 2) ? 0xF800 : ((g_nv_mode == 3) ? 0x04FF : 0x07E0);
	uint16_t g_bg = nv ? 0x0000 : 0x0100;
	uint16_t g_ln = (g_nv_mode == 2) ? 0x4000 : ((g_nv_mode == 3) ? 0x0110 : ((g_nv_mode == 1) ? 0x0200 : 0x0320));
	ST7735S_FillRect(gx, gy, gw, 1, g_brd);
	ST7735S_FillRect(gx, (uint8_t)(gy + gh - 1), gw, 1, g_brd);
	ST7735S_FillRect(gx, gy, 1, gh, g_brd);
	ST7735S_FillRect((uint8_t)(gx + gw - 1), gy, 1, gh, g_brd);
	static uint8_t s_single_hd = 0;
	static bool s_was_act = false;
	if (is_tx || is_rx) {
		uint8_t prev_hd = s_single_hd;
		if (!s_was_act) {
			s_single_hd = 0;
			prev_hd = 0;
			ST7735S_FillRect((uint8_t)(gx + 1), (uint8_t)(gy + 1), (uint8_t)(gw - 2), (uint8_t)(gh - 2), g_bg);
			ST7735S_FillRect((uint8_t)(gx + 1), ym, (uint8_t)(gw - 2), 1, g_ln);
		} else {
			s_single_hd = (uint8_t)((s_single_hd + 3u) % (gw - 2u));
			if (s_single_hd < prev_hd) { prev_hd = 0; }
		}
		s_was_act = true;
		uint8_t start_i = 0u;
		for (uint8_t i = start_i; i <= s_single_hd && i < gw - 2u; i++) {
			uint8_t px = is_tx ? (uint8_t)(gx + 1 + i) : (uint8_t)(gx + gw - 2 - i);
			ST7735S_FillRect(px, (uint8_t)(gy + 1), 1, (uint8_t)(gh - 2), g_bg);
			ST7735S_FillRect(px, ym, 1, 1, g_ln);
			int8_t wv = W16[i & 15u];
			uint8_t wy = (uint8_t)(ym - ((wv * 7) / 4));
			uint8_t pwy = (i > 0) ? (uint8_t)(ym - ((W16[(i - 1u) & 15u] * 7) / 4)) : ym;
			if (i == s_single_hd) {
				ST7735S_FillRect((uint8_t)(px > gx + 1 ? px - 1 : px), (uint8_t)(wy - 1), 3, 3, 0xFFFF);
			} else {
				uint8_t yt = (wy < pwy) ? wy : pwy;
				uint8_t hs = (wy < pwy) ? (uint8_t)(pwy - wy + 2) : (uint8_t)(wy - pwy + 2);
				ST7735S_FillRect(px, yt, 1, hs, wcol);
			}
		}
	} else if (full || s_was_act) {
		s_was_act = false;
		s_single_hd = 0;
		ST7735S_FillRect((uint8_t)(gx + 1), (uint8_t)(gy + 1), (uint8_t)(gw - 2), (uint8_t)(gh - 2), g_bg);
		ST7735S_FillRect((uint8_t)(gx + 1), ym, (uint8_t)(gw - 2), 1, g_ln);
		ST7735S_FillRect((uint8_t)(gx + 1), (uint8_t)(gy + 13), (uint8_t)(gw - 2), 1, g_ln);
		ST7735S_FillRect((uint8_t)(gx + 1), (uint8_t)(gy + 39), (uint8_t)(gw - 2), 1, g_ln);
		for (uint8_t vx = (uint8_t)(gx + 14); vx < gx + gw - 2; vx += 14) {
			ST7735S_FillRect(vx, (uint8_t)(gy + 1), 1, (uint8_t)(gh - 2), g_ln);
		}
	}
	if (full) {
		static const char *TAGS[4]={"NV","CW","INF","RDR"};
		static const uint16_t GCOL[4]={0x443F,0xEA43,0xC588,0x354A};
		bool act_t[4]={(g_nv_mode>0),(g_tac_view==2u),(g_sysinfo_mode>0),(g_tac_view==1u)};
		for(uint8_t t=0;t<4;t++){
			if(t==3 && g_tac_view==1u) continue;
			uint8_t tx=(uint8_t)(2+t*32);
			uint16_t c=nv?nvc:(act_t[t]?GCOL[t]:0x8410);
			ST7735S_FillRect(tx,112,30,14,0x0000);
			ST7735S_FillRect(tx,112,30,1,c);
			ST7735S_FillRect(tx,125,30,1,c);
			ST7735S_FillRect(tx,112,1,14,c);
			ST7735S_FillRect((uint8_t)(tx+29),112,1,14,c);
			UI_PrintString6x6(TAGS[t],(uint8_t)(tx+6),116,c,0x0000);
		}
	}
}

/* FULL-SCREEN SYSTEM INFO (TACTICAL FULL TAN THEME - REPLACES MATRIX) */
static void draw_sysinfo_full_tan(const UiMain_t *v, const ThemePalette_t *p, bool full) {
	(void)v; (void)p;
	uint16_t tan_bg   = 0x2944; /* Dark Tactical Tan */
	uint16_t tan_bar  = 0xC588; /* Bright Tactical Tan Header */
	uint16_t tan_brd  = 0xD62A; /* Light Tan Border */
	if (full || !s_has_shown) {
		s_has_shown = true;
		ST7735S_FillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, tan_bg);
		ST7735S_FillRect(0, 0, LCD_WIDTH, 16, tan_bar);
		UI_PrintString6x6("SYSTEM INFO [FULL TAN]", 6, 5, 0x0000, tan_bar);
		ST7735S_FillRect(2, 18, 124, 1, tan_brd);
		ST7735S_FillRect(2, 124, 124, 1, tan_brd);
		ST7735S_FillRect(2, 18, 1, 107, tan_brd);
		ST7735S_FillRect(125, 18, 1, 107, tan_brd);
		UI_PrintString6x6("MODEL : UV-5R MINI",    8, 26, 0xFFE0, tan_bg);
		UI_PrintString6x6("BOARD : NRFB V0.04",    8, 40, 0xFFFF, tan_bg);
		UI_PrintString6x6("CHIP  : BK4819 DSP",    8, 54, 0xFFFF, tan_bg);
		UI_PrintString6x6("VER   : 1.0.27.2(thai)",8, 68, 0x07E0, tan_bg);
		UI_PrintString6x6("BUILD : 1.0.27.2-n.k",  8, 82, tan_brd, tan_bg);
		UI_PrintString6x6("DEV   : nalin.k",       8, 96, 0xFFFF, tan_bg);
		UI_PrintString6x6("[EXIT] TO RETURN",     16, 112, 0xF800, tan_bg);
	}
}

static void draw_morse_view(const UiMain_t *v, const ThemePalette_t *p, bool full) {
	(void)p;
	const UiSide_t *act=&v->side[v->active];
	if(full){
		ST7735S_FillRect(0,14,LCD_WIDTH,114,0x0000);
		UI_PrintString6x6("CW MORSE [EXIT]",4,16,0x87F0,0x0000);
	}
	UI_PrintString6x6((act->state==UI_STATE_RX)?"RX: .-.. --- ...- .":"TX/RX READY",10,56,0x07E0,0x0000);
}

static void draw_radar_view(const UiMain_t *v, const ThemePalette_t *p, bool full) {
	static const int8_t S64[64]={0,6,12,18,24,30,36,41,45,49,53,56,59,61,63,64,64,64,63,61,59,56,53,49,45,41,36,30,24,18,12,6,0,-6,-12,-18,-24,-30,-36,-41,-45,-49,-53,-56,-59,-61,-63,-64,-64,-64,-63,-61,-59,-56,-53,-49,-45,-41,-36,-30,-24,-18,-12,-6};
	(void)p;
	const UiSide_t *act=&v->side[v->active];
	bool is_act=(act->state==UI_STATE_RX || act->state==UI_STATE_TX);
	uint8_t cx=64, cy=71;
	static uint8_t s_rang=0, s_ring=0, s_lock_x=84, s_lock_y=52;
	static int16_t s_peak_m=-1;
	if(full){
		s_peak_m=-1; s_lock_x=84; s_lock_y=52;
		ST7735S_FillRect(0,14,LCD_WIDTH,114,0x0000);
		UI_PrintString6x6("TAC-RADAR [EXIT]",4,16,0x87F0,0x0000);
		ST7735S_FillRect(12,cy,105,1,0x0320);
		ST7735S_FillRect(cx,19,1,105,0x0320);
		for(uint16_t a=0;a<360;a++){
			uint8_t idx=(uint8_t)((a*64u)/360u);
			int16_t sn=S64[idx], cs=S64[(idx+16u)&63u];
			uint8_t r[3]={18,35,52};
			for(uint8_t k=0;k<3;k++){
				ST7735S_FillRect((uint8_t)(cx+(cs*r[k])/64),(uint8_t)(cy+(sn*r[k])/64),1,1,0x07E0);
			}
		}
	}
	if(is_act){
		int16_t cm=(act->meter>0)?act->meter:1;
		if(cm>s_peak_m){
			s_peak_m=cm;
			uint8_t dist=(uint8_t)((cm>=8)?14:((cm>=4)?28:42));
			uint8_t ang=(uint8_t)((act->freq/100u)&63u);
			uint8_t nx=(uint8_t)(cx+(S64[(ang+16u)&63u]*dist)/64), ny=(uint8_t)(cy+(S64[ang]*dist)/64);
			if(nx!=s_lock_x || ny!=s_lock_y){
				ST7735S_FillRect((uint8_t)(s_lock_x-11),(uint8_t)(s_lock_y-11),23,23,0x0000);
				s_lock_x=nx; s_lock_y=ny;
			}
		}
	}
	uint8_t tx=s_lock_x, ty=s_lock_y;
	uint8_t old_a=s_rang;
	s_rang=(uint8_t)((s_rang+1u)&63u);
	int16_t osn=S64[old_a], ocs=S64[(old_a+16u)&63u];
	for(uint8_t r=2;r<52;r++){
		uint8_t ox=(uint8_t)(cx+(ocs*r)/64), oy=(uint8_t)(cy+(osn*r)/64);
		if(ox>=tx-11 && ox<=tx+11 && oy>=ty-11 && oy<=ty+11) continue;
		uint16_t rc=(r==18||r==35)?0x07E0:((ox==cx||oy==cy)?0x0320:0x0000);
		ST7735S_FillRect(ox,oy,1,1,rc);
	}
	int16_t nsn=S64[s_rang], ncs=S64[(s_rang+16u)&63u];
	for(uint8_t r=2;r<52;r++){
		uint8_t nx=(uint8_t)(cx+(ncs*r)/64), ny=(uint8_t)(cy+(nsn*r)/64);
		if(nx>=tx-11 && nx<=tx+11 && ny>=ty-11 && ny<=ty+11) continue;
		ST7735S_FillRect(nx,ny,1,1,0x87F0);
	}
	ST7735S_FillRect((uint8_t)(tx-11),(uint8_t)(ty-11),23,23,0x0000);
	ST7735S_FillRect(12,cy,105,1,0x0320);
	ST7735S_FillRect(cx,19,1,105,0x0320);
	for(uint8_t k=0;k<3;k++){
		uint8_t rr=(uint8_t)(18+k*17);
		for(uint16_t a=0;a<360;a++){
			uint8_t id=(uint8_t)((a*64u)/360u);
			uint8_t px=(uint8_t)(cx+(S64[(id+16u)&63u]*rr)/64), py=(uint8_t)(cy+(S64[id]*rr)/64);
			ST7735S_FillRect(px,py,1,1,0x07E0);
		}
	}
	ST7735S_FillRect((uint8_t)(cx-1),(uint8_t)(cy-1),3,3,0x87F0);
	ST7735S_FillRect((uint8_t)(tx-1),(uint8_t)(ty-1),3,3,0xF800);
	if(is_act){
		s_ring=(uint8_t)((s_ring+1u)%8u);
		uint8_t rad=(uint8_t)(3+s_ring);
		uint16_t rcol=(act->state==UI_STATE_TX)?0xF800:0xFFE0;
		for(uint8_t a=0;a<64;a++){
			ST7735S_FillRect((uint8_t)(tx+(S64[(a+16u)&63u]*rad)/64),(uint8_t)(ty+(S64[a]*rad)/64),1,1,rcol);
		}
	} else {
		s_ring=0;
	}
}

static void draw_main(const UiMain_t *v, const ThemePalette_t *p, bool full) {
	if (!v || !p) return;
	if (g_sysinfo_mode > 0u || g_tac_view == 3u) {
		draw_sysinfo_full_tan(v, p, full);
		return;
	}
	if (g_tac_view == 1u) {
		draw_radar_view(v, p, full);
		return;
	}
	if (g_tac_view == 2u) {
		draw_morse_view(v, p, full);
		return;
	}
	static bool l_sng=false;
	if(v->single != l_sng){ l_sng=v->single; full=true; }
	static unsigned char l_sng2=0;
	unsigned char cur_sng = (g_sng_toggle) ? 1u : 0u;
	if(cur_sng != l_sng2){ l_sng2=cur_sng; full=true; }
	if(cur_sng){ draw_single_full_view(v, p, full); return; }
	static const int8_t W16[16]={0,1,2,1,0,-2,9,-7,2,0,1,3,2,1,0,0};
	bool nv=(g_nv_mode>0);
	uint16_t bg=nv?0x0000:p->bg;
	uint16_t nvc=(g_nv_mode==2)?0xF800:((g_nv_mode==3)?0x04FF:0x87F0);
	static uint8_t l_nv=255, l_tac=255;
	static int16_t l_m=-1;
	static uint32_t l_f[2]={0,0};
	static uint8_t l_st[2]={255,255};
	static uint8_t l_act=255;
	static char l_ent[12]="";
	if(full || l_nv!=g_nv_mode || l_tac!=g_tac_view){
		full=true; l_nv=g_nv_mode; l_tac=g_tac_view;
		l_m=-1; l_f[0]=0; l_f[1]=0; l_st[0]=255; l_st[1]=255; l_act=255;
		ST7735S_FillRect(0,0,LCD_WIDTH,LCD_HEIGHT,bg);
		UI_PrintString6x6("S 1 3 5 7 9 +30",2,2,nv?nvc:0xFFFF,bg);
		ST7735S_FillRect(106,3,18,8,nv?nvc:0xFFFF);
		ST7735S_FillRect(124,5,2,4,nv?nvc:0xFFFF);
		ST7735S_FillRect(108,5,14,4,nv?nvc:0x07E0);
	}
	int16_t m=v->side[v->active].meter;
	if(full || m!=l_m){
		l_m=m;
		for(uint8_t b=0;b<10;b++){
			uint16_t bc=(b<m)?((b<6)?0x07E0:((b<8)?0xFFE0:0xF800)):0x2104;
			ST7735S_FillRect((uint8_t)(12+b*6),9,5,3,nv?(b<m?nvc:0x0000):bc);
		}
	}
	bool ent_chg=(l_ent[0]!=v->entry[0] || l_ent[1]!=v->entry[1] || l_ent[2]!=v->entry[2]);
	l_ent[0]=v->entry[0]; l_ent[1]=v->entry[1]; l_ent[2]=v->entry[2];
	for(uint8_t idx=0;idx<2;idx++){
		const UiSide_t *s=&v->side[idx];
		uint8_t y=(idx==0)?15:76;
		bool act_s=(v->active==idx);
		uint8_t st_pack=(uint8_t)((s->state<<2)|(s->high_power?2:0)|(s->narrow?1:0));
		if(full || l_f[idx]!=s->freq || l_st[idx]!=st_pack || l_act!=v->active || (act_s && ent_chg)){
			l_f[idx]=s->freq; l_st[idx]=st_pack;
			bool is_tx=(s->state==UI_STATE_TX), is_rx=(s->state==UI_STATE_RX);
			uint16_t fc=nv?nvc:(is_tx?0xF800:(is_rx?0x04FF:0xFFFF));
			ST7735S_FillRect(0,y,128,30,bg);
			UI_PrintString6x6(idx==0?"[A]":"[B]",2,(uint8_t)(y+2),nv?nvc:(act_s?0x07E0:0x8410),bg);
			char cnum[4]="001"; cnum[2]=(char)('1'+idx);
			UI_PrintString6x6(cnum,2,(uint8_t)(y+11),nv?nvc:0x07FF,bg);
			char fb[12], cf[12];
			const char *fs=(act_s && v->entry[0])?v->entry:UI_FormatFreq(fb,s->freq);
			uint8_t k=0;
			for(uint8_t i=0;fs[i]&&k<8;i++) if(fs[i]!=' ') cf[k++]=fs[i];
			cf[k]=0;
			UI_PrintString(cf,22,(uint8_t)(y+2),fc,bg,2);
			UI_PrintString6x6(s->label[0]?s->label:(idx==0?"VFO-A":"VFO-B"),96,(uint8_t)(y+10),nv?nvc:0xFFFF,bg);
			bool air=(s->freq>=10800000u && s->freq<13600000u), mar=(s->freq>=15600000u && s->freq<=16202500u);
			const char *bt=air?"AIR":(mar?"MAR":((s->freq>=40000000u)?"UHF":"VHF"));
			const char *st6 = v->locked ? "LCK" : (v->dual_watch ? "DW " : "SQL");
			const char *tags[6]={(s->label[0]?"MR":"VFO"),(air?"AM":"FM"),(s->narrow?"N":"W"),(s->high_power?"H":"L"),bt,st6};
			for(uint8_t t=0;t<6;t++){
				uint8_t tx=(uint8_t)(2+t*21);
				uint16_t bcol=nv?nvc:0x4208;
				if(!nv){
					if(t==0) bcol=s->label[0]?0xFFE0:0x07E0;
					else if(t==1 && air) bcol=0x07FF;
					else if(t==3) bcol=s->high_power?0xFD20:0x87F0;
					else if(t==4) bcol=air?0x07FF:(mar?0x87F0:0x04FF);
					else if(t==5) { if(v->locked) bcol=0xF800; else if(v->dual_watch) bcol=0xFFE0; else if(is_rx) bcol=0x07E0; }
				}
				ST7735S_FillRect(tx,(uint8_t)(y+20),19,9,0x0000);
				ST7735S_FillRect(tx,(uint8_t)(y+20),19,1,bcol);
				ST7735S_FillRect(tx,(uint8_t)(y+28),19,1,bcol);
				ST7735S_FillRect(tx,(uint8_t)(y+20),1,9,bcol);
				ST7735S_FillRect((uint8_t)(tx+18),(uint8_t)(y+20),1,9,bcol);
				UI_PrintString6x6(tags[t],(uint8_t)(tx+1),(uint8_t)(y+22),bcol,0x0000);
			}
		}
	}
	l_act=v->active;
	const UiSide_t *act=&v->side[v->active];
	bool is_tx=(act->state==UI_STATE_TX), is_rx=(act->state==UI_STATE_RX);
	uint8_t gx=24, gy=47, gw=74, gh=26, ym=(uint8_t)(gy+13);
	uint16_t gbrd=(g_nv_mode==2)?0xF800:((g_nv_mode==3)?0x04FF:0x07E0);
	uint16_t gbg=nv?0x0000:0x0100;
	uint16_t gln=(g_nv_mode==2)?0x4000:((g_nv_mode==3)?0x0110:((g_nv_mode==1)?0x0200:0x0320));
	uint16_t wcol=nv?nvc:(is_tx?0xF800:0x04FF);
	static uint8_t l_rxtx=255;
	uint8_t rxtx_st=(uint8_t)((is_rx?2:0)|(is_tx?1:0)|(act->high_power?4:0));
	if(full || l_rxtx!=rxtx_st){
		l_rxtx=rxtx_st;
		ST7735S_FillRect(2,48,18,10,0x0000);
		ST7735S_FillRect(2,48,18,1,nv?nvc:(is_rx?0x07E0:0x4208));
		ST7735S_FillRect(2,57,18,1,nv?nvc:(is_rx?0x07E0:0x4208));
		UI_PrintString6x6("RX",5,50,nv?nvc:(is_rx?0x07E0:0x8410),0x0000);
		ST7735S_FillRect(102,48,24,10,0x0000);
		ST7735S_FillRect(102,48,24,1,nv?nvc:(is_tx?0xF800:0x4208));
		ST7735S_FillRect(102,57,24,1,nv?nvc:(is_tx?0xF800:0x4208));
		UI_PrintString6x6("TX",108,50,nv?nvc:(is_tx?0xF800:0x8410),0x0000);
		UI_PrintString6x6(act->high_power?"HIGH":"LOW ",101,62,nv?nvc:0xFFE0,bg);
		ST7735S_FillRect(gx,gy,gw,1,gbrd);
		ST7735S_FillRect(gx,(uint8_t)(gy+gh-1),gw,1,gbrd);
		ST7735S_FillRect(gx,gy,1,gh,gbrd);
		ST7735S_FillRect((uint8_t)(gx+gw-1),gy,1,gh,gbrd);
	}
	static uint8_t s_dhd=0;
	static bool s_dwas=false;
	if(is_tx||is_rx){
		uint8_t phd=s_dhd;
		if(!s_dwas){
			s_dhd=0; phd=0;
			ST7735S_FillRect((uint8_t)(gx+1),(uint8_t)(gy+1),(uint8_t)(gw-2),(uint8_t)(gh-2),gbg);
			ST7735S_FillRect((uint8_t)(gx+1),ym,(uint8_t)(gw-2),1,gln);
		} else {
			s_dhd=(uint8_t)((s_dhd+3u)%(gw-2u));
			if(s_dhd<phd){ phd=0; }
		}
		s_dwas=true;
		uint8_t si=0u;
		for(uint8_t i=si;i<=s_dhd && i<gw-2u;i++){
			uint8_t px=is_tx?(uint8_t)(gx+1+i):(uint8_t)(gx+gw-2-i);
			ST7735S_FillRect(px,(uint8_t)(gy+1),1,(uint8_t)(gh-2),gbg);
			ST7735S_FillRect(px,ym,1,1,gln);
			int8_t wv=W16[i&15u];
			uint8_t wy=(uint8_t)(ym-wv);
			uint8_t pwy=(i>0)?(uint8_t)(ym-W16[(i-1u)&15u]):ym;
			if(i==s_dhd){
				ST7735S_FillRect((uint8_t)(px>gx+1?px-1:px),(uint8_t)(wy-1),3,3,0xFFFF);
			} else {
				uint8_t yt=(wy<pwy)?wy:pwy;
				uint8_t hs=(wy<pwy)?(uint8_t)(pwy-wy+2):(uint8_t)(wy-pwy+2);
				ST7735S_FillRect(px,yt,1,hs,wcol);
			}
		}
	} else if(full||s_dwas){
		s_dwas=false; s_dhd=0;
		ST7735S_FillRect((uint8_t)(gx+1),(uint8_t)(gy+1),(uint8_t)(gw-2),(uint8_t)(gh-2),gbg);
		ST7735S_FillRect((uint8_t)(gx+1),ym,(uint8_t)(gw-2),1,gln);
	}
	if(full){
		static const char *TAGS[4]={"NV","CW","INF","RDR"};
		static const uint16_t GCOL[4]={0x443F,0xEA43,0xC588,0x354A};
		bool act_t[4]={(g_nv_mode>0),(g_tac_view==2u),(g_sysinfo_mode>0),(g_tac_view==1u)};
		for(uint8_t t=0;t<4;t++){
			if(t==3 && g_tac_view==1u) continue;
			uint8_t tx=(uint8_t)(2+t*32);
			uint16_t c=nv?nvc:(act_t[t]?GCOL[t]:0x8410);
			ST7735S_FillRect(tx,112,30,14,0x0000);
			ST7735S_FillRect(tx,112,30,1,c);
			ST7735S_FillRect(tx,125,30,1,c);
			ST7735S_FillRect(tx,112,1,14,c);
			ST7735S_FillRect((uint8_t)(tx+29),112,1,14,c);
			UI_PrintString6x6(TAGS[t],(uint8_t)(tx+6),116,c,0x0000);
		}
	}
}

void UI_MainDraw(const UiMain_t *v, bool full) {
	static const ThemePalette_t pal = {0};
	draw_main(v, &pal, full);
}

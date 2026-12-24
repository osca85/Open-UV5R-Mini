/* Open-UV5R-Mini: Full Custom Tactical UI Screen (NRFB V0.04)
 * Version : 1.0.27.2(thai) | Build: 1.0.27.2-n.k | Dev: nalin.k
 * Layout  : Battery-Only Top Bar + [A] STBY-A + Enlarged 38px 3-Zone RX/TX Wave + [B] STBY-B + 4-Pill Bar
 */
#include "ui/screen_main.h"
#include "driver/st7735s.h"
#include "ui/helper.h"
#include "ui/icons.h"
#include "ui/status.h"
#include "ui/theme.h"
#include "ui/userfont.h"
#include "ui/font9x12.h"
#include "ui/font6x6.h"
#include "app/night_vision.h"
#include "ui/compact.h"
#include "ui/branding.h"

static UiMain_t s_shown;
static uint8_t  s_wave_phase;

static const int8_t SINE_16[16] = {
	0, 5, 9, 11, 12, 11, 9, 5, 0, -5, -9, -11, -12, -11, -9, -5
};

static const uint8_t ICON_AIR_8X8[8] = { 0x18, 0x18, 0x3C, 0xFF, 0xFF, 0x18, 0x3C, 0x00 };
static const uint8_t ICON_MAR_8X8[8] = { 0x10, 0x18, 0x1C, 0x1E, 0x1F, 0x10, 0xFF, 0x7E };

static int differ(const char *a, const char *b)
{
	while (*a && *a == *b)
		a++, b++;
	return *a != *b;
}

char *UI_FormatFreq(char *b, uint32_t f)
{
	uint32_t mhz = f / 100000u, rest = f % 100000u;
	char *p = b;

	if (mhz >= 1000)
		*p++ = (char)('0' + mhz / 1000);
	*p++ = mhz >= 100 ? (char)('0' + mhz / 100 % 10) : '0';
	*p++ = (char)('0' + mhz / 10 % 10);
	*p++ = (char)('0' + mhz % 10);
	*p++ = '.';
	for (uint32_t d = 10000u; d > (mhz >= 1000 ? 1u : 0u); d /= 10)
		*p++ = (char)('0' + rest / d % 10);
	*p = 0;
	return b;
}

#if CHANNEL_NAMES16
unsigned UI_NameWindowOffset(unsigned len, unsigned cell, unsigned window, uint32_t elapsed_ms)
{
	if (!cell || !window || len * cell <= window) return 0;
	unsigned end = len * cell - window, steps = (end + cell - 1u) / cell;
	uint32_t end_at = 3000u + (steps - 1u) * 350u;
	if (elapsed_ms < 3000u || elapsed_ms >= end_at + 3000u) return 0;
	unsigned offset = (1u + (elapsed_ms - 3000u) / 350u) * cell;
	return offset < end ? offset : end;
}
#endif

static uint16_t theme_col(uint16_t c)
{
	if (!gNightVisionOn || c == COLOR_BG)
		return c;
	return COLOR_RX;
}

static void draw_outline(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t col)
{
	ST7735S_FillRect(x, y, w, 1, col);
	ST7735S_FillRect(x, (uint8_t)(y + h - 1u), w, 1, col);
	ST7735S_FillRect(x, y, 1, h, col);
	ST7735S_FillRect((uint8_t)(x + w - 1u), y, 1, h, col);
}

static void draw_box_pill(uint8_t x, uint8_t y, uint8_t w, const char *txt, uint16_t fg, uint16_t fill, uint16_t border)
{
	ST7735S_FillRect(x, y, w, 10, fill);
	draw_outline(x, y, w, 10, border);
	UI_PrintString(txt, (uint8_t)(x + 2u), (uint8_t)(y + 2u), fg, fill, 1);
}

static void draw_icon_8x8(uint8_t x, uint8_t y, const uint8_t bmp[8], uint16_t col)
{
	uint16_t c = theme_col(col);
	for (uint8_t r = 0; r < 8; r++) {
		for (uint8_t k = 0; k < 8; k++) {
			if (bmp[r] & (0x80u >> k))
				ST7735S_FillRect((uint8_t)(x + k), (uint8_t)(y + r), 1, 1, c);
		}
	}
}

static const char *get_band_short(uint32_t freq)
{
	if (freq >= 14400000u && freq <= 14800000u) return "HAM";
	if (freq >= 11800000u && freq < 13600000u)  return "AIR";
	if (freq >= 15600000u && freq <= 16300000u) return "MAR";
	if (freq >= 13600000u && freq <= 17400000u) return "GOV";
	if (freq >= 40000000u && freq <= 52000000u) return "UHF";
	return "VHF";
}

/* ------------------------------------------------------------------------------------------- 1. TOP BAR: BATTERY ONLY */
static void draw_top_battery_only(const UiMain_t *v)
{
	uint16_t white = theme_col(RGB565(255, 255, 255));
	uint16_t green = theme_col(RGB565(0, 230, 64));
	uint16_t red   = theme_col(RGB565(255, 32, 32));
	uint16_t dim   = theme_col(RGB565(50, 50, 55));

	/* Keep entire top bar completely blank except Battery Icon on top-right */
	ST7735S_FillRect(0, 0, LCD_WIDTH, 14, COLOR_BG);

	draw_outline(104, 2, 20, 10, white);
	ST7735S_FillRect(124, 5, 2, 4, white);
	uint8_t bars = 5;
	if (v->battery_mv > 0) {
		if (v->battery_mv < 6800u)      bars = 1;
		else if (v->battery_mv < 7200u) bars = 2;
		else if (v->battery_mv < 7600u) bars = 3;
		else if (v->battery_mv < 8000u) bars = 4;
	}
	uint16_t bcol = (bars <= 1 || v->battery_low) ? red : green;
	for (uint8_t b = 0; b < 5; b++) {
		ST7735S_FillRect((uint8_t)(106u + b * 3u), 4, 2, 6, (b < bars) ? bcol : dim);
	}
}

/* ------------------------------------------------------------------------------------------- 2 & 4. STBY-A & STBY-B ROWS */
static void draw_vfo_row(const UiMain_t *v, uint8_t side, uint8_t y_top)
{
	const UiSide_t *s = &v->side[side];
	bool active = (v->active == side);
	bool typing = active && v->entry[0];

	uint16_t yellow = theme_col(RGB565(255, 240, 0));
	uint16_t cyan   = theme_col(RGB565(0, 235, 255));
	uint16_t white  = theme_col(RGB565(255, 255, 255));
	uint16_t green  = theme_col(RGB565(0, 230, 64));
	uint16_t border = theme_col(RGB565(120, 125, 130));
	uint16_t row_c  = active ? yellow : cyan;

	ST7735S_FillRect(0, y_top, LCD_WIDTH, 23, COLOR_BG);

	UI_PrintString(side == 0 ? "[A] STBY-A" : "[B] STBY-B", 2, y_top, row_c, COLOR_BG, 1);

	char fbuf[16];
	if (typing) {
		UI_PrintPadded(v->entry, 64, y_top, yellow, COLOR_BG, 7);
	} else {
		UI_FormatFreq(fbuf, s->freq);
		fbuf[7] = 0;
		UI_PrintPadded(fbuf, 64, y_top, white, COLOR_BG, 7);
	}
	UI_PrintCompact(side == 0 ? "1.0.27.2" : "NALIN.K", 107, (uint8_t)(y_top + 2u), cyan, COLOR_BG);

	uint8_t py = (uint8_t)(y_top + 11u);
	draw_box_pill(2,  py, 26, active ? "ACTV" : "STBY", COLOR_BG, row_c, row_c);
	draw_box_pill(30, py, 22, get_band_short(s->freq), COLOR_BG, cyan, cyan);

	const char *mod = s->wfm ? "WFM" : (s->am > 1 ? "USB" : (s->am ? "AM" : "FM"));
	draw_box_pill(54, py, 20, mod, white, COLOR_BG, border);

	char sq[4] = "SQ0";
	sq[2] = (char)('0' + (s->squelch % 10u));
	draw_box_pill(76, py, 21, sq, white, COLOR_BG, border);

	const char *sys_tag = (v->fkey == UI_F_BT) ? "BT-ON" : (v->dual_watch ? "DW-ON" : (s->high_power ? "HI-PW" : "LO-PW"));
	draw_box_pill(99, py, 28, sys_tag, green, COLOR_BG, border);
}

/* ------------------------------------------------------------------------------------------- 3. CENTER 38PX WAVE BOX */
static uint16_t wave_zone_color(uint8_t x, uint8_t w, bool is_tx)
{
	if (gNightVisionOn)
		return is_tx ? COLOR_TX : COLOR_RX;
	if (!is_tx) {
		if (x < (w / 3u))        return RGB565(0, 235, 90);
		if (x < (w * 2u) / 3u)   return RGB565(255, 240, 30);
		return RGB565(0, 225, 255);
	} else {
		if (x < (w / 3u))        return RGB565(255, 240, 40);
		if (x < (w * 2u) / 3u)   return RGB565(255, 140, 20);
		return RGB565(245, 25, 35);
	}
}

static void draw_center_wave_box(const UiMain_t *v)
{
	const UiSide_t *s = &v->side[v->rf_side & 1u];
	bool is_tx   = (s->state == UI_STATE_TX);
	bool is_rx   = (s->state == UI_STATE_RX && s->meter > 0);
	bool rx_lock = s->rx_only || (s->freq >= 11800000u && s->freq < 13600000u);

	uint16_t box_bg = theme_col(RGB565(8, 12, 16));
	uint16_t green  = theme_col(RGB565(0, 230, 64));
	uint16_t red    = theme_col(RGB565(255, 32, 32));
	uint16_t orange = theme_col(RGB565(255, 160, 0));
	uint16_t cyan   = theme_col(RGB565(0, 235, 255));
	uint16_t white  = theme_col(RGB565(255, 255, 255));
	uint16_t frame  = (is_tx || rx_lock) ? red : green;

	ST7735S_FillRect(1, 39, 126, 38, box_bg);
	draw_outline(1, 39, 126, 38, frame);

	if (is_tx) {
		ST7735S_FillRect(4, 41, 42, 9, red);
		UI_PrintString("TX OUT", 6, 42, white, red, 1);
		UI_PrintString(s->high_power ? "HI-PWR" : "LO-PWR", 88, 42, orange, box_bg, 1);
	} else if (rx_lock) {
		ST7735S_FillRect(4, 41, 46, 9, red);
		UI_PrintString("RX-LOCK", 6, 42, white, red, 1);
		UI_PrintString("NO TX", 94, 42, red, box_bg, 1);
	} else {
		ST7735S_FillRect(4, 41, 36, 9, green);
		UI_PrintString("RX IN", 6, 42, COLOR_BG, green, 1);

		char dbm[10] = "---dBm";
		if (v->rssi_valid) {
			int val = v->rssi_dbm;
			char *p = dbm;
			if (val < 0) { *p++ = '-'; val = -val; }
			if (val >= 100) *p++ = (char)('0' + val / 100);
			if (val >= 10)  *p++ = (char)('0' + val / 10 % 10);
			*p++ = (char)('0' + val % 10);
			*p++ = 'd'; *p++ = 'B'; *p++ = 'm'; *p = 0;
		}
		UI_PrintString(dbm, 86, 42, cyan, box_bg, 1);
	}

	if (s->freq >= 11800000u && s->freq < 13600000u)
		draw_icon_8x8(60, 41, ICON_AIR_8X8, RGB565(255, 240, 0));
	else if (s->freq >= 15600000u && s->freq <= 16300000u)
		draw_icon_8x8(60, 41, ICON_MAR_8X8, RGB565(0, 235, 255));

	const uint8_t mid_y  = 63u;
	const uint8_t wave_w = 120u;
	ST7735S_FillRect(4, mid_y, wave_w, 1, theme_col(RGB565(30, 40, 48)));

	if (is_tx || is_rx)
		s_wave_phase = (uint8_t)((s_wave_phase + 2u) & 0x0Fu);

	uint8_t amp = 3u;
	if (is_tx)
		amp = s->high_power ? 11u : 8u;
	else if (is_rx) {
		amp = (uint8_t)(4u + ((unsigned)s->meter * 7u) / UI_METER_BARS);
		if (amp > 11u) amp = 11u;
	}

	uint8_t prev_y = mid_y;
	for (uint8_t x = 0; x < wave_w; x++) {
		uint8_t idx = is_tx
		            ? (uint8_t)((x + s_wave_phase) & 0x0Fu)
		            : (uint8_t)((x - s_wave_phase) & 0x0Fu);
		int16_t dy = (int16_t)((SINE_16[idx] * (int16_t)amp) / 12);
		uint8_t cur_y = (uint8_t)(mid_y - dy);
		uint16_t col = wave_zone_color(x, wave_w, is_tx);

		ST7735S_FillRect((uint8_t)(4u + x), (uint8_t)(cur_y - 1u), 1, 3, col);
		if (x > 0) {
			uint8_t y0 = (cur_y < prev_y) ? cur_y : prev_y;
			uint8_t y1 = (cur_y > prev_y) ? cur_y : prev_y;
			ST7735S_FillRect((uint8_t)(4u + x), y0, 1, (uint8_t)(y1 - y0 + 1u), col);
		}
		prev_y = cur_y;
	}
}

/* ------------------------------------------------------------------------------------------- 5. BOTTOM 4-PILL BAR */
static void draw_bottom_function_bar(const UiMain_t *v)
{
	uint16_t idle_bd = theme_col(RGB565(80, 90, 100));
	uint16_t idle_fg = theme_col(RGB565(0, 235, 255));
	uint16_t yellow  = theme_col(RGB565(255, 240, 0));
	uint16_t green   = theme_col(RGB565(0, 230, 64));
	uint16_t orange  = theme_col(RGB565(255, 160, 0));

	ST7735S_FillRect(0, 103, LCD_WIDTH, 25, COLOR_BG);

	if (v->bottom[0]) {
		UI_PrintString(v->bottom, 2, 104, v->bottom_color ? v->bottom_color : green, COLOR_BG, 1);
	} else {
		UI_PrintCompact("FW:1.0.27.2(THAI)  DEV:NALIN.K", 2, 106, theme_col(RGB565(130, 140, 150)), COLOR_BG);
	}

	bool f_on = (v->fkey == UI_F_KEY);
	draw_box_pill(1,  116, 30, "#:BAND", f_on ? COLOR_BG : idle_fg, f_on ? yellow : COLOR_BG, f_on ? yellow : idle_bd);
	draw_box_pill(33, 116, 28, "0:CW",   idle_fg, COLOR_BG, idle_bd);
	draw_box_pill(63, 116, 30, "8:INF",  orange,  COLOR_BG, orange);
	draw_box_pill(95, 116, 32, "*:DL",   green,   COLOR_BG, green);
}

/* ------------------------------------------------------------------------------------------- WHOLE SCREEN ENTRY */
void UI_MainDraw(const UiMain_t *v, bool full)
{
	if (!v)
		return;

	if (full)
		ST7735S_FillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, COLOR_BG);

	draw_top_battery_only(v);
	draw_vfo_row(v, 0, 15);
	draw_center_wave_box(v);
	draw_vfo_row(v, 1, 79);
	draw_bottom_function_bar(v);

	s_shown = *v;
	(void)differ;
}

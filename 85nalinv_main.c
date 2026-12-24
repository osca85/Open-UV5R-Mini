/* Open-UV5R-Mini: the main screen (layout in ui/screen_main.h).
 * Final Integrated Build: Expanded Center 3-Zone Running Wave (RX/TX)
 * All stock panels, Bluetooth, FM, System Info, and K1 Update preserved.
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

#define BAR_H           11u
#define PANEL_Y0        13u
#define PANEL_H         48u
#define PANEL_GAP       3u
#define DUAL_PANEL_H    39u
#define DUAL_PANEL_STEP 56u
#define BOTTOM_Y        116u

/* Expanded Center RX/TX Running Wave Zone (y = 52..68, cleanly above Panel B at y = 69) */
#define CENTER_Y        52u
#define CENTER_ROWS     2u
#define CENTER_ROW_STEP 8u
#define CENTER_H        16u
#define WAVE_X0         16u
#define WAVE_W          56u
#define WAVE_MID_Y      60u

/* one side only: where its rows are, from SINGLE_Y */
#define SINGLE_Y    20u
#define SINGLE_BIG  26u
#define SINGLE_TAGS 52u

static UiMain_t s_shown;
static uint8_t  s_wave_phase;

/* 16-Point Smooth Sine Lookup Table (Zero math.h dependency) */
static const int8_t SINE_16[16] = {
	0, 3, 5, 6, 7, 6, 5, 3, 0, -3, -5, -6, -7, -6, -5, -3
};

/* the firmware has no C library: memcpy and memset only (driver/mem.c) */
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

	if (mhz >= 1000)                     /* "1296.5000": still 9 characters */
		*p++ = (char)('0' + mhz / 1000);
	*p++ = mhz >= 100 ? (char)('0' + mhz / 100 % 10) : ' ';
	*p++ = (char)('0' + mhz / 10 % 10);
	*p++ = (char)('0' + mhz % 10);
	*p++ = '.';
	for (uint32_t d = 10000u; d > (mhz >= 1000 ? 1u : 0u); d /= 10)
		*p++ = (char)('0' + rest / d % 10);
	*p = 0;
	return b;
}

/* ------------------------------------------------------------------------------------------- status bar */
static uint8_t pill_on(uint8_t x, uint8_t y, const char *text, uint16_t fill, uint16_t around)
{
	uint8_t n = 0, w;

	while (text[n])
		n++;
	w = (uint8_t)(6 * n + 3);
	if (x + w > LCD_WIDTH)
		return x;
	ST7735S_FillRect(x, y, w, 9, fill);
	UI_PrintString(text, (uint8_t)(x + 2), (uint8_t)(y + 1), COLOR_BG, fill, 1);
	ST7735S_FillRect(x, y, 1, 1, around);
	ST7735S_FillRect((uint8_t)(x + w - 1), y, 1, 1, around);
	ST7735S_FillRect(x, (uint8_t)(y + 8), 1, 1, around);
	ST7735S_FillRect((uint8_t)(x + w - 1), (uint8_t)(y + 8), 1, 1, around);
	return (uint8_t)(x + w + 3);
}

static uint8_t pill(uint8_t x, uint8_t y, const char *text, uint16_t fill)
{
	return pill_on(x, y, text, fill, COLOR_BG);
}

static const char *band_tag(uint32_t freq)
{
	if (freq >= 14400000u && freq <= 14800000u)
		return "HAM 144";
	if (freq >= 11800000u && freq < 13600000u)
		return "AIR 118-136";
	if (freq >= 13600000u && freq <= 17400000u)
		return "GOV 136-174";
	if (freq >= 40000000u && freq <= 52000000u)
		return "UHF";
	return "OTH";
}

static void voltage_text(uint16_t millivolts, char b[6])
{
	char *p = b;
	uint16_t volts = millivolts / 1000u;

	if (!millivolts) {
		b[0] = '-'; b[1] = '-'; b[2] = '.'; b[3] = '-'; b[4] = 'V'; b[5] = 0;
		return;
	}
	if (volts >= 10u)
		*p++ = (char)('0' + volts / 10u);
	*p++ = (char)('0' + volts % 10u);
	*p++ = '.';
	*p++ = (char)('0' + millivolts / 100u % 10u);
	*p++ = 'V';
	*p = 0;
}

static void draw_compact_status(const UiMain_t *v, uint16_t bg)
{
	if (v->fkey == UI_F_KEY)
		UI_PrintCompact("F", 1, 6, COLOR_WARN, bg);
	else if (v->fkey == UI_F_NEWS)
		UI_PrintCompact("N", 1, 6, COLOR_WARN, bg);
	else if (v->fkey == UI_F_BT)
		UI_PrintCompact("BT", 1, 6, COLOR_INFO, bg);
	else if (v->fkey == UI_F_BT_WAITS)
		UI_PrintCompact("W", 1, 6, COLOR_DIM, bg);
	if (v->dual_watch)
		UI_PrintCompact("DW", 5, 6, COLOR_INFO, bg);
	if (v->scan)
		UI_PrintCompact("S", 14, 6, v->scan_hold ? COLOR_RX : COLOR_WARN, bg);
	if (v->lamp)
		UI_PrintCompact("L", 18, 6, v->strobe ? COLOR_TX : COLOR_WARN, bg);
	if (v->warning)
		UI_PrintCompact("!", 22, 6, COLOR_TX, bg);
	if (v->locked)
		UI_PrintCompact("K", 26, 6, COLOR_WARN, bg);
}

static void draw_status(const UiMain_t *v, bool full)
{
	const UiMain_t *o = &s_shown;
	uint16_t bg = gNightVisionOn ? COLOR_BG : COLOR_BAR;
	char voltage[6];
	uint32_t f = v->side[v->rf_side & 1u].freq;
	uint32_t old_f = o->side[o->rf_side & 1u].freq;

	if (full) {
		ST7735S_FillRect(0, 0, LCD_WIDTH, BAR_H, bg);
		UI_PrintCompact(UI_BRAND_TEXT, 1, 0, COLOR_TEXT, bg);
	}
	if (full || v->fkey != o->fkey || v->dual_watch != o->dual_watch || v->scan != o->scan ||
	    v->scan_hold != o->scan_hold || v->lamp != o->lamp || v->strobe != o->strobe ||
	    v->warning != o->warning || v->locked != o->locked) {
		ST7735S_FillRect(0, 6, 31, 5, bg);
		draw_compact_status(v, bg);
	}
	if (full || v->battery_mv != o->battery_mv) {
		ST7735S_FillRect(34, 6, 20, 5, bg);
		voltage_text(v->battery_mv, voltage);
		UI_PrintCompact(voltage, 34, 6, v->battery_low ? COLOR_TX : COLOR_TEXT, bg);
	}
	if (full || v->rf_side != o->rf_side || f != old_f) {
		ST7735S_FillRect(57, 6, 48, 5, bg);
		UI_PrintCompact(band_tag(f), 57, 6, COLOR_INFO, bg);
	}
}

/* ------------------------------------------------------------------------------------------- side panels */
static uint8_t panel_y(uint8_t side) { return side ? (uint8_t)(PANEL_Y0 + DUAL_PANEL_STEP) : PANEL_Y0; }
static uint8_t panel_height(const UiMain_t *v) { return v->single ? PANEL_H : DUAL_PANEL_H; }

static void draw_meter(uint8_t y, int8_t lit, uint8_t state)
{
	if (lit < 0) {
		ST7735S_FillRect(104, y, 22, 9, COLOR_BG);
		return;
	}
	for (int i = 0; i < UI_METER_BARS; i++) {
		uint8_t h = (uint8_t)(3 + i), x = (uint8_t)(105 + 3 * i);
		uint16_t c = i < lit ? (state == UI_STATE_TX ? COLOR_TX : COLOR_RX) : COLOR_FAINT;
		if (h < 9)
			ST7735S_FillRect(x, y, 2, (uint8_t)(9 - h), COLOR_BG);
		ST7735S_FillRect(x, (uint8_t)(y + 9 - h), 2, h, c);
	}
}

static bool ago(const UiSide_t *s) { return s->since[0] && s->state == UI_STATE_IDLE && s->meter <= 0; }

static void draw_ago(const UiSide_t *s, uint8_t y)
{
	char b[7] = "      ";
	unsigned n = 0;

	while (s->since[n])
		n++;
	for (unsigned i = 0; i < n; i++)
		b[6u - n + i] = s->since[i];
	UI_PrintString(b, 91, y, s->since_new ? COLOR_RX : COLOR_DIM, COLOR_BG, 1);
}

static uint16_t freq_color(const UiSide_t *s, bool active)
{
	if (s->state == UI_STATE_TX)
		return COLOR_TX;
	if (s->state == UI_STATE_RX)
		return COLOR_RX;
	return active ? COLOR_TEXT : COLOR_DIM;
}

static unsigned length(const char *s)
{
	unsigned n = 0;

	while (s[n])
		n++;
	return n;
}

static uint8_t compact_tag(const char *s, uint8_t x, uint8_t y, uint16_t color, uint8_t limit, uint8_t gap)
{
	char b[22];
	unsigned n = 0;
	while (s[n] && n < sizeof b - 1 && x + (n + 1u) * UI_FONT6X6_WIDTH + 3u <= limit) {
		b[n] = s[n];
		n++;
	}
	b[n] = 0;
	return (uint8_t)(UI_PrintBadge6x6(b, x, y, COLOR_BG, color, COLOR_BG) + gap);
}

static void draw_tags(const UiSide_t *s, uint8_t y, bool active)
{
	uint16_t c = active ? COLOR_INFO : COLOR_DIM;
	const char *mode = s->wfm ? "WFM" : s->mode[0] ? s->mode : s->am > 1 ? "USB" : s->am ? "AM" : "FM";
	char tone[18], sq[4] = "SQ0", *p = tone;
	uint8_t x = 2, gap = 3, sq_x = LCD_WIDTH - 21;
	unsigned w;

	if (s->tone_kind != UI_TONE_NONE) {
		const char *q = s->tone;
		bool split = false;
		for (const char *r = q; *r; r++)
			split |= *r == '/';
		if (s->tone_kind == UI_TONE_CTCSS && !split) {
			*p++ = 'C'; *p++ = 'T'; *p++ = ' ';
		}
		while (*q && p < tone + sizeof tone - 1)
			*p++ = *q++;
	}
	*p = 0;
	sq[2] = (char)('0' + s->squelch % 10u);
	w = 2u + 6u * length(mode) + 6u;
	if (!s->wfm)
		w += 24u;
	if (s->shift)
		w += 12u;
	if (tone[0])
		w += 6u * length(tone) + 6u;
	if (!s->wfm && w > sq_x) {
		gap = 1;
		sq_x = LCD_WIDTH - 9;
	}

	ST7735S_FillRect(0, y, LCD_WIDTH, 9, COLOR_BG);
	if (s->name_freq) {
		uint8_t limit = s->wfm ? LCD_WIDTH : (uint8_t)(sq_x - 2u);
		y += 2u;
		x = compact_tag(mode, 2, y, c, limit, gap);
		if (!s->wfm) {
			x = compact_tag(s->narrow ? "N" : "W", x, y, c, limit, gap);
			x = compact_tag(s->high_power ? "H" : "L", x, y,
			                active && s->high_power ? COLOR_WARN : c, limit, gap);
		}
		if (s->shift)
			x = compact_tag(s->shift > 0 ? "+" : "-", x, y, c, limit, gap);
		if (tone[0])
			compact_tag(tone, x, y, c, limit, gap);
		if (!s->wfm)
			UI_PrintBadge6x6(sq_x == LCD_WIDTH - 9 ? sq + 2 : sq, sq_x, y, COLOR_BG, c, COLOR_BG);
		return;
	}
	x = (uint8_t)(pill(x, y, mode, c) - 3 + gap);
	if (!s->wfm) {
		x = (uint8_t)(pill(x, y, s->narrow ? "N" : "W", c) - 3 + gap);
		x = (uint8_t)(pill(x, y, s->high_power ? "H" : "L", active && s->high_power ? COLOR_WARN : c) - 3 + gap);
	}
	if (s->shift)
		x = (uint8_t)(pill(x, y, s->shift > 0 ? "+" : "-", c) - 3 + gap);
	if (tone[0])
		pill(x, y, tone, c);
	if (!s->wfm)
		pill(sq_x, y, sq_x == LCD_WIDTH - 9 ? sq + 2 : sq, active ? COLOR_TEXT : COLOR_DIM);
}

#define NOTX_X 15u

static void draw_no_tx(uint8_t y)
{
	const Icon_t *t = &ICON_NOTX_TEXT, *x = &ICON_NOTX_CROSS;
	uint8_t stride = (uint8_t)((t->w + 7u) / 8u);

	ST7735S_SetWindow(1, y, t->w, t->h);
	for (uint8_t row = 0; row < t->h; row++)
		for (uint8_t col = 0; col < t->w; col++) {
			unsigned i = row * stride + col / 8u, bit = 7u - col % 8u;
			ST7735S_PushPixel(x->bits[i] >> bit & 1u ? COLOR_TX : t->bits[i] >> bit & 1u ? COLOR_TEXT : COLOR_BG);
		}
	ST7735S_End();
}

static bool scan_panel(const UiMain_t *v, uint8_t n)
{
	return v->active == n && v->scan && !v->scan_hold && v->side[n].state == UI_STATE_IDLE && !v->entry[0];
}

static void scan_text(const char *text, uint8_t x, uint8_t y, uint16_t color)
{
	UI_PrintString(text, x, y, color, COLOR_BG, 1);
}

static void draw_scan(const UiMain_t *v, uint8_t n, bool full)
{
	const UiSide_t *s = &v->side[n], *o = &s_shown.side[n];
	uint8_t y = v->single ? SINGLE_Y : panel_y(n);
	uint8_t detail = v->single ? 43u : 23u, progress = v->single ? 72u : 39u;
	char b[12], count[8];
	if (full) {
		UI_DrawIcon(n ? &ICON_SIDE_B : &ICON_SIDE_A, 2, (uint8_t)(y + 1), COLOR_ACCENT, COLOR_BG);
		if (!v->single)
			ST7735S_FillRect(0, (uint8_t)(y + panel_height(v) - 1), LCD_WIDTH, 1, COLOR_ACCENT);
		UI_PrintString("SCANNING", 10, (uint8_t)(y + (v->single ? 23u : 12u)), COLOR_TEXT, COLOR_BG, v->single ? 2 : 1);
	}
	if (full || differ(s->label, o->label))
		UI_PrintPadded(s->label, 14, (uint8_t)(y + 2), COLOR_TEXT, COLOR_BG, 12);
	if (full || s->freq != o->freq || s->name_freq != o->name_freq || differ(s->big, o->big)) {
		ST7735S_FillRect(0, (uint8_t)(y + detail), LCD_WIDTH, 16, COLOR_BG);
		scan_text(s->big[0] ? s->big : UI_FormatFreq(b, s->freq), 10, (uint8_t)(y + detail), COLOR_TEXT);
		if (s->name_freq)
			UI_PrintString(UI_FormatFreq(b, s->freq), 10, (uint8_t)(y + detail + 8), COLOR_DIM, COLOR_BG, 1);
	}
	if (full || v->scan_pos != s_shown.scan_pos || v->scan_total != s_shown.scan_total) {
		ST7735S_FillRect(0, (uint8_t)(y + progress), LCD_WIDTH, 8, COLOR_BG);
		if (v->scan_total) {
			const char *p = UI_FormatDec(b, v->scan_pos, v->scan_pos >= 100 ? 3 : v->scan_pos >= 10 ? 2 : 1);
			unsigned at = 0;
			while (*p && at < 3) count[at++] = *p++;
			count[at++] = '/';
			p = UI_FormatDec(b, v->scan_total, v->scan_total >= 100 ? 3 : v->scan_total >= 10 ? 2 : 1);
			while (*p && at < sizeof count - 1) count[at++] = *p++;
			count[at] = 0;
			scan_text(count, (uint8_t)(126u - at * 6u), (uint8_t)(y + progress), COLOR_INFO);
			unsigned lit = (unsigned)v->scan_pos * 20u / v->scan_total;
			for (unsigned i = 0; i < 20; i++)
				ST7735S_FillRect((uint8_t)(10 + i * 3), (uint8_t)(y + progress + 3), 2, 3,
				                 i < lit ? COLOR_ACCENT : COLOR_FAINT);
		}
	}
}

#if CHANNEL_NAMES16
static uint32_t s_scroll_start;
static uint8_t s_scroll_offset, s_font_revision;
static bool s_scroll_changed;
unsigned UI_NameWindowOffset(unsigned len, unsigned cell, unsigned window, uint32_t elapsed_ms)
{
	if (!cell || !window || len * cell <= window) return 0;
	unsigned end = len * cell - window, steps = (end + cell - 1u) / cell;
	uint32_t end_at = 3000u + (steps - 1u) * 350u;
	if (elapsed_ms < 3000u || elapsed_ms >= end_at + 3000u) return 0;
	unsigned offset = (1u + (elapsed_ms - 3000u) / 350u) * cell;
	return offset < end ? offset : end;
}

static unsigned name_window(uint8_t x)
{
	unsigned w = LCD_WIDTH - x - 2u;
	return w < 113u ? w : 113u;
}

static uint8_t name_height(void)
{
	return UFONT_Ready() ? UFONT_Height() : 12u;
}

static void draw_name(const char *s, uint8_t x, uint8_t y, uint16_t color, bool active)
{
	unsigned off = active ? s_scroll_offset : 0;
	if (UFONT_Ready())
		UFONT_PrintWindow(s, x, y, (uint8_t)name_window(x), off, color, COLOR_BG);
	else UI_PrintWindow9x12(s, x, y, (uint8_t)name_window(x), off, color, COLOR_BG);
}
#else
#define s_scroll_changed false
#endif

static void draw_side(const UiMain_t *v, uint8_t n, bool full)
{
	const UiSide_t *s = &v->side[n], *o = &s_shown.side[n];
	bool active = v->active == n, was = s_shown.active == n;
	bool typing = active && v->entry[0], typed = was && s_shown.entry[0];
	uint8_t y = v->single ? SINGLE_Y : panel_y(n);
	uint8_t big = v->single ? SINGLE_BIG : 11u, tags = v->single ? SINGLE_TAGS : 28u;
	char b[12];
	bool layout_changed = s->name_freq != o->name_freq || s->channel_name != o->channel_name;

	bool scanning = scan_panel(v, n), scanned = scan_panel(&s_shown, n);
	if (scanning != scanned) {
		ST7735S_FillRect(0, y, LCD_WIDTH,
		                 v->single ? PANEL_Y0 + 2 * PANEL_H + PANEL_GAP - 1 - y :
		                 (uint8_t)(panel_height(v) + (n ? 8u : 0u)), COLOR_BG);
		full = true;
	}
	if (scanning) {
		draw_scan(v, n, full);
		return;
	}

	if (full || active != was) {
		UI_DrawIcon(n ? &ICON_SIDE_B : &ICON_SIDE_A, 2, (uint8_t)(y + 1), active ? COLOR_ACCENT : COLOR_DIM, COLOR_BG);
		if (!v->single)
			ST7735S_FillRect(0, (uint8_t)(y + panel_height(v) - 1), LCD_WIDTH, 1, active ? COLOR_ACCENT : COLOR_BAR);
	}
	if (full || active != was || layout_changed || differ(s->label, o->label)) {
		if (s->name_freq) {
			ST7735S_FillRect(14, (uint8_t)(y + 2), 72, 8, COLOR_BG);
			UI_PrintString6x6(s->label[0] ? s->label : "VFO", 14, (uint8_t)(y + 3), COLOR_DIM, COLOR_BG);
		} else
		UI_PrintPadded(s->label[0] ? s->label : "VFO", 14, (uint8_t)(y + 2), active ? COLOR_TEXT : COLOR_DIM, COLOR_BG, 12);
	}
	bool a = ago(s), changed = full || a != ago(o);
	if (changed)
		ST7735S_FillRect(91, (uint8_t)(y + 1), 37, 9, COLOR_BG);
	if (a && (changed || differ(s->since, o->since) || s->since_new != o->since_new))
		draw_ago(s, (uint8_t)(y + 2));
	if (!a && (changed || s->state != o->state)) {
		if (s->state == UI_STATE_IDLE)
			ST7735S_FillRect(92, (uint8_t)(y + 1), 9, 9, COLOR_BG);
		else
			UI_DrawIcon(s->state == UI_STATE_TX ? &ICON_STATE_TX : &ICON_STATE_RX, 92, (uint8_t)(y + 1),
			            s->state == UI_STATE_TX ? COLOR_TX : COLOR_RX, COLOR_BG);
	}
	if (v->single && !a && (changed || s->meter != o->meter || s->state != o->state))
		draw_meter((uint8_t)(y + 1), s->meter, s->state);

	bool text_changed = (active && s_scroll_changed) || full || typed != typing || active != was || s->freq != o->freq
	                    || differ(s->big, o->big) || s->state != o->state || s->rx_only != o->rx_only || layout_changed;
	if (!full && (layout_changed || ((s->name_freq || s->channel_name) && typed != typing)))
		ST7735S_FillRect(0, (uint8_t)(y + 11), LCD_WIDTH, (uint8_t)(tags - 11), COLOR_BG);
	if (!typing && s->name_freq) {
		if (text_changed) {
			uint8_t bx = s->rx_only ? NOTX_X : 10u;
#if CHANNEL_NAMES16
			uint8_t height = name_height();
#else
			bool font = UFONT_Ready() && length(s->big) * UFONT_Width() <= (unsigned)LCD_WIDTH - bx;
			uint8_t height = font ? UFONT_Height() : 12u;
#endif
			uint8_t ny = v->single ? big - 3u : (uint8_t)(13u - (height > 12u ? height - 12u : 0u));
			ST7735S_FillRect(0, (uint8_t)(y + 11), LCD_WIDTH, (uint8_t)(tags - 11), COLOR_BG);
			if (s->rx_only) draw_no_tx((uint8_t)(y + ny + 2));
#if CHANNEL_NAMES16
			draw_name(s->big, bx, (uint8_t)(y + ny), freq_color(s, active), active);
#else
			if (font) UFONT_Print(s->big, bx, (uint8_t)(y + ny), freq_color(s, active), COLOR_BG, 12);
			else UI_PrintWindow9x12(s->big, bx, (uint8_t)(y + ny), (uint8_t)(LCD_WIDTH - bx), 0, freq_color(s, active), COLOR_BG);
#endif
			UI_PrintString6x6(UI_FormatFreq(b, s->freq), bx, (uint8_t)(y + ny + height + 2), COLOR_DIM, COLOR_BG);
		}
	} else if (typing) {
		if (!full && !typed && (o->rx_only
#if CHANNEL_NAMES16
		    || o->channel_name
#endif
		    ))
			ST7735S_FillRect(0, (uint8_t)(y + big), LCD_WIDTH, 14, COLOR_BG);
		if (full || !typed || layout_changed || differ(v->entry, s_shown.entry))
			UI_PrintString(v->entry, 10, (uint8_t)(y + big), COLOR_WARN, COLOR_BG, 2);
	} else if (text_changed) {
		uint8_t bx = s->rx_only ? NOTX_X : 10u;
		const char *t = s->big[0] ? s->big : UI_FormatFreq(b, s->freq);
		if (!full)
			ST7735S_FillRect(0, (uint8_t)(y + big + 14), LCD_WIDTH, 1, COLOR_BG);
		if (!full && (s->rx_only != o->rx_only
#if CHANNEL_NAMES16
		    || typed
#endif
		    ))
			ST7735S_FillRect(0, (uint8_t)(y + big), LCD_WIDTH, 14, COLOR_BG);
		if (s->rx_only)
			draw_no_tx((uint8_t)(y + big + 1));
		unsigned len = length(t);
#if CHANNEL_NAMES16
		if (s->channel_name && s->big[0]) {
			ST7735S_FillRect(bx, (uint8_t)(y + big), (uint8_t)(LCD_WIDTH - bx), 14, COLOR_BG);
			draw_name(t, bx, (uint8_t)(y + big + (14u - name_height()) / 2u), freq_color(s, active), active);
		} else {
#endif
		if (!full && s->big[0] && UFONT_Ready() && len * UFONT_Width() > LCD_WIDTH - bx - 2u)
			ST7735S_FillRect(bx, (uint8_t)(y + big), (uint8_t)(LCD_WIDTH - bx), 14, COLOR_BG);
		if (s->big[0] && UFONT_Ready() && len * UFONT_Width() <= LCD_WIDTH - bx - 2u) {
			ST7735S_FillRect(bx, (uint8_t)(y + big), (uint8_t)(LCD_WIDTH - bx), 14, COLOR_BG);
			UFONT_Print(t, bx, (uint8_t)(y + big + (14u - UFONT_Height()) / 2u), freq_color(s, active), COLOR_BG,
			            (uint8_t)len);
		} else if (s->channel_name) {
			ST7735S_FillRect(bx, (uint8_t)(y + big), (uint8_t)(LCD_WIDTH - bx), 14, COLOR_BG);
			UI_PrintWindow9x12(t, bx, (uint8_t)(y + big + 1u), (uint8_t)(LCD_WIDTH - bx), 0, freq_color(s, active), COLOR_BG);
		} else if (len <= 9) {
			char p[10];
			unsigned i = 0;
			for (; i < 9 && t[i]; i++)
				p[i] = t[i];
			for (; i < 9; i++)
				p[i] = ' ';
			p[9] = 0;
			UI_PrintString(p, bx, (uint8_t)(y + big), freq_color(s, active), COLOR_BG, 2);
		} else {
			char l1[13], l2[13];
			unsigned cut = (len + 1) / 2, skip = 0, i;
			for (unsigned d = 0; d <= len / 2; d++) {
				if (cut >= d && cut - d > 0 && t[cut - d] == ' ') { cut -= d; skip = 1; break; }
				if (cut + d < len && t[cut + d] == ' ') { cut += d; skip = 1; break; }
			}
			for (i = 0; i < cut && i < 12; i++)
				l1[i] = t[i];
			l1[i] = 0;
			for (i = 0; cut + skip + i < len && i < 12; i++)
				l2[i] = t[cut + skip + i];
			l2[i] = 0;
			ST7735S_FillRect(bx, (uint8_t)(y + big), 108, 14, COLOR_BG);
			UI_PrintString(l1, bx, (uint8_t)(y + big), freq_color(s, active), COLOR_BG, 1);
			UI_PrintString(l2, bx, (uint8_t)(y + big + 8), freq_color(s, active), COLOR_BG, 1);
		}
#if CHANNEL_NAMES16
		}
#endif
	}
	if (full || active != was || layout_changed || s->am != o->am || s->narrow != o->narrow || s->wfm != o->wfm || s->high_power != o->high_power
	    || s->squelch != o->squelch
	    || differ(s->mode, o->mode)
	    || s->shift != o->shift || s->tone_kind != o->tone_kind || differ(s->tone, o->tone))
		draw_tags(s, (uint8_t)(y + tags), active);
}

#define MIC_SEGS UI_MIC_SEGS
static uint8_t mic_x(const char *text)
{
	unsigned n = 0;

	while (text[n])
		n++;
	return (uint8_t)(6u * n + (LCD_WIDTH - 6u * n - MIC_SEGS * 3u) / 2u);
}

static void draw_mic(int8_t lit, uint8_t x0)
{
	for (int i = 0; i < MIC_SEGS; i++) {
		uint16_t c = i >= lit ? COLOR_FAINT : i * 6 >= MIC_SEGS * 5 ? COLOR_TX : i * 3 >= MIC_SEGS * 2 ? COLOR_WARN : COLOR_RX;
		ST7735S_FillRect((uint8_t)(x0 + 3 * i), BOTTOM_Y + 2, 2, 7, c);
	}
}

static void rssi_text(const UiMain_t *v, char b[10])
{
	char *p = b;
	int value = v->rssi_dbm;

	if (!v->rssi_valid) {
		b[0] = '-'; b[1] = '-'; b[2] = 'd'; b[3] = 'B'; b[4] = 'm'; b[5] = 0;
		return;
	}
	if (value < 0) {
		*p++ = '-';
		value = -value;
	}
	if (value >= 100)
		*p++ = (char)('0' + value / 100u);
	if (value >= 10)
		*p++ = (char)('0' + value / 10u % 10u);
	*p++ = (char)('0' + value % 10u);
	*p++ = 'd'; *p++ = 'B'; *p++ = 'm'; *p = 0;
}

static void tx_time_text(uint16_t seconds, char b[5])
{
	if (seconds > 999u)
		seconds = 999u;
	if (seconds >= 100u) {
		b[0] = (char)('0' + seconds / 100u);
		b[1] = (char)('0' + seconds / 10u % 10u);
		b[2] = (char)('0' + seconds % 10u);
		b[3] = 's'; b[4] = 0;
	} else {
		b[0] = (char)('0' + seconds / 10u);
		b[1] = (char)('0' + seconds % 10u);
		b[2] = 's'; b[3] = 0;
	}
}

/* 3-Zone Running Wave Color Selector (RX: Green -> Yellow -> Cyan | TX: Yellow -> Orange -> Red) */
static uint16_t wave_zone_color(uint8_t x, bool is_tx)
{
	if (gNightVisionOn)
		return is_tx ? COLOR_TX : COLOR_RX;
	if (!is_tx) {
		if (x < (WAVE_W / 3u))        return RGB565(0, 235, 90);    /* Zone 1: Bright Green */
		if (x < (WAVE_W * 2u) / 3u)   return RGB565(255, 240, 30);  /* Zone 2: Bright Yellow */
		return RGB565(0, 225, 255);                                 /* Zone 3: Bright Cyan */
	} else {
		if (x < (WAVE_W / 3u))        return RGB565(255, 240, 40);  /* Zone 1: Yellow */
		if (x < (WAVE_W * 2u) / 3u)   return RGB565(255, 140, 20);  /* Zone 2: Tactical Orange */
		return RGB565(245, 25, 35);                                 /* Zone 3: Vivid Red */
	}
}

/* Expanded Center RX/TX 3-Zone Running Sine Wave Renderer */
static void draw_center_wave(const UiMain_t *v)
{
	const UiSide_t *s = &v->side[v->rf_side & 1u];
	bool is_tx = (s->state == UI_STATE_TX);
	bool is_rx = (s->state == UI_STATE_RX && s->meter > 0);

	if (is_tx || is_rx)
		s_wave_phase = (uint8_t)((s_wave_phase + 2u) & 0x0Fu);

	uint8_t amp = 1u;
	if (is_tx) {
		amp = s->high_power ? 7u : 5u;
	} else if (is_rx) {
		amp = (uint8_t)(2u + ((unsigned)s->meter * 5u) / UI_METER_BARS);
		if (amp > 7u) amp = 7u;
	}

	ST7735S_FillRect(WAVE_X0, CENTER_Y, WAVE_W, CENTER_H, COLOR_BG);
	ST7735S_FillRect(WAVE_X0, WAVE_MID_Y, WAVE_W, 1, COLOR_FAINT);

	uint8_t prev_y = WAVE_MID_Y;
	for (uint8_t x = 0; x < WAVE_W; x++) {
		uint8_t idx = is_tx
		            ? (uint8_t)((x + s_wave_phase) & 0x0Fu)
		            : (uint8_t)((x - s_wave_phase) & 0x0Fu);
		int16_t dy = (int16_t)((SINE_16[idx] * (int16_t)amp) / 7);
		uint8_t cur_y = (uint8_t)(WAVE_MID_Y - dy);
		uint16_t col = (is_tx || is_rx) ? wave_zone_color(x, is_tx) : COLOR_DIM;

		ST7735S_FillRect((uint8_t)(WAVE_X0 + x), cur_y, 1, 2, col);
		if (x > 0) {
			uint8_t y0 = (cur_y < prev_y) ? cur_y : prev_y;
			uint8_t y1 = (cur_y > prev_y) ? cur_y : prev_y;
			ST7735S_FillRect((uint8_t)(WAVE_X0 + x), y0, 1, (uint8_t)(y1 - y0 + 1u), col);
		}
		prev_y = cur_y;
	}
}

static void draw_center(const UiMain_t *v, bool full)
{
	const UiSide_t *s = &v->side[v->rf_side & 1u];
	const UiSide_t *o = &s_shown.side[s_shown.rf_side & 1u];
	bool scanning = scan_panel(v, 0), was_scanning = scan_panel(&s_shown, 0);
	bool rescanning = scanning != was_scanning;

	if (scanning) {
		if (full || rescanning)
			ST7735S_FillRect(0, CENTER_Y, LCD_WIDTH, CENTER_H, COLOR_BG);
		return;
	}
	if (full || rescanning)
		ST7735S_FillRect(0, CENTER_Y, LCD_WIDTH, CENTER_H, COLOR_BG);

	if (full || rescanning || s->state != o->state) {
		UI_PrintPadded("RX", 2, CENTER_Y, s->state == UI_STATE_RX ? COLOR_RX : COLOR_INFO, COLOR_BG, 2);
		UI_PrintPadded("TX", 2, (uint8_t)(CENTER_Y + CENTER_ROW_STEP),
		               s->state == UI_STATE_TX ? COLOR_TX : COLOR_INFO, COLOR_BG, 2);
	}

	draw_center_wave(v);

	if (full || rescanning || v->rf_side != s_shown.rf_side ||
	    v->rssi_valid != s_shown.rssi_valid || v->rssi_dbm != s_shown.rssi_dbm) {
		char text[10];
		rssi_text(v, text);
		UI_PrintPadded(text, 74, CENTER_Y, COLOR_DIM, COLOR_BG, 9);
	}
	if (full || rescanning || v->rf_side != s_shown.rf_side ||
	    s->state != o->state || s->high_power != o->high_power || v->tx_seconds != s_shown.tx_seconds) {
		const char *power = s->high_power ? "HI" : "LO";
		char time[5];
		tx_time_text(v->tx_seconds, time);
		UI_PrintPadded(power, 74, (uint8_t)(CENTER_Y + CENTER_ROW_STEP), COLOR_WARN, COLOR_BG, 2);
		UI_PrintPadded(time, 94, (uint8_t)(CENTER_Y + CENTER_ROW_STEP),
		               s->state == UI_STATE_TX ? COLOR_TX : COLOR_DIM, COLOR_BG, 4);
	}
}

/* ------------------------------------------------------------------------------------------- whole screen */
void UI_MainDraw(const UiMain_t *v, bool full)
{
	if (!v)
		return;
	if (v->single != s_shown.single)
		full = true;
#if CHANNEL_NAMES16
	{
		const UiSide_t *s = &v->side[v->active & 1u], *o = &s_shown.side[s_shown.active & 1u];
		uint8_t bx = s->rx_only ? NOTX_X : 10u;
		uint8_t rev = UFONT_Revision();
		s_scroll_changed = false;
		if (full || v->active != s_shown.active || rev != s_font_revision ||
		    s->channel_name != o->channel_name || s->rx_only != o->rx_only || differ(s->big, o->big)) {
			s_scroll_start = v->now_ms;
			s_scroll_offset = 0;
			s_font_revision = rev;
		} else if (s->channel_name && s->big[0]) {
			uint8_t off = (uint8_t)UI_NameWindowOffset(length(s->big), UFONT_Ready() ? UFONT_Width() : 9u,
			                                           name_window(bx), v->now_ms - s_scroll_start);
			if (off != s_scroll_offset) {
				s_scroll_offset = off;
				s_scroll_changed = true;
			}
		} else {
			s_scroll_offset = 0;
		}
	}
#endif
	if (full)
		ST7735S_FillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, COLOR_BG);
	draw_status(v, full);
	draw_side(v, 0, full);
	draw_center(v, full);
	if (!v->single)
		draw_side(v, 1, full);
	if (full || differ(v->bottom, s_shown.bottom) || v->bottom_color != s_shown.bottom_color ||
	    v->mic != s_shown.mic || (v->mic >= 0 && v->mic != s_shown.mic)) {
		ST7735S_FillRect(0, BOTTOM_Y, LCD_WIDTH, LCD_HEIGHT - BOTTOM_Y, COLOR_BG);
		if (v->bottom[0])
			UI_PrintString(v->bottom, 2, (uint8_t)(BOTTOM_Y + 2), v->bottom_color ? v->bottom_color : COLOR_DIM, COLOR_BG, 1);
		if (v->mic >= 0)
			draw_mic(v->mic, mic_x(v->bottom));
	}
	s_shown = *v;
}

/* Open-UV5R-Mini: compact 3x5 text for the main header and boot screen. */
#include "ui/compact.h"
#include "driver/st7735s.h"
#include "ui/font.h"
#include "app/night_vision.h"

uint8_t UI_PrintCompact(const char *str, uint8_t x, uint8_t y, uint16_t fg, uint16_t bg)
{
	static const uint8_t source_row[5] = { 0, 1, 3, 5, 6 };

	fg = NightVision_FilterColor(fg);
	bg = NightVision_FilterColor(bg);
	while (*str && x + 4u <= LCD_WIDTH && y + 5u <= LCD_HEIGHT) {
		char c = *str++;
		const uint8_t *glyph;

		if (c >= 'a' && c <= 'z')
			c -= 'a' - 'A';
		if (c < FONT_FIRST || c > FONT_LAST)
			c = '?';
		glyph = gFont5x7[c - FONT_FIRST];
		ST7735S_SetWindow(x, y, 4, 5);
		for (uint8_t row = 0; row < 5; row++)
			for (uint8_t col = 0; col < 4; col++) {
				bool on = false;
				if (col < 3) {
					uint8_t bit = source_row[row];
					on = col == 0 ? ((glyph[0] | glyph[1]) >> bit) & 1u :
					     col == 1 ? (glyph[2] >> bit) & 1u :
					     ((glyph[3] | glyph[4]) >> bit) & 1u;
				}
				ST7735S_PushPixel(on ? fg : bg);
			}
		ST7735S_End();
		x = (uint8_t)(x + 4u);
	}
	return x;
}

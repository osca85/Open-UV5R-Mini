#include <stdio.h>
#include "app/night_vision.h"
#include "ui/theme.h"

uint16_t gTheme[THEME_COUNT] = {
	THEME_DEFAULT_BG, THEME_DEFAULT_BAR, THEME_DEFAULT_TEXT, THEME_DEFAULT_DIM, THEME_DEFAULT_FAINT,
	THEME_DEFAULT_ACCENT, THEME_DEFAULT_INFO, THEME_DEFAULT_RX, THEME_DEFAULT_TX, THEME_DEFAULT_WARN,
};

static int fails;

static void check(bool passed, const char *name)
{
	printf("%s %s\n", passed ? "ok  " : "FAIL", name);
	if (!passed)
		fails++;
}

int main(void)
{
	check(!gNightVisionOn, "normal screen mode is enabled by default at boot");
	gNightVisionOn = false;
	check(NightVision_FilterColor(0xFFFFu) == 0xFFFFu, "disabled: preserves source color");
	check(NightVision_FilterColor(THEME_DEFAULT_FAINT) == THEME_DEFAULT_FAINT, "disabled: preserves inactive meter color");

	gNightVisionOn = true;
	check(NightVision_FilterColor(0x0000u) == 0x0000u, "black remains black");
	check(NightVision_FilterColor(gTheme[THEME_FAINT]) == NIGHT_VISION_DIM_GREEN, "inactive meter color is dim green");
	check(NightVision_FilterColor(NIGHT_VISION_DIM_GREEN) == NIGHT_VISION_DIM_GREEN, "dim green remains stable on repeat filtering");
	check(NightVision_FilterColor(THEME_DEFAULT_TEXT) == NIGHT_VISION_GREEN, "text becomes bright green");
	check(NightVision_FilterColor(gTheme[THEME_BAR]) == NIGHT_VISION_GREEN, "nonblack graphics become bright green");
	check(NightVision_FilterColor(NIGHT_VISION_METER_0) == NIGHT_VISION_METER_0, "night meter gradient keeps its bright end");
	check(NightVision_FilterColor(NIGHT_VISION_METER_7) == NIGHT_VISION_METER_7, "night meter gradient keeps its dim end");
	gTheme[THEME_BG] = 0x1234u;
	check(NightVision_FilterColor(gTheme[THEME_BG]) == 0x0000u, "custom background becomes black");
	gTheme[THEME_FAINT] = 0x39E7u;
	check(NightVision_FilterColor(gTheme[THEME_FAINT]) == NIGHT_VISION_DIM_GREEN, "custom inactive meter color is dim green");
	check(NightVision_FilterColor(0x39E7u) == NIGHT_VISION_DIM_GREEN, "inactive meter color remains dim after mapping");
	return fails ? 1 : 0;
}

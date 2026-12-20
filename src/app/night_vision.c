/* Open-UV5R-Mini: global green night vision display mode. */
#include "app/night_vision.h"
#include "ui/theme.h"

bool gNightVisionOn = false;

uint16_t NightVision_FilterColor(uint16_t color)
{
	if (!gNightVisionOn)
		return color;
	if (color == 0x0000u || color == COLOR_BG)
		return 0x0000u;
	if (color == COLOR_FAINT || color == NIGHT_VISION_DIM_GREEN)
		return NIGHT_VISION_DIM_GREEN;
	return NIGHT_VISION_GREEN;
}

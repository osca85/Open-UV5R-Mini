/* Open-UV5R-Mini: global green night vision display mode. */
#ifndef APP_NIGHT_VISION_H
#define APP_NIGHT_VISION_H

#include <stdbool.h>
#include <stdint.h>

#define NIGHT_VISION_GREEN      0x07E0u
#define NIGHT_VISION_DIM_GREEN  0x0320u

extern bool gNightVisionOn;

uint16_t NightVision_FilterColor(uint16_t color);

#endif

/* Open-UV5R-Mini: global green night vision display mode. */
#ifndef APP_NIGHT_VISION_H
#define APP_NIGHT_VISION_H

#include <stdbool.h>
#include <stdint.h>

#define NIGHT_VISION_GREEN      0x07E0u
#define NIGHT_VISION_DIM_GREEN  0x0320u
#define NIGHT_VISION_METER_0    0x07E0u
#define NIGHT_VISION_METER_1    0x07A0u
#define NIGHT_VISION_METER_2    0x0760u
#define NIGHT_VISION_METER_3    0x0720u
#define NIGHT_VISION_METER_4    0x06E0u
#define NIGHT_VISION_METER_5    0x06A0u
#define NIGHT_VISION_METER_6    0x0660u
#define NIGHT_VISION_METER_7    0x0620u

extern bool gNightVisionOn;

uint16_t NightVision_FilterColor(uint16_t color);

#endif

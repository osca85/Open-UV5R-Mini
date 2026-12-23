/* Open-UV5R-Mini: board bring-up. */
#include "board.h"
#include "driver/gpio.h"
#include "driver/system.h"

void BOARD_Init(void)
{
	GPIO_ConfigOutput(PIN_POWER_HOLD, true);
	GPIO_ConfigOutput(PIN_LCD_BACKLIGHT, true);
	GPIO_ConfigInput(PIN_POWER_SENSE, true);

	/* NalinFW Hardware Bring-up: RX Front-End Band Switch & Status LED */
	GPIO_ConfigOutput(PIN_RX_FRONT, true);
	GPIO_ConfigOutput(PIN_LED_RX, false);
}

void BOARD_PowerOff(void)
{
	GPIO_ClearBit(PIN_POWER_HOLD);
	SYSTEM_DelayMs(250);
	for (;;)
		;
}

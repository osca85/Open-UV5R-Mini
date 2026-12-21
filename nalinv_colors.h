#ifndef NALINV_COLORS_H
#define NALINV_COLORS_H

#include <stdint.h>

// ============================================================================
// 1. Base palette (RGB565)
// ============================================================================
#define COLOR_BLACK         0x0000
#define COLOR_WHITE         0xFFFF
#define COLOR_DARK_GRAY     0x2104
#define COLOR_GRAY          0x4208
#define COLOR_SILVER        0xBDF7

// ============================================================================
// 2. Standard UI and S-meter palette
// ============================================================================
#define COLOR_CYAN          0x07FF
#define COLOR_LIGHT_BLUE    0x5DFF
#define COLOR_BLUE          0x001F
#define COLOR_GREEN         0x07E0
#define COLOR_YELLOW        0xFFE0
#define COLOR_ORANGE        0xFD20
#define COLOR_RED           0xF800

// ============================================================================
// 3. Night Vision: phosphor green
// ============================================================================
#define NV_PHOS_G_BRIGHT    0x07E8
#define NV_PHOS_G_DIM       0x03E0
#define NV_PHOS_G_DARK      0x0180

// ============================================================================
// 4. Night Vision: tactical red
// ============================================================================
#define NV_TAC_RED_BRIGHT   0xF800
#define NV_TAC_RED_DIM      0x7800
#define NV_TAC_RED_DARK     0x3000

// ============================================================================
// 5. Matrix digital rain, dimmed by 40 percent
// ============================================================================
#define MTX_HEAD_GREEN      0xB7F6
#define MTX_BODY_GREEN      0x07E0
#define MTX_TAIL_GREEN      0x0260

#define MTX_HEAD_RED        0xFBAE
#define MTX_BODY_RED        0xF800
#define MTX_TAIL_RED        0x4800

// ============================================================================
// 6. Theme palette structure
// ============================================================================
typedef struct {
	uint16_t bg;
	uint16_t fg_primary;
	uint16_t fg_accent;
	uint16_t border;
	uint16_t rx_active;
	uint16_t tx_alert;
	uint16_t highlight_bg;
} ThemePalette_t;

static const ThemePalette_t kThemePalettes[3] = {
	{
		.bg           = COLOR_BLACK,
		.fg_primary   = COLOR_WHITE,
		.fg_accent    = COLOR_CYAN,
		.border       = COLOR_GRAY,
		.rx_active    = COLOR_GREEN,
		.tx_alert     = COLOR_RED,
		.highlight_bg = COLOR_DARK_GRAY
	},
	{
		.bg           = COLOR_BLACK,
		.fg_primary   = NV_PHOS_G_BRIGHT,
		.fg_accent    = NV_PHOS_G_BRIGHT,
		.border       = NV_PHOS_G_DIM,
		.rx_active    = NV_PHOS_G_BRIGHT,
		.tx_alert     = NV_PHOS_G_DIM,
		.highlight_bg = NV_PHOS_G_DARK
	},
	{
		.bg           = COLOR_BLACK,
		.fg_primary   = NV_TAC_RED_BRIGHT,
		.fg_accent    = NV_TAC_RED_BRIGHT,
		.border       = NV_TAC_RED_DIM,
		.rx_active    = NV_TAC_RED_BRIGHT,
		.tx_alert     = NV_TAC_RED_DIM,
		.highlight_bg = NV_TAC_RED_DARK
	}
};

#define THEME_PALETTE() (&kThemePalettes[g_sys.nv_theme % 3])

#endif // NALINV_COLORS_H

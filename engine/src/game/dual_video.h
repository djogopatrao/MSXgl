// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄        ▄▄     ▄▄ ▄▄ ▄▄    ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██ █ ██ █ ▄██ ██  ██ ██ ▄   ▄██ ▄█▀█ ▄█▀▄
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██▄▀ ▀█▄█ ▀▄█ ▀█▄  ▀█▀  ██ ▀▄██ ▀█▄▄ ▀█▄▀
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  One program for MSX1 (SCREEN 1) and MSX2 (SCREEN 4): tiles, colors and sprites
//─────────────────────────────────────────────────────────────────────────────
// In project_config.js: Machine = "12". In msxgl_config.h: VDP_VRAM_ADDR_14, VDP_USE_VRAM16K, VDP_USE_SPRITE,
// VDP_USE_MODE_G1, VDP_USE_MODE_G3 and VDP_USE_UNDOCUMENTED = TRUE. The game works as in SCREEN 1: 256 tiles, one color for each
// 8 of them. On a MSX2 it gains the sprite mode 2: 8 sprites in a line, instead of 4.
//
// The tables of both modes are at the same addresses, in the first 16 KB of the VRAM: VDP_*_16K functions reach them all, because
// <DualVideo_Initialize> sets R#14 = 0. Who changes R#14 later (VDP_*_128K, BIOS functions that write the VRAM, VDP commands do not)
// must set it to 0 again.
//
//						SCREEN 1	SCREEN 4
//  Patterns			0000h		0000h (the same for the 3 parts of the screen, or 3 copies: see DUALVIDEO_MIRROR)
//  Names				1800h		1800h
//  Colors				2000h, 32	2000h, 64 for each group of 8 tiles
//  Sprite attributes	1B00h		1E00h, and the colors at 1C00h, 16 for each sprite
//  Sprite patterns		3800h		3800h
//
// What changes between the sprite modes, and is done here:
//  - The Y that ends the list is 208 in mode 1 and 216 in mode 2. A sprite at that position is moved one line.
//  - Early clock (32 pixels to the left) is a bit of the attributes in mode 1, and of each line of color in mode 2.
//  - In mode 2 the bit CC (VDP_SPRITE_CC) joins the color of a sprite with the ones before it. It does not exist in mode 1, where the
//    same bit is ignored: do not use it in the color of both.
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "vdp.h"

#if !(MSX_VERSION & MSX_1) || (MSX_VERSION < MSX_2)
	#error "game/dual_video needs Machine = 12 or 122P in project_config.js"
#endif
#if (VDP_VRAM_ADDR != VDP_VRAM_ADDR_14) || !(VDP_USE_MODE_G1) || !(VDP_USE_MODE_G3) || !(VDP_USE_SPRITE)
	#error "game/dual_video needs VDP_VRAM_ADDR_14, VDP_USE_MODE_G1, VDP_USE_MODE_G3 and VDP_USE_SPRITE in msxgl_config.h"
#endif

// The 3 parts of SCREEN 4 use the same patterns and colors, by the masks of R#3 and R#4. Colors change 3 times faster and 8 KB of
// VRAM are free, but the manual of the V9938 does not promise it. FALSE = 3 copies.
#ifndef DUALVIDEO_MIRROR
	#define DUALVIDEO_MIRROR		TRUE
#endif

// Enum: DUALVIDEO_MODE
enum DUALVIDEO_MODE
{
	DUALVIDEO_AUTO = 0,				// SCREEN 4 on MSX2 and later
	DUALVIDEO_SCREEN1,				// SCREEN 1 also on MSX2
};

#define DUALVIDEO_NAMES				0x1800
#define DUALVIDEO_SPRITE_PATTERNS	0x3800

//-----------------------------------------------------------------------------
// Group: Screen

// Function: DualVideo_Initialize
// Choose the mode and set the tables. Clears the names and hides the sprites. The display stays off until
// VDP_EnableDisplay(TRUE).
//
// Return:
//   TRUE if it is in SCREEN 4
bool DualVideo_Initialize(u8 mode);

// Function: DualVideo_IsScreen4
bool DualVideo_IsScreen4();

// Function: DualVideo_LoadTiles
// Write patterns of tiles
//
// Parameters:
//   data  - Patterns, 8 bytes each
//   first - First tile
//   count - Number of tiles, 1 to 256
void DualVideo_LoadTiles(const u8* data, u8 first, u16 count);

// Function: DualVideo_SetTileColor
// Set the color of 8 tiles. In SCREEN 4 it writes 64 bytes (192 without DUALVIDEO_MIRROR).
//
// Parameters:
//   group - First tile / 8
//   color - Color of the pixels 1 (4 high bits) and 0
void DualVideo_SetTileColor(u8 group, u8 color);

// Function: DualVideo_SetTileColors
// Set the color of all the tiles
//
// Parameters:
//   colors - 32 colors, as the color table of SCREEN 1
void DualVideo_SetTileColors(const u8* colors);

// Function: DualVideo_Flash
// All the tiles in one color, at once. The next <DualVideo_SetTileColor> or <DualVideo_SetTileColors> brings the others back.
void DualVideo_Flash(u8 color);

//-----------------------------------------------------------------------------
// Group: Sprites
// They change in RAM, and <DualVideo_Flush> copies them to the VRAM

// Function: DualVideo_SetSprite
//
// Parameters:
//   index   - 0 to 31. The first ones are in front
//   x       - Position, from -32
//   y       - Position of the first line
//   pattern - Number of the pattern: multiple of 4 in 16x16
//   color   - 0 to 15
void DualVideo_SetSprite(u8 index, i16 x, u8 y, u8 pattern, u8 color);

// Function: DualVideo_SetSpriteColors
// SCREEN 4: one color for each line, until the next <DualVideo_SetSprite> with another color. Written at once: call it in the VBlank.
//
// Parameters:
//   colors - 16 colors, with VDP_SPRITE_EC (needed when x < 0) and VDP_SPRITE_CC
void DualVideo_SetSpriteColors(u8 index, const u8* colors);

// Function: DualVideo_HideSprite
void DualVideo_HideSprite(u8 index);

// Function: DualVideo_Flush
// Copy the sprites to the VRAM: 128 bytes, and in SCREEN 4 16 more for each one that changed color. Call it after Halt().
void DualVideo_Flush();

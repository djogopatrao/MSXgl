// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄        ▄▄     ▄▄ ▄▄ ▄▄    ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██ █ ██ █ ▄██ ██  ██ ██ ▄   ▄██ ▄█▀█ ▄█▀▄
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██▄▀ ▀█▄█ ▀▄█ ▀█▄  ▀█▀  ██ ▀▄██ ▀█▄▄ ▀█▄▀
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  One program for MSX1 (SCREEN 1) and MSX2 (SCREEN 4): tiles, colors and sprites
//─────────────────────────────────────────────────────────────────────────────
#include "dual_video.h"
#include "system.h"

#define SPRITE_COLORS		0x1C00
#define COLORS				0x2000
#define GROUP_SIZE			64
#define NOT_KNOWN			0x10			// Not the color of any sprite
#define COLORS_ALL			0x9F			// R#3: 2 KB, for the 3 parts of the screen
#define COLORS_FLASH		0x80			// R#3: the same 64 bytes for all the tiles

typedef struct { u8 Y, X, Pattern, Color; } DualVideo_Sprite;

static bool s_Screen4;
static bool s_Flash;
static u8 s_End;										// Y that ends the list of sprites
static DualVideo_Sprite s_Sprites[32];
static u8 s_SpriteColors[32];							// SCREEN 4: color in the VRAM
static u8 s_TileColors[32];

//-----------------------------------------------------------------------------
bool DualVideo_IsScreen4() { return s_Screen4; }

//-----------------------------------------------------------------------------
static void DualVideo_WriteColor(u8 group)
{
	u16 addr = COLORS + ((u16)group << 6);
	u8 color = s_TileColors[group];
#if (DUALVIDEO_MIRROR)
	VDP_FillVRAM_16K(color, addr, GROUP_SIZE);
#else
	for (u8 i = 0; i < 3; ++i, addr += 0x800)
		VDP_FillVRAM_16K(color, addr, GROUP_SIZE);
#endif
}

//-----------------------------------------------------------------------------
static void DualVideo_WriteColors()
{
	if (!s_Screen4)
	{
		VDP_WriteVRAM_16K(s_TileColors, COLORS, 32);
		return;
	}
	for (u8 i = 0; i < 32; ++i)
		DualVideo_WriteColor(i);
	if (s_Flash)
		VDP_RegWrite(3, COLORS_ALL);
}

//-----------------------------------------------------------------------------
bool DualVideo_Initialize(u8 mode)
{
	s_Screen4 = mode == DUALVIDEO_AUTO && Sys_GetMSXVersion() != MSXVER_1;
	s_End = s_Screen4 ? VDP_SPRITE_DISABLE_SM2 : VDP_SPRITE_DISABLE_SM1;
	s_Flash = FALSE;
	VDP_Initialize();
	VDP_EnableDisplay(FALSE);
	if (s_Screen4)
	{
		// Only a MSX2 has these registers: a MSX1 would take them for R#0 to R#7
		VDP_RegWrite(14, 0);
		VDP_RegWriteBakMask(8, (u8)~R08_SPD, 0);
		VDP_RegWriteBakMask(9, (u8)~R09_LN, 0);			// 192 lines
		VDP_RegWrite(10, 0);							// Tables in the first 16 KB
		VDP_RegWrite(11, 0);
		VDP_RegWrite(23, 0);							// Without scroll
#if (DUALVIDEO_MIRROR)
		VDP_SetMode(VDP_MODE_GRAPHIC3_MIRROR_0);
#else
		VDP_SetMode(VDP_MODE_GRAPHIC3);
#endif
	}
	else
		VDP_SetMode(VDP_MODE_GRAPHIC1);
	VDP_EnableDisplay(FALSE);							// VDP_SetMode() may have turned it on
	VDP_SetSpriteFlag(VDP_SPRITE_SIZE_16);
	VDP_FillVRAM_16K(0, DUALVIDEO_NAMES, 32 * 24);
	DualVideo_Sprite* s = s_Sprites;
	for (u8 i = 0; i < 32; ++i, ++s)
	{
		s->Y = VDP_SPRITE_HIDE;
		s->X = s->Pattern = s->Color = 0;
		s_SpriteColors[i] = NOT_KNOWN;
		s_TileColors[i] = 0xF1;
	}
	DualVideo_WriteColors();
	DualVideo_Flush();
	return s_Screen4;
}

//-----------------------------------------------------------------------------
void DualVideo_LoadTiles(const u8* data, u8 first, u16 count)
{
	u16 addr = (u16)first << 3;
	count <<= 3;
	VDP_WriteVRAM_16K(data, addr, count);
#if !(DUALVIDEO_MIRROR)
	if (s_Screen4)
	{
		VDP_WriteVRAM_16K(data, addr + 0x800, count);
		VDP_WriteVRAM_16K(data, addr + 0x1000, count);
	}
#endif
}

//-----------------------------------------------------------------------------
void DualVideo_SetTileColor(u8 group, u8 color)
{
	s_TileColors[group] = color;
	if (s_Flash)
	{
		DualVideo_WriteColors();
		s_Flash = FALSE;
	}
	else if (s_Screen4)
		DualVideo_WriteColor(group);
	else
		VDP_Poke_16K(color, COLORS + group);
}

//-----------------------------------------------------------------------------
void DualVideo_SetTileColors(const u8* colors)
{
	for (u8 i = 0; i < 32; ++i)
		s_TileColors[i] = *colors++;
	DualVideo_WriteColors();
	s_Flash = FALSE;
}

//-----------------------------------------------------------------------------
void DualVideo_Flash(u8 color)
{
	s_Flash = TRUE;
	VDP_FillVRAM_16K(color, COLORS, s_Screen4 ? GROUP_SIZE : 32);
	if (s_Screen4)
		VDP_RegWrite(3, COLORS_FLASH);
}

//-----------------------------------------------------------------------------
void DualVideo_SetSprite(u8 index, i16 x, u8 y, u8 pattern, u8 color)
{
	DualVideo_Sprite* s = &s_Sprites[index];
	if (x < 0)
	{
		x += 32;
		color |= VDP_SPRITE_EC;
	}
	--y;												// The VDP draws from the next line
	if (y == s_End)
		++y;
	s->Y = y;
	s->X = (u8)x;
	s->Pattern = pattern;
	s->Color = color;
}

//-----------------------------------------------------------------------------
void DualVideo_SetSpriteColors(u8 index, const u8* colors)
{
	if (!s_Screen4)
		return;
	VDP_WriteVRAM_16K(colors, SPRITE_COLORS + ((u16)index << 4), 16);
	s_SpriteColors[index] = s_Sprites[index].Color;		// Until it changes
}

//-----------------------------------------------------------------------------
void DualVideo_HideSprite(u8 index)
{
	s_Sprites[index].Y = VDP_SPRITE_HIDE;
}

//-----------------------------------------------------------------------------
void DualVideo_Flush()
{
	if (!s_Screen4)
	{
		VDP_WriteVRAM_16K((const u8*)s_Sprites, VDP_G1_ADDR_SAT, sizeof(s_Sprites));
		return;
	}
	VDP_WriteVRAM_16K((const u8*)s_Sprites, VDP_G3_ADDR_SAT, sizeof(s_Sprites));
	u16 addr = SPRITE_COLORS;
	for (u8 i = 0; i < 32; ++i, addr += 16)
	{
		u8 color = s_Sprites[i].Color;
		if (color == s_SpriteColors[i])
			continue;
		s_SpriteColors[i] = color;
		VDP_FillVRAM_16K(color, addr, 16);
	}
}

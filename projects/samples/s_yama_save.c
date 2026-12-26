// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │   ▄▄▄                ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ▀█▄  ▄▀██ ▄█▄█ ██▀▄ ██  ▄███
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ▄▄█▀ ▀▄██ ██ █ ██▀  ▀█▄ ▀█▄▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                 ▀▀
//  Yamanooto save slots sample
//─────────────────────────────────────────────────────────────────────────────
#include "msxgl.h"
#include "device/yamanooto_save.h"

//=============================================================================
// DEFINES
//=============================================================================

// Library's logo
#define MSX_GL "\x01\x02\x03\x04\x05\x06"

#define SLOT_Y 6

// Data to be saved
struct GameData
{
	u16 Count;							// Number of saves in this slot
	u8  Level;
	u8  Items[16];
};

//=============================================================================
// READ-ONLY DATA
//=============================================================================

// Fonts
#include "font/font_mgl_sample6.h"

//=============================================================================
// MEMORY DATA
//=============================================================================

struct GameData g_Game;

u8 g_Slot = 0;

//=============================================================================
// FUNCTIONS
//=============================================================================

//-----------------------------------------------------------------------------
// Display the content of a slot
void DrawSlot(u8 slot)
{
	Print_SetPosition(0, SLOT_Y + slot);
	Print_DrawChar((slot == g_Slot) ? '>' : ' ');
	Print_DrawFormat(" %i | ", slot);
	switch (YamaSave_Check(slot))
	{
	case YAMA_SAVE_EMPTY:
		Print_DrawText("Empty               ");
		break;
	case YAMA_SAVE_CORRUPTED:
		Print_DrawText("Corrupted           ");
		break;
	case YAMA_SAVE_VALID:
		YamaSave_Read(slot, &g_Game, sizeof(g_Game));
		Print_DrawFormat("Level %i, saves %i   ", g_Game.Level, g_Game.Count);
		break;
	}
}

//-----------------------------------------------------------------------------
// Save new data in a slot
bool SaveSlot(u8 slot)
{
	if (!YamaSave_Read(slot, &g_Game, sizeof(g_Game)))
		Mem_Set(0, &g_Game, sizeof(g_Game));
	g_Game.Count++;
	g_Game.Level = 1 + ((u8)g_JIFFY & 0x1F);
	return YamaSave_Write(slot, &g_Game, sizeof(g_Game));
}

//=============================================================================
// MAIN LOOP
//=============================================================================

//-----------------------------------------------------------------------------
// Program entry point
void main()
{
	VDP_SetMode(VDP_MODE_SCREEN0);
	VDP_ClearVRAM();
	Print_SetTextFont(g_Font_MGL_Sample6, 1);
	Print_DrawText(MSX_GL " Yamanooto save slots");
	Print_DrawLineH(0, 1, 40);

	Print_SetPosition(0, 3);
	Print_DrawText("Initializing...");
	bool ready = YamaSave_Initialize();
	Print_SetPosition(0, 3);
	if (!ready)
		Print_DrawText(YamaFlash_Initialize() ? "Can't write to the flash memory" : "No Yamanooto flash memory");
	else
	{
		Print_DrawText("Flash memory ready");
		for (u8 i = 0; i < YAMA_SAVE_SLOTS; ++i)
			DrawSlot(i);
		Print_SetPosition(0, 20);
		Print_DrawText("Up/Down:Select  Space:Save  Del:Delete");
	}

	u8 prevRow8 = 0xFF;
	while (1)
	{
		Halt();
		u8 row8 = Keyboard_Read(8);
		u8 pushed = prevRow8 & ~row8;
		prevRow8 = row8;
		if (!ready || !pushed)
			continue;

		bool ok = TRUE;
		u8 prev = g_Slot;
		if (IS_KEY_PRESSED(~pushed, KEY_UP) && (g_Slot > 0))
			g_Slot--;
		else if (IS_KEY_PRESSED(~pushed, KEY_DOWN) && (g_Slot < YAMA_SAVE_SLOTS - 1))
			g_Slot++;
		else if (IS_KEY_PRESSED(~pushed, KEY_SPACE))
			ok = SaveSlot(g_Slot);
		else if (IS_KEY_PRESSED(~pushed, KEY_DEL))
			ok = YamaSave_Delete(g_Slot);
		DrawSlot(prev);
		DrawSlot(g_Slot);
		Print_SetPosition(0, 18);
		Print_DrawText(ok ? "            " : "Write failed");
	}
}

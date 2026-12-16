// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │   ▄▄▄                ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ▀█▄  ▄▀██ ▄█▄█ ██▀▄ ██  ▄███
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ▄▄█▀ ▀▄██ ██ █ ██▀  ▀█▄ ▀█▄▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                 ▀▀
//  Mnemosyne (MnemoSyne-X) sample
//─────────────────────────────────────────────────────────────────────────────
#include "msxgl.h"
#include "mnemosyne/mnemosyne.h"
#include "mnemosyne/mnemosyne_persist.h"

//=============================================================================
// DEFINES
//=============================================================================

// Library's logo
#define MSX_GL "\x01\x02\x03\x04\x05\x06"

#define NUM_LOGSEGS		3

//=============================================================================
// READ-ONLY DATA
//=============================================================================

// Fonts
#include "font/font_mgl_sample6.h"

//=============================================================================
// MEMORY DATA
//=============================================================================

MnemoLogSegHandler g_LogSeg[NUM_LOGSEGS];
u8 g_Line = 5;

//=============================================================================
// FUNCTIONS
//=============================================================================

//-----------------------------------------------------------------------------
//
void PrintLine(const c8* txt)
{
	Print_DrawTextAt(0, g_Line, txt);
	g_Line++;
}

//-----------------------------------------------------------------------------
// Program entry point
void main()
{
	VDP_SetMode(VDP_MODE_SCREEN0);
	VDP_ClearVRAM();

	Print_SetTextFont(g_Font_MGL_Sample6, 1);
	Print_DrawText(MSX_GL " MNEMOSYNE-X SAMPLE");
	Print_DrawLineH(0, 1, 40);

	// Initialize MnemoSyne-X. Do this AFTER allocating any segment your own
	// code needs for itself (this sample doesn't need any), and BEFORE
	// activating any logical segment.
	u8 status = Mnemo_Init();
	Print_SetPosition(0, 3);
	Print_DrawFormat("Init status: %d, free segs: %d", status, Mnemo_GetFreeSegments());
	g_Line = 5;

	if (MNEMO_IS_ERROR(status))
	{
		PrintLine("Init failed - nothing else to test.");
	}
	else
	{
		// Activate NUM_LOGSEGS logical segments and stamp each one with a
		// distinct marker byte at the start of its payload.
		u8 i;
		for (i = 0; i < NUM_LOGSEGS; i++)
		{
			g_LogSeg[i].logSegNumber = i;
			g_LogSeg[i].segMode = MNEMO_SEGMODE_READWRITE;
			status = Mnemo_ActivateSeg(&g_LogSeg[i]);
			*(u8*)MNEMO_SEGPAYLOAD = 0xA0 + i; // write marker
			Print_SetPosition(0, g_Line);
			Print_DrawFormat("Activate logSeg %d: status %d", i, status);
			g_Line++;
		}

		// Release logSeg 0 (lowest keep priority: first to be reclaimed by a
		// future Mnemo_ActivateSeg call), then reactivate it and verify its
		// marker byte survived the round trip through persistence.
		Mnemo_ReleaseLogSeg(0, &g_LogSeg[0]);
		g_LogSeg[0].logSegNumber = 0;
		g_LogSeg[0].segMode = MNEMO_SEGMODE_READWRITE;
		status = Mnemo_ActivateSeg(&g_LogSeg[0]);
		u8 marker = *(u8*)MNEMO_SEGPAYLOAD;
		g_Line++;
		Print_SetPosition(0, g_Line);
		Print_DrawFormat("Reactivate 0: st %d, mark %2xh (A0h)", status, marker);
		g_Line++;
		PrintLine((marker == 0xA0) ? "=> PASS" : "=> FAIL");

		status = Mnemo_FlushAll();
		g_Line++;
		Print_SetPosition(0, g_Line);
		Print_DrawFormat("FlushAll status: %d, free segs: %d", status, Mnemo_GetFreeSegments());
	}

	while (!Keyboard_IsKeyPressed(KEY_ESC)) {}

	BIOS_Exit(0);
}

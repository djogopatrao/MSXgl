// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  V9968 + Geo3D sample (self-checking)
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  by DjogoPatrao (NemesisV project)
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  under CC BY-SA license
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//─────────────────────────────────────────────────────────────────────────────
// Detects a V9968 (cartridge at 88h, then internal at 98h) and the Geo3D,
// draws with every command of the module in SCREEN 8 + EPAL, reads the VRAM
// back to check the result, and renders a lit cube with the Geo3D.
// Results go to the MSX-DOS console (the machine's own VDP); the last line
// is "ALL PASS" or "FAILED: n".
//─────────────────────────────────────────────────────────────────────────────
#include "msxgl.h"
#include "dos.h"
#include "v9968/v9968.h"
#include "v9968/geo3d.h"

//=============================================================================
// DATA
//=============================================================================

// Cube of side 128: 8 vertices (X, Y, Z), 6 quads clockwise seen from outside
static const u8 g_CubeVerts[] = { 0xC0, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF, 0x40, 0x00, 0xC0, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF, 0x40, 0x00, 0xC0, 0xFF, 0x40, 0x00, 0x40, 0x00, 0xC0, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF, 0x40, 0x00, 0x40, 0x00, 0xC0, 0xFF, 0x40, 0x00, 0xC0, 0xFF, 0x40, 0x00, 0x40, 0x00, 0x40, 0x00, 0x40, 0x00, 0x40, 0x00 };
static const u8 g_CubeFaces[] = {
	0x02, 0x03, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC0, 0x10,
	0x07, 0x06, 0x04, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x18,
	0x03, 0x07, 0x05, 0x01, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x20,
	0x06, 0x02, 0x00, 0x04, 0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x28,
	0x06, 0x07, 0x03, 0x02, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x30,
	0x05, 0x04, 0x00, 0x01, 0x00, 0x00, 0x00, 0xC0, 0x00, 0x00, 0x38,
};

// Yaw 30 degrees then pitch 20 degrees (Q2.14), 400 units in front
static const Geo3D_Pose g_CubePose = {
	{ 14189, 0, 8192, 2802, 15396, -4853, -7698, 5604, 13333 },
	{ 0, 0, 400 }
};

static u8 g_Palette[256 * 3];
static u8 g_Buf[16];
static u8 g_Fails = 0;

//=============================================================================
// OUTPUT
//=============================================================================

static void Puts(const c8* s) { while (*s) DOS_CharOutput(*s++); }

static void PutHex(u8 v)
{
	static const c8 hex[] = "0123456789ABCDEF";
	DOS_CharOutput(hex[v >> 4]);
	DOS_CharOutput(hex[v & 15]);
}

static void PutDec(u16 v)
{
	c8 b[6]; u8 i = 5;
	b[5] = 0;
	do { b[--i] = '0' + (v % 10); v /= 10; } while (v);
	Puts(&b[i]);
}

static void Check(const c8* name, bool ok)
{
	Puts(name);
	Puts(ok ? ": OK\r\n" : ": FAIL\r\n");
	if (!ok)
		g_Fails++;
}

//=============================================================================
// MAIN
//=============================================================================

void main()
{
	u16 i;
	u8 ver;

	Puts("V9968 + Geo3D sample\r\n");

	if (V9968_Detect(V9968_PORT_CARTRIDGE))
		Puts("V9968 at 88h\r\n");
	else if (V9968_Detect(V9968_PORT_INTERNAL))
		Puts("V9968 at 98h\r\n");
	else
	{
		Puts("No V9968 in extended mode.\r\nFAILED: 1\r\n");
		DOS_Exit(1);
	}

	ver = Geo3D_Detect();
	Puts("Geo3D version: "); PutDec(ver); Puts("\r\n");

	// Grey ramp palette, 5 bits per component
	for (i = 0; i < 256; i++)
		g_Palette[i * 3] = g_Palette[i * 3 + 1] = g_Palette[i * 3 + 2] = (u8)(i >> 3);
	V9968_SetModeG7(V9968_R20_EPAL | V9968_R20_HIGHSPEED);
	V9968_SetEPAL(g_Palette, 256);

	// Clear the 4 pages (y 0-1023)
	V9968_CommandHMMV(0, 0, 256, 1024, 0);
	V9968_WaitCommand();
	Check("Clear", V9968_PeekG7(255, 1023) == 0 && V9968_PeekG7(0, 0) == 0);

	// HMMV
	V9968_CommandHMMV(10, 20, 30, 40, 0x55);
	V9968_WaitCommand();
	Check("HMMV", V9968_PeekG7(10, 20) == 0x55 && V9968_PeekG7(39, 59) == 0x55
		&& V9968_PeekG7(40, 20) == 0 && V9968_PeekG7(10, 60) == 0);

	// 18-bit address: page 3 must not alias page 1
	V9968_CommandHMMV(0, 800, 16, 4, 0x66);
	V9968_WaitCommand();
	Check("18-bit VRAM (y=800)", V9968_PeekG7(5, 801) == 0x66 && V9968_PeekG7(5, 289) == 0);

	// LINE
	V9968_CommandLINE(0, 100, 99, 150, 0x77, V9968_LOP_IMP);
	V9968_WaitCommand();
	Check("LINE", V9968_PeekG7(0, 100) == 0x77 && V9968_PeekG7(99, 150) == 0x77
		&& V9968_PeekG7(99, 100) == 0);

	// HMMM
	V9968_CommandHMMM(10, 20, 200, 20, 5, 5);
	V9968_WaitCommand();
	Check("HMMM", V9968_PeekG7(200, 20) == 0x55 && V9968_PeekG7(204, 24) == 0x55
		&& V9968_PeekG7(205, 20) == 0);

	// LMMV with XOR
	V9968_CommandLMMV(10, 20, 4, 1, 0xFF, V9968_LOP_XOR);
	V9968_WaitCommand();
	Check("LMMV XOR", V9968_PeekG7(10, 20) == 0xAA && V9968_PeekG7(14, 20) == 0x55);

	// CPU write / read
	for (i = 0; i < 16; i++)
		g_Buf[i] = (u8)(0x10 + i);
	V9968_WriteVRAM(g_Buf, 900UL * 256, 16);
	for (i = 0; i < 16; i++)
		g_Buf[i] = 0;
	V9968_ReadVRAM(900UL * 256, g_Buf, 16);
	Check("VRAM write/read", g_Buf[0] == 0x10 && g_Buf[15] == 0x1F);

	// LRMM: 1:1 copy of the 30x40 block to (100, 300) on page 1
	V9968_SetLRMMWindow(10, 20, 39, 59);
	V9968_CommandLRMM(10, 20, 100, 300, 30, 40, 0x100, 0, 0x99, V9968_LOP_IMP);
	V9968_WaitCommand();
	Check("LRMM", V9968_PeekG7(105, 305) == 0x55 && V9968_PeekG7(129, 339) == 0x55);

	// Geo3D cube on page 2 (y 512-767)
	if (ver == GEO3D_VERSION_NONE)
		Check("Geo3D present", FALSE);
	else
	{
		u16 drawn, culled;
		u8 c;
		Geo3D_SetView(256, 128, 106, 16, 256, 212);
		Geo3D_SetLight(-5771, 9068, -12366);
		Geo3D_UploadVertices(0, g_CubeVerts, 8);
		Geo3D_UploadFaces(0, g_CubeFaces, 6);
		Geo3D_SetModel(8, 6);
		Geo3D_SetYPage(2 * V9968_G7_PAGE_LINES);
		Geo3D_SetPose(&g_CubePose);
		Geo3D_Run(GEO3D_CTRL_FACES);
		Geo3D_Wait();
		drawn = Geo3D_GetCounter(GEO3D_R_DRAWN);
		culled = Geo3D_GetCounter(GEO3D_R_CULLED);
		c = V9968_PeekG7(128, 512 + 106);
		Puts("Geo3D drawn "); PutDec(drawn); Puts(", culled "); PutDec(culled);
		Puts(", centre colour "); PutHex(c); Puts("\r\n");
		Check("Geo3D cube", drawn == 3 && culled == 3 && c >= 0x10 && c < 0x40
			&& V9968_PeekG7(2, 512 + 2) == 0);
	}

	V9968_SetPageG7(2);
	V9968_SetDisplay(TRUE);

	if (g_Fails)
	{
		Puts("FAILED: "); PutDec(g_Fails); Puts("\r\n");
	}
	else
		Puts("ALL PASS\r\n");

	DOS_Exit(g_Fails);
}

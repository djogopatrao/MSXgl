// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  Geo3D v2.0 sample (self-checking)
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  by DjogoPatrao (NemesisV project)
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  under CC BY-SA license
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//─────────────────────────────────────────────────────────────────────────────
// Checks what Geo3D v2.0 adds to v1.0.0: the ID and the RAM size (XCTRL), the
// new registers read back, the write pointers in both modes, and that a model
// resident anywhere (vertices at a base, faces from FFIRST around the end of
// the RAM, indices rebased by Geo3D_UploadFacesAt) draws the very same pixels
// as at 0. Then a RUN with NVERT = 0 draws again from the projections left by
// the last one. Results go to the MSX-DOS console; the last line is
// "ALL PASS" or "FAILED: n".
//─────────────────────────────────────────────────────────────────────────────
#include "msxgl.h"
#include "dos.h"
#include "v9968/v9968.h"
#include "v9968/geo3d.h"

//=============================================================================
// DATA
//=============================================================================

// The cube of s_v9968: side 128, 6 quads clockwise seen from outside
static const u8 g_CubeVerts[] = { 0xC0, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF, 0x40, 0x00, 0xC0, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF, 0x40, 0x00, 0xC0, 0xFF, 0x40, 0x00, 0x40, 0x00, 0xC0, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF, 0x40, 0x00, 0x40, 0x00, 0xC0, 0xFF, 0x40, 0x00, 0xC0, 0xFF, 0x40, 0x00, 0x40, 0x00, 0x40, 0x00, 0x40, 0x00, 0x40, 0x00 };
static const u8 g_CubeFaces[] = {
	0x02, 0x03, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC0, 0x10,
	0x07, 0x06, 0x04, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x18,
	0x03, 0x07, 0x05, 0x01, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x20,
	0x06, 0x02, 0x00, 0x04, 0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x28,
	0x06, 0x07, 0x03, 0x02, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x30,
	0x05, 0x04, 0x00, 0x01, 0x00, 0x00, 0x00, 0xC0, 0x00, 0x00, 0x38,
};

static const Geo3D_Pose g_CubePose = {
	{ 14189, 0, 8192, 2802, 15396, -4853, -7698, 5604, 13333 },
	{ 0, 0, 400 }
};

static u8 g_Palette[256 * 3];
static u8 g_RowA[256];
static u8 g_RowB[256];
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
// HELPERS
//=============================================================================

static u8 Rd(u8 reg)
{
	V9968_Out((u8)(g_V9968_Port + GEO3D_P_INDEX), reg);
	return V9968_In((u8)(g_V9968_Port + GEO3D_P_DATA));
}

static u16 Rd10(u8 lo, u8 hi)
{
	return ((u16)(Rd(hi) & 3) << 8) | Rd(lo);
}

// Graphic7 pages a and b (256 x 212 each) hold the same pixels
static bool SamePages(u8 a, u8 b)
{
	u16 y, x;
	for (y = 0; y < 212; y++)
	{
		V9968_ReadVRAM(((u32)a << 16) + ((u32)y << 8), g_RowA, 256);
		V9968_ReadVRAM(((u32)b << 16) + ((u32)y << 8), g_RowB, 256);
		for (x = 0; x < 256; x++)
			if (g_RowA[x] != g_RowB[x])
				return FALSE;
	}
	return TRUE;
}

static bool PageHasPixels(u8 page)
{
	return V9968_PeekG7(128, ((u16)page << 8) + 106) != 0;
}

static void Draw(u8 page)
{
	Geo3D_SetYPage((u16)page << 8);
	Geo3D_SetPose(&g_CubePose);
	Geo3D_Run(GEO3D_CTRL_FACES);
	Geo3D_Wait();
}

//=============================================================================
// MAIN
//=============================================================================

void main()
{
	u16 i, mask, vb, ff, d0, c0;
	u8 aw;

	Puts("Geo3D v2.0 sample\r\n");

	if (V9968_Detect(V9968_PORT_CARTRIDGE))
		Puts("V9968 at 88h\r\n");
	else if (V9968_Detect(V9968_PORT_INTERNAL))
		Puts("V9968 at 98h\r\n");
	else
	{
		Puts("No V9968 in extended mode.\r\nFAILED: 1\r\n");
		DOS_Exit(1);
	}

	Puts("ID "); PutHex(Rd(GEO3D_R_ID)); Puts(", XCTRL "); PutHex(Rd(GEO3D_R_XCTRL)); Puts("\r\n");
	if (Geo3D_Detect() != GEO3D_VERSION_2)
	{
		Puts("Not a Geo3D v2.0.\r\nFAILED: 1\r\n");
		DOS_Exit(1);
	}
	aw = Geo3D_GetAddrBits();
	Puts("Model RAMs: "); PutDec(1 << aw); Puts(" entries\r\n");
	Check("Address bits 9 or 10", aw == 9 || aw == 10);
	mask = (1 << aw) - 1;

	// The new registers read back (10 bits)
	Geo3D_SetRange(0x2A5, 0x123, 0x1B7, 0x0FE);
	Geo3D_SetEdgeRange(0x3C9, 0x201);
	Check("VFIRST, FFIRST, EFIRST", Rd10(GEO3D_R_VFIRST, GEO3D_R_VFIRST + 1) == 0x2A5
		&& Rd10(GEO3D_R_FFIRST, GEO3D_R_FFIRST + 1) == 0x1B7
		&& Rd10(GEO3D_R_EFIRST, GEO3D_R_EFIRST + 1) == 0x3C9);
	Check("NVERT, NFACE, NEDGE", Rd10(GEO3D_R_LIST + 2, GEO3D_R_NVERT_H) == 0x123
		&& Rd10(GEO3D_R_FACELIST + 1, GEO3D_R_NFACE_H) == 0x0FE
		&& Rd10(GEO3D_R_LIST + 3, GEO3D_R_NEDGE_H) == 0x201);

	// Write pointers: v1 mode wraps the low byte, the extended mode counts 10 bits
	Geo3D_SetExtended(FALSE);
	Geo3D_UploadVerticesAt(0x1FF, g_CubeVerts, 1);
	Check("VADDR, v1 mode (1FFh + 1 = 100h)", Rd10(GEO3D_R_LIST, GEO3D_R_VADDR_H) == 0x100);
	Geo3D_SetExtended(TRUE);
	Check("XCTRL bit 0", (Rd(GEO3D_R_XCTRL) & 1) == 1);
	Geo3D_UploadVerticesAt(0x0FF, g_CubeVerts, 1);
	Check("VADDR, extended (0FFh + 1 = 100h)", Rd10(GEO3D_R_LIST, GEO3D_R_VADDR_H) == 0x100);

	// Screen
	for (i = 0; i < 256; i++)
		g_Palette[i * 3] = g_Palette[i * 3 + 1] = g_Palette[i * 3 + 2] = (u8)(i >> 3);
	V9968_SetModeG7(V9968_R20_EPAL | V9968_R20_HIGHSPEED);
	V9968_SetEPAL(g_Palette, 256);
	V9968_CommandHMMV(0, 0, 256, 1024, 0);
	V9968_WaitCommand();
	Geo3D_SetView(256, 128, 106, 16, 256, 212);
	Geo3D_SetLight(-5771, 9068, -12366);

	// Reference: the v1 way, the model at 0 (page 2)
	Geo3D_SetExtended(FALSE);
	Geo3D_UploadVertices(0, g_CubeVerts, 8);
	Geo3D_UploadFaces(0, g_CubeFaces, 6);
	Geo3D_SetModel(8, 6);
	Draw(2);
	d0 = Geo3D_GetCounter(GEO3D_R_DRAWN);
	c0 = Geo3D_GetCounter(GEO3D_R_CULLED);
	Puts("At 0: drawn "); PutDec(d0); Puts(", culled "); PutDec(c0); Puts("\r\n");
	Check("Reference cube", d0 == 3 && c0 == 3 && PageHasPixels(2));

	// The same model resident elsewhere (page 3): vertices at 300, faces from
	// the end of the RAM around to 1 (rebased indices), UVs not used
	vb = 300;
	ff = mask - 3;
	Geo3D_SetExtended(TRUE);
	Geo3D_UploadVerticesAt(vb, g_CubeVerts, 8);
	Check("VADDR after the vertices", Rd10(GEO3D_R_LIST, GEO3D_R_VADDR_H) == vb + 8);
	Geo3D_UploadFacesAt(ff, g_CubeFaces, 6, vb);
	// (a 512-entry build may keep 10-bit pointers: compare the RAM entry)
	Check("FADDR around the end", (Rd10(GEO3D_R_FACELIST, GEO3D_R_FADDR_H) & mask) == ((ff + 6) & mask));
	Geo3D_SetRange(vb, 8, ff, 6);
	Draw(3);
	Puts("Resident: drawn "); PutDec(Geo3D_GetCounter(GEO3D_R_DRAWN));
	Puts(", culled "); PutDec(Geo3D_GetCounter(GEO3D_R_CULLED)); Puts("\r\n");
	Check("Resident counters", Geo3D_GetCounter(GEO3D_R_DRAWN) == d0
		&& Geo3D_GetCounter(GEO3D_R_CULLED) == c0);
	Check("Resident pixels = reference", SamePages(2, 3));

	// NVERT = 0: the projections of the last RUN (page 1)
	Geo3D_SetRange(vb, 0, ff, 6);
	Draw(1);
	Check("NVERT = 0 pixels = reference", SamePages(2, 1));

	V9968_SetPageG7(3);
	V9968_SetDisplay(TRUE);

	if (g_Fails)
	{
		Puts("FAILED: "); PutDec(g_Fails); Puts("\r\n");
	}
	else
		Puts("ALL PASS\r\n");

	DOS_Exit(g_Fails);
}

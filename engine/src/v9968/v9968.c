// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  V9968 module for MSXgl
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  by DjogoPatrao (NemesisV project)
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  under CC BY-SA license (same as MSXgl)
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//─────────────────────────────────────────────────────────────────────────────
// V9968 extended-mode handler (see v9968.h)
//─────────────────────────────────────────────────────────────────────────────
#include "v9968.h"
#include "system.h"

//=============================================================================
// VARIABLES
//=============================================================================

u8 g_V9968_Port = V9968_PORT_CARTRIDGE;
static u8 g_V9968_R20 = 0;
static u8 g_V9968_R8 = 0x0A;

//=============================================================================
// PORTS
//=============================================================================

//-----------------------------------------------------------------------------
// A = port, L = value (SDCC calling convention 1)
void V9968_Out(u8 port, u8 value) __NAKED
{
	port; value;
__asm
	ld		c, a
	out		(c), l
	ret
__endasm;
}

//-----------------------------------------------------------------------------
// A = port; returns A
u8 V9968_In(u8 port) __NAKED
{
	port;
__asm
	ld		c, a
	in		a, (c)
	ret
__endasm;
}

#define CTRL()		(u8)(g_V9968_Port + V9968_P_CTRL)
#define DATA()		(u8)(g_V9968_Port + V9968_P_DATA)
#define IND()		(u8)(g_V9968_Port + V9968_P_IND)

//-----------------------------------------------------------------------------
// Register write without touching the interrupt state
static void SetReg(u8 reg, u8 value)
{
	u8 p = CTRL();
	V9968_Out(p, value);
	V9968_Out(p, 0x80 | reg);
}

//-----------------------------------------------------------------------------
// Set R#17 for auto-incremented indirect writes starting at reg
static void SetIndirect(u8 reg)
{
	SetReg(17, reg);
}

//-----------------------------------------------------------------------------
static void Ind16(u8 p, u16 v)
{
	V9968_Out(p, (u8)v);
	V9968_Out(p, (u8)(v >> 8));
}

//=============================================================================
// DETECTION AND SETUP
//=============================================================================

//-----------------------------------------------------------------------------
bool V9968_Detect(u8 port)
{
	g_V9968_Port = port;
	DisableInterrupt();
	V9968_Out((u8)(port + V9968_P_EXT), 0x00);	// LockExtReg = 0
	SetReg(21, 0x00);							// V58 = 0: extended mode
	EnableInterrupt();
	return ((V9968_ReadStatus(1) >> 1) & 0x1F) == V9968_ID;
}

//-----------------------------------------------------------------------------
void V9968_SetRegister(u8 reg, u8 value)
{
	DisableInterrupt();
	SetReg(reg, value);
	EnableInterrupt();
}

//-----------------------------------------------------------------------------
u8 V9968_ReadStatus(u8 stat)
{
	u8 v;
	DisableInterrupt();
	SetReg(15, stat);
	v = V9968_In(CTRL());
	SetReg(15, 0);
	EnableInterrupt();
	return v;
}

//-----------------------------------------------------------------------------
void V9968_SetModeG7(u8 r20)
{
	DisableInterrupt();
	SetReg(1, 0x00);		// display blanked, no interrupt (the cartridge's
							// interrupt line is not used)
	// R#20 before the mode: openMSX (geo3d fork) recomputes the sprite mode
	// only when the display mode changes, so SP3 must already be set when
	// Graphic7 comes in (setting SP3 later leaves the sprites in mode 2).
	SetReg(20, r20);
	g_V9968_R20 = r20;
	SetReg(0, 0x0E);		// M5 M4 M3 = Graphic7
	g_V9968_R8 = 0x0A;
	SetReg(8, g_V9968_R8);	// VR = 1 (64K/256K VRAM), SPD = 1 (sprites off)
	SetReg(9, 0x80);		// 212 lines, 60 Hz
	SetReg(2, 0x1F);		// page 0
	SetReg(7, 0);			// border colour 0
	SetReg(23, 0);			// vertical scroll
	SetReg(25, 0);
	EnableInterrupt();
}

//-----------------------------------------------------------------------------
void V9968_SetR20(u8 value)
{
	g_V9968_R20 = value;
	V9968_SetRegister(20, value);
}

//-----------------------------------------------------------------------------
u8 V9968_GetR20()
{
	return g_V9968_R20;
}

//-----------------------------------------------------------------------------
void V9968_SetSpriteMode3(u32 sat, u32 sheet)
{
	DisableInterrupt();
	SetReg(5, (u8)((sat >> 7) | 0x03));	// A14-A7; bits 1-0 = 1: no plane mask
	SetReg(11, (u8)(sat >> 15));			// A17-A15
	SetReg(6, (u8)(sheet >> 11));			// A17-A11
	g_V9968_R20 |= V9968_R20_SP3;
	SetReg(20, g_V9968_R20);
	EnableInterrupt();
}

//-----------------------------------------------------------------------------
void V9968_SetSpriteDisplay(bool enable)
{
	if (enable)
		g_V9968_R8 &= ~0x02;
	else
		g_V9968_R8 |= 0x02;
	V9968_SetRegister(8, g_V9968_R8);
}

//-----------------------------------------------------------------------------
void V9968_UploadSprites(u32 sat, const V9968_Sprite3* planes, u8 count)
{
	static const u8 end[2] = { V9968_SP3_END_Y, 0 };
	V9968_WriteVRAMFast((const u8*)planes, sat, (u16)count * 8);
	if (count < V9968_SP3_PLANES)
		V9968_WriteVRAMFast(end, sat + (u16)count * 8, 2);
}

//-----------------------------------------------------------------------------
void V9968_SetDisplay(bool enable)
{
	V9968_SetRegister(1, enable ? 0x40 : 0x00);
}

//-----------------------------------------------------------------------------
void V9968_SetPageG7(u8 page)
{
	V9968_SetRegister(2, (u8)((page << 5) | 0x1F));
}

//-----------------------------------------------------------------------------
void V9968_SetEPAL(const u8* rgb, u16 count)
{
	V9968_SetEPALRange(0, rgb, count);
}

//-----------------------------------------------------------------------------
void V9968_SetEPALRange(u8 first, const u8* rgb, u16 count)
{
	u8 p = (u8)(g_V9968_Port + V9968_P_PAL);
	count *= 3;
	DisableInterrupt();
	SetReg(16, first);
	while (count--)
		V9968_Out(p, *rgb++);
	EnableInterrupt();
}

//=============================================================================
// VRAM
//=============================================================================

//-----------------------------------------------------------------------------
static void SetAddress(u32 addr, u8 write)
{
	u8 p = CTRL();
	SetReg(14, (u8)(addr >> 14));					// A17-A14
	V9968_Out(p, (u8)addr);							// A7-A0
	V9968_Out(p, (u8)(((u8)(addr >> 8) & 0x3F) | write));	// A13-A8
}

//-----------------------------------------------------------------------------
void V9968_SetWriteAddress(u32 addr)
{
	DisableInterrupt();
	SetAddress(addr, 0x40);
	EnableInterrupt();
}

#if V9968_USE_VRAM_RW
//-----------------------------------------------------------------------------
void V9968_SetReadAddress(u32 addr)
{
	DisableInterrupt();
	SetAddress(addr, 0x00);
	EnableInterrupt();
}
#endif

#if V9968_USE_VRAM_RW
//-----------------------------------------------------------------------------
void V9968_WriteVRAM(const u8* src, u32 dest, u16 count)
{
	u8 p = DATA();
	V9968_SetWriteAddress(dest);
	while (count--)
		V9968_Out(p, *src++);
}
#endif

//-----------------------------------------------------------------------------
// Block output with OTIR: parameters in statics (set by the C wrappers)
static const u8* s_BlockSrc;
static u16 s_BlockCount;
static u8 s_BlockPort;
static void BlockOut() __NAKED
{
__asm
	ld		hl, (_s_BlockSrc)
	ld		de, (_s_BlockCount)
	ld		a, (_s_BlockPort)
	ld		c, a
	ld		a, e
	or		a
	jr		z, 1$
	ld		b, a					; partial block first
	otir
1$:
	ld		a, d
	or		a
	ret		z
	ld		b, #0					; then 256-byte blocks
2$:
	otir
	dec		a
	jr		nz, 2$
	ret
__endasm;
}

void V9968_OutBlock(u8 port, const u8* src, u16 count)
{
	s_BlockSrc = src;
	s_BlockCount = count;
	s_BlockPort = port;
	BlockOut();
}

void V9968_WriteVRAMFast(const u8* src, u32 dest, u16 count)
{
	V9968_SetWriteAddress(dest);
	V9968_OutBlock(g_V9968_Port, src, count);
}

#if V9968_USE_VRAM_RW
//-----------------------------------------------------------------------------
void V9968_FillVRAM(u8 value, u32 dest, u16 count)
{
	u8 p = DATA();
	V9968_SetWriteAddress(dest);
	while (count--)
		V9968_Out(p, value);
}
#endif

#if V9968_USE_VRAM_RW
//-----------------------------------------------------------------------------
void V9968_ReadVRAM(u32 src, u8* dest, u16 count)
{
	u8 p = DATA();
	V9968_SetReadAddress(src);
	while (count--)
		*dest++ = V9968_In(p);
}
#endif

#if V9968_USE_VRAM_RW
//-----------------------------------------------------------------------------
u8 V9968_Peek(u32 addr)
{
	V9968_SetReadAddress(addr);
	return V9968_In(DATA());
}
#endif

//=============================================================================
// COMMANDS
//=============================================================================

//-----------------------------------------------------------------------------
bool V9968_IsCommandBusy()
{
	return (V9968_ReadStatus(2) & 0x01) != 0;
}

//-----------------------------------------------------------------------------
void V9968_WaitCommand()
{
	while (V9968_IsCommandBusy()) {}
}

//-----------------------------------------------------------------------------
// R#36-R#46 (DX, DY, NX, NY, CLR, ARG, CMD)
static void CommandFromDX(u16 dx, u16 dy, u16 nx, u16 ny, u8 clr, u8 arg, u8 cmd)
{
	u8 p = IND();
	V9968_WaitCommand();
	DisableInterrupt();
	SetIndirect(36);
	Ind16(p, dx); Ind16(p, dy); Ind16(p, nx); Ind16(p, ny);
	V9968_Out(p, clr);
	V9968_Out(p, arg);
	V9968_Out(p, cmd);
	EnableInterrupt();
}

//-----------------------------------------------------------------------------
void V9968_CommandHMMV(u16 dx, u16 dy, u16 nx, u16 ny, u8 color)
{
	CommandFromDX(dx, dy, nx, ny, color, 0, V9968_CMD_HMMV);
}

#if V9968_USE_COPY_CMDS
//-----------------------------------------------------------------------------
void V9968_CommandLMMV(u16 dx, u16 dy, u16 nx, u16 ny, u8 color, u8 lop)
{
	CommandFromDX(dx, dy, nx, ny, color, 0, V9968_CMD_LMMV | lop);
}
#endif

#if V9968_USE_COPY_CMDS
//-----------------------------------------------------------------------------
void V9968_CommandHMMM(u16 sx, u16 sy, u16 dx, u16 dy, u16 nx, u16 ny)
{
	u8 p = IND();
	V9968_WaitCommand();
	DisableInterrupt();
	SetIndirect(32);
	Ind16(p, sx); Ind16(p, sy);
	Ind16(p, dx); Ind16(p, dy); Ind16(p, nx); Ind16(p, ny);
	V9968_Out(p, 0);
	V9968_Out(p, 0);
	V9968_Out(p, V9968_CMD_HMMM);
	EnableInterrupt();
}
#endif

//-----------------------------------------------------------------------------
void V9968_CommandLINE(u16 x0, u16 y0, u16 x1, u16 y1, u8 color, u8 lop)
{
	u8 arg = 0;
	u16 ax, ay;
	if (x1 >= x0) ax = x1 - x0; else { ax = x0 - x1; arg |= V9968_ARG_DIX_LEFT; }
	if (y1 >= y0) ay = y1 - y0; else { ay = y0 - y1; arg |= V9968_ARG_DIY_UP; }
	if (ay > ax)
	{
		u16 t = ax; ax = ay; ay = t;
		arg |= V9968_ARG_MAJ_Y;
	}
	// NX = major length, NY = minor length
	CommandFromDX(x0, y0, ax, ay, color, arg, V9968_CMD_LINE | lop);
}

//-----------------------------------------------------------------------------
void V9968_SetLRMMWindow(u16 x0, u16 y0, u16 x1, u16 y1)
{
	u8 p = IND();
	V9968_WaitCommand();
	DisableInterrupt();
	SetIndirect(51);
	Ind16(p, x0); Ind16(p, y0); Ind16(p, x1); Ind16(p, y1);
	EnableInterrupt();
}

//-----------------------------------------------------------------------------
void V9968_CommandLRMM(i16 sx, i16 sy, u16 dx, u16 dy, u16 nx, u16 ny, i16 vx, i16 vy, u8 clr, u8 lop)
{
	u8 p = IND();
	V9968_WaitCommand();
	DisableInterrupt();
	SetIndirect(47);					// VX, VY first: R#46 starts the command
	Ind16(p, (u16)vx); Ind16(p, (u16)vy);
	SetIndirect(32);
	Ind16(p, (u16)sx); Ind16(p, (u16)sy);
	Ind16(p, dx); Ind16(p, dy); Ind16(p, nx); Ind16(p, ny);
	V9968_Out(p, clr);
	V9968_Out(p, 0);
	V9968_Out(p, V9968_CMD_LRMM | lop);
	EnableInterrupt();
}

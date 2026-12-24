// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  V9968 module for MSXgl
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  by DjogoPatrao (NemesisV project)
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  under CC BY-SA license (same as MSXgl)
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//─────────────────────────────────────────────────────────────────────────────
// V9968 (MSX2++ VDP by HRA!) extended-mode handler.
//
// The V9968 is V9958 compatible. This module only covers what the V9968 adds
// or changes, and talks to it through a port base chosen at run time, so the
// same program works with:
//   - the cartridge (Tang Nano 20K "V9968 Cartridge"): ports 88h-8Ch
//     (the machine's own VDP stays at 98h and keeps showing the DOS screen);
//   - a V9968 replacing the internal VDP: ports 98h-9Ch.
//
// What it handles:
//   - detection (S#1 ID = 3 in extended mode) and unlocking the extended
//     registers (Port#4 bit 7 = 0, R#21 V58 = 0);
//   - 18-bit VRAM addresses (256 KB bank, A17-A14 in R#14);
//   - EPAL (256 colours from a 15-bit palette) and high-speed commands (R#20);
//   - the commands used by games (HMMV, HMMM, LINE, LMMV) and the new LRMM
//     (rotated/scaled copy), with Y coordinates up to 1023 (4 pages of SCREEN 8).
//
//   - sprite mode 3 (R#20 SP3): 64 planes, 16 per line, 4 bpp patterns on a
//     256-dot "sheet" (Graphic4 layout), per-sprite scale, flip, palette set and
//     translucency. With SP3 on, SCREEN 7+ VRAM is flat instead of interleaved.
//
// Not handled yet: the 4 MB bank registers (R#28-R#30), the font commands
// (LFMC/LFMM).
//
// References:
//   - V9968 technical manual: https://github.com/hra1129/V9968_Cartridge
//   - HRA! note #12: https://note.com/thara1129/n/na687088bfd15
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"

// Parts of the module that are built (set them in msxgl_config.h; the SDCC
// linker takes a module whole): the CPU's VRAM read and write helpers
// (WriteVRAM, FillVRAM, ReadVRAM, Peek, PeekG7, SetReadAddress) and the HMMM
// and LMMV commands
#ifndef V9968_USE_VRAM_RW
	#define V9968_USE_VRAM_RW		TRUE
#endif
#ifndef V9968_USE_COPY_CMDS
	#define V9968_USE_COPY_CMDS		TRUE
#endif

//=============================================================================
// DEFINES
//=============================================================================

// Port bases
#define V9968_PORT_CARTRIDGE		0x88	// HRA! cartridge (DIP default)
#define V9968_PORT_INTERNAL			0x98	// V9968 as the machine's VDP

// Port offsets from the base
#define V9968_P_DATA				0		// Port#0 VRAM data
#define V9968_P_CTRL				1		// Port#1 registers / status
#define V9968_P_PAL					2		// Port#2 palette
#define V9968_P_IND					3		// Port#3 indirect register write (R#17)
#define V9968_P_EXT					4		// Port#4 interrupts + LockExtReg (bit 7)

// S#1 ID (bits 5-1) of a V9968 in extended mode
#define V9968_ID					3

// R#20 bits
#define V9968_R20_HIGHSPEED			0x01	// High-speed commands
#define V9968_R20_SP3				0x08	// Sprite mode 3
#define V9968_R20_EPAL				0x10	// Extended palette (256 colours, 15-bit)

// Sprite mode 3 attribute (8 bytes per plane, see V9968_Sprite3)
#define V9968_SP3_PLANES			64
#define V9968_SP3_END_Y				216		// Y value that ends the list
#define V9968_SP3_SZ_16				0x00	// Pattern 16x16 (byte 1 bits 7-6)
#define V9968_SP3_SZ_32				0x40	// 16x32
#define V9968_SP3_SZ_64				0x80	// 16x64
#define V9968_SP3_SZ_128			0xC0	// 16x128
#define V9968_SP3_TP_0				0x00	// Opaque (byte 3 bits 7-6)
#define V9968_SP3_TP_25				0x40	// 25% of the background shows through
#define V9968_SP3_TP_50				0x80
#define V9968_SP3_TP_75				0xC0
#define V9968_SP3_RVY				0x20	// Vertical flip
#define V9968_SP3_RVX				0x10	// Horizontal flip

// Command codes (R#46 high nibble)
#define V9968_CMD_STOP				0x00
#define V9968_CMD_LRMM				0x30	// Rotated/scaled copy (V9968)
#define V9968_CMD_LINE				0x70
#define V9968_CMD_LMMV				0x80
#define V9968_CMD_HMMM				0xD0
#define V9968_CMD_HMMV				0xC0

// Logical operations (R#46 low nibble)
#define V9968_LOP_IMP				0x00
#define V9968_LOP_AND				0x01
#define V9968_LOP_OR				0x02
#define V9968_LOP_XOR				0x03
#define V9968_LOP_NOT				0x04
#define V9968_LOP_TIMP				0x08	// Transparent variants: colour 0 skipped
#define V9968_LOP_TAND				0x09
#define V9968_LOP_TOR				0x0A
#define V9968_LOP_TXOR				0x0B
#define V9968_LOP_TNOT				0x0C

// LINE argument (R#45)
#define V9968_ARG_MAJ_Y				0x01	// Major axis is Y
#define V9968_ARG_DIX_LEFT			0x04	// X goes left
#define V9968_ARG_DIY_UP			0x08	// Y goes up

// SCREEN 8 (Graphic7) page height in command coordinates
#define V9968_G7_PAGE_LINES			256

//=============================================================================
// VARIABLES
//=============================================================================

// Port base in use (V9968_PORT_CARTRIDGE or V9968_PORT_INTERNAL)
extern u8 g_V9968_Port;

//=============================================================================
// FUNCTIONS
//=============================================================================

// Sprite mode 3 attribute entry
typedef struct
{
	u16 y;			// Bits 9-0: the sprite starts on line y + 1
					// Bits 15-14 hold SZ (V9968_SP3_SZ_* << 8)
	u8  sizeY;		// Displayed height in lines (0 = 256)
	u8  flags;		// TP, RVY, RVX (V9968_SP3_*) | palette set (bits 3-0)
	u16 x;			// Bits 9-0; bits 14-12 = sheet page (PTS)
	u8  sizeX;		// Displayed width in dots (0 = 256)
	u8  tile;		// PY (bits 7-4), PX (bits 3-0) on the sheet
} V9968_Sprite3;

// Group: Ports

// Function: V9968_Out
// Write a byte to an I/O port (any port: the V9968's are g_V9968_Port + offset).
void V9968_Out(u8 port, u8 value);

// Function: V9968_In
// Read a byte from an I/O port.
u8 V9968_In(u8 port);

// Group: Detection and setup

// Function: V9968_Detect
// Select the port base, unlock the extended registers, switch the V9968 to
// extended mode (R#21 V58 = 0) and check its ID.
//
// Parameters:
//   port - V9968_PORT_CARTRIDGE or V9968_PORT_INTERNAL
//
// Return:
//   TRUE if a V9968 in extended mode answered (S#1 ID = 3).
bool V9968_Detect(u8 port);

// Function: V9968_SetRegister
// Write a VDP register (interrupts are disabled during the two writes).
void V9968_SetRegister(u8 reg, u8 value);

// Function: V9968_ReadStatus
// Read status register S#n (S#0 is selected again afterwards).
u8 V9968_ReadStatus(u8 stat);

// Function: V9968_SetModeG7
// SCREEN 8 (Graphic7, 256x212, 1 byte per pixel), sprites off, 212 lines,
// display page 0, R#20 = flags (V9968_R20_*). The screen stays blanked:
// call V9968_SetDisplay(TRUE) after the first frame is ready. For sprite
// mode 3 pass V9968_R20_SP3 here (R#20 is written before the mode): openMSX
// keeps sprite mode 2 if SP3 is only set after Graphic7.
void V9968_SetModeG7(u8 r20);

// Function: V9968_SetR20
// Write R#20 and remember it (V9968_GetR20).
void V9968_SetR20(u8 value);

// Function: V9968_GetR20
u8 V9968_GetR20();

// Function: V9968_SetDisplay
// Enable or blank the display (R#1 BL).
void V9968_SetDisplay(bool enable);

// Function: V9968_SetPageG7
// Show one of the four Graphic7 pages (0-3; command Y = page * 256).
void V9968_SetPageG7(u8 page);

// Function: V9968_SetEPAL
// Load the extended palette: count entries of 3 bytes (R, G, B, 5 bits each)
// starting at colour 0.
void V9968_SetEPAL(const u8* rgb, u16 count);

// Function: V9968_SetEPALRange
// Load count extended palette entries starting at colour first.
void V9968_SetEPALRange(u8 first, const u8* rgb, u16 count);

// Group: Sprite mode 3

// Function: V9968_SetSpriteMode3
// Configure and enable sprite mode 3.
//
// Parameters:
//   sat   - attribute table base (512-byte aligned)
//   sheet - pattern sheet base (2 KB aligned; one sheet page = 32 KB)
void V9968_SetSpriteMode3(u32 sat, u32 sheet);

// Function: V9968_SetSpriteDisplay
// Show or hide all sprites (R#8 SPD).
void V9968_SetSpriteDisplay(bool enable);

// Function: V9968_UploadSprites
// Write count planes (8 bytes each) to the attribute table at sat, followed by
// the end marker when count < 64.
void V9968_UploadSprites(u32 sat, const V9968_Sprite3* planes, u8 count);

// Group: VRAM (18-bit address, one 256 KB bank)

// Function: V9968_SetWriteAddress
void V9968_SetWriteAddress(u32 addr);

#if V9968_USE_VRAM_RW
// Function: V9968_SetReadAddress
void V9968_SetReadAddress(u32 addr);
#endif

#if V9968_USE_VRAM_RW
// Function: V9968_WriteVRAM
// Copy RAM to VRAM.
void V9968_WriteVRAM(const u8* src, u32 dest, u16 count);
#endif

// Function: V9968_OutBlock
// Send count bytes to an I/O port with OTIR (any V9968 or Geo3D port).
void V9968_OutBlock(u8 port, const u8* src, u16 count);

// Function: V9968_WriteVRAMFast
// Copy RAM to VRAM with OTIR (no interrupt guard on the data writes).
void V9968_WriteVRAMFast(const u8* src, u32 dest, u16 count);

#if V9968_USE_VRAM_RW
// Function: V9968_FillVRAM
void V9968_FillVRAM(u8 value, u32 dest, u16 count);
#endif

#if V9968_USE_VRAM_RW
// Function: V9968_ReadVRAM
// Copy VRAM to RAM.
void V9968_ReadVRAM(u32 src, u8* dest, u16 count);
#endif

#if V9968_USE_VRAM_RW
// Function: V9968_Peek
// Read one VRAM byte.
u8 V9968_Peek(u32 addr);
#endif

#if V9968_USE_VRAM_RW
// Function: V9968_PeekG7
// Read one Graphic7 pixel in command coordinates (y 0-1023).
inline u8 V9968_PeekG7(u16 x, u16 y) { return V9968_Peek(((u32)y << 8) + x); }

// Group: Commands (coordinates in command space: Graphic7 y = 0-1023)
#endif

// Function: V9968_IsCommandBusy
// TRUE while a command runs (S#2 CE).
bool V9968_IsCommandBusy();

// Function: V9968_WaitCommand
void V9968_WaitCommand();

// Function: V9968_CommandHMMV
// Fill a rectangle (byte unit).
void V9968_CommandHMMV(u16 dx, u16 dy, u16 nx, u16 ny, u8 color);

#if V9968_USE_COPY_CMDS
// Function: V9968_CommandLMMV
// Fill a rectangle (pixel unit, with logical operation).
void V9968_CommandLMMV(u16 dx, u16 dy, u16 nx, u16 ny, u8 color, u8 lop);
#endif

#if V9968_USE_COPY_CMDS
// Function: V9968_CommandHMMM
// Copy a rectangle (byte unit).
void V9968_CommandHMMM(u16 sx, u16 sy, u16 dx, u16 dy, u16 nx, u16 ny);
#endif

// Function: V9968_CommandLINE
// Draw a line from (x0, y0) to (x1, y1).
void V9968_CommandLINE(u16 x0, u16 y0, u16 x1, u16 y1, u8 color, u8 lop);

// Function: V9968_SetLRMMWindow
// Reference window of LRMM in the source (R#51-R#58). A destination pixel
// whose source falls outside gets the colour CLR (R#44).
void V9968_SetLRMMWindow(u16 x0, u16 y0, u16 x1, u16 y1);

// Function: V9968_CommandLRMM
// Rotated/scaled copy. For each destination pixel the source moves by
// (vx, vy) (8.8 signed); at each new destination line it moves by (-vy, vx).
//
// Parameters:
//   sx, sy - source start (8.8 fixed point is not used: integer pixels)
//   dx, dy, nx, ny - destination rectangle
//   vx, vy - source step per destination pixel, 8.8 signed
//   clr - colour for pixels outside the window
//   lop - logical operation
void V9968_CommandLRMM(i16 sx, i16 sy, u16 dx, u16 dy, u16 nx, u16 ny, i16 vx, i16 vy, u8 clr, u8 lop);

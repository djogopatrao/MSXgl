// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄   ▄▄   ▄▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██ █ ██ █ ▀█▄
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██▄▀ ▀█▄▀ ▄▄█▀
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//─────────────────────────────────────────────────────────────────────────────
// MSX-DOS 2 code banks in page 1 (4000h-7FFFh)
//
// The program is split in a resident part (0100h-3FFFh, the .com file) and up
// to DOSBANK_MAX code banks of 16 KB (the .bnk file), all linked at 4000h. The
// build does it when the project sets DOSCodeBanks = n:
//   - code of bank n goes in area _BANKn ("#pragma codeseg BANKn", constants
//     with "#pragma constseg BANKn"), linked at n:4000h;
//   - the .ihx is split in <ProjName>.com and <ProjName>.bnk (bank 1, bank 2...
//     16 KB each); the build fails if the resident passes 3FFFh or a bank
//     passes 16 KB.
//
// Cross-bank calls: declare the function __banked. SDCC passes all arguments on
// the stack and calls ___sdcc_bcall_ehl (z80.lib), which uses get_bank and
// set_bank from this module. A banked call costs ~40 us on a turbo R R800.
//
// Put the variables in page 3 (ForceRamAddr = 0xC000): page 0 is then all for
// resident code, and page 1 never holds data the resident needs.
//
// Rules (tested by the s_dosbank sample):
//   - code in a bank may call the resident and banked functions; resident code
//     must not hold a pointer into page 1 across a banked call;
//   - every DOS call made while a bank may be mapped goes through
//     DOSBank_DOSEnter/DOSBank_DOSLeave: the DOS restores page 1 from its own
//     record during long operations, so bank 0 (the TPA segment) must be
//     mapped, and arguments in page 1 must be copied to page 3 before;
//   - an interrupt routine that calls banks hooks the RAM vector at 0038h
//     (DOSBank_InstallISR): H.TIMI runs with the BIOS in page 0.
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"

#ifndef DOSBANK_MAX
	#define DOSBANK_MAX				8	// banks 0 (the TPA segment) to 7
#endif

#define DOSBANK_SIZE				0x4000

// Load error codes
#define DOSBANK_OK					0
#define DOSBANK_ERR_MAPPER			1	// no DOS2 mapper support
#define DOSBANK_ERR_OPEN			2	// bank file not found
#define DOSBANK_ERR_ALLOC			3	// no free segment
#define DOSBANK_ERR_READ			4	// bank file too short

// Logical bank in page 1 now (0 = the TPA segment)
extern u8 g_DOSBank_Current;
// Mapper segment of each logical bank
extern u8 g_DOSBank_Seg[DOSBANK_MAX];
// Set while a DOS call runs (DOSBank_DOSEnter/Leave); the ISR keeps off banks
extern volatile u8 g_DOSBank_InDOS;

// Function: DOSBank_Load
// Allocate segments for banks 1..count and read them from the bank file (16 KB
// each), through page 2. Needs DOSMapper_Init done. Returns DOSBANK_OK or an
// error code.
u8 DOSBank_Load(const c8* file, u8 count);

// Function: DOSBank_Map
// Map a logical bank in page 1 from resident code.
void DOSBank_Map(u8 bank);

// Function: DOSBank_DOSEnter
// Call before a DOS function: maps bank 0 and sets g_DOSBank_InDOS. Copy any
// argument that lives in page 1 to page 3 before calling it (DOSBank_Copy).
void DOSBank_DOSEnter();

// Function: DOSBank_DOSLeave
// Call after the DOS function: maps the bank that was there before.
void DOSBank_DOSLeave();

// Function: DOSBank_CopyString
// Copy a zero-terminated string (up to 63 characters) to a page 3 buffer.
const c8* DOSBank_CopyString(const c8* str);

// Function: DOSBank_InstallISR
// Hook the RAM vector at 0038h and chain the DOS handler. The callback runs on
// every interrupt, with page 1 on the RAM slot and no DOS call running, so it
// may call banked functions. NULL removes the hook.
void DOSBank_InstallISR(callback cb);

// Function: DOSBank_GetSkipped
// Interrupts where the callback was skipped (DOS running or page 1 not RAM).
u16 DOSBank_GetSkipped();

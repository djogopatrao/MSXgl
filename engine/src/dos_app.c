// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄   ▄▄   ▄▄▄    ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██ █ ██ █ ▀█▄    ██ █ ██▀▄ ██▀▄
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██▄▀ ▀█▄▀ ▄▄█▀   ██▀█ ██▀  ██▀
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                        ▀    ▀
//  Games as MSX-DOS 2 programs: timer interrupt and clean exit
//─────────────────────────────────────────────────────────────────────────────
#include "dos_app.h"
#include "system.h"
#include "bios_hook.h"
#include "bios_var.h"
#include "dos.h"

#define SIGNATURE			0x5AC3
#define EXBRSA				0xFAF8				// Slot of the Sub-ROM

extern u8* g_DosAppEntry;						// 32 bytes in page 3, reserved by crt0_dos.asm at the top of the memory

static u16 s_Signature;							// At 8000h or above, to know if page 2 is ours
static callback s_Quit;
static bool s_Ready;
static bool s_Timer;
static u8 s_Click;

//-----------------------------------------------------------------------------
bool DosApp_SetTimer(callback cb)
{
	if (s_Timer || (u16)cb < 0x8000 || (u16)&s_Signature < 0x8000)
		return FALSE;
	s_Signature = SIGNATURE;
	// The interrupt can come during a disk access, with a segment of the system in page 2: only page 3 is always here
	u8* p = g_DosAppEntry;
	*p++ = 0xF5;								// push af			(A has the status of the VDP)
	*p++ = 0x2A;								// ld   hl, (s_Signature)
	*((u16*)p) = (u16)&s_Signature;
	p += 2;
	*p++ = 0x11;								// ld   de, SIGNATURE
	*((u16*)p) = SIGNATURE;
	p += 2;
	*p++ = 0xB7;								// or   a
	*p++ = 0xED;								// sbc  hl, de
	*p++ = 0x52;
	*p++ = 0xCC;								// call z, cb
	*((u16*)p) = (u16)cb;
	p += 2;
	*p++ = 0xF1;								// pop  af
	u8* hook = (u8*)H_TIMI;
	DisableInterrupt();
	for (u8 i = 0; i < 5; ++i)					// The previous hook: it works in any place
		*p++ = *hook++;
	*p = 0xC9;									// ret
	*(u8*)H_TIMI = 0xC3;
	*(u16*)(H_TIMI + 1) = (u16)g_DosAppEntry;
	s_Timer = TRUE;
	EnableInterrupt();
	return TRUE;
}

//-----------------------------------------------------------------------------
void DosApp_ClearTimer()
{
	if (!s_Timer)
		return;
	DisableInterrupt();
	if (*(u8*)H_TIMI == 0xC3 && *(u16*)(H_TIMI + 1) == (u16)g_DosAppEntry)
	{
		u8* src = g_DosAppEntry + 14;
		u8* hook = (u8*)H_TIMI;
		for (u8 i = 0; i < 5; ++i)
			*hook++ = *src++;
		s_Timer = FALSE;
	}
	else										// Somebody came after: it still calls the entry, which now only goes on
	{
		g_DosAppEntry[10] = 0x01;				// ld   bc, cb
	}
	EnableInterrupt();
}

//-----------------------------------------------------------------------------
static void DosApp_RestoreScreen() __NAKED
{
__asm
	push	ix
	// Registers of the VDP that CHGMOD does not write, from the copies of the BIOS
	ld		a, (M_EXPTBL)
	ld		hl, #R_MSXVER
	call	R_RDSLT
	ei
	or		a
	jr		z, dosapp_text
	push	af
	ld		hl, #0xFFE7							// RG8SAV
	ld		bc, #(0x0600 + 0x88)				// R#8 to R#13
	call	dosapp_registers
	xor		a
	ld		c, #0x8F							// R#15
	call	dosapp_register
	ld		hl, #0xFFF1							// Copy of R#18
	ld		bc, #(0x0600 + 0x92)				// R#18 to R#23
	call	dosapp_registers
	pop		af
	cp		#2
	jr		c, dosapp_palette
	ld		hl, #0xFFFA
	ld		bc, #(0x0300 + 0x99)				// R#25 to R#27
	call	dosapp_registers
dosapp_palette:
	ld		ix, #0x0141							// INIPLT
	ld		iy, (EXBRSA-1)
	call	R_CALSLT
dosapp_text:
	// SCREEN 2 first, so that TOTEXT does its work
	ld		a, #2
	ld		ix, #R_CHGMOD
	ld		iy, (M_EXPTBL-1)
	call	R_CALSLT
	ld		ix, #R_TOTEXT
	ld		iy, (M_EXPTBL-1)
	call	R_CALSLT
	ld		ix, #R_KILBUF						// The keys of the game are not a command
	ld		iy, (M_EXPTBL-1)
	call	R_CALSLT
	ei
	pop		ix
	ret

dosapp_registers:								// B registers from C + 80h, values in HL
	ld		a, (hl)
	inc		hl
	call	dosapp_register
	inc		c
	djnz	dosapp_registers
	ret
dosapp_register:
	di
	out		(0x99), a
	ld		a, c
	ei
	out		(0x99), a
	ret
__endasm;
}

//-----------------------------------------------------------------------------
static void DosApp_Silence() __NAKED
{
__asm
	ld		hl, #dosapp_silence
	ld		b, #4
dosapp_psg:
	ld		a, (hl)
	inc		hl
	di
	out		(0xA0), a
	ld		a, (hl)
	inc		hl
	ei
	out		(0xA1), a
	djnz	dosapp_psg
	ret
dosapp_silence:
	.db		7, 0xB8, 8, 0, 9, 0, 10, 0
__endasm;
}

//-----------------------------------------------------------------------------
void DosApp_Cleanup()
{
	if (!s_Ready)
		return;
	s_Ready = FALSE;
	DosApp_ClearTimer();
	callback quit = s_Quit;
	if (quit)
		quit();
	DosApp_ClearTimer();						// If the UNAPI was above, now it is not
	DosApp_Silence();
	g_CLIKSW = s_Click;
	DosApp_RestoreScreen();
}

//-----------------------------------------------------------------------------
// MSX-DOS 2 calls it when the program ends, whatever the reason. A and B are the error codes
static void DosApp_Abort() __NAKED
{
__asm
	push	af
	push	bc
	push	ix
	push	iy
	call	_DosApp_Cleanup
	pop		iy
	pop		ix
	pop		bc
	pop		af
	ret
__endasm;
}

//-----------------------------------------------------------------------------
// Disk error: abort, without the question of the system
static void DosApp_DiskError() __NAKED
{
__asm
	ld		a, #1
	ret
__endasm;
}

//-----------------------------------------------------------------------------
static void DosApp_Define(u8 func, u16 addr) __NAKED
{
	func;	// A
	addr;	// DE
__asm
	push	ix
	ld		c, a
	call	BDOS
	pop		ix
	ret
__endasm;
}

//-----------------------------------------------------------------------------
bool DosApp_Initialize(callback quit)
{
	DOS_Version version;
	version.Kernel = 0;
	if (DOS_GetVersion(&version) < 2)
		return FALSE;
	s_Quit = quit;
	s_Click = g_CLIKSW;
	s_Ready = TRUE;
	DosApp_Define(DOS_FUNC_DEFAB, (u16)DosApp_Abort);
	DosApp_Define(DOS_FUNC_DEFER, (u16)DosApp_DiskError);
	return TRUE;
}

//-----------------------------------------------------------------------------
void DosApp_Exit(u8 code)
{
	DosApp_Cleanup();
	DOS_Exit(code);
}

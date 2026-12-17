// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄   ▄▄   ▄▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██ █ ██ █ ▀█▄
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██▄▀ ▀█▄▀ ▄▄█▀
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//─────────────────────────────────────────────────────────────────────────────
// MSX-DOS 2 code banks in page 1 (see dos_bank.h)
//─────────────────────────────────────────────────────────────────────────────
#include "dos_bank.h"
#include "dos.h"
#include "dos_mapper.h"

u8 g_DOSBank_Current;
u8 g_DOSBank_Seg[DOSBANK_MAX];
volatile u8 g_DOSBank_InDOS;

static u8 g_DOSBank_Saved;
static c8 g_DOSBank_Str[64];
static callback g_DOSBank_ISR;
static u8 g_DOSBank_SlotA8;		// page 1 primary slot bits (port A8h)
static u8 g_DOSBank_SlotSub;	// page 1 secondary slot bits (~FFFFh)
static u16 g_DOSBank_Skipped;

//-----------------------------------------------------------------------------
// Trampoline glue for SDCC's ___sdcc_bcall_ehl: get_bank returns the logical
// bank in A; set_bank maps logical bank A. Both keep HL and DE.
void DOSBank_Glue() __NAKED
{
__asm
	get_bank::
		ld		a, (_g_DOSBank_Current)
		ret
	set_bank::
	_DOSBank_Map::
		ld		(_g_DOSBank_Current), a	; first: an ISR always restores the right bank
		push	hl
		ld		hl, #_g_DOSBank_Seg
		add		a, l
		ld		l, a
		adc		a, h
		sub		l
		ld		h, a
		ld		a, (hl)
		out		(0xFD), a
		pop		hl
		ret
__endasm;
}

//-----------------------------------------------------------------------------
u8 DOSBank_Load(const c8* file, u8 count)
{
	DOS_Segment seg;
	u8 fh, b, page2, slot;
	if (count >= DOSBANK_MAX)
		count = DOSBANK_MAX - 1;
	g_DOSBank_Seg[0] = DOSMapper_GetPage1();
	g_DOSBank_Current = 0;
	page2 = DOSMapper_GetPage2();
	slot = DOSMapper_GetVarTable()->Slot;
	fh = DOS_OpenHandle(file, O_RDONLY);
	if (fh == 0xFF)
		return DOSBANK_ERR_OPEN;
	for (b = 1; b <= count; b++)
	{
		if (!DOSMapper_Alloc(DOS_ALLOC_USER, slot | DOS_SEGSLOT_THIS, &seg))
		{
			DOS_CloseHandle(fh);
			DOSMapper_SetPage2(page2);
			return DOSBANK_ERR_ALLOC;
		}
		g_DOSBank_Seg[b] = seg.Number;
		DOSMapper_SetPage2(seg.Number);
		if (DOS_ReadHandle(fh, (void*)0x8000, DOSBANK_SIZE) != DOSBANK_SIZE)
		{
			DOS_CloseHandle(fh);
			DOSMapper_SetPage2(page2);
			return DOSBANK_ERR_READ;
		}
	}
	DOSMapper_SetPage2(page2);
	DOS_CloseHandle(fh);
	return DOSBANK_OK;
}

//-----------------------------------------------------------------------------
void DOSBank_DOSEnter()
{
	g_DOSBank_Saved = g_DOSBank_Current;
	g_DOSBank_InDOS = 1;
	DOSBank_Map(0);
}

//-----------------------------------------------------------------------------
void DOSBank_DOSLeave()
{
	DOSBank_Map(g_DOSBank_Saved);
	g_DOSBank_InDOS = 0;
}

//-----------------------------------------------------------------------------
const c8* DOSBank_CopyString(const c8* str)
{
	u8 i = 0;
	while (str[i] && i < sizeof(g_DOSBank_Str) - 1)
	{
		g_DOSBank_Str[i] = str[i];
		i++;
	}
	g_DOSBank_Str[i] = 0;
	return g_DOSBank_Str;
}

//-----------------------------------------------------------------------------
// ISR on RST 38h
__sfr __at 0xA8 g_DOSBank_PortA8;

void DOSBank_ISRBody()
{
	if (g_DOSBank_ISR == NULL)
		return;
	if (g_DOSBank_InDOS || (g_DOSBank_PortA8 & 0x0C) != g_DOSBank_SlotA8
		|| ((u8)~*(volatile u8*)0xFFFF & 0x0C) != g_DOSBank_SlotSub)
	{
		g_DOSBank_Skipped++;
		return;
	}
	g_DOSBank_ISR();
}

void DOSBank_ISRGlue() __NAKED
{
__asm
	_DOSBank_ISREntry::
		push	af
		push	hl
		push	de
		push	bc
		push	ix
		push	iy
		ex		af, af'
		exx
		push	af
		push	hl
		push	de
		push	bc
		call	_DOSBank_ISRBody
		pop		bc
		pop		de
		pop		hl
		pop		af
		exx
		ex		af, af'
		pop		iy
		pop		ix
		pop		bc
		pop		de
		pop		hl
		pop		af
	_DOSBank_ISRChain::
		jp		0x0000					; patched: the DOS handler
__endasm;
}
extern u8 DOSBank_ISREntry[];
extern u8 DOSBank_ISRChain[];

void DOSBank_InstallISR(callback cb)
{
	u8* v = (u8*)0x0038;
	__asm__("di");
	if (cb != NULL && g_DOSBank_ISR == NULL)
	{
		g_DOSBank_SlotA8 = g_DOSBank_PortA8 & 0x0C;
		g_DOSBank_SlotSub = (u8)~*(volatile u8*)0xFFFF & 0x0C;
		DOSBank_ISRChain[1] = v[1];
		DOSBank_ISRChain[2] = v[2];
		v[1] = (u16)DOSBank_ISREntry & 0xFF;
		v[2] = (u16)DOSBank_ISREntry >> 8;
	}
	else if (cb == NULL && g_DOSBank_ISR != NULL)
	{
		v[1] = DOSBank_ISRChain[1];
		v[2] = DOSBank_ISRChain[2];
	}
	g_DOSBank_ISR = cb;
	__asm__("ei");
}

//-----------------------------------------------------------------------------
u16 DOSBank_GetSkipped() { return g_DOSBank_Skipped; }

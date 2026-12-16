// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │   ▄  ▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ▄█▄█ ▄█▀▄ ██▄▀ █ ██
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ██ █ ▀█▄▀ ██    ▀██
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                            ▀▀
//  MnemoSyne-X for MSXgl - ported by DjogoPatrao
//  Original MnemoSyne-X by Danilo "Damned Angel" Angelo (AGPLv3)
//─────────────────────────────────────────────────────────────────────────────
#include "rammapper.h"

//-----------------------------------------------------------------------------
// Pulls in "rammapper.asm" (ported MnemoSyne-X source, unmodified logic) and
// aliases its original entry points to the MSXgl-style names declared in
// "rammapper.h". MSXgl's default C calling convention (SDCC calling
// convention 1, see "core.h") is exactly the one the ported code already
// targets, so no register shuffling is needed - each alias is a plain jp.
void RamMapper_Dummy() __NAKED
{
__asm
	#include "rammapper.asm"

	; "rammapper.asm" ends with a ".area _DATA" switch (its segment table
	; storage) - switch back to _CODE before emitting the aliases below.
	.area	_CODE

_RamMapper_Init::
	jp	_InitRamMapperInfo

_RamMapper_GetInfo::
	jp	_GetRamMapperBaseTable

_RamMapper_AllocateSeg::
	jp	_AllocateSegment

_RamMapper_FreeSeg::
	jp	_FreeSegment

_RamMapper_GetPage::
	jp	_Get_PN

_RamMapper_SetPage::
	jp	_Put_PN
__endasm;
}

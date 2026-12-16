// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │   ▄  ▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ▄█▄█ ▄█▀▄ ██▄▀ █ ██
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ██ █ ▀█▄▀ ██    ▀██
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                            ▀▀
//  MnemoSyne-X for MSXgl - ported by DjogoPatrao
//  Original MnemoSyne-X by Danilo "Damned Angel" Angelo (AGPLv3)
//─────────────────────────────────────────────────────────────────────────────
#include "mnemosyne.h"

//-----------------------------------------------------------------------------
// Pulls in "mnemosyne_internal.asm" (shared constants/macros), then the
// ported MnemoSyne-X core ("mnemosyne_core.asm") and "dirty" fast-switch
// ("mnemosyne_dirty.asm") sources, all as one assembly module - which is why
// "mnemosyne_dirty.asm" (unlike "mnemosyne_persist.asm") needs no .globl
// declarations of its own to reach labels defined in "mnemosyne_core.asm".
//
// Aliases each original entry point to the MSXgl-style name declared in
// "mnemosyne.h". MSXgl's default C calling convention (SDCC calling
// convention 1, see "core.h") is the one the ported code already targets,
// so every alias below is a plain jp - except Mnemo_GetFreeSegments, whose
// underlying "_mnemoGetFreeSegments" was written for a raw-asm caller
// (result in HL) rather than a SDCCCALL(1) one (16-bits results go in DE).
void Mnemo_Dummy() __NAKED
{
__asm
	#include "mnemosyne_internal.asm"
	#include "mnemosyne_core.asm"
	#include "mnemosyne_dirty.asm"

	; "mnemosyne_dirty.asm" ends with a ".area _DATA" switch (its segment/
	; slot backup storage) - switch back to _CODE before emitting the
	; aliases below.
	.area	_CODE

_Mnemo_Init::
	jp	_initMnemoSyneX

_Mnemo_Finalize::
	jp	_finalizeMnemoSyneX

_Mnemo_ActivateSeg::
	jp	_activateLogSeg

_Mnemo_ReleaseLogSeg::
	jp	_mnemo_releaseLogSeg

_Mnemo_ReleaseAll::
	jp	_mnemo_releaseAll

_Mnemo_FlushAll::
	jp	_mnemo_flushAll

_Mnemo_GetFreeSegments::
	call	_mnemoGetFreeSegments
	ex		de, hl
	ret

_Mnemo_SetPersistence::
	jp	_mnemoSetPersistence

_Mnemo_SaveMemoryMap::
	jp	_saveMemoryMap

_Mnemo_RestoreMemoryMap::
	jp	_restoreMemoryMap

_Mnemo_DirtySwitchP0::
	jp	_dirtySwitchP0

_Mnemo_DirtySwitchP1::
	jp	_dirtySwitchP1

_Mnemo_DirtySwitchP2::
	jp	_dirtySwitchP2
__endasm;
}

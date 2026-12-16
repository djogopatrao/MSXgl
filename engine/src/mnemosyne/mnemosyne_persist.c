// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │   ▄  ▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ▄█▄█ ▄█▀▄ ██▄▀ █ ██
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ██ █ ▀█▄▀ ██    ▀██
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                            ▀▀
//  MnemoSyne-X for MSXgl - ported by DjogoPatrao
//  Original MnemoSyne-X by Danilo "Damned Angel" Angelo (AGPLv3)
//─────────────────────────────────────────────────────────────────────────────
#include "mnemosyne_persist.h"

//-----------------------------------------------------------------------------
// Pulls in "mnemosyne_internal.asm" (shared constants/macros) and the ported
// standard-persistence source ("mnemosyne_persist.asm"). Unlike
// "mnemosyne.c", this is a separate assembly module from "mnemosyne_core.asm",
// which is why "mnemosyne_persist.asm" keeps the .globl declarations
// upstream gave it (to reach _switchAuxPage and a handful of data labels
// defined in the core module).
void MnemoPersist_Dummy() __NAKED
{
__asm
	#include "mnemosyne_internal.asm"
	#include "mnemosyne_persist.asm"

	; "mnemosyne_persist.asm" ends with a ".area _DATA" switch (its segment
	; index table storage) - switch back to _CODE before emitting the
	; aliases below.
	.area	_CODE

_Mnemo_StandardLoad::
	jp	_standardLoad

_Mnemo_StandardSave::
	jp	_standardSave
__endasm;
}

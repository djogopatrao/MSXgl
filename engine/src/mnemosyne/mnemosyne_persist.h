// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │   ▄  ▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ▄█▄█ ▄█▀▄ ██▄▀ █ ██
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ██ █ ▀█▄▀ ██    ▀██
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                            ▀▀
//  MnemoSyne-X for MSXgl - ported by DjogoPatrao
//  Original MnemoSyne-X by Danilo "Damned Angel" Angelo (AGPLv3)
//─────────────────────────────────────────────────────────────────────────────
// Standard, file-backed persistence for MnemoSyne-X: saves/loads segments to
// a single MSX-DOS 2 file named "THETRIAL.xyz" (extension = the segment's
// bank number, in hex) next to the running program, with a 1 KB (256 x 4
// byte) segment-offset index at the front of each file.
//
// A project that links "mnemosyne/mnemosyne" (see "mnemosyne.h") must also
// link this module: every bank defaults to Mnemo_StandardLoad/Mnemo_StandardSave
// at Mnemo_Init() time, so the core module fails to link without it even if
// you assign every bank a custom persistence handler via Mnemo_SetPersistence().
// Requires an MSX-DOS 2 target (uses BDOS file calls directly).
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "mnemosyne.h"

//=============================================================================
// FUNCTIONS
//=============================================================================

// Function: Mnemo_StandardLoad
// Standard load hook: reads the active logical segment's payload from its
// bank file. Pass to Mnemo_SetPersistence() as pLoadSeg.
//
// Return: MNEMO_SUCCESS, a MNEMO_WARN_* code, or a MNEMO_ERROR_* code.
u8 Mnemo_StandardLoad() __SDCCCALL1;

// Function: Mnemo_StandardSave
// Standard save hook: writes the active logical segment's payload to its
// bank file. Pass to Mnemo_SetPersistence() as pSaveSeg.
//
// Parameters:
//   checkBank - 0 to save unconditionally, nonzero to only save if this
//               bank's file is still the currently open one
//
// Return: MNEMO_SUCCESS, a MNEMO_WARN_* code, or a MNEMO_ERROR_* code.
u8 Mnemo_StandardSave(u8 checkBank) __SDCCCALL1;

// Function: Mnemo_SetStandardPersistence
// Convenience wrapper: (re)assign a bank back to the standard, file-backed
// load/save hooks - the same pair every bank already defaults to at
// Mnemo_Init() time.
//
// Parameters:
//   bank - Bank number (0..MNEMO_INDEX_SEGMENTS*32 - 1)
inline void Mnemo_SetStandardPersistence(u8 bank)
{
	Mnemo_SetPersistence(bank, Mnemo_StandardLoad, Mnemo_StandardSave);
}

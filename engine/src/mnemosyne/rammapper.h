// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │   ▄  ▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ▄█▄█ ▄█▀▄ ██▄▀ █ ██
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ██ █ ▀█▄▀ ██    ▀██
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                            ▀▀
//  MnemoSyne-X for MSXgl - ported by DjogoPatrao
//  Original MnemoSyne-X by Danilo "Damned Angel" Angelo (AGPLv3)
//  Original "rammapper.h/.s" heavily based on FUSION-C's rammapper.s
//  by Eric Boez & Fernando Garcia (Bitvision, 2018)
//─────────────────────────────────────────────────────────────────────────────
// Low-level RAM mapper routines: raw segment allocation and page switching
// through the DOS2/UNAPI mapper support call. This is the layer MnemoSyne-X's
// segment allocator (see "mnemosyne.h") is built on; most applications should
// use that higher-level API instead of this one directly.
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"

//=============================================================================
// DEFINES
//=============================================================================

// RamMapper_AllocateSeg segmentType
#define RAMMAPPER_SEG_USER			0 // User segment
#define RAMMAPPER_SEG_SYSTEM		1 // System segment

// RamMapper_AllocateSeg / RamMapper_FreeSeg slotAddress
// 0 = allocate/free on the primary mapper.
// F0xxSSPP (PP=primary slot, SS=secondary slot, F=slot-expanded flag) selects
// a specific mapper; xx picks the allocation strategy:
//   00 - allocate the specified slot only
//   01 - allocate any slot other than the one specified
//   10 - try the specified slot first, then any other
//   11 - try any other slot first, then the specified one
#define RAMMAPPER_SLOT_PRIMARY		0

//=============================================================================
// TYPES
//=============================================================================

// Type: MnemoMapperInfo
// Mapper base table, as filled by the BIOS mapper support routine.
typedef struct
{
	u8 slot;
	u8 numberOfSegments;
	u8 numberOfFreeSegments;
	u8 numberOfSystemSegments;
	u8 numberOfUserSegments;
	u8 notInUse0;
	u8 notInUse1;
	u8 notInUse2;
} MnemoMapperInfo;

//=============================================================================
// FUNCTIONS
//=============================================================================

// Function: RamMapper_Init
// Initialize the mapper data structures for a given device.
//
// Parameters:
//   deviceId - Mapper support device Id. Almost always 4 (DOS2 memory
//              routines). Other values: 0 broadcast, 8 RS232, 0Ah MSX-AUDIO,
//              11h Kanji, 22h UNAPI (konamiman), 4Dh Memman, FFh system
//              exclusive.
void RamMapper_Init(u8 deviceId) __SDCCCALL1;

// Function: RamMapper_GetInfo
// Get a pointer to the mapper base table.
MnemoMapperInfo* RamMapper_GetInfo() __SDCCCALL1;

// Function: RamMapper_AllocateSeg
// Allocate a mapper segment.
//
// Parameters:
//   type     - RAMMAPPER_SEG_USER or RAMMAPPER_SEG_SYSTEM
//   slotAddr - RAMMAPPER_SLOT_PRIMARY, or a F0xxSSPP slot address (see above)
//
// Return: F000SSPP in the high byte (mapper slot address, 0 if failed) and
// the allocated segment number in the low byte (0 if failed).
u16 RamMapper_AllocateSeg(u8 type, u8 slotAddr) __SDCCCALL1;

// Function: RamMapper_FreeSeg
// Free a previously allocated mapper segment.
//
// Parameters:
//   seg      - Segment number, as returned by RamMapper_AllocateSeg
//   slotAddr - RAMMAPPER_SLOT_PRIMARY (0), or the mapper slot address
//
// Return: TRUE on success, FALSE on failure.
bool RamMapper_FreeSeg(u8 seg, u8 slotAddr) __SDCCCALL1;

// Function: RamMapper_GetPage
// Get the segment number currently mapped in a CPU memory page.
//
// Parameters:
//   page - Memory page (0-3)
u8 RamMapper_GetPage(u8 page) __SDCCCALL1;

// Function: RamMapper_SetPage
// Map a segment number into a CPU memory page.
//
// Parameters:
//   seg  - Segment number to map
//   page - Memory page (0-3)
void RamMapper_SetPage(u8 seg, u8 page) __SDCCCALL1;

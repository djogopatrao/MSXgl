// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │   ▄  ▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ▄█▄█ ▄█▀▄ ██▄▀ █ ██
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ██ █ ▀█▄▀ ██    ▀██
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                            ▀▀
//  MnemoSyne-X for MSXgl - ported by DjogoPatrao
//  Original MnemoSyne-X by Danilo "Damned Angel" Angelo (AGPLv3)
//─────────────────────────────────────────────────────────────────────────────
// MnemoSyne-X: a virtual memory system for MSX.
//
// Manages RAM-mapper segments as up to MNEMO_INDEX_SEGMENTS * 128 Mbytes of
// addressable "logical" memory, swapped in and out of a small number of
// physical 16 KB segments on demand - LRU-ish, with an optional disk-backed
// persistence layer (see "mnemosyne_persist.h").
//
// A project that links this module MUST also link "mnemosyne/rammapper"
// (the low-level segment allocator this is built on), "mnemosyne/mnemosyne_persist"
// (every bank defaults to standard, file-backed persistence at Mnemo_Init()
// time, so the module fails to link without it even if you never save/load a
// segment) and MSXgl's own "math" module (used for the free-segment search).
//
//   LibModules = [ "mnemosyne/rammapper", "mnemosyne/mnemosyne",
//                  "mnemosyne/mnemosyne_persist", "math", ...LibModules ];
//
// Call Mnemo_Init() once at startup, after allocating (via RamMapper_AllocateSeg,
// see "rammapper.h") any segment your application needs to reserve for its
// own private use outside of MnemoSyne-X's control - everything left over is
// claimed by Mnemo_Init() as MnemoSyne-X's managed pool.
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"
#include "mnemosyne_config.h"

//=============================================================================
// DEFINES
//=============================================================================

// Mnemo_ActivateSeg / Mnemo_ReleaseLogSeg / Mnemo_FlushAll / Mnemo_Init
// return codes. Bit 7 set (MNEMO_ERROR_BIT) means a hard error; a nonzero
// value with bit 7 clear is a soft warning that still completed.
#define MNEMO_SUCCESS					0x00

#define MNEMO_WARN_NOSEG				0x01
#define MNEMO_WARN_OUTDATEDPSEGHANDLER	0x02
#define MNEMO_WARN_BANKNOTACTIVE		0x03
#define MNEMO_WARN_ALREADYFLUSHED		0x04
#define MNEMO_WARN_INVALIDSEG			0x05
#define MNEMO_WARN_NOWRITABLESEG		0x06

#define MNEMO_ERROR_BIT					7
#define MNEMO_ERROR_NOINDEXSEG			0x81
#define MNEMO_ERROR_SEGOUTOFRANGE		0x82
#define MNEMO_ERROR_NOFREEPHYSSEG		0x83
#define MNEMO_ERROR_FILEOPENFAIL		0x84
#define MNEMO_ERROR_FILECLOSEFAIL		0x85
#define MNEMO_ERROR_BADSEGINDEX			0x86
#define MNEMO_ERROR_SEGREADFAIL			0x87
#define MNEMO_ERROR_IDXWRITEFAIL		0x88
#define MNEMO_ERROR_READONLYSEG			0x89
#define MNEMO_ERROR_SEGWRITEFAIL		0x8A
#define MNEMO_ERROR_SEGINUSE			0x04

// Is a Mnemo_* return code a hard error (as opposed to success or a warning)?
#define MNEMO_IS_ERROR(code)			((code) & (1 << MNEMO_ERROR_BIT))

// Mnemo_ActivateSeg release priority / logSegMode.segMode "keep" tiers, and
// segment mode (Mnemo_ActivateSeg / a MnemoLogSegHandler's segMode field).
#define MNEMO_SEGMODE_TEMP				0	// Not persisted; content is lost when released
#define MNEMO_SEGMODE_READ				1	// Loaded once, only if not already resident
#define MNEMO_SEGMODE_FORCEDREAD		2	// Always (re)loaded on activation
#define MNEMO_SEGMODE_READWRITE			3	// Loaded like READ; saved back on release/flush

// Where to find an activated segment's data.
//
// Once Mnemo_ActivateSeg() succeeds, the segment is mapped into CPU page
// MNEMO_MAIN_SWAP_PAGE (1 or 2, see "mnemosyne_config.h"): its first
// MNEMO_SEG_HEADER_SIZE bytes are MnemoSyne-X's own bookkeeping header, and
// the MNEMO_SEGPAYLOAD_SIZE bytes right after that, starting at
// MNEMO_SEGPAYLOAD, are the application's usable payload.
#define MNEMO_SEG_HEADER_SIZE			16
#define MNEMO_MAIN_SWAP_PAGE_ADDR		(0x4000 * MNEMO_MAIN_SWAP_PAGE)
#define MNEMO_SEGPAYLOAD				(MNEMO_MAIN_SWAP_PAGE_ADDR + MNEMO_SEG_HEADER_SIZE)
#define MNEMO_SEGPAYLOAD_SIZE			(1024*16 - MNEMO_SEG_HEADER_SIZE)

//=============================================================================
// TYPES
//=============================================================================

// Type: MnemoSegHandler
// A single allocated physical RAM-mapper segment.
typedef struct
{
	u8 segNumber;	// Segment number (as returned by RamMapper_AllocateSeg)
	u8 mapperSlot;	// Mapper slot address the segment belongs to
} MnemoSegHandler;

// Type: MnemoLogSegHandler
// A logical segment handle: the application's view onto one 16 KB slice of
// MnemoSyne-X's virtual address space. Layout must match the offsets used by
// the ported assembly exactly - do not reorder or resize its fields.
typedef struct
{
	MnemoSegHandler segHandler;	// Filled in by MnemoSyne-X once activated
	MnemoSegHandler* pSegHandler;	// Filled in by MnemoSyne-X once activated
	void* pLogSegTableItem;		// Filled in by MnemoSyne-X once activated
	u16 logSegNumber;				// Set by the caller: which logical segment (0..MNEMO_MAX_LOGICAL_MEMORY/16K-1)
	u8 segMode;						// Set by the caller: one of MNEMO_SEGMODE_*
} MnemoLogSegHandler;

// Type: MnemoLoadSegFn / MnemoSaveSegFn
// Per-bank persistence hooks, as set through Mnemo_SetPersistence(). Called
// with A = 0 (load) or the "check active bank" flag (save); see
// "mnemosyne_persist.h" for the standard, file-backed implementation.
typedef u8 (*MnemoLoadSegFn)(void);
typedef u8 (*MnemoSaveSegFn)(u8 checkBank);

//=============================================================================
// FUNCTIONS
//=============================================================================

#if (MNEMO_PRIMARY_MAPPER_ONLY)
// Function: Mnemo_Init
// Initialize MnemoSyne-X. Claims every physical segment not already
// allocated by the application as MnemoSyne-X's managed pool - allocate any
// segment your application needs for its own private use *before* calling
// this.
//
// Return: MNEMO_SUCCESS, or MNEMO_ERROR_NOINDEXSEG if there weren't even
// enough segments free to hold the logical-segment index tables.
u8 Mnemo_Init() __SDCCCALL1;
#else
// Function: Mnemo_Init
// Initialize MnemoSyne-X. Claims every physical segment not already
// allocated by the application as MnemoSyne-X's managed pool - allocate any
// segment your application needs for its own private use *before* calling
// this.
//
// Parameters:
//   primaryMapperOnly - TRUE to only use the primary RAM mapper, FALSE to
//                        also use secondary mappers when available
//
// Return: MNEMO_SUCCESS, or MNEMO_ERROR_NOINDEXSEG if there weren't even
// enough segments free to hold the logical-segment index tables.
u8 Mnemo_Init(bool primaryMapperOnly) __SDCCCALL1;
#endif

// Function: Mnemo_Finalize
// Restore the CPU page layout MnemoSyne-X saved at Mnemo_Init() time.
// Segments themselves are left allocated (MSX-DOS reclaims them on program
// exit); call this only if you need the original layout back while your
// program keeps running.
void Mnemo_Finalize() __SDCCCALL1;

// Function: Mnemo_ActivateSeg
// Activate a logical segment: find or reclaim a physical segment for it
// (loading its saved content first, per pLogSegHandler->segMode), and update
// *pLogSegHandler so the caller can address it.
//
// Parameters:
//   pLogSegHandler - Logical segment handle; logSegNumber and segMode must
//                     be set by the caller before calling
//
// Return: MNEMO_SUCCESS/a MNEMO_WARN_* code on success, a MNEMO_ERROR_* code
// (MNEMO_IS_ERROR(code) true) on failure.
u8 Mnemo_ActivateSeg(MnemoLogSegHandler* pLogSegHandler) __SDCCCALL1;

// Function: Mnemo_ReleaseLogSeg
// Mark a logical segment's physical segment as eligible for reclaiming by a
// future Mnemo_ActivateSeg call. Does not save or evict it immediately.
//
// Parameters:
//   priority       - Keep priority (0 = first to be reclaimed .. 2 = last)
//   pLogSegHandler - Logical segment handle previously activated
u8 Mnemo_ReleaseLogSeg(u8 priority, MnemoLogSegHandler* pLogSegHandler) __SDCCCALL1;

// Function: Mnemo_ReleaseAll
// Mark every currently active logical segment as eligible for reclaiming, in
// one pass over the segment table.
//
// Parameters:
//   priority - Keep priority (0 = first to be reclaimed .. 2 = last)
void Mnemo_ReleaseAll(u8 priority) __SDCCCALL1;

// Function: Mnemo_FlushAll
// Save every released-but-not-yet-flushed READWRITE segment to persistent
// storage, then ensure the underlying file buffers are written to disk.
//
// Return: MNEMO_SUCCESS, or a MNEMO_ERROR_* code.
u8 Mnemo_FlushAll() __SDCCCALL1;

// Function: Mnemo_GetFreeSegments
// Return: Number of physical segments still available for allocation.
u16 Mnemo_GetFreeSegments() __SDCCCALL1;

// Function: Mnemo_SetPersistence
// Set the load/save hooks used for every logical segment whose logical
// segment number falls in the given bank (bank = logSegNumber's high byte).
// Every bank defaults to the standard, file-backed hooks (see
// "mnemosyne_persist.h") at Mnemo_Init() time.
//
// Parameters:
//   bank      - Bank number (0..MNEMO_INDEX_SEGMENTS*32 - 1)
//   pLoadSeg  - Load hook
//   pSaveSeg  - Save hook
void Mnemo_SetPersistence(u8 bank, MnemoLoadSegFn pLoadSeg, MnemoSaveSegFn pSaveSeg) __SDCCCALL1;

//-----------------------------------------------------------------------------
// "Dirty" fast page switching (mnemosyne_dirty.asm)
//
// BYPASSES THE BIOS. To use in a block of code:
//   1. disable interrupts
//   2. Mnemo_SaveMemoryMap()
//   3. Mnemo_DirtySwitchP0/P1/P2() at will
//   4. Mnemo_RestoreMemoryMap()
//   5. re-enable interrupts
// Do not make BIOS calls or use Mnemo_ActivateSeg/RamMapper_SetPage inside
// such a block: the BIOS (and MnemoSyne-X's own bookkeeping) will not know
// the page has been switched.
//-----------------------------------------------------------------------------

// Function: Mnemo_SaveMemoryMap
// Save the current page 0-2 segment/slot layout for a dirty-switch block.
void Mnemo_SaveMemoryMap() __SDCCCALL1;

// Function: Mnemo_RestoreMemoryMap
// Restore the page 0-2 layout saved by Mnemo_SaveMemoryMap().
void Mnemo_RestoreMemoryMap() __SDCCCALL1;

// Function: Mnemo_DirtySwitchP0/P1/P2
// Switch the segment mapped in CPU page 0/1/2 directly through the mapper
// I/O ports, without going through the BIOS. See usage note above.
//
// Parameters:
//   pSegHandler - Segment handler to switch to
void Mnemo_DirtySwitchP0(MnemoSegHandler* pSegHandler) __SDCCCALL1;
void Mnemo_DirtySwitchP1(MnemoSegHandler* pSegHandler) __SDCCCALL1;
void Mnemo_DirtySwitchP2(MnemoSegHandler* pSegHandler) __SDCCCALL1;

// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄   ▄▄   ▄▄ 
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▄▀ ██▄█ ██ ▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██   ██ █ ▀█▄▀
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  by Guillaume 'Aoineko' Blanchard under CC BY-SA license
//─────────────────────────────────────────────────────────────────────────────
// Save slots in the Yamanooto cartridge's flash memory
//
// Need yamanooto_flash module.
//
// Uses two 64 KB flash sectors, outside the ROM image. Each save is added after the
// previous ones, in a fixed size record. When the sector is full, the last save of each
// slot is copied to the other sector. So, a power failure at any time never loses the
// previous save, and the slow erases are almost always done by YamaSave_Initialize().
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"
#include "device/yamanooto_flash.h"

//=============================================================================
// OPTIONS VALIDATION
//=============================================================================

// YAMA_SAVE_SEGMENT
#ifndef YAMA_SAVE_SEGMENT
	#warning YAMA_SAVE_SEGMENT is not defined in "msxgl_config.h"! Default value will be used: 0x3F0
	#define YAMA_SAVE_SEGMENT			0x3F0
#endif
#if ((YAMA_SAVE_SEGMENT & 7) || (YAMA_SAVE_SEGMENT < 8) || (YAMA_SAVE_SEGMENT > 0x3F0))
	#error YAMA_SAVE_SEGMENT must be a multiple of 8 from 8 to 0x3F0!
#endif

// YAMA_SAVE_SLOTS
#ifndef YAMA_SAVE_SLOTS
	#warning YAMA_SAVE_SLOTS is not defined in "msxgl_config.h"! Default value will be used: 4
	#define YAMA_SAVE_SLOTS				4
#endif

// YAMA_SAVE_SIZE
#ifndef YAMA_SAVE_SIZE
	#warning YAMA_SAVE_SIZE is not defined in "msxgl_config.h"! Default value will be used: 120
	#define YAMA_SAVE_SIZE				120
#endif

// YAMA_SAVE_USE_SIGNATURE
#if (defined(APPSIGN))
	#ifndef YAMA_SAVE_USE_SIGNATURE
		#warning YAMA_SAVE_USE_SIGNATURE is not defined in "msxgl_config.h"! Default value will be used: TRUE
		#define YAMA_SAVE_USE_SIGNATURE	TRUE
	#endif
#else
	#if (YAMA_SAVE_USE_SIGNATURE)
		#warning YAMA_SAVE_USE_SIGNATURE need the AppSignature option in "project_config.js"! It will be disable
		#undef  YAMA_SAVE_USE_SIGNATURE
		#define YAMA_SAVE_USE_SIGNATURE	FALSE
	#endif
#endif

//=============================================================================
// DEFINES
//=============================================================================

// Size of a record: the smallest power of 2 with room for the data and a 8 bytes header
#define YAMA_SAVE_HEADER				8
#if (YAMA_SAVE_SIZE + YAMA_SAVE_HEADER <= 64)
	#define YAMA_SAVE_RECORD			64
#elif (YAMA_SAVE_SIZE + YAMA_SAVE_HEADER <= 128)
	#define YAMA_SAVE_RECORD			128
#elif (YAMA_SAVE_SIZE + YAMA_SAVE_HEADER <= 256)
	#define YAMA_SAVE_RECORD			256
#elif (YAMA_SAVE_SIZE + YAMA_SAVE_HEADER <= 512)
	#define YAMA_SAVE_RECORD			512
#elif (YAMA_SAVE_SIZE + YAMA_SAVE_HEADER <= 1024)
	#define YAMA_SAVE_RECORD			1024
#elif (YAMA_SAVE_SIZE + YAMA_SAVE_HEADER <= 2048)
	#define YAMA_SAVE_RECORD			2048
#elif (YAMA_SAVE_SIZE + YAMA_SAVE_HEADER <= 4096)
	#define YAMA_SAVE_RECORD			4096
#else
	#error YAMA_SAVE_SIZE is too big (maximum: 4088)!
#endif

#define YAMA_SAVE_PER_SEGMENT			(YAMA_FLASH_SEGMENT_SIZE / YAMA_SAVE_RECORD)
#define YAMA_SAVE_RECORDS				(YAMA_SAVE_PER_SEGMENT * YAMA_FLASH_SECTOR_SEGMENTS) // Records in a sector. The first one is the sector's header

#if (YAMA_SAVE_SLOTS > YAMA_SAVE_RECORDS / 2)
	#error Too many YAMA_SAVE_SLOTS for this YAMA_SAVE_SIZE!
#endif

// Result of YamaSave_Check()
enum YAMA_SAVE_CHECK
{
	YAMA_SAVE_EMPTY = 0,				// No save in this slot
	YAMA_SAVE_VALID,					// Valid save
	YAMA_SAVE_CORRUPTED,				// The data don't match their checksum
};

//=============================================================================
// FUNCTIONS
//=============================================================================

// Function: YamaSave_Initialize
// Detect the flash and find the saves. The first time, format the saves area.
// It can take several seconds, mostly with interrupts disabled: call it when the program starts.
// Data saved with another application signature or another YAMA_SAVE_SIZE's record size are erased.
//
// Return:
//   FALSE if saves can't be used with this cartridge
bool YamaSave_Initialize();

// Function: YamaSave_Write
// Write a save. If it fails, or in case of power failure, the previous save of the slot is kept.
//
// Parameters:
//   slot - Slot number (0 to YAMA_SAVE_SLOTS-1)
//   data - Source address. Can be in ROM
//   size - Number of bytes (1 to YAMA_SAVE_SIZE)
//
// Return:
//   FALSE if the write failed
bool YamaSave_Write(u8 slot, const void* data, u16 size);

// Function: YamaSave_Read
// Read a save.
//
// Parameters:
//   slot - Slot number (0 to YAMA_SAVE_SLOTS-1)
//   data - Destination address in RAM
//   size - Number of bytes. Can be smaller than the save's size
//
// Return:
//   FALSE if there is no valid save of at least this size (the destination is not modified)
bool YamaSave_Read(u8 slot, void* data, u16 size);

// Function: YamaSave_Check
// Get the state of a slot.
//
// Parameters:
//   slot - Slot number (0 to YAMA_SAVE_SLOTS-1)
//
// Return:
//   YAMA_SAVE_EMPTY, YAMA_SAVE_VALID or YAMA_SAVE_CORRUPTED
u8 YamaSave_Check(u8 slot);

// Function: YamaSave_GetSize
// Get the size of a save.
//
// Parameters:
//   slot - Slot number (0 to YAMA_SAVE_SLOTS-1)
//
// Return:
//   Number of bytes, or 0 if the slot is empty
u16 YamaSave_GetSize(u8 slot);

// Function: YamaSave_Delete
// Delete a save.
//
// Parameters:
//   slot - Slot number (0 to YAMA_SAVE_SLOTS-1)
//
// Return:
//   FALSE if the write failed
bool YamaSave_Delete(u8 slot);

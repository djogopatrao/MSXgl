// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄   ▄▄   ▄▄ 
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▄▀ ██▄█ ██ ▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██   ██ █ ▀█▄▀
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  by Guillaume 'Aoineko' Blanchard under CC BY-SA license
//─────────────────────────────────────────────────────────────────────────────
// Yamanooto cartridge's flash memory handler
//
// The Yamanooto holds a 8 MB S29GL064N flash chip. The program can write to the
// part of it which isn't used by the ROM image. Also works with openMSX and with
// the cartridges that emulate the Yamanooto (e.g. PicoVerse 2350).
//
// Need the ROM_YAMANOOTO target. The flash is accessed through bank 3 by a routine
// which runs from RAM with interrupts disabled, so the program can be in any bank.
// The current segment of bank 3 is restored. The stack must be in page 3.
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"
#include "system.h"
#include "rom_mapper.h"

//=============================================================================
// OPTIONS VALIDATION
//=============================================================================

#if (!IS_ROM_MAPPER(ROM_YAMANOOTO))
	#error yamanooto_flash module needs the ROM_YAMANOOTO target!
#endif

// YAMA_FLASH_USER_BUFFER
#ifndef YAMA_FLASH_USER_BUFFER
	#warning YAMA_FLASH_USER_BUFFER is not defined in "msxgl_config.h"! Default value will be used: FALSE
	#define YAMA_FLASH_USER_BUFFER		FALSE
#endif

// YAMA_FLASH_USE_SLOT
#ifndef YAMA_FLASH_USE_SLOT
	#warning YAMA_FLASH_USE_SLOT is not defined in "msxgl_config.h"! Default value will be used: FALSE
	#define YAMA_FLASH_USE_SLOT			FALSE
#endif

//=============================================================================
// DEFINES
//=============================================================================

#define YAMA_FLASH_SEGMENTS			0x400	// Number of 8 KB segments in the flash
#define YAMA_FLASH_SEGMENT_SIZE		0x2000
#define YAMA_FLASH_SECTOR_SEGMENTS	8		// Number of segments in a 64 KB sector (except the first 8 segments: one sector each)

// Size of the RAM buffer needed to run the flash routine
#define YAMA_FLASH_BUFFER_SIZE		256

//=============================================================================
// FUNCTIONS
//=============================================================================

#if (YAMA_FLASH_USER_BUFFER)
extern u8* g_YamaFlash_Buffer;

// Function: YamaFlash_SetBuffer
// Set the RAM buffer used to run the flash routine. Must be called before any other function.
// The content of the buffer is overwritten by all the YamaFlash and YamaSave functions, and can
// be used for something else between the calls.
//
// Parameters:
//   buffer - Address of a YAMA_FLASH_BUFFER_SIZE bytes buffer in page 3 (C000h-FFFFh)
inline void YamaFlash_SetBuffer(void* buffer) { g_YamaFlash_Buffer = (u8*)buffer; }
#endif

#if (YAMA_FLASH_USE_SLOT)
extern u8 g_YamaFlash_Slot;

// Function: YamaFlash_SetSlot
// Set the cartridge's primary slot. It's selected in pages 1 and 2 while the flash is accessed,
// for programs which run from a copy in RAM. Expanded slots are not supported.
// Must be called before any other function.
//
// Parameters:
//   slot - Primary slot number (0-3)
void YamaFlash_SetSlot(u8 slot);
#endif

// Function: YamaFlash_Initialize
// Detect the flash memory. Must be called before the other functions.
//
// Return:
//   FALSE if there is no writable flash
bool YamaFlash_Initialize();

// Function: YamaFlash_Read
// Read data from the flash. Interrupts are disabled for each block of up to 256 bytes.
//
// Parameters:
//   segment - Segment number (0-1023)
//   offset - Offset in the segment (0-8191). The data can continue in the next segments
//   data - Destination address in RAM, in page 3
//   size - Number of bytes to read
void YamaFlash_Read(u16 segment, u16 offset, void* data, u16 size);

// Function: YamaFlash_Write
// Write data to the flash. The destination must have been erased: writing can only change bits
// from 1 to 0. Interrupts are disabled for less than 2 ms for each block of up to 32 bytes.
//
// Parameters:
//   segment - Segment number (0-1023)
//   offset - Offset in the segment (0-8191). The data can continue in the next segments
//   data - Source address. Can be in ROM
//   size - Number of bytes to write
//
// Return:
//   FALSE if the write failed. All the bytes are read back and compared
bool YamaFlash_Write(u16 segment, u16 offset, const void* data, u16 size);

// Function: YamaFlash_EraseSector
// Set all the bytes of a sector to FFh. Interrupts are disabled all along: about 0.5 second, and up
// to 3.5 seconds, with the real chip.
//
// Parameters:
//   segment - Any segment of the sector (sectors are 8 segments long, except for the segments 0 to 7)
//
// Return:
//   FALSE if the erase failed
bool YamaFlash_EraseSector(u16 segment);

// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄   ▄▄   ▄▄ 
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▄▀ ██▄█ ██ ▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██   ██ █ ▀█▄▀
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  by Guillaume 'Aoineko' Blanchard under CC BY-SA license
//─────────────────────────────────────────────────────────────────────────────
// Yamanooto cartridge's flash memory handler
//─────────────────────────────────────────────────────────────────────────────
#include "yamanooto_flash.h"
#include "memory.h"

//=============================================================================
// DEFINES
//=============================================================================

#define FLASH_WINDOW				0xA000	// Bank 3
#define FLASH_BLOCK					32		// Size of the chip's write buffer
#define FLASH_READ_MAX				256		// Bytes read each time with interrupts disabled

#define FLASH_OP_IDENTIFY			0
#define FLASH_OP_WRITE				1
#define FLASH_OP_ERASE				2
#define FLASH_OP_READ				3

// S29GL064N's identifiers, at addresses 0 and 2 in autoselect mode
#define FLASH_MANUFACTURER			0x01
#define FLASH_DEVICE				0x7E

//=============================================================================
// MEMORY DATA
//=============================================================================

// Parameters of the RAM routine
u8  g_YamaFlash_Op;
u16 g_YamaFlash_Size;					// Number of bytes to read
u16 g_YamaFlash_Segment;
u16 g_YamaFlash_Address;				// In the bank 3's window
u8* g_YamaFlash_Data;					// In page 3
u8  g_YamaFlash_Result[2];				// [0] 0 if success, or the identifiers

#if (YAMA_FLASH_USER_BUFFER)
u8* g_YamaFlash_Buffer;
#else
u8  g_YamaFlash_Buffer[YAMA_FLASH_BUFFER_SIZE];
#endif

#if (YAMA_FLASH_USE_SLOT)
u8  g_YamaFlash_Slot;					// Slot number in bits 2-3 and 4-5
#endif

//=============================================================================
// FUNCTIONS
//=============================================================================

extern const u8 g_YamaFlash_Code[];
extern const u8 g_YamaFlash_CodeEnd[];

//-----------------------------------------------------------------------------
// Routine copied to RAM: while the chip is busy, any read in the cartridge returns
// its status instead of the ROM content. Only uses relative jumps.
void YamaFlash_Code() __NAKED
{
	__asm
_g_YamaFlash_Code::
	; Save the interrupt state and disable them. P/V can wrongly be 0 if an interrupt
	; is accepted during LD A,I (NMOS Z80), so it is read twice.
		ld		a, i
		push	af
		pop		bc
		ld		a, i
		push	af
		pop		de
		di
		ld		a, c
		or		a, e
		and		a, #4
		push	af						; NZ: enabled
#if (YAMA_FLASH_USE_SLOT)
	; Select the cartridge in pages 1 and 2
		in		a, (0xA8)
		push	af
		and		a, #0xC3
		ld		hl, #_g_YamaFlash_Slot
		or		a, (hl)
		out		(0xA8), a
#endif
	; Select the segment in bank 3 (OFFR holds the bits 8-9 of the segment)
		ld		a, #0x01				; REGEN
		ld		(0x7FFF), a
		ld		hl, (_g_YamaFlash_Segment)
		ld		a, h
		rrca
		rrca
		and		a, #0xC0
		ld		(0x7FFE), a
		ld		a, l
		ld		(0xB000), a
		xor		a, a
		ld		(0x7FFE), a
		ld		de, (_g_YamaFlash_Address)
		ld		a, (_g_YamaFlash_Op)
		cp		a, #FLASH_OP_READ
		jr		z, 00040$
		ld		a, #0x11				; REGEN + WREN: writes go to the flash
		ld		(0x7FFF), a
	; All the commands start with the same sequence
		ld		a, #0xAA
		ld		(0x4AAA), a
		ld		a, #0x55
		ld		(0x4555), a
		ld		a, (_g_YamaFlash_Op)
		dec		a
		jr		z, 00010$
		dec		a
		jr		z, 00020$
	; Identify
		ld		a, #0x90
		ld		(0x4AAA), a
		ld		a, (0x4000)
		ld		(_g_YamaFlash_Result), a
		ld		a, (0x4002)
		ld		(_g_YamaFlash_Result + 1), a
		jr		00080$
	; Read
00040$:
		ld		hl, (_g_YamaFlash_Data)
		ex		de, hl
		ld		bc, (_g_YamaFlash_Size)
		ldir
		jr		00080$
	; Write a block
00010$:
		ld		a, #0x25
		ld		(de), a
		ld		bc, #FLASH_BLOCK
		ld		a, #FLASH_BLOCK - 1
		ld		(de), a
		ld		hl, (_g_YamaFlash_Data)
		ldir
		dec		hl
		dec		de
		ld		b, (hl)					; Value to be read at the end
		ld		a, #0x29
		ld		(de), a
		ld		c, #1
		jr		00030$
	; Erase a sector
00020$:
		ld		a, #0x80
		ld		(0x4AAA), a
		ld		a, #0xAA
		ld		(0x4AAA), a
		ld		a, #0x55
		ld		(0x4555), a
		ld		a, #0x30
		ld		(de), a
		ld		b, #0xFF
		ld		c, #32
	; Wait until the expected value can be read (bit 7 is inverted while the chip is busy)
00030$:
		ld		hl, #0
00031$:
		ld		a, (de)
		cp		a, b
		jr		z, 00070$
		dec		hl
		ld		a, h
		or		a, l
		jr		nz, 00031$
		dec		c
		jr		nz, 00031$
		ld		a, #1
		jr		00071$
00070$:
		xor		a, a
00071$:
		ld		(_g_YamaFlash_Result), a
	; Back to read mode. After a failed write, the full sequence is needed.
	; Without WREN (read), it writes to addresses which are not mapper registers
00080$:
		ld		a, #0xAA
		ld		(0x4AAA), a
		ld		a, #0x55
		ld		(0x4555), a
		ld		a, #0xF0
		ld		(0x4AAA), a
	; Restore bank 3
		ld		a, #0x01
		ld		(0x7FFF), a
		ld		hl, (_g_Bank0Segment + 6)
		ld		a, h
		rrca
		rrca
		and		a, #0xC0
		ld		(0x7FFE), a
		ld		a, l
		ld		(0xB000), a
		xor		a, a
		ld		(0x7FFE), a
#if (YAMA_FLASH_USE_SLOT)
		pop		af
		out		(0xA8), a
#endif
		pop		af
		ret		z
		ei
		ret
_g_YamaFlash_CodeEnd::
	__endasm;
}

//-----------------------------------------------------------------------------
// Copy the routine to RAM
void YamaFlash_Prepare()
{
	Mem_Copy(g_YamaFlash_Code, g_YamaFlash_Buffer, (u16)g_YamaFlash_CodeEnd - (u16)g_YamaFlash_Code);
}

//-----------------------------------------------------------------------------
// Call the routine in RAM
inline void YamaFlash_Run() { ((void (*)())(u16)g_YamaFlash_Buffer)(); }

// The user's buffer can be used for something else between two calls
#if (YAMA_FLASH_USER_BUFFER)
	#define FLASH_PREPARE()			YamaFlash_Prepare()
#else
	#define FLASH_PREPARE()
#endif

#if (YAMA_FLASH_USE_SLOT)
//-----------------------------------------------------------------------------
// Set the cartridge's primary slot
void YamaFlash_SetSlot(u8 slot)
{
	slot <<= 2;
	g_YamaFlash_Slot = slot | (u8)(slot << 2);
}
#endif

//-----------------------------------------------------------------------------
// Detect the flash memory
bool YamaFlash_Initialize()
{
	YamaFlash_Prepare();
	g_YamaFlash_Op = FLASH_OP_IDENTIFY;
	g_YamaFlash_Segment = 0;
	YamaFlash_Run();
	return (g_YamaFlash_Result[0] == FLASH_MANUFACTURER) && (g_YamaFlash_Result[1] == FLASH_DEVICE);
}

//-----------------------------------------------------------------------------
// Read data from the flash
void YamaFlash_Read(u16 segment, u16 offset, void* data, u16 size)
{
	u8* dest = (u8*)data;
	FLASH_PREPARE();
	g_YamaFlash_Op = FLASH_OP_READ;
	while (size)
	{
		u16 count = YAMA_FLASH_SEGMENT_SIZE - offset;
		if (count > FLASH_READ_MAX)
			count = FLASH_READ_MAX;
		if (count > size)
			count = size;
		g_YamaFlash_Segment = segment;
		g_YamaFlash_Address = FLASH_WINDOW + offset;
		g_YamaFlash_Data = dest;
		g_YamaFlash_Size = count;
		YamaFlash_Run();
		dest += count;
		size -= count;
		offset += count;
		if (offset == YAMA_FLASH_SEGMENT_SIZE)
		{
			offset = 0;
			segment++;
		}
	}
}

//-----------------------------------------------------------------------------
// Write data to the flash
bool YamaFlash_Write(u16 segment, u16 offset, const void* data, u16 size)
{
	u8 block[FLASH_BLOCK];
	const u8* src = (const u8*)data;
	while (size)
	{
		// Always send a full aligned block: some firmwares of the PicoVerse 2350 cartridge don't
		// handle the partial ones. The other bytes are written with their current value, because
		// the chip can report an error when writing FFh to a programmed byte
		u8 first = (u8)offset & (FLASH_BLOCK - 1);
		u8 count = FLASH_BLOCK - first;
		if (count > size)
			count = (u8)size;
		offset -= first;
		YamaFlash_Read(segment, offset, block, FLASH_BLOCK);
		Mem_Copy(src, block + first, count);
		g_YamaFlash_Op = FLASH_OP_WRITE;
		g_YamaFlash_Segment = segment;
		g_YamaFlash_Address = FLASH_WINDOW + offset;
		g_YamaFlash_Data = block;
		YamaFlash_Run();
		if (g_YamaFlash_Result[0])
			return FALSE;
		// Check all the bytes
		YamaFlash_Read(segment, offset + first, block, count);
		for (u8 i = 0; i < count; ++i)
			if (block[i] != *src++)
				return FALSE;
		size -= count;
		offset += FLASH_BLOCK;
		if (offset == YAMA_FLASH_SEGMENT_SIZE)
		{
			offset = 0;
			segment++;
		}
	}
	return TRUE;
}

//-----------------------------------------------------------------------------
// Erase a sector
bool YamaFlash_EraseSector(u16 segment)
{
	FLASH_PREPARE();
	g_YamaFlash_Op = FLASH_OP_ERASE;
	g_YamaFlash_Segment = segment;
	g_YamaFlash_Address = FLASH_WINDOW;
	YamaFlash_Run();
	return !g_YamaFlash_Result[0];
}

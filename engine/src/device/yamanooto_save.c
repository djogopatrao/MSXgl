// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄   ▄▄   ▄▄ 
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▄▀ ██▄█ ██ ▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██   ██ █ ▀█▄▀
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  by Guillaume 'Aoineko' Blanchard under CC BY-SA license
//─────────────────────────────────────────────────────────────────────────────
// Save slots in the Yamanooto cartridge's flash memory
//─────────────────────────────────────────────────────────────────────────────
#include "yamanooto_save.h"
#include "memory.h"

//=============================================================================
// DEFINES
//=============================================================================

#define SAVE_NONE					0xFF
#define SAVE_CHUNK					32
#define SAVE_CLEAN_OFFSET			31		// Mark written after a complete erase
#define SAVE_CLEAN_MARK				0x43

// Compact at initialization when less than 1/8 of the records are free
#define SAVE_LOW					(YAMA_SAVE_RECORDS - YAMA_SAVE_RECORDS / 8)

// Sector's header, in the first record. The sector is used only once it's written
struct YamaSave_Sector
{
	u8  Magic[4];
	u32 Signature;
	u8  Generation;
	u8  Format;						// Record size / 64
	u8  Sum[2];
};

// Record's header. Written first, but for Commit
struct YamaSave_Record
{
	u8  Slot;
	u8  Commit;						// 0 once the data are written and checked
	u16 Size;						// 0 for a deleted save
	u8  Sum[2];
	u8  Unused[2];
};

typedef char YamaSave_CheckHeader[sizeof(struct YamaSave_Record) == YAMA_SAVE_HEADER ? 1 : -1];

//=============================================================================
// READ-ONLY DATA
//=============================================================================

const u8 g_YamaSave_Magic[4] = { 'Y', 'S', 'V', '1' };

#if (YAMA_SAVE_USE_SIGNATURE)
extern const u32 g_AppSignature;
#endif

//=============================================================================
// MEMORY DATA
//=============================================================================

u8  g_YamaSave_Sector = SAVE_NONE;		// Sector in use (0-1)
u8  g_YamaSave_Generation;
u16 g_YamaSave_Next;					// First free record
u16 g_YamaSave_Latest[YAMA_SAVE_SLOTS];	// Last record of each slot (0: none)

//=============================================================================
// FUNCTIONS
//=============================================================================

//-----------------------------------------------------------------------------
// Get the segment of a record
u16 YamaSave_GetSegment(u8 sector, u16 index)
{
	return YAMA_SAVE_SEGMENT + sector * YAMA_FLASH_SECTOR_SEGMENTS + index / YAMA_SAVE_PER_SEGMENT;
}

//-----------------------------------------------------------------------------
// Get the offset of a record in its segment
u16 YamaSave_GetOffset(u16 index)
{
	return (index % YAMA_SAVE_PER_SEGMENT) * YAMA_SAVE_RECORD;
}

//-----------------------------------------------------------------------------
// Add bytes to a checksum
void YamaSave_AddSum(u8* sum, const u8* data, u16 size)
{
	u8 a = sum[0];
	u8 b = sum[1];
	while (size--)
	{
		a += *data++;
		b += a;
	}
	sum[0] = a;
	sum[1] = b;
}

//-----------------------------------------------------------------------------
// Initialize a record's checksum with its slot and size
void YamaSave_StartSum(u8* sum, u8 slot, u16 size)
{
	sum[0] = 0x5A ^ slot;
	sum[1] = 0xA5;
	YamaSave_AddSum(sum, (const u8*)&size, 2);
}

//-----------------------------------------------------------------------------
// Check the data of a record
bool YamaSave_IsValid(u8 sector, u16 index, const struct YamaSave_Record* record)
{
	u8 buffer[SAVE_CHUNK];
	u8 sum[2];
	u16 left = record->Size;
	if (left > YAMA_SAVE_RECORD - YAMA_SAVE_HEADER)
		return FALSE;
	u16 segment = YamaSave_GetSegment(sector, index);
	u16 offset = YamaSave_GetOffset(index) + YAMA_SAVE_HEADER;
	YamaSave_StartSum(sum, record->Slot, left);
	while (left)
	{
		u8 count = (left < SAVE_CHUNK) ? (u8)left : SAVE_CHUNK;
		YamaFlash_Read(segment, offset, buffer, count);
		YamaSave_AddSum(sum, buffer, count);
		offset += count;
		left -= count;
	}
	return (sum[0] == record->Sum[0]) && (sum[1] == record->Sum[1]);
}

//-----------------------------------------------------------------------------
// Check a record and mark it as complete
bool YamaSave_Commit(u8 sector, u16 index, const struct YamaSave_Record* record)
{
	const u8 commit = 0;
	return YamaSave_IsValid(sector, index, record) &&
	       YamaFlash_Write(YamaSave_GetSegment(sector, index), YamaSave_GetOffset(index) + 1, &commit, 1);
}

//-----------------------------------------------------------------------------
// Set the checksum of a sector's header
void YamaSave_SumSector(const struct YamaSave_Sector* header, u8* sum)
{
	sum[0] = 0x5A;
	sum[1] = 0xA5;
	YamaSave_AddSum(sum, (const u8*)header, sizeof(struct YamaSave_Sector) - 2);
}

//-----------------------------------------------------------------------------
// Set the header of a sector, which makes it the one in use
bool YamaSave_StartSector(u8 sector, u8 generation)
{
	struct YamaSave_Sector header;
	Mem_Copy(g_YamaSave_Magic, header.Magic, 4);
#if (YAMA_SAVE_USE_SIGNATURE)
	header.Signature = g_AppSignature;
#else
	header.Signature = 0;
#endif
	header.Generation = generation;
	header.Format = YAMA_SAVE_RECORD / 64;
	YamaSave_SumSector(&header, header.Sum);
	return YamaFlash_Write(YamaSave_GetSegment(sector, 0), 0, &header, sizeof(header));
}

//-----------------------------------------------------------------------------
// Check if a sector has saves of this application
bool YamaSave_IsSector(u8 sector, u8* generation)
{
	struct YamaSave_Sector header;
	u8 sum[2];
	YamaFlash_Read(YamaSave_GetSegment(sector, 0), 0, &header, sizeof(header));
	*generation = header.Generation;
	for (u8 i = 0; i < 4; ++i)
		if (header.Magic[i] != g_YamaSave_Magic[i])
			return FALSE;
	YamaSave_SumSector(&header, sum);
	if ((sum[0] != header.Sum[0]) || (sum[1] != header.Sum[1]))
		return FALSE;
#if (YAMA_SAVE_USE_SIGNATURE)
	if (header.Signature != g_AppSignature)
		return FALSE;
#endif
	return header.Format == YAMA_SAVE_RECORD / 64;
}

//-----------------------------------------------------------------------------
// Check if all the bytes are in erased state
bool YamaSave_IsBlank(const u8* data, u8 size)
{
	while (size--)
		if (*data++ != 0xFF)
			return FALSE;
	return TRUE;
}

//-----------------------------------------------------------------------------
// Erase a sector, unless it's ready to be used
bool YamaSave_Clean(u8 sector)
{
	const u8 mark = SAVE_CLEAN_MARK;
	u8 header[SAVE_CHUNK];
	u16 segment = YamaSave_GetSegment(sector, 0);
	// Unlike a blank sector, a marked one can't come from an interrupted erase
	YamaFlash_Read(segment, 0, header, SAVE_CHUNK);
	if ((header[SAVE_CLEAN_OFFSET] == SAVE_CLEAN_MARK) && YamaSave_IsBlank(header, SAVE_CLEAN_OFFSET))
	{
		// Records are written in order: check the first one
		YamaFlash_Read(YamaSave_GetSegment(sector, 1), YamaSave_GetOffset(1), header, YAMA_SAVE_HEADER);
		if (YamaSave_IsBlank(header, YAMA_SAVE_HEADER))
			return TRUE;
	}
	return YamaFlash_EraseSector(segment) && YamaFlash_Write(segment, SAVE_CLEAN_OFFSET, &mark, 1);
}

//-----------------------------------------------------------------------------
// Copy a record from the sector in use to the other one
bool YamaSave_CopyRecord(u16 from, u8 sector, u16 to, struct YamaSave_Record* record)
{
	u8 buffer[SAVE_CHUNK];
	u16 fromSegment = YamaSave_GetSegment(g_YamaSave_Sector, from);
	u16 fromOffset = YamaSave_GetOffset(from) + YAMA_SAVE_HEADER;
	u16 toSegment = YamaSave_GetSegment(sector, to);
	u16 toOffset = YamaSave_GetOffset(to);
	u16 left = record->Size;
	record->Commit = 0xFF;
	if (!YamaFlash_Write(toSegment, toOffset, record, YAMA_SAVE_HEADER))
		return FALSE;
	toOffset += YAMA_SAVE_HEADER;
	while (left)
	{
		u8 count = (left < SAVE_CHUNK) ? (u8)left : SAVE_CHUNK;
		YamaFlash_Read(fromSegment, fromOffset, buffer, count);
		if (!YamaFlash_Write(toSegment, toOffset, buffer, count))
			return FALSE;
		fromOffset += count;
		toOffset += count;
		left -= count;
	}
	return YamaSave_Commit(sector, to, record);
}

//-----------------------------------------------------------------------------
// Get the header of the last record of a slot
bool YamaSave_GetRecord(u8 slot, struct YamaSave_Record* record)
{
	if ((g_YamaSave_Sector == SAVE_NONE) || (slot >= YAMA_SAVE_SLOTS))
		return FALSE;
	u16 index = g_YamaSave_Latest[slot];
	if (!index)
		return FALSE;
	YamaFlash_Read(YamaSave_GetSegment(g_YamaSave_Sector, index), YamaSave_GetOffset(index), record, YAMA_SAVE_HEADER);
	return record->Size != 0;
}

//-----------------------------------------------------------------------------
// Find the saves in the sector in use
void YamaSave_Scan()
{
	struct YamaSave_Record record;
	for (u8 i = 0; i < YAMA_SAVE_SLOTS; ++i)
		g_YamaSave_Latest[i] = 0;
	u16 index = 1;
	for (; index < YAMA_SAVE_RECORDS; ++index)
	{
		YamaFlash_Read(YamaSave_GetSegment(g_YamaSave_Sector, index), YamaSave_GetOffset(index), &record, YAMA_SAVE_HEADER);
		if (YamaSave_IsBlank((const u8*)&record, YAMA_SAVE_HEADER))
			break;
		if ((record.Commit == 0) && (record.Slot < YAMA_SAVE_SLOTS))
			g_YamaSave_Latest[record.Slot] = index;
	}
	g_YamaSave_Next = index;
}

//-----------------------------------------------------------------------------
// Copy the last save of each slot to the other sector, and use it
bool YamaSave_Compact()
{
	struct YamaSave_Record record;
	u8 sector = g_YamaSave_Sector ^ 1;
	u16 next = 1;
	if (!YamaSave_Clean(sector))
		return FALSE;
	for (u8 slot = 0; slot < YAMA_SAVE_SLOTS; ++slot)
	{
		u16 index = g_YamaSave_Latest[slot];
		if (!YamaSave_GetRecord(slot, &record) || !YamaSave_IsValid(g_YamaSave_Sector, index, &record))
			continue;
		if (!YamaSave_CopyRecord(index, sector, next, &record))
			return FALSE;
		next++;
	}
	if (!YamaSave_StartSector(sector, g_YamaSave_Generation + 1))
		return FALSE;
	g_YamaSave_Sector = sector;
	g_YamaSave_Generation++;
	YamaSave_Scan();
	return TRUE;
}

//-----------------------------------------------------------------------------
// Detect the flash and find the saves
bool YamaSave_Initialize()
{
	u8 generation[2];
	g_YamaSave_Sector = SAVE_NONE;
	if (!YamaFlash_Initialize())
		return FALSE;
	bool first = YamaSave_IsSector(0, &generation[0]);
	bool second = YamaSave_IsSector(1, &generation[1]);
	u8 sector = 0;
	if (first || second)
	{
		// With both (the old one has not been erased yet), use the newest
		if (!first || (second && ((i8)(generation[1] - generation[0]) > 0)))
			sector = 1;
	}
	else
	{
		if (!YamaSave_Clean(0) || !YamaSave_StartSector(0, 0))
			return FALSE;
		generation[0] = 0;
	}
	g_YamaSave_Sector = sector;
	g_YamaSave_Generation = generation[sector];
	YamaSave_Scan();
	// Do the slow operations now, rather than when saving
	if (((g_YamaSave_Next > SAVE_LOW) && !YamaSave_Compact()) || !YamaSave_Clean(g_YamaSave_Sector ^ 1))
	{
		g_YamaSave_Sector = SAVE_NONE;
		return FALSE;
	}
	return TRUE;
}

//-----------------------------------------------------------------------------
// Add a record
bool YamaSave_AddRecord(u8 slot, const void* data, u16 size)
{
	struct YamaSave_Record record;
	if ((g_YamaSave_Sector == SAVE_NONE) || (slot >= YAMA_SAVE_SLOTS) || (size > YAMA_SAVE_SIZE))
		return FALSE;
	if ((g_YamaSave_Next == YAMA_SAVE_RECORDS) && !YamaSave_Compact())
		return FALSE;
	u16 index = g_YamaSave_Next++;
	u16 segment = YamaSave_GetSegment(g_YamaSave_Sector, index);
	u16 offset = YamaSave_GetOffset(index);
	Mem_Set(0xFF, &record, sizeof(record));
	record.Slot = slot;
	record.Size = size;
	YamaSave_StartSum(record.Sum, slot, size);
	YamaSave_AddSum(record.Sum, (const u8*)data, size);
	if (!YamaFlash_Write(segment, offset, &record, YAMA_SAVE_HEADER) ||
	    !YamaFlash_Write(segment, offset + YAMA_SAVE_HEADER, data, size) ||
	    !YamaSave_Commit(g_YamaSave_Sector, index, &record))
	{
		// If nothing was written, this record must be used again: the search of the saves ends at the first blank one
		YamaSave_Scan();
		return FALSE;
	}
	g_YamaSave_Latest[slot] = index;
	return TRUE;
}

//-----------------------------------------------------------------------------
// Write a save
bool YamaSave_Write(u8 slot, const void* data, u16 size)
{
	return size && YamaSave_AddRecord(slot, data, size);
}

//-----------------------------------------------------------------------------
// Delete a save
bool YamaSave_Delete(u8 slot)
{
	return YamaSave_AddRecord(slot, NULL, 0);
}

//-----------------------------------------------------------------------------
// Get the state of a slot
u8 YamaSave_Check(u8 slot)
{
	struct YamaSave_Record record;
	if (!YamaSave_GetRecord(slot, &record))
		return YAMA_SAVE_EMPTY;
	return YamaSave_IsValid(g_YamaSave_Sector, g_YamaSave_Latest[slot], &record) ? YAMA_SAVE_VALID : YAMA_SAVE_CORRUPTED;
}

//-----------------------------------------------------------------------------
// Get the size of a save
u16 YamaSave_GetSize(u8 slot)
{
	struct YamaSave_Record record;
	return YamaSave_GetRecord(slot, &record) ? record.Size : 0;
}

//-----------------------------------------------------------------------------
// Read a save
bool YamaSave_Read(u8 slot, void* data, u16 size)
{
	struct YamaSave_Record record;
	if (!YamaSave_GetRecord(slot, &record) || (size > record.Size))
		return FALSE;
	u16 index = g_YamaSave_Latest[slot];
	if (!YamaSave_IsValid(g_YamaSave_Sector, index, &record))
		return FALSE;
	YamaFlash_Read(YamaSave_GetSegment(g_YamaSave_Sector, index), YamaSave_GetOffset(index) + YAMA_SAVE_HEADER, data, size);
	return TRUE;
}

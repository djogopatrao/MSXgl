// s_dosbank sample - code bank 1 (page 1, linked at 1:4000h)
#pragma codeseg BANK1
#pragma constseg BANK1
#include "s_dosbank.h"

static const u8 c_Tag[4] = { 'B', 'K', '1', '!' };

u16 B1_Empty(void) __banked { return 0; }

// resident -> B1_Chain -> B2_Mid -> B1_Leaf
i32 B1_Chain(u8 a, u16 b, i32 c) __banked
{
	return B2_Mid(a, b, c) + c_Tag[0];
}

i32 B1_Leaf(u8 a, u16 b, i32 c) __banked
{
	return c + (i32)a * b + c_Tag[2];
}

u16 B1_Value(u16 k) __banked
{
	return k ^ 0xB1B1 ^ c_Tag[3];
}

// DOS read from inside the bank; the file name is a constant of this bank
u16 B1_ReadFile(void) __banked
{
	u16 n = ReadFile("S_DOSBAN.BNK", g_FileBuf, 256);
	if (c_Tag[0] != 'B' || c_Tag[1] != 'K' || c_Tag[2] != '1')
		return 0xFFFF;
	return n;
}

// 4 x 32 KB of the bank file in 256-byte reads (the DOS swaps page 1 during them)
u16 B1_ReadBig(void) __banked
{
	u16 total = 0;
	u8 k;
	for (k = 0; k < 4; k++)
		total += ReadFileAll("S_DOSBAN.BNK") >> 8;
	if (c_Tag[0] != 'B' || c_Tag[2] != '1')
		return 0xFFFF;
	return total;
}

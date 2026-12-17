// s_dosbank sample - code bank 2 (page 1, linked at 2:4000h)
#pragma codeseg BANK2
#pragma constseg BANK2
#include "s_dosbank.h"

static const u8 c_Tag[4] = { 'B', 'K', '2', '!' };

i32 B2_Mid(u8 a, u16 b, i32 c) __banked
{
	return B1_Leaf(a, b, c) * 3 + c_Tag[2];
}

u16 B2_Ping(void) __banked { return 0xB2B2; }

u16 B2_IsrWork(void) __banked
{
	g_IsrCalls++;
	return ((u16)c_Tag[1] << 8) | c_Tag[2];
}

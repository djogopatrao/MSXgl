// s_dosbank sample: functions in code banks 1 and 2 (page 1)
#pragma once
#include "core.h"

extern u8 g_FileBuf[256];
extern u16 g_IsrCalls;

// bank 1
u16 B1_Empty(void) __banked;
i32 B1_Chain(u8 a, u16 b, i32 c) __banked;
i32 B1_Leaf(u8 a, u16 b, i32 c) __banked;
u16 B1_Value(u16 k) __banked;
u16 B1_ReadFile(void) __banked;
u16 B1_ReadBig(void) __banked;
// bank 2
i32 B2_Mid(u8 a, u16 b, i32 c) __banked;
u16 B2_Ping(void) __banked;
u16 B2_IsrWork(void) __banked;

// resident
u16 ReadFile(const c8* name, u8* buf, u16 size);
u16 ReadFileAll(const c8* name);

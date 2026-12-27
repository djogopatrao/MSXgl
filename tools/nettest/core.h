// Takes the place of engine/src/core.h in the PC tests, which are not compiled by SDCC
#pragma once
#include <stddef.h>

typedef unsigned char bool;
#define TRUE 1
#define FALSE 0
typedef signed char i8;
typedef unsigned char u8;
typedef short i16;
typedef unsigned short u16;
typedef unsigned char c8;

u16 Host_Ticks();
#define NET_TICKS() Host_Ticks()

// SDCC compiles inline functions apart in each file
#define inline static inline

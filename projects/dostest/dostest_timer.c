// The timer function of the test: in a module of DOSHighModules
#include "msxgl.h"

extern volatile u16 g_Ticks;
extern volatile u8 g_Bad;
const u8 g_Pattern[4] = { 1, 2, 3, 4 };

void Timer_Tick()
{
	for (u8 i = 0; i < 4; ++i)
		if (g_Pattern[i] != i + 1)
			g_Bad++;
	g_Ticks++;
}

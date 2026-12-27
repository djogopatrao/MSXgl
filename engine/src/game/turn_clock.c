// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Clock for turn-based games with two sides
//─────────────────────────────────────────────────────────────────────────────
#include "game/turn_clock.h"

#ifndef NET_TICKS
	#define NET_TICKS()				(*(volatile u16*)0xFC9E)
#endif
#define STOPPED						0xFF

static struct
{
	u8  Mode, Side, Increment, Rate;
	u16 Time;						// Of each side or of each move
	u16 Last;						// Tick of the last whole second
	u16 Left[2];
	u16 Overdue;
} s_Clock = { TURNCLOCK_NONE };		// Explicit: the start code of a ROM does not clear the RAM

//-----------------------------------------------------------------------------
void TurnClock_Initialize(u8 mode, u16 seconds, u8 increment, bool is50Hz)
{
	s_Clock.Mode = mode;
	s_Clock.Side = STOPPED;
	s_Clock.Time = seconds;
	s_Clock.Increment = mode == TURNCLOCK_CHESS ? increment : 0;
	s_Clock.Rate = is50Hz ? 50 : 60;
	s_Clock.Left[0] = s_Clock.Left[1] = mode == TURNCLOCK_NONE ? 0 : seconds;
	s_Clock.Overdue = 0;
}

//-----------------------------------------------------------------------------
void TurnClock_Start(u8 side)
{
	s_Clock.Side = side;
	s_Clock.Last = NET_TICKS();
	s_Clock.Overdue = 0;
	if (s_Clock.Mode == TURNCLOCK_MOVE)
		s_Clock.Left[side] = s_Clock.Time;
}

//-----------------------------------------------------------------------------
void TurnClock_Stop() { s_Clock.Side = STOPPED; }

//-----------------------------------------------------------------------------
void TurnClock_Switch()
{
	u8 side = s_Clock.Side;
	if (side == STOPPED)
		return;
	TurnClock_Update();
	s_Clock.Left[side] += s_Clock.Increment;
	if (s_Clock.Mode == TURNCLOCK_MOVE)
		s_Clock.Left[side] = s_Clock.Time;
	TurnClock_Start(side ^ 1);
}

//-----------------------------------------------------------------------------
bool TurnClock_Update()
{
	if (s_Clock.Side == STOPPED || s_Clock.Mode == TURNCLOCK_NONE)
		return FALSE;
	while ((u16)(NET_TICKS() - s_Clock.Last) >= s_Clock.Rate)
	{
		s_Clock.Last += s_Clock.Rate;
		if (s_Clock.Left[s_Clock.Side])
			s_Clock.Left[s_Clock.Side]--;
		else
			s_Clock.Overdue++;
	}
	return !s_Clock.Left[s_Clock.Side];
}

//-----------------------------------------------------------------------------
u16 TurnClock_Get(u8 side) { return s_Clock.Left[side]; }

//-----------------------------------------------------------------------------
void TurnClock_Set(u8 side, u16 seconds) { s_Clock.Left[side] = seconds; }

//-----------------------------------------------------------------------------
u8 TurnClock_GetMode() { return s_Clock.Mode; }

//-----------------------------------------------------------------------------
u16 TurnClock_GetOverdue() { return s_Clock.Overdue; }

//-----------------------------------------------------------------------------
void TurnClock_Format(u8 side, c8* text)
{
	u16 left = s_Clock.Left[side];
	u8 min = left >= 6000 ? 99 : (u8)(left / 60);
	u8 sec = (u8)(left % 60);
	text[0] = '0' + min / 10;
	text[1] = '0' + min % 10;
	text[2] = ':';
	text[3] = '0' + sec / 10;
	text[4] = '0' + sec % 10;
	text[5] = 0;
}

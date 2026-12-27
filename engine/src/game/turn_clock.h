// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Clock for turn-based games with two sides
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"

// Enum: TURNCLOCK_MODE
enum TURNCLOCK_MODE
{
	TURNCLOCK_NONE = 0,				// No limit
	TURNCLOCK_GAME,					// Each side has a time for the whole game
	TURNCLOCK_MOVE,					// Each move has its time
	TURNCLOCK_CHESS,				// Time for the whole game, plus an increment after each move
	TURNCLOCK_MAX,
};

// Function: TurnClock_Initialize
// Set the mode and stop the clock.
//
// Parameters:
//   mode      - See <TURNCLOCK_MODE>
//   seconds   - Time of each side, or of each move
//   increment - Seconds added after each move (TURNCLOCK_CHESS)
//   is50Hz    - The BIOS counts 50 ticks a second instead of 60
void TurnClock_Initialize(u8 mode, u16 seconds, u8 increment, bool is50Hz);

// Function: TurnClock_Start
// Run the time of a side (0 or 1)
void TurnClock_Start(u8 side);

// Function: TurnClock_Stop
void TurnClock_Stop();

// Function: TurnClock_Switch
// The running side has moved: run the time of the other one
void TurnClock_Switch();

// Function: TurnClock_Update
// Count the time. Must be called at least once each 15 minutes; every frame is fine.
//
// Return:
//   TRUE if the running side has no time left
bool TurnClock_Update();

// Function: TurnClock_Get
// Get the seconds left of a side
u16 TurnClock_Get(u8 side);

// Function: TurnClock_Set
// Set the seconds left of a side
void TurnClock_Set(u8 side, u16 seconds);

// Function: TurnClock_GetMode
u8 TurnClock_GetMode();

// Function: TurnClock_GetOverdue
// Get the seconds since the running side ran out of time
u16 TurnClock_GetOverdue();

// Function: TurnClock_Format
// Write the seconds left of a side as "MM:SS" (6 bytes with the final 0)
void TurnClock_Format(u8 side, c8* text);

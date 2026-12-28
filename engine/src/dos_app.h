// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄   ▄▄   ▄▄▄    ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██ █ ██ █ ▀█▄    ██ █ ██▀▄ ██▀▄
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██▄▀ ▀█▄▀ ▄▄█▀   ██▀█ ██▀  ██▀
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                        ▀    ▀
//  Games as MSX-DOS 2 programs: timer interrupt and clean exit
//─────────────────────────────────────────────────────────────────────────────
// Add "dos_app" to LibModules and list in DOSHighModules the modules that the timer function uses.
// Memory layout and what it protects from: engine/doc/network/PARTY.md, "MSX-DOS 2".
//
//> void Quit() { Music_Stop(); Net_Shutdown(); }			// DosApp restores the rest
//> void main()
//> {
//>		if (!DosApp_Initialize(Quit))
//>			return;									// It is not MSX-DOS 2
//>		Net_Initialize();
//>		DosApp_SetTimer(Music_Update);				// After Net_Initialize(): the UNAPI also uses H.TIMI
//>		...
//>		DosApp_Exit(0);								// Not needed for Ctrl+C, Ctrl+STOP and disk errors
//> }
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"

#if !((TARGET == TARGET_DOS2) || (TARGET == TARGET_DOS2_MAPPER))
	#error "dos_app is only for MSX-DOS 2 programs (Target DOS2 or DOS2_MAPPER)"
#endif

// Function: DosApp_Initialize
// Prepare the exit. From here on, the program can end in any way: the end of main() too, Ctrl+C, Ctrl+STOP or the abort of
// a disk error (which is not asked to the user: the screen may be in any mode).
//
// Parameters:
//   quit - Function called once before the program ends, or NULL. It must not use BDOS functions. The timer function is not
//          called any more when it runs.
//
// Return:
//   FALSE if the system is not MSX-DOS 2. The program should end; nothing was changed.
bool DosApp_Initialize(callback quit);

// Function: DosApp_SetTimer
// Call a function at each VBlank, before the functions that were already in H.TIMI (the UNAPI may have one).
// While it runs, page 0 is the BIOS and page 1 may be anything: the function, and all it uses, must be at 8000h or above
// (see DOSHighModules in project_config.js). Page 2 may also be of the system during a disk access:
// then the function is not called.
//
// Return:
//   FALSE if the function is below 8000h or there is already one.
bool DosApp_SetTimer(callback cb);

// Function: DosApp_ClearTimer
// Take the function off H.TIMI
void DosApp_ClearTimer();

// Function: DosApp_Cleanup
// Restore the system without ending the program: timer, PSG, the function given to <DosApp_Initialize>, VDP, text screen,
// key click, and an empty keyboard buffer. Only the first call has effect.
void DosApp_Cleanup();

// Function: DosApp_Exit
// Restore the system and return to MSX-DOS
//
// Parameters:
//   code - Error code, 0 for none
void DosApp_Exit(u8 code);

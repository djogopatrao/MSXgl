// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Text typed by the player, without stopping the game
//─────────────────────────────────────────────────────────────────────────────
// Uses the keyboard buffer of the BIOS: works in a ROM with the BIOS in page 0 and in MSX-DOS.
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"

// Longest text, in characters
#ifndef TEXTINPUT_MAX
	#define TEXTINPUT_MAX			64
#endif

// TextInput_Draw(), which needs the module print. If FALSE, the program draws the text of TextInput_Get()
#ifndef TEXTINPUT_USE_PRINT
	#define TEXTINPUT_USE_PRINT		TRUE
#endif

// Keys, as given by the BIOS
#define TEXTINPUT_KEY_BACKSPACE		8
#define TEXTINPUT_KEY_TAB			9
#define TEXTINPUT_KEY_ENTER			13
#define TEXTINPUT_KEY_ESC			27
#define TEXTINPUT_KEY_RIGHT			28
#define TEXTINPUT_KEY_LEFT			29
#define TEXTINPUT_KEY_UP			30
#define TEXTINPUT_KEY_DOWN			31
#define TEXTINPUT_KEY_DEL			127

// Function: TextInput_GetKey
// Get the next key typed; 0 if there is none. Never waits.
u8 TextInput_GetKey();

// Function: TextInput_Clear
// Forget the keys typed so far
void TextInput_Clear();

// Function: TextInput_Begin
// Start the edition of a text.
//
// Parameters:
//   x, y  - Position, in characters
//   width - Width of the field. A longer text scrolls
//   max   - Maximum number of characters, up to TEXTINPUT_MAX
//   text  - Initial text; NULL for none
void TextInput_Begin(u8 x, u8 y, u8 width, u8 max, const c8* text);

// Function: TextInput_Handle
// Handle a key: characters, backspace and DEL.
//
// Return:
//   FALSE if the key is not for the text
bool TextInput_Handle(u8 key);

// Function: TextInput_Draw
#if (TEXTINPUT_USE_PRINT)
void TextInput_Draw();
#endif

// Function: TextInput_Get
// Get the text
const c8* TextInput_Get();

// Function: TextInput_IsEmpty
bool TextInput_IsEmpty();

// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  List of the last messages: moves, chat, notices
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"

// Width of the longest line
#ifndef TEXTLOG_WIDTH
	#define TEXTLOG_WIDTH			16
#endif
// Maximum number of lines
#ifndef TEXTLOG_LINES
	#define TEXTLOG_LINES			16
#endif

// Function: TextLog_Initialize
// Set the area of the screen, in characters, and clear the list
void TextLog_Initialize(u8 x, u8 y, u8 width, u8 height);

// Function: TextLog_Add
// Add a message. It is split between words in as many lines as needed.
//
// Parameters:
//   who  - Who said it; NULL for a notice
//   text - Message
void TextLog_Add(const c8* who, const c8* text);

// Function: TextLog_SetVisible
// While not visible, messages are kept but not drawn (during a menu, for example)
void TextLog_SetVisible(bool visible);

// Function: TextLog_Draw
// Draw everything with the current font of the Print module
void TextLog_Draw();

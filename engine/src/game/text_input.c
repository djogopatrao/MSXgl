// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Text typed by the player, without stopping the game
//─────────────────────────────────────────────────────────────────────────────
#include "game/text_input.h"
#if (TEXTINPUT_USE_PRINT)
	#include "print.h"
#endif

#define PUTPNT				(*(volatile u16*)0xF3F8)
#define GETPNT				(*(volatile u16*)0xF3FA)
#define KEYBUF				0xFBF0
#define KEYBUF_END			(KEYBUF + 40)

static struct
{
	u8 X, Y, Width, Max, Size;
	c8 Text[TEXTINPUT_MAX + 1];
} s_Input;

//-----------------------------------------------------------------------------
u8 TextInput_GetKey()
{
	u16 get = GETPNT;
	if (get == PUTPNT)
		return 0;
	u8 key = *(volatile u8*)get;
	if (++get == KEYBUF_END)
		get = KEYBUF;
	GETPNT = get;
	return key;
}

//-----------------------------------------------------------------------------
void TextInput_Clear()
{
	while (TextInput_GetKey()) {}
}

//-----------------------------------------------------------------------------
void TextInput_Begin(u8 x, u8 y, u8 width, u8 max, const c8* text)
{
	s_Input.X = x;
	s_Input.Y = y;
	s_Input.Width = width;
	s_Input.Max = max > TEXTINPUT_MAX ? TEXTINPUT_MAX : max;
	s_Input.Size = 0;
	while (text && *text && s_Input.Size < s_Input.Max)
		s_Input.Text[s_Input.Size++] = *text++;
	s_Input.Text[s_Input.Size] = 0;
}

//-----------------------------------------------------------------------------
bool TextInput_Handle(u8 key)
{
	if (key == TEXTINPUT_KEY_BACKSPACE || key == TEXTINPUT_KEY_DEL)
	{
		if (s_Input.Size)
			s_Input.Size--;
	}
	else if (key >= ' ' && key < 127)
	{
		if (s_Input.Size < s_Input.Max)
			s_Input.Text[s_Input.Size++] = key;
	}
	else
		return FALSE;
	s_Input.Text[s_Input.Size] = 0;
	#if (TEXTINPUT_USE_PRINT)
	TextInput_Draw();
	#endif
	return TRUE;
}

//-----------------------------------------------------------------------------
#if (TEXTINPUT_USE_PRINT)
void TextInput_Draw()
{
	c8 row[33];
	u8 width = s_Input.Width > 32 ? 32 : s_Input.Width;
	u8 first = s_Input.Size >= width ? s_Input.Size - width + 1 : 0;
	u8 n = 0;
	while (first < s_Input.Size)
		row[n++] = s_Input.Text[first++];
	row[n++] = '_';
	while (n < width)
		row[n++] = ' ';
	row[n] = 0;
	Print_DrawTextAt(s_Input.X, s_Input.Y, row);
}
#endif

//-----------------------------------------------------------------------------
const c8* TextInput_Get() { return s_Input.Text; }

//-----------------------------------------------------------------------------
bool TextInput_IsEmpty() { return s_Input.Size == 0; }

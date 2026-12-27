// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  List of the last messages: moves, chat, notices
//─────────────────────────────────────────────────────────────────────────────
#include "game/text_log.h"
#include "print.h"

static struct
{
	u8  X, Y, Width, Height;
	u8  Count;
	bool Visible;
	c8  Line[TEXTLOG_LINES][TEXTLOG_WIDTH + 1];
} s_Log;

//-----------------------------------------------------------------------------
void TextLog_Initialize(u8 x, u8 y, u8 width, u8 height)
{
	s_Log.X = x;
	s_Log.Y = y;
	s_Log.Width = width > TEXTLOG_WIDTH ? TEXTLOG_WIDTH : width;
	s_Log.Height = height > TEXTLOG_LINES ? TEXTLOG_LINES : height;
	s_Log.Count = 0;
	s_Log.Visible = TRUE;
}

//-----------------------------------------------------------------------------
static c8* TextLog_NewLine()
{
	if (s_Log.Count < s_Log.Height)
		return s_Log.Line[s_Log.Count++];
	for (u8 i = 1; i < s_Log.Height; ++i)
	{
		const c8* src = s_Log.Line[i];
		c8* dst = s_Log.Line[i - 1];
		while ((*dst++ = *src++) != 0) {}
	}
	return s_Log.Line[s_Log.Height - 1];
}

//-----------------------------------------------------------------------------
void TextLog_Add(const c8* who, const c8* text)
{
	c8* line = TextLog_NewLine();
	u8 n = 0;
	if (who)
	{
		while (*who && n < s_Log.Width - 2)
			line[n++] = *who++;
		line[n++] = ':';
	}
	while (*text)
	{
		u8 size = 0;
		while (text[size] && text[size] != ' ')
			size++;
		u8 space = n ? 1 : 0;
		if (size && (u8)(n + space + size) > s_Log.Width && n)
		{
			line[n] = 0;
			line = TextLog_NewLine();
			n = 0;
			space = 0;
		}
		if (size > s_Log.Width)
			size = s_Log.Width;					// A long word is split
		if (size && space)
			line[n++] = ' ';
		while (size--)
			line[n++] = *text++;
		while (*text == ' ')
			text++;
	}
	line[n] = 0;
	if (s_Log.Visible)
		TextLog_Draw();
}

//-----------------------------------------------------------------------------
void TextLog_SetVisible(bool visible) { s_Log.Visible = visible; }

//-----------------------------------------------------------------------------
void TextLog_Draw()
{
	c8 row[TEXTLOG_WIDTH + 1];
	for (u8 y = 0; y < s_Log.Height; ++y)
	{
		u8 n = 0;
		if (y < s_Log.Count)
			for (const c8* src = s_Log.Line[y]; *src; ++src)
				row[n++] = *src;
		while (n < s_Log.Width)
			row[n++] = ' ';
		row[n] = 0;
		Print_DrawTextAt(s_Log.X, s_Log.Y + y, row);
	}
}

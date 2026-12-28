// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  NETPARTY
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  A room of the local network, and cursors in real time
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//─────────────────────────────────────────────────────────────────────────────
// The frame: wait for the VBlank, copy the sprites, NetParty_Update(). Each 3 frames, a step of the game: the guests send their
// input, and the host moves everybody and sends the state.
//─────────────────────────────────────────────────────────────────────────────
#include "msxgl.h"
#include "bios_var.h"
#include "dos_app.h"
#include "game/dual_video.h"
#include "game/text_input.h"
#include "network/net_party.h"
#include "font/font_mgl_sample6.h"

#define GAME_ID			"PARTY1"
#define STEP_FRAMES		3
#define STEPS_SECOND	20
#define STATE_SIZE		200						// The state of this game has 13 bytes. The others are here to try the worst case
#define TILE_WALL		128
#define CHAT_Y			18
#define CHAT_LINES		4
#define INPUT_Y			23

enum { SCREEN_ROOMS, SCREEN_LOBBY, SCREEN_MATCH };

typedef struct { u8 X, Y; } Player;
typedef struct
{
	u8  Step[2];
	u8  Seconds[2];
	u8  Wall;
	Player Players[NETPARTY_PLAYERS];
	u8  Rest[STATE_SIZE - 5 - 2 * NETPARTY_PLAYERS];
} State;

extern volatile u8 g_Frame;
void Sound_Start();
void Sound_Update();

bool g_Is50Hz;
State g_State;									// Host: the game. Guest: the last one received
u16 g_States;									// Received
u16 g_Steps;
u8  g_Screen;
u8  g_Slowest;									// Most frames in a turn of the main loop
u16 g_Late;										// Turns that took more than one frame
u8  g_LogSum;									// Of the messages, in order: the same in all the MSX
u8  g_LogCount;
c8  g_Log[CHAT_LINES][33];
static u8  s_Inputs[NETPARTY_PLAYERS];
static bool s_LogDirty, s_Dirty, s_InputDirty;
static u8  s_LastFrame, s_StepFrame;
static u16 s_StepCount;
static u8  s_ShownWall, s_ShownSecond;			// Not static in a function with a value: the start code does not set it
static u8  s_Selected;
static c8  s_Name[NETPARTY_NAME_SIZE];
static const c8* s_Message;

static const u8 s_Wall[8] = { 0xFF, 0x80, 0x80, 0x80, 0xFF, 0x08, 0x08, 0x08 };
static const u8 s_WallColors[4] = { 0x54, 0x32, 0x96, 0xE1 };
static const u8 s_PlayerColors[] = { 9, 7, 11, 3, 13, 5, 15, 10 };
static const u8 s_Cursor[32] = {
	0x80, 0xC0, 0xE0, 0xF0, 0xF8, 0xFC, 0xFE, 0xFF, 0xF8, 0xD8, 0x8C, 0x0C, 0x06, 0x06, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

//=============================================================================
// SCREEN
//=============================================================================

//-----------------------------------------------------------------------------
static void Text(u8 x, u8 y, const c8* text)
{
	u8 size = 0;
	while (text[size])
		size++;
	if (size)
		VDP_WriteVRAM_16K((const u8*)text, DUALVIDEO_NAMES + (u16)y * 32 + x, size);
}

//-----------------------------------------------------------------------------
static void Line(u8 y, const c8* text)
{
	VDP_FillVRAM_16K(' ', DUALVIDEO_NAMES + (u16)y * 32, 32);
	Text(0, y, text);
}

//-----------------------------------------------------------------------------
static void Clear()
{
	VDP_FillVRAM_16K(' ', DUALVIDEO_NAMES, 32 * CHAT_Y);
	for (u8 i = 0; i < NETPARTY_PLAYERS; ++i)
		DualVideo_HideSprite(i);
}

//-----------------------------------------------------------------------------
static void Number(u8 x, u8 y, u16 n)
{
	c8 text[6];
	u8 i = 5;
	text[5] = 0;
	do
		text[--i] = '0' + n % 10;
	while (n /= 10);
	Text(x, y, text + i);
}

//-----------------------------------------------------------------------------
static void Log(const c8* who, const c8* text)
{
	u8 x = 33;
	c8* line = NULL;
	for (u8 part = 0; part < 3; ++part)
	{
		const c8* src = part == 0 ? who : part == 1 ? ": " : text;
		while (*src)
		{
			if (x >= 32)
			{
				for (u8 i = 0; i < CHAT_LINES - 1; ++i)
					Mem_Copy(g_Log[i + 1], g_Log[i], 33);
				line = g_Log[CHAT_LINES - 1];
				x = 0;
			}
			line[x++] = *src++;
			line[x] = 0;
		}
	}
	s_LogDirty = TRUE;
}

//=============================================================================
// FRAME
//=============================================================================

//-----------------------------------------------------------------------------
static void Quit()
{
	NetParty_Close();
	Net_Shutdown();
}

//-----------------------------------------------------------------------------
// One frame of any screen. Returns the key, or 0
static u8 Frame()
{
	u8 passed;
	while (!(passed = g_Frame - s_LastFrame))
		Halt();
	s_LastFrame = g_Frame;
	if (g_Screen == SCREEN_MATCH && passed > g_Slowest)
		g_Slowest = passed;
	if (g_Screen == SCREEN_MATCH && passed > 1)
		g_Late++;
	DualVideo_Flush();
	NetParty_Update();
	if (s_LogDirty)
	{
		s_LogDirty = FALSE;
		for (u8 i = 0; i < CHAT_LINES; ++i)
			Line(CHAT_Y + i, g_Log[i]);
	}
	u8 key = TextInput_GetKey();
	if (key == 3 || *(volatile u8*)M_INTFLG == 3)		// Ctrl+C and Ctrl+STOP: without BDOS calls, MSX-DOS does not look at them
		DosApp_Exit(0);
	return key;
}

//-----------------------------------------------------------------------------
static void Ask(const c8* question, c8* answer, u8 size)
{
	Line(10, question);
	TextInput_Clear();
	TextInput_Begin(1, 12, size, size, answer);
	do
	{
		u8 key;
		Line(12, "");
		Text(1, 12, TextInput_Get());
		do
			key = Frame();
		while (!key);
		if (key == TEXTINPUT_KEY_ENTER && !TextInput_IsEmpty())
			break;
		TextInput_Handle(key);
	}
	while (1);
	Net_Copy(answer, TextInput_Get(), size + 1);
}

//=============================================================================
// EVENTS OF THE ROOM
//=============================================================================

//-----------------------------------------------------------------------------
static void OnParty(u8 event, u8 slot, const u8* data, u8 size)
{
	static const c8* const reasons[] = { "", "THE ROOM IS FULL", "THE MATCH HAS STARTED", "ANOTHER VERSION OF THE GAME", "NO ANSWER",
		"END OF THE MATCH", "THE HOST LEFT", "THE HOST WAS LOST" };
	switch (event)
	{
	case NETPARTY_EVENT_INPUT:
		s_Inputs[slot] = data[0];
		return;
	case NETPARTY_EVENT_STATE:
		if (size == sizeof(g_State))
		{
			Mem_Copy(data, &g_State, sizeof(g_State));
			g_States++;
		}
		return;
	case NETPARTY_EVENT_CHAT:
	case NETPARTY_EVENT_GAME:
		if (event == NETPARTY_EVENT_CHAT)
			Log(NetParty_GetName(slot), (const c8*)data);
		g_LogCount++;
		g_LogSum = (g_LogSum << 1 | g_LogSum >> 7) + slot + data[0] + data[size - 1];
		return;
	case NETPARTY_EVENT_REFUSED:
	case NETPARTY_EVENT_ENDED:
		s_Message = slot < 8 ? reasons[slot] : "REFUSED";
		break;
	case NETPARTY_EVENT_ENTERED:
		s_Message = "";
		break;
	case NETPARTY_EVENT_START:
		g_States = g_Steps = g_Late = 0;
		g_Slowest = 0;
		g_State.Wall = 0xFF;
		break;
	case NETPARTY_EVENT_LOST:	Log(NetParty_GetName(slot), "LOST");	break;
	case NETPARTY_EVENT_BACK:	Log(NetParty_GetName(slot), "BACK");	break;
	case NETPARTY_EVENT_LEFT:	Log(NetParty_GetName(slot), "LEFT");	break;
	}
	s_Dirty = TRUE;
}

//=============================================================================
// SCREENS
//=============================================================================

//-----------------------------------------------------------------------------
static bool Rooms()
{
	u8 key = Frame();
	u8 count = NetParty_GetRoomCount();
	if (s_Selected >= count)
		s_Selected = count ? count - 1 : 0;
	if (s_Dirty)
	{
		s_Dirty = FALSE;
		Clear();
		Text(1, 1, "ROOMS OF THE LOCAL NETWORK");
		if (!count)
			Text(2, 4, "LOOKING FOR ROOMS...");
		for (u8 i = 0; i < count; ++i)
		{
			const NetParty_Room* room = NetParty_GetRoom(i);
			u8 y = 4 + i;
			Text(1, y, i == s_Selected ? ">" : " ");
			Text(2, y, room->Name);
			Text(15, y, room->Host);
			Number(26, y, room->Players);
			Text(27, y, "/");
			Number(28, y, room->Max);
			if (room->Refusal)
				Text(30, y, "X");
		}
		Text(1, 12, "ENTER JOIN    C CREATE");
		Text(1, 13, "ESC MSX-DOS");
		Text(1, 15, s_Message);
	}
	switch (key)
	{
	case TEXTINPUT_KEY_UP:		if (s_Selected) s_Selected--; s_Dirty = TRUE; break;
	case TEXTINPUT_KEY_DOWN:	s_Selected++; s_Dirty = TRUE; break;
	case TEXTINPUT_KEY_ENTER:
		if (NetParty_Join(s_Selected))
			Text(1, 15, "ENTERING...                   ");
		break;
	case TEXTINPUT_KEY_ESC:		return FALSE;
	case 'c':
	case 'C':
		if (NetParty_GetStatus() == NETPARTY_BROWSING)
		{
			static const u8 options[NETPARTY_OPTIONS_SIZE] = { 3 };	// Minutes
			c8 name[NETPARTY_ROOM_SIZE];
			name[0] = 0;
			Clear();
			Ask("NAME OF THE ROOM:", name, NETPARTY_ROOM_SIZE - 1);
			NetParty_Create(name, options);
			s_Dirty = TRUE;
		}
	}
	return TRUE;
}

//-----------------------------------------------------------------------------
// The line of the chat, in the lobby and in the match
static void Chat(u8 key)
{
	if (key == TEXTINPUT_KEY_ENTER && !TextInput_IsEmpty())
	{
		if (NetParty_SendChat(TextInput_Get()))		// If there is no place in the queue, the text stays there
			TextInput_Begin(1, INPUT_Y, 30, 64, "");
	}
	else if (!key || !TextInput_Handle(key))
		return;
	const c8* text = TextInput_Get();
	u8 size = 0;
	while (text[size])
		size++;
	Line(INPUT_Y, size > 30 ? text + size - 30 : text);	// The end of a long text
}

//-----------------------------------------------------------------------------
static void Lobby()
{
	u8 key = Frame();
	if (s_Dirty)
	{
		s_Dirty = FALSE;
		Clear();
		Text(1, 1, "PLAYERS");
		for (u8 i = 0; i < NETPARTY_PLAYERS; ++i)
			Text(3, 3 + i, NetParty_IsPlaying(i) ? NetParty_GetName(i) : "...");
		Text(1, 3 + NetParty_GetSlot(), ">");
		Text(1, 12, NetParty_IsHost() ? "ENTER START" : "WAITING FOR THE HOST");
		Text(1, 13, "ESC LEAVE     TYPE TO CHAT");
		Text(1, 15, s_Message);
	}
	if (key == TEXTINPUT_KEY_ESC)
	{
		NetParty_Leave();
		s_Dirty = TRUE;
	}
	else if (key == TEXTINPUT_KEY_ENTER && TextInput_IsEmpty())
		NetParty_Start();
	else
		Chat(key);
}

//-----------------------------------------------------------------------------
static void StartMatch()
{
	Clear();
	for (u8 y = 1; y < CHAT_Y; ++y)
	{
		u16 addr = DUALVIDEO_NAMES + (u16)y * 32;
		if (y == 1 || y == CHAT_Y - 1)
			VDP_FillVRAM_16K(TILE_WALL, addr, 32);
		else
		{
			VDP_Poke_16K(TILE_WALL, addr);
			VDP_Poke_16K(TILE_WALL, addr + 31);
		}
	}
	for (u8 i = 0; i < NETPARTY_PLAYERS; ++i)
	{
		s_Inputs[i] = 0;
		g_State.Players[i].X = 40 + i * 80;
		g_State.Players[i].Y = 64;
	}
	s_StepFrame = g_Frame;
	s_StepCount = 0;
	s_ShownWall = s_ShownSecond = 0xFF;
}

//-----------------------------------------------------------------------------
// Host: the rules
static void Step()
{
	s_StepCount++;
	u16 seconds = s_StepCount / STEPS_SECOND;
	g_State.Step[0] = (u8)s_StepCount;
	g_State.Step[1] = (u8)(s_StepCount >> 8);
	g_State.Seconds[0] = (u8)seconds;
	g_State.Seconds[1] = (u8)(seconds >> 8);
	g_State.Wall = (u8)(seconds >> 2) & 3;
	Player* p = g_State.Players;
	for (u8 i = 0; i < NETPARTY_PLAYERS; ++i, ++p)
	{
		u8 input = NetParty_IsLost(i) ? 0 : s_Inputs[i];
		if ((input & 1) && p->X > 8)	p->X -= 2;
		if ((input & 2) && p->X < 232)	p->X += 2;
		if ((input & 4) && p->Y > 16)	p->Y -= 2;
		if ((input & 8) && p->Y < 120)	p->Y += 2;
	}
	NetParty_SendState((const u8*)&g_State, sizeof(g_State));
	if (seconds >= (u16)NetParty_GetOptions()[0] * 60)
		NetParty_Finish();
}

//-----------------------------------------------------------------------------
static void Match()
{
	u8 key = Frame();
	if ((u8)(g_Frame - s_StepFrame) >= STEP_FRAMES)
	{
		s_StepFrame += STEP_FRAMES;
		g_Steps++;
		// Straight from the keyboard: SPACE, HOME, INS, DEL, left, up, down, right
		u8 row = Keyboard_Read(8);
		u8 input[NETPARTY_INPUT_SIZE];
		Mem_Set(0, input, sizeof(input));
		if (!(row & 0x10))	input[0] |= 1;
		if (!(row & 0x80))	input[0] |= 2;
		if (!(row & 0x20))	input[0] |= 4;
		if (!(row & 0x40))	input[0] |= 8;
		if (NetParty_IsHost())
		{
			s_Inputs[0] = input[0];
			Step();
		}
		else
			NetParty_SendInput(input, sizeof(input));
		for (u8 i = 0; i < NETPARTY_PLAYERS; ++i)
			if (NetParty_IsPlaying(i))
				DualVideo_SetSprite(i, g_State.Players[i].X, g_State.Players[i].Y, 0, NetParty_IsLost(i) ? 14 : s_PlayerColors[i]);
			else
				DualVideo_HideSprite(i);
		if (g_State.Wall != s_ShownWall)
		{
			s_ShownWall = g_State.Wall;
			DualVideo_SetTileColor(TILE_WALL / 8, s_WallColors[s_ShownWall & 3]);
		}
		if (g_State.Seconds[0] != s_ShownSecond)
		{
			s_ShownSecond = g_State.Seconds[0];
			Line(0, !NetParty_IsHost() && NetParty_GetSilence() > NET_SECONDS(1) ? "WAITING FOR THE HOST" : "ESC LEAVE");
			Number(27, 0, g_State.Seconds[0] | ((u16)g_State.Seconds[1] << 8));
		}
	}
	if (key == TEXTINPUT_KEY_ESC)
	{
		NetParty_Leave();
		s_Dirty = TRUE;
	}
	else
		Chat(key);
}

//-----------------------------------------------------------------------------
void main()
{
	if (!DosApp_Initialize(Quit))
	{
		DOS_StringOutput("This program needs MSX-DOS 2\r\n$");
		return;
	}
	g_Is50Hz = Sys_Is50Hz();
	BIOS_SetKeyClick(FALSE);
	DualVideo_Initialize(DUALVIDEO_AUTO);
	VDP_SetColor(0x01);
	DualVideo_LoadTiles(g_Font_MGL_Sample6 + 4, g_Font_MGL_Sample6[2], g_Font_MGL_Sample6[3] - g_Font_MGL_Sample6[2] + 1);
	DualVideo_LoadTiles(s_Wall, TILE_WALL, 1);
	VDP_LoadSpritePattern(s_Cursor, 0, 4);
	VDP_FillVRAM_16K(' ', DUALVIDEO_NAMES, 32 * 24);
	VDP_EnableDisplay(TRUE);
	Text(1, 10, "LOOKING FOR THE NETWORK...");
	Net_Initialize();									// Up to 10 s. Before the timer: the UNAPI also installs one
	DosApp_SetTimer(Sound_Update);
	Sound_Start();
	Ask("YOUR NAME:", s_Name, NETPARTY_NAME_SIZE - 1);
	Line(12, "");
	if (!NetParty_Open(GAME_ID, s_Name, OnParty))
	{
		Line(10, "NO NETWORK FOR THIS GAME");
		while (!Frame()) {}
		return;
	}
	s_Message = "";
	g_Screen = SCREEN_ROOMS;
	TextInput_Begin(1, INPUT_Y, 30, 64, "");
	s_Dirty = TRUE;
	bool running = TRUE;
	while (running)
	{
		u8 status = NetParty_GetStatus();
		u8 screen = status == NETPARTY_MATCH ? SCREEN_MATCH : status == NETPARTY_LOBBY ? SCREEN_LOBBY : SCREEN_ROOMS;
		if (screen != g_Screen)
		{
			g_Screen = screen;
			s_Dirty = TRUE;
			TextInput_Begin(1, INPUT_Y, 30, 64, "");
			Line(INPUT_Y, "");
			if (screen == SCREEN_MATCH)
				StartMatch();
		}
		if (screen == SCREEN_MATCH)
			Match();
		else if (screen == SCREEN_LOBBY)
			Lobby();
		else
			running = Rooms();
	}
}

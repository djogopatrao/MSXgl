// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  Net Tic-Tac-Toe
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Demo of the network modules: play against the computer, on the same MSX, in the local network
//  or over the internet, with chat, clock and observers. One source for .ROM, .COM and .UF2.
//─────────────────────────────────────────────────────────────────────────────
#include "msxgl.h"
#include "game/menu.h"
#include "game/text_input.h"
#include "game/text_log.h"
#include "game/turn_clock.h"
#include "network/net_irc.h"
#include "network/net_room.h"

#include "font/font_mgl_sample8.h"

//=============================================================================
// DEFINES
//=============================================================================

#define GAME_ID				"TTT1"		// Change the number if the moves or the snapshot change

enum GAME_MODE { MODE_CPU = 0, MODE_LOCAL, MODE_LAN, MODE_INTERNET, MODE_WATCH };
#define IS_NET()			(g_Mode >= MODE_LAN)

enum PAGE { PAGE_MAIN = 0, PAGE_PLAY, PAGE_LAN, PAGE_INTERNET, PAGE_WATCH, PAGE_CLOCK, PAGE_NETWORK, PAGE_GAME };

// What the menus ask the main loop to do
enum REQUEST { REQ_NONE = 0, REQ_START, REQ_CONTINUE, REQ_LEAVE, REQ_EXIT };

// Screen
#define BOARD_X				1
#define BOARD_Y				6
#define LOG_X				14
#define LOG_Y				4
#define STATUS_Y			20
#define HINT_Y				21
#define SAY_Y				22

// Tiles. In GRAPHIC 1, each group of 8 has its color
#define TILE_X				0xC0		// \ / X
#define TILE_O				0xC8		// Eight parts of the circle
#define TILE_GRID			0xD0		// | - +

#define NO_CELL				0xFF

const c8* MenuStart(u8 op, i8 value);
const c8* MenuRequest(u8 op, i8 value);
const c8* MenuLevel(u8 op, i8 value);
const c8* MenuFirst(u8 op, i8 value);
const c8* MenuName(u8 op, i8 value);
const c8* MenuRoom(u8 op, i8 value);
const c8* MenuServer(u8 op, i8 value);
const c8* MenuClock(u8 op, i8 value);
const c8* MenuObservers(u8 op, i8 value);
const c8* MenuNetDevice(u8 op, i8 value);
const c8* MenuNetState(u8 op, i8 value);
const c8* MenuNetIP(u8 op, i8 value);
const c8* MenuNetHint(u8 op, i8 value);
const c8* MenuInGame(u8 op, i8 value);

//=============================================================================
// READ-ONLY DATA
//=============================================================================

const MenuItem g_MenuMain[] =
{
	{ "NEW GAME",		MENU_ITEM_GOTO, NULL, PAGE_PLAY },
	{ "WATCH A GAME",	MENU_ITEM_GOTO, NULL, PAGE_WATCH },
	{ NULL,				MENU_ITEM_EMPTY, NULL, 0 },
	{ "CLOCK",			MENU_ITEM_GOTO, NULL, PAGE_CLOCK },
	{ "NAME",			MENU_ITEM_ACTION, MenuName, 0 },
	{ "NETWORK",		MENU_ITEM_GOTO, NULL, PAGE_NETWORK },
#if (TARGET_TYPE == TYPE_DOS)
	{ NULL,				MENU_ITEM_EMPTY, NULL, 0 },
	{ "EXIT TO DOS",	MENU_ITEM_ACTION, MenuRequest, REQ_EXIT },
#endif
};

const MenuItem g_MenuPlay[] =
{
	{ "COMPUTER",		MENU_ITEM_ACTION, MenuStart, MODE_CPU },
	{ "LEVEL",			MENU_ITEM_ACTION, MenuLevel, 0 },
	{ NULL,				MENU_ITEM_EMPTY, NULL, 0 },
	{ "TWO PLAYERS ON THIS MSX", MENU_ITEM_ACTION, MenuStart, MODE_LOCAL },
	{ "LOCAL NETWORK",	MENU_ITEM_GOTO, NULL, PAGE_LAN },
	{ "INTERNET",		MENU_ITEM_GOTO, NULL, PAGE_INTERNET },
	{ NULL,				MENU_ITEM_EMPTY, NULL, 0 },
	{ "STARTS",			MENU_ITEM_ACTION, MenuFirst, 0 },
	{ "BACK",			MENU_ITEM_GOTO, NULL, PAGE_MAIN },
};

const MenuItem g_MenuLAN[] =
{
	{ "ENTER",			MENU_ITEM_ACTION, MenuStart, MODE_LAN },
	{ "ROOM",			MENU_ITEM_ACTION, MenuRoom, 0 },
	{ "BACK",			MENU_ITEM_GOTO, NULL, PAGE_PLAY },
	{ NULL,				MENU_ITEM_EMPTY, NULL, 0 },
	{ "USE THE SAME ROOM ON BOTH", MENU_ITEM_TEXT, NULL, 0 },
	{ "MSX, IN THE SAME NETWORK.", MENU_ITEM_TEXT, NULL, 0 },
};

const MenuItem g_MenuInternet[] =
{
	{ "ENTER",			MENU_ITEM_ACTION, MenuStart, MODE_INTERNET },
	{ "ROOM",			MENU_ITEM_ACTION, MenuRoom, 0 },
	{ "OBSERVERS",		MENU_ITEM_ACTION, MenuObservers, 0 },
	{ "BACK",			MENU_ITEM_GOTO, NULL, PAGE_PLAY },
	{ NULL,				MENU_ITEM_EMPTY, NULL, 0 },
	{ "USE THE SAME ROOM ON BOTH", MENU_ITEM_TEXT, NULL, 0 },
	{ "MSX. CLOCK AND OBSERVERS", MENU_ITEM_TEXT, NULL, 0 },
	{ "ARE CHOSEN BY WHOEVER", MENU_ITEM_TEXT, NULL, 0 },
	{ "ENTERS FIRST.",	MENU_ITEM_TEXT, NULL, 0 },
};

const MenuItem g_MenuWatch[] =
{
	{ "ENTER",			MENU_ITEM_ACTION, MenuStart, MODE_WATCH },
	{ "ROOM",			MENU_ITEM_ACTION, MenuRoom, 0 },
	{ "BACK",			MENU_ITEM_GOTO, NULL, PAGE_MAIN },
	{ NULL,				MENU_ITEM_EMPTY, NULL, 0 },
	{ "GAMES ON THE INTERNET ONLY.", MENU_ITEM_TEXT, NULL, 0 },
	{ "OBSERVERS READ THE CHAT", MENU_ITEM_TEXT, NULL, 0 },
	{ "BUT CANNOT WRITE.", MENU_ITEM_TEXT, NULL, 0 },
};

const MenuItem g_MenuClock[] =
{
	{ "TYPE",			MENU_ITEM_ACTION, MenuClock, 0 },
	{ "TIME",			MENU_ITEM_ACTION, MenuClock, 1 },
	{ "INCREMENT",		MENU_ITEM_ACTION, MenuClock, 2 },
	{ "BACK",			MENU_ITEM_GOTO, NULL, PAGE_MAIN },
};

const MenuItem g_MenuNetwork[] =
{
	{ "IRC SERVER",		MENU_ITEM_ACTION, MenuServer, 0 },
	{ "BACK",			MENU_ITEM_GOTO, NULL, PAGE_MAIN },
	{ NULL,				MENU_ITEM_EMPTY, NULL, 0 },
	{ NULL,				MENU_ITEM_UPDATE, MenuNetDevice, 0 },
	{ NULL,				MENU_ITEM_UPDATE, MenuNetState, 0 },
	{ NULL,				MENU_ITEM_UPDATE, MenuNetIP, 0 },
	{ NULL,				MENU_ITEM_UPDATE, MenuNetHint, 0 },
	{ NULL,				MENU_ITEM_EMPTY, NULL, 0 },
	{ "IRC://  PLAIN",	MENU_ITEM_TEXT, NULL, 0 },
	{ "IRCS:// ENCRYPTED", MENU_ITEM_TEXT, NULL, 0 },
};

enum { INGAME_DRAW = 0, INGAME_RESIGN, INGAME_AGAIN };
const MenuItem g_MenuGame[] =
{
	{ "CONTINUE",		MENU_ITEM_ACTION, MenuRequest, REQ_CONTINUE },
	{ "OFFER A DRAW",	MENU_ITEM_ACTION, MenuInGame, INGAME_DRAW },
	{ "RESIGN",			MENU_ITEM_ACTION, MenuInGame, INGAME_RESIGN },
	{ "PLAY AGAIN",		MENU_ITEM_ACTION, MenuInGame, INGAME_AGAIN },
	{ "LEAVE",			MENU_ITEM_ACTION, MenuRequest, REQ_LEAVE },
};

const Menu g_Menus[] =
{
	{ "MAIN MENU",		g_MenuMain,		numberof(g_MenuMain),		NULL },
	{ "NEW GAME",		g_MenuPlay,		numberof(g_MenuPlay),		NULL },
	{ "LOCAL NETWORK",	g_MenuLAN,		numberof(g_MenuLAN),		NULL },
	{ "INTERNET",		g_MenuInternet,	numberof(g_MenuInternet),	NULL },
	{ "WATCH A GAME",	g_MenuWatch,	numberof(g_MenuWatch),		NULL },
	{ "CLOCK",			g_MenuClock,	numberof(g_MenuClock),		NULL },
	{ "NETWORK",		g_MenuNetwork,	numberof(g_MenuNetwork),	NULL },
	{ "GAME",			g_MenuGame,		numberof(g_MenuGame),		NULL },
};

// Where ESC goes
const u8 g_Parent[] = { PAGE_MAIN, PAGE_MAIN, PAGE_PLAY, PAGE_PLAY, PAGE_MAIN, PAGE_MAIN, PAGE_MAIN, PAGE_GAME };

const u8 g_Lines[8][3] = { {0,1,2}, {3,4,5}, {6,7,8}, {0,3,6}, {1,4,7}, {2,5,8}, {0,4,8}, {2,4,6} };

const u8 g_Tiles[] =
{
	0xE0,0xF0,0x78,0x3C,0x1E,0x0F,0x07,0x03,	// "\"
	0x07,0x0F,0x1E,0x3C,0x78,0xF0,0xE0,0xC0,	// "/"
	0xC3,0xE7,0x7E,0x3C,0x3C,0x7E,0xE7,0xC3,	// Middle of the X
	0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,
	0x00,0x03,0x0F,0x1F,0x3C,0x38,0x70,0x70,	// Circle, from left to right and down, without the middle
	0x00,0xFF,0xFF,0xFF,0x00,0x00,0x00,0x00,
	0x00,0xC0,0xF0,0xF8,0x3C,0x1C,0x0E,0x0E,
	0x70,0x70,0x70,0x70,0x70,0x70,0x70,0x70,
	0x0E,0x0E,0x0E,0x0E,0x0E,0x0E,0x0E,0x0E,
	0x70,0x70,0x38,0x3C,0x1F,0x0F,0x03,0x00,
	0x00,0x00,0x00,0x00,0xFF,0xFF,0xFF,0x00,
	0x0E,0x0E,0x1C,0x3C,0xF8,0xF0,0xC0,0x00,
	0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x18,	// Grid
	0x00,0x00,0x00,0xFF,0xFF,0x00,0x00,0x00,
	0x18,0x18,0x18,0xFF,0xFF,0x18,0x18,0x18,
};

const u8 g_CursorShape[] = { 0xE7,0x81,0x81,0x00,0x00,0x81,0x81,0xE7 };

//=============================================================================
// MEMORY DATA
//=============================================================================

// Options
c8   g_Name[NETROOM_NAME_SIZE];
c8   g_Name2[NETROOM_NAME_SIZE];
c8   g_Room[NETROOM_ROOM_SIZE];
c8   g_Server[NETIRC_SERVER_SIZE];
u8   g_Level;
u8   g_First;
u8   g_ClockMode;
u8   g_Minutes;
u8   g_MoveSeconds;
u8   g_Increment;
bool g_Observers;

// Game
u8   g_Mode;
c8   g_Board[10];							// 9 cells, by rows: '.', 'X', 'O'. It is also the snapshot sent
u8   g_Turn;								// Local games only
u8   g_LocalResult;
u8   g_FirstPerson;							// Who has the X: 0 = me, or player 1
u8   g_Wins[2];								// Of each person
u8   g_Cursor;
bool g_PeerLost, g_DrawOffered, g_WantAgain;
bool g_InMenu;
u8   g_Request;
u8   g_NetTime;
bool g_NetDirty;
bool g_Is50Hz;
u8   g_JoyLast;

void DrawScreen();
void StartLocal();

//=============================================================================
// TEXT
//=============================================================================

//-----------------------------------------------------------------------------
// Write a text and clear up to the end of the field
void DrawField(u8 x, u8 y, u8 width, const c8* text)
{
	c8 row[33];
	u8 n = 0;
	while (*text && n < width)
		row[n++] = *text++;
	while (n < width)
		row[n++] = ' ';
	row[n] = 0;
	Print_DrawTextAt(x, y, row);
}

//-----------------------------------------------------------------------------
void ClearRows(u8 first, u8 count)
{
	VDP_FillVRAM(' ', g_ScreenLayoutLow + first * 32, g_ScreenLayoutHigh, count * 32);
}

//-----------------------------------------------------------------------------
void HideCursor() { VDP_SetSpriteSM1(0, 0, 208, 0, 0); }

//-----------------------------------------------------------------------------
// Joystick as keys, one at a time
u8 GetKey()
{
	u8 key = TextInput_GetKey();
	if (key)
		return key;
	u8 joy = ~Joystick_Read(JOY_PORT_1) & (JOY_INPUT_DIR_MASK | JOY_INPUT_TRIGGER_A | JOY_INPUT_TRIGGER_B);
	u8 press = joy & ~g_JoyLast;
	g_JoyLast = joy;
	if (press & JOY_INPUT_DIR_UP)		return TEXTINPUT_KEY_UP;
	if (press & JOY_INPUT_DIR_DOWN)		return TEXTINPUT_KEY_DOWN;
	if (press & JOY_INPUT_DIR_LEFT)		return TEXTINPUT_KEY_LEFT;
	if (press & JOY_INPUT_DIR_RIGHT)	return TEXTINPUT_KEY_RIGHT;
	if (press & JOY_INPUT_TRIGGER_A)	return TEXTINPUT_KEY_ENTER;
	if (press & JOY_INPUT_TRIGGER_B)	return TEXTINPUT_KEY_ESC;
	return 0;
}

//-----------------------------------------------------------------------------
// Ask for a text. Return NULL if the player gives up
const c8* Prompt(const c8* title, const c8* text, u8 max)
{
	ClearRows(STATUS_Y, 4);
	Print_DrawTextAt(1, STATUS_Y, title);
	TextInput_Begin(1, HINT_Y, 30, max, text);
	TextInput_Draw();
	u8 key;
	do
	{
		Halt();
		key = GetKey();
		TextInput_Handle(key);
	}
	while (key != TEXTINPUT_KEY_ENTER && key != TEXTINPUT_KEY_ESC);
	ClearRows(STATUS_Y, 4);
	return key == TEXTINPUT_KEY_ENTER ? TextInput_Get() : NULL;
}

//-----------------------------------------------------------------------------
// Ask for the name of a player, until there is one
void AskName(const c8* title, c8* name)
{
	do
	{
		const c8* text = Prompt(title, name, NETROOM_NAME_SIZE - 1);
		if (text)
			NetRoom_CleanName(name, text, NETROOM_NAME_SIZE);
	}
	while (!name[0]);
}

//=============================================================================
// MENUS
//=============================================================================

//-----------------------------------------------------------------------------
u8 MenuInput()
{
	switch (GetKey())
	{
		case TEXTINPUT_KEY_UP:		return MENU_INPUT_UP;
		case TEXTINPUT_KEY_DOWN:	return MENU_INPUT_DOWN;
		case TEXTINPUT_KEY_LEFT:	return MENU_INPUT_LEFT;
		case TEXTINPUT_KEY_RIGHT:	return MENU_INPUT_RIGHT;
		case ' ':
		case TEXTINPUT_KEY_ENTER:	return MENU_INPUT_TRIGGER;
		case TEXTINPUT_KEY_ESC:
			if (g_InMenu)
				g_Request = REQ_CONTINUE;
			else if (g_MenuData.PageIdx != PAGE_MAIN)
				Menu_Display(g_Parent[g_MenuData.PageIdx]);
	}
	return 0;
}

//-----------------------------------------------------------------------------
void MenuEvent(u8 event)
{
	if (event == MENU_EVENT_DRAW_TITLE)
		g_NetTime = 0;							// The page of the network draws its lines again
}

//-----------------------------------------------------------------------------
// Next or previous value of a list, in a circle
u8 Cycle(u8 op, u8 value, u8 count)
{
	if (op == MENU_ACTION_SET || op == MENU_ACTION_INC)
		return value + 1 >= count ? 0 : value + 1;
	if (op == MENU_ACTION_DEC)
		return value ? value - 1 : count - 1;
	return value;
}

//-----------------------------------------------------------------------------
u8 Step(u8 op, u8 value, u8 min, u8 max, u8 step)
{
	if (op == MENU_ACTION_SET || op == MENU_ACTION_INC)
		return value + step > max ? max : value + step;
	if (op == MENU_ACTION_DEC)
		return value < min + step ? min : value - step;
	return value;
}

//-----------------------------------------------------------------------------
const c8* MenuStart(u8 op, i8 value)
{
	if (op == MENU_ACTION_SET)
	{
		g_Mode = value;
		g_Request = REQ_START;
	}
	return NULL;
}

//-----------------------------------------------------------------------------
const c8* MenuRequest(u8 op, i8 value)
{
	if (op == MENU_ACTION_SET)
		g_Request = value;
	return NULL;
}

//-----------------------------------------------------------------------------
const c8* MenuLevel(u8 op, i8 value)
{
	static const c8* const text[] = { "EASY", "MEDIUM", "PERFECT" };
	value;
	g_Level = Cycle(op, g_Level, 3);
	return text[g_Level];
}

//-----------------------------------------------------------------------------
const c8* MenuFirst(u8 op, i8 value)
{
	static const c8* const text[] = { "ME", "THE OTHER", "RANDOM" };
	value;
	g_First = Cycle(op, g_First, 3);
	return text[g_First];
}

//-----------------------------------------------------------------------------
const c8* MenuObservers(u8 op, i8 value)
{
	value;
	g_Observers = Cycle(op, g_Observers, 2);
	return g_Observers ? "ALLOWED" : "NOT ALLOWED";
}

//-----------------------------------------------------------------------------
const c8* MenuName(u8 op, i8 value)
{
	value;
	if (op == MENU_ACTION_SET)
		AskName("YOUR NAME:", g_Name);
	return g_Name;
}

//-----------------------------------------------------------------------------
const c8* MenuRoom(u8 op, i8 value)
{
	value;
	if (op == MENU_ACTION_SET)
	{
		c8 room[NETROOM_ROOM_SIZE];
		const c8* text = Prompt("NAME OF THE ROOM:", g_Room, NETROOM_ROOM_SIZE - 1);
		if (text && NetRoom_CleanName(room, text, NETROOM_ROOM_SIZE))
			Net_Copy(g_Room, room, NETROOM_ROOM_SIZE);
	}
	return g_Room;
}

//-----------------------------------------------------------------------------
const c8* MenuServer(u8 op, i8 value)
{
	static c8 cut[14];
	value;
	if (op == MENU_ACTION_SET)
	{
		const c8* text = Prompt("SERVER (EMPTY = DEFAULT):", g_Server, NETIRC_SERVER_SIZE - 1);
		if (text)
		{
			if (!*text)
				text = NETIRC_DEFAULT_SERVER;
			if (NetIRC_CheckServer(text))
				Net_Copy(g_Server, text, NETIRC_SERVER_SIZE);
			else
				Print_DrawTextAt(1, STATUS_Y, "INVALID ADDRESS");
		}
	}
	Net_Copy(cut, g_Server, sizeof(cut));
	return cut;
}

//-----------------------------------------------------------------------------
const c8* MenuClock(u8 op, i8 value)
{
	static const c8* const type[] = { "NONE", "WHOLE GAME", "EACH MOVE", "CHESS" };
	static c8 text[12];
	c8* end;
	switch (value)
	{
		case 0:
			g_ClockMode = Cycle(op, g_ClockMode, TURNCLOCK_MAX);
			if (op != MENU_ACTION_GET)
				Menu_SetDirty();
			return type[g_ClockMode];
		case 1:
			if (g_ClockMode == TURNCLOCK_NONE)
				return "-";
			if (g_ClockMode == TURNCLOCK_MOVE)
			{
				g_MoveSeconds = Step(op, g_MoveSeconds, 5, 120, 5);
				end = Net_AppendInt(text, g_MoveSeconds);
				Net_Append(end, " SEC");
			}
			else
			{
				g_Minutes = Step(op, g_Minutes, 1, 60, 1);
				end = Net_AppendInt(text, g_Minutes);
				Net_Append(end, " MIN");
			}
			return text;
		default:
			if (g_ClockMode != TURNCLOCK_CHESS)
				return "-";
			g_Increment = Step(op, g_Increment, 0, 60, 1);
			end = Net_AppendInt(text, g_Increment);
			Net_Append(end, " SEC");
			return text;
	}
}

//-----------------------------------------------------------------------------
// Lines of the network page, in this order. They are read each two seconds
c8 g_NetText[28];

const c8* MenuNetDevice(u8 op, i8 value)
{
	op; value;
	u8 now = (u8)(NET_TICKS() >> 7) | 1;
	g_NetDirty = now != g_NetTime;
	if (!g_NetDirty)
		return NULL;
	g_NetTime = now;
	Net_Append(Net_Append(g_NetText, "DEVICE: "), Net_GetDeviceName());
	return g_NetText;
}

//-----------------------------------------------------------------------------
const c8* MenuNetState(u8 op, i8 value)
{
	op; value;
	if (!g_NetDirty)
		return NULL;
	u8 status = Net_GetStatus();
	Net_Append(Net_Append(g_NetText, "STATE: "), status == NET_STATUS_ONLINE ? "CONNECTED" : status == NET_STATUS_OFFLINE ? "NO WIFI" : "-");
	return g_NetText;
}

//-----------------------------------------------------------------------------
const c8* MenuNetIP(u8 op, i8 value)
{
	u8 ip[4];
	op; value;
	if (!g_NetDirty)
		return NULL;
	c8* end = Net_Append(g_NetText, "ADDRESS: ");
	if (!Net_GetLocalIP(ip))
		Net_Append(end, "-");
	else
		for (u8 i = 0; i < 4; ++i)
		{
			if (i)
				*end++ = '.';
			end = Net_AppendInt(end, ip[i]);
		}
	return g_NetText;
}

//-----------------------------------------------------------------------------
const c8* MenuNetHint(u8 op, i8 value)
{
	op; value;
	return g_NetDirty ? Net_GetSetupHint() : NULL;
}

//-----------------------------------------------------------------------------
const c8* MenuInGame(u8 op, i8 value)
{
	if (op != MENU_ACTION_SET)
		return NULL;
	if (IS_NET())
	{
		if (value == INGAME_DRAW)
			NetRoom_OfferDraw();
		else if (value == INGAME_RESIGN)
			NetRoom_Resign();
		else if (NetRoom_Rematch())
			g_WantAgain = TRUE;
	}
	else if (value == INGAME_AGAIN)
	{
		if (!g_LocalResult)
			g_LocalResult = NETROOM_RESULT_DRAW;
		StartLocal();
	}
	else if (!g_LocalResult)
	{
		// The computer never accepts a draw; two people agree on it by themselves
		if (value == INGAME_RESIGN)
		{
			u8 loser = g_Mode == MODE_CPU ? g_FirstPerson : g_Turn;
			g_LocalResult = loser ? NETROOM_RESULT_SIDE0 : NETROOM_RESULT_SIDE1;
			g_Wins[loser ^ 1 ^ g_FirstPerson]++;
		}
		else if (g_Mode == MODE_LOCAL)
			g_LocalResult = NETROOM_RESULT_DRAW;
		TurnClock_Stop();
	}
	g_Request = REQ_CONTINUE;
	return NULL;
}

//=============================================================================
// RULES
//=============================================================================

//-----------------------------------------------------------------------------
c8 Mark(u8 side) { return side ? 'O' : 'X'; }

//-----------------------------------------------------------------------------
// See NETROOM_RESULT
u8 GetBoardResult()
{
	for (u8 i = 0; i < 8; ++i)
	{
		c8 c = g_Board[g_Lines[i][0]];
		if (c != '.' && c == g_Board[g_Lines[i][1]] && c == g_Board[g_Lines[i][2]])
			return c == 'X' ? NETROOM_RESULT_SIDE0 : NETROOM_RESULT_SIDE1;
	}
	for (u8 i = 0; i < 9; ++i)
		if (g_Board[i] == '.')
			return NETROOM_RESULT_NONE;
	return NETROOM_RESULT_DRAW;
}

//-----------------------------------------------------------------------------
// Value of the board for who moves: 1 wins, 0 draws, -1 loses
i8 Search(u8 side)
{
	u8 result = GetBoardResult();
	if (result)
		return result == NETROOM_RESULT_DRAW ? 0 : -1;	// Whoever has just moved won
	i8 best = -1;
	for (u8 i = 0; i < 9 && best < 1; ++i)
		if (g_Board[i] == '.')
		{
			g_Board[i] = Mark(side);
			i8 value = -Search(side ^ 1);
			g_Board[i] = '.';
			if (value > best)
				best = value;
		}
	return best;
}

//-----------------------------------------------------------------------------
u8 ChooseMove(u8 side)
{
	u8 empty = 0;
	for (u8 i = 0; i < 9; ++i)
		if (g_Board[i] == '.')
			empty++;
	if (g_Level && empty < 8)
	{
		// Win now, or do not lose now
		for (u8 n = 0; n < 2; ++n)
			for (u8 i = 0; i < 9; ++i)
				if (g_Board[i] == '.')
				{
					g_Board[i] = Mark(side ^ n);
					u8 result = GetBoardResult();
					g_Board[i] = '.';
					if (result == NETROOM_RESULT_SIDE0 || result == NETROOM_RESULT_SIDE1)
						return i;
				}
	}
	if (g_Level == 2)
	{
		if (empty == 9)
			return (Net_Random() & 1) ? 4 : 0;
		if (empty == 8)
			return g_Board[4] == '.' ? 4 : 0;		// Too many moves to search, and the answer is known
		u8 choice = NO_CELL;
		i8 best = -2;
		for (u8 i = 0; i < 9; ++i)
			if (g_Board[i] == '.')
			{
				g_Board[i] = Mark(side);
				i8 value = -Search(side ^ 1);
				g_Board[i] = '.';
				if (value > best)
				{
					best = value;
					choice = i;
				}
			}
		return choice;
	}
	u8 n = Net_Random() % empty;
	for (u8 i = 0; ; ++i)
		if (g_Board[i] == '.' && !n--)
			return i;
}

//=============================================================================
// GAME SCREEN
//=============================================================================

//-----------------------------------------------------------------------------
u8 GetTurn() { return IS_NET() ? NetRoom_GetTurn() : g_Turn; }

//-----------------------------------------------------------------------------
u8 GetResult() { return IS_NET() ? NetRoom_GetResult() : g_LocalResult; }

//-----------------------------------------------------------------------------
const c8* GetName(u8 side)
{
	if (IS_NET())
		return NetRoom_GetName(side);
	if (side == g_FirstPerson)
		return g_Name;
	return g_Mode == MODE_CPU ? "COMPUTER" : g_Name2;
}

//-----------------------------------------------------------------------------
bool CanPlay()
{
	if (IS_NET())
		return NetRoom_IsMyTurn();
	return !g_LocalResult && (g_Mode == MODE_LOCAL || g_Turn == g_FirstPerson);
}

//-----------------------------------------------------------------------------
void DrawTile(u8 x, u8 y, u8 tile) { VDP_Poke_16K(tile, g_ScreenLayoutLow + (y * 32) + x); }

//-----------------------------------------------------------------------------
void DrawCell(u8 cell)
{
	static const u8 shape[] = { 0,9,1, 9,2,9, 1,9,0 };
	c8 mark = g_Board[cell];
	u8 x = BOARD_X + (cell % 3) * 4;
	u8 y = BOARD_Y + (cell / 3) * 4;
	for (u8 i = 0; i < 9; ++i)
	{
		u8 tile = ' ';
		if (mark == 'X' && shape[i] != 9)
			tile = TILE_X + shape[i];
		else if (mark == 'O' && i != 4)
			tile = TILE_O + (i < 4 ? i : i - 1);
		DrawTile(x + i % 3, y + i / 3, tile);
	}
}

//-----------------------------------------------------------------------------
void DrawCursor()
{
	if (g_InMenu || !CanPlay())
		HideCursor();
	else
		VDP_SetSpriteSM1(0, (BOARD_X + (g_Cursor % 3) * 4) * 8 + 4, (BOARD_Y + (g_Cursor / 3) * 4) * 8 + 3, 0, COLOR_LIGHT_YELLOW);
}

//-----------------------------------------------------------------------------
void DrawPlayers()
{
	bool named = !IS_NET() || (NetRoom_GetState() >= NETROOM_STARTING && NetRoom_GetState() <= NETROOM_ABANDONED);
	for (u8 side = 0; side < 2; ++side)
	{
		c8 text[8];
		bool turn = named && !GetResult() && GetTurn() == side;
		DrawField(0, side, 2, turn ? ">" : "");
		text[0] = Mark(side);
		text[1] = 0;
		DrawField(2, side, 2, text);
		DrawField(4, side, 11, named ? GetName(side) : "");
		text[0] = 0;
		if (g_Mode != MODE_WATCH && named)
			Net_AppendInt(Net_Append(text, "WON "), g_Wins[side ^ g_FirstPerson]);
		DrawField(16, side, 8, text);
		if (TurnClock_GetMode() == TURNCLOCK_NONE || !named)
			text[0] = 0;
		else
			TurnClock_Format(side, text);
		DrawField(26, side, 5, text);
	}
}

//-----------------------------------------------------------------------------
void DrawRoom()
{
	c8 text[40];
	c8* end = text;
	*end = 0;
	if (IS_NET())
	{
		end = Net_Append(Net_Append(end, "ROOM "), g_Room);
		if (g_Mode != MODE_LAN)
		{
			u8 state = NetRoom_GetState();
			bool agreed = state >= NETROOM_STARTING && state <= NETROOM_ABANDONED;
			if (g_Mode == MODE_WATCH || (agreed ? NetRoom_AreObserversAllowed() : g_Observers))
				Net_AppendInt(Net_Append(end, " OBSERVERS "), NetRoom_GetObservers());
			else
				Net_Append(end, " PRIVATE");
		}
	}
	DrawField(0, 2, 32, text);
}

//-----------------------------------------------------------------------------
void DrawStatus()
{
	c8 text[48];
	c8* end = text;
	const c8* hint = "ARROWS+SPACE: PLAY   ESC: MENU";
	u8 result = GetResult();
	u8 state = NetRoom_GetState();
	const c8* room = NetRoom_GetStatusText();
	*end = 0;
	if (IS_NET() && ((state != NETROOM_PLAYING && state != NETROOM_ENDED) || !(Net_StartsWith(room, "PLAYING") || Net_StartsWith(room, "GAME"))))
	{
		Net_Append(end, room);
		if (state == NETROOM_ABANDONED)
			hint = "TAB: WAIT FOR ANOTHER  ESC: MENU";
		else
			hint = "ESC: MENU";
	}
	else if (result)
	{
		if (result == NETROOM_RESULT_DRAW)
			Net_Append(end, "IT IS A DRAW");
		else
			Net_Append(Net_Append(end, GetName(result - NETROOM_RESULT_SIDE0)), " WINS");
		hint = g_Mode == MODE_WATCH ? "ESC: MENU" : g_WantAgain ? "WAITING FOR THE ANSWER" : "TAB: PLAY AGAIN   ESC: MENU";
	}
	else if (g_PeerLost)
	{
		Net_Append(end, "CONNECTION LOST - WAITING");
		hint = "ESC: MENU";
	}
	else
	{
		if (IS_NET() && NetRoom_IsMyTurn())
			Net_Append(end, "YOUR MOVE");
		else
			Net_Append(Net_Append(end, GetName(GetTurn())), " TO MOVE");
		if (g_Mode == MODE_WATCH)
			hint = "YOU ARE WATCHING   ESC: MENU";
		else if (g_DrawOffered)
			hint = "DRAW? TAB: ACCEPT  MOVE: REFUSE";
	}
	DrawField(0, STATUS_Y, 32, text);
	DrawField(0, HINT_Y, 32, hint);
}

//-----------------------------------------------------------------------------
bool CanChat() { return IS_NET() && g_Mode != MODE_WATCH; }

//-----------------------------------------------------------------------------
void BeginChat()
{
	TextInput_Begin(5, SAY_Y, 27, NETROOM_TEXT_SIZE - 1, NULL);
	if (CanChat() && !g_InMenu)
	{
		Print_DrawTextAt(0, SAY_Y, "SAY:");
		TextInput_Draw();
	}
}

//-----------------------------------------------------------------------------
void DrawScreen()
{
	ClearRows(0, 24);
	DrawPlayers();
	DrawRoom();
	for (u8 i = 0; i < 11; ++i)
		for (u8 n = 3; n < 11; n += 4)
		{
			u8 cross = (i & 3) == 3 ? TILE_GRID + 2 : 0;
			DrawTile(BOARD_X + n, BOARD_Y + i, cross ? cross : TILE_GRID);
			DrawTile(BOARD_X + i, BOARD_Y + n, cross ? cross : TILE_GRID + 1);
		}
	for (u8 i = 0; i < 9; ++i)
		DrawCell(i);
	TextLog_SetVisible(TRUE);
	TextLog_Draw();
	DrawStatus();
	if (CanChat())
	{
		Print_DrawTextAt(0, SAY_Y, "SAY:");
		TextInput_Draw();
	}
	DrawCursor();
}

//=============================================================================
// GAME
//=============================================================================

//-----------------------------------------------------------------------------
void ClearBoard()
{
	for (u8 i = 0; i < 9; ++i)
		g_Board[i] = '.';
	g_Board[9] = 0;
	g_Cursor = 4;
	g_DrawOffered = FALSE;
	g_WantAgain = FALSE;
	g_PeerLost = FALSE;
}

//-----------------------------------------------------------------------------
void Notice(const c8* who, const c8* text)
{
	c8 line[48];
	c8* end = Net_Append(line, "* ");
	if (who)
	{
		end = Net_Append(end, who);
		*end++ = ' ';
	}
	Net_Append(end, text);
	TextLog_Add(NULL, line);
}

//-----------------------------------------------------------------------------
void Place(u8 side, u8 cell)
{
	c8 text[20];
	g_Board[cell] = Mark(side);
	if (!g_InMenu)
		DrawCell(cell);
	c8* end = Net_Append(text, GetName(side));
	*end++ = ' ';
	*end++ = '>';
	*end++ = ' ';
	*end++ = 'A' + cell % 3;
	*end++ = '1' + cell / 3;
	*end = 0;
	TextLog_Add(NULL, text);
	g_DrawOffered = FALSE;
}

//-----------------------------------------------------------------------------
void CountWin(u8 result)
{
	if (result == NETROOM_RESULT_SIDE0 || result == NETROOM_RESULT_SIDE1)
		g_Wins[(result - NETROOM_RESULT_SIDE0) ^ g_FirstPerson]++;
}

//-----------------------------------------------------------------------------
// After a move of the network
void CheckNetEnd()
{
	u8 result = GetBoardResult();
	if (result)
	{
		NetRoom_End(result);
		CountWin(result);
	}
}

//-----------------------------------------------------------------------------
void OnRoom(u8 event, u8 side, const c8* text)
{
	switch (event)
	{
		case NETROOM_EVENT_START:
			ClearBoard();
			g_FirstPerson = NetRoom_GetSide() ? 1 : 0;
			NetRoom_SetSnapshot(g_Board);
			Notice(NULL, "NEW GAME");
			if (g_Mode == MODE_INTERNET)
				Notice(NULL, NetRoom_AreObserversAllowed() ? "OTHERS CAN WATCH THIS GAME" : "PRIVATE GAME");
			break;
		case NETROOM_EVENT_SYNC:
			ClearBoard();
			for (u8 i = 0; i < 9 && (text[i] == 'X' || text[i] == 'O' || text[i] == '.'); ++i)
				g_Board[i] = text[i];
			Notice(NULL, "WATCHING");
			break;
		case NETROOM_EVENT_MOVE:
		{
			u8 cell = text[0] - '0';
			if (cell < 9 && g_Board[cell] == '.')
				Place(side, cell);
			NetRoom_SetSnapshot(g_Board);
			CheckNetEnd();
			g_PeerLost = FALSE;
			break;
		}
		case NETROOM_EVENT_CHAT:			TextLog_Add(NetRoom_GetName(side), text); break;
		case NETROOM_EVENT_RESIGN:			Notice(NetRoom_GetName(side), "RESIGNED"); CountWin(NetRoom_GetResult()); break;
		case NETROOM_EVENT_TIMEOUT:			Notice(NetRoom_GetName(side), "RAN OUT OF TIME"); CountWin(NetRoom_GetResult()); break;
		case NETROOM_EVENT_DRAW_OFFER:
			Notice(NetRoom_GetName(side), "OFFERS A DRAW");
			g_DrawOffered = g_Mode != MODE_WATCH;
			break;
		case NETROOM_EVENT_DRAW_ACCEPTED:	Notice(NULL, "DRAW AGREED"); break;
		case NETROOM_EVENT_DRAW_REFUSED:	Notice(NULL, "DRAW REFUSED"); break;
		case NETROOM_EVENT_REMATCH:			Notice(NetRoom_GetName(side), "WANTS TO PLAY AGAIN"); break;
		case NETROOM_EVENT_PEER_LOST:		g_PeerLost = TRUE; Notice(NetRoom_GetName(side), "LOST CONNECTION"); break;
		case NETROOM_EVENT_PEER_BACK:
			if (g_PeerLost)
				Notice(NetRoom_GetName(side), "IS BACK");
			g_PeerLost = FALSE;
			break;
		case NETROOM_EVENT_PEER_LEFT:
			Notice(NetRoom_GetName(side), "LEFT");
			g_Wins[0] = g_Wins[1] = 0;
			g_WantAgain = FALSE;
			break;
		case NETROOM_EVENT_DESYNC:			Notice(NULL, "THE BOARDS ARE DIFFERENT!"); break;
	}
	if (g_InMenu)
		return;
	if (event == NETROOM_EVENT_START || event == NETROOM_EVENT_SYNC)
		DrawScreen();
	else
	{
		DrawPlayers();
		DrawRoom();
		DrawStatus();
		DrawCursor();
	}
}

//-----------------------------------------------------------------------------
u16 ClockSeconds() { return g_ClockMode == TURNCLOCK_MOVE ? g_MoveSeconds : (u16)g_Minutes * 60; }

//-----------------------------------------------------------------------------
void StartLocal()
{
	ClearBoard();
	g_Turn = 0;
	g_FirstPerson ^= 1;						// Take turns
	g_LocalResult = NETROOM_RESULT_NONE;
	Notice(NULL, "NEW GAME");
	TurnClock_Initialize(g_ClockMode, ClockSeconds(), g_Increment, g_Is50Hz);
	TurnClock_Start(0);
}

//-----------------------------------------------------------------------------
// Return FALSE to go back to the menu
bool StartGame()
{
	TextLog_Initialize(LOG_X, LOG_Y, 18, 15);
	TextLog_SetVisible(FALSE);
	TextInput_Begin(5, SAY_Y, 27, NETROOM_TEXT_SIZE - 1, NULL);
	ClearBoard();
	g_Wins[0] = g_Wins[1] = 0;
	g_LocalResult = NETROOM_RESULT_NONE;
	if (!IS_NET())
	{
		if (g_Mode == MODE_LOCAL)
			AskName("NAME OF THE OTHER PLAYER:", g_Name2);
		u8 first = g_First == NETROOM_FIRST_RANDOM ? Net_Random() & 1 : g_First;
		g_FirstPerson = first ^ 1;			// StartLocal() changes it
		StartLocal();
		return TRUE;
	}
	NetRoom_Config config;
	config.GameId = GAME_ID;
	config.Room = g_Room;
	config.Name = g_Name;
	config.Server = g_Server;
	config.Link = g_Mode == MODE_LAN ? NETROOM_LINK_LAN : NETROOM_LINK_IRC;
	config.Role = g_Mode == MODE_WATCH ? NETROOM_ROLE_OBSERVER : NETROOM_ROLE_PLAYER;
	config.First = g_First;
	config.AllowObservers = g_Observers;
	config.ClockMode = g_ClockMode;
	config.ClockTime = ClockSeconds();
	config.ClockIncrement = g_Increment;
	config.Is50Hz = g_Is50Hz;
	config.Event = OnRoom;
	g_InMenu = TRUE;						// Nothing is drawn until the screen is ready
	bool ok = NetRoom_Join(&config);
	g_InMenu = FALSE;
	if (!ok)
	{
		ClearRows(STATUS_Y, 4);
		DrawField(1, STATUS_Y, 31, NetRoom_GetStatusText());
	}
	return ok;
}

//-----------------------------------------------------------------------------
void PlayLocal(u8 cell)
{
	TurnClock_Switch();
	Place(g_Turn, cell);
	g_Turn ^= 1;
	g_LocalResult = GetBoardResult();
	if (g_LocalResult)
	{
		TurnClock_Stop();
		CountWin(g_LocalResult);
	}
	DrawPlayers();
	DrawStatus();
	DrawCursor();
}

//-----------------------------------------------------------------------------
void Play(u8 cell)
{
	if (!CanPlay() || g_Board[cell] != '.')
		return;
	if (!IS_NET())
	{
		PlayLocal(cell);
		return;
	}
	c8 move[2];
	move[0] = '0' + cell;
	move[1] = 0;
	Place(NetRoom_GetSide(), cell);
	NetRoom_SendMove(move, g_Board);
	CheckNetEnd();
	DrawPlayers();
	DrawStatus();
	DrawCursor();
}

//-----------------------------------------------------------------------------
// The answer to what is being asked: draw or another game
void Accept()
{
	if (IS_NET())
	{
		if (g_DrawOffered)
		{
			g_DrawOffered = FALSE;
			NetRoom_AnswerDraw(TRUE);
		}
		else if (NetRoom_Rematch())
			g_WantAgain = TRUE;
		DrawStatus();
	}
	else if (g_LocalResult)
	{
		StartLocal();
		DrawScreen();
	}
}

//-----------------------------------------------------------------------------
void OpenGameMenu()
{
	g_InMenu = TRUE;
	TextLog_SetVisible(FALSE);
	HideCursor();
	ClearRows(3, 21);
	Menu_Display(PAGE_GAME);
}

//-----------------------------------------------------------------------------
void HandleKey(u8 key)
{
	switch (key)
	{
		case 0: return;
		case TEXTINPUT_KEY_ESC:		OpenGameMenu(); return;
		case TEXTINPUT_KEY_TAB:		Accept(); return;
		case TEXTINPUT_KEY_UP:		if (g_Cursor >= 3) g_Cursor -= 3; break;
		case TEXTINPUT_KEY_DOWN:	if (g_Cursor < 6) g_Cursor += 3; break;
		case TEXTINPUT_KEY_LEFT:	if (g_Cursor % 3) g_Cursor--; break;
		case TEXTINPUT_KEY_RIGHT:	if (g_Cursor % 3 != 2) g_Cursor++; break;
		case TEXTINPUT_KEY_ENTER:
			if (CanChat() && !TextInput_IsEmpty())
			{
				if (NetRoom_SendChat(TextInput_Get()))
				{
					TextLog_Add(NetRoom_GetName(NetRoom_GetSide()), TextInput_Get());
					BeginChat();
				}
				return;
			}
			Play(g_Cursor);
			return;
		case ' ':
			if (!CanChat() || TextInput_IsEmpty())
			{
				Play(g_Cursor);
				return;
			}
			// Falls through: a space in the message
		default:
			if (CanChat())
				TextInput_Handle(key);
			return;
	}
	DrawCursor();
}

//-----------------------------------------------------------------------------
void RunGame()
{
	u8 time = 0;
	g_InMenu = FALSE;
	g_Request = REQ_NONE;
	DrawScreen();
	while (g_Request != REQ_LEAVE)
	{
		Halt();
		if (IS_NET())
			NetRoom_Update();
		else if (TurnClock_Update())
		{
			g_LocalResult = g_Turn ? NETROOM_RESULT_SIDE0 : NETROOM_RESULT_SIDE1;
			CountWin(g_LocalResult);
			TurnClock_Stop();
			Notice(GetName(g_Turn), "RAN OUT OF TIME");
		}
		if (g_InMenu)
		{
			g_Request = REQ_NONE;
			Menu_Update();
			if (g_Request == REQ_CONTINUE)
			{
				g_InMenu = FALSE;
				DrawScreen();
			}
			continue;
		}
		HandleKey(GetKey());
		if (g_InMenu)
			continue;
		if (g_Mode == MODE_CPU && !g_LocalResult && g_Turn != g_FirstPerson)
			PlayLocal(ChooseMove(g_Turn));
		if (!(++time & 15))
		{
			DrawPlayers();
			DrawStatus();
			DrawCursor();
		}
	}
	g_InMenu = FALSE;
	HideCursor();
	NetRoom_Leave();
}

//=============================================================================
// MAIN
//=============================================================================

//-----------------------------------------------------------------------------
void DrawTitle()
{
	ClearRows(0, 24);
	Print_DrawTextAt(2, 1, "NET TIC-TAC-TOE");
	Print_DrawTextAt(2, 2, "AN MSXGL NETWORK DEMO");
}

//-----------------------------------------------------------------------------
void SetupScreen()
{
	VDP_SetMode(VDP_MODE_SCREEN1);
	VDP_SetColor(COLOR_BLACK);
	VDP_EnableVBlank(TRUE);
	VDP_FillVRAM(0xF1, g_ScreenColorLow, g_ScreenColorHigh, 32);
	Print_SetTextFont(g_Font_MGL_Sample8, 0);
	VDP_WriteVRAM(g_Tiles, g_ScreenPatternLow + TILE_X * 8, g_ScreenPatternHigh, sizeof(g_Tiles));
	VDP_FillVRAM(0x71, g_ScreenColorLow + TILE_X / 8, g_ScreenColorHigh, 1);		// Blue
	VDP_FillVRAM(0x91, g_ScreenColorLow + TILE_O / 8, g_ScreenColorHigh, 1);		// Red
	VDP_FillVRAM(0xE1, g_ScreenColorLow + TILE_GRID / 8, g_ScreenColorHigh, 1);		// Gray
	VDP_SetSpriteFlag(VDP_SPRITE_SIZE_8 | VDP_SPRITE_SCALE_2);
	VDP_LoadSpritePattern(g_CursorShape, 0, 1);
	HideCursor();
}

//-----------------------------------------------------------------------------
void main()
{
	#if (IS_ROM_MAPPER(ROM_YAMANOOTO))
	YAMANOOTO_ENABLE(FALSE);	// First of all: while the registers are on, the program cannot be read in 7FFCh-7FFFh
	#endif
	g_Is50Hz = Sys_Is50Hz();
	SetupScreen();
	Net_Copy(g_Room, "TABLE1", NETROOM_ROOM_SIZE);
	Net_Copy(g_Server, NETIRC_DEFAULT_SERVER, NETIRC_SERVER_SIZE);
	g_Name[0] = 0;							// A ROM starts with garbage in the RAM
	g_Name2[0] = 0;
	g_Mode = MODE_CPU;
	g_InMenu = FALSE;
	g_Request = REQ_NONE;
	g_NetTime = 0;
	g_NetDirty = FALSE;
	g_JoyLast = 0;
	g_Level = 1;
	g_First = NETROOM_FIRST_RANDOM;
	g_ClockMode = TURNCLOCK_NONE;
	g_Minutes = 5;
	g_MoveSeconds = 30;
	g_Increment = 5;
	g_Observers = TRUE;

	DrawTitle();
	Print_DrawTextAt(1, STATUS_Y, "LOOKING FOR THE NETWORK...");
	Net_Initialize();
	TextInput_Clear();
	AskName("YOUR NAME:", g_Name);

	Menu_Initialize(g_Menus);
	Menu_SetInputCallback(MenuInput);
	Menu_SetEventCallback(MenuEvent);
	Menu_Display(PAGE_MAIN);
	while (g_Request != REQ_EXIT)
	{
		Halt();
		g_Request = REQ_NONE;
		Menu_Update();
		if (g_Request == REQ_START && StartGame())
		{
			RunGame();
			g_Request = REQ_NONE;
			DrawTitle();
			Menu_Display(PAGE_MAIN);
		}
	}

	// MSX-DOS only
	Net_Shutdown();
#if (TARGET_TYPE == TYPE_DOS)
	__asm
		ld		ix, #0x006C			// INITXT
		ld		iy, (0xFCC0)		// Slot of the BIOS
		call	0x001C				// CALSLT
		ei
	__endasm;
	DOS_Exit0();
#endif
}

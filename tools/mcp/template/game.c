// @NAME@ - network game made from the MSXgl template
//  Each move is a digit from 1 to 9, added to the total. Whoever reaches 31 or more loses.
//  Replace the rules and the screen; keep the structure of OnRoom() and of the main loop.
//─────────────────────────────────────────────────────────────────────────────
#include "msxgl.h"
#include "game/text_input.h"
#include "game/text_log.h"
#include "network/net_irc.h"
#include "network/net_room.h"

#include "font/font_mgl_sample8.h"

// Name of the game and version of its rules: MSX with different ones do not meet
#define GAME_ID				"@ID@"
#define LIMIT				31

u8   g_Total;
c8   g_Snapshot[8];
c8   g_Name[NETROOM_NAME_SIZE];
c8   g_Room[NETROOM_ROOM_SIZE];
c8   g_Server[NETIRC_SERVER_SIZE];

//-----------------------------------------------------------------------------
// The whole state of the game as a text without spaces
const c8* Snapshot()
{
	Net_AppendInt(g_Snapshot, g_Total);
	return g_Snapshot;
}

//-----------------------------------------------------------------------------
void DrawField(u8 y, const c8* text)
{
	VDP_FillVRAM(' ', g_ScreenLayoutLow + y * 32, g_ScreenLayoutHigh, 32);
	Print_DrawTextAt(0, y, text);
}

//-----------------------------------------------------------------------------
void DrawGame()
{
	static const c8* const result[] = { "", "FIRST PLAYER WINS - R: AGAIN", "SECOND PLAYER WINS - R: AGAIN", "DRAW - R: AGAIN" };
	c8 text[33];
	c8 clock[6];
	c8* end = Net_Append(text, "TOTAL ");
	end = Net_AppendInt(end, g_Total);
	end = Net_Append(end, "  OBSERVERS ");
	Net_AppendInt(end, NetRoom_GetObservers());
	DrawField(0, text);
	for (u8 side = 0; side < 2; ++side)
	{
		TurnClock_Format(side, clock);
		end = Net_Append(text, NetRoom_GetTurn() == side ? "> " : "  ");
		end = Net_Append(end, NetRoom_GetName(side));
		*end++ = ' ';
		Net_Append(end, clock);
		DrawField(1 + side, text);
	}
	DrawField(20, NetRoom_GetState() == NETROOM_ENDED ? result[NetRoom_GetResult()] : NetRoom_IsMyTurn() ? "YOUR MOVE: 1 TO 9" : NetRoom_GetStatusText());
}

//-----------------------------------------------------------------------------
// The rules: play a move of any side, which may come from the network
void Play(u8 side, u8 digit)
{
	c8 text[4];
	text[0] = '+';
	text[1] = '0' + digit;
	text[2] = 0;
	g_Total += digit;
	TextLog_Add(NetRoom_GetName(side), text);
}

//-----------------------------------------------------------------------------
// Both MSX must reach the same result by themselves
void CheckEnd(u8 side)
{
	if (g_Total >= LIMIT)
		NetRoom_End(side ? NETROOM_RESULT_SIDE0 : NETROOM_RESULT_SIDE1);
}

//-----------------------------------------------------------------------------
void OnRoom(u8 event, u8 side, const c8* text)
{
	switch (event)
	{
		case NETROOM_EVENT_START:
			g_Total = 0;
			NetRoom_SetSnapshot(Snapshot());
			TextLog_Add(NULL, NetRoom_AreObserversAllowed() ? "* NEW GAME. OTHERS CAN WATCH" : "* NEW GAME");
			break;
		case NETROOM_EVENT_SYNC:			// Observer only
			g_Total = (u8)Net_ParseInt(text);
			break;
		case NETROOM_EVENT_MOVE:
			if (text[0] >= '1' && text[0] <= '9')	// It came from the network: check it
				Play(side, text[0] - '0');
			NetRoom_SetSnapshot(Snapshot());
			CheckEnd(side);
			break;
		case NETROOM_EVENT_CHAT:		TextLog_Add(NetRoom_GetName(side), text); break;
		case NETROOM_EVENT_TIMEOUT:		TextLog_Add(NULL, "* TIME IS OVER"); break;
		case NETROOM_EVENT_REMATCH:		TextLog_Add(NULL, "* R: PLAY AGAIN"); break;
		case NETROOM_EVENT_PEER_LOST:	TextLog_Add(NULL, "* CONNECTION LOST"); break;
		case NETROOM_EVENT_PEER_LEFT:	TextLog_Add(NULL, "* PLAYER LEFT. R: WAIT"); break;
		case NETROOM_EVENT_DESYNC:		TextLog_Add(NULL, "* DIFFERENT GAMES!"); break;
	}
}

//-----------------------------------------------------------------------------
// Ask for a text, with a default
void Ask(const c8* title, c8* text, u8 size)
{
	DrawField(20, title);
	TextInput_Begin(0, 21, 32, size - 1, text);
	TextInput_Draw();
	u8 key;
	do
	{
		Halt();
		key = TextInput_GetKey();
		TextInput_Handle(key);
	}
	while (key != TEXTINPUT_KEY_ENTER);
	Net_Copy(text, TextInput_Get(), size);
	DrawField(21, "");
}

//-----------------------------------------------------------------------------
void main()
{
	#if (IS_ROM_MAPPER(ROM_YAMANOOTO))
	YAMANOOTO_ENABLE(FALSE);	// First of all: while the registers are on, the program cannot be read in 7FFCh-7FFFh
	#endif
	VDP_SetMode(VDP_MODE_SCREEN1);
	VDP_SetColor(COLOR_BLACK);
	VDP_EnableVBlank(TRUE);
	VDP_FillVRAM(0xF1, g_ScreenColorLow, g_ScreenColorHigh, 32);
	Print_SetTextFont(g_Font_MGL_Sample8, 0);
	VDP_FillVRAM(' ', g_ScreenLayoutLow, g_ScreenLayoutHigh, 768);

	// A ROM starts with garbage in the RAM: give a value to every variable
	Net_Copy(g_Name, "PLAYER", sizeof(g_Name));
	Net_Copy(g_Room, "TABLE1", sizeof(g_Room));
	Net_Copy(g_Server, NETIRC_DEFAULT_SERVER, sizeof(g_Server));
	g_Total = 0;

	DrawField(20, "LOOKING FOR THE NETWORK...");
	Net_Initialize();
	TextInput_Clear();
	Ask("NAME:", g_Name, sizeof(g_Name));
	Ask("ROOM:", g_Room, sizeof(g_Room));
	Ask("SERVER:", g_Server, sizeof(g_Server));

	NetRoom_Config config;
	config.GameId = GAME_ID;
	config.Room = g_Room;
	config.Name = g_Name;
	config.Server = g_Server;
	config.Link = NETROOM_LINK_IRC;
	config.Role = NETROOM_ROLE_PLAYER;
	config.First = NETROOM_FIRST_RANDOM;
	config.AllowObservers = TRUE;
	config.ClockMode = TURNCLOCK_CHESS;
	config.ClockTime = 5 * 60;
	config.ClockIncrement = 5;
	config.Is50Hz = Sys_Is50Hz();
	config.Event = OnRoom;
	TextLog_Initialize(0, 4, 18, 15);
	bool ok = NetRoom_Join(&config);

	u8 key = 0;
	u8 time = 0;
	while (key != TEXTINPUT_KEY_ESC)
	{
		Halt();
		NetRoom_Update();
		key = TextInput_GetKey();
		if (key >= '1' && key <= '9' && NetRoom_IsMyTurn())
		{
			c8 move[2];
			move[0] = key;
			move[1] = 0;
			u8 side = NetRoom_GetSide();
			Play(side, key - '0');
			NetRoom_SendMove(move, Snapshot());
			CheckEnd(side);
		}
		else if (key == 'r' || key == 'R')
			NetRoom_Rematch();
		else if (key == 'h' || key == 'H')
			NetRoom_SendChat("HELLO!");
		if (!(++time & 15))
			DrawGame();
	}
	if (ok)
		NetRoom_Leave();
	Net_Shutdown();							// Before going back to MSX-DOS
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

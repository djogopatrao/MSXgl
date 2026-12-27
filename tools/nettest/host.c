// The network modules compiled for the PC, with a minimal game: the board is the list of the last moves.
#include <stdio.h>
#include <string.h>
#include "network/net_driver.h"
#include "network/net_irc.h"
#include "network/net_room.h"

#define EXPORT __attribute__((visibility("default")))

void fw_passo(unsigned us);
u8 fw_ler(int data);
void fw_escrever(int data, u8 v);

int g_HostUnapi;
static unsigned long long s_Us;
static int s_Slow;

void Host_Spend(unsigned us) { s_Us += us; fw_passo(us); }
u16 Host_Ticks() { Host_Spend(40); return (u16)(s_Us * 60 / 1000000); }

u8   Pico_GetState() { Host_Spend(40); return g_HostUnapi ? 0xFF : fw_ler(0); }
u8   Pico_Read() { return g_HostUnapi ? 0xFF : fw_ler(1); }
void Pico_Write(u8 v) { if (!g_HostUnapi) fw_escrever(1, v); }
void Pico_Command(u8 v) { Host_Spend(40); if (!g_HostUnapi) fw_escrever(0, v); }

static c8 s_Board[32], s_Log[8192];

static void Log(const char* fmt, int side, const c8* text)
{
	size_t n = strlen((char*)s_Log);
	if (n > sizeof(s_Log) - 200)
		n = 0;
	snprintf((char*)s_Log + n, 200, fmt, side, text);
}

#ifdef HOST_NETTAC

// The rules of projects/nettac, for opponent.py
#define GAME_ID		"TTT1"
#define NEW_BOARD	"........."

static bool Play(u8 side, const c8* move)
{
	u8 cell = move[0] - '0';
	if (cell > 8 || s_Board[cell] != '.')
		return FALSE;
	s_Board[cell] = side ? 'O' : 'X';
	return TRUE;
}

static void CheckEnd(int side, const c8* move)
{
	static const u8 lines[8][3] = { {0,1,2}, {3,4,5}, {6,7,8}, {0,3,6}, {1,4,7}, {2,5,8}, {0,4,8}, {2,4,6} };
	for (int i = 0; i < 8; ++i)
	{
		c8 c = s_Board[lines[i][0]];
		if (c != '.' && c == s_Board[lines[i][1]] && c == s_Board[lines[i][2]])
		{
			NetRoom_End(c == 'X' ? NETROOM_RESULT_SIDE0 : NETROOM_RESULT_SIDE1);
			return;
		}
	}
	if (!strchr((char*)s_Board, '.'))
		NetRoom_End(NETROOM_RESULT_DRAW);
}

#else

#define GAME_ID		"TEST1"
#define NEW_BOARD	"="

static bool Play(u8 side, const c8* move)
{
	size_t n = strlen((char*)s_Board);
	if (n >= 30)
		memmove(s_Board, s_Board + 1, n--);
	s_Board[n] = move[0];
	s_Board[n + 1] = 0;
	return TRUE;
}

static void CheckEnd(int side, const c8* move)
{
	if (move[0] == 'W')
		NetRoom_End(side ? NETROOM_RESULT_SIDE1 : NETROOM_RESULT_SIDE0);
	else if (move[0] == 'D')
		NetRoom_End(NETROOM_RESULT_DRAW);
}

#endif

static void OnRoom(u8 event, u8 side, const c8* text)
{
	static const char* const name[] = { "STATE", "START", "SYNC", "MOVE", "CHAT", "RESIGN", "TIMEOUT", "OFFER", "ACCEPTED", "REFUSED",
		"REMATCH", "OBSERVERS", "LOST", "BACK", "LEFT", "DESYNC" };
	if (event != NETROOM_EVENT_STATE)
	{
		char fmt[40];
		snprintf(fmt, sizeof(fmt), "%s %%d %%s\n", name[event]);
		Log(fmt, side, text);
	}
	if (event == NETROOM_EVENT_START)
	{
		strcpy((char*)s_Board, NEW_BOARD);
		NetRoom_SetSnapshot(s_Board);
	}
	else if (event == NETROOM_EVENT_SYNC)
		strcpy((char*)s_Board, (char*)text);
	else if (event == NETROOM_EVENT_MOVE)
	{
		Play(side, text);
		NetRoom_SetSnapshot(s_Board);
		CheckEnd(side, text);
	}
}

EXPORT int ht_start(int seed, int unapi) { g_HostUnapi = unapi; g_Net.Seed = (u16)seed; return Net_Initialize(); }
EXPORT int ht_join(int link, int role, const char* room, const char* name, const char* server, int observers, int clock, int time, int inc, int first)
{
	NetRoom_Config c = { (c8*)GAME_ID, (c8*)room, (c8*)name, (c8*)server, link, role, first, observers, clock, inc, time, FALSE, OnRoom };
	return NetRoom_Join(&c);
}
EXPORT void ht_leave() { NetRoom_Leave(); }
EXPORT void ht_step(unsigned us)
{
	unsigned long long end = s_Us + us;
	while (s_Us < end)
	{
		Host_Spend(400);
		NetRoom_Update();
	}
}
EXPORT int ht_move(const char* m)
{
	c8 copy[2] = { m[0], 0 };
	if (!NetRoom_IsMyTurn() || !Play(NetRoom_GetSide(), copy))
		return 0;
	int ok = NetRoom_SendMove(copy, s_Board);
	CheckEnd(NetRoom_GetSide(), copy);
	return ok;
}
EXPORT int ht_say(const char* t) { return NetRoom_SendChat((c8*)t); }
EXPORT int ht_resign() { return NetRoom_Resign(); }
EXPORT int ht_offer() { return NetRoom_OfferDraw(); }
EXPORT int ht_answer(int yes) { return NetRoom_AnswerDraw(yes); }
EXPORT int ht_rematch() { return NetRoom_Rematch(); }
EXPORT int ht_state() { return NetRoom_GetState(); }
EXPORT int ht_side() { return NetRoom_GetSide(); }
EXPORT int ht_turn() { return NetRoom_GetTurn(); }
EXPORT int ht_myturn() { return NetRoom_IsMyTurn(); }
EXPORT int ht_result() { return NetRoom_GetResult(); }
EXPORT int ht_observers() { return NetRoom_GetObservers(); }
EXPORT int ht_watchable() { return NetRoom_AreObserversAllowed(); }
EXPORT int ht_clock(int side) { return TurnClock_Get(side); }
EXPORT int ht_clockmode() { return TurnClock_GetMode(); }
EXPORT int ht_netstatus() { return Net_GetStatus(); }
EXPORT int ht_encrypted() { return NetIRC_IsEncrypted(); }
EXPORT int ht_server(const char* s) { return NetIRC_CheckServer((c8*)s); }
EXPORT const char* ht_name(int side) { return (const char*)NetRoom_GetName(side); }
EXPORT const char* ht_nick() { return (const char*)NetIRC_GetNick(); }
EXPORT const char* ht_status() { return (const char*)NetRoom_GetStatusText(); }
EXPORT const char* ht_board() { return (const char*)s_Board; }
EXPORT const char* ht_log() { return (const char*)s_Log; }
EXPORT void ht_clearlog() { s_Log[0] = 0; }

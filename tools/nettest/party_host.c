// network/net_party compiled for the PC, with a small game: the state has a number, the last input of
// each player and a pattern that shows if a byte is wrong.
#include <stdio.h>
#include <string.h>
#include "network/net_driver.h"
#include "network/net_party.h"

#define EXPORT __attribute__((visibility("default")))

void fw_passo(unsigned us);
u8 fw_ler(int data);
void fw_escrever(int data, u8 v);

int g_HostUnapi;
static unsigned long long s_Us;
static c8 s_Log[16384];
static u16 s_Step, s_Inputs[NETPARTY_PLAYERS], s_Mine, s_LastState, s_States, s_Bad;
static int s_Size = NETPARTY_STATE_SIZE, s_Silent;
static unsigned long long s_Busy, s_Longest;

void Host_Spend(unsigned us) { s_Us += us; fw_passo(us); }
u16 Host_Ticks() { Host_Spend(40); return (u16)(s_Us * 60 / 1000000); }

u8   Pico_GetState() { Host_Spend(40); return g_HostUnapi ? 0xFF : fw_ler(0); }
u8   Pico_Read() { return g_HostUnapi ? 0xFF : fw_ler(1); }
void Pico_Write(u8 v) { if (!g_HostUnapi) fw_escrever(1, v); }
void Pico_Command(u8 v) { Host_Spend(40); if (!g_HostUnapi) fw_escrever(0, v); }

static void OnParty(u8 event, u8 slot, const u8* data, u8 size)
{
	static const char* const name[] = { "ROOMS", "REFUSED", "ENTERED", "PLAYERS", "START", "", "", "CHAT", "GAME", "LOST", "BACK", "LEFT", "ENDED" };
	if (event == NETPARTY_EVENT_INPUT)
	{
		u16 n = data[0] | data[1] << 8;
		if (size != NETPARTY_INPUT_SIZE || data[15] != (u8)(n * 7 + slot))
			s_Bad++;
		s_Inputs[slot] = n;
	}
	else if (event == NETPARTY_EVENT_STATE)
	{
		u16 n = data[0] | data[1] << 8;
		if (n <= s_LastState)
			s_Bad++;									// An old one
		for (int i = 2 + 2 * NETPARTY_PLAYERS; i < size; ++i)
			if (data[i] != (u8)(n + i))
				s_Bad++;
		s_LastState = n;
		s_States++;
		for (int i = 0; i < NETPARTY_PLAYERS; ++i)
			s_Inputs[i] = data[2 + i * 2] | data[3 + i * 2] << 8;
	}
	else
	{
		size_t n = strlen((char*)s_Log);
		if (n > sizeof(s_Log) - 200)
			n = 0;
		snprintf((char*)s_Log + n, 200, "%s %d %.*s\n", name[event], slot, size, data);
		if (event == NETPARTY_EVENT_START)
		{
			s_LastState = 0;
			s_Step = 0;
		}
	}
}

static void Game()
{
	u8 data[256];
	if (NetParty_GetStatus() != NETPARTY_MATCH || s_Silent)
		return;
	if (!NetParty_IsHost())
	{
		s_Mine++;
		memset(data, 0, 16);
		data[0] = (u8)s_Mine;
		data[1] = (u8)(s_Mine >> 8);
		data[15] = (u8)(s_Mine * 7 + NetParty_GetSlot());
		NetParty_SendInput(data, NETPARTY_INPUT_SIZE);
		return;
	}
	s_Step++;
	data[0] = (u8)s_Step;
	data[1] = (u8)(s_Step >> 8);
	for (int i = 0; i < NETPARTY_PLAYERS; ++i)
	{
		data[2 + i * 2] = (u8)s_Inputs[i];
		data[3 + i * 2] = (u8)(s_Inputs[i] >> 8);
	}
	for (int i = 2 + 2 * NETPARTY_PLAYERS; i < s_Size; ++i)
		data[i] = (u8)(s_Step + i);
	NetParty_SendState(data, s_Size);
}

EXPORT int ht_start(int seed, int unapi) { g_HostUnapi = unapi; g_Net.Seed = (u16)seed; return Net_Initialize(); }
EXPORT int ht_open(const char* game, const char* name) { return NetParty_Open((c8*)game, (c8*)name, OnParty); }
EXPORT void ht_setname(const char* name) { NetParty_SetName((c8*)name); }
EXPORT int ht_caps() { return g_Net.Caps; }
EXPORT int ht_create(const char* room, const char* options) { u8 o[8]; memcpy(o, options, 8); return NetParty_Create((c8*)room, o); }
EXPORT int ht_join(int i) { return NetParty_Join(i); }
EXPORT void ht_leave() { NetParty_Leave(); }
EXPORT void ht_close() { NetParty_Close(); }
EXPORT int ht_begin() { return NetParty_Start(); }
EXPORT void ht_finish() { NetParty_Finish(); }
EXPORT int ht_chat(const char* t) { return NetParty_SendChat((c8*)t); }
EXPORT int ht_event(const char* t) { return NetParty_SendEvent((u8*)t, (u8)strlen(t)); }
EXPORT int ht_status() { return NetParty_GetStatus(); }
EXPORT int ht_slot() { return NetParty_GetSlot(); }
EXPORT int ht_lost(int i) { return NetParty_IsLost(i); }
EXPORT int ht_playing(int i) { return NetParty_IsPlaying(i); }
EXPORT const char* ht_name(int i) { return NetParty_IsPlaying(i) ? (const char*)NetParty_GetName(i) : ""; }
EXPORT int ht_option(int i) { return NetParty_GetOptions()[i]; }
EXPORT int ht_input(int i) { return s_Inputs[i]; }
EXPORT int ht_mine() { return s_Mine; }
EXPORT int ht_states() { return s_States; }
EXPORT int ht_step_number() { return s_Step; }
EXPORT int ht_bad() { return s_Bad; }
EXPORT int ht_longest() { return (int)s_Longest; }
EXPORT void ht_silent(int yes) { s_Silent = yes; }
EXPORT void ht_size(int size) { s_Size = size; }
EXPORT void ht_stall(unsigned us) { Host_Spend(us); }
EXPORT int ht_rooms() { return NetParty_GetRoomCount(); }
EXPORT const char* ht_room(int i)
{
	static char t[100];
	const NetParty_Room* r = NetParty_GetRoom(i);
	snprintf(t, sizeof(t), "%s|%s|%d/%d|%d|%.8s", r->Name, r->Host, r->Players, r->Max, r->Refusal, r->Options);
	return t;
}
EXPORT const char* ht_log() { return (const char*)s_Log; }
EXPORT void ht_clearlog() { s_Log[0] = 0; }
// One frame of the game for each 1/60 s: the update, and each three a step
EXPORT void ht_step(unsigned us)
{
	static unsigned long long frame;
	unsigned long long end = s_Us + us;
	while (s_Us < end)
	{
		if (s_Us * 60 / 1000000 != frame)
		{
			frame = s_Us * 60 / 1000000;
			unsigned long long t = s_Us;
			NetParty_Update();
			if (s_Us - t > s_Longest)
				s_Longest = s_Us - t;
			if (frame % 3 == 0)
				Game();
		}
		else
			Host_Spend(400);
	}
}

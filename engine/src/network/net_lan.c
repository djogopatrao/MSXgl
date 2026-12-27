// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Two players in the local network, without a server
//─────────────────────────────────────────────────────────────────────────────
// Each room has a UDP port, taken from its tag. Who enters says HELLO to everybody each second; the
// device keeps the first one heard. Datagram: "GL", version, type, session of who sends (2), session
// of the other one (2, 0 = still unknown), content.
//─────────────────────────────────────────────────────────────────────────────
#include "network/net_lan.h"

#define LAN_VERSION			1
#define TYPE_HELLO			1		// Content: tag, 0, nick, 0
#define TYPE_TEXT			2
#define TYPE_ALIVE			3
#define TYPE_BYE			4
#define HEADER				8

#define ALIVE_TIME			NET_SECONDS(1)
#define DROP_TIME			NET_SECONDS(8)
#define FORGET_TIME			NET_SECONDS(120)
#define CONFIRM_TIME		NET_SECONDS(5)
#define STRANGER_TIME		NET_SECONDS(2)

enum { STEP_SEARCH, STEP_HEARD, STEP_LINKED };	// HEARD: I know who it is, but it does not know me yet

static struct
{
	u8  Step;
	bool Dropped, Stranger;
	u16 Port, Me, Peer, Old;				// Old: session of who has just left; late packets may arrive
	u16 Tick, Sent, Heard, Start, StrangerTime;
	NetLink_EventCB Event;
	c8  Tag[32];
	c8  Nick[NET_NICK_SIZE];
	c8  PeerNick[NET_NICK_SIZE];
	u8  Out[HEADER + 210];
} s_LAN;
// Outside the structure to have a value from the start: the start code of a ROM does not clear the RAM
static u8 s_State = NETLINK_OFF;

//-----------------------------------------------------------------------------
static void NetLAN_Put(u8 type, const c8* a, const c8* b)
{
	u8* out = s_LAN.Out;
	u16 peer = s_LAN.Step == STEP_SEARCH ? 0 : s_LAN.Peer;
	out[0] = 'G';
	out[1] = 'L';
	out[2] = LAN_VERSION;
	out[3] = type;
	out[4] = (u8)s_LAN.Me;
	out[5] = (u8)(s_LAN.Me >> 8);
	out[6] = (u8)peer;
	out[7] = (u8)(peer >> 8);
	c8* end = Net_Append((c8*)out + HEADER, a);
	if (b)
		end = Net_Append(end + 1, b) + 1;
	Net_UDP_Send(out, (u8)((u8*)end - out));
	s_LAN.Sent = NET_TICKS();
}

//-----------------------------------------------------------------------------
static void NetLAN_NewSession()
{
	u16 old = s_LAN.Me;
	do
		s_LAN.Me = ((u16)Net_Random() << 8) | Net_Random();
	while (!s_LAN.Me || s_LAN.Me == old);
}

//-----------------------------------------------------------------------------
// Listen to everybody again
static void NetLAN_Search()
{
	s_LAN.Step = STEP_SEARCH;
	s_LAN.Stranger = FALSE;
	s_LAN.Dropped = FALSE;
	Net_UDP_Open(s_LAN.Port);
	s_LAN.Sent = NET_TICKS() - ALIVE_TIME;
}

//-----------------------------------------------------------------------------
static void NetLAN_Forget()
{
	bool linked = s_LAN.Step == STEP_LINKED;
	s_LAN.Old = s_LAN.Peer;
	NetLAN_NewSession();
	NetLAN_Search();
	if (linked)
		s_LAN.Event(NETLINK_EVENT_LEFT, s_LAN.PeerNick, g_NetNoText, FALSE);
}

//-----------------------------------------------------------------------------
static void NetLAN_Confirm()
{
	if (s_LAN.Step != STEP_HEARD)
		return;
	s_LAN.Step = STEP_LINKED;
	s_LAN.Dropped = FALSE;
	s_LAN.Event(NETLINK_EVENT_JOINED, s_LAN.PeerNick, g_NetNoText, FALSE);
}

//-----------------------------------------------------------------------------
static void NetLAN_Hello(u16 from, u16 to, u8 size)
{
	const c8* tag = (c8*)g_NetBuffer + HEADER;
	u8 n = HEADER;
	while (n < size && g_NetBuffer[n])
		n++;
	const c8* nick = (c8*)g_NetBuffer + n + 1;
	if (n + 1 >= size || Net_Compare(tag, s_LAN.Tag) || !*nick || from == s_LAN.Old || from == s_LAN.Me)
	{
		// The same session by chance: choose another one
		if (from == s_LAN.Me && s_LAN.Step == STEP_SEARCH)
			NetLAN_NewSession();
		s_LAN.Stranger = TRUE;
		return;
	}
	if (s_LAN.Step != STEP_SEARCH && from != s_LAN.Peer)
	{
		// The other MSX was restarted
		if (s_LAN.Step == STEP_LINKED)
			s_LAN.Event(NETLINK_EVENT_LEFT, s_LAN.PeerNick, g_NetNoText, FALSE);
		s_LAN.Step = STEP_SEARCH;
	}
	if (s_LAN.Step == STEP_SEARCH)
	{
		s_LAN.Peer = from;
		Net_Copy(s_LAN.PeerNick, nick, NET_NICK_SIZE);
		s_LAN.Step = STEP_HEARD;
		s_LAN.Start = NET_TICKS();
	}
	if (to == s_LAN.Me)
		NetLAN_Confirm();
	else
		NetLAN_Put(TYPE_HELLO, s_LAN.Tag, s_LAN.Nick);
}

//-----------------------------------------------------------------------------
static void NetLAN_Packet(u8 size, u16 now)
{
	if (size < HEADER || g_NetBuffer[0] != 'G' || g_NetBuffer[1] != 'L' || g_NetBuffer[2] != LAN_VERSION)
	{
		s_LAN.Stranger = TRUE;
		return;
	}
	u16 from = g_NetBuffer[4] | ((u16)g_NetBuffer[5] << 8);
	u16 to = g_NetBuffer[6] | ((u16)g_NetBuffer[7] << 8);
	u8 type = g_NetBuffer[3];
	if (type == TYPE_HELLO)
		NetLAN_Hello(from, to, size);
	if (s_LAN.Step == STEP_SEARCH || from != s_LAN.Peer || (type != TYPE_HELLO && to != s_LAN.Me))
	{
		s_LAN.Stranger = TRUE;
		return;
	}
	s_LAN.Heard = now;
	if (type == TYPE_HELLO)
		return;
	NetLAN_Confirm();
	if (s_LAN.Dropped)
	{
		s_LAN.Dropped = FALSE;
		s_LAN.Event(NETLINK_EVENT_JOINED, s_LAN.PeerNick, g_NetNoText, FALSE);
	}
	if (type == TYPE_BYE)
		NetLAN_Forget();
	else if (type == TYPE_TEXT)
		s_LAN.Event(NETLINK_EVENT_MESSAGE, s_LAN.PeerNick, (c8*)g_NetBuffer + HEADER, TRUE);
}

//-----------------------------------------------------------------------------
bool NetLAN_Open(const c8* tag, const c8* nick, NetLink_EventCB cb)
{
	NetLAN_Close();
	if (Net_GetBackend() == NET_BACKEND_NONE)
		return FALSE;
	Net_Copy(s_LAN.Tag, tag, sizeof(s_LAN.Tag));
	Net_Copy(s_LAN.Nick, nick, NET_NICK_SIZE);
	s_LAN.Event = cb;
	s_LAN.Port = 5381;
	while (*tag)
		s_LAN.Port = s_LAN.Port * 33 + (*tag++ & 0xDF);
	s_LAN.Port = 45000u + (s_LAN.Port & 0x3FFF);
	s_LAN.Old = 0;
	NetLAN_NewSession();
	NetLAN_Search();
	s_State = NETLINK_CONNECTING;
	return TRUE;
}

//-----------------------------------------------------------------------------
void NetLAN_Close()
{
	if (s_State == NETLINK_OFF)
		return;
	// A few times: it may be lost
	for (u8 i = 0; i < 3 && s_LAN.Step == STEP_LINKED; ++i)
	{
		NetLAN_Put(TYPE_BYE, "", NULL);
		u16 t = NET_TICKS();
		while ((u16)(NET_TICKS() - t) < 8) {}
	}
	Net_UDP_Close();
	s_State = NETLINK_OFF;
}

//-----------------------------------------------------------------------------
void NetLAN_Update()
{
	u16 now = NET_TICKS();
	if (s_State == NETLINK_OFF || now == s_LAN.Tick)
		return;
	s_LAN.Tick = now;
	for (u8 i = 0; i < 4; ++i)
	{
		u8 size = Net_UDP_Receive();
		if (!size)
			break;
		NetLAN_Packet(size, now);
		if (s_State == NETLINK_OFF)
			return;
	}
	if (!Net_UDP_IsReady())
	{
		if (s_State == NETLINK_READY)
		{
			s_State = NETLINK_RETRY;
			s_LAN.Event(NETLINK_EVENT_LOST, "", g_NetNoText, FALSE);
		}
	}
	else if (s_State != NETLINK_READY)
	{
		s_State = NETLINK_READY;
		s_LAN.Event(NETLINK_EVENT_READY, "", g_NetNoText, FALSE);
	}
	if (s_LAN.Step == STEP_LINKED)
	{
		u16 silence = now - s_LAN.Heard;
		if (silence >= FORGET_TIME)
		{
			NetLAN_Forget();
			s_LAN.Old = 0;						// It may come back with the same session
			return;
		}
		if (silence >= DROP_TIME && !s_LAN.Dropped)
		{
			s_LAN.Dropped = TRUE;
			s_LAN.Event(NETLINK_EVENT_DROPPED, s_LAN.PeerNick, g_NetNoText, FALSE);
		}
	}
	else if (s_LAN.Step == STEP_HEARD)
	{
		if ((u16)(now - s_LAN.Start) >= CONFIRM_TIME + (s_LAN.Me & 127))
			NetLAN_Search();
	}
	else if (!s_LAN.Stranger)
		s_LAN.StrangerTime = now;
	else if ((u16)(now - s_LAN.StrangerTime) >= STRANGER_TIME)
	{
		// The device only listens to one, and it is not from this room
		s_LAN.Old = 0;
		NetLAN_Search();
	}
	if (s_State == NETLINK_READY && (u16)(now - s_LAN.Sent) >= ALIVE_TIME)
	{
		if (s_LAN.Step == STEP_LINKED)
			NetLAN_Put(TYPE_ALIVE, "", NULL);
		else
		{
			NetLAN_Put(TYPE_HELLO, s_LAN.Tag, s_LAN.Nick);
			s_LAN.Sent -= Net_Random() & 15;
		}
	}
}

//-----------------------------------------------------------------------------
void NetLAN_Send(const c8* text)
{
	if (s_State == NETLINK_READY && s_LAN.Step == STEP_LINKED)
		NetLAN_Put(TYPE_TEXT, text, NULL);
}

//-----------------------------------------------------------------------------
u8 NetLAN_GetState() { return s_State; }

//-----------------------------------------------------------------------------
const c8* NetLAN_GetStatusText()
{
	return s_State == NETLINK_READY ? "CONNECTED" : "WAITING FOR WIFI";
}

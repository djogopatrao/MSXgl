// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  One IRC channel, for games over the internet
//─────────────────────────────────────────────────────────────────────────────
// PicoVerse 2350: the cartridge runs the client (encryption, PING, reconnection).
// UNAPI: the MSX runs it, here, over a TCP connection, with the same behavior.
//─────────────────────────────────────────────────────────────────────────────
#include "network/net_irc.h"
#include "network/net_driver.h"

#if ((NET_USE_PICO) && (NET_USE_UNAPI))
	#define IS_PICO()		(g_Net.Backend == NET_BACKEND_PICO)
#elif (NET_USE_PICO)
	#define IS_PICO()		(TRUE)
#else
	#define IS_PICO()		(FALSE)
#endif

// Reasons of the firmware, also used here
enum { WHY_NONE, WHY_DNS, WHY_CONNECT, WHY_TLS, WHY_CERTIFICATE, WHY_DROPPED, WHY_SILENT, WHY_REFUSED, WHY_KICKED, WHY_MODULE, WHY_PARAM };

static struct
{
	u16 Number;						// Answer of the server that refused me
	u16 Tick, Time;
	u16 Port;
	bool Encrypted, WiFi;
	NetLink_EventCB Event;
	c8  Host[NETIRC_SERVER_SIZE];
	c8  Nick[NET_NICK_SIZE];
	c8  Channel[32];
	c8  Status[40];
} s_IRC;
// Outside the structure to have a value from the start: the start code of a ROM does not clear the RAM
static u8 s_State = NETLINK_OFF;
static u8 s_Why = WHY_NONE;

//-----------------------------------------------------------------------------
// Split an address. Return 0 = invalid, 1 = plain, 2 = encrypted, 3 = encrypted if possible
static u8 NetIRC_ParseServer(const c8* server, c8* host, u16* port)
{
	u8 mode = 3, n = 0;
	if (Net_StartsWith(server, "irc://"))
	{
		mode = 1;
		server += 6;
	}
	else if (Net_StartsWith(server, "ircs://"))
	{
		mode = 2;
		server += 7;
	}
	*port = 0;
	while (*server && *server != ':' && *server != '/')
	{
		if (*server <= ' ' || *server == ',' || *server > '~' || n >= NETIRC_SERVER_SIZE - 1)
			return 0;
		host[n++] = *server++;
	}
	host[n] = 0;
	if (*server == ':')
	{
		*port = Net_ParseInt(++server);
		if (!*port)
			return 0;
		while (*server >= '0' && *server <= '9')
			server++;
	}
	if (*server == '/')
		server++;
	return n && !*server ? mode : 0;
}

//-----------------------------------------------------------------------------
bool NetIRC_CheckServer(const c8* server)
{
	u16 port;
	return NetIRC_ParseServer(server, (c8*)g_NetBuffer, &port) != 0;
}

//-----------------------------------------------------------------------------
static void NetIRC_Lost()
{
	if (s_State == NETLINK_READY)
	{
		s_State = NETLINK_RETRY;
		s_IRC.Event(NETLINK_EVENT_LOST, "", g_NetNoText, FALSE);
	}
}

//-----------------------------------------------------------------------------
static void NetIRC_Failed()
{
	s_State = NETLINK_FAILED;
	s_IRC.Event(NETLINK_EVENT_FAILED, "", g_NetNoText, FALSE);
}

//-----------------------------------------------------------------------------
// Message of from to target, which is the channel or me
static void NetIRC_Message(const c8* from, const c8* target, c8* text)
{
	bool isPrivate = !Net_Compare(target, s_IRC.Nick);
	if (!*from || *text == 1 || (!isPrivate && Net_Compare(target, s_IRC.Channel)))
		return;
	s_IRC.Event(NETLINK_EVENT_MESSAGE, from, text, isPrivate);
}

//-----------------------------------------------------------------------------
static void NetIRC_Quit(const c8* from, const c8* why)
{
	bool onPurpose = Net_StartsWith(why, "Quit") || Net_StartsWith(why, "Client Quit");
	s_IRC.Event(onPurpose ? NETLINK_EVENT_LEFT : NETLINK_EVENT_DROPPED, from, g_NetNoText, FALSE);
}

//=============================================================================
// CLIENT IN THE CARTRIDGE
//=============================================================================
#if (NET_USE_PICO)

// States of the firmware are those of NETLINK_STATE
static void NetIRC_PicoOpen()
{
	Pico_Command(PICO_CMD_CLEAR);
	Pico_Wait();
	Pico_Write(s_IRC.Encrypted ? 3 : 0);		// Encrypted, refusing an invalid certificate
	Pico_Write((u8)s_IRC.Port);
	Pico_Write((u8)(s_IRC.Port >> 8));
	Pico_WriteText(s_IRC.Host);
	Pico_Write(0);
	Pico_WriteText(s_IRC.Nick);
	Pico_Write(0);
	Pico_WriteText(s_IRC.Channel);
	Pico_Command(PICO_CMD_IRC);
	Pico_Wait();
}

//-----------------------------------------------------------------------------
static void NetIRC_PicoState()
{
	Pico_Command(PICO_CMD_IRC_STATE);
	u8 state = Pico_Read();
	s_Why = Pico_Read();
	s_IRC.Number = Pico_Read();
	s_IRC.Number |= (u16)Pico_Read() << 8;
	for (u8 i = 0; i < NET_NICK_SIZE; ++i)
	{
		u8 c = Pico_Read();
		if (state == NETLINK_READY)
			s_IRC.Nick[i] = c;					// Changed by the cartridge if it was taken
	}
	if (state == NETLINK_FAILED)
	{
		NetIRC_Failed();
		return;
	}
	if (state != NETLINK_READY)
	{
		NetIRC_Lost();
		s_State = state ? state : NETLINK_CONNECTING;
	}
	else if (s_State != NETLINK_READY)
	{
		s_State = NETLINK_READY;
		s_IRC.Event(NETLINK_EVENT_READY, "", g_NetNoText, FALSE);
	}
}

//-----------------------------------------------------------------------------
// A packet has its type and texts separated by 0
static void NetIRC_PicoPacket(u8 size)
{
	c8* last = (c8*)g_NetBuffer + size;
	c8* a = (c8*)g_NetBuffer + 1;
	c8* b = a;
	while (*b)
		b++;
	if (b < last)
		b++;
	c8* c = b;
	while (*c)
		c++;
	if (c < last)
		c++;
	switch (g_NetBuffer[0])
	{
		case 'M': NetIRC_Message(a, b, c); break;
		case 'E': s_IRC.Event(NETLINK_EVENT_JOINED, a, g_NetNoText, FALSE); break;
		case 'S': s_IRC.Event(NETLINK_EVENT_LEFT, a, g_NetNoText, FALSE); break;
		case 'Q': NetIRC_Quit(a, b); break;
		case 'X': s_IRC.Event(NETLINK_EVENT_MISSING, a, g_NetNoText, FALSE); break;
	}
}

//-----------------------------------------------------------------------------
static void NetIRC_PicoUpdate(u16 now)
{
	u8 state = Pico_GetState();
	s_IRC.WiFi = (state & PICO_WIFI) != 0;
	if (((state & PICO_PEER) != 0) != (s_State == NETLINK_READY) || (u16)(now - s_IRC.Time) >= 15)
	{
		s_IRC.Time = now;
		NetIRC_PicoState();
	}
	for (u8 i = 0; i < 4 && s_State != NETLINK_FAILED && s_State != NETLINK_OFF; ++i)
	{
		u8 size = Pico_ReadPacket();
		if (!size)
			break;
		NetIRC_PicoPacket(size);
	}
}

#endif // NET_USE_PICO

//=============================================================================
// CLIENT IN THE MSX
//=============================================================================
#if (NET_USE_UNAPI)

#define JOIN_TIME			NET_SECONDS(60)
#define PING_TIME			NET_SECONDS(90)
#define SILENCE_TIME		NET_SECONDS(150)
#define NICK_TIME			NET_SECONDS(10)

static struct
{
	bool Asked, WasIn, NickBusy;
	u8  Tries, Second;						// Second: ticks; Wait: seconds to the next try
	u8  Wait;
	u16 Heard, Checked, NickTime;
	u16 Size;
	c8  Line[400];							// Longer lines are cut: they are not from a game
	c8  Out[256];
} s_Client;

//-----------------------------------------------------------------------------
static void NetIRC_Put(const c8* a, const c8* b, const c8* c, const c8* d)
{
	c8* end = Net_Append(s_Client.Out, a);
	end = Net_Append(end, b);
	end = Net_Append(end, c);
	end = Net_Append(end, d);
	end = Net_Append(end, "\r\n");
	Unapi_TCP_Send(s_Client.Out, (u16)(end - s_Client.Out));
}

//-----------------------------------------------------------------------------
static void NetIRC_TcpOpen()
{
	s_State = NETLINK_CONNECTING;
	s_Client.Size = 0;
	s_Client.Asked = FALSE;
	s_Client.NickBusy = FALSE;
	Unapi_TCP_Open(s_IRC.Host, s_IRC.Port);
	s_IRC.Time = NET_TICKS();					// Unapi_TCP_Open() may have taken long
}

//-----------------------------------------------------------------------------
// The connection is no good: wait and try again
static void NetIRC_TcpRetry(u8 why)
{
	static const u8 wait[] = { 5, 10, 20, 40, 60 };
	Unapi_TCP_Close();
	NetIRC_Lost();
	s_State = NETLINK_RETRY;
	s_Why = why;
	s_Client.Wait = wait[s_Client.Tries];
	if (s_Client.Tries < sizeof(wait) - 1)
		s_Client.Tries++;
	s_IRC.Time = NET_TICKS();
}

//-----------------------------------------------------------------------------
static void NetIRC_Line(c8* line)
{
	if (Net_StartsWith(line, "PING "))
	{
		line[1] = 'O';
		line[120] = 0;
		NetIRC_Put(line, "", "", "");
		return;
	}
	if (Net_StartsWith(line, "ERROR"))
	{
		NetIRC_TcpRetry(WHY_DROPPED);
		return;
	}
	if (*line != ':')
		return;
	c8* from = line + 1;
	c8* cmd = Net_Cut(from);
	c8* rest = Net_Cut(cmd);
	for (c8* p = from; *p; ++p)
		if (*p == '!')
		{
			*p = 0;
			break;
		}
	if (!Net_Compare(cmd, "PRIVMSG"))
	{
		c8* text = Net_Cut(rest);
		if (*text == ':')
			text++;
		if (s_State == NETLINK_READY)
			NetIRC_Message(from, rest, text);
	}
	else if (!Net_Compare(cmd, "JOIN"))
	{
		if (Net_Compare(from, s_IRC.Nick))
			s_IRC.Event(NETLINK_EVENT_JOINED, from, g_NetNoText, FALSE);
		else if (s_State == NETLINK_JOINING)
		{
			s_State = NETLINK_READY;
			s_Why = WHY_NONE;
			s_Client.WasIn = TRUE;
			s_Client.Tries = 0;
			s_IRC.Event(NETLINK_EVENT_READY, "", g_NetNoText, FALSE);
		}
	}
	else if (!Net_Compare(cmd, "PART"))
		s_IRC.Event(NETLINK_EVENT_LEFT, from, g_NetNoText, FALSE);
	else if (!Net_Compare(cmd, "QUIT"))
		NetIRC_Quit(from, *rest == ':' ? rest + 1 : rest);
	else if (!Net_Compare(cmd, "KICK"))
	{
		c8* who = Net_Cut(rest);
		Net_Cut(who);
		if (Net_Compare(who, s_IRC.Nick))
			s_IRC.Event(NETLINK_EVENT_LEFT, who, g_NetNoText, FALSE);
		else
		{
			Unapi_TCP_Close();
			s_Why = WHY_KICKED;
			NetIRC_Failed();
		}
	}
	else if (!Net_Compare(cmd, "001"))
	{
		Net_Cut(rest);
		Net_Copy(s_IRC.Nick, rest, NET_NICK_SIZE);	// Confirmed by the server
		NetIRC_Put("JOIN ", s_IRC.Channel, "", "");
	}
	else if (!Net_Compare(cmd, "401"))
	{
		c8* who = Net_Cut(rest);
		Net_Cut(who);
		s_IRC.Event(NETLINK_EVENT_MISSING, who, g_NetNoText, FALSE);
	}
	else if (*cmd == '4' && s_State == NETLINK_JOINING && Net_Compare(cmd, "422"))	// 422: no message of the day
	{
		if (!Net_Compare(cmd, "433") || !Net_Compare(cmd, "436") || !Net_Compare(cmd, "437"))
		{
			if (s_Client.WasIn)
			{
				// The others know me by this name, which the server still holds for the lost connection
				s_Client.NickBusy = TRUE;
				s_Client.NickTime = NET_TICKS();
				return;
			}
			c8* end = s_IRC.Nick;
			while (*end && end < s_IRC.Nick + 12)
				end++;
			Net_AppendHex(end, ((u16)Net_Random() << 8) | Net_Random());
			NetIRC_Put("NICK ", s_IRC.Nick, "", "");
			return;
		}
		s_IRC.Number = Net_ParseInt(cmd);
		s_Why = WHY_REFUSED;
		Unapi_TCP_Close();
		NetIRC_Failed();
	}
}

//-----------------------------------------------------------------------------
static void NetIRC_TcpRead(u16 now)
{
	u8 size = Unapi_TCP_Receive();
	if (!size)
	{
		if ((u16)(now - s_Client.Checked) >= NET_SECONDS(2))
		{
			s_Client.Checked = now;
			if (Unapi_TCP_GetState() == UNAPI_TCP_FAILED)
			{
				NetIRC_TcpRetry(WHY_DROPPED);
				return;
			}
		}
		u16 silence = now - s_Client.Heard;
		if (silence >= SILENCE_TIME)
			NetIRC_TcpRetry(WHY_DROPPED);
		else if (silence >= PING_TIME && !s_Client.Asked)
		{
			s_Client.Asked = TRUE;
			NetIRC_Put("PING :MSX", "", "", "");
		}
		return;
	}
	s_Client.Heard = now;
	s_Client.Asked = FALSE;
	// The callback may send, which does not use g_NetBuffer
	for (u8 i = 0; i < size; ++i)
	{
		c8 c = g_NetBuffer[i];
		if (c == '\n')
		{
			s_Client.Line[s_Client.Size] = 0;
			s_Client.Size = 0;
			NetIRC_Line(s_Client.Line);
			if (s_State != NETLINK_JOINING && s_State != NETLINK_READY)
				return;
		}
		else if (c && c != '\r' && s_Client.Size < sizeof(s_Client.Line) - 1)
			s_Client.Line[s_Client.Size++] = c;
	}
}

//-----------------------------------------------------------------------------
static void NetIRC_TcpUpdate(u16 now)
{
	s_IRC.WiFi = TRUE;
	if (s_State == NETLINK_RETRY)
	{
		if ((u16)(now - s_IRC.Time) >= NET_SECONDS(s_Client.Wait))
			NetIRC_TcpOpen();
		return;
	}
	if (s_State == NETLINK_CONNECTING)
	{
		u8 state = Unapi_TCP_GetState();
		if (state == UNAPI_TCP_FAILED)
		{
			NetIRC_TcpRetry(WHY_CONNECT);
			return;
		}
		if (state == UNAPI_TCP_OPEN)
		{
			s_State = NETLINK_JOINING;
			s_Client.Heard = s_Client.Checked = NET_TICKS();
			NetIRC_Put("NICK ", s_IRC.Nick, "\r\nUSER msx 0 * :MSX", "");
		}
	}
	else
		NetIRC_TcpRead(now);
	if (s_State == NETLINK_JOINING || s_State == NETLINK_CONNECTING)
	{
		if ((u16)(now - s_IRC.Time) >= JOIN_TIME)
			NetIRC_TcpRetry(WHY_SILENT);
		else if (s_Client.NickBusy && (u16)(now - s_Client.NickTime) >= NICK_TIME)
		{
			s_Client.NickBusy = FALSE;
			NetIRC_Put("NICK ", s_IRC.Nick, "", "");
		}
	}
}

#endif // NET_USE_UNAPI

//=============================================================================
// COMMON
//=============================================================================

//-----------------------------------------------------------------------------
bool NetIRC_Open(const c8* server, const c8* nick, const c8* channel, NetLink_EventCB cb)
{
	NetIRC_Close();
	u8 mode = NetIRC_ParseServer(server, s_IRC.Host, &s_IRC.Port);
	s_Why = WHY_PARAM;
	s_IRC.WiFi = TRUE;
	if (!mode || !Net_HasCaps(IS_PICO() ? NET_CAP_IRC : NET_CAP_TCP))
		return FALSE;
	s_IRC.Encrypted = mode != 1 && Net_HasCaps(NET_CAP_TLS);
	if (mode == 2 && !s_IRC.Encrypted)
	{
		s_Why = WHY_TLS;					// Never falls back to a plain connection
		return FALSE;
	}
	if (!s_IRC.Port)
		s_IRC.Port = s_IRC.Encrypted ? 6697 : 6667;
	Net_Copy(s_IRC.Nick, nick, NET_NICK_SIZE);
	Net_Copy(s_IRC.Channel, channel, sizeof(s_IRC.Channel));
	s_IRC.Event = cb;
	s_Why = WHY_NONE;
	s_State = NETLINK_CONNECTING;
	s_IRC.Time = NET_TICKS();
	if (IS_PICO())
	{
		#if (NET_USE_PICO)
		NetIRC_PicoOpen();
		#endif
	}
	else
	{
		#if (NET_USE_UNAPI)
		s_Client.WasIn = FALSE;
		s_Client.Tries = 0;
		NetIRC_TcpOpen();
		#endif
	}
	return TRUE;
}

//-----------------------------------------------------------------------------
void NetIRC_Close()
{
	if (s_State == NETLINK_OFF)
		return;
	if (IS_PICO())
	{
		#if (NET_USE_PICO)
		Pico_Disconnect();						// The cartridge says goodbye to the server
		#endif
	}
	else
	{
		#if (NET_USE_UNAPI)
		if (s_State == NETLINK_JOINING || s_State == NETLINK_READY)
		{
			u16 t = NET_TICKS();
			NetIRC_Put("QUIT :Quit", "", "", "");
			while ((u16)(NET_TICKS() - t) < 20) {}	// Let it go before closing
		}
		Unapi_TCP_Close();
		#endif
	}
	s_State = NETLINK_OFF;
}

//-----------------------------------------------------------------------------
void NetIRC_Update()
{
	u16 now = NET_TICKS();
	if (s_State == NETLINK_OFF || s_State == NETLINK_FAILED || now == s_IRC.Tick)
		return;
	s_IRC.Tick = now;
	if (IS_PICO())
	{
		#if (NET_USE_PICO)
		NetIRC_PicoUpdate(now);
		#endif
	}
	else
	{
		#if (NET_USE_UNAPI)
		NetIRC_TcpUpdate(now);
		#endif
	}
}

//-----------------------------------------------------------------------------
void NetIRC_Send(const c8* nick, const c8* text)
{
	if (s_State != NETLINK_READY)
		return;
	if (IS_PICO())
	{
		#if (NET_USE_PICO)
		if (nick)
			Pico_WriteText(nick);
		Pico_Write(0);
		Pico_WriteText(text);
		Pico_Command(PICO_CMD_SEND);
		#endif
	}
	else
	{
		#if (NET_USE_UNAPI)
		NetIRC_Put("PRIVMSG ", nick ? nick : s_IRC.Channel, " :", text);
		#endif
	}
}

//-----------------------------------------------------------------------------
u8 NetIRC_GetState() { return s_State; }

//-----------------------------------------------------------------------------
const c8* NetIRC_GetNick() { return s_IRC.Nick; }

//-----------------------------------------------------------------------------
bool NetIRC_IsEncrypted() { return s_IRC.Encrypted; }

//-----------------------------------------------------------------------------
const c8* NetIRC_GetStatusText()
{
	static const c8* const why[] =
	{
		"CONNECTING...", "SERVER NOT FOUND", "NO CONNECTION TO SERVER", "ENCRYPTION FAILED",
		"BAD SERVER CERTIFICATE", "CONNECTION LOST", "SERVER NOT ANSWERING", "SERVER ERROR ",
		"REMOVED FROM THE CHANNEL", "WIFI MODULE ERROR", "CHECK THE SERVER ADDRESS"
	};
	if (s_State == NETLINK_READY)
		return "CONNECTED";
	if (!s_IRC.WiFi)
		return "WAITING FOR WIFI";
	if (s_Why == WHY_REFUSED && s_IRC.Number == 477)
		return "SERVER REQUIRES AN ACCOUNT";
	c8* end = Net_Append(s_IRC.Status, why[s_Why > WHY_PARAM ? 0 : s_Why]);
	if (s_Why == WHY_REFUSED)
		Net_AppendInt(end, s_IRC.Number);
	return s_IRC.Status;
}

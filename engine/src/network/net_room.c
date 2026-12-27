// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Room for turn-based games: two players, observers, chat and clock
//─────────────────────────────────────────────────────────────────────────────
// Messages: see engine/doc/network/PROTOCOL.md
//─────────────────────────────────────────────────────────────────────────────
#include "network/net_room.h"
#if (NETROOM_USE_IRC)
	#include "network/net_irc.h"
#endif
#if (NETROOM_USE_LAN)
	#include "network/net_lan.h"
#endif

#define PREFIX				"MGL1 "
#define QUEUE				4			// Messages of mine waiting for confirmation
#define NO_SIDE				2
#define CLAIM_TIME			20			// Seconds to wait for a player who should have lost on time


static struct
{
	// Options
	u8  Link, Role, First;
	bool Allow, Is50Hz;
	u8  ClockMode, ClockIncrement;
	u16 ClockTime;
	NetRoom_EventCB Event;
	c8  Channel[32];					// '#' + game + '-' + room. Without the '#', it is the tag of the LAN
	// Room
	u8  Side, Turn, Result;
	bool Host;							// My options are in use, and I handle the observers
	bool Watched;						// The current game can be watched
	bool WantMe, WantOther;				// Rematch
	bool Synced;						// Observer: I know the game
	bool Again;							// Observer: something happened since I asked for the game
	u8  DrawOffer;						// Side that offers a draw
	u8  Observers;
	u8  HostSide;
	u16 Tick, WaitTime;
	c8  Match[9];
	c8  Nick[2][NET_NICK_SIZE];
	c8  Name[NET_NICK_SIZE];			// My name with its number
	c8  Snapshot[NETROOM_SNAPSHOT_SIZE];
	u16 Check;							// Expected for the next snapshot; 0 = none
	// Agreement
	u8  Tries;
	u16 OfferTime;
	u16 Waited;							// How long I had waited when I invited
	// Delivery
	u16 Got[2];							// Last message of each side
	u16 SentNumber;						// Of the first in the queue
	u16 SentTime;
	u8  SentTries;
	u8  Queued;
	struct { u8 Type; c8 Text[NETROOM_TEXT_SIZE + 12]; } Queue[QUEUE];
#if (NETROOM_USE_IRC)
	u16 Who[NETROOM_OBSERVERS];			// Observers
#endif
	c8  Out[200];
} s_Room;
// Outside the structure to have a value from the start: the start code of a ROM does not clear the RAM
static u8 s_State = NETROOM_OFF;

static void NetRoom_OnLink(u8 event, const c8* from, c8* text, bool isPrivate);

//=============================================================================
// LINK
//=============================================================================

#if ((NETROOM_USE_IRC) && (NETROOM_USE_LAN))
	#define IS_IRC()		(s_Room.Link == NETROOM_LINK_IRC)
#elif (NETROOM_USE_IRC)
	#define IS_IRC()		(TRUE)
#else
	#define IS_IRC()		(FALSE)
#endif

//-----------------------------------------------------------------------------
// Send s_Room.Out; nick = NULL for everybody
static void NetRoom_Put(const c8* nick)
{
	nick;
	if (IS_IRC())
	{
		#if (NETROOM_USE_IRC)
		NetIRC_Send(nick, s_Room.Out);
		#endif
	}
	else
	{
		#if (NETROOM_USE_LAN)
		NetLAN_Send(s_Room.Out);
		#endif
	}
}

//-----------------------------------------------------------------------------
static bool NetRoom_IsLinked()
{
	#if (NETROOM_USE_IRC)
	if (IS_IRC())
		return NetIRC_GetState() == NETLINK_READY;
	#endif
	#if (NETROOM_USE_LAN)
	return NetLAN_GetState() == NETLINK_READY;
	#else
	return FALSE;
	#endif
}

//-----------------------------------------------------------------------------
static c8* NetRoom_Begin(const c8* verb)
{
	return Net_Append(Net_Append(s_Room.Out, PREFIX), verb);
}

//-----------------------------------------------------------------------------
static c8* NetRoom_AddInt(c8* end, u16 value)
{
	*end++ = ' ';
	return Net_AppendInt(end, value);
}

//-----------------------------------------------------------------------------
static c8* NetRoom_AddText(c8* end, const c8* text)
{
	*end++ = ' ';
	return Net_Append(end, text);
}

//-----------------------------------------------------------------------------
static void NetRoom_SetState(u8 state)
{
	s_State = state;
	s_Room.Event(NETROOM_EVENT_STATE, NO_SIDE, "");
}

//-----------------------------------------------------------------------------
static bool NetRoom_InGame() { return s_State == NETROOM_PLAYING || s_State == NETROOM_ENDED; }

//-----------------------------------------------------------------------------
static bool NetRoom_IsFree() { return s_State == NETROOM_WAITING || s_State == NETROOM_FULL; }

//-----------------------------------------------------------------------------
static const c8* NetRoom_Other() { return s_Room.Nick[s_Room.Side ^ 1]; }

//-----------------------------------------------------------------------------
static u16 NetRoom_Hash(const c8* text)
{
	u16 h = 5381;
	while (*text)
		h = h * 33 + (u8)*text++;
	return h ? h : 1;
}

//-----------------------------------------------------------------------------
static void NetRoom_Hello()
{
	s_Room.Again = FALSE;
	s_Room.OfferTime = NET_TICKS();
	c8* end = NetRoom_Begin("HI");
	NetRoom_AddText(end, s_Room.Role == NETROOM_ROLE_OBSERVER ? "W" : "P");
	NetRoom_Put(NULL);
}

//-----------------------------------------------------------------------------
// Observer: what I show is not right. Ask for the whole game
static void NetRoom_Resync()
{
	s_Room.Synced = FALSE;
	NetRoom_Hello();
}

//=============================================================================
// OBSERVERS
//=============================================================================

#if (NETROOM_USE_IRC)

//-----------------------------------------------------------------------------
static void NetRoom_TellObservers()
{
	c8* end = NetRoom_Begin("N");
	NetRoom_AddInt(end, s_Room.Observers);
	NetRoom_Put(NULL);
	s_Room.Event(NETROOM_EVENT_OBSERVERS, NO_SIDE, "");
}

//-----------------------------------------------------------------------------
// The whole game, to one observer or to everybody
static void NetRoom_SendGame(const c8* nick)
{
	c8* end = NetRoom_Begin("S");
	end = NetRoom_AddText(end, s_Room.Match);
	end = NetRoom_AddText(end, s_Room.Nick[0]);
	end = NetRoom_AddText(end, s_Room.Nick[1]);
	end = NetRoom_AddInt(end, s_Room.ClockMode);
	end = NetRoom_AddInt(end, TurnClock_Get(0));
	end = NetRoom_AddInt(end, TurnClock_Get(1));
	end = NetRoom_AddInt(end, s_Room.ClockTime);
	end = NetRoom_AddInt(end, s_Room.ClockIncrement);
	// Mine count when queued: the snapshot already has them
	u16 mine = s_Room.SentNumber + s_Room.Queued - 1;
	end = NetRoom_AddInt(end, s_Room.Side ? s_Room.Got[0] : mine);
	end = NetRoom_AddInt(end, s_Room.Side ? mine : s_Room.Got[1]);
	end = NetRoom_AddInt(end, s_Room.Turn);
	end = NetRoom_AddInt(end, s_Room.Result);
	end = NetRoom_AddInt(end, s_Room.Observers);
	NetRoom_AddText(end, s_Room.Snapshot);
	NetRoom_Put(nick);
}

//-----------------------------------------------------------------------------
static void NetRoom_AddObserver(const c8* nick)
{
	u16 who = NetRoom_Hash(nick);
	u8 i;
	for (i = 0; i < s_Room.Observers; ++i)
		if (s_Room.Who[i] == who)
			break;
	if (i == s_Room.Observers && i < NETROOM_OBSERVERS)
	{
		s_Room.Who[i] = who;
		s_Room.Observers++;
		NetRoom_TellObservers();
	}
	if (NetRoom_InGame())
		NetRoom_SendGame(nick);
}

//-----------------------------------------------------------------------------
static void NetRoom_RemoveObserver(const c8* nick)
{
	u16 who = NetRoom_Hash(nick);
	for (u8 i = 0; i < s_Room.Observers; ++i)
		if (s_Room.Who[i] == who)
		{
			s_Room.Who[i] = s_Room.Who[--s_Room.Observers];
			NetRoom_TellObservers();
			return;
		}
}

#endif

//=============================================================================
// AGREEMENT
//=============================================================================

//-----------------------------------------------------------------------------
static void NetRoom_SendOffer()
{
	c8* end = NetRoom_Begin("OFFER");
	end = NetRoom_AddText(end, s_Room.Match);
	end = NetRoom_AddInt(end, s_Room.Waited);
	end = NetRoom_AddInt(end, s_Room.HostSide);
	end = NetRoom_AddInt(end, s_Room.ClockMode);
	end = NetRoom_AddInt(end, s_Room.ClockTime);
	end = NetRoom_AddInt(end, s_Room.ClockIncrement);
	NetRoom_AddInt(end, s_Room.Watched ? 1 : 0);
	NetRoom_Put(NetRoom_Other());
	s_Room.OfferTime = NET_TICKS();
}

//-----------------------------------------------------------------------------
static void NetRoom_SetNicks(const c8* other)
{
	#if (NETROOM_USE_IRC)
	if (IS_IRC())
		Net_Copy(s_Room.Nick[s_Room.Side], NetIRC_GetNick(), NET_NICK_SIZE);
	else
	#endif
		Net_Copy(s_Room.Nick[s_Room.Side], s_Room.Name, NET_NICK_SIZE);
	Net_Copy(s_Room.Nick[s_Room.Side ^ 1], other, NET_NICK_SIZE);
}

//-----------------------------------------------------------------------------
// Invite somebody to play with my options
static void NetRoom_Offer(const c8* nick, u8 side)
{
	c8 other[NET_NICK_SIZE];
	Net_Copy(other, nick, NET_NICK_SIZE);		// It may be in s_Room.Nick
	s_Room.Host = TRUE;
	s_Room.HostSide = side;
	s_Room.Side = side;
	s_Room.Watched = s_Room.Allow && IS_IRC();
	NetRoom_SetNicks(other);
	Net_AppendHex(Net_AppendHex(s_Room.Match, ((u16)Net_Random() << 8) | Net_Random()), ((u16)Net_Random() << 8) | Net_Random());
	s_Room.Tries = 0;
	s_Room.Waited = (u16)(NET_TICKS() - s_Room.WaitTime) >> 6;
	NetRoom_SendOffer();
	NetRoom_SetState(NETROOM_STARTING);
}

//-----------------------------------------------------------------------------
static void NetRoom_Begun()
{
	s_Room.Turn = 0;
	s_Room.Result = NETROOM_RESULT_NONE;
	s_Room.WantMe = s_Room.WantOther = FALSE;
	s_Room.DrawOffer = NO_SIDE;
	s_Room.Got[0] = s_Room.Got[1] = 0;
	s_Room.SentNumber = 1;
	s_Room.Queued = 0;
	s_Room.Check = 0;
	s_Room.Snapshot[0] = '-';
	s_Room.Snapshot[1] = 0;
	TurnClock_Initialize(s_Room.ClockMode, s_Room.ClockTime, s_Room.ClockIncrement, s_Room.Is50Hz);
	TurnClock_Start(0);
	s_State = NETROOM_PLAYING;
	s_Room.Event(NETROOM_EVENT_START, s_Room.Side, "");
	#if (NETROOM_USE_IRC)
	if (s_Room.Host && s_Room.Watched && s_Room.Observers)
	{
		NetRoom_SendGame(NULL);
		NetRoom_TellObservers();
	}
	else if (!s_Room.Host)
		s_Room.Observers = 0;					// Told by the other player
	#endif
}

//-----------------------------------------------------------------------------
// Something of the match I offered: the other player is already in it, even if I have given up
static void NetRoom_LateAnswer(const c8* from, const c8* match)
{
	if (((s_State == NETROOM_STARTING && s_Room.Host) || s_State == NETROOM_WAITING)
		&& s_Room.Role == NETROOM_ROLE_PLAYER && s_Room.Match[0] && !Net_Compare(match, s_Room.Match) && !Net_Compare(from, NetRoom_Other()))
	{
		s_Room.Host = TRUE;
		NetRoom_Begun();
	}
}

//-----------------------------------------------------------------------------
// Wait for a player
static void NetRoom_Wait()
{
	if (s_State != NETROOM_STARTING)
		s_Room.Match[0] = 0;					// That one is over
	s_Room.Host = FALSE;
	s_Room.WaitTime = NET_TICKS();
	TurnClock_Stop();
	NetRoom_SetState(NETROOM_WAITING);
	NetRoom_Hello();
}

//=============================================================================
// GAME
//=============================================================================

//-----------------------------------------------------------------------------
static void NetRoom_Over(u8 result, u8 event, u8 side)
{
	if (s_State != NETROOM_PLAYING)
		return;
	s_Room.Result = result;
	s_State = NETROOM_ENDED;
	TurnClock_Stop();
	s_Room.Event(event, side, "");
}

//-----------------------------------------------------------------------------
static u8 NetRoom_Winner(u8 side) { return side ? NETROOM_RESULT_SIDE1 : NETROOM_RESULT_SIDE0; }

//-----------------------------------------------------------------------------
static void NetRoom_SendQueue()
{
	c8* end = NetRoom_Begin("D");
	end = NetRoom_AddText(end, s_Room.Match);
	end = NetRoom_AddInt(end, s_Room.Side);
	end = NetRoom_AddInt(end, s_Room.SentNumber);
	*end++ = ' ';
	*end++ = s_Room.Queue[0].Type;
	Net_Append(end, s_Room.Queue[0].Text);
	NetRoom_Put(s_Room.Watched ? NULL : NetRoom_Other());
	s_Room.SentTime = NET_TICKS();
}

//-----------------------------------------------------------------------------
static bool NetRoom_Queue(u8 type, const c8* text)
{
	if (!NetRoom_InGame() || s_Room.Role == NETROOM_ROLE_OBSERVER || s_Room.Queued == QUEUE)
		return FALSE;
	s_Room.Queue[s_Room.Queued].Type = type;
	Net_Copy(s_Room.Queue[s_Room.Queued].Text, text, sizeof(s_Room.Queue[0].Text));
	if (!s_Room.Queued++)
	{
		s_Room.SentTries = 0;
		NetRoom_SendQueue();
	}
	return TRUE;
}

//-----------------------------------------------------------------------------
static void NetRoom_Confirmed()
{
	s_Room.SentNumber++;
	s_Room.SentTries = 0;
	if (--s_Room.Queued)
	{
		for (u8 i = 0; i < s_Room.Queued; ++i)
		{
			s_Room.Queue[i].Type = s_Room.Queue[i + 1].Type;
			Net_Copy(s_Room.Queue[i].Text, s_Room.Queue[i + 1].Text, sizeof(s_Room.Queue[0].Text));
		}
		NetRoom_SendQueue();
	}
}

//-----------------------------------------------------------------------------
static void NetRoom_Confirm()
{
	c8* end = NetRoom_Begin("A");
	end = NetRoom_AddText(end, s_Room.Match);
	NetRoom_AddInt(end, s_Room.Got[s_Room.Side ^ 1]);
	NetRoom_Put(NetRoom_Other());
}

//-----------------------------------------------------------------------------
// Something done by the other player or, for an observer, by any of them
static void NetRoom_Apply(u8 side, c8* text)
{
	u8 type = *text++;
	switch (type)
	{
		case 'M':
		{
			if (s_State != NETROOM_PLAYING || s_Room.Turn != side)
			{
				if (s_Room.Role == NETROOM_ROLE_OBSERVER)
					NetRoom_Resync();			// I missed the move of the other side
				return;
			}
			c8* check = Net_Cut(text);
			c8* move = Net_Cut(check);
			s_Room.Check = Net_ParseInt(check);
			TurnClock_Switch();
			TurnClock_Set(side, Net_ParseInt(text));
			s_Room.Turn ^= 1;
			if (s_Room.DrawOffer != side)
				s_Room.DrawOffer = NO_SIDE;		// A move refuses it
			s_Room.Event(NETROOM_EVENT_MOVE, side, move);
			break;
		}
		case 'C': s_Room.Event(NETROOM_EVENT_CHAT, side, text); break;
		case 'R': NetRoom_Over(NetRoom_Winner(side ^ 1), NETROOM_EVENT_RESIGN, side); break;
		case 'T': NetRoom_Over(NetRoom_Winner(side ^ 1), NETROOM_EVENT_TIMEOUT, side); break;
		case 'K': NetRoom_Over(NetRoom_Winner(side), NETROOM_EVENT_TIMEOUT, side ^ 1); break;
		case 'O':
			if (s_State == NETROOM_PLAYING)
			{
				s_Room.DrawOffer = side;
				s_Room.Event(NETROOM_EVENT_DRAW_OFFER, side, "");
			}
			break;
		case 'Y':
			if (s_Room.DrawOffer == (side ^ 1))
				NetRoom_Over(NETROOM_RESULT_DRAW, NETROOM_EVENT_DRAW_ACCEPTED, side);
			break;
		case 'N':
			s_Room.DrawOffer = NO_SIDE;
			s_Room.Event(NETROOM_EVENT_DRAW_REFUSED, side, "");
			break;
		case 'G':
			s_Room.WantOther = TRUE;
			s_Room.Event(NETROOM_EVENT_REMATCH, side, "");
			if (s_Room.WantMe && s_Room.Host && s_State == NETROOM_ENDED)
				NetRoom_Offer(NetRoom_Other(), s_Room.Side ^ 1);
			break;
	}
}

//=============================================================================
// MESSAGES
//=============================================================================

//-----------------------------------------------------------------------------
static void NetRoom_OnHello(const c8* from, u8 role)
{
	#if (NETROOM_USE_IRC)
	if (role == 'W')
	{
		if (!NetRoom_IsFree() && !s_Room.Host)
			return;								// The other player answers
		if (NetRoom_IsFree() ? s_Room.Allow : s_Room.Watched)
			NetRoom_AddObserver(from);
		else
		{
			NetRoom_AddInt(NetRoom_Begin("BUSY"), 0);
			NetRoom_Put(from);
		}
		return;
	}
	#endif
	role;
	if (NetRoom_IsFree())
	{
		u8 side = s_Room.First == NETROOM_FIRST_RANDOM ? Net_Random() & 1 : s_Room.First;
		NetRoom_Offer(from, side);
	}
	else if (s_Room.Host && Net_Compare(from, NetRoom_Other()))
	{
		NetRoom_AddInt(NetRoom_Begin("BUSY"), s_Room.Watched ? 1 : 0);
		NetRoom_Put(from);
	}
}

//-----------------------------------------------------------------------------
static void NetRoom_OnOffer(const c8* from, c8** f, u8 count)
{
	if (count < 8)
		return;
	bool known = !Net_Compare(from, NetRoom_Other());
	if (s_State == NETROOM_PLAYING && known && !Net_Compare(f[1], s_Room.Match))
	{
		// It did not get my answer
		NetRoom_AddText(NetRoom_Begin("OK"), s_Room.Match);
		NetRoom_Put(from);
		return;
	}
	if (s_State == NETROOM_STARTING)
	{
		// Both invited: the one who has waited longer keeps its options
		if (!known)
			return;
		// Both compare the same two numbers, so they agree on who it is
		u16 theirs = Net_ParseInt(f[2]);
		if (s_Room.Waited > theirs || (s_Room.Waited == theirs && Net_Compare(from, s_Room.Nick[s_Room.Side]) == 1))
			return;
	}
	else if (!NetRoom_IsFree() && !(s_State == NETROOM_ENDED && known && s_Room.WantMe))
		return;
	s_Room.Host = FALSE;
	s_Room.Side = (*f[3] == '0') ? 1 : 0;
	s_Room.ClockMode = (u8)Net_ParseInt(f[4]);
	if (s_Room.ClockMode >= TURNCLOCK_MAX)
		s_Room.ClockMode = TURNCLOCK_NONE;
	s_Room.ClockTime = Net_ParseInt(f[5]);
	s_Room.ClockIncrement = (u8)Net_ParseInt(f[6]);
	s_Room.Watched = *f[7] == '1';
	c8 other[NET_NICK_SIZE];
	Net_Copy(other, from, NET_NICK_SIZE);
	NetRoom_SetNicks(other);
	Net_Copy(s_Room.Match, f[1], sizeof(s_Room.Match));
	NetRoom_AddText(NetRoom_Begin("OK"), s_Room.Match);
	NetRoom_Put(other);
	NetRoom_Begun();
}

//-----------------------------------------------------------------------------
#if (NETROOM_USE_IRC)
static void NetRoom_OnGame(c8** f, u8 count)
{
	if (count < 15 || s_Room.Role != NETROOM_ROLE_OBSERVER)
		return;
	Net_Copy(s_Room.Match, f[1], sizeof(s_Room.Match));
	Net_Copy(s_Room.Nick[0], f[2], NET_NICK_SIZE);
	Net_Copy(s_Room.Nick[1], f[3], NET_NICK_SIZE);
	s_Room.ClockMode = (u8)Net_ParseInt(f[4]);
	TurnClock_Initialize(s_Room.ClockMode, Net_ParseInt(f[7]), (u8)Net_ParseInt(f[8]), s_Room.Is50Hz);
	s_Room.Turn = *f[11] == '1';
	TurnClock_Start(s_Room.Turn);
	TurnClock_Set(0, Net_ParseInt(f[5]));
	TurnClock_Set(1, Net_ParseInt(f[6]));
	s_Room.Got[0] = Net_ParseInt(f[9]);
	s_Room.Got[1] = Net_ParseInt(f[10]);
	s_Room.Result = (u8)Net_ParseInt(f[12]);
	s_Room.Observers = (u8)Net_ParseInt(f[13]);
	Net_Copy(s_Room.Snapshot, f[14], NETROOM_SNAPSHOT_SIZE);
	s_Room.Check = 0;
	s_Room.DrawOffer = NO_SIDE;
	s_Room.Watched = TRUE;
	s_Room.Synced = TRUE;
	s_State = s_Room.Result ? NETROOM_ENDED : NETROOM_PLAYING;
	if (s_Room.Result)
		TurnClock_Stop();
	s_Room.Event(NETROOM_EVENT_SYNC, NO_SIDE, s_Room.Snapshot);
	if (s_Room.Again)
		NetRoom_Hello();						// The host may not have had it when it answered
}
#endif

//-----------------------------------------------------------------------------
static void NetRoom_OnData(const c8* from, c8* text)
{
	c8* sideText = Net_Cut(text);
	c8* number = Net_Cut(sideText);
	c8* data = Net_Cut(number);
	u8 side = *sideText == '1' ? 1 : 0;
	u16 n = Net_ParseInt(number);
	if (Net_Compare(text, s_Room.Match) || Net_Compare(from, s_Room.Nick[side]))
	{
		// Observer: a game I have not been told about
		#if (NETROOM_USE_IRC)
		if (s_Room.Role == NETROOM_ROLE_OBSERVER && s_State != NETROOM_DENIED)
		{
			s_Room.Again = TRUE;
			if ((u16)(NET_TICKS() - s_Room.OfferTime) >= NET_SECONDS(3))
				NetRoom_Hello();
		}
		#endif
		return;
	}
	if (s_Room.Role == NETROOM_ROLE_OBSERVER)
	{
		if (!s_Room.Synced)
			s_Room.Again = TRUE;
		if (!s_Room.Synced || n <= s_Room.Got[side])
			return;
		if (n == (u16)(s_Room.Got[side] + 1))
		{
			s_Room.Got[side] = n;
			NetRoom_Apply(side, data);
			return;
		}
		NetRoom_Resync();						// I missed something
		return;
	}
	if (side == s_Room.Side)
		return;
	NetRoom_LateAnswer(from, text);				// The answer to my invitation was lost
	if (!NetRoom_InGame())
		return;
	if (n == (u16)(s_Room.Got[side] + 1))
	{
		s_Room.Got[side] = n;
		NetRoom_Confirm();
		NetRoom_Apply(side, data);
	}
	else if (n <= s_Room.Got[side])
		NetRoom_Confirm();						// It did not get my confirmation
}

//-----------------------------------------------------------------------------
static void NetRoom_OnMessage(const c8* from, c8* text)
{
	if (!Net_StartsWith(text, PREFIX))
		return;
	text += sizeof(PREFIX) - 1;
	c8* rest = Net_Cut(text);
	if (text[0] == 'D' && !text[1])
	{
		NetRoom_OnData(from, rest);
		return;
	}
	c8* f[15];
	u8 count = 1;
	f[0] = text;
	while (*rest && count < 15)
	{
		f[count++] = rest;
		rest = Net_Cut(rest);
	}
	bool player = s_Room.Role == NETROOM_ROLE_PLAYER;
	if (!Net_Compare(text, "HI") && count > 1)
	{
		if (player)
			NetRoom_OnHello(from, *f[1]);
	}
	else if (!Net_Compare(text, "BUSY") && count > 1)
	{
		if (player ? s_State == NETROOM_WAITING : !s_Room.Synced)
		{
			s_Room.Watched = *f[1] == '1';
			NetRoom_SetState(player ? NETROOM_FULL : NETROOM_DENIED);
		}
	}
	else if (!Net_Compare(text, "OFFER"))
	{
		if (player)
			NetRoom_OnOffer(from, f, count);
	}
	else if (!Net_Compare(text, "OK") && count > 1)
	{
		NetRoom_LateAnswer(from, f[1]);
	}
	else if (!Net_Compare(text, "A") && count > 2)
	{
		NetRoom_LateAnswer(from, f[1]);
		if (player && s_Room.Queued && !Net_Compare(f[1], s_Room.Match) && !Net_Compare(from, NetRoom_Other())
			&& Net_ParseInt(f[2]) == s_Room.SentNumber)
			NetRoom_Confirmed();
	}
	#if (NETROOM_USE_IRC)
	else if (!Net_Compare(text, "S"))
		NetRoom_OnGame(f, count);
	else if (!Net_Compare(text, "N") && count > 1)
	{
		if (!s_Room.Host && (!player || !Net_Compare(from, NetRoom_Other())))
		{
			s_Room.Observers = (u8)Net_ParseInt(f[1]);
			s_Room.Event(NETROOM_EVENT_OBSERVERS, NO_SIDE, "");
		}
	}
	#endif
}

//-----------------------------------------------------------------------------
// Side of a player of this game; NO_SIDE for the others
static u8 NetRoom_FindSide(const c8* nick)
{
	if (s_State < NETROOM_STARTING || s_State > NETROOM_ENDED)
		return NO_SIDE;
	if (!Net_Compare(nick, s_Room.Nick[0]))
		return 0;
	return Net_Compare(nick, s_Room.Nick[1]) ? NO_SIDE : 1;
}

//-----------------------------------------------------------------------------
static void NetRoom_OnLink(u8 event, const c8* from, c8* text, bool isPrivate)
{
	isPrivate;
	u8 side = NetRoom_FindSide(from);
	switch (event)
	{
		case NETLINK_EVENT_READY:
			if (s_Room.Role == NETROOM_ROLE_OBSERVER || s_State == NETROOM_CONNECTING || NetRoom_IsFree())
			{
				if (!s_Room.Synced && s_State != NETROOM_PLAYING && s_State != NETROOM_ENDED)
				{
					s_Room.WaitTime = NET_TICKS();
					NetRoom_SetState(NETROOM_WAITING);
				}
				NetRoom_Hello();
			}
			else
			{
				// Back to the game. If the other player has gone, the server tells
				if (s_Room.Queued)
					NetRoom_SendQueue();
				else if (NetRoom_InGame())
					NetRoom_Confirm();
				s_Room.Event(NETROOM_EVENT_STATE, NO_SIDE, "");
			}
			break;
		case NETLINK_EVENT_LOST:
			s_Room.Event(NETROOM_EVENT_STATE, NO_SIDE, "");
			break;
		case NETLINK_EVENT_FAILED:
			TurnClock_Stop();
			NetRoom_SetState(NETROOM_FAILED);
			break;
		case NETLINK_EVENT_MESSAGE:
			NetRoom_OnMessage(from, text);
			break;
		case NETLINK_EVENT_JOINED:
			if (side != NO_SIDE)
			{
				if (s_Room.Queued)
					NetRoom_SendQueue();
				s_Room.Event(NETROOM_EVENT_PEER_BACK, side, "");
			}
			#if (NETROOM_USE_LAN)
			else if (!IS_IRC())
				NetRoom_OnHello(from, 'P');		// Two players only: whoever comes, plays
			#endif
			break;
		case NETLINK_EVENT_LEFT:
			if (side == NO_SIDE)
			{
				#if (NETROOM_USE_IRC)
				if (s_Room.Host || NetRoom_IsFree())
					NetRoom_RemoveObserver(from);
				#endif
				break;
			}
			if (s_State == NETROOM_STARTING)
			{
				NetRoom_Wait();
				s_Room.Match[0] = 0;
			}
			else
			{
				TurnClock_Stop();
				s_State = s_Room.Role == NETROOM_ROLE_OBSERVER ? NETROOM_WAITING : NETROOM_ABANDONED;
				s_Room.Synced = FALSE;
				s_Room.WaitTime = NET_TICKS();
				s_Room.Event(NETROOM_EVENT_PEER_LEFT, side, "");
			}
			break;
		case NETLINK_EVENT_DROPPED:
		case NETLINK_EVENT_MISSING:
			if (side != NO_SIDE)
				s_Room.Event(NETROOM_EVENT_PEER_LOST, side, "");
			#if (NETROOM_USE_IRC)
			else if (s_Room.Host || NetRoom_IsFree())
				NetRoom_RemoveObserver(from);	// It asks again when it comes back
			#endif
			break;
	}
}

//=============================================================================
// PUBLIC
//=============================================================================

//-----------------------------------------------------------------------------
bool NetRoom_CleanName(c8* dst, const c8* src, u8 max)
{
	u8 n = 0;
	for (; *src && n < max - 1; ++src)
	{
		c8 c = *src;
		if (c >= 'a' && c <= 'z')
			c -= 32;
		if ((c >= 'A' && c <= 'Z') || (n && c >= '0' && c <= '9'))
			dst[n++] = c;
	}
	dst[n] = 0;
	return n != 0;
}

//-----------------------------------------------------------------------------
bool NetRoom_Join(const NetRoom_Config* config)
{
	NetRoom_Leave();
	u8* clear = (u8*)&s_Room;
	for (u16 i = sizeof(s_Room); i; --i)
		*clear++ = 0;
	s_Room.Link = config->Link;
	s_Room.Role = config->Role;
	s_Room.First = config->First;
	s_Room.Allow = config->AllowObservers;
	s_Room.Is50Hz = config->Is50Hz;
	s_Room.ClockMode = config->ClockMode;
	s_Room.ClockIncrement = config->ClockIncrement;
	s_Room.ClockTime = config->ClockTime;
	s_Room.Event = config->Event;
	s_Room.DrawOffer = NO_SIDE;

	// A name used by two people does not matter: the number makes it unique
	c8 name[NETROOM_NAME_SIZE];
	c8 room[NETROOM_ROOM_SIZE];
	if (!NetRoom_CleanName(name, config->Name, NETROOM_NAME_SIZE) || !NetRoom_CleanName(room, config->Room, NETROOM_ROOM_SIZE))
		return FALSE;
	c8 nick[NET_NICK_SIZE];
	c8* end = Net_Append(nick, name);
	*end++ = '-';
	Net_AppendHex(end, ((u16)Net_Random() << 8) | Net_Random());
	end = s_Room.Channel;
	*end++ = '#';
	const c8* id = config->GameId;
	for (u8 i = 0; i < 8 && *id; ++i)
		*end++ = *id++;
	*end++ = '-';
	Net_Append(end, room);
	for (end = s_Room.Channel; *end; ++end)
		if (*end >= 'A' && *end <= 'Z')
			*end += 32;

	bool ok = FALSE;
	if (IS_IRC())
	{
		#if (NETROOM_USE_IRC)
		ok = NetIRC_Open(config->Server, nick, s_Room.Channel, NetRoom_OnLink);
		#endif
	}
	else
	{
		#if (NETROOM_USE_LAN)
		// Nicks of the LAN come from the link: keep mine
		ok = s_Room.Role == NETROOM_ROLE_PLAYER && NetLAN_Open(s_Room.Channel + 1, nick, NetRoom_OnLink);
		#endif
	}
	if (!ok)
		return FALSE;
	Net_Copy(s_Room.Name, nick, NET_NICK_SIZE);
	s_Room.WaitTime = s_Room.OfferTime = NET_TICKS();
	NetRoom_SetState(NETROOM_CONNECTING);
	return TRUE;
}

//-----------------------------------------------------------------------------
void NetRoom_Leave()
{
	if (s_State == NETROOM_OFF)
		return;
	#if (NETROOM_USE_IRC)
	if (IS_IRC())
		NetIRC_Close();
	#endif
	#if (NETROOM_USE_LAN)
	if (!IS_IRC())
		NetLAN_Close();
	#endif
	TurnClock_Stop();
	s_State = NETROOM_OFF;
}

//-----------------------------------------------------------------------------
void NetRoom_Update()
{
	if (s_State == NETROOM_OFF)
		return;
	#if (NETROOM_USE_IRC)
	if (IS_IRC())
		NetIRC_Update();
	#endif
	#if (NETROOM_USE_LAN)
	if (!IS_IRC())
		NetLAN_Update();
	#endif
	u16 now = NET_TICKS();
	if (now == s_Room.Tick)
		return;
	s_Room.Tick = now;

	// Clock: each one watches over its own time
	if (s_State == NETROOM_PLAYING && TurnClock_Update() && s_Room.Role == NETROOM_ROLE_PLAYER)
	{
		if (s_Room.Turn == s_Room.Side)
		{
			if (NetRoom_Queue('T', ""))
				NetRoom_Over(NetRoom_Winner(s_Room.Side ^ 1), NETROOM_EVENT_TIMEOUT, s_Room.Side);
		}
		else if (TurnClock_GetOverdue() >= CLAIM_TIME && NetRoom_IsLinked())
		{
			if (NetRoom_Queue('K', ""))
				NetRoom_Over(NetRoom_Winner(s_Room.Side), NETROOM_EVENT_TIMEOUT, s_Room.Side ^ 1);
		}
	}
	if (!NetRoom_IsLinked())
		return;

	// Repetitions
	bool irc = IS_IRC();
	if (s_Room.Queued && NetRoom_InGame())
	{
		u16 wait = irc ? (s_Room.SentTries < 3 ? NET_SECONDS(5) : NET_SECONDS(15)) : 20;
		if ((u16)(now - s_Room.SentTime) >= wait)
		{
			if (s_Room.SentTries < 255)
				s_Room.SentTries++;
			if (irc && s_Room.SentTries == 4)
				s_Room.Event(NETROOM_EVENT_PEER_LOST, s_Room.Side ^ 1, "");
			NetRoom_SendQueue();
		}
	}
	else if (s_State == NETROOM_STARTING)
	{
		if ((u16)(now - s_Room.OfferTime) >= (irc ? NET_SECONDS(8) : NET_SECONDS(1)))
		{
			if (++s_Room.Tries < (irc ? 4 : 60))
				NetRoom_SendOffer();
			else
				NetRoom_Wait();
		}
	}
	else if (s_Room.Role == NETROOM_ROLE_OBSERVER && !s_Room.Synced && s_State != NETROOM_DENIED
		&& (u16)(now - s_Room.OfferTime) >= (s_State == NETROOM_WAITING ? NET_SECONDS(30) : NET_SECONDS(8)))
	{
		NetRoom_Hello();
	}
}

//-----------------------------------------------------------------------------
u8 NetRoom_GetState() { return s_State; }
u8 NetRoom_GetSide() { return s_Room.Side; }
u8 NetRoom_GetTurn() { return s_Room.Turn; }
u8 NetRoom_GetResult() { return s_Room.Result; }
u8 NetRoom_GetObservers() { return s_Room.Observers; }
bool NetRoom_IsObserver() { return s_Room.Role == NETROOM_ROLE_OBSERVER; }
bool NetRoom_AreObserversAllowed() { return s_Room.Watched; }

//-----------------------------------------------------------------------------
bool NetRoom_IsMyTurn()
{
	return s_State == NETROOM_PLAYING && s_Room.Role == NETROOM_ROLE_PLAYER && s_Room.Turn == s_Room.Side && s_Room.Queued < QUEUE;
}

//-----------------------------------------------------------------------------
// The nick without its number
const c8* NetRoom_GetName(u8 side)
{
	static c8 name[2][NETROOM_NAME_SIZE];
	const c8* nick = s_Room.Nick[side];
	c8* dst = name[side];
	for (u8 i = 0; i < NETROOM_NAME_SIZE - 1 && *nick && *nick != '-'; ++i)
		*dst++ = *nick++;
	*dst = 0;
	return name[side];
}

//-----------------------------------------------------------------------------
const c8* NetRoom_GetStatusText()
{
	static const c8* const text[] =
	{
		"", "", "WAITING FOR THE OTHER PLAYER", "STARTING...", "PLAYING", "GAME OVER",
		"THE OTHER PLAYER LEFT", "ROOM IS FULL - WAITING", "OBSERVERS NOT ALLOWED HERE", ""
	};
	if (s_State == NETROOM_OFF || s_State == NETROOM_CONNECTING || s_State == NETROOM_FAILED || !NetRoom_IsLinked())
	{
		if (Net_GetBackend() == NET_BACKEND_NONE)
			return "NO NETWORK DEVICE";
		#if (NETROOM_USE_IRC)
		if (IS_IRC())
		{
			#if (NET_USE_PICO)
			if (Net_GetBackend() == NET_BACKEND_PICO && !Net_HasCaps(NET_CAP_IRC))
				return "UPDATE THE CARTRIDGE FIRMWARE";
			#endif
			return NetIRC_GetStatusText();
		}
		#endif
		#if (NETROOM_USE_LAN)
		return NetLAN_GetStatusText();
		#endif
	}
	if (s_State == NETROOM_WAITING && s_Room.Role == NETROOM_ROLE_OBSERVER)
		return "WAITING FOR A GAME TO WATCH";
	return text[s_State];
}

//-----------------------------------------------------------------------------
void NetRoom_SetSnapshot(const c8* snapshot)
{
	Net_Copy(s_Room.Snapshot, snapshot, NETROOM_SNAPSHOT_SIZE);
	u16 check = s_Room.Check;
	s_Room.Check = 0;
	if (!check || check == NetRoom_Hash(s_Room.Snapshot))
		return;
	if (s_Room.Role == NETROOM_ROLE_OBSERVER)
		NetRoom_Resync();
	else
		s_Room.Event(NETROOM_EVENT_DESYNC, NO_SIDE, "");
}

//-----------------------------------------------------------------------------
bool NetRoom_SendMove(const c8* move, const c8* snapshot)
{
	if (!NetRoom_IsMyTurn())
		return FALSE;
	c8 text[NETROOM_TEXT_SIZE + 12];
	c8 cut[NETROOM_TEXT_SIZE];
	s_Room.Check = 0;
	NetRoom_SetSnapshot(snapshot);
	TurnClock_Switch();
	c8* end = Net_AppendInt(text, TurnClock_Get(s_Room.Side));
	end = NetRoom_AddInt(end, NetRoom_Hash(s_Room.Snapshot));
	Net_Copy(cut, move, sizeof(cut) - 1);
	NetRoom_AddText(end, cut);
	s_Room.Turn ^= 1;
	if (s_Room.DrawOffer != s_Room.Side)
		s_Room.DrawOffer = NO_SIDE;
	return NetRoom_Queue('M', text);
}

//-----------------------------------------------------------------------------
void NetRoom_End(u8 result)
{
	if (s_State == NETROOM_PLAYING)
	{
		s_Room.Result = result;
		s_State = NETROOM_ENDED;
		TurnClock_Stop();
	}
}

//-----------------------------------------------------------------------------
bool NetRoom_SendChat(const c8* text)
{
	c8 cut[NETROOM_TEXT_SIZE];
	Net_Copy(cut, text, sizeof(cut));
	return *cut && NetRoom_Queue('C', cut);
}

//-----------------------------------------------------------------------------
bool NetRoom_Resign()
{
	if (s_State != NETROOM_PLAYING || !NetRoom_Queue('R', ""))
		return FALSE;
	NetRoom_Over(NetRoom_Winner(s_Room.Side ^ 1), NETROOM_EVENT_RESIGN, s_Room.Side);
	return TRUE;
}

//-----------------------------------------------------------------------------
bool NetRoom_OfferDraw()
{
	if (s_State != NETROOM_PLAYING || s_Room.DrawOffer != NO_SIDE || !NetRoom_Queue('O', ""))
		return FALSE;
	s_Room.DrawOffer = s_Room.Side;
	return TRUE;
}

//-----------------------------------------------------------------------------
bool NetRoom_AnswerDraw(bool accept)
{
	if (s_State != NETROOM_PLAYING || s_Room.DrawOffer != (s_Room.Side ^ 1) || !NetRoom_Queue(accept ? 'Y' : 'N', ""))
		return FALSE;
	s_Room.DrawOffer = NO_SIDE;
	if (accept)
		NetRoom_Over(NETROOM_RESULT_DRAW, NETROOM_EVENT_DRAW_ACCEPTED, s_Room.Side);
	return TRUE;
}

//-----------------------------------------------------------------------------
bool NetRoom_Rematch()
{
	if (s_Room.Role == NETROOM_ROLE_OBSERVER)
		return FALSE;
	if (s_State == NETROOM_ABANDONED)
	{
		NetRoom_Wait();
		return TRUE;
	}
	if (s_State != NETROOM_ENDED || s_Room.WantMe || !NetRoom_Queue('G', ""))
		return FALSE;
	s_Room.WantMe = TRUE;
	if (s_Room.WantOther && s_Room.Host)
		NetRoom_Offer(NetRoom_Other(), s_Room.Side ^ 1);
	return TRUE;
}

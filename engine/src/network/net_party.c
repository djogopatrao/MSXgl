// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Real-time rooms in the local network: one host and its guests
//─────────────────────────────────────────────────────────────────────────────
// Datagrams: see engine/doc/network/PROTOCOL.md
//─────────────────────────────────────────────────────────────────────────────
#include "network/net_party.h"

#if !(NET_USE_PORT)
	#error "network/net_party needs NET_USE_PORT = TRUE in msxgl_config.h"
#endif
#if (NETPARTY_PLAYERS < 2) || (NETPARTY_PLAYERS > 8) || (NETPARTY_STATE_SIZE > 238) || (NETPARTY_QUEUE < 4) || (NETPARTY_QUEUE > 32) || (NETPARTY_QUEUE & (NETPARTY_QUEUE - 1))
	#error "Bad NETPARTY_* value in msxgl_config.h"
#endif

#define PARTY_VERSION				1
#define NOBODY				0xFF

// Datagrams. The header, ASK, ROOM, JOIN and REFUSE are the same in every version
enum
{
	TYPE_ASK = 1,			// Guest to all: game
	TYPE_ROOM,				// Host: game, status, players, max, options, room, host
	TYPE_JOIN,				// Guest: game, name
	TYPE_REFUSE,			// Host: reason
	TYPE_PLAYERS,			// Host: see NetParty_PutPlayers()
	TYPE_ALIVE,				// status, match
	TYPE_INPUT,				// Guest: number (2), match, data
	TYPE_STATE,				// Host: number (2), match, playing, lost, data
	TYPE_MESSAGE,			// number, slot, kind, data
	TYPE_BYE,				// reason
};

// Header: "GP", version, type, room (2), key of the guest (2), confirmed message
#define HEADER				9
#define GAME				(NETPARTY_GAME_SIZE - 1)
#define NAME				(NETPARTY_NAME_SIZE - 1)
#define ROOM				(NETPARTY_ROOM_SIZE - 1)
#define ROOM_DATA			(GAME + 3 + NETPARTY_OPTIONS_SIZE + ROOM + NAME)
#define PLAYERS_DATA		(7 + NETPARTY_OPTIONS_SIZE + NETPARTY_PLAYERS * NAME)
#define STATE_DATA			5
#define INPUT_DATA			3

#define KIND_CHAT			0
#define KIND_GAME			1

#define ASK_TIME			NET_SECONDS(1)
#define ROOM_TIME			NET_SECONDS(2)		// The host tells of its room even if nobody asks
#define EXPIRE_TIME			NET_SECONDS(5)
#define JOIN_TIME			(NET_SECONDS(1) / 2)
#define ALIVE_TIME			NET_SECONDS(1)
#define RESEND_TIME			12
#define ACK_TIME			3
#define STALL_TIME			NET_SECONDS(1)

#define BIT(slot)			((u8)(1 << (slot)))

// The other side: for the host, one for each guest; for a guest, the host in place 0
typedef struct
{
	Net_Address Address;
	u16 Key;
	u16 Heard, Sent;					// Last datagram from it and to it
	u16 MessageTime;					// When I sent it the last message
	u16 Number;							// Last input or state from it
	u8  Got;							// Last message from it
	u8  Confirmed;						// Last message of mine that it has
	bool HasNumber;
	bool Resend;						// The next message has been sent at least once
	bool AckDue;
	bool DataDue, PlayersDue;			// Host: state and list of players still to be sent to it
	bool Renamed;						// Its name has a number at the end
	bool Missed;						// It was lost, and some messages left the queue meanwhile
} NetParty_Peer;

typedef struct { u8 Slot, Kind, Size; u8 Data[NETPARTY_TEXT_SIZE - 1]; } NetParty_Message;

static struct
{
	NetParty_EventCB Event;
	u16 Port, Id, Key;
	u16 Tick, AskTime, JoinTime, StartTime;
	u16 Number;							// Of my inputs or states
	u8  Slot, Match, Revision;
	u8  Playing, Lost;					// One bit for each place
	u8  Rooms;
	u8  Busy;							// Frames in a row with something to receive
	u8  Row;							// Inputs and states sent in a row
	u8  Turn;							// Last guest that had a state: the next one goes first
	u8  Next;							// Number of my next message
	u8  DataSize;
	bool AskerDue;
	Net_Address Asker;
	c8  Game[NETPARTY_GAME_SIZE];
	c8  Me[NETPARTY_NAME_SIZE];
	c8  Room[NETPARTY_ROOM_SIZE];
	u8  Options[NETPARTY_OPTIONS_SIZE];
	c8  Names[NETPARTY_PLAYERS][NETPARTY_NAME_SIZE];
	NetParty_Peer Peers[NETPARTY_PLAYERS];
	NetParty_Room List[NETPARTY_ROOMS];
	NetParty_Message Queue[NETPARTY_QUEUE];
	u8  Out[HEADER + (PLAYERS_DATA > 3 + NETPARTY_TEXT_SIZE ? PLAYERS_DATA : 3 + NETPARTY_TEXT_SIZE)];
	u8  Data[HEADER + STATE_DATA + NETPARTY_STATE_SIZE];	// The last input or state, ready to go
} s_Party;
// Outside the structure to have a value from the start: the start code of a ROM does not clear the RAM
static u8 s_Status = NETPARTY_OFF;

#define IS_HOST()			(s_Party.Slot == 0)
#define IN_ROOM()			(s_Status >= NETPARTY_LOBBY)

//=============================================================================
// TOOLS
//=============================================================================

//-----------------------------------------------------------------------------
static void NetParty_Tell(u8 event, u8 slot) { s_Party.Event(event, slot, g_NetNoText, 0); }

//-----------------------------------------------------------------------------
// Returns the end of the copy
#if defined(__SDCC)
static u8* NetParty_AddBytes(u8* end, const u8* src, u8 size) __NAKED
{
	end;	// HL
	src;	// DE
	size;	// SP+2
__asm
	pop		bc							// Return address
	dec		sp
	pop		af							// A = size
	push	bc
	ex		de, hl
	or		a, a
	ret		z							// DE = end
	ld		c, a
	ld		b, #0
	ldir
	ret
__endasm;
}
#else // PC tests
static u8* NetParty_AddBytes(u8* end, const u8* src, u8 size)
{
	while (size--)
		*end++ = *src++;
	return end;
}
#endif

//-----------------------------------------------------------------------------
// A text in a field of fixed size, filled with zeros
static u8* NetParty_AddText(u8* end, const c8* src, u8 size)
{
	while (size--)
		*end++ = *src ? *src++ : 0;
	return end;
}

//-----------------------------------------------------------------------------
// A text that came from the network: only visible characters, and always with an end
static void NetParty_GetText(c8* dst, const u8* src, u8 size)
{
	while (size-- && *src)
	{
		u8 c = *src++;
		*dst++ = c < ' ' || c == 127 ? '?' : (c8)c;
	}
	*dst = 0;
}

//-----------------------------------------------------------------------------
static u16 NetParty_NewKey()
{
	u16 key;
	do
		key = ((u16)Net_Random() << 8) | Net_Random();
	while (!key);
	return key;
}

//-----------------------------------------------------------------------------
static bool NetParty_IsGame(const u8* data)
{
	const c8* game = s_Party.Game;
	for (u8 i = 0; i < GAME; ++i)
		if (data[i] != (u8)(*game ? *game++ : 0))
			return FALSE;
	return TRUE;
}

//-----------------------------------------------------------------------------
static u8 NetParty_Count()
{
	u8 n = 0;
	for (u8 bits = s_Party.Playing; bits; bits >>= 1)
		n += bits & 1;
	return n;
}

//=============================================================================
// SEND
//=============================================================================

//-----------------------------------------------------------------------------
static u8* NetParty_Begin(u8* out, u8 type, u16 key, u8 confirm)
{
	out[0] = 'G';
	out[1] = 'P';
	out[2] = PARTY_VERSION;
	out[3] = type;
	out[4] = (u8)s_Party.Id;
	out[5] = (u8)(s_Party.Id >> 8);
	out[6] = (u8)key;
	out[7] = (u8)(key >> 8);
	out[8] = confirm;
	return out + HEADER;
}

//-----------------------------------------------------------------------------
static void NetParty_PutTo(const Net_Address* to, const u8* end)
{
	Net_Port_Send(to, s_Party.Out, (u8)(end - s_Party.Out));
}

//-----------------------------------------------------------------------------
static void NetParty_PutAll(const u8* end)
{
	Net_Address all;
	Net_Port_SetBroadcast(&all, s_Party.Port);
	NetParty_PutTo(&all, end);
}

//-----------------------------------------------------------------------------
// Every datagram to a peer confirms its last message
static u8* NetParty_BeginPeer(NetParty_Peer* p, u8* out, u8 type)
{
	p->AckDue = FALSE;
	p->Sent = s_Party.Tick;
	return NetParty_Begin(out, type, p->Key, p->Got);
}

//-----------------------------------------------------------------------------
static void NetParty_PutAsk()
{
	u8* out = NetParty_Begin(s_Party.Out, TYPE_ASK, 0, 0);
	NetParty_PutAll(NetParty_AddText(out, s_Party.Game, GAME));
}

//-----------------------------------------------------------------------------
static void NetParty_PutRoom(const Net_Address* to)
{
	u8* out = NetParty_Begin(s_Party.Out, TYPE_ROOM, 0, 0);
	out = NetParty_AddText(out, s_Party.Game, GAME);
	*out++ = s_Status;
	*out++ = NetParty_Count();
	*out++ = NETPARTY_PLAYERS;
	out = NetParty_AddBytes(out, s_Party.Options, NETPARTY_OPTIONS_SIZE);
	out = NetParty_AddText(out, s_Party.Room, ROOM);
	out = NetParty_AddText(out, s_Party.Names[0], NAME);
	if (to)
		NetParty_PutTo(to, out);
	else
		NetParty_PutAll(out);
}

//-----------------------------------------------------------------------------
static void NetParty_PutJoin()
{
	u8* out = NetParty_Begin(s_Party.Out, TYPE_JOIN, s_Party.Key, 0);
	out = NetParty_AddText(out, s_Party.Game, GAME);
	NetParty_PutTo(&s_Party.Peers[0].Address, NetParty_AddText(out, s_Party.Me, NAME));
}

//-----------------------------------------------------------------------------
static void NetParty_PutRefuse(const Net_Address* to, u16 key, u8 reason)
{
	u8* out = NetParty_Begin(s_Party.Out, TYPE_REFUSE, key, 0);
	*out++ = reason;
	NetParty_PutTo(to, out);
}

//-----------------------------------------------------------------------------
// Who is in the room. It is repeated, so that a lost one does not matter
static void NetParty_PutPlayers(u8 slot)
{
	NetParty_Peer* p = &s_Party.Peers[slot];
	u8* out = NetParty_BeginPeer(p, s_Party.Out, TYPE_PLAYERS);
	*out++ = ++s_Party.Revision;
	*out++ = s_Status;
	*out++ = s_Party.Match;
	*out++ = slot;
	*out++ = NETPARTY_PLAYERS;
	*out++ = s_Party.Playing;
	*out++ = p->Confirmed;						// Who has just entered counts the messages from here
	out = NetParty_AddBytes(out, s_Party.Options, NETPARTY_OPTIONS_SIZE);
	for (u8 i = 0; i < NETPARTY_PLAYERS; ++i)
		out = NetParty_AddText(out, (s_Party.Playing & BIT(i)) ? s_Party.Names[i] : g_NetNoText, NAME);
	NetParty_PutTo(&p->Address, out);
	p->PlayersDue = FALSE;
}

//-----------------------------------------------------------------------------
static void NetParty_PutAlive(NetParty_Peer* p)
{
	u8* out = NetParty_BeginPeer(p, s_Party.Out, TYPE_ALIVE);
	*out++ = s_Status;
	*out++ = s_Party.Match;
	NetParty_PutTo(&p->Address, out);
}

//-----------------------------------------------------------------------------
static void NetParty_PutBye(NetParty_Peer* p)
{
	// Three times: it may be lost. If all are, the silence tells the same
	u8* out = NetParty_BeginPeer(p, s_Party.Out, TYPE_BYE);
	for (u8 i = 0; i < 3; ++i)
		NetParty_PutTo(&p->Address, out);
}

//-----------------------------------------------------------------------------
// The input or the state
static void NetParty_PutData(NetParty_Peer* p)
{
	NetParty_BeginPeer(p, s_Party.Data, IS_HOST() ? TYPE_STATE : TYPE_INPUT);
	Net_Port_Send(&p->Address, s_Party.Data, s_Party.DataSize);
	p->DataDue = FALSE;
}

//-----------------------------------------------------------------------------
static bool NetParty_IsMessageDue(NetParty_Peer* p)
{
	return (u8)(p->Confirmed + 1) != s_Party.Next && (!p->Resend || (u16)(s_Party.Tick - p->MessageTime) >= RESEND_TIME);
}

//-----------------------------------------------------------------------------
static void NetParty_PutMessage(NetParty_Peer* p)
{
	u8 number = p->Confirmed + 1;
	NetParty_Message* m = &s_Party.Queue[number % NETPARTY_QUEUE];
	u8* out = NetParty_BeginPeer(p, s_Party.Out, TYPE_MESSAGE);
	*out++ = number;
	*out++ = m->Slot;
	*out++ = m->Kind;
	NetParty_PutTo(&p->Address, NetParty_AddBytes(out, m->Data, m->Size));
	p->MessageTime = s_Party.Tick;
	if (p->Resend && p->Missed)
		p->PlayersDue = TRUE;					// It may not know from which message to go on
	p->Resend = TRUE;
}

//-----------------------------------------------------------------------------
// Peers to talk to: the guests that are here, or the host
static u8 NetParty_GetPeers()
{
	return IS_HOST() ? s_Party.Playing & ~s_Party.Lost & 0xFE : 1;
}

//-----------------------------------------------------------------------------
// One datagram for each frame
static void NetParty_SendNext()
{
	NetParty_Peer* p;
	u8 peers = NetParty_GetPeers();
	u8 i, bits;
	bool others = s_Party.Row >= 2;				// Not only inputs and states

	for (u8 pass = 0; pass < 2; ++pass)
	{
		if (!others)
		{
			if (s_Status == NETPARTY_MATCH)
				for (bits = 0; bits < NETPARTY_PLAYERS; ++bits)
				{
					if (++s_Party.Turn >= NETPARTY_PLAYERS)
						s_Party.Turn = 0;
					p = &s_Party.Peers[s_Party.Turn];
					if ((peers & BIT(s_Party.Turn)) && p->DataDue)
					{
						NetParty_PutData(p);
						s_Party.Row++;
						return;
					}
				}
		}
		else
		{
			s_Party.Row = 0;
			for (i = 0, p = s_Party.Peers, bits = peers; bits; bits >>= 1, ++p, ++i)
			{
				if (!(bits & 1))
					continue;
				if (p->PlayersDue)
				{
					NetParty_PutPlayers(i);
					return;
				}
				if (NetParty_IsMessageDue(p))
				{
					NetParty_PutMessage(p);
					return;
				}
				u16 quiet = s_Party.Tick - p->Sent;
				if (quiet >= ALIVE_TIME || (p->AckDue && quiet >= ACK_TIME))
				{
					if (IS_HOST() && s_Status == NETPARTY_LOBBY)
						NetParty_PutPlayers(i);
					else
						NetParty_PutAlive(p);
					return;
				}
			}
			if (IS_HOST())
			{
				if (s_Party.AskerDue)
				{
					s_Party.AskerDue = FALSE;
					NetParty_PutRoom(&s_Party.Asker);
					return;
				}
				if (s_Status == NETPARTY_LOBBY && (u16)(s_Party.Tick - s_Party.AskTime) >= ROOM_TIME)
				{
					s_Party.AskTime = s_Party.Tick;
					NetParty_PutRoom(NULL);
					return;
				}
			}
		}
		others = !others;
	}
}

//=============================================================================
// MESSAGES
//=============================================================================

//-----------------------------------------------------------------------------
static void NetParty_Deliver(u8 slot, u8 kind, const u8* data, u8 size)
{
	u8 text[NETPARTY_TEXT_SIZE];
	if (kind == KIND_CHAT)
	{
		NetParty_GetText((c8*)text, data, size);
		data = text;
	}
	s_Party.Event(kind == KIND_CHAT ? NETPARTY_EVENT_CHAT : NETPARTY_EVENT_GAME, slot, data, size);
}

//-----------------------------------------------------------------------------
// The message leaves the queue when every peer has it
static bool NetParty_HasRoom()
{
	NetParty_Peer* p = s_Party.Peers;
	for (u8 bits = NetParty_GetPeers(); bits; bits >>= 1, ++p)
		if ((bits & 1) && (u8)(s_Party.Next - p->Confirmed) > NETPARTY_QUEUE)
			return FALSE;
	return TRUE;
}

//-----------------------------------------------------------------------------
static bool NetParty_Post(u8 slot, u8 kind, const u8* data, u8 size)
{
	if (!IN_ROOM() || !NetParty_HasRoom())
		return FALSE;
	// The queue does not wait for the lost ones
	NetParty_Peer* p = s_Party.Peers;
	for (u8 bits = s_Party.Lost; bits; bits >>= 1, ++p)
		if (IS_HOST() && (bits & 1) && (u8)(s_Party.Next - p->Confirmed) > NETPARTY_QUEUE - 1)
		{
			p->Confirmed++;
			p->Missed = TRUE;
		}
	NetParty_Message* m = &s_Party.Queue[s_Party.Next % NETPARTY_QUEUE];
	m->Slot = slot;
	m->Kind = kind;
	m->Size = size;
	NetParty_AddBytes(m->Data, data, size);
	s_Party.Next++;
	if (IS_HOST())
		NetParty_Deliver(slot, kind, m->Data, size);	// The order of the host is the order of everybody
	return TRUE;
}

//=============================================================================
// ROOM
//=============================================================================

//-----------------------------------------------------------------------------
static void NetParty_ResetPeer(NetParty_Peer* p, const Net_Address* address, u16 key)
{
	p->Address = *address;
	p->Key = key;
	p->Heard = p->Sent = s_Party.Tick;
	p->Got = 0;
	p->Confirmed = s_Party.Next - 1;
	p->HasNumber = p->Missed = p->Resend = p->AckDue = p->DataDue = p->PlayersDue = FALSE;
}

//-----------------------------------------------------------------------------
static void NetParty_TellPlayers()
{
	for (u8 i = 1; i < NETPARTY_PLAYERS; ++i)
		s_Party.Peers[i].PlayersDue = TRUE;
}

//-----------------------------------------------------------------------------
static void NetParty_Browse()
{
	s_Status = NETPARTY_BROWSING;
	s_Party.Id = 0;
	s_Party.Slot = NOBODY;
	s_Party.Playing = s_Party.Lost = 0;
	s_Party.Rooms = 0;
	s_Party.AskTime = s_Party.Tick - ASK_TIME;
}

//-----------------------------------------------------------------------------
static void NetParty_Begins()
{
	s_Status = NETPARTY_MATCH;
	s_Party.Row = 0;
	for (u8 i = 0; i < NETPARTY_PLAYERS; ++i)
		s_Party.Peers[i].DataDue = FALSE;
	NetParty_Tell(NETPARTY_EVENT_START, s_Party.Slot);
}

//-----------------------------------------------------------------------------
// The room is over for me
static void NetParty_End(u8 event, u8 reason)
{
	NetParty_Browse();
	NetParty_Tell(event, reason);
}

//-----------------------------------------------------------------------------
// Host: a guest is not here any more
static void NetParty_Remove(u8 slot, bool left)
{
	u8 bit = BIT(slot);
	if (s_Status == NETPARTY_MATCH && !left)
	{
		s_Party.Lost |= bit;
		NetParty_Tell(NETPARTY_EVENT_LOST, slot);
		return;
	}
	s_Party.Playing &= ~bit;
	s_Party.Lost &= ~bit;
	NetParty_TellPlayers();
	NetParty_Tell(s_Status == NETPARTY_MATCH ? NETPARTY_EVENT_LEFT : NETPARTY_EVENT_PLAYERS, slot);
}

//-----------------------------------------------------------------------------
// Host: a guest that was lost is back
static void NetParty_Return(u8 slot)
{
	NetParty_Peer* p = &s_Party.Peers[slot];
	p->PlayersDue = TRUE;						// Also tells from which message to go on
	p->Resend = FALSE;
	p->Heard = s_Party.Tick;
	s_Party.Lost &= ~BIT(slot);
	NetParty_Tell(NETPARTY_EVENT_BACK, slot);
}

//=============================================================================
// RECEIVE
//=============================================================================

//-----------------------------------------------------------------------------
// Browsing: a room
static void NetParty_OnRoom(const Net_Address* from, u16 id, u8 version, const u8* data, u8 size)
{
	if (size < ROOM_DATA || !NetParty_IsGame(data) || !id)
		return;
	NetParty_Room* r = s_Party.List;
	u8 i = 0;
	while (i < s_Party.Rooms && !(r->Id == id && Net_Port_IsSame(&r->Address, from)))
	{
		++i;
		++r;
	}
	if (i == NETPARTY_ROOMS)
		return;
	data += GAME;
	u8 refusal = NETPARTY_REASON_NONE;
	if (version != PARTY_VERSION || data[2] != NETPARTY_PLAYERS)
		refusal = NETPARTY_REASON_VERSION;
	else if (data[0] == NETPARTY_MATCH)
		refusal = NETPARTY_REASON_STARTED;
	else if (data[1] >= data[2])
		refusal = NETPARTY_REASON_FULL;
	bool changed = i == s_Party.Rooms || r->Refusal != refusal || r->Players != data[1];
	r->Address = *from;
	r->Id = id;
	r->Seen = s_Party.Tick;
	r->Refusal = refusal;
	r->Players = data[1];
	r->Max = data[2];
	data += 3;
	for (u8 j = 0; j < NETPARTY_OPTIONS_SIZE; ++j)
	{
		if (r->Options[j] != data[j])
			changed = TRUE;
		r->Options[j] = data[j];
	}
	data += NETPARTY_OPTIONS_SIZE;
	NetParty_GetText(r->Name, data, ROOM);
	NetParty_GetText(r->Host, data + ROOM, NAME);
	if (i == s_Party.Rooms)
		s_Party.Rooms++;
	if (changed)
		NetParty_Tell(NETPARTY_EVENT_ROOMS, i);
}

//-----------------------------------------------------------------------------
// Host: is this name in another place?
static bool NetParty_IsNameUsed(const c8* name, u8 slot)
{
	for (u8 i = 0; i < NETPARTY_PLAYERS; ++i)
		if (i != slot && (s_Party.Playing & BIT(i)) && !Net_Compare(name, s_Party.Names[i]))
			return TRUE;
	return FALSE;
}

//-----------------------------------------------------------------------------
// Host: somebody wants to enter
static void NetParty_OnJoin(const Net_Address* from, u16 key, u8 version, const u8* data, u8 size)
{
	if (size < GAME + NAME || !key || !NetParty_IsGame(data))
		return;
	if (version != PARTY_VERSION)
	{
		NetParty_PutRefuse(from, key, NETPARTY_REASON_VERSION);
		return;
	}
	c8 name[NETPARTY_NAME_SIZE];
	NetParty_GetText(name, data + GAME, NAME);
	if (!name[0])
		return;
	u8 slot = NOBODY, i;
	NetParty_Peer* p;
	for (i = 1; i < NETPARTY_PLAYERS; ++i)
	{
		p = &s_Party.Peers[i];
		bool playing = (s_Party.Playing & BIT(i)) != 0;
		if (playing && p->Key == key)
		{
			// It did not hear my answer
			if (Net_Port_IsSame(&p->Address, from))
				p->PlayersDue = TRUE;
			return;
		}
		if (s_Status == NETPARTY_LOBBY)
		{
			if (!playing && slot == NOBODY)
				slot = i;
		}
		else if (s_Party.Lost & BIT(i))
		{
			// The MSX was restarted: it is the one with the same name
			c8 old[NETPARTY_NAME_SIZE];
			Net_Copy(old, s_Party.Names[i], NETPARTY_NAME_SIZE);
			if (!Net_Compare(name, old))
				slot = i;
			else if (p->Renamed && slot == NOBODY)
			{
				c8 cut[NETPARTY_NAME_SIZE];
				Net_Copy(cut, name, NETPARTY_NAME_SIZE - 1);
				c8* end = old;
				while (end[1])
					end++;
				*end = 0;
				if (!Net_Compare(cut, old))
					slot = i;
			}
		}
	}
	if (slot == NOBODY)
	{
		NetParty_PutRefuse(from, key, s_Status == NETPARTY_LOBBY ? NETPARTY_REASON_FULL : NETPARTY_REASON_STARTED);
		return;
	}
	p = &s_Party.Peers[slot];
	NetParty_ResetPeer(p, from, key);
	p->PlayersDue = TRUE;
	if (s_Status == NETPARTY_MATCH)
	{
		NetParty_Return(slot);
		return;
	}
	p->Renamed = FALSE;
	if (NetParty_IsNameUsed(name, slot))
	{
		p->Renamed = TRUE;
		c8* end = name;
		while (*end && end != name + NAME - 1)
			end++;
		end[1] = 0;
		for (*end = '2'; NetParty_IsNameUsed(name, slot); ++*end) {}
	}
	Net_Copy(s_Party.Names[slot], name, NETPARTY_NAME_SIZE);
	s_Party.Playing |= BIT(slot);
	NetParty_TellPlayers();
	NetParty_Tell(NETPARTY_EVENT_PLAYERS, slot);
}

//-----------------------------------------------------------------------------
// Guest: who is in the room, and if the match goes on
static void NetParty_OnPlayers(NetParty_Peer* p, const u8* data, u8 size)
{
	if (size != PLAYERS_DATA || data[4] != NETPARTY_PLAYERS || !data[3] || data[3] >= NETPARTY_PLAYERS
		|| (data[1] != NETPARTY_LOBBY && data[1] != NETPARTY_MATCH) || !(data[5] & 1) || !(data[5] & BIT(data[3])))
		return;
	#if (NETPARTY_PLAYERS < 8)
	if (data[5] >> NETPARTY_PLAYERS)
		return;
	#endif
	bool entering = s_Status == NETPARTY_JOINING;
	if (!entering && (data[3] != s_Party.Slot || (i8)(data[0] - s_Party.Revision) <= 0))
		return;									// An old one
	s_Party.Revision = data[0];
	u8 status = data[1], match = data[2], before = s_Party.Playing;
	bool changed = FALSE;
	s_Party.Slot = data[3];
	s_Party.Playing = data[5];
	if (entering || (i8)(data[6] - p->Got) > 0)
		p->Got = data[6];						// The messages before this one are not for me
	data += 7;
	for (u8 i = 0; i < NETPARTY_OPTIONS_SIZE; ++i)
	{
		if (s_Party.Options[i] != *data)
			changed = TRUE;
		s_Party.Options[i] = *data++;
	}
	for (u8 i = 0; i < NETPARTY_PLAYERS; ++i, data += NAME)
		if (s_Party.Playing & BIT(i))
			NetParty_GetText(s_Party.Names[i], data, NAME);
	if (entering)
	{
		s_Status = NETPARTY_LOBBY;
		s_Party.Match = status == NETPARTY_MATCH ? match - 1 : match;
		NetParty_Tell(NETPARTY_EVENT_ENTERED, s_Party.Slot);
	}
	else if (s_Status == NETPARTY_LOBBY && (changed || before != s_Party.Playing))
		NetParty_Tell(NETPARTY_EVENT_PLAYERS, 0);
	else if (s_Status == NETPARTY_MATCH && status == NETPARTY_MATCH)
		for (u8 i = 0; i < NETPARTY_PLAYERS; ++i)
			if (before & ~s_Party.Playing & BIT(i))
				NetParty_Tell(NETPARTY_EVENT_LEFT, i);
	if (status == NETPARTY_MATCH && s_Status == NETPARTY_LOBBY && match != s_Party.Match)
	{
		s_Party.Match = match;
		s_Party.Lost = 0;
		NetParty_Begins();
	}
	else if (status == NETPARTY_LOBBY && s_Status == NETPARTY_MATCH)
	{
		s_Status = NETPARTY_LOBBY;
		s_Party.Lost = 0;
		NetParty_Tell(NETPARTY_EVENT_ENDED, NETPARTY_REASON_FINISHED);
	}
}

//-----------------------------------------------------------------------------
// Guest: the state of the game
static void NetParty_OnState(const u8* data, u8 size)
{
	u8 playing = data[3], lost = data[4];
	if (!(playing & BIT(s_Party.Slot)))
		return;
	u8 left = s_Party.Playing & ~playing, change = (s_Party.Lost ^ lost) & playing;
	s_Party.Playing &= playing;
	s_Party.Lost = lost & playing;
	for (u8 i = 0; i < NETPARTY_PLAYERS; ++i)
	{
		if (left & BIT(i))
			NetParty_Tell(NETPARTY_EVENT_LEFT, i);
		else if ((change & BIT(i)) && i != s_Party.Slot)
			NetParty_Tell((lost & BIT(i)) ? NETPARTY_EVENT_LOST : NETPARTY_EVENT_BACK, i);
	}
	s_Party.Event(NETPARTY_EVENT_STATE, 0, data + STATE_DATA, size - STATE_DATA);
}

//-----------------------------------------------------------------------------
// Input or state: only if it is newer than the last one
static bool NetParty_IsNew(NetParty_Peer* p, const u8* data)
{
	u16 number = data[0] | ((u16)data[1] << 8);
	if (p->HasNumber && (i16)(number - p->Number) <= 0)
		return FALSE;
	p->Number = number;
	p->HasNumber = TRUE;
	return TRUE;
}

//-----------------------------------------------------------------------------
static void NetParty_OnMessage(NetParty_Peer* p, u8 slot, const u8* data, u8 size)
{
	if (size < 3 || size > 3 + NETPARTY_TEXT_SIZE - 1 || data[2] > KIND_GAME)
		return;
	if (data[0] != (u8)(p->Got + 1))
	{
		p->AckDue = TRUE;						// Repeated: my confirmation was lost
		return;
	}
	if (IS_HOST())
	{
		// To everybody. Without a place in the queue it is not confirmed, and comes again
		if (!NetParty_HasRoom())
			return;
		p->Got++;
		p->AckDue = TRUE;
		NetParty_Post(slot, data[2], data + 3, size - 3);
	}
	else if (data[1] < NETPARTY_PLAYERS)
	{
		p->Got++;
		p->AckDue = TRUE;
		NetParty_Deliver(data[1], data[2], data + 3, size - 3);
	}
}

//-----------------------------------------------------------------------------
static void NetParty_Packet(const Net_Address* from, u8 size)
{
	const u8* data = g_NetBuffer;
	if (size < HEADER || data[0] != 'G' || data[1] != 'P')
		return;
	u8 version = data[2], type = data[3], confirmed = data[8];
	u16 id = data[4] | ((u16)data[5] << 8);
	u16 key = data[6] | ((u16)data[7] << 8);
	data += HEADER;
	size -= HEADER;

	// Without a room in common
	if (type == TYPE_ROOM)
	{
		if (s_Status == NETPARTY_BROWSING)
			NetParty_OnRoom(from, id, version, data, size);
		return;
	}
	bool host = IN_ROOM() && IS_HOST();
	if (type == TYPE_ASK)
	{
		if (host && size >= GAME && NetParty_IsGame(data))
		{
			s_Party.Asker = *from;
			s_Party.AskerDue = TRUE;
		}
		return;
	}
	if (id != s_Party.Id || s_Status < NETPARTY_JOINING)
		return;
	if (type == TYPE_JOIN)
	{
		if (host)
			NetParty_OnJoin(from, key, version, data, size);
		return;
	}

	// From somebody I know
	NetParty_Peer* p = s_Party.Peers;
	u8 slot = 0;
	if (host)
	{
		do
		{
			if (++slot == NETPARTY_PLAYERS)
				return;
			++p;
		}
		while (!(s_Party.Playing & BIT(slot)) || p->Key != key);
	}
	if (p->Key != key || !Net_Port_IsSame(&p->Address, from))
		return;
	if (type == TYPE_REFUSE)
	{
		if (s_Status == NETPARTY_JOINING && size)
			NetParty_End(NETPARTY_EVENT_REFUSED, data[0]);
		return;
	}
	if (version != PARTY_VERSION || (s_Status == NETPARTY_JOINING && type != TYPE_PLAYERS))
		return;
	p->Heard = s_Party.Tick;
	if (type == TYPE_BYE)
	{
		if (host)
			NetParty_Remove(slot, TRUE);
		else
			NetParty_End(NETPARTY_EVENT_ENDED, NETPARTY_REASON_HOST_LEFT);
		return;
	}
	if (host && (s_Party.Lost & BIT(slot)))
		NetParty_Return(slot);
	// Confirmation of my messages, unless it is of an old datagram
	u8 more = confirmed - p->Confirmed;
	if (more && more < (u8)(s_Party.Next - p->Confirmed))
	{
		p->Confirmed = confirmed;
		p->Resend = p->Missed = FALSE;
	}
	if (type == TYPE_MESSAGE)
		NetParty_OnMessage(p, slot, data, size);
	else if (host)
	{
		if (type == TYPE_INPUT && s_Status == NETPARTY_MATCH && size >= INPUT_DATA && size <= INPUT_DATA + NETPARTY_INPUT_SIZE
			&& data[2] == s_Party.Match && NetParty_IsNew(p, data))
			s_Party.Event(NETPARTY_EVENT_INPUT, slot, data + INPUT_DATA, size - INPUT_DATA);
		// It does not know that the match started or ended
		else if (type == TYPE_ALIVE && size == 2 && (data[0] != s_Status || data[1] != s_Party.Match))
			p->PlayersDue = TRUE;
	}
	else if (type == TYPE_PLAYERS)
		NetParty_OnPlayers(p, data, size);
	else if (type == TYPE_STATE && size >= STATE_DATA && size <= STATE_DATA + NETPARTY_STATE_SIZE)
	{
		if (s_Status != NETPARTY_MATCH || data[2] != s_Party.Match)
			p->AckDue = TRUE;					// Tells the host that I do not know this match
		else if (NetParty_IsNew(p, data))
			NetParty_OnState(data, size);
	}
}

//=============================================================================
// UPDATE
//=============================================================================

//-----------------------------------------------------------------------------
// The time passed without me (a disk access, a device that did not answer): nobody is lost because of it
static void NetParty_Forgive(u16 time)
{
	for (u8 i = 0; i < NETPARTY_PLAYERS; ++i)
		s_Party.Peers[i].Heard += time;
	for (u8 i = 0; i < NETPARTY_ROOMS; ++i)
		s_Party.List[i].Seen += time;
	s_Party.StartTime += time;
}

//-----------------------------------------------------------------------------
static void NetParty_Browsing()
{
	NetParty_Room* r = s_Party.List;
	for (u8 i = 0; i < s_Party.Rooms; ++i, ++r)
		if ((u16)(s_Party.Tick - r->Seen) >= EXPIRE_TIME)
		{
			s_Party.Rooms--;
			for (u8 j = i; j < s_Party.Rooms; ++j, ++r)
				r[0] = r[1];
			NetParty_Tell(NETPARTY_EVENT_ROOMS, i);
			return;
		}
	if ((u16)(s_Party.Tick - s_Party.AskTime) >= ASK_TIME)
	{
		s_Party.AskTime = s_Party.Tick;
		NetParty_PutAsk();
	}
}

//-----------------------------------------------------------------------------
void NetParty_Update()
{
	u16 now = NET_TICKS();
	if (s_Status == NETPARTY_OFF || now == s_Party.Tick)
		return;
	u16 passed = now - s_Party.Tick;
	s_Party.Tick = now;
	if (passed >= STALL_TIME)
		NetParty_Forgive(passed);

	// One call, and another one if datagrams are piling up
	Net_Address from;
	Net_Port_BeginStep(s_Party.Busy >= 3 ? 2 : 1);
	u8 size = Net_Port_Receive(&from);
	if (!size)
		s_Party.Busy = 0;
	else
	{
		if (s_Party.Busy < 3)
			s_Party.Busy++;
		do
			NetParty_Packet(&from, size);
		while ((size = Net_Port_Receive(&from)));
	}
	if (!Net_Port_IsReady())
		return;									// Net_Port_Receive() opens it again

	if (s_Status == NETPARTY_BROWSING)
	{
		NetParty_Browsing();
		return;
	}
	if (s_Status == NETPARTY_JOINING)
	{
		if ((u16)(now - s_Party.StartTime) >= NET_SECONDS(5))
			NetParty_End(NETPARTY_EVENT_REFUSED, NETPARTY_REASON_NO_ANSWER);
		else if ((u16)(now - s_Party.JoinTime) >= JOIN_TIME)
		{
			s_Party.JoinTime = now;
			NetParty_PutJoin();
		}
		return;
	}

	// Silence
	if (IS_HOST())
	{
		u8 bits = NetParty_GetPeers();
		u16 limit = s_Status == NETPARTY_MATCH ? NETPARTY_LOST_TIME : NETPARTY_HOST_TIME;
		for (u8 i = 1; i < NETPARTY_PLAYERS; ++i)
			if ((bits & BIT(i)) && (u16)(now - s_Party.Peers[i].Heard) >= limit)
				NetParty_Remove(i, FALSE);
	}
	else if ((u16)(now - s_Party.Peers[0].Heard) >= NETPARTY_HOST_TIME)
	{
		NetParty_End(NETPARTY_EVENT_ENDED, NETPARTY_REASON_HOST_LOST);
		return;
	}
	NetParty_SendNext();
}

//=============================================================================
// FUNCTIONS OF THE GAME
//=============================================================================

//-----------------------------------------------------------------------------
bool NetParty_Open(const c8* game, const c8* name, NetParty_EventCB cb)
{
	NetParty_Close();
	Net_Copy(s_Party.Game, game, NETPARTY_GAME_SIZE);
	Net_Copy(s_Party.Me, name, NETPARTY_NAME_SIZE);
	// The range of ports that net_unapi.c recovers after a reset
	u16 port = 5381;
	for (const c8* c = s_Party.Game; *c; ++c)
		port = port * 33 + (u8)*c;
	s_Party.Port = 45000u + (port & 0x3FFF);
	s_Party.Event = cb;
	if (!Net_Port_Open(s_Party.Port))
		return FALSE;
	s_Party.Tick = NET_TICKS();
	s_Party.Busy = s_Party.Row = s_Party.Turn = 0;
	NetParty_Browse();
	return TRUE;
}

//-----------------------------------------------------------------------------
void NetParty_SetName(const c8* name)
{
	Net_Copy(s_Party.Me, name, NETPARTY_NAME_SIZE);
}

//-----------------------------------------------------------------------------
void NetParty_Close()
{
	if (s_Status == NETPARTY_OFF)
		return;
	NetParty_Leave();
	Net_Port_Close();
	s_Status = NETPARTY_OFF;
}

//-----------------------------------------------------------------------------
bool NetParty_Create(const c8* room, const u8* options)
{
	if (s_Status != NETPARTY_BROWSING || !s_Party.Me[0])
		return FALSE;
	NetParty_Browse();
	s_Status = NETPARTY_LOBBY;
	s_Party.Id = NetParty_NewKey();
	s_Party.Slot = 0;
	s_Party.Playing = 1;
	s_Party.Match = 0;
	s_Party.Next = 1;
	s_Party.AskerDue = FALSE;
	s_Party.AskTime = s_Party.Tick - ROOM_TIME;
	Net_Copy(s_Party.Room, room, NETPARTY_ROOM_SIZE);
	Net_Copy(s_Party.Names[0], s_Party.Me, NETPARTY_NAME_SIZE);
	NetParty_AddBytes(s_Party.Options, options, NETPARTY_OPTIONS_SIZE);
	NetParty_Tell(NETPARTY_EVENT_ENTERED, 0);
	return TRUE;
}

//-----------------------------------------------------------------------------
void NetParty_SetOptions(const u8* options)
{
	if (s_Status != NETPARTY_LOBBY || !IS_HOST())
		return;
	NetParty_AddBytes(s_Party.Options, options, NETPARTY_OPTIONS_SIZE);
	NetParty_TellPlayers();
}

//-----------------------------------------------------------------------------
bool NetParty_Join(u8 index)
{
	if (s_Status != NETPARTY_BROWSING || index >= s_Party.Rooms || !s_Party.Me[0])
		return FALSE;
	NetParty_Room* r = &s_Party.List[index];
	s_Party.Id = r->Id;
	s_Party.Key = NetParty_NewKey();
	s_Party.Next = 1;
	Net_Copy(s_Party.Room, r->Name, NETPARTY_ROOM_SIZE);
	NetParty_ResetPeer(&s_Party.Peers[0], &r->Address, s_Party.Key);
	s_Party.StartTime = s_Party.Tick;
	s_Party.JoinTime = s_Party.Tick - JOIN_TIME;
	s_Status = NETPARTY_JOINING;
	return TRUE;
}

//-----------------------------------------------------------------------------
void NetParty_Leave()
{
	if (s_Status == NETPARTY_OFF)
		return;
	if (s_Status >= NETPARTY_JOINING)
	{
		NetParty_Peer* p = s_Party.Peers;
		for (u8 bits = NetParty_GetPeers(); bits; bits >>= 1, ++p)
			if (bits & 1)
				NetParty_PutBye(p);
	}
	NetParty_Browse();
}

//-----------------------------------------------------------------------------
bool NetParty_Start()
{
	if (s_Status != NETPARTY_LOBBY || !IS_HOST())
		return FALSE;
	s_Party.Match++;
	s_Party.Lost = 0;
	NetParty_TellPlayers();
	NetParty_Begins();
	return TRUE;
}

//-----------------------------------------------------------------------------
void NetParty_Finish()
{
	if (s_Status != NETPARTY_MATCH || !IS_HOST())
		return;
	s_Status = NETPARTY_LOBBY;
	s_Party.Playing &= ~s_Party.Lost;
	s_Party.Lost = 0;
	NetParty_TellPlayers();
	NetParty_Tell(NETPARTY_EVENT_ENDED, NETPARTY_REASON_FINISHED);
}

//-----------------------------------------------------------------------------
static void NetParty_SetData(const u8* data, u8 size, u8 header)
{
	u8* out = s_Party.Data + HEADER;
	s_Party.Number++;
	*out++ = (u8)s_Party.Number;
	*out++ = (u8)(s_Party.Number >> 8);
	*out++ = s_Party.Match;
	if (header == STATE_DATA)
	{
		*out++ = s_Party.Playing;
		*out++ = s_Party.Lost;
	}
	NetParty_AddBytes(out, data, size);
	s_Party.DataSize = HEADER + header + size;
	for (u8 i = 0; i < NETPARTY_PLAYERS; ++i)
		s_Party.Peers[i].DataDue = TRUE;
}

//-----------------------------------------------------------------------------
void NetParty_SendInput(const u8* data, u8 size)
{
	if (s_Status == NETPARTY_MATCH && !IS_HOST() && size <= NETPARTY_INPUT_SIZE)
		NetParty_SetData(data, size, INPUT_DATA);
}

//-----------------------------------------------------------------------------
void NetParty_SendState(const u8* data, u8 size)
{
	if (s_Status == NETPARTY_MATCH && IS_HOST() && size <= NETPARTY_STATE_SIZE)
		NetParty_SetData(data, size, STATE_DATA);
}

//-----------------------------------------------------------------------------
bool NetParty_SendChat(const c8* text)
{
	u8 size = 0;
	while (text[size] && size < NETPARTY_TEXT_SIZE - 1)
		size++;
	return size && NetParty_Post(s_Party.Slot, KIND_CHAT, (const u8*)text, size);
}

//-----------------------------------------------------------------------------
bool NetParty_SendEvent(const u8* data, u8 size)
{
	return size < NETPARTY_TEXT_SIZE && NetParty_Post(s_Party.Slot, KIND_GAME, data, size);
}

//-----------------------------------------------------------------------------
u8 NetParty_GetStatus() { return s_Status; }
u8 NetParty_GetRoomCount() { return s_Party.Rooms; }
const NetParty_Room* NetParty_GetRoom(u8 index) { return &s_Party.List[index]; }
bool NetParty_IsHost() { return IN_ROOM() && IS_HOST(); }
u8 NetParty_GetSlot() { return s_Party.Slot; }
bool NetParty_IsPlaying(u8 slot) { return (s_Party.Playing & BIT(slot)) != 0; }
bool NetParty_IsLost(u8 slot) { return (s_Party.Lost & BIT(slot)) != 0; }
const c8* NetParty_GetName(u8 slot) { return s_Party.Names[slot]; }
const u8* NetParty_GetOptions() { return s_Party.Options; }
u16 NetParty_GetSilence() { return s_Party.Tick - s_Party.Peers[0].Heard; }

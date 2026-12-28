// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Real-time rooms in the local network: one host and its guests
//─────────────────────────────────────────────────────────────────────────────
// How to use it and what it costs: engine/doc/network/PARTY.md. Datagrams: engine/doc/network/PROTOCOL.md.
//
// Who creates the room is the host and runs the game. Each step, the guests send their input to the host
// and the host sends the state of the game to each guest: a new one takes the place of a lost one. Chat
// and events of the game arrive to everybody once and in the same order.
//
// Needs NET_USE_PORT = TRUE in msxgl_config.h, and a device with NET_CAP_PORT (UNAPI).
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "network/net.h"

//=============================================================================
// CONFIGURATION (override in msxgl_config.h)
//=============================================================================

// Players of a room, host included: 2 to 8
#ifndef NETPARTY_PLAYERS
	#define NETPARTY_PLAYERS		3
#endif
// Rooms in the list
#ifndef NETPARTY_ROOMS
	#define NETPARTY_ROOMS			6
#endif
// Longest state of the game, in bytes: up to 238
#ifndef NETPARTY_STATE_SIZE
	#define NETPARTY_STATE_SIZE		200
#endif
// Messages (chat and events) kept until everybody has them: 4, 8, 16 or 32. 67 bytes each
#ifndef NETPARTY_QUEUE
	#define NETPARTY_QUEUE			8
#endif
// Silence until a player is lost, in ticks. In a match its place is kept
#ifndef NETPARTY_LOST_TIME
	#define NETPARTY_LOST_TIME		NET_SECONDS(3)
#endif
// Silence of the host until the room is over for a guest, and of a guest until it is out of the lobby, in ticks
#ifndef NETPARTY_HOST_TIME
	#define NETPARTY_HOST_TIME		NET_SECONDS(8)
#endif

#define NETPARTY_GAME_SIZE			9		// Game id: 8 characters and the final 0
#define NETPARTY_NAME_SIZE			11		// Name of a player: 10 characters and the final 0
#define NETPARTY_ROOM_SIZE			13		// Name of a room: 12 characters and the final 0
#define NETPARTY_OPTIONS_SIZE		8		// Bytes that belong to the game
#define NETPARTY_INPUT_SIZE			16		// Longest input of a guest
#define NETPARTY_TEXT_SIZE			65		// Chat or event: 64 bytes, and a final 0

//=============================================================================
// DEFINES
//=============================================================================

// Enum: NETPARTY_STATUS
enum NETPARTY_STATUS
{
	NETPARTY_OFF = 0,
	NETPARTY_BROWSING,				// Listing the open rooms
	NETPARTY_JOINING,				// Waiting for the answer of a host
	NETPARTY_LOBBY,					// In a room, before the match
	NETPARTY_MATCH,
};

// Enum: NETPARTY_REASON
// Why I could not enter a room, or why it is over
enum NETPARTY_REASON
{
	NETPARTY_REASON_NONE = 0,
	NETPARTY_REASON_FULL,
	NETPARTY_REASON_STARTED,		// The match has started and I was not in it
	NETPARTY_REASON_VERSION,		// Another version of the protocol, or another maximum of players
	NETPARTY_REASON_NO_ANSWER,
	NETPARTY_REASON_FINISHED,		// The host ended the match with NetParty_Finish()
	NETPARTY_REASON_HOST_LEFT,
	NETPARTY_REASON_HOST_LOST,
};

// Enum: NETPARTY_EVENT
enum NETPARTY_EVENT
{
	NETPARTY_EVENT_ROOMS = 0,		// The list of rooms changed
	NETPARTY_EVENT_REFUSED,			// slot = reason (see <NETPARTY_REASON>). I am browsing again
	NETPARTY_EVENT_ENTERED,			// I am in the lobby, in place slot
	NETPARTY_EVENT_PLAYERS,			// Lobby: somebody came or left, or the options changed
	NETPARTY_EVENT_START,			// The match starts (or I am back in it)
	NETPARTY_EVENT_INPUT,			// Host: data = input of slot
	NETPARTY_EVENT_STATE,			// Guest: data = state of the game
	NETPARTY_EVENT_CHAT,			// slot said data, a text with its final 0. My own messages come back too
	NETPARTY_EVENT_GAME,			// slot sent data with NetParty_SendEvent(). My own ones come back too
	NETPARTY_EVENT_LOST,			// Match: slot is silent. Its place is kept
	NETPARTY_EVENT_BACK,			// Match: slot is back
	NETPARTY_EVENT_LEFT,			// Match: slot left
	NETPARTY_EVENT_ENDED,			// slot = reason. After FINISHED I am in the lobby; otherwise, browsing again
};

// Event callback signature. data is only valid during the call.
// The callback can send, but must not call NetParty_Open, Close, Create, Join, Leave, Start or Finish.
typedef void (*NetParty_EventCB)(u8 event, u8 slot, const u8* data, u8 size);

// A room of the list
typedef struct
{
	Net_Address Address;
	u16 Id;
	u16 Seen;
	u8  Refusal;					// Reason why it cannot be entered (see <NETPARTY_REASON>), or NETPARTY_REASON_NONE
	u8  Players, Max;
	u8  Options[NETPARTY_OPTIONS_SIZE];
	c8  Name[NETPARTY_ROOM_SIZE];
	c8  Host[NETPARTY_NAME_SIZE];
} NetParty_Room;

//=============================================================================
// FUNCTIONS
//=============================================================================

//-----------------------------------------------------------------------------
// Group: Room

// Function: NetParty_Open
// Open the network and start listing rooms. Net_Initialize() must have been called. May block for up to 10 s.
//
// Parameters:
//   game - Name of the game and version of its rules: up to 8 characters. Different ones do not see each other
//   name - Name of the player
//   cb   - Function that receives the events
//
// Return:
//   FALSE if the device cannot do it (see NET_CAP_PORT)
bool NetParty_Open(const c8* game, const c8* name, NetParty_EventCB cb);

// Function: NetParty_SetName
// Change the name of the player, before <NetParty_Create> or <NetParty_Join>. <NetParty_Open> may receive "" if it is not known yet:
// nobody enters a room without a name.
void NetParty_SetName(const c8* name);

// Function: NetParty_Close
// Leave the room, if any, and close the network
void NetParty_Close();

// Function: NetParty_Update
// Handle the network. To be called once each frame, in menus too. Makes one or two calls to receive and up to one to send.
void NetParty_Update();

// Function: NetParty_GetStatus
// Get the status (see <NETPARTY_STATUS>)
u8 NetParty_GetStatus();

// Function: NetParty_GetRoomCount
u8 NetParty_GetRoomCount();

// Function: NetParty_GetRoom
// Get a room of the list, from 0. A room expires after 5 s of silence.
const NetParty_Room* NetParty_GetRoom(u8 index);

// Function: NetParty_Create
// Create a room, from the list. I am the host, in place 0.
//
// Parameters:
//   room    - Name of the room
//   options - NETPARTY_OPTIONS_SIZE bytes of the game, seen by everybody
bool NetParty_Create(const c8* room, const u8* options);

// Function: NetParty_SetOptions
// Host, in the lobby: change the options
void NetParty_SetOptions(const u8* options);

// Function: NetParty_Join
// Ask to enter a room of the list. The answer is ENTERED or REFUSED; in a match that I was in, ENTERED and START.
bool NetParty_Join(u8 index);

// Function: NetParty_Leave
// Leave the room and list again. If I am the host, the room is over for everybody.
void NetParty_Leave();

// Function: NetParty_Start
// Host, in the lobby: start the match with those who are here.
bool NetParty_Start();

// Function: NetParty_Finish
// Host: end the match. Everybody goes back to the lobby.
void NetParty_Finish();

// Function: NetParty_IsHost
bool NetParty_IsHost();

// Function: NetParty_GetSlot
// Get my place: 0 is the host. It does not change while I am in the room
u8 NetParty_GetSlot();

// Function: NetParty_IsPlaying
// There is somebody in a place, maybe lost (see <NetParty_IsLost>)
bool NetParty_IsPlaying(u8 slot);

// Function: NetParty_IsLost
bool NetParty_IsLost(u8 slot);

// Function: NetParty_GetName
// Get the name of a player. If two choose the same one, the host adds a number to the second.
const c8* NetParty_GetName(u8 slot);

// Function: NetParty_GetOptions
const u8* NetParty_GetOptions();

// Function: NetParty_GetSilence
// Guest: ticks since the host was heard, to warn the player
u16 NetParty_GetSilence();

//-----------------------------------------------------------------------------
// Group: Data

// Function: NetParty_SendInput
// Guest, in the match: send my input, up to NETPARTY_INPUT_SIZE bytes. It may be lost: send the whole input each step,
// not only what changed. The data is copied.
void NetParty_SendInput(const u8* data, u8 size);

// Function: NetParty_SendState
// Host, in the match: send the state to every guest, up to NETPARTY_STATE_SIZE bytes. It may be lost: send the whole
// state each step. The data is copied. It takes one frame for each guest.
void NetParty_SendState(const u8* data, u8 size);

// Function: NetParty_SendChat
// Say something, up to 64 characters. It arrives to everybody, me included, once and in the same order as the events.
//
// Return:
//   FALSE if there are too many messages waiting: try later
bool NetParty_SendChat(const c8* text);

// Function: NetParty_SendEvent
// Like the chat, with up to 64 bytes of the game
bool NetParty_SendEvent(const u8* data, u8 size);

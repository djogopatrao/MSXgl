// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Room for turn-based games: two players, observers, chat and clock
//─────────────────────────────────────────────────────────────────────────────
// The same room works over the internet (an IRC channel) and in the local network.
// How to use it: engine/doc/network/HOWTO.md. Messages: engine/doc/network/PROTOCOL.md.
//
// The game keeps its board and rules. The room pairs the players, delivers moves in order and only
// once, shares the clock, carries the chat, counts the observers and survives lost connections.
// Not for action games: a move takes about 0.3 s over the internet.
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "network/net_link.h"
#include "game/turn_clock.h"

//=============================================================================
// CONFIGURATION (override in msxgl_config.h)
//=============================================================================

// Build the rooms of the local network
#ifndef NETROOM_USE_LAN
	#define NETROOM_USE_LAN			TRUE
#endif
// Build the rooms of the internet
#ifndef NETROOM_USE_IRC
	#define NETROOM_USE_IRC			TRUE
#endif
// Maximum number of observers counted
#ifndef NETROOM_OBSERVERS
	#define NETROOM_OBSERVERS		16
#endif

#define NETROOM_NAME_SIZE			11		// Name of a player: 10 characters and the final 0
#define NETROOM_ROOM_SIZE			13		// Name of a room: 12 characters and the final 0
#define NETROOM_TEXT_SIZE			65		// Move or chat: 64 characters and the final 0
#define NETROOM_SNAPSHOT_SIZE		41		// State of the game: 40 characters and the final 0

//=============================================================================
// DEFINES
//=============================================================================

enum NETROOM_LINK { NETROOM_LINK_LAN = 0, NETROOM_LINK_IRC };
enum NETROOM_ROLE { NETROOM_ROLE_PLAYER = 0, NETROOM_ROLE_OBSERVER };
enum NETROOM_FIRST { NETROOM_FIRST_ME = 0, NETROOM_FIRST_OTHER, NETROOM_FIRST_RANDOM };

// Enum: NETROOM_STATE
// State of the room
enum NETROOM_STATE
{
	NETROOM_OFF = 0,
	NETROOM_CONNECTING,				// Entering the room
	NETROOM_WAITING,				// Waiting for the other player; for an observer, for a game
	NETROOM_STARTING,				// The players are agreeing
	NETROOM_PLAYING,
	NETROOM_ENDED,					// The game is over. NetRoom_Rematch() plays again
	NETROOM_ABANDONED,				// The other player left. NetRoom_Rematch() waits for somebody else
	NETROOM_FULL,					// Two others are playing. I play when one leaves
	NETROOM_DENIED,					// The players do not want observers
	NETROOM_FAILED,					// No connection, and no more tries. See <NetRoom_GetStatusText>
};

// Enum: NETROOM_RESULT
enum NETROOM_RESULT
{
	NETROOM_RESULT_NONE = 0,
	NETROOM_RESULT_SIDE0,			// Side 0 won
	NETROOM_RESULT_SIDE1,			// Side 1 won
	NETROOM_RESULT_DRAW,
};

// Enum: NETROOM_EVENT
// Events for the game. side: who did it
enum NETROOM_EVENT
{
	NETROOM_EVENT_STATE = 0,		// The state or the status text changed
	NETROOM_EVENT_START,			// New game: reset the board and call NetRoom_SetSnapshot()
	NETROOM_EVENT_SYNC,				// Observer: draw the board described in text
	NETROOM_EVENT_MOVE,				// Move in text: play it and call NetRoom_SetSnapshot()
	NETROOM_EVENT_CHAT,				// side said text
	NETROOM_EVENT_RESIGN,			// side resigned: the game is over
	NETROOM_EVENT_TIMEOUT,			// side ran out of time: the game is over
	NETROOM_EVENT_DRAW_OFFER,		// side offers a draw: NetRoom_AnswerDraw()
	NETROOM_EVENT_DRAW_ACCEPTED,	// The game is over
	NETROOM_EVENT_DRAW_REFUSED,
	NETROOM_EVENT_REMATCH,			// side wants another game: NetRoom_Rematch()
	NETROOM_EVENT_OBSERVERS,		// The number of observers changed
	NETROOM_EVENT_PEER_LOST,		// The connection of side was lost. The game goes on if it comes back
	NETROOM_EVENT_PEER_BACK,
	NETROOM_EVENT_PEER_LEFT,		// side left the room
	NETROOM_EVENT_DESYNC,			// The boards are different: a bug, or different versions of the game
};

// Event callback signature. text is only valid during the call.
// The callback can send moves and chat, but must not call NetRoom_Join() or NetRoom_Leave().
typedef void (*NetRoom_EventCB)(u8 event, u8 side, const c8* text);

// Room parameters. The texts must stay valid until NetRoom_Join() returns.
// When two players meet, the options of the one who was waiting are used.
typedef struct
{
	const c8* GameId;				// Name of the game and version of its rules: up to 8 letters and digits
	const c8* Room;					// Name of the room. See <NetRoom_CleanName>
	const c8* Name;					// Name of the player. See <NetRoom_CleanName>
	const c8* Server;				// IRC server. See <NetIRC_CheckServer>
	u8  Link;						// See <NETROOM_LINK>
	u8  Role;						// See <NETROOM_ROLE>
	u8  First;						// Who moves first (see <NETROOM_FIRST>). In a rematch, the other one
	bool AllowObservers;			// Internet only
	u8  ClockMode;					// See <TURNCLOCK_MODE>
	u8  ClockIncrement;				// Seconds
	u16 ClockTime;					// Seconds
	bool Is50Hz;					// See <TurnClock_Initialize>
	NetRoom_EventCB Event;
} NetRoom_Config;

//=============================================================================
// FUNCTIONS
//=============================================================================

//-----------------------------------------------------------------------------
// Group: Room

// Function: NetRoom_Join
// Enter a room. Net_Initialize() must have been called. The events come from NetRoom_Update().
//
// Return:
//   FALSE if the parameters or the device do not allow it (see <NetRoom_GetStatusText>)
bool NetRoom_Join(const NetRoom_Config* config);

// Function: NetRoom_Leave
// Leave the room. The other player is told.
void NetRoom_Leave();

// Function: NetRoom_Update
// Handle the room. Must be called every frame, also inside menus and text input.
void NetRoom_Update();

// Function: NetRoom_GetState
// Get the state (see <NETROOM_STATE>)
u8 NetRoom_GetState();

// Function: NetRoom_GetStatusText
// Get the state as a text to display, of up to 39 characters
const c8* NetRoom_GetStatusText();

// Function: NetRoom_GetSide
// Get my side: 0 moves first, 1 second
u8 NetRoom_GetSide();

// Function: NetRoom_GetTurn
// Get the side to move
u8 NetRoom_GetTurn();

// Function: NetRoom_IsMyTurn
// I can move now
bool NetRoom_IsMyTurn();

// Function: NetRoom_GetName
// Get the name of a side
const c8* NetRoom_GetName(u8 side);

// Function: NetRoom_GetResult
// Get the result (see <NETROOM_RESULT>)
u8 NetRoom_GetResult();

// Function: NetRoom_IsObserver
bool NetRoom_IsObserver();

// Function: NetRoom_AreObserversAllowed
// Tell if the current game can be watched: the players must be told
bool NetRoom_AreObserversAllowed();

// Function: NetRoom_GetObservers
// Get the number of observers
u8 NetRoom_GetObservers();

//-----------------------------------------------------------------------------
// Group: Game

// Function: NetRoom_SendMove
// Send my move, already played on my board.
//
// Parameters:
//   move     - Any text, defined by the game
//   snapshot - The game after the move. See <NetRoom_SetSnapshot>
//
// Return:
//   FALSE if it is not my turn
bool NetRoom_SendMove(const c8* move, const c8* snapshot);

// Function: NetRoom_SetSnapshot
// Describe the whole state of the game, in up to 40 characters without spaces. It brings observers
// up to date and checks that both boards are equal. To be called after START and MOVE.
void NetRoom_SetSnapshot(const c8* snapshot);

// Function: NetRoom_End
// The game is over by its rules. Both players must reach the same result.
void NetRoom_End(u8 result);

// Function: NetRoom_SendChat
// Say something. Observers cannot.
bool NetRoom_SendChat(const c8* text);

// Function: NetRoom_Resign
bool NetRoom_Resign();

// Function: NetRoom_OfferDraw
bool NetRoom_OfferDraw();

// Function: NetRoom_AnswerDraw
bool NetRoom_AnswerDraw(bool accept);

// Function: NetRoom_Rematch
// After the end: ask for another game, which starts when both ask. If the other player left, wait for somebody else.
bool NetRoom_Rematch();

// Function: NetRoom_CleanName
// Turn a text into a valid name of player or room: letters and digits, starting with a letter.
//
// Parameters:
//   dst - Result, in upper case
//   src - Text; can be the same as dst
//   max - NETROOM_NAME_SIZE or NETROOM_ROOM_SIZE
//
// Return:
//   FALSE if nothing is left
bool NetRoom_CleanName(c8* dst, const c8* src, u8 max);

// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  What network/net_irc.h and network/net_lan.h have in common
//─────────────────────────────────────────────────────────────────────────────
// A link carries lines of text between the members of a channel. Names tell who is who.
// It does not guarantee delivery: network/net_room.h does.
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "network/net.h"

// Longest name in a link, with the final 0
#define NET_NICK_SIZE				17

// Enum: NETLINK_STATE
// State of a link
enum NETLINK_STATE
{
	NETLINK_OFF = 0,
	NETLINK_CONNECTING,				// Looking for the server
	NETLINK_JOINING,				// Entering the channel
	NETLINK_READY,					// Can send
	NETLINK_RETRY,					// Connection lost or refused. It tries again by itself
	NETLINK_FAILED,					// It gave up. See the status text
};

// Enum: NETLINK_EVENT
// Events of a link
enum NETLINK_EVENT
{
	NETLINK_EVENT_READY = 0,		// I am in the channel, for the first time or again
	NETLINK_EVENT_LOST,				// I am out of the channel. The link tries to come back
	NETLINK_EVENT_FAILED,			// The link gave up
	NETLINK_EVENT_MESSAGE,			// from said text. isPrivate = to me only
	NETLINK_EVENT_JOINED,			// from entered the channel
	NETLINK_EVENT_LEFT,				// from left for good
	NETLINK_EVENT_DROPPED,			// The connection of from was lost: it may come back
	NETLINK_EVENT_MISSING,			// A private message was sent to from, who is not there
};

// Event callback signature. The texts are only valid during the call.
// The callback can send messages, but must not open or close links.
typedef void (*NetLink_EventCB)(u8 event, const c8* from, c8* text, bool isPrivate);

// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  One IRC channel, for games over the internet
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "network/net_link.h"

// Server used when the player does not choose another one
#ifndef NETIRC_DEFAULT_SERVER
	#define NETIRC_DEFAULT_SERVER	"irc.libera.chat"
#endif

// Longest server address, with the final 0
#define NETIRC_SERVER_SIZE			48

// Function: NetIRC_CheckServer
// Check a server address. Formats: "host", "host:port", "irc://host:port" and "ircs://host:port".
//   - no scheme: encrypted if the device can (port 6697), plain otherwise (port 6667)
//   - irc://     never encrypted (port 6667)
//   - ircs://    always encrypted (port 6697); NetIRC_Open() fails if the device cannot
bool NetIRC_CheckServer(const c8* server);

// Function: NetIRC_Open
// Connect to a server and enter a channel. Does not wait, except for the name lookup of some UNAPI.
//
// Parameters:
//   server  - Server address (see <NetIRC_CheckServer>)
//   nick    - Name wanted. If it is taken, another one is used: see <NetIRC_GetNick>
//   channel - Channel, with the '#'
//   cb      - Function that receives the events
//
// Return:
//   FALSE if the parameters or the device do not allow it
bool NetIRC_Open(const c8* server, const c8* nick, const c8* channel, NetLink_EventCB cb);

// Function: NetIRC_Close
void NetIRC_Close();

// Function: NetIRC_Update
// Handle the connection. Must be called every frame.
void NetIRC_Update();

// Function: NetIRC_Send
// Send a text.
//
// Parameters:
//   nick - Destination; NULL for the whole channel
//   text - Up to 180 characters
void NetIRC_Send(const c8* nick, const c8* text);

// Function: NetIRC_GetState
// Get the state (see <NETLINK_STATE>)
u8 NetIRC_GetState();

// Function: NetIRC_GetNick
// Get the name in use
const c8* NetIRC_GetNick();

// Function: NetIRC_GetStatusText
// Get the state as a text to display
const c8* NetIRC_GetStatusText();

// Function: NetIRC_IsEncrypted
// Tell if the connection to the server is encrypted
bool NetIRC_IsEncrypted();

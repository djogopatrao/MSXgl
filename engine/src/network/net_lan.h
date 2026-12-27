// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Two players in the local network, without a server
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "network/net_link.h"

// Function: NetLAN_Open
// Look for another player in the local network.
//
// Parameters:
//   tag  - Name of the game and of the room, without spaces. Only equal tags meet
//   nick - My name
//   cb   - Function that receives the events. All messages come as private
//
// Return:
//   FALSE if the device does not allow it
bool NetLAN_Open(const c8* tag, const c8* nick, NetLink_EventCB cb);

// Function: NetLAN_Close
void NetLAN_Close();

// Function: NetLAN_Update
// Handle the link. Must be called every frame.
void NetLAN_Update();

// Function: NetLAN_Send
// Send a text of up to 200 characters to the other player, if there is one. It may be lost.
void NetLAN_Send(const c8* text);

// Function: NetLAN_GetState
// Get the state (see <NETLINK_STATE>). NETLINK_READY = searching or with somebody
u8 NetLAN_GetState();

// Function: NetLAN_GetStatusText
const c8* NetLAN_GetStatusText();

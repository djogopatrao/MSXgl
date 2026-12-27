// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Portable network access: PicoVerse 2350 (yamanooto-rede firmware) and TCP/IP UNAPI
//─────────────────────────────────────────────────────────────────────────────
// The same game source runs as .ROM, .COM or .UF2: Net_Initialize() finds which
// device is present. Games should not use this module directly for play; see
// network/net_room.h and engine/doc/network/HOWTO.md.
//─────────────────────────────────────────────────────────────────────────────
#pragma once

#include "core.h"

//=============================================================================
// CONFIGURATION (override in msxgl_config.h)
//=============================================================================

// Build the driver for the PicoVerse 2350 cartridge with the yamanooto-rede firmware (I/O ports 5Ch-5Dh)
#ifndef NET_USE_PICO
	#define NET_USE_PICO			TRUE
#endif
// Build the driver for any TCP/IP UNAPI implementation
#ifndef NET_USE_UNAPI
	#define NET_USE_UNAPI			TRUE
#endif

//=============================================================================
// DEFINES
//=============================================================================

// Enum: NET_BACKEND
// Network device in use
enum NET_BACKEND
{
	NET_BACKEND_NONE = 0,			// No network: the game can still be played locally
	NET_BACKEND_PICO,				// PicoVerse 2350 cartridge
	NET_BACKEND_UNAPI,				// TCP/IP UNAPI
};

// Enum: NET_STATUS
// Connection status
enum NET_STATUS
{
	NET_STATUS_NO_DEVICE = 0,		// No supported network device
	NET_STATUS_OFFLINE,				// Device found, but not connected to a network (WiFi not configured or out of range)
	NET_STATUS_ONLINE,				// Connected to the local network
};

// Capabilities of the device
#define NET_CAP_TLS					0x01	// Encrypted connections
#define NET_CAP_IRC					0x02	// The device runs the IRC client by itself
#define NET_CAP_TCP					0x04	// TCP connections driven by the MSX
#define NET_CAP_IP					0x08	// Net_GetLocalIP() is available

// Longest datagram or IRC message, in bytes
#define NET_PACKET_MAX				255

// Time counter of the BIOS (1/50 or 1/60 s)
#ifndef NET_TICKS
	#define NET_TICKS()				(*(volatile u16*)0xFC9E)
#endif
#define NET_SECONDS(n)				((u16)((n) * 60u))

// Shared data of the backends
typedef struct
{
	u8  Backend;
	u8  Caps;
	u16 Seed;
} Net_Data;
extern Net_Data g_Net;

// Receive buffer shared by all the network modules. One more byte for a final 0
extern u8 g_NetBuffer[NET_PACKET_MAX + 1];

// Empty text
extern c8 g_NetNoText[1];

//=============================================================================
// FUNCTIONS
//=============================================================================

// Function: Net_Initialize
// Find the network device. May block for up to 10 s if the device has to turn its radio on.
//
// Return:
//   Device found (see <NET_BACKEND>)
u8 Net_Initialize();

// Function: Net_Shutdown
// Close every connection and undo what the UNAPI installed in memory. Must be called before going back to MSX-DOS.
void Net_Shutdown();

// Function: Net_GetBackend
// Get the device in use (see <NET_BACKEND>)
inline u8 Net_GetBackend() { return g_Net.Backend; }

// Function: Net_HasCaps
// Check capabilities (NET_CAP_*)
inline bool Net_HasCaps(u8 caps) { return (g_Net.Caps & caps) == caps; }

// Function: Net_GetStatus
// Get the connection status (see <NET_STATUS>). With UNAPI it takes a few milliseconds: do not call it every frame.
u8 Net_GetStatus();

// Function: Net_GetDeviceName
// Get the name of the device, for display
const c8* Net_GetDeviceName();

// Function: Net_GetSetupHint
// Get a short text that tells the player where the WiFi is configured. Both devices keep the network name and password by themselves.
const c8* Net_GetSetupHint();

// Function: Net_GetLocalIP
// Get the IP address of this MSX (4 bytes). Needs NET_CAP_IP.
bool Net_GetLocalIP(u8* ip);

// Function: Net_Random
// Get a pseudo-random number, seeded so that two identical MSX powered on together differ
u8 Net_Random();

//-----------------------------------------------------------------------------
// Group: UDP
// One datagram channel. The peer is the first one heard on the port

// Function: Net_UDP_Open
// Listen to a port of the local network. Until somebody is heard, datagrams go to everybody.
bool Net_UDP_Open(u16 port);

// Function: Net_UDP_Close
void Net_UDP_Close();

// Function: Net_UDP_IsReady
// The channel can send (the network is up)
bool Net_UDP_IsReady();

// Function: Net_UDP_Send
void Net_UDP_Send(const u8* data, u8 size);

// Function: Net_UDP_Receive
// Get a datagram in <g_NetBuffer>. Never waits.
//
// Return:
//   Size of the datagram; 0 if there is none
u8 Net_UDP_Receive();

//-----------------------------------------------------------------------------
// Group: Text
// Small text functions used by the network modules

// Copy at most max-1 characters and add the final 0
void Net_Copy(c8* dst, const c8* src, u8 max);

// Append a text and return the end of the result
c8* Net_Append(c8* end, const c8* src);

// Append a decimal number and return the end of the result
c8* Net_AppendInt(c8* end, u16 value);

// Append a 16-bit hexadecimal number and return the end of the result
c8* Net_AppendHex(c8* end, u16 value);

// Compare IRC names: upper and lower case are the same. Return 0 if equal, 1 if a > b, 0xFF if a < b
u8 Net_Compare(const c8* a, const c8* b);

// Check if a text starts with another one
bool Net_StartsWith(const c8* text, const c8* start);

// End the word at the first space and return what follows
c8* Net_Cut(c8* text);

// Read a decimal number
u16 Net_ParseInt(const c8* text);

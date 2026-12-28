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
// Build the functions Net_Port_*: datagrams from and to several computers. Needed by network/net_party
#ifndef NET_USE_PORT
	#define NET_USE_PORT			FALSE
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
#define NET_CAP_PORT				0x10	// Net_Port_*: datagrams from and to several computers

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

#if (NET_USE_PORT)
//-----------------------------------------------------------------------------
// Group: Port
// A UDP port that talks to several computers of the local network at the same time. Needs NET_CAP_PORT
// (and NET_USE_PORT in msxgl_config.h). It uses the same connection as Net_UDP_*: use one or the other.
//
// Every function below makes calls to the network device, and each one takes from about 1 to 5 ms
// (see engine/doc/network/PARTY.md). Two cases take much longer:
//   - Net_Port_Open() may turn the radio on: up to 10 s. Call it in a menu, never during a match;
//   - a device that stops answering (switched off, or reset) blocks any call for 3 to 12 s. The port
//     is then lost, and Net_Port_Receive() tries to open it again every 2 s, which may block again.

// Address of a computer
typedef struct
{
	u8  IP[4];
	u16 Port;
} Net_Address;

// Calls that Net_Port_Receive() can still make. See <Net_Port_BeginStep>
extern u8 g_NetPortCalls;

// Function: Net_Port_Open
// Receive the datagrams that anybody sends to a port. May block for up to 10 s.
//
// Return:
//   FALSE if the device cannot do it, or has no free connection. TRUE without a network: the port opens when there is one
bool Net_Port_Open(u16 port);

// Function: Net_Port_Close
void Net_Port_Close();

// Function: Net_Port_IsReady
// The port is open and the network is up
bool Net_Port_IsReady();

// Function: Net_Port_BeginStep
// Limit the time spent in <Net_Port_Receive>: it makes up to this number of calls to the device until the
// next BeginStep. To be called once for each step of the game. Without it nothing is received.
inline void Net_Port_BeginStep(u8 calls) { g_NetPortCalls = calls; }

// Function: Net_Port_Receive
// Get the next waiting datagram in <g_NetBuffer>. Never waits. The broadcasts of this MSX are discarded.
// To drain what is waiting: Net_Port_BeginStep(4); while ((size = Net_Port_Receive(&from))) { ... }
//
// Parameters:
//   from - Address of who sent it
//
// Return:
//   Size of the datagram; 0 if there is none, or if the step has no more calls
u8 Net_Port_Receive(Net_Address* from);

// Function: Net_Port_Send
// Send a datagram to an address. It is not an error if nobody is there.
//
// Return:
//   FALSE if it could not be sent
bool Net_Port_Send(const Net_Address* to, const u8* data, u8 size);

// Function: Net_Port_SetBroadcast
// Fill an address with everybody in the local network
void Net_Port_SetBroadcast(Net_Address* address, u16 port);

// Function: Net_Port_IsSame
// Compare two addresses
bool Net_Port_IsSame(const Net_Address* a, const Net_Address* b);
#endif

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

// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Driver for TCP/IP UNAPI, from MSX-DOS or from a ROM cartridge
//─────────────────────────────────────────────────────────────────────────────
// Facts about the SM-X BIOS (ESP8266) this driver takes care of:
// - the radio sleeps after 30 s without connections and only GET_IPINFO wakes it
//   up, which blocks the MSX for up to 10 s;
// - the first use reserves 30 bytes under HIMEM, where MSX-DOS 1 or the stack of
//   a ROM may be. Unapi_Detect() lends it an area of the program instead, and
//   Unapi_Shutdown() undoes the reservation;
// - a function that gets no answer returns error 15 after 3 to 12 s.
// The implementation may be a ROM in page 1: everything it reads or writes is in RAM
// outside that page. In a ROM, use ROMDelayBoot = true: the UNAPI must start before the game.
//
// Discovery and call (Unapi_RawCall and Unapi_Call): from pchess_tcp.c of MSXPi,
// (c) Ronivon Costa, MIT license - github.com/costarc/MSXPi
//─────────────────────────────────────────────────────────────────────────────
#include "network/net_driver.h"

#if (NET_USE_UNAPI)

#define FN_IPINFO			2
#define FN_NET_STATE		3
#define FN_DNS_Q			6
#define FN_DNS_S			7
#define FN_UDP_OPEN			8
#define FN_UDP_CLOSE		9
#define FN_UDP_STATE		10
#define FN_UDP_SEND			11
#define FN_UDP_RCV			12
#define FN_TCP_OPEN			13
#define FN_TCP_CLOSE		14
#define FN_TCP_STATE		16
#define FN_TCP_SEND			17
#define FN_TCP_RCV			18

#define ERR_NO_DATA			3
#define ERR_NO_FREE_CONN	9
#define ERR_CONN_EXISTS		10
#define ERR_NO_ANSWER		15

// Registers of Unapi_Call(): input and output
u8  g_UnapiA;
u16 g_UnapiBC, g_UnapiDE, g_UnapiHL, g_UnapiIX;
u8  g_UnapiIP[4] = { 0, 0, 0, 0 };

// Explicit values: the start code of a ROM does not clear the RAM

// UDP
static struct { u8 IP[4]; u16 Port, Size; } s_Peer;	// Parameter block of UDP_SEND
static u16 s_Port;
static u8  s_UDP = 0;					// Connection number. 0 = none
static bool s_UDPWanted = FALSE, s_HasPeer;
static u8  s_Error = 0;
static u16 s_CheckTime, s_ReadTime;

// TCP
static u8  s_TCP = 0, s_TCPState = UNAPI_TCP_FAILED, s_TCPSilent = 0;
static u8  s_TCPParam[13] = { 0 };		// Parameter block of TCP_OPEN: IP, port, local port, timeout, flags
static c8  s_Host[48];

#ifdef __SDCC

#define SET_HL(p)			g_UnapiHL = (u16)(p)
#define SET_DE(p)			g_UnapiDE = (u16)(p)

#define HOKVLD				(*(volatile u8*)0xFB20)
#define EXTBIO				((volatile u8*)0xFFCA)
#define HIMEM				(*(volatile u16*)0xFC4A)
#define HOOK_TIMI			((u8*)0xFD9F)
#define SLTWRK				((u8*)0xFD09)
#define ARG					((u8*)0xF847)

u16 g_UnapiCallIX, g_UnapiCallIY;
u8  g_UnapiJump[3];
static u8  s_Slot, s_Segment, s_Found = FALSE;
static u16 s_Entry, s_Helper;
static u8  s_Area[64];				// Memory lent to the implementation
static u8  s_Hook[5], s_Work[8];
static u8* s_WorkAddr = NULL;

//-----------------------------------------------------------------------------
// Call g_UnapiJump (a JP) with the registers above
static void Unapi_RawCall() __naked
{
__asm
	push	ix
	push	iy
	ld		ix, (_g_UnapiCallIX)
	ld		iy, (_g_UnapiCallIY)
	ld		a, (_g_UnapiA)
	ld		bc, (_g_UnapiBC)
	ld		de, (_g_UnapiDE)
	ld		hl, (_g_UnapiHL)
	call	_g_UnapiJump
	ei
	ld		(_g_UnapiBC), bc
	ld		(_g_UnapiDE), de
	ld		(_g_UnapiHL), hl
	ld		(_g_UnapiIX), ix
	ld		(_g_UnapiA), a
	pop		iy
	pop		ix
	ret
__endasm;
}

//-----------------------------------------------------------------------------
static void Unapi_SetJump(u16 target)
{
	g_UnapiJump[0] = 0xC3;
	g_UnapiJump[1] = (u8)target;
	g_UnapiJump[2] = (u8)(target >> 8);
}

//-----------------------------------------------------------------------------
static void Unapi_ExtBIOS(u8 a)
{
	static const u8 id[] = "TCP/IP";
	for (u8 i = 0; i < 7; ++i)
		ARG[i] = id[i];
	Unapi_SetJump(0xFFCA);
	g_UnapiA = a;
	g_UnapiBC = 0;
	g_UnapiDE = 0x2222;
	g_UnapiHL = 0;
	Unapi_RawCall();
}

//-----------------------------------------------------------------------------
// Call a function of the implementation and return its error code
static u8 Unapi_Call(u8 fn)
{
	if (s_Segment != 0xFF)
	{
		Unapi_SetJump(s_Helper);				// In a segment of the memory mapper
		g_UnapiCallIX = s_Entry;
		g_UnapiCallIY = ((u16)s_Slot << 8) | s_Segment;
	}
	else if (s_Entry >= 0xC000)
	{
		Unapi_SetJump(s_Entry);
	}
	else
	{
		Unapi_SetJump(0x001C);					// CALSLT
		g_UnapiCallIX = s_Entry;
		g_UnapiCallIY = (u16)s_Slot << 8;
	}
	g_UnapiA = fn;
	Unapi_RawCall();
	return g_UnapiA;
}

//-----------------------------------------------------------------------------
static void Unapi_CopyBytes(u8* dst, const u8* src, u8 size)
{
	while (size--)
		*dst++ = *src++;
}

//-----------------------------------------------------------------------------
static bool Unapi_Find()
{
	if (s_Found)
		return TRUE;
	// An MSX1 may not set this flag: check also that there is a call in the hook
	if (!(HOKVLD & 1) || (*EXTBIO != 0xF7 && *EXTBIO != 0xC3 && *EXTBIO != 0xCD))
		return FALSE;
	Unapi_ExtBIOS(0);
	if (!(g_UnapiBC >> 8))
		return FALSE;

	u16 himem = HIMEM;
	Unapi_CopyBytes(s_Hook, HOOK_TIMI, 5);
	Unapi_CopyBytes(g_NetBuffer, SLTWRK, 128);
	HIMEM = (u16)(s_Area + sizeof(s_Area));
	Unapi_ExtBIOS(1);
	s_Slot = g_UnapiA;
	s_Segment = (u8)(g_UnapiBC >> 8);
	s_Entry = g_UnapiHL;
	s_WorkAddr = NULL;
	if (HIMEM != (u16)(s_Area + sizeof(s_Area)))
	{
		// It took the area: keep its entry of SLTWRK, 8 bytes for each page of each slot
		u8 work = (u8)((s_Slot & 3) << 5) | (u8)((s_Slot & 0x0C) << 1);
		s_WorkAddr = SLTWRK + work;
		Unapi_CopyBytes(s_Work, g_NetBuffer + work, 8);
	}
	HIMEM = himem;
	if (s_Segment != 0xFF)
	{
		Unapi_ExtBIOS(0xFF);
		s_Helper = g_UnapiHL;
		if (!s_Helper)
			return FALSE;
	}
	s_Found = TRUE;
	return TRUE;
}

//-----------------------------------------------------------------------------
static void Unapi_Release()
{
	if (!s_WorkAddr)
		return;
	__asm__("di");
	Unapi_CopyBytes(HOOK_TIMI, s_Hook, 5);
	Unapi_CopyBytes(s_WorkAddr, s_Work, 8);
	__asm__("ei");
	s_WorkAddr = NULL;
	s_Found = FALSE;
}

#else // PC tests: a simulated WiFi module (tools/nettest)
	#include "net_unapi_host.h"
#endif

//-----------------------------------------------------------------------------
bool Unapi_Detect()
{
	if (!Unapi_Find())
		return FALSE;
	g_UnapiBC = 0x0100;							// Local IP address. Turns the radio on
	if (!Unapi_Call(FN_IPINFO))
	{
		g_UnapiIP[0] = (u8)g_UnapiHL;
		g_UnapiIP[1] = (u8)(g_UnapiHL >> 8);
		g_UnapiIP[2] = (u8)g_UnapiDE;
		g_UnapiIP[3] = (u8)(g_UnapiDE >> 8);
	}
	g_Net.Seed ^= ((u16)g_UnapiIP[3] << 8) | g_UnapiIP[2];
	return TRUE;
}

//-----------------------------------------------------------------------------
void Unapi_Shutdown()
{
	Unapi_TCP_Close();
	Unapi_Release();
}

//-----------------------------------------------------------------------------
u8 Unapi_GetStatus()
{
	g_UnapiBC = 0;
	g_UnapiHL = 0;
	s_Error = Unapi_Call(FN_NET_STATE);
	u8 state = (u8)(g_UnapiBC >> 8);
	return !s_Error && (state == 2 || state == 255) ? NET_STATUS_ONLINE : NET_STATUS_OFFLINE;	// 255 = unknown
}

//=============================================================================
// UDP
//=============================================================================

//-----------------------------------------------------------------------------
// Connections left open when the MSX was reset during a game: the module does not notice
static void Unapi_CloseLeftovers()
{
	for (u8 c = 1; c <= 4; ++c)
	{
		g_UnapiBC = (u16)c << 8;
		if (Unapi_Call(FN_UDP_STATE) || g_UnapiHL < 45000u || g_UnapiHL > 45000u + 0x3FFF)
			continue;
		g_UnapiBC = (u16)c << 8;
		Unapi_Call(FN_UDP_CLOSE);
	}
}

//-----------------------------------------------------------------------------
static void Unapi_UDP_TryOpen()
{
	for (u8 i = 0; i < 2; ++i)
	{
		g_UnapiHL = s_Port;
		g_UnapiBC = 0;
		s_Error = Unapi_Call(FN_UDP_OPEN);
		if (!s_Error)
		{
			s_UDP = (u8)(g_UnapiBC >> 8);
			return;
		}
		if (s_Error != ERR_CONN_EXISTS && s_Error != ERR_NO_FREE_CONN)
			return;
		Unapi_CloseLeftovers();
	}
}

//-----------------------------------------------------------------------------
bool Unapi_UDP_Open(u16 port)
{
	Unapi_UDP_Close();
	for (u8 i = 0; i < 4; ++i)
		s_Peer.IP[i] = 255;
	s_Peer.Port = port;
	s_Port = port;
	s_UDPWanted = TRUE;
	s_HasPeer = FALSE;
	if (Unapi_GetStatus() == NET_STATUS_ONLINE)
		Unapi_UDP_TryOpen();
	s_CheckTime = NET_TICKS();
	return s_Error != ERR_CONN_EXISTS && s_Error != ERR_NO_FREE_CONN;
}

//-----------------------------------------------------------------------------
void Unapi_UDP_Close()
{
	if (s_UDP)
	{
		g_UnapiBC = (u16)s_UDP << 8;
		Unapi_Call(FN_UDP_CLOSE);
	}
	s_UDP = 0;
	s_UDPWanted = FALSE;
}

//-----------------------------------------------------------------------------
bool Unapi_UDP_IsReady() { return s_UDP != 0; }

//-----------------------------------------------------------------------------
void Unapi_UDP_Send(const u8* data, u8 size)
{
	if (!s_UDP)
		return;
	s_Peer.Size = size;
	g_UnapiBC = (u16)s_UDP << 8;
	SET_DE(&s_Peer);
	SET_HL(data);
	if (Unapi_Call(FN_UDP_SEND) == ERR_NO_ANSWER)
	{
		s_UDP = 0;								// Opened again by Unapi_UDP_Receive()
		s_CheckTime = NET_TICKS();
	}
}

//-----------------------------------------------------------------------------
// At most one call to the module each tick
u8 Unapi_UDP_Receive()
{
	u16 now = NET_TICKS();
	if (!s_UDPWanted || now == s_ReadTime)
		return 0;
	s_ReadTime = now;
	if (!s_UDP)
	{
		if ((u16)(now - s_CheckTime) >= NET_SECONDS(2))
		{
			if (Unapi_GetStatus() == NET_STATUS_ONLINE)
				Unapi_UDP_TryOpen();
			s_CheckTime = NET_TICKS();			// The call may have taken long
		}
		return 0;
	}
	g_UnapiBC = (u16)s_UDP << 8;
	SET_HL(g_NetBuffer);
	g_UnapiDE = NET_PACKET_MAX;
	u8 err = Unapi_Call(FN_UDP_RCV);
	if (err == ERR_NO_DATA)
		return 0;
	if (err)
	{
		s_UDP = 0;
		s_CheckTime = now;
		return 0;
	}
	u16 size = g_UnapiBC;
	if (!size || size > NET_PACKET_MAX)
		return 0;
	u8 ip[4];
	ip[0] = (u8)g_UnapiHL;
	ip[1] = (u8)(g_UnapiHL >> 8);
	ip[2] = (u8)g_UnapiDE;
	ip[3] = (u8)(g_UnapiDE >> 8);
	bool mine = TRUE, peer = g_UnapiIX == s_Peer.Port;
	for (u8 i = 0; i < 4; ++i)
	{
		if (ip[i] != g_UnapiIP[i])
			mine = FALSE;
		if (ip[i] != s_Peer.IP[i])
			peer = FALSE;
	}
	if (mine || (s_HasPeer && !peer))
		return 0;								// My own broadcast, or somebody else
	if (!s_HasPeer)
	{
		for (u8 i = 0; i < 4; ++i)
			s_Peer.IP[i] = ip[i];
		s_Peer.Port = g_UnapiIX;
		s_HasPeer = TRUE;
	}
	g_NetBuffer[size] = 0;
	return (u8)size;
}

#if (NET_USE_PORT)

//-----------------------------------------------------------------------------
bool Unapi_Port_Open(u16 port)
{
	// Without my address I cannot tell my own broadcasts. It is missing if the WiFi was off in Unapi_Detect()
	if (!(g_UnapiIP[0] | g_UnapiIP[3]))
		Unapi_Detect();
	return Unapi_UDP_Open(port);
}

//-----------------------------------------------------------------------------
// Several calls each tick, limited by Net_Port_BeginStep()
u8 Unapi_Port_Receive(Net_Address* from)
{
	if (!s_UDPWanted)
		return 0;
	if (!s_UDP)
	{
		// Lost, or no network yet: here it may block, but there is no match without a port
		if ((u16)(NET_TICKS() - s_CheckTime) >= NET_SECONDS(2))
		{
			if (Unapi_GetStatus() == NET_STATUS_ONLINE)
				Unapi_UDP_TryOpen();
			s_CheckTime = NET_TICKS();
		}
		return 0;
	}
	while (g_NetPortCalls)
	{
		g_NetPortCalls--;
		g_UnapiBC = (u16)s_UDP << 8;
		SET_HL(g_NetBuffer);
		g_UnapiDE = NET_PACKET_MAX;
		u8 err = Unapi_Call(FN_UDP_RCV);
		if (err)
		{
			g_NetPortCalls = 0;						// Nothing else in this step
			if (err != ERR_NO_DATA)
			{
				s_UDP = 0;
				s_CheckTime = NET_TICKS();
			}
			return 0;
		}
		u16 size = g_UnapiBC;
		if (!size || size > NET_PACKET_MAX)
			continue;
		from->IP[0] = (u8)g_UnapiHL;
		from->IP[1] = (u8)(g_UnapiHL >> 8);
		from->IP[2] = (u8)g_UnapiDE;
		from->IP[3] = (u8)(g_UnapiDE >> 8);
		from->Port = g_UnapiIX;
		if (from->IP[3] == g_UnapiIP[3] && from->IP[2] == g_UnapiIP[2] && from->IP[1] == g_UnapiIP[1] && from->IP[0] == g_UnapiIP[0])
			continue;								// My own broadcast
		g_NetBuffer[size] = 0;
		return (u8)size;
	}
	return 0;
}

//-----------------------------------------------------------------------------
bool Unapi_Port_Send(const Net_Address* to, const u8* data, u8 size)
{
	if (!s_UDP)
		return FALSE;
	for (u8 i = 0; i < 4; ++i)
		s_Peer.IP[i] = to->IP[i];
	s_Peer.Port = to->Port;
	Unapi_UDP_Send(data, size);
	return s_UDP != 0;
}

#endif // NET_USE_PORT

//=============================================================================
// TCP
//=============================================================================

//-----------------------------------------------------------------------------
static void Unapi_TCP_Connect()
{
	s_TCPParam[0] = (u8)g_UnapiHL;
	s_TCPParam[1] = (u8)(g_UnapiHL >> 8);
	s_TCPParam[2] = (u8)g_UnapiDE;
	s_TCPParam[3] = (u8)(g_UnapiDE >> 8);
	s_TCPParam[6] = s_TCPParam[7] = 0xFF;		// Any local port; the rest is 0
	SET_HL(s_TCPParam);
	s_TCPState = Unapi_Call(FN_TCP_OPEN) ? UNAPI_TCP_FAILED : UNAPI_TCP_OPENING;
	s_TCP = (u8)(g_UnapiBC >> 8);
}

//-----------------------------------------------------------------------------
void Unapi_TCP_Open(const c8* host, u16 port)
{
	g_UnapiBC = 0;
	Unapi_Call(FN_TCP_CLOSE);					// Those left open by a reset
	Net_Copy(s_Host, host, sizeof(s_Host));
	s_TCPParam[4] = (u8)port;
	s_TCPParam[5] = (u8)(port >> 8);
	s_TCPSilent = 0;
	g_UnapiBC = 0;
	SET_HL(s_Host);
	if (Unapi_Call(FN_DNS_Q))
		s_TCPState = UNAPI_TCP_FAILED;
	else if (g_UnapiBC >> 8)
		Unapi_TCP_Connect();
	else
		s_TCPState = UNAPI_TCP_NAME;
}

//-----------------------------------------------------------------------------
u8 Unapi_TCP_GetState()
{
	if (s_TCPState == UNAPI_TCP_NAME)
	{
		g_UnapiBC = 0;
		u8 err = Unapi_Call(FN_DNS_S);
		u8 state = (u8)(g_UnapiBC >> 8);
		if (err || !state)
			s_TCPState = UNAPI_TCP_FAILED;
		else if (state == 2)
			Unapi_TCP_Connect();
	}
	else if (s_TCPState != UNAPI_TCP_FAILED)
	{
		g_UnapiBC = (u16)s_TCP << 8;
		g_UnapiHL = 0;
		u8 err = Unapi_Call(FN_TCP_STATE);
		if (err == ERR_NO_ANSWER && ++s_TCPSilent < 3)
			return s_TCPState;
		s_TCPSilent = 0;
		u8 state = (u8)(g_UnapiBC >> 8);
		if (!err && state == 4)					// Established
			s_TCPState = UNAPI_TCP_OPEN;
		else if (err || s_TCPState == UNAPI_TCP_OPEN || state > 4)
			s_TCPState = UNAPI_TCP_FAILED;
	}
	return s_TCPState;
}

//-----------------------------------------------------------------------------
// An error here shows up in Unapi_TCP_GetState()
u8 Unapi_TCP_Receive()
{
	g_UnapiBC = (u16)s_TCP << 8;
	SET_DE(g_NetBuffer);
	g_UnapiHL = NET_PACKET_MAX;
	return Unapi_Call(FN_TCP_RCV) ? 0 : (u8)g_UnapiBC;
}

//-----------------------------------------------------------------------------
void Unapi_TCP_Send(const c8* data, u16 size)
{
	g_UnapiBC = ((u16)s_TCP << 8) | 1;
	SET_DE(data);
	g_UnapiHL = size;
	Unapi_Call(FN_TCP_SEND);
}

//-----------------------------------------------------------------------------
void Unapi_TCP_Close()
{
	if (s_TCP)
	{
		g_UnapiBC = (u16)s_TCP << 8;
		Unapi_Call(FN_TCP_CLOSE);
	}
	s_TCP = 0;
	s_TCPState = UNAPI_TCP_FAILED;
}

#endif // NET_USE_UNAPI

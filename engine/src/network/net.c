// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Portable network access: device selection and text functions
//─────────────────────────────────────────────────────────────────────────────
#include "network/net_driver.h"

#if (!(NET_USE_PICO) && !(NET_USE_UNAPI))
	#error "Enable NET_USE_PICO, NET_USE_UNAPI or both"
#endif

// Explicit values: the start code of a ROM does not clear the RAM
Net_Data g_Net = { NET_BACKEND_NONE, 0, 0 };
u8 g_NetBuffer[NET_PACKET_MAX + 1];
c8 g_NetNoText[1] = { 0 };

// With one driver only, the test is resolved by the compiler
#if ((NET_USE_PICO) && (NET_USE_UNAPI))
	#define IS_PICO()		(g_Net.Backend == NET_BACKEND_PICO)
#elif (NET_USE_PICO)
	#define IS_PICO()		(TRUE)
#else
	#define IS_PICO()		(FALSE)
#endif

#if (NET_USE_PICO)
	#define PICO(x)			x
#else
	#define PICO(x)
#endif
#if (NET_USE_UNAPI)
	#define UNAPI(x)		x
#else
	#define UNAPI(x)
#endif

//-----------------------------------------------------------------------------
u8 Net_Initialize()
{
	if (g_Net.Backend != NET_BACKEND_NONE)
		return g_Net.Backend;
	g_Net.Seed ^= NET_TICKS();
	#if (NET_USE_PICO)
	// The cartridge first: it is what the owner of the UF2 bought it for, and it encrypts
	if (Pico_Detect())
	{
		g_Net.Backend = NET_BACKEND_PICO;
		return NET_BACKEND_PICO;
	}
	#endif
	#if (NET_USE_UNAPI)
	if (Unapi_Detect())
	{
		g_Net.Backend = NET_BACKEND_UNAPI;
		g_Net.Caps = NET_CAP_TCP | NET_CAP_IP;
	}
	#endif
	return g_Net.Backend;
}

//-----------------------------------------------------------------------------
void Net_Shutdown()
{
	Net_UDP_Close();
	#if (NET_USE_UNAPI)
	if (g_Net.Backend == NET_BACKEND_UNAPI)
		Unapi_Shutdown();
	#endif
	g_Net.Backend = NET_BACKEND_NONE;
	g_Net.Caps = 0;
}

//-----------------------------------------------------------------------------
u8 Net_GetStatus()
{
	if (g_Net.Backend == NET_BACKEND_NONE)
		return NET_STATUS_NO_DEVICE;
	if (IS_PICO())
	{
		PICO(return (Pico_GetState() & PICO_WIFI) ? NET_STATUS_ONLINE : NET_STATUS_OFFLINE;)
	}
	UNAPI(return Unapi_GetStatus();)
}

//-----------------------------------------------------------------------------
const c8* Net_GetDeviceName()
{
	if (g_Net.Backend == NET_BACKEND_NONE)
		return "NONE";
	return IS_PICO() ? "PICOVERSE 2350" : "TCP/IP UNAPI";
}

//-----------------------------------------------------------------------------
const c8* Net_GetSetupHint()
{
	if (g_Net.Backend == NET_BACKEND_NONE)
		return "PICOVERSE 2350 OR UNAPI";
	return IS_PICO() ? "SET IN PICOVERSE EXPLORER" : "SET IN THE ADAPTER SETUP";
}

//-----------------------------------------------------------------------------
bool Net_GetLocalIP(u8* ip)
{
	ip;
	#if (NET_USE_UNAPI)
	if (g_Net.Backend == NET_BACKEND_UNAPI)
	{
		for (u8 i = 0; i < 4; ++i)
			ip[i] = g_UnapiIP[i];
		return TRUE;
	}
	#endif
	return FALSE;
}

//-----------------------------------------------------------------------------
u8 Net_Random()
{
	g_Net.Seed = g_Net.Seed * 25173u + 13849u + NET_TICKS();
	return (u8)(g_Net.Seed >> 8);
}

//=============================================================================
// UDP
//=============================================================================

//-----------------------------------------------------------------------------
bool Net_UDP_Open(u16 port)
{
	port;
	if (g_Net.Backend == NET_BACKEND_NONE)
		return FALSE;
	if (IS_PICO())
	{
		PICO(return Pico_UDP_Open(port);)
	}
	UNAPI(return Unapi_UDP_Open(port);)
}

//-----------------------------------------------------------------------------
void Net_UDP_Close()
{
	if (g_Net.Backend == NET_BACKEND_NONE)
		return;
	if (IS_PICO())
	{
		PICO(Pico_Disconnect();)
	}
	else
	{
		UNAPI(Unapi_UDP_Close();)
	}
}

//-----------------------------------------------------------------------------
bool Net_UDP_IsReady()
{
	if (IS_PICO())
	{
		PICO(return (Pico_GetState() & PICO_PEER) != 0;)
	}
	UNAPI(return Unapi_UDP_IsReady();)
}

//-----------------------------------------------------------------------------
void Net_UDP_Send(const u8* data, u8 size)
{
	data; size;
	if (IS_PICO())
	{
		#if (NET_USE_PICO)
		while (size--)
			Pico_Write(*data++);
		Pico_Command(PICO_CMD_SEND);
		#endif
	}
	else
	{
		UNAPI(Unapi_UDP_Send(data, size);)
	}
}

//-----------------------------------------------------------------------------
u8 Net_UDP_Receive()
{
	if (IS_PICO())
	{
		PICO(return Pico_ReadPacket();)
	}
	UNAPI(return Unapi_UDP_Receive();)
}

//=============================================================================
// TEXT
//=============================================================================

//-----------------------------------------------------------------------------
void Net_Copy(c8* dst, const c8* src, u8 max)
{
	while (--max && *src)
		*dst++ = *src++;
	*dst = 0;
}

//-----------------------------------------------------------------------------
c8* Net_Append(c8* end, const c8* src)
{
	while (*src)
		*end++ = *src++;
	*end = 0;
	return end;
}

//-----------------------------------------------------------------------------
c8* Net_AppendInt(c8* end, u16 value)
{
	u16 unit = 10000;
	while (unit > 1 && value < unit)
		unit /= 10;
	while (unit)
	{
		*end++ = (c8)('0' + (u8)(value / unit));
		value %= unit;
		unit /= 10;
	}
	*end = 0;
	return end;
}

//-----------------------------------------------------------------------------
c8* Net_AppendHex(c8* end, u16 value)
{
	for (u8 i = 0; i < 4; ++i)
	{
		u8 d = (u8)(value >> 12);
		*end++ = (c8)(d < 10 ? '0' + d : 'A' - 10 + d);
		value <<= 4;
	}
	*end = 0;
	return end;
}

//-----------------------------------------------------------------------------
// In IRC, [ \ ] are the upper case of { | }
static u8 Net_Fold(c8 c)
{
	if (c >= 'A' && c <= ']')
		return (u8)(c + 32);
	return c == '^' ? '~' : (u8)c;
}

//-----------------------------------------------------------------------------
u8 Net_Compare(const c8* a, const c8* b)
{
	u8 x, y;
	do
	{
		x = Net_Fold(*a++);
		y = Net_Fold(*b++);
	}
	while (x == y && x);
	return x == y ? 0 : (x > y ? 1 : 0xFF);
}

//-----------------------------------------------------------------------------
bool Net_StartsWith(const c8* text, const c8* start)
{
	while (*start)
		if (*text++ != *start++)
			return FALSE;
	return TRUE;
}

//-----------------------------------------------------------------------------
c8* Net_Cut(c8* text)
{
	while (*text && *text != ' ')
		text++;
	if (*text)
		*text++ = 0;
	return text;
}

//-----------------------------------------------------------------------------
u16 Net_ParseInt(const c8* text)
{
	u16 n = 0;
	while (*text >= '0' && *text <= '9')
		n = n * 10 + (u8)(*text++ - '0');
	return n;
}

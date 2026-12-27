// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▀█ ▄███ ██▀
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██ █ ▀█▄▄ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Driver for the PicoVerse 2350 cartridge with the yamanooto-rede firmware
//─────────────────────────────────────────────────────────────────────────────
// Port 5Ch: read = state, write = command. Port 5Dh: data.
// Firmware: github.com/djogopatrao/msx-picoverse-public, branch yamanooto-rede
//─────────────────────────────────────────────────────────────────────────────
#include "network/net_driver.h"

#if (NET_USE_PICO)

#ifdef __SDCC
__sfr __at(0x5C) g_PicoControl;
__sfr __at(0x5D) g_PicoData;
u8   Pico_GetState() { return g_PicoControl; }
u8   Pico_Read() { return g_PicoData; }
void Pico_Write(u8 value) { g_PicoData = value; }
void Pico_Command(u8 cmd) { g_PicoControl = cmd; }
#endif

//-----------------------------------------------------------------------------
bool Pico_Wait()
{
	u16 n = 30000;
	while (Pico_GetState() & PICO_BUSY)
		if (!--n)
			return FALSE;
	return TRUE;
}

//-----------------------------------------------------------------------------
bool Pico_Detect()
{
	Pico_Command(PICO_CMD_IDENTIFY);
	if (Pico_Read() != 'P' || Pico_Read() != 'V' || Pico_Read() != 'N')
		return FALSE;
	u8 version = Pico_Read();
	if (version < 2 || version == 0xFF)
		return FALSE;
	// The cartridge does not restart with the MSX: leave what a previous game was doing
	Pico_Disconnect();
	Pico_Command(PICO_CMD_CLOCK);
	for (u8 i = 0; i < 4; ++i)
		g_Net.Seed = g_Net.Seed * 251 + Pico_Read();
	// Firmware 1.0 and 1.1 have no IRC: they answer 255
	Pico_Command(PICO_CMD_IRC_STATE);
	g_Net.Caps = Pico_Read() == 0xFF ? 0 : NET_CAP_IRC | NET_CAP_TLS;
	return TRUE;
}

//-----------------------------------------------------------------------------
void Pico_Disconnect()
{
	Pico_Command(PICO_CMD_DISCONNECT);
	Pico_Wait();							// The firmware only finishes when the state is read
}

//-----------------------------------------------------------------------------
void Pico_WriteText(const c8* text)
{
	while (*text)
		Pico_Write(*text++);
}

//-----------------------------------------------------------------------------
u8 Pico_ReadPacket()
{
	if (!(Pico_GetState() & PICO_HAS_BYTE))
		return 0;
	u8 size = Pico_Read();
	u8* dst = g_NetBuffer;
	for (u8 i = size; i; --i)
		*dst++ = Pico_Read();
	*dst = 0;
	return size;
}

//-----------------------------------------------------------------------------
bool Pico_UDP_Open(u16 port)
{
	Pico_Command(PICO_CMD_CLEAR);
	if (!Pico_Wait())
		return FALSE;
	for (u8 i = 0; i < 4; ++i)
		Pico_Write(255);					// Anybody in the local network
	for (u8 i = 0; i < 2; ++i)
	{
		Pico_Write((u8)port);
		Pico_Write((u8)(port >> 8));
	}
	Pico_Command(PICO_CMD_CONNECT);
	return Pico_Wait();
}

#endif // NET_USE_PICO

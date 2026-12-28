// Internal interface between network/net.c, network/net_irc.c and the drivers.
// Games must not include this file.
#pragma once

#include "network/net.h"

#if (NET_USE_PICO)

// Commands of the yamanooto-rede firmware (see its README.md)
#define PICO_CMD_IDENTIFY			1
#define PICO_CMD_CLEAR				2
#define PICO_CMD_CONNECT			4
#define PICO_CMD_SEND				5
#define PICO_CMD_DISCONNECT			6
#define PICO_CMD_CLOCK				9
#define PICO_CMD_IRC				12
#define PICO_CMD_IRC_STATE			13

#define PICO_HAS_BYTE				0x01
#define PICO_PEER					0x04
#define PICO_WIFI					0x08
#define PICO_BUSY					0x20

bool Pico_Detect();
u8   Pico_GetState();
u8   Pico_Read();
void Pico_Write(u8 value);
void Pico_Command(u8 cmd);
bool Pico_Wait();							// Wait for the end of a mode change
void Pico_WriteText(const c8* text);
u8   Pico_ReadPacket();						// To g_NetBuffer. 0 = none
void Pico_Disconnect();
bool Pico_UDP_Open(u16 port);

#endif

#if (NET_USE_UNAPI)

enum UNAPI_TCP { UNAPI_TCP_FAILED = 0, UNAPI_TCP_NAME, UNAPI_TCP_OPENING, UNAPI_TCP_OPEN };

bool Unapi_Detect();
void Unapi_Shutdown();
u8   Unapi_GetStatus();
bool Unapi_UDP_Open(u16 port);
void Unapi_UDP_Close();
bool Unapi_UDP_IsReady();
void Unapi_UDP_Send(const u8* data, u8 size);
u8   Unapi_UDP_Receive();
void Unapi_TCP_Open(const c8* host, u16 port);
u8   Unapi_TCP_GetState();
u8   Unapi_TCP_Receive();					// To g_NetBuffer
void Unapi_TCP_Send(const c8* data, u16 size);
void Unapi_TCP_Close();
#if (NET_USE_PORT)
bool Unapi_Port_Open(u16 port);
u8   Unapi_Port_Receive(Net_Address* from);
bool Unapi_Port_Send(const Net_Address* to, const u8* data, u8 size);
#endif
extern u8 g_UnapiIP[4];

#endif

// Included by net_unapi.c on the PC: what the SM-X BIOS does, over the simulated module of firmware.c
#include <string.h>

int fw_pedir(const u8* p, int n, u8* answer);
void Host_Spend(unsigned us);
extern int g_HostUnapi;

static const void* s_HostData;					// An address does not fit in the registers
static u8 s_HostHasIt;
#define SET_HL(p)			s_HostData = (p)
#define SET_DE(p)			s_HostData = (p)

static bool Unapi_Find()
{
	if (g_HostUnapi && !s_HostHasIt)
		fw_pedir(0, 0, 0);
	s_HostHasIt = g_HostUnapi;
	return s_HostHasIt;
}
static void Unapi_Release() {}

static u8 Unapi_Call(u8 fn)
{
	u8 p[700] = { fn, 0, 0, (u8)(g_UnapiBC >> 8) }, r[700];
	int n = 1;
	const u8* data = s_HostData;
	switch (fn)
	{
		case FN_DNS_S:		g_UnapiBC = 0; return 0;
		case FN_NET_STATE:	n = 0; break;
		case FN_DNS_Q:		p[0] = 206; n = 1 + (int)strlen((char*)data); memcpy(p + 4, data, n - 1); break;
		case FN_UDP_OPEN:	p[3] = (u8)g_UnapiHL; p[4] = (u8)(g_UnapiHL >> 8); p[5] = 0; n = 3; break;
		case FN_UDP_RCV:	p[4] = (u8)g_UnapiDE; p[5] = (u8)(g_UnapiDE >> 8); n = 3; break;
		case FN_UDP_SEND:	memcpy(p + 4, &s_Peer, 6); memcpy(p + 10, data, s_Peer.Size); n = 7 + s_Peer.Size; break;
		case FN_TCP_OPEN:	memcpy(p + 3, data, 11); n = 11; break;
		case FN_TCP_SEND:	p[4] = (u8)g_UnapiBC; memcpy(p + 5, data, g_UnapiHL); n = 2 + g_UnapiHL; break;
		case FN_TCP_RCV:	p[4] = (u8)g_UnapiHL; p[5] = (u8)(g_UnapiHL >> 8); n = 3; break;
	}
	p[1] = (u8)(n >> 8);
	p[2] = (u8)n;
	Host_Spend(1000);
	if (!fw_pedir(p, n + 3, r))
	{
		Host_Spend(3000000);
		return ERR_NO_ANSWER;
	}
	if (r[1])
	{
		g_UnapiBC = 0;
		return r[1];
	}
	n = r[2] * 256 + r[3];
	switch (fn)
	{
		case FN_NET_STATE: case FN_UDP_OPEN: case FN_TCP_OPEN: g_UnapiBC = (u16)(r[4] << 8); break;
		case FN_TCP_STATE:	g_UnapiBC = (u16)(r[5] << 8); break;
		case FN_UDP_STATE:	g_UnapiHL = (u16)(r[4] | r[5] << 8); break;
		case FN_TCP_RCV:	g_UnapiBC = (u16)(n ? n - 2 : 0); if (n) memcpy((u8*)data, r + 6, n - 2); break;
		case FN_DNS_Q:		g_UnapiBC = 0x200; // Falls through
		case FN_IPINFO: case FN_UDP_RCV:
			g_UnapiHL = (u16)(r[4] | r[5] << 8);
			g_UnapiDE = (u16)(r[6] | r[7] << 8);
			if (fn == FN_UDP_RCV)
			{
				g_UnapiIX = (u16)(r[8] | r[9] << 8);
				g_UnapiBC = (u16)(n - 6);
				memcpy((u8*)data, r + 10, n - 6);
			}
	}
	return 0;
}

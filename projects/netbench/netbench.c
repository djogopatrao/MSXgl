// Time of the UDP calls of a TCP/IP UNAPI.
// Run tools/nettest/bench_peer.py in a PC of the same network to measure also the datagrams received.
// NETBENCH > RESULT.TXT saves the table.
#include "msxgl.h"
#include "bios.h"
#include "dos.h"
#include "network/net.h"

#define BENCH_PORT		45999
#define JIFFY			(*(volatile u16*)0xFC9E)
#define EXPTBL0			(*(u8*)0xFCC1)
#define BATCH			8			// Datagrams asked at once: any module can keep them

__sfr __at(0x99) g_VDPStatus;

static u8 g_Data[200];
static Net_Address g_Peer, g_From;
static bool g_HasPeer;
static u16 g_Spins;					// Turns of the waiting loop in one tick
static u16 g_TickUs;				// Length of one tick
static u16 g_T0;
static u32 g_Sum;
static u16 g_Count, g_Max, g_Lost;

//-----------------------------------------------------------------------------
static void Print(const c8* text) { while (*text) DOS_CharOutput(*text++); }
static void PrintLine(const c8* text) { Print(text); Print("\r\n"); }

static void PrintInt(u16 value, u8 width)
{
	c8 text[6];
	c8* end = Net_AppendInt(text, value);
	for (u8 n = (u8)(end - text); n < width; ++n)
		DOS_CharOutput(' ');
	Print(text);
}

//-----------------------------------------------------------------------------
// The clock: turns of a loop until the next tick of the BIOS. JIFFY changes inside the interrupt
// handler, so the loop sees it when the handler ends.

// Turns until the word at p changes, up to max
static u16 Turns(volatile u16* p, u16 max)
{
	u16 n = 0, t = *p;
	while (*p == t && n != max)
		n++;
	return n;
}

static u16 Spin() { return Turns(&JIFFY, 0xFFFF); }

// Turns of another loop until the VDP starts a frame, without interrupts
static u16 WaitFrame()
{
	u16 n = 0;
	while (!(g_VDPStatus & 0x80))
		n++;
	return n;
}

// Turns of the first loop in 65536 us. It must fit in one frame
static u16 g_Rate;
static void Calibrate()
{
	static u16 still;
	DisableInterrupt();
	WaitFrame();
	WaitFrame();
	u16 frame = WaitFrame();
	Turns(&still, 400);
	u16 left = WaitFrame();
	EnableInterrupt();
	u16 us = (u16)((u32)(frame - left) * g_TickUs / frame);
	g_Rate = (u16)(400ul * 65536 / us);
}

// Free turns in a tick: what the interrupt handler leaves
static u16 FreeTurns()
{
	u16 max = 0;
	Spin();
	for (u8 i = 0; i < 8; ++i)
	{
		u16 n = Spin();
		if (n > max)
			max = n;
	}
	return max;
}

static u16 TurnsToUs(u16 n) { return (u16)(((u32)n << 16) / g_Rate); }

static void Begin()
{
	Spin();
	g_T0 = JIFFY;
}

// Microseconds since Begin()
static u32 End()
{
	u16 ticks = JIFFY - g_T0;
	u16 left = Spin();
	if (left > g_Spins)
		left = g_Spins;
	return (u32)ticks * g_TickUs + TurnsToUs(g_Spins - left);
}

static void Wait(u8 ticks) { while (ticks--) Spin(); }

//-----------------------------------------------------------------------------
static void Reset() { g_Sum = 0; g_Count = 0; g_Max = 0; }

static void Add(u32 us)
{
	g_Sum += us;
	g_Count++;
	if (us > 65000)
		us = 65000;
	if ((u16)us > g_Max)
		g_Max = (u16)us;
}

static void Result(const c8* name)
{
	Print(name);
	if (!g_Count)
	{
		PrintLine("  not measured");
		return;
	}
	PrintInt((u16)(g_Sum / g_Count), 7);
	PrintInt(g_Max, 7);
	PrintInt(g_Count, 5);
	Print("\r\n");
}

//-----------------------------------------------------------------------------
static u8 Receive()
{
	Net_Port_BeginStep(1);
	return Net_Port_Receive(&g_From);
}

static void Drain()
{
	Net_Port_BeginStep(40);
	while (Net_Port_Receive(&g_From)) {}
}

// Ask the PC for datagrams
static void Ask(u8 count, u8 size)
{
	u8 ask[8];
	ask[0] = 'N'; ask[1] = 'B'; ask[2] = '?'; ask[3] = count; ask[4] = size; ask[5] = ask[6] = ask[7] = 0;
	Net_Port_Send(&g_Peer, ask, 8);
}

//-----------------------------------------------------------------------------
static void TestEmpty()
{
	Drain();
	Reset();
	for (u8 i = 0; i < 40; ++i)
	{
		Begin();
		u8 n = Receive();
		u32 us = End();
		if (!n)
			Add(us);
	}
	Result("Receive, nothing ");
}

static void TestSend(const c8* name, const Net_Address* to, u8 size)
{
	Reset();
	for (u8 i = 0; i < 40; ++i)
	{
		Begin();
		Net_Port_Send(to, g_Data, size);
		Add(End());
	}
	Result(name);
}

static void TestReceive(const c8* name, u8 size)
{
	Reset();
	if (g_HasPeer)
		for (u8 i = 0; i < 4; ++i)
		{
			Drain();
			Ask(BATCH, size);
			Wait(20);
			for (u8 j = 0; j < BATCH; ++j)
			{
				Begin();
				u8 n = Receive();
				u32 us = End();
				if (n == size)
					Add(us);
				else
					g_Lost++;
			}
		}
	Result(name);
}

// What the host of a match with two guests does in each step
static void TestStep()
{
	Reset();
	for (u8 i = 0; i < 16; ++i)
	{
		Drain();
		if (g_HasPeer)
		{
			Ask(2, 16);
			Wait(10);
		}
		Begin();
		u8 got = 0;
		Net_Port_BeginStep(3);						// Two inputs, and a call that finds nothing
		while (Net_Port_Receive(&g_From))
			got++;
		Net_Port_Send(&g_Peer, g_Data, 200);
		Net_Port_Send(&g_Peer, g_Data, 200);
		u32 us = End();
		if (got == 2 || !g_HasPeer)
			Add(us);
		else
			g_Lost++;
	}
	Result("Host, one step   ");
	if (g_Count)
	{
		Print("  of 50 ms: ");
		PrintInt((u16)(g_Sum / g_Count / 500), 1);
		PrintLine(" %");
	}
}

// From a question to its answer, polling all the time
static void TestTrip()
{
	Reset();
	for (u8 i = 0; g_HasPeer && i < 16; ++i)
	{
		Drain();
		Begin();
		Ask(1, 16);
		u16 t = JIFFY;
		u8 n = 0;
		while (!n && (u16)(JIFFY - t) < 60)
			n = Receive();
		u32 us = End();
		if (n)
			Add(us);
		else
			g_Lost++;
	}
	Result("Question + answer");
}

//-----------------------------------------------------------------------------
u8 main()
{
	PrintLine("NETBENCH 1.0 - UDP calls of the UNAPI");
	g_TickUs = DOS_InterSlotRead(EXPTBL0, 0x002B) & 0x80 ? 20000 : 16667;
	u8 version = DOS_InterSlotRead(EXPTBL0, 0x002D);
	Print("MSX type "); PrintInt(version, 1);
	Print(g_TickUs == 20000 ? ", 50 Hz" : ", 60 Hz");
	Wait(2);
	Calibrate();
	u16 before = FreeTurns();
	Print(", resolution "); PrintInt(TurnsToUs(1) + 1, 1); PrintLine(" us");
	Print("Interrupt: "); PrintInt(g_TickUs - TurnsToUs(before), 1); Print(" us");

	if (Net_Initialize() != NET_BACKEND_UNAPI)
	{
		PrintLine("\r\nNo TCP/IP UNAPI");
		return 1;
	}
	g_Spins = FreeTurns();						// The UNAPI may have its own interrupt hook
	Print(", with the UNAPI "); PrintInt(g_TickUs - TurnsToUs(g_Spins), 1); PrintLine(" us");
	if (!Net_Port_Open(BENCH_PORT) || !Net_Port_IsReady())
	{
		PrintLine("No network, or no free connection");
		Net_Shutdown();
		return 1;
	}
	u8 ip[4];
	Net_GetLocalIP(ip);
	Print("My address: ");
	for (u8 i = 0; i < 4; ++i)
	{
		PrintInt(ip[i], 1);
		Print(i < 3 ? "." : "\r\n");
	}

	Net_Port_SetBroadcast(&g_Peer, BENCH_PORT);
	Drain();
	for (u8 i = 0; i < 5 && !g_HasPeer; ++i)
	{
		Ask(1, 16);
		u16 t = JIFFY;
		while (!g_HasPeer && (u16)(JIFFY - t) < 30)
			if (Receive() == 16 && g_NetBuffer[0] == 'N' && g_NetBuffer[1] == 'B' && g_NetBuffer[2] == '!')
				g_HasPeer = TRUE;
	}
	if (g_HasPeer)
	{
		for (u8 i = 0; i < 4; ++i)
			g_Peer.IP[i] = g_From.IP[i];
		g_Peer.Port = g_From.Port;
		PrintLine("bench_peer.py found");
	}
	else
		PrintLine("bench_peer.py not found: sending to everybody, nothing to receive");

	for (u8 i = 0; i < 200; ++i)
		g_Data[i] = i;
	g_Data[0] = 'N'; g_Data[1] = 'B'; g_Data[2] = '.';

	PrintLine("\r\nMicroseconds      mean    max count");
	TestEmpty();
	TestReceive("Receive 16 bytes ", 16);
	TestReceive("Receive 200 bytes", 200);
	TestSend("Send 16 bytes    ", &g_Peer, 16);
	TestSend("Send 200 bytes   ", &g_Peer, 200);
	Net_Address all;
	Net_Port_SetBroadcast(&all, BENCH_PORT + 1);
	TestSend("Send 16 to all   ", &all, 16);
	TestStep();
	TestTrip();
	Print("Datagrams lost: "); PrintInt(g_Lost, 1); Print("\r\n");
	Net_Shutdown();
	PrintLine("End");
	return 0;
}

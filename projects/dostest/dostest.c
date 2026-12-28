// Program for tools/nettest/test_dos.py: DOSTEST <network> <exit>
//   network: N none, A opened before the timer, B after it
//   exit: R end of main, X DosApp_Exit, C wait for Ctrl+C or Ctrl+STOP, E disk error, D disk access and end
// The results stay at F975h (queue of PLAY), where the test reads them after the end
#include "msxgl.h"
#include "dos.h"
#include "dos_app.h"
#include "bios.h"
#include "network/net.h"

typedef struct { volatile u8 Mark, Version, Info, Quits, Set, Bad; u16 Ticks, Last; } Result;
__at(0xF975) Result g_Result;

volatile u16 g_Ticks;
volatile u8 g_Bad;
static u8 s_Net, s_Exit;
u8 g_Data[0x1800];

void Timer_Tick();

static void Quit()
{
	if (s_Net != 'N')
		Net_Shutdown();
	g_Result.Quits++;
	g_Result.Ticks = g_Ticks;
	g_Result.Bad = g_Bad;
}

static void SetVDP(u8 reg, u8 value) __NAKED
{
	reg; value;		// A, L
__asm
	di
	ld		c, a
	ld		a, l
	out		(0x99), a
	ld		a, c
	or		#0x80
	ei
	out		(0x99), a
	ret
__endasm;
}

static void Screen() __NAKED
{
__asm
	push	ix
	ld		a, #2
	ld		ix, #R_CHGMOD
	ld		iy, (M_EXPTBL-1)
	call	R_CALSLT
	ei
	pop		ix
	ret
__endasm;
}

static void Wait(u16 ticks)
{
	u16 start = g_Ticks;
	for (u16 i = 0; i < 65000 && (u16)(g_Ticks - start) < ticks; ++i)
		Halt();
}

u8 main(u8 argc, const c8** argv)
{
	if (argc < 2)
		return 1;
	s_Net = argv[0][0];
	s_Exit = argv[1][0];
	Mem_Set(0, &g_Result, sizeof(g_Result));
	g_Result.Version = Sys_GetMSXVersion();
	g_Result.Info = Sys_GetBIOSInfo();
	if (!DosApp_Initialize(Quit))
		return 2;
	if (s_Net == 'A')
		Net_Initialize();
	g_Result.Set = DosApp_SetTimer(Timer_Tick);
	if (s_Net == 'B')
		Net_Initialize();
	if (s_Exit != 'C')
		Screen();
	if (g_Result.Version)
	{
		SetVDP(8, 0x0A);
		SetVDP(9, 0x82);
		SetVDP(23, 40);
		SetVDP(18, 0x33);
	}
	__asm
		di
		ld		a, #7
		out		(0xA0), a
		ld		a, #0xB0
		out		(0xA1), a
		ld		a, #8
		out		(0xA0), a
		ld		a, #15
		out		(0xA1), a
		ei
	__endasm;
	Wait(60);
	g_Result.Mark = 0x55;
	switch (s_Exit)
	{
	case 'X':
		DosApp_Exit(3);
	case 'C':
		while (1)
			DOS_CharInput();
	case 'E':
		while (g_Result.Mark == 0x55) {}		// The test takes the disk out, and not in the middle of an access
		while (1)
		{
			DOS_CloseHandle(DOS_CreateHandle("T.BIN", 0, 0));
			g_Result.Last++;
		}
	case 'D':
		for (u8 n = 0; n < 6; ++n)
		{
			u8 h = DOS_CreateHandle("T.BIN", 0, 0);
			for (u8 i = 0; i < 3; ++i)
				DOS_WriteHandle(h, g_Data, sizeof(g_Data));
			DOS_CloseHandle(h);
		}
	}
	return 0;
}

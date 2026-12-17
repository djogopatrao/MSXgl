// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │   ▄▄▄                ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ▀█▄  ▄▀██ ▄█▄█ ██▀▄ ██  ▄███
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ▄▄█▀ ▀▄██ ██ █ ██▀  ▀█▄ ▀█▄▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘                 ▀▀
//  MSX-DOS 2 code banks sample (dos_bank.h)
//─────────────────────────────────────────────────────────────────────────────
// Resident part (0100h-3FFFh, S_DOSBANK.COM). Banks 1 and 2 (S_DOSBAN.BNK)
// live in dosbank/. Tests:
//   - resident -> bank 1 -> bank 2 -> bank 1 with 8/16/32-bit arguments;
//   - a call through a long pointer (bank + address);
//   - 10000 banked calls while an ISR on 0038h calls bank 2 every frame;
//   - DOS reads from inside bank 1, short and long, and from the resident.
// Results are printed and kept in g_Result (stage AAh when all passed).
//─────────────────────────────────────────────────────────────────────────────
#include "msxgl.h"
#include "dos.h"
#include "dos_mapper.h"
#include "dos_bank.h"
#include "s_dosbank.h"

#define LOOP_CALLS	10000

typedef struct
{
	u8  stage;			// 1 running, AAh all passed, EEh some test failed
	u8  failed;			// bit mask of failed tests
	u8  seg[3];			// mapper segment of banks 0-2
	i32 chain;			// B1_Chain(5Ah, 1234h, 01020304h)
	u16 ping;			// long pointer call to B2_Ping
	u16 loopErr;		// wrong result or page 1 not restored, in the loop
	u16 loopFrames;		// JIFFY ticks of the 10000-call loop
	u16 isrCalls;		// bank calls made by the ISR
	u16 isrErr;			// ISR found the bank not restored after its call
	u16 isrSkip;		// ISR skipped (DOS running or page 1 not RAM)
	u16 dosBank;		// bytes read from inside bank 1
	u16 dosBig;			// 256-byte blocks of the long read from bank 1 (512)
	u16 dosRes;			// bytes read from the resident
	u8  match;			// read data = bank file start (bit 0 bank, bit 1 resident)
	u8  bankAfter;		// g_DOSBank_Current at the end
} Result;

Result g_Result;
u8 g_FileBuf[256];
u16 g_IsrCalls;
static u8 g_Sig[16];		// first bytes of bank 1 (= start of the .bnk file)
u8 g_FarBank;

//-----------------------------------------------------------------------------
// call bank g_FarBank, function address fn (long pointer)
u16 CallFar(u16 fn) __NAKED
{
	fn;
__asm
	ld		a, (_g_FarBank)
	ld		e, a
	jp		___sdcc_bcall_ehl
__endasm;
}

//-----------------------------------------------------------------------------
// DOS reads: always between DOSBank_DOSEnter and DOSBank_DOSLeave
u16 ReadFile(const c8* name, u8* buf, u16 size)
{
	u8 fh;
	u16 n = 0;
	name = DOSBank_CopyString(name);	// the name may be a bank constant
	DOSBank_DOSEnter();
	fh = DOS_OpenHandle(name, O_RDONLY);
	if (fh != 0xFF)
	{
		n = DOS_ReadHandle(fh, buf, size);
		DOS_CloseHandle(fh);
	}
	DOSBank_DOSLeave();
	return n;
}

u16 ReadFileAll(const c8* name)
{
	u8 fh;
	u16 n, total = 0;
	name = DOSBank_CopyString(name);
	DOSBank_DOSEnter();
	fh = DOS_OpenHandle(name, O_RDONLY);
	if (fh != 0xFF)
	{
		do
		{
			n = DOS_ReadHandle(fh, g_FileBuf, 256);
			if (n > 256)	// error code (end of file)
				break;
			total += n;
		} while (n == 256 && total < 0x8000);
		DOS_CloseHandle(fh);
	}
	DOSBank_DOSLeave();
	return total;
}

//-----------------------------------------------------------------------------
void IsrWork()
{
	u8 before = g_DOSBank_Current;
	if (B2_IsrWork() != (('K' << 8) | '2') || g_DOSBank_Current != before)
		g_Result.isrErr++;
}

static bool Match16(const u8* a, const u8* b)
{
	u8 i;
	for (i = 0; i < 16; i++)
		if (a[i] != b[i])
			return FALSE;
	return TRUE;
}

static void PrintHex(u16 v)
{
	const c8* hex = "0123456789ABCDEF";
	i8 s;
	for (s = 12; s >= 0; s -= 4)
		DOS_CharOutput(hex[(v >> s) & 0xF]);
}

static void Check(u8 bit, bool ok, const c8* name, u16 value)
{
	DOS_StringOutput(ok ? "  ok   $" : "  FAIL $");
	DOS_StringOutput(name);
	PrintHex(value);
	DOS_StringOutput("\r\n$");
	if (!ok)
		g_Result.failed |= bit;
}

//-----------------------------------------------------------------------------
void main()
{
	u8 err, i;
	u16 k, t0;
	const i32 want = ((0x01020304L + 0x5AL * 0x1234 + '1') * 3 + '2') + 'B';

	g_Result.stage = 1;
	DOS_StringOutput("MSX-DOS 2 code banks (dos_bank)\r\n$");
	if (!DOSMapper_Init())
	{
		DOS_StringOutput("No DOS2 mapper support\r\n$");
		g_Result.stage = 0xEE;
		return;
	}
	err = DOSBank_Load("S_DOSBAN.BNK", 2);
	if (err != DOSBANK_OK)
	{
		DOS_StringOutput("Bank load error \r\n$");
		g_Result.stage = 0xEE;
		return;
	}
	for (i = 0; i < 3; i++)
		g_Result.seg[i] = g_DOSBank_Seg[i];
	ReadFile("S_DOSBAN.BNK", g_FileBuf, 16);
	for (i = 0; i < 16; i++)
		g_Sig[i] = g_FileBuf[i];

	DOSBank_InstallISR(IsrWork);

	g_Result.chain = B1_Chain(0x5A, 0x1234, 0x01020304L);
	g_FarBank = 2;
	g_Result.ping = CallFar((u16)B2_Ping);

	t0 = g_JIFFY;
	for (k = 0; k < LOOP_CALLS; k++)
		if (B1_Value(k) != (k ^ 0xB1B1 ^ '!') || g_DOSBank_Current != 0)
			g_Result.loopErr++;
	g_Result.loopFrames = g_JIFFY - t0;

	g_Result.dosBig = B1_ReadBig();
	g_Result.dosBank = B1_ReadFile();
	if (Match16(g_FileBuf, g_Sig))
		g_Result.match |= 1;
	g_Result.dosRes = ReadFile("S_DOSBAN.BNK", g_FileBuf, 256);
	if (Match16(g_FileBuf, g_Sig))
		g_Result.match |= 2;

	DOSBank_InstallISR(NULL);
	g_Result.isrCalls = g_IsrCalls;
	g_Result.isrSkip = DOSBank_GetSkipped();
	g_Result.bankAfter = g_DOSBank_Current;

	Check(0x01, g_Result.chain == want, "nested banked calls      $", (u16)g_Result.chain);
	Check(0x02, g_Result.ping == 0xB2B2, "long pointer call        $", g_Result.ping);
	Check(0x04, g_Result.loopErr == 0, "10000 calls, errors      $", g_Result.loopErr);
	Check(0x08, g_Result.isrCalls > 0 && g_Result.isrErr == 0, "ISR bank calls           $", g_Result.isrCalls);
	Check(0x10, g_Result.dosBank == 256 && (g_Result.match & 1), "DOS read from bank 1     $", g_Result.dosBank);
	Check(0x20, g_Result.dosBig == 512, "long DOS read, blocks    $", g_Result.dosBig);
	Check(0x40, g_Result.dosRes == 256 && (g_Result.match & 2), "DOS read from resident   $", g_Result.dosRes);
	Check(0x80, g_Result.bankAfter == 0, "bank 0 mapped at the end $", g_Result.bankAfter);
	DOS_StringOutput("  10000 banked calls, frames: $");
	PrintHex(g_Result.loopFrames);
	DOS_StringOutput("\r\n$");
	g_Result.stage = g_Result.failed ? 0xEE : 0xAA;
	DOS_StringOutput(g_Result.failed ? "FAILED\r\n$" : "ALL PASSED\r\n$");
	DOS_StringOutput("Press a key\r\n$");
	DOS_CharInput();
}

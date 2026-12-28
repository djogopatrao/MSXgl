# Real-time rooms, MSX-DOS 2, and one program for MSX1 and MSX2

For action games between 2 or 3 MSX (up to 8 with `NETPARTY_PLAYERS`) in the local network. [`projects/netparty`](../../../projects/netparty) uses everything described here. For turn-based games, or for the internet, see [HOWTO.md](HOWTO.md).

* [Rooms](#rooms): `network/net_party`
* [Several computers over UDP](#several-computers-over-udp): `Net_Port_*`, for those who want another kind of room
* [Time](#time): what the network takes from each step
* [MSX-DOS 2](#msx-dos-2): `dos_app`, memory layout
* [MSX1 and MSX2](#msx1-and-msx2): `game/dual_video`
* [Tests](#tests)

## Rooms

The player who creates the room is the host and runs the game. Each step, the guests send their input to the host, and the host sends the whole state to each guest. Both may be lost: the next one takes their place. Chat and events of the game arrive to everybody once and in the same order.

It needs a device with `NET_CAP_PORT`: any TCP/IP UNAPI. The PicoVerse 2350 cannot do it with its current firmware, and `NetParty_Open()` returns `FALSE` there.

```js
// project_config.js
LibModules = [ ..., "network/net", "network/net_unapi", "network/net_party" ];
```
```c
// msxgl_config.h
#define NET_USE_PICO				FALSE
#define NET_USE_UNAPI				TRUE
#define NET_USE_PORT				TRUE	// needed by net_party
#define NETPARTY_PLAYERS			3		// the others have default values: see net_party.h
```
```c
#include "network/net_party.h"

void OnParty(u8 event, u8 slot, const u8* data, u8 size)
{
	switch (event)
	{
	case NETPARTY_EVENT_INPUT:	g_Input[slot] = data[0]; break;				// host
	case NETPARTY_EVENT_STATE:	Mem_Copy(data, &g_State, size); break;		// guest: check the size first
	case NETPARTY_EVENT_CHAT:	Print(NetParty_GetName(slot), data); break;
	case NETPARTY_EVENT_ENDED:	Print(g_Reasons[slot]); break;
	}
}

Net_Initialize();											// up to 10 s: once, when the program starts
NetParty_Open("MYGAME1", name, OnParty);					// from here on, NetParty_GetRoom() lists the rooms
NetParty_Create("CASTLE", options);							// or NetParty_Join(index)
NetParty_Start();											// host, in the lobby

while (NetParty_GetStatus() == NETPARTY_MATCH)
{
	Halt();
	DualVideo_Flush();										// VRAM first, in the VBlank
	NetParty_Update();										// each frame, in the menus too
	if (++frame == 3)
	{
		frame = 0;
		if (NetParty_IsHost())
		{
			RunStep();
			NetParty_SendState((u8*)&g_State, sizeof(g_State));
		}
		else
			NetParty_SendInput(&input, sizeof(input));
	}
}
```

* **Game id**: 8 characters. Change it when the rules or the state change: different ones do not see each other.
* **List**: a room appears in about 1 s and expires after 5 s of silence. `Refusal` tells before joining if it is full, has started or is of another version. The index of a room changes when another one expires: use it in the same frame.
* **Options**: 8 bytes that belong to the game, seen in the list and in the room.
* **Places**: 0 is the host, and the place of a guest does not change. If two choose the same name, the second becomes `ANA2`.
* **Input**: send all of it each step, not only what changed. A button that must not be missed should be a counter, or an event.
* **Lost guest** (3 s of silence): `LOST` for everybody, and its place is kept. It returns alone when the network is back. If the MSX was restarted, it joins the same room with the same name. Chat and events that are still in the queue (the last `NETPARTY_QUEUE`) are delivered; the older ones are not, so what matters must be in the state.
* **Host lost** (8 s) **or gone**: `ENDED` with the reason, and back to the list. There is no change of host.
* `NetParty_SendChat()` and `NetParty_SendEvent()` return `FALSE` when the queue is full: try again in the next frame.
* The callback may send, but must not enter or leave rooms: `data` is only valid during the call.

Everything received is checked: size, place, numbers, texts. There is no password or encryption: whoever is in the local network can enter.

## Several computers over UDP

`Net_Port_*` in `net.h`, with `NET_USE_PORT`. `Net_UDP_*` does not change.

```c
Net_Port_Open(50000);
Net_Port_BeginStep(3);										// up to 3 calls until the next BeginStep
while ((size = Net_Port_Receive(&from)))					// data in g_NetBuffer; from: address and port
	...
Net_Port_Send(&from, data, size);
Net_Port_SetBroadcast(&all, 50000);							// our own broadcasts are not received
```

**What may block.** `Net_Initialize()`, up to 10 s: the radio wakes up. `Net_Port_Open()`: the same, if there is no address yet. A module that stops answering, 3 to 12 s in any call: the BIOS waits for it, and the library cannot avoid it. If the port is lost (the module was reset), `Net_Port_Receive()` tries to open it again every 2 s. So: initialize when the program starts, open the port in the menu, and keep it open during the match. `net_party` does so. A blocked MSX does not count as silence of the others for `net_party`.

## Time

Measured with `projects/netbench` in openMSX: the real BIOS of the SM-X at the speed of the Z80 and of its UART (859372 bps), and a **simulated module**. The time that the module takes to answer is an assumption: 0 and 1 ms. **Nothing here was measured on hardware.** In ms:

| | MSX1, 0 ms | MSX1, 1 ms | MSX2, 0 ms | MSX2, 1 ms |
|---|---|---|---|---|
| Receive, nothing waiting | 1.6 | 2.3 | 1.7 | 2.4 |
| Receive 16 bytes | 2.8 | 3.7 | 2.9 | 3.7 |
| Receive 200 bytes | 6.1 | 6.9 | 5.9 | 7.1 |
| Send 16 bytes | 1.8 | 2.8 | 1.5 | 2.5 |
| Send 200 bytes | 3.9 | 4.8 | 3.8 | 4.6 |
| Host, each 50 ms: 3 receives and 2 sends of 200 | 12.7 (25%) | 19.9 (39%) | 13.3 (26%) | 20.4 (40%) |

If the module takes 2 to 2.5 ms, half of the step is gone. To know it on your machine:

```
python3 tools/nettest/bench_peer.py			on a PC of the same network
NETBENCH > RESULT.TXT						on the MSX
```

`net_party` spreads the calls: in each frame, one receive (two when they pile up) and at most one send. In `projects/netparty`, with a state of 200 bytes and a module of 1 ms, an MSX1 as host has up to 0.3 late frames each second. An MSX2 of 50 Hz as host of two MSX of 60 Hz has 4 to 6, because 40 inputs arrive in 50 frames. A smaller state costs less: 22 µs for each byte and guest.

At 50 Hz, 3 frames are 60 ms: the host sets the pace, and the guests show what arrives.

## MSX-DOS 2

`dos_app` is for programs that use the timer interrupt and must leave the system as it was:

```c
void Quit() { NetParty_Close(); Net_Shutdown(); }			// called once, whatever the end

void main()
{
	if (!DosApp_Initialize(Quit))
		return;												// not MSX-DOS 2
	Net_Initialize();
	DosApp_SetTimer(Sound_Update);							// 1st the network, 2nd the timer
	...
}															// or DosApp_Exit(code)
```

**Interrupts.** While `H.TIMI` runs, page 0 is the BIOS and page 1 may be the ROM of the UNAPI. So the function, the player, the music and the variables must be at 8000h or above. This is not enough during a disk access: in the tests, Nextor had a segment of its own in **page 2** in one of 320 interrupts. That is why `DosApp_SetTimer()` enters by page 3, looks for a signature in page 2, and only calls the function if it is there: the music may lose a tick during a disk access.

```js
DOSHighModules = [ "sound", "song", "akm_player" ];		// project_config.js
```

The build moves the code and constants of those modules to `_HIGH`, after the others and never below 8000h, and the variables of the program come after them. It fails if one of them, or a function or variable that they use, is below 8000h. `DOSHighAllow` lists symbols that the interrupt does not reach. If the program is small, the file has empty space up to 8000h.

* `BIOS_SetHookDirectCallback()` has none of these protections, and does not keep the previous hook.
* **Arkos**: `ARKOS_BUFFER_ADDR` is F000h in the default configuration, and under MSX-DOS that memory belongs to the system. `#define ARKOS_BUFFER_AUTO TRUE` puts the work area of the AKM player among the variables. A song in a `.h` only works at the address it was exported for: export it as source, or see `song.asm` in `projects/netparty`.
* **Order.** The BIOS of the SM-X puts its own hook in `H.TIMI` in the first use, and `Net_Shutdown()` puts back what `Net_Initialize()` found. Install after `Net_Initialize()` and remove before `Net_Shutdown()`. `DosApp_Cleanup()` does it in this order, and it also gets right a timer installed before. If you handle the hook yourself, the opposite order leaves `H.TIMI` pointing to memory that is no longer yours.

**End.** The end of `main()`, `DosApp_Exit()`, Ctrl+C, Ctrl+STOP and the abort of a disk error restore the hook, silence the PSG, call `Quit`, and restore the VDP, the palette (the default one: a palette chosen in MSX-DOS is lost), the text screen, the key click and the keyboard buffer. Disk errors abort without the question of the system, which nobody could read in a graphic screen. MSX-DOS only looks at Ctrl+C and Ctrl+STOP in its own calls: a game that makes none must look for them, as `Frame()` does in `projects/netparty`.

**BIOS data.** Page 0 is RAM: `g_ROMVersion`, `g_BASRVN` and `g_MSXVER` do not have the values of the BIOS. `Sys_GetMSXVersion()`, `Sys_GetFrequency()`, `Sys_Is50Hz()` and `BIOS_GetMSXVersion()` read them through the slot. The frequency is the one that the BIOS starts with; if an MSX2 was changed later, look at `VDP_GetFrequency()` after `VDP_Initialize()`.

**Memory.** Do not set `ForceRamAddr`. The variables then come right after the program and no memory is left unused:

| Address | Content |
|---|---|
| 0100h | code and constants |
| 8000h or above | `DOSHighModules`, and then the variables |
| | free |
| `DOSMemoryLimit` - `DOSStackSize` | stack |
| (0006h) | MSX-DOS |

In the tests (0006h) was DA06h with Nextor and DB06h with MSX-DOS 2.20. Each drive or resident program lowers it. With `dos_app` the limit of the build is D000h unless `DOSMemoryLimit` says something else: 51 KB for code, variables and stack. The build shows what is left, and fails if it does not fit. The program also checks the memory of the machine when it starts. With `ForceRamAddr`, the build now fails if the program reaches the variables.

`ForceRamAddr = 0x8800`, as in `projects/nettac`, only fits 34 KB of code. `net`, `net_unapi`, `net_party` and `dos_app` take 11.6 KB of code and 1.7 KB of RAM.

**With mapper segments** (every MSX-DOS 2 has at least 64 KB more than the program uses) these would fit better, and nothing here needs them: maps, tiles, songs and texts, copied to RAM when they are needed; and menus and rules as code in page 1, with `DOSCodeBanks` (see `dos_bank.h`). What the interrupt uses must stay in pages 2 or 3. The UNAPI may use page 1, and gives it back.

## MSX1 and MSX2

`game/dual_video` runs the same program in SCREEN 1 on an MSX1 and in SCREEN 4 on an MSX2, where there are 8 sprites in a line instead of 4:

```js
Machine = "12";											// project_config.js
```
```c
#define VDP_VRAM_ADDR				VDP_VRAM_ADDR_14		// msxgl_config.h
#define VDP_USE_VRAM16K				TRUE
#define VDP_USE_MODE_G1				TRUE
#define VDP_USE_MODE_G3				TRUE
#define VDP_USE_UNDOCUMENTED		TRUE
```

* `Machine = "1"` removes SCREEN 4 from the VDP module, and `"2"` uses registers that an MSX1 does not have. `"12"` has both, **with 14-bit addresses**: with `VDP_VRAM_ADDR_17` the table functions write R#10 and R#11, which are R#2 and R#3 on an MSX1. The build now warns about it.
* The tables of SCREEN 4 are in the first 16 KB, so the `VDP_*_16K` functions reach them all. With `Machine = "12"` they do not reset R#14: `DualVideo_Initialize()` sets it to 0, and whoever changes it later must do the same.
* **Tiles**: the same 256 tiles and the same colors, one for each 8 tiles. `DualVideo_SetTileColor()` writes one byte in SCREEN 1 and 64 in SCREEN 4 (about 0.5 ms).
* The three parts of SCREEN 4 share patterns and colors through the masks of R#3 and R#4. The manual of the V9938 does not describe it, and it was only tested in openMSX. `DUALVIDEO_MIRROR FALSE` makes three copies, and a color takes 192 bytes.
* **Sprites** are kept in RAM, and `DualVideo_Flush()` copies them in the VBlank: 128 bytes, and in SCREEN 4 also 16 for each one that changed color.

What differs between the sprite modes:

| | Mode 1 (SCREEN 1) | Mode 2 (SCREEN 4) |
|---|---|---|
| Sprites in a line | 4 | 8 |
| Y that ends the list | 208 | 216 |
| Color | in the attributes | 16 bytes for each sprite, 512 before the attributes |
| Early clock (x - 32) | bit 7 of the 4th attribute | bit 7 of each color |
| Bit 6 of the color | nothing | CC: joins the color with the sprites before it, and only shows next to them |

`DualVideo_SetSprite()` takes care of the first four. 213 hides a sprite in both.

**More sprites in a line with a V9968** (idea, not done). `dual_video` hides the modes behind `DualVideo_SetSprite()` and `DualVideo_Flush()`, so a third mode would be: another value of `DUALVIDEO_MODE`, chosen by the version of the VDP; the detection, and a way for the player to refuse it; its registers and table addresses in `DualVideo_Initialize()`, with `dos_app` restoring those registers too; its attribute format in `DualVideo_Flush()`; and the 14-bit addresses only if its tables stay in the first 16 KB. The game must not depend on how many sprites are seen in a line.

## Tests

```sh
export PICOVERSE=<firmware clone>
python3 tools/nettest/test_party.py --seeds 20						# the rooms on the PC, with loss, delay, repetition and changes of order
python3 tools/nettest/test_netparty.py --bios ESP8266.rom --dos tools/build/DOS		# projects/netparty in 3 emulated MSX
python3 tools/nettest/test_dos.py --bios ESP8266.rom --dos tools/build/DOS			# each way of ending a program, on 3 machines
```

`--only` runs a part of them, so parts can run side by side. The last two need `projects/netparty` and `projects/dostest` built. The MSX1 has MSX-DOS 2 through Nextor.

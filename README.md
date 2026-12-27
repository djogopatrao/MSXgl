<img width="100%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/logo/logo_msxgl_tate.png" title="MSXgl" />

**MSXgl is a Game Library wrote in C and targeting MSX computers.**

## About this fork

This is [djogopatrao/MSXgl](https://github.com/djogopatrao/MSXgl), branch `main`: [MSXgl 1.6](https://github.com/aoineko-fr/MSXgl) (up to 2026-12-14) plus the changes below, made for MSX-DOS 2 programs on the MSX turbo R with the V9968 cartridge (Geo3D) and MoonSound. Everything else is the original library; the new options default to the original behaviour.

### New modules

* **V9968 and Geo3D** (`v9968/v9968`, `v9968/geo3d`):
  * V9968: run-time port base (88h cartridge or 98h internal), detection and extended mode, 18-bit VRAM addresses, EPAL palette (`V9968_SetEPALRange`), high-speed commands (HMMV, LMMV, HMMM, LINE, LRMM), SCREEN 8 pages 0-3;
  * sprite mode 3 (`V9968_SetSpriteMode3`, `V9968_UploadSprites`) with shadows of R#20/R#8, so SP3, EPAL and high-speed mode can be combined. `V9968_SetModeG7` takes the R#20 bits, because openMSX only picks up SP3 when it is set together with Graphic7;
  * OTIR block output to any V9968/Geo3D port (`V9968_OutBlock`, `V9968_WriteVRAMFast`), also used for the Geo3D vertex, face and pose uploads;
  * options to leave out what a program does not use (the linker takes a module whole): `V9968_USE_VRAM_RW` (the CPU VRAM helpers `WriteVRAM`, `FillVRAM`, `ReadVRAM`, `Peek`), `V9968_USE_COPY_CMDS` (HMMM, LMMV), `GEO3D_USE_V1`, `GEO3D_USE_V2`, `GEO3D_USE_EDGES`; all TRUE by default;
  * Geo3D (v1 format): detection, view, light, vertices, faces, models, YPAGE, poses (Q2.14), RUN, wait and counters;
  * Geo3D v2.0: RAM size (`Geo3D_GetAddrBits`: 512 or 1024 entries), extended mode, 10-bit uploads at any position (`Geo3D_UploadVerticesAt`, `Geo3D_UploadFacesAt`, which takes v1-format faces and adds a vertex base to their indices, `Geo3D_UploadUVsAt`, `Geo3D_UploadEdgesAt`) and RUN ranges (`Geo3D_SetRange`, `Geo3D_SetEdgeRange`). The v1 functions also zero the v2.0 high bits, so they work after v2.0 calls;
  * samples `s_v9968`, which checks itself by reading the VRAM back, and `s_geo3d2`, which checks the v2.0 registers and that a model resident anywhere draws the same pixels as at 0.
* **MnemoSyne-X virtual memory** (`mnemosyne`: `rammapper`, `mnemosyne`, `mnemosyne_persist`):
  * ported from the MSXgl 1.5 port, under AGPL-3.0 (see `engine/src/mnemosyne/ATTRIBUTION.md`);
  * fixes `Mnemo_Init` returning 2 on success;
  * sample `s_mnemo`.
* **Code banks for MSX-DOS 2** (`dos_bank`, build option `DOSCodeBanks`):
  * `DOSCodeBanks = n` links the code areas `_BANK1`..`_BANKn` at `n:4000h` and splits the program into `<ProjName>.com` (resident code, 0100h-3FFFh) and `<ProjName>.bnk` (16 KB per bank);
  * the build stops if the resident code passes 3FFFh, a bank passes 16 KB, or an area is beyond `DOSCodeBanks`. A bank with no code is written empty;
  * `dos_bank` provides `get_bank`/`set_bank` for SDCC's `__banked` calls (mapper on port FDh), a bank loader through page 2, a bracket for DOS calls made from a bank, and an interrupt hook that is safe while a bank is mapped;
  * sample `s_dosbank`: nested banked calls, long pointers, 10000 calls with the interrupt calling a bank, and DOS reads from inside a bank.

* **Yamanooto flash and saves** (`device/yamanooto_flash`, `device/yamanooto_save`), for the `ROM_YAMANOOTO` target:
  * `yamanooto_flash` detects, reads, writes and erases the cartridge's flash memory, with a routine that runs from RAM;
  * `yamanooto_save` keeps save slots in two 64 KB sectors, with a checksum. A power failure while saving does not lose the previous save;
  * sample `s_yama_save`. Tested with openMSX and with a PicoVerse 2350 cartridge on a real MSX.

* **Network play for turn-based games** (`network/net`, `net_pico`, `net_unapi`, `net_irc`, `net_lan`, `net_room`, `game/turn_clock`, `game/text_log`, `game/text_input`):
  * one source gives a `.COM`, a `.ROM` (32 KB, or bigger with the Konami SCC or Yamanooto mapper) and a `.UF2` ([firmware](engine/doc/network/FIRMWARE.md)): the game finds a TCP/IP UNAPI or a PicoVerse 2350 cartridge when it starts;
  * rooms for two players over the internet (IRC, with a server chosen by the player) or in the local network, with chat, shared clock, observers, draw, resignation, rematch, and games that survive lost connections;
  * demo `projects/nettac` (Net Tic-Tac-Toe), also as the sample `s_nettac`, with a ROM and a disk ready to run; documents in [`engine/doc/network`](engine/doc/network/README.md); tests in `tools/nettest`;
  * [AGENTS.md](AGENTS.md) and an MCP server (`tools/mcp`) for AI agents;
  * tested on real MSX (turbo R with a PicoVerse 2350, SM-X with UNAPI). **Known problem**: the ROM does not start from the menu of a Carnivore2: see [Tested on](engine/doc/network/README.md#tested-on).

### Build tool

* **Parallel compilation** (option `CompileJobs`):
  * `1` compiles one C file at a time (the default, as in the original), `N` compiles N at a time, and `0` uses one per CPU core;
  * the commands are the same as in a serial build, so the output is byte-identical. Each file's messages are shown in the original order, and the build stops on any error;
  * the helper `engine/script/js/compile_jobs.js` uses only Node, so it also works on Windows;
  * on a DOS 2 program with 22 C files at `CompileComplexity = "Ultra"`, the build went from 608 s to 126 s with 16 jobs.

### MSX-DOS startup (`crt0_dos.asm`)

* `_DATA` is cleared at startup: MSX-DOS does not clear the TPA, and C code expects uninitialised globals to be 0.
* `g_HeapStartAddress` is set at startup instead of having an initial value. With `ForceRamAddr` (for example globals in page 3), the initial value was lost, and the `.COM` image grew up to `ForceRamAddr`.
* `DOSParseArg` copies its parser to C000h, so it must not be combined with `ForceRamAddr = 0xC000`.

### Tested on

openMSX (the geo3d fork): Panasonic FS-A1GT with the HRA V9968 cartridge (geo3d88), MoonSound and Nextor/MSX-DOS 2, using SDCC 4.6.


The purpose of this library is to provide C programmers with the **whole set of functionalities to make a game** with high performance.
Even though a C program can never be as efficient as a program written entirely in assembler, the goal is to try to get as close as possible.

To achieve this goal, the **library is dynamically compiled** to allow the user to configure the functionalities to best suit his needs.
Also, the most expensive features are written in assembler.

The other goal was to create a library that is **totally independent of the BIOS**. This makes it much easier to use the 16K of page 0.
The library also provides interrupt handling code to create ROMs that always remain on page 0.

**Many sample programs** are available to demonstrate the different features of the library.
<div>
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_text.jpg" title="Text mode sample" />
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_draw.jpg" title="Drawn function sample" />
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_psg.jpg" title="PSG control sample" />
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_game.png" title="Game template sample" />
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_scroll.png" title="Tile-based scrolling sample" />
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_print.jpg" title="Print text sample" />
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_sprite.jpg" title="MSX2 sprite sample" />
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_clock.jpg" title="Realtime Clock sample" />
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_swsprt.png" title="Software sprite sample" />
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_vdpcmd.jpg" title="VDP commands sample" />
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_wyz.png" title="WYZ replayer sample" />
<img width="24%" src="https://raw.githubusercontent.com/aoineko-fr/MSXgl/main/engine/doc/img/sample_math.jpg" title="Mathematics sample" />
</div>

The MSXgl Build Tool allows you to create a final program for a **large number of formats** with just 1 click:

* **Plain ROM** from 8K to 64K (interrupt handler can be installed in page 0),
* **Mapped ROM** from 64K to 4096K (ASCII-8, ASCII-16, Konami and Konami SCC mappers),
* **MSX-DOS** 1 or 2 binary program,
* **BASIC** binary program.

The library supports the following devices:
* VDP (TMS9918, V9938 and V9958) and V9990,
* PSG (AY-3-8910), MSX-Music, MSX-Audio, Konami SCC,
* Keyboard, Joystick, Mouse and Ninja Tap (4 joysticks adaptator),
* ROM mapper, slot manager, and Real Time Clock (RP-5C01).

Here are also the supported audio formats:
* Arkos Tracker 2 (AKG, AKY and AKM)
* Trilo Tracker SCC
* Vortex Tracker II (PT3)
* WYZ Tracker (WYZ)
* ayFX
* VGM (for all supported audio chip)
* lVGM (a light-VGM format for for all supported audio chip)
* PCM-Encoder (aka. _Crystal clean PCM 8bit samples on the poor PSG_)

Many thanks to the members of the [MSX Resource Center](https://www.msx.org) and [MSX Village](https://msxvillage.fr) who have been very helpful.
The library is distributed under the Creative Commons BY-SA license. Tools or sources from other authors may use another free license.

Documentation:
* Code documentation: /engine/doc/html/ or https://aoineko.org/msxgl-doc
* Library documentation: https://aoineko.org/msxgl

If you have any question, feel free to join the [MSXgl Discord server](https://discord.gg/pMeadGfv8E).

<p xmlns:cc="http://creativecommons.org/ns#" >This work is licensed under <a href="https://creativecommons.org/licenses/by-sa/4.0/?ref=chooser-v1" target="_blank" rel="license noopener noreferrer" style="display:inline-block;">CC BY-SA 4.0<img style="height:22px!important;margin-left:3px;vertical-align:text-bottom;" src="https://mirrors.creativecommons.org/presskit/icons/cc.svg?ref=chooser-v1" alt=""><img style="height:22px!important;margin-left:3px;vertical-align:text-bottom;" src="https://mirrors.creativecommons.org/presskit/icons/by.svg?ref=chooser-v1" alt=""><img style="height:22px!important;margin-left:3px;vertical-align:text-bottom;" src="https://mirrors.creativecommons.org/presskit/icons/sa.svg?ref=chooser-v1" alt=""></a></p> 

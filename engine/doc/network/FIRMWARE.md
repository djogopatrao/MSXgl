# The firmware of the PicoVerse 2350

A `.UF2` for the PicoVerse 2350 is the firmware of the cartridge followed by the ROM of the game. The firmware is a file already compiled, `yamanooto.bin`: you do not need the Pico SDK, and it is the same for every game.

## Where to get it

**The network is not in the official firmware yet.** Checked on 28 December 2026:

| Repository | Yamanooto firmware | Network and IRC | Fixes for saving in the flash |
|---|---|---|---|
| [cristianoag/msx-picoverse-public](https://github.com/cristianoag/msx-picoverse-public), the official one, by Cristiano Goncalves | up to release 20261226 | **no**; proposed in [pull request 134](https://github.com/cristianoag/msx-picoverse-public/pull/134), still open | yes (pull requests 131 and 132) |
| [djogopatrao/msx-picoverse-public](https://github.com/djogopatrao/msx-picoverse-public/tree/yamanooto-rede), branch `yamanooto-rede` | `yamanooto-rede` 1.2 | **yes** | yes |

Use the second one until the official repository has the network; then prefer the official one. The tool refuses a firmware without network, so nothing goes wrong by trying. To look by hand:

```sh
grep -ac "PRIVMSG " yamanooto.bin    # 0: no network
```

**The folder changed.** In that branch the firmware with network is now in `2350/software/yamanooto-rede/pico`. The old place, `2350/software/yamanooto`, has the official firmware, without network. The tools of MSXgl look in both; an MSXgl from before 28 December 2026 only in the old one.

### A. Clone of the repository

The simplest way to stay up to date, and it brings the FM-PAC BIOS too.

```sh
git clone --depth 1 -b yamanooto-rede https://github.com/djogopatrao/msx-picoverse-public.git
export PICOVERSE=$PWD/msx-picoverse-public
```

### B. Only the file

```sh
base=https://raw.githubusercontent.com/djogopatrao/msx-picoverse-public/yamanooto-rede/2350/software
curl -fLO $base/yamanooto-rede/pico/dist/yamanooto.bin
curl -fLO $base/yamanooto/fmpac/FMPCCMFC.BIN                   # only for --fmpac, in the same folder
export PICOVERSE=$PWD/yamanooto.bin
```

Version 1.2 has 84568 bytes and this SHA-256:

```
9fa4d2ecc175294ab5140f613d1fb56532e67d22f9cd82bce7c248867beed7e2  yamanooto.bin
```

### C. Compile it

Only to change the firmware. It needs the Pico SDK 2.3.1 and GCC 15.2.1: see the [README of the firmware](https://github.com/djogopatrao/msx-picoverse-public/blob/yamanooto-rede/2350/software/yamanooto-rede/pico/README.md) (in Portuguese).

## Make the UF2

```sh
cd projects/nettac
../../tools/build/Node/node build_all.js yourgame                                   # plain ROM of 32 KB
../../tools/build/Node/node build_all.js yourgame --rom ROM_KONAMI_SCC --no-com
```

| Option | |
|---|---|
| `--rom TARGET` | `ROM_32K` (default), `ROM_KONAMI_SCC` or `ROM_YAMANOOTO` |
| `--firmware WHERE` | the clone or the file `yamanooto.bin`; default: the variable `PICOVERSE` |
| `--fmpac` | expanded slot with the FM-PAC BIOS, for games that look for it. Without it the FM ports still work |
| `--no-com` | no `.COM`, for games that keep code or data in ROM segments |

The tool `make_uf2` of the MCP server does the same with a ROM already built.

To write it: connect the cartridge to the PC with BOOTSEL pressed, and copy the `.uf2` to the drive that appears. It **replaces what is in the cartridge**, the Explorer for example. The WiFi network and password are not in the UF2: they stay in the WiFi module, set before in the PicoVerse Explorer.

## Which ROM

The cartridge is always a Yamanooto. It starts as a Konami SCC with segments 0 to 3, which also serves a plain ROM.

| Target | Size | Also runs in | Notes |
|---|---|---|---|
| `ROM_32K` | 32 KB | any cartridge or loader | must not write to 4000h-BFFFh: there are the bank registers |
| `ROM_KONAMI_SCC` | 64 KB to 2 MB | any cartridge with this mapper | **the best choice for a bigger game** |
| `ROM_YAMANOOTO` | 64 KB to 8 MB | a Yamanooto | for saves in the flash, or more than 2 MB. Read the warning below |

ASCII8, ASCII16, NEO and the other mappers do not work in this firmware.

Set the size with `ROMSize` in `project_config.js`. The network modules, and everything they call, must stay in the segments that are always visible. If the game changes bank 3 (A000h), set `ROMMainSegments = 3`: the program then has to end before A000h, and the build checks it. The network takes about 15 KB of those 24.

### Warning for ROM_YAMANOOTO: 7FFCh-7FFFh

MSXgl starts this target with the registers of the cartridge on. While they are on, 7FFCh-7FFFh gives the registers and not the ROM, so **the four bytes of the program that fall there cannot be read and the MSX hangs** when it passes by. Which function falls there changes with each build. So:

* `main()` must start with `YAMANOOTO_ENABLE(FALSE);`. The demo and the template do it, and the tools check it.
* With the registers off, `SET_BANK_SEGMENT()` works for segments 0 to 255 (2 MB). For the others, call `YAMANOOTO_ENABLE(TRUE)` before it and `YAMANOOTO_ENABLE(FALSE)` after it, in a function that is not in 7FFCh-7FFFh: look in the `.map`.
* `yamanooto_flash` and `yamanooto_save` turn the registers on again: call `YAMANOOTO_ENABLE(FALSE)` after using them. The way back from them to your code runs with the registers on: check in the `.map` that it is not there.

`ROM_KONAMI_SCC` and `ROM_32K` never turn the registers on.

## What was tested

* `ROM_32K`: real cartridge (see [Tested on](README.md#tested-on)).
* `ROM_KONAMI_SCC` and `ROM_YAMANOOTO`, 128 KB: **only in openMSX**, over the internet and in the local network, with the network code of the firmware, and reading a segment in the end of the ROM. Not in the real cartridge. More than 2 MB and `--fmpac`: only the contents of the file were checked.

## Licences

The firmware is under Creative Commons **BY-NC-SA 4.0**, by Cristiano Goncalves, with changes by djogopatrao. A `.uf2` contains it: give credit, keep the licence, and **do not sell it** without permission of the authors. The FM-PAC BIOS, which the UF2 also carries when it is at hand, belongs to its owners. The `.rom` and the `.com` contain neither.

## Format, for other tools

`yamanooto.bin`, a record of 59 bytes, the ROM and the FM-PAC BIOS (64 KB, needed only with the flag 20h), one after the other from 10000000h, in UF2 blocks of 256 bytes with the family E48BFF59h (RP2350).

| Offset | Size | Record |
|---|---|---|
| 0 | 50 | name, filled with zeros |
| 50 | 1 | type: 01h, + 40h saves belong to the name of the game and not to its contents, + 20h FM-PAC BIOS |
| 51 | 4 | size of the ROM, low byte first |
| 55 | 1 | first network port: 0 = 5Ch, FFh = no network |
| 56 | 3 | zeros |

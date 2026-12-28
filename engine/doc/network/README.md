# Network play for MSXgl games

Libraries to write **one** game source that plays over the network in three formats:

| Format | For whom | Network |
|---|---|---|
| `.COM` (MSX-DOS 1 or 2) | an MSX with a TCP/IP UNAPI (SM-X, GR8NET, ObsoNET...) | UNAPI |
| `.ROM` (plain 32 KB: flash cartridge, physical cartridge, emulator) | the same MSX, without a disk | UNAPI in another slot |
| `.UF2` | an MSX without network and a PicoVerse 2350 cartridge | the cartridge itself |

The `.UF2` holds the same bytes as the `.ROM`, packed with the cartridge firmware ([yamanooto-rede](https://github.com/djogopatrao/msx-picoverse-public/tree/yamanooto-rede) 1.2 or newer; it is not in the official firmware yet, see [FIRMWARE.md](FIRMWARE.md)). The game finds the device when it starts, so nothing in its source depends on the format.

* [HOWTO.md](HOWTO.md): how to add it to a game.
* [PARTY.md](PARTY.md): real-time rooms for action games in the local network, games as MSX-DOS 2 programs, and one program for MSX1 and MSX2.
* [PROTOCOL.md](PROTOCOL.md): what goes through the network.
* [FIRMWARE.md](FIRMWARE.md): the firmware of the PicoVerse 2350: where to get it, how to make the `.UF2`, and which ROMs it takes.
* [`projects/nettac`](../../../projects/nettac): Net Tic-Tac-Toe, the demo that uses everything. It is also the sample `s_nettac` in [`projects/samples`](../../../projects/samples), with `emul/rom/s_nettac.rom` and `emul/dsk/DOS1_s_nettac.dsk` ready to run.
* [AGENTS.md](../../../AGENTS.md) and [`tools/mcp`](../../../tools/mcp): for AI agents.

## Layers

```
 game            board, rules, screen, menus
   |
 net_room        two players, observers, chat, clock, rematch, delivery        <- the game uses this
   |      \----- game/turn_clock
 net_irc  net_lan      one IRC channel  |  two MSX in the local network
   |        |
 net             device detection, state, UDP                                  <- and this, to start
   |      \
 net_pico  net_unapi   cartridge ports 5Ch-5Dh  |  TCP/IP UNAPI
```

Action games use `net_party` instead of `net_room`: one host and up to 7 guests in the local network, directly over `net`, with a TCP/IP UNAPI. See [PARTY.md](PARTY.md).

| Module | Code | RAM | What it does |
|---|---|---|---|
| `network/net` | 856 | 261 | Device detection, state, address, UDP, text functions |
| `network/net_pico` | 266 | 0 | PicoVerse 2350 |
| `network/net_unapi` | 1802 | 188 | TCP/IP UNAPI: UDP, TCP, names |
| `network/net_irc` | 3995 | 821 | IRC client, or the one inside the cartridge |
| `network/net_lan` | 1562 | 308 | Pairing and lost connections in the local network |
| `network/net_room` | 7000 | 744 | The room |
| `network/net_party` | 7950 | 1282 | Real-time rooms (`.COM`; RAM with the default sizes) |
| `dos_app` | 488 | 7 | Timer interrupt and clean exit in MSX-DOS 2 |
| `game/dual_video` | 742 | 195 | SCREEN 1 or 4, by the machine |
| `game/turn_clock` | 552 | 14 | Clock of two sides |
| `game/text_log` | 791 | 291 | Messages on the screen |
| `game/text_input` | 380 | 70 | Typing |

The sizes are those of the demo ROM (`Optim = "Size"`). The linker takes whole modules. A game for one device only can leave the other driver out: remove it from `LibModules` and set `NET_USE_PICO` or `NET_USE_UNAPI` to `FALSE` in `msxgl_config.h`; `NETROOM_USE_LAN` and `NETROOM_USE_IRC` do the same for the links.

`game/text_log` (list of messages), `game/text_input` (typing without stopping the game) and `game/turn_clock` do not depend on the network.

## What a room does

* Pairs two players who use the same room name, over the internet (an IRC channel) or in the local network. A third one waits for a place.
* Delivers moves and chat in order and only once. Messages without confirmation are sent again.
* Survives lost connections: a move can be made while offline, and the game goes on when the connection is back.
* Shares the clock: none, whole game, each move, or chess style (total plus increment). Each MSX watches over its own time.
* Observers, if the players allow them (internet only). They arrive at any moment, get the current state, read the chat, and cannot write. Everybody sees how many there are.
* Resignation, draw offers, rematch with the sides swapped.
* Compares the boards after each move, to find differences between the two programs.

## The IRC server

The default is `irc.libera.chat` (`NETIRC_DEFAULT_SERVER`), and the player can change it:

| Address | Connection |
|---|---|
| `host` or `host:port` | encrypted if the device can (6697), plain otherwise (6667) |
| `ircs://host:port` | always encrypted; it does not connect if the device cannot |
| `irc://host:port` | never encrypted |

The PicoVerse 2350 encrypts and checks the certificate of the server. The UNAPI driver only opens plain TCP connections. Players with different devices meet in the same server. The server and whoever knows the room can read the messages, private games included as far as the server is concerned: do not send secrets.

A public IRC network is a favor of others: do not flood it. A room sends a few short messages for each move.

## WiFi

The device keeps the network name and password. `Net_GetStatus()`, `Net_GetLocalIP()` (UNAPI) and `Net_GetSetupHint()` give the state to show to the player. **Choosing the network from inside a game is not possible yet**: UNAPI has no function for it (each adapter has its own setup), and the firmware 1.2 does not offer its WiFi settings to a game (they are set in the PicoVerse Explorer). It needs a new firmware command; see *Pending*.

## When the local network does not connect

The two find each other with UDP broadcasts; the internet uses a TCP connection to a server. So one may work without the other. In this order:

1. Same room name, same game and version, and both in *local network*.
2. Both in the same network: not one in the guest network, and no *client isolation* (or *AP isolation*) in the router.
3. Only two in the room: a third one, such as an `opponent.py` left running, takes the place.
4. Try the internet with the same machines. If it works, the WiFi and the device are fine, and what is missing are the broadcasts.
5. Play each machine against `opponent.py` in a PC of the same network, to find which side fails. The firewall of the PC must let UDP in, ports 45000 to 61383.

If you are writing the driver of a device, see [Another computer in the same room](PROTOCOL.md#another-computer-in-the-same-room).

## Limits and pending work

* **Action games over the internet**: `net_room` is for turn-based games, and [`net_party`](PARTY.md) only works in the local network. Over the internet they need delay compensation, and someone to introduce the MSX to each other through their routers. Not written yet.
* **Action games with the PicoVerse 2350**: its firmware listens to one address only. It needs a firmware command.
* **WiFi setup** from inside the game, for the PicoVerse 2350: needs a firmware command.
* **Observers in the local network**: the firmware listens to one address only.
* Two results that cross in the network (one resigns at the same instant the other runs out of time) may be seen differently by each side.
* Saved options, list of open rooms, take back a move, match of several games: ideas for later.

## Tests

`tools/nettest` has two suites for `net_room`; those of `net_party` and `dos_app` are in [PARTY.md](PARTY.md#tests). They use the real code of the cartridge firmware (`PICOVERSE` = clone of it) and an IRC server that behaves like the real ones, all in the PC:

```sh
python3 tools/nettest/test_rooms.py --seeds 24          # the C modules compiled for the PC: losses, falls, garbage, clocks
python3 tools/nettest/test_openmsx.py --bios ESP8266.rom --dos tools/build/DOS \
    Philips_VG_8020:pico Philips_NMS_8245:unapi Philips_NMS_8245:dos1      # the demo in emulated MSX
```

With only one MSX, `opponent.py` plays Net Tic-Tac-Toe against it from the PC, over the real network. Alone by default; `--me` plays from the keyboard, `--watch` observes, and `/drop` cuts its connection to test the return:

```sh
PICOVERSE=<firmware clone> python3 tools/nettest/opponent.py --internet     # without --internet: local network
```

## Tested on

Net Tic-Tac-Toe on real machines, in the local network and over the internet:

| One side | Other side | Result |
|---|---|---|
| `.UF2`, PicoVerse 2350 in a turbo R | `.COM` in an SM-X | works |
| `.UF2`, PicoVerse 2350 in a turbo R | `.ROM` in an SM-X, loaded with SofaRun | works |
| `.UF2`, PicoVerse 2350 in a turbo R | `.ROM` in an SM-X, from a Carnivore2 (written with C2MAN) | **the ROM does not start** |
| Port to the ZX Spectrum Next, with its ESP8266 | SM-X | works |

**Open problem, Carnivore2.** The game does not open from the cartridge's menu, neither with the normal start nor with `R` (reset and start). The cause is not known. C2MAN registers a 32 KB ROM to be started by a jump to its INIT address, without a reset, and that cannot work with `ROMDelayBoot = true`: INIT only installs a hook and returns to the BIOS. But `R` resets the MSX and fails too, so there is something else. On such a machine, use the `.COM` or SofaRun.

Not tested on a real MSX: observers, the router switched off during a game, and the return to MSX-DOS. They were tested in openMSX and on a PC (`tools/nettest`).

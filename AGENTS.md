# Instructions for AI agents

This is [djogopatrao/MSXgl](https://github.com/djogopatrao/MSXgl), a fork of [MSXgl](https://github.com/aoineko-fr/MSXgl), a C library for MSX computers (Z80, compiled with SDCC).

**The original project does not accept code written by AI.** Work only in this fork. Never open a pull request or an issue with generated code in `aoineko-fr/MSXgl`, and do not suggest it.

## Build

* Node comes with the repository, for Linux and Windows: `tools/build/Node/node`. From the folder of a project: `../../tools/build/Node/node ../../engine/script/js/build.js target=ROM_32K`.
* SDCC is in `tools/sdcc`, for Linux and Windows.
* `projects/*` is ignored by git, except the folders listed in `.gitignore`.

## Style

Tabs; `Module_Function` for functions, `g_Name` for globals, `s_Name` for statics of a module; options in `msxgl_config.h` with a default in the header; comments in English. Headers document each function with `// Function:`, as the existing ones.

## Traps

* **The start code of a ROM does not clear the RAM.** A global without a value has garbage. That of MSX-DOS programs does clear it, so a `.COM` may hide the mistake.
* The build does not tell when a ROM passes 32 KB: use `build_project` of the MCP server or `projects/nettac/build_all.js`.
* With `ROM_YAMANOOTO`, `main()` must start with `YAMANOOTO_ENABLE(FALSE)`: see [FIRMWARE.md](engine/doc/network/FIRMWARE.md). Prefer `ROM_KONAMI_SCC` up to 2 MB.
* Do not build two targets with a mapper at the same time: they share a temporary file.
* SDCC 4.6 can generate wrong code for inlined string functions when registers are scarce. A test on the PC does not show it: run the program in an emulator too.
* `static` functions and variables, 8-bit types and no recursion make smaller and faster code. No floating point.

## Network play

Read `engine/doc/network/HOWTO.md` before writing any of it. The MCP server in `tools/mcp` (configured in `.mcp.json`) has:

| Tool | Use |
|---|---|
| `network_guide` | the documents: `overview`, `howto`, `protocol`, `party` (action games, MSX-DOS 2) |
| `find_api` | functions, events and options with their comments |
| `create_network_game` | a new project with a small complete game |
| `check_project` | mistakes that compile but fail with two players |
| `build_project` | build `ROM_32K` or `DOS1` and check the sizes |
| `make_uf2` | pack the ROM (`ROM_32K`, `ROM_KONAMI_SCC` or `ROM_YAMANOOTO`) for the PicoVerse 2350. The firmware: `network_guide(firmware)` |
| `decode_message` | explain a line of the IRC channel |

Steps for an existing game:

1. Separate `Play(side, move)` from the input, and write `Snapshot()`.
2. Add the modules to `project_config.js`, as in the HOWTO.
3. Write `OnRoom()`, then the main loop, then the menu.
4. `check_project`, and `build_project` for **both** targets.
5. Test with `tools/nettest`. Tell the user what was not tested on a real MSX.

Rules:

* Games use `NetRoom_*` and `Net_*`. `NetIRC_*` and `NetLAN_*` do not guarantee delivery.
* Do not write a server address in the game: use `NETIRC_DEFAULT_SERVER` as the default of an option of the player.
* Tell the players when a game can be watched.
* Never test against a public IRC server with loops or many connections: `tools/nettest` has its own server.
* `NetRoom_*` is for turn-based games. Action games use `NetParty_*`, only in the local network and with a UNAPI: read `engine/doc/network/PARTY.md`.
* Under MSX-DOS, what the timer interrupt uses goes in `DOSHighModules`: see the same document.
* A change in `net_party.c` needs `test_party.py` and `test_netparty.py`; in `dos_app.c`, `crt0_dos.asm` or `dos_layout.js`, `test_dos.py`.
* A change in `net_room.c`, `net_irc.c`, `net_lan.c` or the drivers needs both suites of `tools/nettest`, and `PROTOCOL.md` up to date.

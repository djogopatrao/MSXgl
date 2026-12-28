# How to add network play to a game

For turn-based games with two sides. The fastest start is the template, a complete game of about 230 lines: `create_network_game` in the MCP server, or copy `tools/mcp/template`. The demo `projects/nettac` shows everything together, with menus.

This is for turn-based games. For action games in the local network, and for games as MSX-DOS 2 programs, see [PARTY.md](PARTY.md).

## 1. Prepare the game

Separate two things in your source:

* **`Play(side, move)`** changes the board and the screen, for a move of *either* side.
* **`Snapshot()`** writes the whole state of the game as text: up to 40 characters, no spaces. For tic-tac-toe, `X.O...X..`. It must be the same in both MSX after the same moves.

If the state does not fit in 40 characters, pack it (two cells of three values in one character, for example).

A move is any text of up to 63 characters. Random events, such as dice, go inside the move: who moves draws them and sends the result.

## 2. Project

`project_config.js`:

```js
const isDOS = process.argv.some(arg => /^target=dos/i.test(arg));
LibModules = [ ..., "game/turn_clock", "network/net", "network/net_pico", "network/net_unapi",
	"network/net_irc", "network/net_lan", "network/net_room" ];
if (isDOS) LibModules.push("dos");
ROMDelayBoot = true;                    // the UNAPI of another slot must start first
if (isDOS) ForceRamAddr = 0x8800;       // the UNAPI may be a ROM in page 1: keep the variables out of it
Optim = "Size";
```

`msxgl_config.h`: the options are optional; see the end of the one in `projects/nettac`.

The ROM must be plain, 32 KB, with the BIOS in page 0, and must never write to 4000h-BFFFh (in the PicoVerse those are the bank registers of the cartridge). A bigger game can use `ROM_KONAMI_SCC` (up to 2 MB) or `ROM_YAMANOOTO`, if the network modules and everything they call stay in banks that are always visible: see [Which ROM](FIRMWARE.md#which-rom), and its warning about `ROM_YAMANOOTO`.

## 3. Start

```c
#include "network/net_irc.h"            // only for NETIRC_DEFAULT_SERVER and NetIRC_CheckServer()
#include "network/net_room.h"

Net_Initialize();                       // once. May take 10 s if the device has to turn its radio on
```

**The start code of a ROM does not clear the RAM.** Give a value to every variable of the game. The network modules take care of theirs.

## 4. Enter a room

```c
NetRoom_Config config;
config.GameId = "CHKR1";                // game and version of its rules
config.Room = g_Room;                   // both players use the same
config.Name = g_Name;
config.Server = g_Server;               // from the player; the default is NETIRC_DEFAULT_SERVER
config.Link = NETROOM_LINK_IRC;         // or NETROOM_LINK_LAN
config.Role = NETROOM_ROLE_PLAYER;      // or NETROOM_ROLE_OBSERVER
config.First = NETROOM_FIRST_RANDOM;
config.AllowObservers = TRUE;
config.ClockMode = TURNCLOCK_CHESS;     // NONE, GAME, MOVE or CHESS
config.ClockTime = 5 * 60;              // seconds
config.ClockIncrement = 5;
config.Is50Hz = Sys_Is50Hz();
config.Event = OnRoom;
if (!NetRoom_Join(&config))
	Show(NetRoom_GetStatusText());      // no device, bad address, no encryption...
```

Clean what the player types with `NetRoom_CleanName()`, and check the server with `NetIRC_CheckServer()`. When two players meet, the options of the one who was already waiting are used by both.

## 5. Main loop

```c
while (playing)
{
	Halt();
	NetRoom_Update();                   // every frame, also with a menu open or while the player types
	...
}
```

A player's move:

```c
if (NetRoom_IsMyTurn() && IsLegal(move))
{
	Play(NetRoom_GetSide(), move);
	NetRoom_SendMove(move, Snapshot());
	CheckEnd();                         // NetRoom_End(result) if the rules say it is over
}
```

`NetRoom_SendMove()` works without a connection: the move goes when it comes back.

## 6. Events

```c
void OnRoom(u8 event, u8 side, const c8* text)
{
	switch (event)
	{
	case NETROOM_EVENT_START:           // a game starts: my side is NetRoom_GetSide(); 0 moves first
		ResetBoard();
		NetRoom_SetSnapshot(Snapshot());
		if (NetRoom_AreObserversAllowed())
			Say("OTHERS CAN WATCH THIS GAME");
		break;
	case NETROOM_EVENT_MOVE:            // a move of the other player (of both, for an observer)
		if (IsLegal(text))              // it came from the network: always check
			Play(side, text);
		NetRoom_SetSnapshot(Snapshot());
		CheckEnd();
		break;
	case NETROOM_EVENT_SYNC:            // observer: the whole game
		LoadBoard(text);                // check it too
		break;
	case NETROOM_EVENT_CHAT:
		TextLog_Add(NetRoom_GetName(side), text);
		break;
	}
	Redraw();
}
```

Three rules:

1. `text` is only valid during the call. Copy what you keep.
2. `START` and `MOVE` end with `NetRoom_SetSnapshot()`; then, if it is over, `NetRoom_End()`.
3. Both MSX find the end by themselves, with the same rules. Resignation, time and agreed draws end the game without `NetRoom_End()`.

The other events are optional, and tell what to show: `RESIGN`, `TIMEOUT`, `DRAW_OFFER`, `REMATCH`, `OBSERVERS`, `PEER_LOST`, `PEER_BACK`, `PEER_LEFT`, `DESYNC`. All are explained in `network/net_room.h`.

## 7. What to show

* `NetRoom_GetName(0)` and `(1)`; whose turn it is; `TurnClock_Format(side, text)`.
* `NetRoom_GetStatusText()` whenever the state is not PLAYING or ENDED, or the connection is lost.
* `NetRoom_GetObservers()`, and that observers are allowed. It is fair to the players.
* Chat: `NetRoom_SendChat()`; show your own text yourself. The keyboard belongs to the chat, so use the arrows and the space bar to play.

## 8. After the game

`NetRoom_Rematch()` on both sides starts another game, with the sides swapped. If the other player left, it waits for somebody else. `NetRoom_Leave()` leaves the room. Before going back to MSX-DOS call `Net_Shutdown()`: it undoes what the UNAPI installed in memory.

## 9. Build the three formats

```sh
cd projects/nettac
export PICOVERSE=<firmware>       # only for the UF2: clone or yamanooto.bin, see FIRMWARE.md
../../tools/build/Node/node build_all.js yourgame
```

It gives `out/yourgame.rom`, `out/YOURGAME.COM` and `out/yourgame.uf2`, and stops if the program or its variables do not fit. MSXgl by itself cuts a ROM that is too big without telling. For a ROM with a mapper: `--rom ROM_KONAMI_SCC` or `--rom ROM_YAMANOOTO`.

## 10. Test

1. Two emulated MSX: see `tools/nettest`. openMSX alone has no UNAPI or PicoVerse network.
2. Losses: switch the router off for a minute in the middle of a game.
3. One real MSX against the PC: `tools/nettest/opponent.py` does it for Net Tic-Tac-Toe. For another game, change its rules (`HOST_NETTAC` in `host.c`).
4. A real MSX of each kind. Timing and slots differ from the emulator.
5. The local network **and** the internet, on the real machines. They fail for different reasons: the local network depends on broadcasts, which a simulated network always delivers and a real WiFi module may not. See [When the local network does not connect](README.md#when-the-local-network-does-not-connect).

## Offline modes

The same `Play()` and `Snapshot()` serve games against the computer or between two people on the same MSX; use `game/turn_clock` directly for the time. `projects/nettac/nettac.c` does it with `IS_NET()`.

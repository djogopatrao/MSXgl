# Messages of a room

Version 1. Implemented by `network/net_room.c`. The MCP tool `decode_message` explains a line.

## Where they go

**Internet.** The room is the IRC channel `#<game id>-<room>`, in lower case, such as `#ttt1-table1`. Each MSX enters as `<NAME>-<4 hexadecimal digits>`; the digits make the name unique, and only the part before `-` is shown. Messages are ordinary `PRIVMSG`: to the channel (*all*), or to one name.

**Local network.** Each room has a UDP port: `45000 + (h & 3FFFh)`, with `h = 5381` and, for each character of `<game id>-<room>`, `h = h * 33 + (c & DFh)` in 16 bits. Datagrams:

| Bytes | Content |
|---|---|
| 0-1 | `GL` |
| 2 | version, 1 |
| 3 | 1 = hello, 2 = text, 3 = alive, 4 = bye |
| 4-5 | session of who sends, random, not 0 |
| 6-7 | session of the other one; 0 if unknown |
| 8... | hello: `<game id>-<room>` 0 `<name>` 0. Text: a message as below |

Hello goes to everybody each second until the two know each other's session. Then *alive* goes each second without another datagram. 8 s of silence means connection lost; 120 s, that the other one left.

"Everybody" is the broadcast address, with the port of the room as source and destination. MSXgl sends to 255.255.255.255; accept also the broadcast address of the subnet, such as 192.168.0.255. After the first valid hello, answer straight to the address and port it came from.

## Messages

Text, with fields separated by one space. All start with `MGL1 `; anything else in the channel is ignored. *Match* is 8 hexadecimal digits chosen for each game.

| Message | To | Meaning |
|---|---|---|
| `HI P` | all | a player arrived |
| `HI W` | all | an observer arrived, or needs the state again |
| `OFFER match waited side clock time increment watch` | one | invitation, with the options of who invites |
| `OK match` | one | accepted: the game starts |
| `BUSY watch` | one | two others are playing; watch = 1 if observers are allowed |
| `D match side number type...` | all or one | something done by a player |
| `A match number` | one | confirmation of `D` |
| `S match name0 name1 clock left0 left1 time increment number0 number1 turn result observers snapshot` | one or all | the whole game, for observers |
| `N observers` | all | number of observers |

* Whoever is waiting answers `HI P` with `OFFER`. If both invite, the greater *waited* wins, and in a tie the lower name.
* *side* in `OFFER` is the side of who invites; side 0 moves first. *clock*: 0 none, 1 whole game, 2 each move, 3 chess style. Times in seconds.
* *result*: 0 none, 1 side 0 won, 2 side 1 won, 3 draw.
* `D` goes to all if the game can be watched, and only to the other player otherwise.

## Types of `D`

The type is one letter, followed without a space by its content.

| Type | Meaning |
|---|---|
| `Mleft check move` | move; seconds left of who moved; checksum of the snapshot after the move |
| `Ctext` | chat |
| `R` | resigns |
| `T` | ran out of time |
| `K` | claims the victory: the other one ran out of time 20 s ago and is silent |
| `O` `Y` `N` | offers a draw, accepts, refuses |
| `G` | wants another game |

*check*: `h = 5381`, `h = h * 33 + c` for each character, in 16 bits; 1 if the result is 0.

## Delivery

Each player numbers its `D` from 1 in each match, and sends the next one only after `A` of the current one. Without `A` it repeats: over IRC after 5 s, three times, then each 15 s; in the local network each 1/3 s. The other one confirms repeated numbers without applying them again.

An observer does not confirm. If a number is missing, a move comes from the wrong side, or the checksum differs, it sends `HI W` and gets `S`.

## Observers

The player who invited (the host) answers `HI W` with `S`, counts the observers and tells the count with `N` when it changes. The count goes down when IRC tells that one left. Observers wait in the channel between games, and get `S` when the next one starts.

## Another computer in the same room

Nothing here is particular to the MSX: a program for another computer can enter the same rooms, with the same game id, rules, snapshot and checksum. Net Tic-Tac-Toe was ported to the ZX Spectrum Next (the port is not in this repository) and plays against an MSX.

The short way is to keep `net_room`, `net_irc`, `net_lan` and `net_unapi` as they are, and write only what is below them: the function that calls the UNAPI, for the few functions `net_unapi.c` uses. What was learned with the ESP8266 of the Next and its AT commands:

* **Broadcast.** Alternate each hello between 255.255.255.255 and the broadcast address of the subnet (`AT+CIPSTA?` gives the mask). With its own access point on, the module may send 255.255.255.255 only there.
* **Power saving.** Send `AT+SLEEP=0`: a radio that sleeps may miss broadcasts. The first version did neither of the two and did not find the MSX in the local network, although the internet worked. With both it did; which one was decisive is not known.
* **Address of who sends.** `AT+CIPDINFO=1`, and open UDP with the port of the room as local port and mode 2: `AT+CIPSTART="UDP","255.255.255.255",port,port,2`. Give address and port in each `AT+CIPSEND`.
* **Never wait.** Sending takes several answers of the module (`OK`, `>`, `SEND OK`). Go on with the game meanwhile, and keep what arrives in an interrupt.
* **Internet.** Plain TCP to port 6667 is enough: players with and without encryption meet in the same server.

## Changing it

A change in the moves or in the snapshot of a **game** needs another game id (`CHKR1` to `CHKR2`). A change in these messages needs another prefix.

# Datagrams of a real-time room

Version 1. Implemented by `network/net_party.c`. UDP in the local network, binary, numbers of 2 bytes with the low one first.

All the MSX open the same port: `45000 + (h & 3FFFh)`, with `h = 5381` and, for each character of the game id, `h = h * 33 + c` in 16 bits (upper and lower case are different). Answers go to the address and port that the datagram came from.

| Bytes | Content |
|---|---|
| 0-1 | `GP` |
| 2 | version, 1 |
| 3 | type |
| 4-5 | room: random, not 0. 0 in *ask* |
| 6-7 | key of the guest: random, not 0, chosen by it in each *join*. 0 in *ask* and *room* |
| 8 | number of the last *message* received from the other side |
| 9... | data |

| Type | From | Data |
|---|---|---|
| 1 ask | who lists, to all, each second | game (8) |
| 2 room | host, to who asked; and to all each 2 s in the lobby | game (8), status (3 lobby, 4 match), players, maximum, options (8), room (12), host (10) |
| 3 join | guest, each 0.5 s for up to 5 s | game (8), name (10) |
| 4 refuse | host | reason: 1 full, 2 started, 3 version |
| 5 players | host | revision, status, match, your place, maximum, places in use (bits), last message that is not for you, options (8), and a name (10) for each place |
| 6 alive | both, after 1 s without another datagram | status, match |
| 7 input | guest | number (2), match, up to 16 bytes |
| 8 state | host | number (2), match, places in use (bits), places lost (bits), up to 238 bytes |
| 9 message | both | number, place of the author, kind (0 chat, 1 game), 1 to 64 bytes (a game event may have 0) |
| 10 bye | both, 3 times | nothing |

* Texts have a fixed size and are filled with zeros. Bytes below 32 and 127 are shown as `?`.
* The header, *ask*, *room*, *join* and *refuse* are the same in every version, so that versions can tell each other apart.
* *Players* is the answer to *join*, and repeats when something changes, when a guest shows in *alive* that it has another status or match, and in place of *alive* in the lobby. Only a newer revision counts (`revision - last`, with sign, 8 bits).
* *Input* and *state* count only if the number is newer than the last one (16 bits, with sign) and the match is the current one.
* *Message*: one at a time for each peer, sent again each 12 frames until byte 8 of any datagram confirms it. The number goes from 1 and wraps at 256. A guest sends to the host. The host puts everything in one queue, gives it to its own game, and sends it to all the guests, the author too: that is the order for everybody. If the queue is full, the host does not confirm, and it comes again.
* A guest that is silent for 3 s in the match is lost. Any datagram with its key and its address brings it back. A *join* with its name from another key takes its place.
* 8 s without the host end the room for a guest.

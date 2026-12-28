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

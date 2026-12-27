#!/usr/bin/env python3
"""Net Tic-Tac-Toe on the PC, as text, to play against an MSX: alone, or with you at the keyboard.

It is the network code of the game itself, connected to the real network. Alone, it wins if it
can, blocks, or plays anywhere; it accepts draws and rematches.

Usage: PICOVERSE=<firmware clone> python3 opponent.py [--internet] [--me | --watch] [--room TABLE1]
  --internet  a room over IRC, encrypted; without it, the local network
  --me        you play: A1 to C3 (column and row)
  --watch     only watch the game of two others (internet)
Always: any text = chat, /draw, /yes, /no, /resign, /again, /drop (cut the connection, to test), /quit"""
import argparse
import queue
import random
import socket
import ssl
import sys
import threading
import time
from collections import deque

import base

LINES = [(0, 1, 2), (3, 4, 5), (6, 7, 8), (0, 3, 6), (1, 4, 7), (2, 5, 8), (0, 4, 8), (2, 4, 6)]
CELL = [c + r for r in "123" for c in "ABC"]
now = time.monotonic


def choose(board, side):
    for mark in ("XO"[side], "XO"[side ^ 1]):               # win, then block
        for line in LINES:
            s = "".join(board[i] for i in line)
            if s.count(mark) == 2 and "." in s:
                return line[s.index(".")]
    return random.choice([i for i in range(9) if board[i] == "."])


class Lan:
    def __init__(self, bind=None):
        self.s, self.port, self.bind, self.mine = None, 0, bind, deque(maxlen=8)
        self.quiet = 0.0

    def step(self, m):
        if (n := m.l.fw_porta()) and n != self.port:
            self.close()
            self.port, self.s = n, socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            self.s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            self.s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
            self.s.bind(("", n if self.bind is None else self.bind))
            self.s.setblocking(False)
            print(f"Local network, UDP port {n}.", flush=True)
        to, port, d = base.C.create_string_buffer(6), base.C.c_uint16(), base.C.create_string_buffer(256)
        while n := m.l.fw_saiu(to, base.C.byref(port), d):
            if not self.s or now() < self.quiet:
                continue
            if to.raw[:4] == b"\xff" * 4:
                self.mine.append(d.raw[:n])                 # the PC hears its own broadcasts
            try:
                self.s.sendto(d.raw[:n], (socket.inet_ntoa(to.raw[:4]), int.from_bytes(to.raw[4:], "little")))
            except OSError as e:
                print("Sending:", e, flush=True)
        while self.s:
            try:
                d, who = self.s.recvfrom(300)
            except OSError:
                break
            if d not in self.mine and len(d) <= 255 and now() >= self.quiet:
                m.l.fw_chegar(socket.inet_aton(who[0]) + who[1].to_bytes(2, "little"), d, len(d))

    def drop(self):
        self.quiet = now() + 15
        print("No network for 15 s.", flush=True)

    def close(self):
        if self.s:
            self.s.close()
            self.s = None


class Internet:
    """The TCP connection opened in the simulated module, taken to the real server."""
    def __init__(self, server):
        self.host = server.split("://")[-1].split(":")[0]
        self.s, self.id, self.next = None, 0, 0.0

    def step(self, m):
        t = m.l.fw_tcp()
        if self.s and t // 10 != self.id:
            self.send(m)
            self.close()
        try:
            if t % 10 == 4 and not self.s:
                self.id = t // 10
                port, options = divmod(m.l.fw_tcp_opcoes(), 100)
                print(f"Connecting to {self.host}:{port}{' with SSL' if options else ', NOT encrypted'}.", flush=True)
                s = socket.create_connection((self.host, port), 10)
                self.s = ssl.create_default_context().wrap_socket(s, server_hostname=self.host) if options else s
            if self.s:
                self.send(m)
                if now() >= self.next:                      # slower than the simulated module can take
                    self.next = now() + .02
                    self.s.settimeout(.001)
                    if not (d := self.s.recv(256)):
                        raise ConnectionError("closed by the server")
                    m.l.fw_tcp_chegar(d, len(d))
        except (TimeoutError, ssl.SSLWantReadError):
            if not self.s:
                self.lost(m, "no answer")
        except OSError as e:
            self.lost(m, e)

    def lost(self, m, why):
        print("Connection:", why, flush=True)
        self.close()
        m.l.fw_tcp_cair()

    def send(self, m):
        d = base.C.create_string_buffer(16384)
        if self.s and (n := m.l.fw_tcp_saiu(d)):
            self.s.settimeout(5)
            try:
                self.s.sendall(d.raw[:n])
            except OSError as e:
                self.lost(m, e)

    def drop(self):
        if self.s:
            self.s.shutdown(socket.SHUT_RDWR)

    def close(self):
        if self.s:
            self.s.close()
            self.s = None


class Player:
    def __init__(self, a, net):
        self.a, self.net = a, net
        self.m = base.Msx(random.randrange(200), random.randrange(1 << 16), False)
        self.real, self.sim, self.clock = now(), 0, self.m.l.fw_agora()
        self.status, self.think, self.greeted = "", None, False

    def join(self):
        m, a = self.m, self.a
        if not m.enter(link=base.IRC if a.internet else base.LAN, name=a.name, room=a.room, role=int(a.watch), server=a.server, first=2):
            raise SystemExit(m.status())

    def step(self):
        """Keep the simulated time equal to the real one, and move the network."""
        t = self.m.l.fw_agora()
        self.sim += (t - self.clock) & 0xFFFFFFFF
        self.clock = t
        if (left := int((now() - self.real) * 1e6) - self.sim) > 0:
            self.m.l.ht_step(min(left, 1000000))
        self.net.step(self.m)
        self.show()
        if not self.a.me and not self.a.watch:
            self.play()

    def board(self):
        b = self.m.board()
        print("      A B C\n" + "\n".join(f"    {r + 1} " + " ".join(b[r * 3:r * 3 + 3]) for r in range(3)), flush=True)

    def show(self):
        m = self.m
        log = m.log()
        m.clearlog()
        for l in log.splitlines():
            event, side, text = (l.split(" ", 2) + [""])[:3]
            who = m.name(int(side)) if side in "01" else ""
            if event == "START":
                print(f"NEW GAME: {m.name(0)} (X) x {m.name(1)} (O)", flush=True)
            elif event == "MOVE":
                print(f"{who} > {CELL[int(text[0])]}", flush=True)
            elif event == "CHAT":
                print(f"  {who}: {text}", flush=True)
            elif event == "OBSERVERS":
                print("Watching:", m.observers(), flush=True)
            else:
                print(f"{event} {who}", flush=True)
            if event in ("START", "SYNC", "MOVE"):
                self.board()
            if self.a.me or self.a.watch:
                continue
            if event == "START" and not self.greeted:
                self.greeted = True
                m.say("hello from the PC")
            elif event == "OFFER":
                m.answer(1)
            elif event == "REMATCH":
                m.rematch()
            elif event == "LEFT":
                self.greeted = False
        if m.status() != self.status:
            self.status = m.status()
            print(f"[{self.status}]", flush=True)

    def play(self):
        m = self.m
        if m.state() == base.ABANDONED:
            m.rematch()                                     # wait for somebody else
        if not m.myturn():
            self.think = None
        elif self.think is None:
            self.think = now() + self.a.think
        elif now() >= self.think:
            self.move(choose(m.board(), m.side()))
            self.think = None

    def move(self, cell):
        if self.m.move(str(cell)):
            print(f"{self.m.name(self.m.side())} > {CELL[cell]}", flush=True)
            self.board()
        else:
            print("Not now.", flush=True)

    def command(self, l):
        m = self.m
        if l == "/quit":
            raise KeyboardInterrupt
        if l == "/drop":
            self.net.drop()
        elif l.upper() in CELL and self.a.me:
            self.move(CELL.index(l.upper()))
        elif l.startswith("/"):
            f = {"/draw": m.offer, "/yes": lambda: m.answer(1), "/no": lambda: m.answer(0), "/resign": m.resign, "/again": m.rematch}.get(l)
            print("Ok." if f and f() else "Not now." if f else "/draw /yes /no /resign /again /drop /quit", flush=True)
        elif l and not m.say(l[:64].encode("ascii", "replace").decode()):
            print("Not now.", flush=True)

    def leave(self):
        self.m.leave()
        end = now() + 1.5                                   # the goodbye has to go out
        while now() < end:
            self.step_quiet()
            time.sleep(.005)
        self.net.close()

    def step_quiet(self):
        self.m.l.ht_step(5000)
        self.net.step(self.m)


def keyboard(q, end):
    for l in sys.stdin:
        q.put(l.strip())
    if end:
        q.put("/quit")


def options(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--internet", action="store_true")
    g = p.add_mutually_exclusive_group()
    g.add_argument("--me", action="store_true")
    g.add_argument("--watch", action="store_true")
    p.add_argument("--room", default="TABLE1")
    p.add_argument("--name", default="PC")
    p.add_argument("--server", default="irc.libera.chat")
    p.add_argument("--think", type=float, default=1.5, help="seconds before each move")
    a = p.parse_args(argv)
    if a.watch and not a.internet:
        p.error("--watch needs --internet")
    return a


def main():
    a = options()
    base.FLAGS.append("-DHOST_NETTAC")
    q = queue.Queue()
    try:
        x = Player(a, Internet(a.server) if a.internet else Lan())
        x.join()
        print(f"On the MSX: {'INTERNET' if a.internet else 'LOCAL NETWORK'}, room {a.room.upper()}. Ctrl+C leaves.", flush=True)
        threading.Thread(target=keyboard, args=(q, a.me), daemon=True).start()
        try:
            while x.m.state() not in (base.FAILED, base.DENIED):
                x.step()
                while not q.empty():
                    x.command(q.get())
                time.sleep(.004)
        except KeyboardInterrupt:
            print("\nLeaving.", flush=True)
        x.leave()
    finally:
        base.clean()


if __name__ == "__main__":
    main()

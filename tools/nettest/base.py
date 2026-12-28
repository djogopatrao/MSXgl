"""The network modules of MSXgl compiled for the PC, and a simulated IRC server and local network."""
import ctypes as C
import os
import random
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1] / "engine/src"
MODULES = [f"network/{m}.c" for m in ("net", "net_pico", "net_unapi", "net_irc", "net_lan", "net_room")] + ["game/turn_clock.c"]
OFF, CONNECTING, WAITING, STARTING, PLAYING, ENDED, ABANDONED, FULL, DENIED, FAILED = range(10)
LAN, IRC = 0, 1
_dir = Path(tempfile.mkdtemp(prefix="nettest_"))
_n = 0
HOST = "host.c"                                         # test_party.py: another program around other modules
FLAGS = []                                              # opponent.py: the rules of another game


def firmware():
    """Folder of the yamanooto-rede firmware: rede.h and esp.h."""
    p = os.environ.get("PICOVERSE")
    # The second place is the one of older clones
    places = [Path(p) / "2350/software" / d for d in ("yamanooto-rede/pico", "yamanooto/pico/yamanooto")] if p else []
    f = next((d for d in places if (d / "rede.h").exists()), None)
    if not f:
        raise SystemExit("Set PICOVERSE to a clone of the firmware:\n"
                         "  git clone -b yamanooto-rede https://github.com/djogopatrao/msx-picoverse-public.git")
    return f


def build():
    so = _dir / "net.so"
    if not so.exists():
        subprocess.run(["gcc", "-std=gnu17", "-O2", "-g", "-shared", "-fPIC", "-fvisibility=hidden", "-Wl,-Bsymbolic", "-fsanitize=bounds",
                        "-fsanitize-undefined-trap-on-error", "-Wall", "-Wno-pointer-sign", "-Wno-unused",
                        "-Wno-discarded-qualifiers", "-Wno-builtin-declaration-mismatch", "-funsigned-char", *FLAGS,
                        "-iquote", str(HERE), "-iquote", str(SRC), f"-I{firmware()}", str(HERE / "firmware.c"), str(HERE / HOST),
                        *(str(SRC / m) for m in MODULES), "-o", str(so)], check=True)
    return so


def clean():
    shutil.rmtree(_dir, ignore_errors=True)


def check(c, m):
    if not c:
        raise AssertionError(m)


class Msx:
    """One MSX: PicoVerse 2350 or UNAPI."""
    emulated = False
    texts = "name", "nick", "status", "board", "log"

    def __init__(self, i, seed, unapi):
        global _n
        _n += 1
        copy = _dir / f"msx{os.getpid()}_{_n}.so"         # one file each: separate variables
        shutil.copy(build(), copy)
        self.l = C.CDLL(str(copy))
        copy.unlink()
        for f in self.texts:
            getattr(self.l, "ht_" + f).restype = C.c_char_p
        self.ip, self.unapi, self.zero, self.on = bytes([10, 0, 0, i + 1]), unapi, None, True
        self.l.fw_ip(i + 1)
        if not self.emulated:
            check(self.l.ht_start(seed, unapi) == (2 if unapi else 1), "device not found")

    def __getattr__(self, name):
        def call(*a):
            r = getattr(self.l, "ht_" + name)(*(x.encode() if isinstance(x, str) else x for x in a))
            return r.decode("latin1") if isinstance(r, bytes) else r
        return call

    def enter(self, link=IRC, name="ANA", room="R1", role=0, server="irc.test.org", observers=1, clock=0, time=300, inc=5, first=0):
        return self.join(link, role, room, name, server, observers, clock, time, inc, first)

    def info(self):
        return f"[{self.state()} '{self.status()}' side {self.side()} turn {self.turn()} {self.board()} obs {self.observers()}]"


class World:
    """Time, local network and IRC server. Lines and packets are late, cut, lost, repeated and out of order."""
    def __init__(self, seed, kinds, loss=0.0, repeat=0.0, Msx=Msx, delay=(2, 30)):
        self.r = random.Random(seed)
        self.m = [Msx(i, self.r.randrange(1 << 16), k) for i, k in enumerate(kinds)]
        self.t, self.air, self.loss, self.repeat, self.cut, self.delay = 0, [], loss, repeat, False, delay
        self.con, self.queue, self.lines = {}, [], []
        self.lose = lambda who, line: False
        self.busy, self.join_error, self.silent = set(), None, False

    def step(self, ms=10):
        self.t += ms
        for m in self.m:
            if m.emulated:                      # The emulator moves its time
                self.udp_out(m)
                continue
            if not m.on:
                m.zero = None
                continue
            if m.zero is None:
                m.zero = (self.t - ms) * 1000 - m.l.fw_agora()
            if (left := self.t * 1000 - m.zero - m.l.fw_agora()) > 0:
                m.l.ht_step(int(left))
            self.udp_out(m)
        ready = sorted((p for p in self.air if p[0] <= self.t), key=lambda p: p[0])
        self.air = [p for p in self.air if p[0] > self.t]
        for _, m, to, port, d in ready:
            for o in self.m:
                if o is not m and o.on and to[:4] in (b"\xff" * 4, o.ip) and o.l.fw_porta() == int.from_bytes(to[4:], "little"):
                    o.l.fw_chegar(m.ip + port.to_bytes(2, "little"), d, len(d))
        self.irc()

    def udp_out(self, m):
        to, port, d = C.create_string_buffer(6), C.c_uint16(), C.create_string_buffer(256)
        while n := m.l.fw_saiu(to, C.byref(port), d):
            for _ in range(1 + (self.r.random() < self.repeat)):
                if self.r.random() >= self.loss and not self.cut:
                    self.air.append((self.t + self.r.uniform(*self.delay), m, to.raw, port.value, d.raw[:n]))

    # IRC server, as Libera does it

    def irc(self):
        for m in self.m:
            c, now = self.con.get(m), m.l.fw_tcp()
            if c and c.id != now // 10:
                self.drop(c, "Client Quit" if c.quit or b"QUIT" in self.tcp_out(m) else "Remote host closed the connection")
                c = None
            if not c and now % 10 == 4:
                c = self.con[m] = Connection(m, now // 10, self.t)
                self.send(c, ":irc.test.org NOTICE * :*** Checking Ident")
            if c and (d := self.tcp_out(m)) and not c.dead:
                c.up = max(c.up, self.t + self.r.uniform(20, 150))
                self.queue.append((c.up, c, d))
        now = [q for q in self.queue if q[0] <= self.t]
        self.queue = [q for q in self.queue if q[0] > self.t]
        for _, c, d in now:
            if self.con.get(c.m) is c:
                c.got += d
                while b"\r\n" in c.got and self.con.get(c.m) is c:
                    line, c.got = c.got.split(b"\r\n", 1)
                    check(len(line) <= 510, "line too long")
                    self.lines.append((c.nick, line.decode()))
                    if not self.silent:
                        self.line(c, line.decode())
        for c in list(self.con.values()):
            while c.down and c.down[0][0] <= self.t:
                d = c.down.pop(0)[1]
                if not c.dead:
                    c.m.l.fw_tcp_chegar(d, len(d))

    def tcp_out(self, m):
        d = C.create_string_buffer(16384)
        n = m.l.fw_tcp_saiu(d)
        return d.raw[:n]

    def send(self, c, line):
        d = line.encode() + b"\r\n"
        while d:
            k = self.r.randrange(1, 600)
            c.late = max(c.late, self.t + self.r.uniform(20, 150))
            c.down.append((c.late, d[:k]))
            d = d[k:]

    def find(self, nick):
        return next((c for c in self.con.values() if c.inside and c.nick.lower() == nick.lower()), None)

    def neighbors(self, c):
        return [o for o in self.con.values() if o is not c and o.channels & c.channels]

    def drop(self, c, why):
        if self.con.get(c.m) is c:
            for o in self.neighbors(c):
                self.send(o, f":{c.nick}!~msx@203.0.113.7 QUIT :{why}")
            del self.con[c.m]
            c.channels, c.inside = set(), False

    def fall(self, m, why="Ping timeout: 260 seconds"):
        """The connection falls: the server tells the others, and the module sees it closed."""
        self.drop(self.con[m], why)
        m.l.fw_tcp_cair()

    def line(self, c, text):
        cmd, _, rest = text.partition(" ")
        me = f":{c.nick}!~msx@203.0.113.7"
        num = lambda n, x: self.send(c, f":irc.test.org {n} {c.nick or '*'} {x}")
        if cmd == "NICK":
            check(re.fullmatch(r"[A-Za-z][A-Za-z0-9_-]{0,15}", rest), "nick " + rest)
            if self.find(rest) or rest in self.busy or "*" in self.busy:
                self.busy.discard("*")
                num(433, f"{rest} :Nickname is already in use.")
                return
            c.nick = rest
        elif cmd == "USER":
            c.user = True
        elif cmd == "PING":
            self.send(c, f":irc.test.org PONG irc.test.org {rest}")
        elif cmd == "QUIT":
            c.quit = True
            self.send(c, "ERROR :Closing Link: 203.0.113.7 (Client Quit)")
        elif cmd == "JOIN":
            if self.join_error:
                num(self.join_error, f"{rest} :Cannot join channel")
                return
            c.channels.add(rest)
            for o in [c, *self.neighbors(c)]:
                self.send(o, f"{me} JOIN {rest}")
            num(353, f"@ {rest} :" + " ".join(o.nick for o in self.con.values() if rest in o.channels))
            num(366, f"{rest} :End of /NAMES list.")
        elif cmd == "PRIVMSG":
            target, _, text = rest.partition(" :")
            if target[0] == "#":
                check(target in c.channels, "message from outside the channel")
                to = [o for o in self.con.values() if o is not c and target in o.channels]
            elif not (o := self.find(target)):
                num(401, f"{target} :No such nick/channel")
                return
            else:
                to = [o]
            for o in to:
                if not self.lose(o, text):
                    self.send(o, f"{me} PRIVMSG {target} :{text}")
        else:
            check(cmd == "PONG", "command " + text)
        if c.nick and c.user and not c.inside:
            c.inside = True
            num("001", f":Welcome to the Test Internet Relay Chat Network {c.nick}")
            num("005", "CHANTYPES=# EXCEPTS INVEX CHANMODES=eIbq,k,flj,CFLMPQRSTcgimnprstuz :are supported by this server")
            for i in range(40):
                num(372, ":- " + "Welcome to the test server, which speaks like the real ones. " * (i % 2 + 1))
            num(376, ":End of /MOTD command.")
            self.send(c, f":{c.nick} MODE {c.nick} :+iw")

    def until(self, cond, s, what):
        end = self.t + s * 1000
        while not cond():
            if self.t >= end:
                raise AssertionError(f"{what}: not in {s} s; " + " ".join(m.info() for m in self.m) + f" {self.lines[-6:]}")
            self.step()

    def wait(self, s):
        for _ in range(int(s * 100)):
            self.step()


class Connection:
    def __init__(self, m, id, t):
        self.m, self.id, self.nick, self.user, self.inside, self.quit, self.dead = m, id, None, False, False, False, False
        self.got, self.down, self.channels, self.up, self.late = b"", [], set(), t, t

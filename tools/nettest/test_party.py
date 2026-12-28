#!/usr/bin/env python3
"""network/net_party between simulated MSX, with the real code of the library and of the firmware.

Datagrams are lost, late, repeated and out of order, as each network of NETWORKS says.
Usage: PICOVERSE=<firmware clone> python3 test_party.py [--seeds 6] [--only NAME]"""
import argparse
import sys
from concurrent.futures import ProcessPoolExecutor
from multiprocessing import get_context

import base
from base import check

base.HOST = "party_host.c"
base.MODULES = [f"network/{m}.c" for m in ("net", "net_pico", "net_unapi", "net_party")]
base.FLAGS = ["-DNET_USE_PORT=1"]

OFF, BROWSING, JOINING, LOBBY, MATCH = range(5)
NONE, FULL, STARTED, VERSION, NO_ANSWER, FINISHED, HOST_LEFT, HOST_LOST = range(8)
# loss, repeated, delay in ms (a wide one also changes the order)
NETWORKS = {"good": (0, 0, (1, 4)), "lan": (.05, .05, (80, 120)), "mixed": (.05, .2, (0, 200)), "bad": (.25, .2, (2, 60))}


class Msx(base.Msx):
    texts = "name", "room", "log"

    def __init__(self, i, seed, unapi=1):
        super().__init__(i, seed, unapi)

    def info(self):
        return f"[{self.status()} slot {self.slot()} rooms {self.rooms()} states {self.states()} bad {self.bad()} {self.log()[-160:]!r}]"

    def events(self, *kinds):
        return [l for l in self.log().split("\n") if l.split(" ")[0] in kinds]


class World(base.World):
    def __init__(self, seed, net="good", n=3, kinds=None):
        loss, repeat, delay = NETWORKS[net]
        super().__init__(seed, kinds or (1,) * n, loss, repeat, Msx, delay)
        self.apart, self.seen = set(), []

    def udp_out(self, m):
        n = len(self.air)
        super().udp_out(m)
        self.seen += [p[4] for p in self.air[n:]]
        cut = {o.ip for o in self.apart}
        self.air = [p for p in self.air if p[1] not in self.apart and p[2][:4] not in cut]

    def restart(self, i):
        self.m[i] = Msx(i, self.r.randrange(1 << 16))
        return self.m[i]


NAMES = "ANA", "BIA", "CAIO", "DUDA"


def lobby(w, n=3, names=NAMES):
    h = w.m[0]
    for m, name in zip(w.m[:n], names):
        check(m.open("ADV1", name), "open")
    check(h.create("CASTLE", "3MIN...."), "create")
    for i, m in enumerate(w.m[1:n], 1):
        enter(w, m)
        w.until(lambda: h.playing(i), 5, "host sees the guest")
    w.until(lambda: all(m.playing(i) for m in w.m[:n] for i in range(n)), 10, "everybody sees everybody")
    check([m.slot() for m in w.m[:n]] == list(range(n)), "places")
    return w.m[:n]


def enter(w, m, status=LOBBY):
    for _ in range(4):                                   # On a bad network a request may go without answer
        w.until(lambda: m.rooms() > 0, 20, "room in the list")
        check(m.join(0), "join")
        w.until(lambda: m.status() != JOINING, 8, "answer")
        if m.status() != BROWSING:
            break
    w.until(lambda: m.status() == status, 10, "inside")


def flows(w, s=5):
    """The states and inputs arrive, and none is old or wrong. Out of order, those that a newer one passed do not count."""
    ms = [m for m in w.m if m.on and m.status() == MATCH and m not in w.apart]
    h = next(m for m in ms if m.slot() == 0)
    before, steps = {m: m.states() for m in ms}, h.step_number()
    w.wait(s)
    done = h.step_number() - steps
    check(done > s * 19, f"{done} steps")
    for m in ms:
        check(not m.bad(), "wrong data")
        if m is not h:
            got = m.states() - before[m]
            check(got >= done * (.35 if w.delay[0] == 0 else (1 - w.loss) * .6), f"{got} states of {done}")
            check(0 <= m.mine() - h.input(m.slot()) < 14, f"input of {m.slot()}: {m.mine()} {h.input(m.slot())}")


def started(w, ms):
    check(ms[0].begin(), "start")
    w.until(lambda: all(m.status() == MATCH for m in ms), 5, "start")


def same_talk(w, ms, count, s=30):
    talk = lambda m: m.events("CHAT", "GAME")
    w.until(lambda: all(len(talk(m)) >= count for m in ms), s, f"{count} messages")
    w.wait(1)
    for m in ms:
        check(talk(m) == talk(ms[0]) and len(talk(m)) == count, f"messages: {talk(m)} {talk(ms[0])}")


# Tests

def rooms(seed, net):
    w = World(seed, net, 4); a, b, c, d = w.m
    for m, n in zip(w.m, NAMES):
        m.open("OTHER" if m is d else "ADV1", n)
    w.wait(2); check(not c.rooms(), "room from nowhere")
    a.setname(""); check(not a.create("CASTLE", "3MIN...."), "host without a name"); a.setname("ANA")
    a.create("CASTLE", "3MIN...."); d.create("STRANGE", "........")
    w.until(lambda: c.rooms() == 1 and b.rooms() == 1, 20, "first room")
    check(c.room(0) == "CASTLE|ANA|1/3|0|3MIN....", c.room(0))
    b.create("TOWER", "5MIN....")
    w.until(lambda: c.rooms() == 2, 20, "second room")
    check({c.room(i).split("|")[0] for i in (0, 1)} == {"CASTLE", "TOWER"}, "names")
    c.clearlog(); a.leave()
    w.until(lambda: c.rooms() == 1, 20, "expired"); check(c.room(0).startswith("TOWER"), c.room(0)); check(c.events("ROOMS"), "event")
    b.on = False; w.until(lambda: c.rooms() == 0, 20, "expired")
    check(c.join(0) == 0, "joined nothing")


def match(seed, net):
    w = World(seed, net); a, b, c = ms = lobby(w)
    check([a.name(i) for i in range(3)] == [c.name(i) for i in range(3)] == list(NAMES[:3]), "names")
    started(w, ms)
    for m in ms:
        check(len(m.events("ENTERED")) == 1 and len(m.events("START")) == 1, "events " + m.log())
    flows(w)
    a.size(12); flows(w, 2); a.size(200)
    a.finish(); w.until(lambda: all(m.status() == LOBBY for m in ms), 5, "finished")
    check(all(m.events("ENDED") == [f"ENDED {FINISHED} "] for m in ms), "ended")
    started(w, ms); flows(w, 2)                          # Another one in the same room
    check(all(len(m.events("ENDED")) == 1 for m in ms), "ended again")


def talk(seed, net):
    w = World(seed, net); ms = lobby(w); n = 0
    for i in range(45):
        if i == 15:
            started(w, ms)
        m = w.r.choice(ms); text = f"{i} " + "x" * w.r.randrange(61)
        w.until(lambda: m.chat(text) if i % 3 else m.event(text), 20, "room in the queue")
        n += 1; w.wait(w.r.choice((0, 0, .05, .3)))
    same_talk(w, ms, n)
    for m in ms:                                          # Those of one player keep their order
        for s in range(3):
            mine = [int(l.split(" ")[2]) for l in m.events("CHAT", "GAME") if l.split(" ")[1] == str(s)]
            check(mine == sorted(mine), "order")
    flows(w, 2)


def full(seed, net):
    w = World(seed, net, 4); d = w.m[3]
    d.open("ADV1", "DUDA"); a, b, c = ms = lobby(w)
    w.until(lambda: d.rooms() and d.room(0).split("|")[2:4] == ["3/3", str(FULL)], 20, "full in the list")
    d.join(0); w.until(lambda: d.status() == BROWSING, 8, "refused")
    check(d.events("REFUSED")[0].split()[1] in (str(FULL), str(NO_ANSWER) if w.loss else ""), d.log())
    c.leave(); w.until(lambda: not a.playing(2) and not b.playing(2), 15, "left")
    d.clearlog(); enter(w, d); check(d.slot() == 2, "place"); w.until(lambda: b.playing(2) and b.name(2) == "DUDA", 10, "name")
    a.begin(); w.until(lambda: d.status() == MATCH, 5, "start")
    c.open("ADV1", "CAIO"); w.until(lambda: c.rooms() == 1 and c.room(0).split("|")[3] == str(STARTED), 20, "started in the list")
    c.clearlog(); c.join(0); w.until(lambda: c.status() == BROWSING, 8, "refused")
    check(c.events("REFUSED")[0].split()[1] in (str(STARTED), str(NO_ANSWER) if w.loss else ""), c.log())
    flows(w, 2)


def names(seed, net):
    w = World(seed, net); a, b, c = ms = lobby(w, names=("ANA", "ANA", "ANA"))
    check(len({c.name(i) for i in range(3)}) == 3, str([c.name(i) for i in range(3)]))
    started(w, ms); flows(w, 1)
    for i in (2, 1):                                      # Back with the same name after a restart: each one to its place
        w.m[i].on = False; w.until(lambda: a.lost(i), 6, "lost")
        m = w.restart(i); m.open("ADV1", "ANA"); enter(w, m, MATCH); check(m.slot() == i, "place")
    flows(w, 2)
    w = World(seed, net, 2); a, b = w.m                   # The longest name, repeated
    ms = lobby(w, 2, ("ABCDEFGHIJ",) * 2); check(b.name(1) == "ABCDEFGHI2", b.name(1))


def lost(seed, net):
    w = World(seed, net); a, b, c = ms = lobby(w); started(w, ms); flows(w, 1)
    a.chat("before"); same_talk(w, ms, 1)
    w.apart.add(c); w.until(lambda: a.lost(2) and b.lost(2), 6, "lost")
    check(a.events("LOST") == b.events("LOST") == ["LOST 2 "], "event")
    flows(w, 1)
    few = w.r.randrange(3)
    for i in range(few):
        b.chat(f"few {i}")
    w.wait(2); w.apart.clear()
    w.until(lambda: not a.lost(2) and not b.lost(2), 6, "back"); check(a.events("BACK") == ["BACK 2 "], "event")
    same_talk(w, ms, 1 + few); flows(w, 2)               # The queue kept them
    # Longer than the queue
    w.apart.add(c); w.until(lambda: a.lost(2), 6, "lost")
    for i in range(20):
        w.until(lambda: a.chat(f"many {i}"), 10, "queue")
    w.wait(1); w.apart.clear(); w.until(lambda: not a.lost(2) and c.status() == MATCH, 8, "back"); w.wait(3)
    n = len(c.events("CHAT")); b.chat("after"); w.until(lambda: len(c.events("CHAT")) == n + 1, 10, "chat after")
    check(c.events("CHAT")[-1] == "CHAT 1 after", "chat after"); flows(w, 2)
    # Restarted: the same place, by its name
    c.on = False; w.until(lambda: a.lost(2), 6, "lost"); c = w.restart(2); c.open("ADV1", "CAIO"); enter(w, c, MATCH)
    check(c.slot() == 2 and len(c.events("START")) == 1, "place"); flows(w, 2)
    c.leave(); w.until(lambda: not a.playing(2) and not b.playing(2), 8, "left")
    check(a.events("LEFT") + a.events("LOST")[2:], "event"); flows(w, 1)


def host(seed, net):
    for how in "leave", "off", "close":
        w = World(seed, net); a, b, c = ms = lobby(w); started(w, ms); flows(w, 1)
        if how == "off":
            a.on = False
        else:
            getattr(a, how)()
        w.until(lambda: b.status() == c.status() == BROWSING, 10, "over")
        for m in b, c:
            e = m.events("ENDED"); check(len(e) == 1 and int(e[0].split()[1]) in ((HOST_LOST,) if how == "off" else (HOST_LEFT, HOST_LOST) if w.loss else (HOST_LEFT,)), str(e))
        b.create("NEW", "........"); w.until(lambda: any(c.room(i).startswith("NEW") for i in range(c.rooms())), 20, "new room")
        while not c.room(0).startswith("NEW"):
            w.wait(.1)
        enter(w, c); b.begin(); w.until(lambda: c.status() == MATCH, 5, "start"); flows(w, 1)


def stall(seed, net):
    """The host reads a disk for 6 s: nobody is lost because of it."""
    w = World(seed, net); a, b, c = ms = lobby(w); started(w, ms); flows(w, 1)
    a.stall(6000000); w.wait(8); check(all(m.status() == MATCH and not m.events("LOST") for m in ms), "still there"); flows(w, 1)


def garbage(seed, net):
    """Anything can arrive: random bytes, and good datagrams with some of them changed or cut."""
    w = World(seed, net); a, b, c = ms = lobby(w); started(w, ms); w.wait(1); r = w.r
    port = a.l.fw_porta()
    for i in range(3000):
        d = bytearray(r.choice(w.seen[-400:]))
        if r.random() < .3:
            d = bytearray(b"GP\x01") + bytearray(r.randrange(256) for _ in range(r.randrange(250)))
        else:
            for _ in range(r.randrange(1, 4)):
                d[r.randrange(len(d))] = r.randrange(256)
            d = d[:r.randrange(len(d) + 1)] if r.random() < .3 else d
        o = r.choice(ms); who = r.choice([m for m in ms if m is not o])
        ip = who.ip if r.random() < .5 else bytes((10, 0, 0, 99))
        if d:
            o.l.fw_chegar(ip + port.to_bytes(2, "little"), bytes(d), len(d))
        if i % 3 == 0:
            w.step()
        for m in ms:
            check(m.status() in range(5) and (m.slot() in range(3) or m.status() < LOBBY), "state")
    w.wait(3)
    for m in ms:
        for i in range(3):
            check(len(m.name(i)) <= 10 and m.name(i).isprintable(), "name")


def pico(seed, net):
    w = World(seed, net, 2, (0, 1)); a, b = w.m
    check(not a.caps() & 0x10 and not a.open("ADV1", "ANA") and a.status() == OFF, "PicoVerse cannot")
    a.close(); a.leave(); w.wait(1); check(b.caps() & 0x10 and b.open("ADV1", "BIA"), "UNAPI can")


TESTS = {rooms: NETWORKS, match: NETWORKS, talk: NETWORKS, full: NETWORKS, names: NETWORKS, lost: NETWORKS, host: NETWORKS,
         stall: ("good", "lan"), garbage: ("good",), pico: ("good",)}


def run(t):
    f, seed, net = t
    try:
        f(seed, net)
        return True, ""
    except AssertionError as e:
        return False, f"{f.__name__} {seed} {net}: {e}"


def main():
    p = argparse.ArgumentParser(description=__doc__); p.add_argument("--seeds", type=int, default=6); p.add_argument("--only"); a = p.parse_args()
    base.build()
    t = [(f, s, n) for s in range(a.seeds) for f, nets in TESTS.items() for n in nets if a.only in (None, f.__name__)]
    with ProcessPoolExecutor(6, get_context("fork")) as ex:
        res = list(ex.map(run, t))
    base.clean()
    for ok, m in res:
        if not ok:
            print("FAIL", m[:900])
    print(f"{sum(o for o, _ in res)} of {len(res)} tests ok")
    sys.exit(not all(o for o, _ in res))


if __name__ == "__main__":
    main()

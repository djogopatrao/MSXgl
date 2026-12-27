#!/usr/bin/env python3
"""Rooms between simulated MSX, with the real code of the library and of the firmware.

Usage: PICOVERSE=<firmware clone> python3 test_rooms.py [--seeds 6] [--only NAME]"""
import argparse
import sys
from concurrent.futures import ProcessPoolExecutor
from multiprocessing import get_context

import base
from base import ABANDONED, DENIED, ENDED, FAILED, FULL, IRC, LAN, PLAYING, WAITING, World, check

PICO, UNAPI = 0, 1


def start(w, a, b, s=40):
    w.until(lambda: a.state() == b.state() == PLAYING and a.board() == b.board() == "=" and a.side() != b.side(), s, "game starting")


def turn(a, b):
    return (a, b) if a.myturn() else (b, a)


def move(w, a, b, m, s=60, also=()):
    w.until(lambda: a.myturn() != b.myturn(), s, "somebody's turn")
    x, y = turn(a, b)
    check(x.move(m), "move refused")
    board = x.board()
    w.until(lambda: all(o.board() == board for o in (y, *also)), s, f"move {m}")


def play(w, a, b, n, chat=True, also=(), s=60):
    for i in range(n):
        if chat and w.r.random() < .2:
            q, o = (a, b) if w.r.random() < .5 else (b, a)
            text = f"hi {w.t}, how: are you"
            if q.say(text):
                w.until(lambda: all(f"CHAT {q.side()} {text}\n" in o_.log() for o_ in (o, *also)), s, "chat")
                check(o.log().count(text) == 1, "chat repeated")
        move(w, a, b, str(w.r.randrange(9)), s, also)
    same(a, b)


def same(a, b):
    check("DESYNC" not in a.log() + b.log(), "different boards")


def finish(w, a, b, how, also=()):
    """End the game in one of the ways, and play again with the sides swapped."""
    w.until(lambda: a.myturn() != b.myturn(), 60, "turn")
    x, y = turn(a, b)
    if how == "win":
        want = 1 + x.side()
        x.move("W")
    elif how == "resign":
        want = 1 + y.side()
        check(x.resign(), "resign")
    elif how == "draw":
        want = 3
        x.offer(); w.until(lambda: "OFFER" in y.log(), 20, "offer"); check(y.answer(1), "answer")
    else:
        want = 3
        x.offer(); w.until(lambda: "OFFER" in y.log(), 20, "offer"); y.answer(0); w.until(lambda: "REFUSED" in x.log(), 20, "refusal")
        check(x.state() == y.state() == PLAYING, "refusal ended the game"); x.move("D")
    w.until(lambda: all(m.state() == ENDED and m.result() == want for m in (a, b, *also)), 60, "same result: " + how)
    sides = a.side(), b.side()
    check(a.rematch(), "rematch"); w.until(lambda: "REMATCH" in b.log(), 30, "rematch asked"); check(b.rematch(), "rematch")
    for m in (a, b, *also):
        m.clearlog()
    w.until(lambda: a.state() == b.state() == PLAYING, 30, "rematch")
    w.until(lambda: all(m.board() == "=" for m in also), 30, "rematch for observers")
    check((a.side(), b.side()) == sides[::-1], "sides did not change")


def duel(seed, ka, kb):
    w = World(seed, (ka, kb)); a, b = w.m
    p, s = (a, b) if seed % 2 else (b, a)
    p.enter(name="Joao 7", observers=0, clock=3, time=600, inc=7, first=seed // 2 % 2); w.wait(w.r.uniform(5, 9))
    check(p.state() == WAITING, "waiting: " + p.info())
    s.enter(name="Joao 7", observers=1, clock=0); start(w, a, b)
    check(p.name(p.side()) == s.name(p.side()) == "JOAO7" and p.side() == seed // 2 % 2, "names or side")
    check(s.clockmode() == 3 and s.clock(0) > 590 and not a.watchable() and not b.watchable(), "options of the first one")
    for how in "win", "resign", "draw", "refuse":
        play(w, a, b, 8); finish(w, a, b, how)
    for who, l in w.lines:
        check(not l.startswith("PRIVMSG #") or l.split(" :")[1] in ("MGL1 HI P",), "private game told to the channel: " + l)
    for m in a, b:
        check(m.encrypted() == (not m.unapi), "encryption")
    a.leave(); w.until(lambda: b.state() == ABANDONED, 10, "leaving"); w.wait(1)
    check(not a.l.fw_tcp(), "connection left open")
    b.rematch(); w.wait(2); a.enter(); start(w, a, b); play(w, a, b, 3)
    return "4 games"


def together(seed, ka, kb):
    w = World(seed, (ka, kb)); a, b = w.m
    a.enter(name="A", clock=1); w.wait(w.r.choice((0, 0, .1, .5, 1))); b.enter(name="B", clock=2); start(w, a, b, 60)
    check(a.clockmode() == b.clockmode(), "different options"); play(w, a, b, 5)
    return "both at the same time"


def third(seed, ka, kb):
    w = World(seed, (ka, kb, ka)); a, b, c = w.m
    a.enter(); b.enter(name="BIA"); start(w, a, b); c.enter(name="CAIO"); w.until(lambda: c.state() == FULL, 30, "full")
    play(w, a, b, 6); check(c.state() == FULL, "third")
    a.leave(); w.until(lambda: b.state() == ABANDONED, 20, "left"); b.rematch(); start(w, b, c); play(w, b, c, 5)
    return "waited and played"


def observers(seed, ka, kb):
    w = World(seed, (ka, kb, kb, ka, kb)); a, b, *o = w.m
    o[0].enter(role=1, name="OBS")                      # before the players
    w.wait(8); a.enter(clock=3); w.wait(w.r.uniform(0, 6)); b.enter(name="BIA", clock=3); start(w, a, b)
    w.until(lambda: o[0].state() == PLAYING and o[0].observers() == a.observers() == b.observers() == 1, 45, "first observer")
    play(w, a, b, 4, also=o[:1])
    o[1].enter(role=1, name="OBS"); w.wait(w.r.uniform(0, .5)); o[2].enter(role=1, name="LIA")
    w.until(lambda: all(m.observers() == 3 and m.state() == PLAYING for m in w.m), 40, "three observers")
    w.until(lambda: len({m.board() for m in w.m}) == 1, 10, "boards")
    check(o[1].name(0) == a.name(0) and o[1].name(1) == a.name(1) and a.watchable() and b.watchable(), "names")
    check(abs(o[1].clock(0) - a.clock(0)) < 4 and o[1].clockmode() == 3, f"clock of the observer {o[1].clock(0)} {a.clock(0)} {b.clock(0)} {o[1].clockmode()}")
    check(not o[1].say("hello") and not o[1].move("1") and not o[1].resign() and not o[1].rematch(), "observer took part")
    play(w, a, b, 8, also=o)
    finish(w, a, b, "win", o); play(w, a, b, 4, also=o); finish(w, a, b, "draw", o)
    # One leaves, one falls and comes back
    o[1].leave(); w.until(lambda: all(m.observers() == 2 for m in (a, b, o[0], o[2])), 20, "one left")
    w.fall(o[2]); w.until(lambda: a.observers() == b.observers() == 1, 20, "one fell")
    move(w, a, b, "5"); w.until(lambda: a.observers() == b.observers() == 2 and o[2].board() == a.board(), 90, "and came back")
    # A player falls: the observers keep the game
    w.fall(a); play(w, a, b, 4, False, (o[0], o[2]), 120)
    b.leave(); w.until(lambda: o[0].state() == WAITING and a.state() == ABANDONED, 20, "player left")
    a.rematch(); w.wait(2); b.enter(name="BIA"); start(w, a, b); play(w, a, b, 3)
    w.until(lambda: o[0].board() == a.board() and o[2].board() == b.board(), 60, "new game watched")
    return "3 observers"


def denied(seed, ka, kb):
    w = World(seed, (ka, kb, ka)); a, b, c = w.m
    a.enter(observers=0); w.wait(4); b.enter(observers=1, name="BIA"); start(w, a, b)
    c.enter(role=1, name="OBS"); w.until(lambda: c.state() == DENIED, 40, "denied"); play(w, a, b, 6)
    check(c.state() == DENIED and c.board() == "" and a.observers() == 0, "saw the game")
    return "not allowed"


def losses(seed, ka, kb):
    w = World(seed, (ka, kb, ka)); a, b, c = w.m
    w.lose = lambda to, x: x.split()[1] in ("D", "A", "OK", "OFFER", "S", "N") and w.r.random() < .25
    a.enter(); w.wait(3); b.enter(name="BIA"); start(w, a, b, 120); c.enter(role=1, name="OBS")
    for _ in range(12):
        move(w, a, b, str(w.r.randrange(9)), 200)
    w.lose = lambda to, x: False
    w.until(lambda: a.myturn() != b.myturn(), 90, "turn"); move(w, a, b, "3", 90)
    w.until(lambda: c.board() == a.board(), 90, "observer back in sync"); same(a, b)
    return "messages lost"


def answer_lost(seed, ka, kb):
    """The one who accepted falls before its answer arrives, for longer than the other one insists."""
    w = World(seed, (ka, kb)); a, b = w.m; a.enter(); w.wait(6); w.lose = lambda to, x: x.split()[1] == "OK"
    b.enter(name="BIA"); w.until(lambda: b.state() == PLAYING, 40, "accepted"); w.until(lambda: a.state() == WAITING, 60, "gave up"); check(b.state() == PLAYING, "one in the game")
    w.lose = lambda to, x: False
    w.fall(b); w.until(lambda: a.state() == b.state() == PLAYING and a.board() == b.board(), 90, "found each other"); play(w, a, b, 5)
    return "late answer"


def falls(seed, ka, kb):
    w = World(seed, (ka, kb)); a, b = w.m; a.enter(clock=1, time=3000); w.wait(w.r.uniform(0, 9)); b.enter(name="BIA"); start(w, a, b); play(w, a, b, 3)
    nick = a.nick()
    for i in range(4):
        w.fall(a); w.until(lambda: "LOST" in a.status() or "CONNECTION" in a.status(), 15, "fall"); w.until(lambda: "LOST" in b.log(), 15, "warning")
        x, y = turn(a, b)
        check(x.move("7"), "move without connection"); board = x.board()
        check(x.say("while offline"), "chat without connection")
        w.until(lambda: y.board() == board and "while offline" in y.log(), 90, "move of the fall"); a.clearlog(); b.clearlog()
        play(w, a, b, 2, s=90)
    check(a.nick() == nick, "another name")
    # The server holds the old name for a while
    w.busy = {nick}; w.fall(a); w.wait(35); check(a.nick() == nick, "changed its name"); w.busy = set(); play(w, a, b, 3, s=120)
    w.fall(a); w.fall(b); w.wait(2); play(w, a, b, 3, s=120)
    # A silent server, and no WiFi for 40 s
    w.con[a].dead = True; w.wait(200); play(w, a, b, 3, s=120)
    if not ka:
        w.fall(a); a.l.fw_wifi(0); w.wait(40); a.l.fw_wifi(1); play(w, a, b, 3, s=120)
    # It ends while one is away
    w.until(lambda: a.myturn() != b.myturn(), 90, "turn"); w.fall(a); b.resign()
    w.until(lambda: a.state() == ENDED and a.result() == b.result() == 1 + a.side(), 90, "result after the fall")
    w.wait(20); w.fall(a); w.wait(60); check(a.state() == b.state() == ENDED, "result forgotten")
    a.rematch(); b.rematch(); w.until(lambda: a.state() == b.state() == PLAYING, 60, "rematch"); play(w, a, b, 3)
    # The other one leaves meanwhile
    w.fall(a); b.leave(); w.wait(1); w.until(lambda: "LOST" in a.log() or "LEFT" in a.log(), 160, "the other one left") if a.move("1") or a.say("x") else None
    # Alone in the room
    w = World(seed, (ka, kb)); a, b = w.m; a.enter(); w.until(lambda: a.state() == WAITING, 30, "waiting"); w.fall(a); w.wait(1)
    b.enter(name="BIA"); start(w, a, b, 120); play(w, a, b, 2)
    return "connections lost"


def clocks(seed, ka, kb):
    w = World(seed, (ka, kb, kb)); a, b, c = w.m
    for mode, time, inc in (1, 20, 9), (2, 15, 9), (3, 20, 5):
        for m in w.m:
            m.leave(); m.clearlog()
        w.wait(3); a.enter(clock=mode, time=time, inc=inc); w.wait(5); b.enter(name="BIA"); c.enter(role=1, name="OBS"); start(w, a, b)
        w.until(lambda: c.state() == PLAYING, 40, "observer") if mode != 2 else None
        x, y = turn(a, b); t = w.t; left = x.clock(x.side()); w.wait(6); check(x.move("1"), "move"); w.wait(2)
        want = {1: left - 6, 2: time, 3: left - 1}[mode]
        check(abs(x.clock(x.side()) - want) <= 1 and x.clock(x.side()) == y.clock(x.side()), f"clock {mode}: {x.clock(x.side())} {y.clock(x.side())} {want}")
        w.until(lambda: a.state() == b.state() == ENDED, 40, "time is over")
        check(a.result() == b.result() == 1 + x.side() and "TIMEOUT" in a.log() and "TIMEOUT" in b.log(), "who lost")
    # The one who should lose has gone without a word
    for m in w.m:
        m.leave(); m.clearlog()
    w.wait(3); a.enter(clock=1, time=30); w.wait(5); b.enter(name="BIA"); start(w, a, b)
    x, y = turn(a, b); w.con[x].dead = True; x.on = False
    w.until(lambda: y.state() == ENDED, 70, "claim"); check(y.result() == 1 + y.side(), "claim")
    x.on = True; w.until(lambda: x.state() == ENDED, 400, "the other one learns"); check(x.result() == y.result(), "same result")
    return "3 types and claim"


def errors(seed, k):
    w = World(seed, (k, k)); a, b = w.m
    for s, ok in ("irc.a.org", 1), ("irc.a.org:7000", 1), ("irc://x:6667/", 1), ("ircs://x", 1), ("", 0), ("a b", 0), ("x:", 0), ("x:y", 0), ("http://x", 0), ("irc://", 0), ("x:66x", 0), ("a" * 47, 1), ("a" * 48, 0):
        check(a.server(s) == ok, f"address '{s}'")
    check(not a.enter(name="123") and not a.enter(room="--") and not a.enter(server="x y"), "bad options accepted")
    if k == UNAPI:
        check(not a.enter(server="ircs://irc.test.org") and "ENCRYPTION" in a.status(), "must not go without encryption: " + a.status())
    want = lambda **x: (a.leave(), w.wait(1), a.enter(**x), w.wait(6), a.l.fw_tcp_opcoes())[-1]
    check(want() == (669712 if k == PICO else 666700), f"default port {a.l.fw_tcp_opcoes()}"); check(want(server="irc://irc.test.org") == 666700, "plain")
    check(want(server="irc.test.org:7001") // 100 == 7001, "port"); a.leave(); w.wait(1)
    a.l.fw_tcp_modo(0, 1); a.enter(); w.until(lambda: "CONNECTION" in a.status() or "FOUND" in a.status(), 10, "no name"); a.l.fw_tcp_modo(1, 0); w.wait(20); check("NO CONN" in a.status(), "refused: " + a.status())
    a.l.fw_tcp_modo(0, 0); w.until(lambda: a.state() == WAITING, 90, "connecting later"); a.leave(); w.wait(1)
    w.silent = True; a.enter(); w.until(lambda: "ANSWER" in a.status(), 90, "silent server"); w.silent = False; a.leave(); w.wait(1)
    w.join_error = 477; a.enter(); w.until(lambda: a.state() == FAILED and "ACCOUNT" in a.status(), 40, "477"); w.join_error = 473
    a.enter(); w.until(lambda: a.state() == FAILED and a.status() == "SERVER ERROR 473", 40, "473"); w.join_error = None; check(not a.l.fw_tcp(), "left open")
    w.busy = {"*"}; a.enter(); w.until(lambda: a.state() == WAITING, 40, "name in use"); check(w.find(a.nick()), "wrong name")
    b.enter(name="BIA"); start(w, a, b); play(w, a, b, 4)
    # From the internet to the local network and back
    a.enter(LAN); w.wait(1); check(not a.l.fw_tcp() and a.l.fw_porta(), "network not changed"); a.enter(); w.wait(2); check(not a.l.fw_porta(), "port left open")
    if b.state() == ABANDONED:
        b.rematch()
    start(w, a, b); play(w, a, b, 3)
    return "addresses, refusals and names"


def garbage(seed, ka, kb):
    w = World(seed, (ka, kb, kb)); a, b, c = w.m; a.enter(); b.enter(name="BIA"); start(w, a, b); c.enter(role=1, name="OBS"); w.until(lambda: c.state() == PLAYING, 40, "observer")
    for _ in range(200):
        t = w.con[w.r.choice(w.m)]; de = w.r.choice([":Zed!z@z", ":" + "N" * 30 + "!z@z", ":irc.x", ":"]); to = w.r.choice([t.nick, "#test1-r1", "#other"])
        x = w.r.choice(["OFFER", "OFFER 1 2 3 4 5 6 7", "OK 12345678", "D", "D 1 2 3", "D 12345678 0 1 M1 1 3", "A", "A 1 1", "S", "S 1 2 3", "HI", "HI X", "BUSY", "N", "", " ", "D  0 1 MM"])
        w.send(t, w.r.choice([f"{de} PRIVMSG {to} :MGL1 {x}", f"{de} PRIVMSG {to} :\x01VERSION\x01", f"{de} PRIVMSG {to} :hello there", f"{de} PRIVMSG", de, "", ":", "PING", ":x 4", ":x 401",
                              f"{de} QUIT", f"{de} JOIN #test1-r1", f"{de} KICK #test1-r1 Nobody :x", f"{de} NOTICE {to} :x", "PING :" + "x" * 400,
                              ":" + "".join(chr(w.r.randrange(33, 126)) for _ in range(w.r.randrange(1, 1500)))]))
        w.wait(.05)
    check(a.state() == b.state() == PLAYING, "game over: " + a.info() + b.info()); play(w, a, b, 10)
    w.until(lambda: c.board() == a.board(), 60, "observer")
    return "garbage"


def lan(seed, ka, kb):
    bad = seed % 3
    w = World(seed, (ka, kb), loss=(0, .1, .3)[bad], repeat=.2); a, b = w.m
    a.enter(LAN, clock=1, time=3000); w.wait(w.r.uniform(0, 6)); b.enter(LAN, name="ANA"); start(w, a, b, 60)
    for how in "win", "resign", "draw", "refuse":
        play(w, a, b, 8); finish(w, a, b, how)
    # Cable cut for 15 s; then for longer than the link remembers
    w.cut = True; w.wait(15); check("LOST" in a.log() and "LOST" in b.log(), "nobody noticed"); x, y = turn(a, b); x.move("4"); w.cut = False
    w.until(lambda: y.board() == x.board(), 60, "back"); play(w, a, b, 3)
    a.leave(); w.until(lambda: b.state() == ABANDONED, 140, "leaving"); b.rematch(); w.wait(2); a.enter(LAN); start(w, a, b, 60); play(w, a, b, 3)
    return "local network"


def lan_third(seed, ka, kb):
    w = World(seed, (ka, kb, ka, kb)); a, b, c, d = w.m
    a.enter(LAN); b.enter(LAN, name="BIA"); start(w, a, b); c.enter(LAN, name="CAIO"); d.enter(LAN, name="DUDA", room="R2"); play(w, a, b, 10); w.wait(10)
    check(c.state() == d.state() == WAITING, "strangers: " + c.info() + d.info())
    a.leave(); w.until(lambda: b.state() == ABANDONED, 20, "left"); b.rematch(); start(w, b, c, 60); play(w, b, c, 4)
    # The MSX of one is switched off and on
    c.on = False; w.wait(20); check("LOST" in b.log(), "nobody noticed")
    return "third player and another room"


def run(t):
    name, args = t
    try:
        return True, f"{name} {args}: {globals()[name](*args)}"
    except AssertionError as e:
        return False, f"{name} {args}: {e}"


def main():
    p = argparse.ArgumentParser(description=__doc__); p.add_argument("--seeds", type=int, default=6); p.add_argument("--only"); a = p.parse_args()
    base.build()
    pairs = (PICO, PICO), (UNAPI, UNAPI), (PICO, UNAPI), (UNAPI, PICO)
    t = [(f, (s, *q)) for s in range(a.seeds) for q in pairs
         for f in ("duel", "together", "third", "observers", "denied", "losses", "answer_lost", "falls", "clocks", "garbage", "lan", "lan_third")]
    t += [("errors", (s, k)) for s in range(a.seeds) for k in (PICO, UNAPI)]
    t = [x for x in t if a.only in (None, x[0])]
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

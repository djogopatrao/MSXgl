#!/usr/bin/env python3
"""projects/netparty in 3 emulated MSX with MSX-DOS 2, and a fourth player on the PC.

Usage: PICOVERSE=<firmware clone> python3 test_netparty.py --bios ESP8266.rom --dos FOLDER [--only NAME,...] [--photos FOLDER]
Each test has its own 3 emulators, in real time; 2 tests at the same time."""
import argparse
import re
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import base
import test_openmsx as emu
import test_party as party
from base import check
from test_dos import SYSTEM, differences

OUT = base.HERE.parents[1] / "projects/netparty/out"
MSX1, MSX2, TR = "Gradiente_Expert_GPC-1:dos2:nextor_ram", "Philips_NMS_8245:dos2:msxdos2_ram", "Panasonic_FS-A1ST:dos2"
BROWSING, LOBBY, MATCH = 1, 3, 4
WALL_COLORS = 0x54, 0x32, 0x96, 0xE1


class Party:
    def __init__(self, args, name, machines, net):
        self.args, self.name = args, name
        self.map = {m[1]: int(m[0], 16) for m in re.findall(r"^ +([0-9A-F]{8}) +(_\w+)", (OUT / "netparty.map").read_text(), re.M)}
        self.w = emu.World([True] * len(machines))
        self.w.loss, self.w.repeat, self.w.delay = party.NETWORKS[net]
        self.apart = set()
        out = self.w.udp_out

        def udp_out(m):                                     # Without network for those in apart
            out(m)
            cut = {o.ip for o in self.apart}
            self.w.air = [p for p in self.w.air if p[1] not in self.apart and p[2][:4] not in cut]
        self.w.udp_out = udp_out
        self.m = list(self.w.m)
        self.folder = Path(tempfile.mkdtemp(prefix="party_", dir=base._dir))
        self.system = [None] * len(machines)
        a = argparse.Namespace(bios=args.bios, dos=args.dos, delay=1, program=args.empty, extra=OUT / "netparty.com", redirect="", rom="ROM_32K")
        try:
            with ThreadPoolExecutor(3) as ex:
                list(ex.map(lambda i: self.boot(i, machines[i], a), range(len(machines))))
        except BaseException:
            self.close()
            raise

    def boot(self, i, spec, a):
        m, folder = self.m[i], self.folder / str(i)
        folder.mkdir()
        # AUTOEXEC.BAT runs a program that ends at once: the system is seen before NETPARTY runs
        m.boot(self.w, *spec.split(":"), folder, a)
        m.spec = spec
        m.tcl("set throttle off")
        self.until(lambda: self.prompt(m), 25, "MSX-DOS")
        time.sleep(.5)
        self.prompt(m)
        self.system[i] = m.tcl(SYSTEM)
        m.tcl('type_via_keybuf "netparty\\r"')
        self.until(lambda: "YOUR NAME" in m.screen(), 25, "the program")
        m.tcl("set throttle on")

    def prompt(self, m):
        m.no_date()
        t = m.text().split("\n")[-1].strip()
        return t[:1] == "A" and t[-1:] == ">" and m.tcl("debug read memory 0xFCAF") in "01"

    def until(self, cond, s, what):
        end = time.time() + s
        while not cond():
            if time.time() > end:
                self.photo("failed")
                raise AssertionError(f"{what}: not in {s} s\n" + "\n---\n".join(
                    "\n".join(l for l in m.screen().split("\n") if l.strip()) + f"\n{m.text()[-200:]}" for m in self.m if m.p.poll() is None))
            time.sleep(.1)

    def photo(self, name):
        if self.args.photos:
            for i, m in enumerate(self.m):
                if m.p.poll() is None:
                    m.tcl(f'screenshot -raw "{self.args.photos.absolute()}/{self.name}_{name}_{i}.png"')

    def get(self, m, name, size=1, at=0):
        d = [int(x) for x in m.tcl(f"set r {{}}; for {{set i 0}} {{$i < {size}}} {{incr i}} {{ append r [debug read memory [expr {{{self.map['_' + name] + at} + $i}}]] {{ }} }}; set r").split()]
        return sum(v << 8 * i for i, v in enumerate(d))

    def status(self, m):
        return self.get(m, "g_Screen")                      # 0 rooms, 1 lobby, 2 match

    def lobby(self):
        host, *guests = self.m
        for m, name in zip(self.m, ("ANA", "BIA", "CAIO")):
            m.type(name + "\\r", .1)
        self.until(lambda: all("ROOMS OF THE LOCAL" in m.screen() for m in self.m), 15, "list of rooms")
        host.type("c", .3); host.type("castle\\r", .1)
        for i, m in enumerate(guests, 1):
            self.enter(m)
            self.until(lambda: all(n in host.screen() for n in ("ANA", "BIA", "CAIO")[:i + 1]), 8, "guest in the lobby of the host")
        self.until(lambda: all(n in m.screen() for m in self.m for n in ("ANA", "BIA", "CAIO")), 8, "everybody in the lobby")

    def enter(self, m, screen=1):
        for _ in range(3):
            self.until(lambda: "castle" in m.screen(), 15, "room in the list")
            m.type("\\r", .1)
            end = time.time() + 7
            while time.time() < end and self.status(m) != screen:
                time.sleep(.1)
            if self.status(m) == screen:
                return
        check(False, "did not enter")

    def start(self):
        self.m[0].type("\\r", .1)
        self.until(lambda: all(self.status(m) == 2 for m in self.m), 8, "start")

    def flows(self, s, ms=None):
        """Steps of the host, and states that arrived at the guests."""
        ms = ms or self.m
        now = lambda: [(self.get(m, "g_Steps", 2), self.get(m, "g_States", 2), float(m.tcl("machine_info time")), self.get(m, "g_Late", 2)) for m in ms]
        a = now(); time.sleep(s); b = now()
        text = []
        for i, (m, x, y) in enumerate(zip(ms, a, b)):
            t = y[2] - x[2]
            steps, states = (y[0] - x[0]) / t, (y[1] - x[1]) / t
            slowest = self.get(m, "g_Slowest")
            text.append(f"{m.spec.split(':')[0]} {steps:.1f} steps/s" + (f", {states:.1f} states/s" if i else "") + f", {(y[3] - x[3]) / t:.1f} late turns/s, slowest {slowest} frames")
            check(steps > (16 if "8245" in m.spec else 19), " ".join(text))      # 50 Hz: 16.7
            if i:
                check(states > 16 * (1 - self.w.loss) * .6, " ".join(text))
        return "; ".join(text)

    def talk(self, count):
        """The same messages, in the same order."""
        self.until(lambda: all(self.get(m, "g_LogCount") == count for m in self.m), 25, f"{count} messages, {[self.get(m, 'g_LogCount') for m in self.m]}")
        check(len({self.get(m, "g_LogSum") for m in self.m}) == 1, "order of the messages")

    def leave(self, how):
        """To MSX-DOS, and the system as before."""
        for m, key in zip(self.m, how):
            if key == "stop":
                m.tcl("keymatrixdown 6 2; after time .1 {keymatrixdown 7 16}; after time .4 {keymatrixup 7 16; keymatrixup 6 2}")
            elif key == "c":
                m.tcl('type_via_keybuf "\\x03"')
            elif key == "esc":
                m.tcl('type_via_keybuf "\\x1b"')
        for i, (m, key) in enumerate(zip(self.m, how)):
            if not key:
                continue
            self.until(lambda: self.prompt(m), 15, "back to MSX-DOS")
            time.sleep(.5); self.prompt(m)
            after = m.tcl(SYSTEM)
            check(after == self.system[i], f"system of {m.spec} changed\n" + differences(self.system[i], after))
            m.tcl('type_via_keybuf "dir /w\\r"')
        for m, key in zip(self.m, how):
            if key:
                self.until(lambda: "free" in m.text().split("dir /w")[-1].lower(), 15, "DIR")
        self.photo("dos")

    def close(self):
        for m in self.m:
            if "p" in m.__dict__:
                m.p.terminate()


# Tests

def video(s, spec):
    """The mode of each machine: registers, colors of the tiles and sprites."""
    m = s.m[0]
    regs = [int(m.tcl(f"debug read {{VDP regs}} {i}")) for i in range(8)]
    vram = lambda a, n=1: [int(m.tcl(f"debug read VRAM {a + i}")) for i in range(n)]
    s.start_alone()
    s.until(lambda: vram(0x2000 + (16 if spec == MSX1 else 16 * 64)) == [WALL_COLORS[s.get(m, "g_State", 1, 4)]], 3, "color of the wall")
    if spec == MSX1:
        check(regs[0] & 0x0E == 0 and regs[2:7] == [6, 0x80, 0, 0x36, 7], f"SCREEN 1: {regs}")
        attributes, colors = 0x1B00, None
    else:
        check(regs[0] & 0x0E == 4 and regs[2:7] == [6, 0x9F, 0, 0x3F, 7], f"SCREEN 4: {regs}")
        attributes, colors = 0x1E00, vram(0x1C00, 16)
        check(colors == [9] * 16, f"colors of the sprite {colors}")
        check(set(vram(0x2000 + 16 * 64, 64)) <= set(WALL_COLORS), "colors of the wall")
    m.tcl("keymatrixdown 8 0x80"); time.sleep(1.2); m.tcl("keymatrixup 8 0x80")
    y, x, pattern, color = vram(attributes, 4)
    check(x > 60 and y == 63 and color & 15 == 9, f"sprite: {y, x, pattern, color}")
    check(vram(attributes + 4)[0] in (213,), "other sprites hidden")
    before = s.get(m, "g_MusicFrames", 2); time.sleep(2)
    check(80 <= s.get(m, "g_MusicFrames", 2) - before <= 130, "music at 50 Hz")
    check(any(int(m.tcl(f"debug read {{PSG regs}} {r}")) for r in (8, 9, 10)), "music")
    s.photo("match")
    text = s.flows(3)
    m.tcl('type_via_keybuf "\\x1b"'); s.until(lambda: s.status(m) == 0, 5, "list")
    s.leave(["esc"])
    return text


def play(s):
    w = s.w
    s.lobby(); s.photo("lobby")
    # A fourth one, on the PC
    d = party.Msx(3, 77)
    with w.lock:
        check(d.open("PARTY1", "DUDA"), "open")
        w.m.append(d)
    s.until(lambda: d.rooms() and d.room(0).startswith("castle|ANA|3/3|1"), 10, "full in the list")
    with w.lock:
        d.join(0)
    s.until(lambda: d.status() == BROWSING, 8, "refused"); check(d.events("REFUSED")[0].split()[1] in "14", d.log())
    s.m[1].type("hello from the lobby\\r"); s.talk(1)
    s.start()
    s.until(lambda: d.rooms() and d.room(0).split("|")[3] == "2", 12, "started in the list")
    text = s.flows(5)
    # All of them write at the same time, and move
    for m in s.m:
        m.tcl("keymatrixdown 8 0x40")
    for i in range(3):
        for j, m in enumerate(s.m):
            m.type(f"message {i} of {j}, to all", 0)
        for m in s.m:
            m.type(" with 64 characters: 0123456789012345\\r", 0)
        time.sleep(1)
    for m in s.m:
        m.tcl("keymatrixup 8 0x40")
    s.talk(10); s.photo("match")
    time.sleep(1)
    check(len({s.get(m, "g_State", 6, 5) for m in s.m}) == 1 and s.get(s.m[0], "g_State", 1, 6) > 64, "positions")
    text += "; " + s.flows(3)
    s.m[0].tcl('type_via_keybuf "\\x1b"')
    s.until(lambda: all("THE HOST LEFT" in m.screen() for m in s.m[1:]), 5, "the host left")
    s.leave(["esc", "c", "stop"])
    return text


def lost(s):
    host, b, c = s.m
    s.lobby(); s.start()
    text = s.flows(4)
    s.apart.add(c)
    s.until(lambda: "CAIO: LOST" in host.screen() and "CAIO: LOST" in b.screen(), 7, "lost")
    b.type("while you were out\\r"); time.sleep(.5)
    s.apart.clear()
    s.until(lambda: "CAIO: BACK" in host.screen() and "CAIO: BACK" in b.screen(), 5, "back")
    s.talk(1); s.flows(3)
    # Ctrl+STOP in the middle of the match, and again into the same place
    c.tcl("keymatrixdown 6 2; after time .1 {keymatrixdown 7 16}; after time .4 {keymatrixup 7 16; keymatrixup 6 2}")
    s.until(lambda: s.prompt(c), 10, "MSX-DOS"); time.sleep(.5)
    check((now := c.tcl(SYSTEM)) == s.system[2], "system changed\n" + differences(s.system[2], now))
    s.until(lambda: "CAIO: LEFT" in b.screen(), 5, "left")
    s.flows(2, [host, b])
    # The host disappears
    s.apart.add(host)
    s.until(lambda: "THE HOST WAS LOST" in b.screen(), 11, "host lost")
    s.leave(["c", "esc", None])
    return text


def alone(self):
    m = self.m[0]
    m.type("ana\\r", .1); self.until(lambda: "ROOMS OF THE LOCAL" in m.screen(), 12, "list")
    m.type("c", .3); m.type("castle\\r", .1); self.until(lambda: self.status(m) == 1, 5, "lobby")
    m.type("\\r", .1); self.until(lambda: self.status(m) == 2, 5, "match")


Party.start_alone = alone
TESTS = {
    "video1": (video, [MSX1], "good", MSX1), "video2": (video, [MSX2], "good", MSX2),
    "play1": (play, [MSX1, MSX2, TR], "lan"), "play2": (play, [MSX2, MSX1, MSX1], "good"),
    "lost1": (lost, [MSX1, MSX2, MSX1], "lan"), "lost2": (lost, [MSX2, MSX1, TR], "mixed"),
}


def run(name, args):
    f, machines, net, *more = TESTS[name]
    s = None
    try:
        s = Party(args, name, machines, net)
        return True, f"{name}: {f(s, *more)}"
    except (AssertionError, ValueError, IndexError) as e:
        return False, f"{name}: {e}"
    finally:
        if s:
            s.close()


def main():
    p = argparse.ArgumentParser(description=__doc__); p.add_argument("--bios", type=Path, required=True); p.add_argument("--dos", type=Path, required=True)
    p.add_argument("--only"); p.add_argument("--photos", type=Path); a = p.parse_args()
    base.build()
    # AUTOEXEC.BAT runs a program that only has RET
    a.empty = Path(tempfile.mkdtemp(prefix="com_", dir=base._dir)) / "empty.com"
    a.empty.write_bytes(b"\xc9")
    names = a.only.split(",") if a.only else TESTS
    good = []
    with ThreadPoolExecutor(2) as ex:
        for ok, text in ex.map(lambda n: run(n, a), names):
            good.append(ok)
            print("ok  " if ok else "FAIL", text[:3500], flush=True)
    base.clean()
    print(f"{sum(good)} of {len(good)} tests ok")
    sys.exit(not all(good))


if __name__ == "__main__":
    main()

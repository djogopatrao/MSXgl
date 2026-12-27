#!/usr/bin/env python3
"""Net Tic-Tac-Toe in emulated MSX, with typed keys and the screen read from the VRAM.

The I/O of the network is served by this program: ports 5Ch-5Dh by the code of the firmware
(PicoVerse 2350), or ports 06h-07h of the SM-X BIOS by a simulated WiFi module (UNAPI).

Usage: PICOVERSE=<firmware clone> python3 test_openmsx.py --bios ESP8266.rom --dos FOLDER
           [--only internet|lan|alone] [--rom TARGET] [--photos FOLDER] MACHINE:KIND ...
KIND: pico (.rom), unapi (.rom, UNAPI in another slot), dos1 or dos2 (.com), none (.rom, no network).
ESP8266.rom: MSX-SM/WiFi in github.com/ducasp/MSX-Development. FOLDER: MSXDOS.SYS, COMMAND.COM,
MSXDOS2.SYS and COMMAND2.COM, as in tools/build/DOS. Build projects/nettac first."""
import argparse
import ctypes
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

import base
from base import check

OUT = base.HERE.parents[1] / "projects/nettac/out"
ROMS = {"ROM_32K": ("rom", "0x4000"), "ROM_KONAMI_SCC": ("konami", "KonamiSCC"), "ROM_YAMANOOTO": ("yama", "Yamanooto")}
TCL = r'''
set s [socket 127.0.0.1 @PORT@]
fconfigure $s -translation binary -buffering none
proc ask {l} { puts -nonewline $::s "$l\n"; gets $::s r; return $r }
@IO@
proc order {} {
    set l [ask "o 0 [machine_info time]"]
    if {$l ne ""} { if {[catch $l r]} { set r "error $r" }; ask "a 0 0 [string map {"\n" " "} $r]" }
    after time 0.05 order
}
proc screen {} { binary scan [debug read_block VRAM 0x1800 768] H* h; return $h }
proc w {a} { expr {[debug read memory $a] + 256 * [debug read memory [expr {$a + 1}]]} }
set renderer SDLGL-PP
after time 1 order
'''
SYSTEM = "list [w 0xF349] [w 0xFC4A] [w 0xFD9F] [w 0xFDA1]"      # HIMSAV, HIMEM and the hook H.TIMI


class Module:
    """The WiFi module of the SM-X: port 6 = command of the UART, data; port 7 = request, state."""
    def __init__(self, lib):
        self.l, self.request, self.answer = lib, b"", bytearray()
        lib.fw_pedir(b"", 0, None)

    def read(self, data):
        if not data:
            return 1 if self.answer else 0
        return self.answer.pop(0) if self.answer else 0xFF

    def write(self, data, v):
        if not data:
            if v == 20:
                self.answer.clear()
                self.request = b""
            return
        self.request += bytes([v])
        p = self.request
        if p[0] > 29 and p[0] != 206:                       # letters, during the boot: no answer
            self.request = b""
        elif len(p) >= 3 and len(p) == 3 + p[1] * 256 + p[2]:
            r = ctypes.create_string_buffer(700)
            n = self.l.fw_pedir(p, len(p), r)
            self.answer += r.raw[:n]
            self.request = b""


class Emulated(base.Msx):
    emulated = True

    def boot(self, w, machine, kind, folder, args):
        self.w, self.kind, self.time = w, kind, 0.0
        self.orders, self.answers = [], []
        self.pico = kind == "pico"
        self.module = None if self.pico or kind == "none" else Module(self.l)
        server = socket.create_server(("127.0.0.1", 0))
        d = folder / kind
        (d / "home").mkdir(parents=True)
        point = lambda a, reg, q, cond="": f'debug set_bp {a} {{{cond}}} {{ {reg} [ask "r {q} [machine_info time]"] }}\n'
        io = ""
        rom = OUT / ROMS[args.rom][0] / "nettac.rom"
        after = lambda data, at, *codes: [at + i + 2 for i in range(len(data) - 1) if data[i:i + 2] in codes]
        if self.pico:
            for q, code in enumerate((b"\xdb\x5c", b"\xdb\x5d")):
                io += "".join(point(a, "reg A", q, "[pc_in_slot 1]") for a in after(rom.read_bytes()[:0x8000], 0x4000, code))
            ports = 0x5C, 0x5D
        elif self.module:
            data, slot = args.bios.read_bytes(), 2 if kind == "unapi" else 1
            cond = f"[pc_in_slot {slot}]"
            io += "".join(point(a, "reg A", 0, cond) for a in after(data, 0x4000, b"\xdb\x07"))
            io += "".join(point(a, "reg A", 1, cond) for a in after(data, 0x4000, b"\xdb\x06"))
            io += "".join(point(a, "debug write memory [expr {[reg HL] - 1}]", 1, cond) for a in after(data, 0x4000, b"\xed\xa2"))
            ports = 6, 7
        else:
            ports = ()
        for q, port in enumerate(ports):
            io += f'debug set_watchpoint write_io {port} {{}} {{ ask "w {q} [machine_info time] $::wp_last_value" }}\n'
        if kind.startswith("dos"):
            (d / "disk").mkdir()
            for a in ("MSXDOS.SYS", "COMMAND.COM") if kind == "dos1" else ("MSXDOS2.SYS", "COMMAND2.COM"):
                shutil.copy(args.dos / a, d / "disk")
            shutil.copy(OUT / "dos/nettac.com", d / "disk/NETTAC.COM")
            (d / "disk/AUTOEXEC.BAT").write_text("NETTAC\r\n")
            media = ["-carta", str(args.bios), "-romtype", "0x4000", "-diska", str(d / "disk")]
        else:
            media = ["-carta", str(rom), "-romtype", "Yamanooto" if self.pico else ROMS[args.rom][1]]   # as the firmware maps it
            if kind == "unapi":
                media += ["-cartb", str(args.bios), "-romtype", "0x4000"]
        (d / "r.tcl").write_text(TCL.replace("@IO@", io).replace("@PORT@", str(server.getsockname()[1])))
        env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", OPENMSX_HOME=str(d / "home"))
        env.setdefault("OPENMSX_USER_DATA", str(Path.home() / ".openMSX/share"))
        self.p = subprocess.Popen(["openmsx", "-machine", machine, *media, "-script", str(d / "r.tcl")], env=env,
                                  stdout=open(d / "log", "w"), stderr=subprocess.STDOUT)
        server.settimeout(20)
        self.c, _ = server.accept()
        server.close()
        threading.Thread(target=self.serve, daemon=True).start()

    def serve(self):
        for line in self.c.makefile("rb"):
            q, data, t, *v = line.decode("latin1").rstrip("\n").split(" ", 3)
            r = ""
            if q == "a":
                self.answers.append(v[0])
            else:
                with self.w.lock:
                    us, self.time = int((float(t) - self.time) * 1e6), float(t)
                    self.l.fw_passo(max(us, 40) + 39)
                    if q == "o":
                        r = self.orders.pop(0) if self.orders else ""
                    elif self.pico:
                        r = str(self.l.fw_ler(int(data))) if q == "r" else self.l.fw_escrever(int(data), int(v[0])) and "" or ""
                    else:
                        r = str(self.module.read(int(data))) if q == "r" else self.module.write(int(data), int(v[0])) or ""
            try:
                self.c.sendall((r + "\n").encode())
            except OSError:
                return

    def tcl(self, cmd):
        n = len(self.answers)
        self.orders.append(cmd)
        end = time.time() + 30
        while len(self.answers) == n:
            check(time.time() < end, f"{self.kind} stopped answering")
            time.sleep(.01)
        return self.answers[n]

    def screen(self):
        d = bytes.fromhex(self.tcl("screen"))
        text = "".join(chr(c) if 32 <= c < 127 else "~" if c >= 0xC0 else " " for c in d)
        return "\n".join(text[i:i + 32] for i in range(0, 768, 32))

    def cells(self):
        d = bytes.fromhex(self.tcl("screen"))
        names = {0xC0: "X", 0xC8: "O"}
        return "".join(names.get(d[(6 + 4 * (i // 3)) * 32 + 1 + 4 * (i % 3)], ".") for i in range(9))

    def type(self, t, wait=.35):
        """Goes to the keyboard buffer of the BIOS, up to 39 at once."""
        self.tcl('type_via_keybuf "' + t + '"')
        time.sleep(wait + len(t.replace("\\x", "")) / 40)      # the game reads one key each frame

    def menu(self, downs, wait=.6):
        for _ in range(downs):
            self.type("\\x1f", .12)
        self.type("\\r", wait)

    def play(self, cell):
        """From wherever the cursor is to the first cell, and from there to the one wanted."""
        self.type("\\x1e\\x1e\\x1d\\x1d" + "\\x1f" * (cell // 3) + "\\x1c" * (cell % 3), .3)
        self.type(" ", .3)


class World(base.World):
    """In real time, in its own thread."""
    def __init__(self, kinds):
        self.lock = threading.RLock()
        super().__init__(1, kinds, Msx=Emulated)
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        last = time.time()
        while True:
            time.sleep(.01)
            with self.lock:
                now = time.time()
                self.step((now - last) * 1000)
                last = now


class Session:
    def __init__(self, args, machines):
        self.args, self.done = args, []
        self.folder = Path(tempfile.mkdtemp(prefix="nettac_", dir=base._dir))
        self.w = World([not k.endswith("pico") for k in machines])
        for m, spec in zip(self.w.m, machines):
            m.boot(self.w, *spec.split(":"), self.folder, args)
        self.m = self.w.m

    def until(self, cond, s, what):
        end = time.time() + s
        while not cond():
            if time.time() > end:
                self.photo("failure")
                raise AssertionError(f"{what}; done: {', '.join(self.done)}\n" + "\n".join(f"--- {m.kind}\n{m.screen()}" for m in self.m))
            time.sleep(.2)
        self.done.append(what)

    def photo(self, name):
        if self.args.photos:
            self.args.photos.mkdir(parents=True, exist_ok=True)
            for m in self.m:
                m.tcl(f'screenshot -raw "{(self.args.photos / f"{name}_{m.kind}.png").resolve()}"')

    def names(self, *names):
        self.until(lambda: all("YOUR NAME:" in m.screen() for m in self.m), 90, "all on")
        self.system = [m.tcl(SYSTEM) for m in self.m]
        for m, n in zip(self.m, names):
            m.type(n + "\\r", .6)
        self.until(lambda: all("MAIN MENU" in m.screen() for m in self.m), 10, "main menu")

    def turn(self, a, b):
        self.until(lambda: ("YOUR MOVE" in a.screen()) != ("YOUR MOVE" in b.screen()), 30, "turn")
        return (a, b) if "YOUR MOVE" in a.screen() else (b, a)

    def move(self, a, b, cell, also=()):
        x, y = self.turn(a, b)
        before = x.cells()
        x.play(cell)
        self.until(lambda: x.cells() != before and all(m.cells() == x.cells() for m in (y, *also)), 45, f"move {cell}")

    def close(self):
        for m in self.m:
            m.p.terminate()
        for m in self.m:
            m.p.wait(10)


def local(s, m):
    """Network page, computer and two players on the same MSX."""
    net = m.kind != "none"
    m.menu(4, 2); s.until(lambda: ("CONNECTED" if net else "DEVICE: NONE") in m.screen(), 15, "network page"); s.photo("1_network")
    if m.kind in ("unapi", "dos1", "dos2"):
        check("10.0.0." in m.screen(), "no IP address: " + m.screen())
    m.type("\\r"); m.type("a b\\r", .5); check("INVALID ADDRESS" in m.screen(), "bad server accepted\n" + m.screen())
    m.type("\\r"); m.type("\\x08" * 30); m.type("irc://irc.test.org\\r", .5); check("irc://irc.tes" in m.screen(), "server\n" + m.screen())
    m.type("\\x1b", .5); check("MAIN MENU" in m.screen(), "ESC\n" + m.screen())
    m.menu(0); s.photo("2_new_game"); m.menu(0, 1); s.photo("3_computer")
    for _ in range(9):
        t = m.screen()
        if "WINS" in t or "DRAW" in t:
            break
        n = m.cells().count(".")
        m.play(m.cells().index("."))
        s.until(lambda: "WINS" in m.screen() or "IT IS A DRAW" in m.screen() or (m.cells().count(".") < n and "COMPUTER TO" not in m.screen()), 30, "computer")
    check("WINS" in m.screen() or "DRAW" in m.screen(), "no end\n" + m.screen())
    m.type("\\t", 2); check(m.cells().count(".") >= 8, "again\n" + m.screen())
    m.type("\\x1b", .6); s.photo("4_menu"); m.menu(4, 1); check("MAIN MENU" in m.screen(), "leave\n" + m.screen())
    # Clock for each move: 5 s
    m.menu(2); m.type("\\x1c\\x1c"); m.type("\\x1f"); m.type("\\x1d\\x1d\\x1d\\x1d\\x1d\\x1d"); check("5 SEC" in m.screen(), "clock\n" + m.screen()); m.type("\\x1b")
    m.menu(0); m.menu(2); m.type("BETO\\r", 1); m.play(4); check(m.cells()[4] == "X" and "00:0" in m.screen(), "two players\n" + m.screen())
    s.until(lambda: "RAN OUT OF" in m.screen() and "WINS" in m.screen(), 10, "time over"); s.photo("5_time")
    m.type("\\x1b", .6); m.menu(4, 1); m.menu(2); m.type("\\x1d\\x1d"); m.type("\\x1b")


def enter(m, page, room, setup=None):
    """page: 4 = local network, 5 = internet, of the page NEW GAME, counting items."""
    m.menu(0); m.menu(page); m.type("\\x1f"); m.type("\\r"); m.type("\\x08" * 13); m.type(room + "\\r")
    if setup:
        setup()
    m.type("\\x1e" * 4); m.type("\\r", .5)


def internet(s, a, b, c=None):
    # The first one: chess clock of 2 min + 5 s
    a.menu(2); a.type("\\x1d"); a.type("\\x1f"); a.type("\\x1d\\x1d\\x1d"); check("2 MIN" in a.screen() and "CHESS" in a.screen(), "clock\n" + a.screen()); s.photo("6_clock"); a.type("\\x1b")
    enter(a, 4, "sala9"); s.until(lambda: "WAITING FOR THE OTHER" in a.screen(), 40, "waiting"); s.photo("7_waiting")
    if c:
        c.menu(1); c.type("\\x1f"); c.type("\\r"); c.type("\\x08" * 13); c.type("sala9\\r"); c.type("\\x1e\\x1e"); c.type("\\r")
        s.until(lambda: "OBSERVERS 1" in a.screen() and "WAITING FOR A GAME" in c.screen(), 40, "observer")
    enter(b, 4, "SALA9")
    all_ = [m for m in (a, b, c) if m]
    s.until(lambda: all("ANA" in m.screen() and "BIA" in m.screen() and ":" in m.screen().split("\n")[0][26:] for m in all_), 60, "game")
    check("OTHERS CAN WATCH" in b.screen() and "CAN WATCH" in a.screen(), "players not told\n" + b.screen())
    also = [c] if c else []
    if c:
        s.until(lambda: all("OBSERVERS 1" in m.screen() for m in all_), 20, "count of observers")
    s.move(a, b, 4, also); s.photo("8_game")
    a.type("ola, tudo bem?", .5); a.type("\\r", .5); s.until(lambda: all("ANA: ola, tudo" in m.screen() for m in all_), 20, "chat"); s.photo("9_chat")
    s.move(a, b, 0, also)
    # The connection of one falls: it can move meanwhile
    x, y = s.turn(a, b)
    with s.w.lock:
        s.w.fall(x)
    time.sleep(3); s.photo("10_fall"); s.move(a, b, 1, also); s.move(a, b, 3, also)
    # The menu of one is open while the other one moves
    x, y = s.turn(a, b); y.type("\\x1b", .6); check("CONTINUE" in y.screen(), "menu\n" + y.screen()); x.play(7); time.sleep(3); y.type("\\x1b", .6)
    s.until(lambda: all("WINS" in m.screen() for m in all_) and len({m.cells() for m in all_}) == 1, 30, "end"); s.photo("11_end")
    a.type("\\t"); s.until(lambda: "WANTS TO" in b.screen(), 20, "rematch asked"); b.type("\\t")
    s.until(lambda: all(m.cells() == "........." for m in all_) and "TO MOVE" in "".join(m.screen() for m in all_), 30, "rematch")
    # Draw by agreement
    a.type("\\x1b", .6); a.menu(1); s.until(lambda: "DRAW?" in b.screen(), 20, "draw offered"); b.type("\\t"); s.until(lambda: all("IT IS A DRAW" in m.screen() for m in all_), 20, "draw")
    a.type("\\x1b", .6); a.menu(3); b.type("\\t"); s.until(lambda: all("TO MOVE" in m.screen() or "YOUR MOVE" in m.screen() for m in all_), 30, "another game")
    b.type("\\x1b", .6); b.menu(2); s.until(lambda: all("RESIGNED" in m.screen() for m in all_), 20, "resign"); s.photo("12_resign")
    if c:
        c.type("nao posso", .5); check("nao posso" not in c.screen(), "observer wrote"); c.type("\\x1b", .6); c.menu(4, 2); s.until(lambda: "MAIN MENU" in c.screen() and "OBSERVERS 0" in a.screen(), 20, "observer left")
    a.type("\\x1b", .6); a.menu(4, 2); s.until(lambda: "MAIN MENU" in a.screen() and "PLAYER LEFT" in b.screen(), 20, "left")
    b.type("\\x1b", .6); b.menu(4, 2); s.until(lambda: "MAIN MENU" in b.screen(), 20, "left too")


def lan(s, a, b):
    enter(a, 3, "casa"); s.until(lambda: "WAITING FOR THE OTHER" in a.screen(), 40, "LAN waiting"); enter(b, 3, "casa")
    s.until(lambda: all("ANA" in m.screen() and "BIA" in m.screen() and "MOVE" in m.screen() for m in (a, b)), 40, "LAN game")
    for cell in 4, 0, 1, 3:
        s.move(a, b, cell)
    b.type("oi\\r"); s.until(lambda: "BIA: oi" in a.screen(), 10, "LAN chat"); x, y = s.turn(a, b); x.play(7)
    s.until(lambda: all("WINS" in m.screen() for m in (a, b)), 20, "LAN end"); s.photo("13_lan")
    a.type("\\x1b", .6); a.menu(4, 2); s.until(lambda: "PLAYER LEFT" in b.screen(), 20, "LAN left"); b.type("\\x1b", .6); b.menu(4, 2)


def leave_dos(s):
    """Twice: the memory of the system must be the same, without the interrupt hook of the UNAPI."""
    for m, playing in zip(s.m, s.system):
        if not m.kind.startswith("dos"):
            continue
        seen = []
        for again in True, False:
            m.menu(5, 1); s.until(lambda: "MENU" not in m.tcl("get_screen") and ">" in m.tcl("get_screen"), 25, "back to " + m.kind); time.sleep(3)
            m.tcl('type "dir\\r"'); s.until(lambda: "free" in m.tcl("get_screen").lower().split("nettac")[-1], 30, "DIR"); time.sleep(1); s.photo("14_dos")
            seen.append(m.tcl(SYSTEM))
            if again:
                m.tcl('type "nettac\\r"'); s.until(lambda: "YOUR NAME:" in m.screen(), 60, "second time"); m.type("ana\\r", .6)
        check(seen[0] == seen[1] and seen[0].split()[:2] == playing.split()[:2] and seen[0].split()[2:] != playing.split()[2:], f"system memory: {playing} and {seen}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("machines", nargs="+"); p.add_argument("--bios", type=Path); p.add_argument("--dos", type=Path)
    p.add_argument("--rom", choices=ROMS, default="ROM_32K"); p.add_argument("--photos", type=Path); p.add_argument("--only", choices=("internet", "lan", "alone")); a = p.parse_args()
    s, code = None, 1
    try:
        s = Session(a, a.machines)
        s.names("ana", "bia", "caio")
        if len(s.m) == 1 or a.only == "alone":
            local(s, s.m[0])
        if len(s.m) > 1:
            if a.only in (None, "internet"):
                internet(s, *s.m)
            if a.only in (None, "lan"):
                lan(s, *s.m[:2])
        if len(s.m) == 1 and s.m[0].kind == "none":
            m = s.m[0]; enter(m, 4, "x"); check("NO NETWORK DEVICE" in m.screen(), "no warning\n" + m.screen())
        leave_dos(s)
        print(f"ok    {' '.join(a.machines)}: {len(s.done)} checks")
        code = 0
    except AssertionError as e:
        print(f"FAIL  {' '.join(a.machines)}: {e}")
    finally:
        if s:
            s.close()
        base.clean()
    sys.exit(code)


if __name__ == "__main__":
    main()

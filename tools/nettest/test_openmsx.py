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
# The WiFi module of the SM-X: port 6 = command of the UART, data; port 7 = request, state. Only whole
# requests go to Python. DELAY: -1 = it answers at once; a number of ms = the bytes also take their time in
# the UART (859372 bps) and the module takes that long to answer. Without quick receive: the MSX asks the state
# before each byte.
set request {}; set answer {}; set times {}; set sent 0.0
set byte [expr {10.0 / 859372}]
proc module_write {data v} {
    global request answer times sent byte
    if {!$data} { if {$v == 20} { set request {}; set answer {}; set times {} }; return }
    set now [machine_info time]
    set sent [expr {($sent > $now ? $sent : $now) + $byte}]
    lappend request $v
    set f [lindex $request 0]
    if {$f > 29 && $f != 206} { set request {}; return }          ;# letters, during the boot: no answer
    if {[llength $request] < 3 || [llength $request] != 3 + 256 * [lindex $request 1] + [lindex $request 2]} return
    set r [ask "c 0 $now [join $request ,]"]
    set request {}
    set t [expr {@DELAY@ < 0 ? 0 : $sent + @DELAY@ / 1000.0}]
    foreach b $r { set t [expr {$t + (@DELAY@ < 0 ? 0 : $byte)}]; lappend answer $b; lappend times $t }
}
proc module_read {data} {
    global answer times
    if {!$data} { return [expr {[llength $answer] && [lindex $times 0] <= [machine_info time]}] }
    if {![llength $answer]} { return 255 }
    set b [lindex $answer 0]
    set answer [lrange $answer 1 end]; set times [lrange $times 1 end]
    return $b
}
@IO@
proc order {} {
    set l [ask "o 0 [machine_info time]"]
    if {$l ne ""} { if {[catch {uplevel #0 $l} r]} { set r "error $r" }; ask "a 0 0 [string map {"\n" " "} $r]" }
    after time 0.05 order
}
proc screen {} { binary scan [debug read_block VRAM 0x1800 768] H* h; return $h }
proc w {a} { expr {[debug read memory $a] + 256 * [debug read memory [expr {$a + 1}]]} }
set renderer SDLGL-PP
after time 1 order
'''
SYSTEM = "list [w 0xF349] [w 0xFC4A] [w 0xFD9F] [w 0xFDA1]"      # HIMSAV, HIMEM and the hook H.TIMI


class Module:
    """The WiFi module of the SM-X, without its UART (see module_write above)."""
    def __init__(self, lib):
        self.l = lib
        lib.fw_pedir(b"", 0, None)

    def command(self, request):
        r = ctypes.create_string_buffer(700)
        n = self.l.fw_pedir(request, len(request), r)
        return " ".join(map(str, r.raw[:n]))


class Emulated(base.Msx):
    emulated = True

    texts = ()                                              # The program is in the emulator

    def boot(self, w, machine, kind, *rest):
        *extensions, folder, args = rest
        self.folder = folder
        self.w, self.kind, self.time = w, kind, 0.0
        self.orders, self.answers = [], []
        self.pico = kind == "pico"
        self.module = None if self.pico or kind == "none" else Module(self.l)
        server = socket.create_server(("127.0.0.1", 0))
        d = folder / kind
        (d / "home").mkdir(parents=True)
        read = lambda q: f"[module_read {q}]" if self.module else f'[ask "r {q} [machine_info time]"]'
        point = lambda a, reg, q, cond="": f'debug set_bp {a} {{{cond}}} {{ {reg} {read(q)} }}\n'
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
            io += f'debug set_watchpoint write_io {port} {{}} ' + ("{ module_write %d $::wp_last_value }" % q if self.module else
                                                               '{ ask "w %d [machine_info time] $::wp_last_value" }' % q) + "\n"
        if kind.startswith("dos"):
            (d / "disk").mkdir()
            nextor = "nextor_ram" in extensions                 # DOS 2 for an MSX1
            for a in ("MSXDOS.SYS", "COMMAND.COM") if kind == "dos1" else ("MSXDOS2.SYS", "COMMAND2.COM"):
                shutil.copy(args.dos / a, d / "disk")
            program = getattr(args, "program", None) or OUT / "dos/nettac.com"
            shutil.copy(program, d / "disk" / program.name.upper())
            if extra := getattr(args, "extra", None):           # Another program, for the test to run
                shutil.copy(extra, d / "disk" / extra.name.upper())
            (d / "disk/AUTOEXEC.BAT").write_text(program.stem.upper() + getattr(args, "redirect", "") + "\r\n")
            media = ["-carta", str(args.bios), "-romtype", "0x4000"]
            (d / "home/share/extensions").mkdir(parents=True)
            for x in base.HERE.glob("*.xml"):
                shutil.copy(x, d / "home/share/extensions")
            for e in extensions:                                # msxdos2_ram: DOS 2 for a machine without it
                media += ["-extb", e]
            if nextor:                                          # its files go in a partition of a hard disk
                (d / "hd.tcl").write_text(f"""diskmanipulator create {{{d}/hd.dsk}} -nextor 8m 1m
                    hda {{{d}/hd.dsk}}; diskmanipulator import hda1 {{*}}[glob {{{d}/disk/*}}]; exit""")
            media += ["-hda", str(d / "hd.dsk")] if nextor else ["-diska", str(d / "disk")]
        else:
            media = ["-carta", str(rom), "-romtype", "Yamanooto" if self.pico else ROMS[args.rom][1]]   # as the firmware maps it
            if kind == "unapi":
                media += ["-cartb", str(args.bios), "-romtype", "0x4000"]
        (d / "r.tcl").write_text(TCL.replace("@IO@", io).replace("@DELAY@", str(getattr(args, "delay", -1))).replace("@PORT@", str(server.getsockname()[1])))
        env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", OPENMSX_HOME=str(d / "home"))
        data = env.pop("OPENMSX_USER_DATA", str(Path.home() / ".openMSX/share"))
        # The extension of the tests is in a folder of the tests, and the ROMs stay where they are
        env.update({"OPENMSX_SYSTEM_DATA": data} if extensions else {"OPENMSX_USER_DATA": data})
        if "-hda" in media:
            subprocess.run(["openmsx", "-machine", machine, "-extb", "nextor_ram", "-script", str(d / "hd.tcl")], env=env, check=True, timeout=20,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.p = subprocess.Popen(["openmsx", "-machine", machine, *media, "-script", str(d / "r.tcl")], env=env,
                                  stdout=open(d / "log", "w"), stderr=subprocess.STDOUT)
        server.settimeout(.5)
        end = time.time() + 20
        while True:
            try:
                self.c, _ = server.accept()
                self.c.settimeout(None)
                break
            except TimeoutError:
                check(self.p.poll() is None and time.time() < end, "openMSX did not start: " + (d / "log").read_text()[-800:])
        server.close()
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    def serve(self):
        try:
            self.answer_all()
        except ConnectionResetError:                    # The emulator was closed
            pass

    def answer_all(self):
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
                    elif q == "c":
                        r = self.module.command(bytes(map(int, v[0].split(","))))
                    else:
                        r = str(self.l.fw_ler(int(data))) if q == "r" else self.l.fw_escrever(int(data), int(v[0])) and "" or ""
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

    def text(self):
        """The screen of MSX-DOS, in lines."""
        t = self.tcl('set r {}; foreach l [split [get_screen] "\\n"] { append r $l {|} }; set r')
        return "\n".join(x.rstrip() for x in t.split("|") if x.strip())

    def no_date(self):
        """An MSX without a clock asks the date before it runs AUTOEXEC.BAT."""
        if "enter date" in self.tcl("get_screen").lower() and time.time() - self.__dict__.get("asked", 0) > 1:
            self.asked = time.time()
            self.tcl('type_via_keybuf "\\r"')         # DOS forgets what is typed before its question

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

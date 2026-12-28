#!/usr/bin/env python3
"""dos_app in openMSX: timer interrupt, and the system after each way of ending a MSX-DOS 2 program.

Usage: PICOVERSE=<firmware clone> python3 test_dos.py --bios ESP8266.rom --dos FOLDER [--only AX,BC...] [MACHINE:dos2[:EXTENSION]...]
Needs projects/dostest built. Each case is an emulator, 6 at the same time."""
import argparse
import signal
import sys
import tempfile
import time
from concurrent.futures import ProcessPoolExecutor
from multiprocessing import get_context
from pathlib import Path

import base
import bench_openmsx as bench
from base import check

PROGRAM = base.HERE.parents[1] / "projects/dostest/out/dostest.com"
MACHINES = "Gradiente_Expert_GPC-1:dos2:nextor_ram", "Philips_NMS_8245:dos2:msxdos2_ram", "Panasonic_FS-A1ST:dos2"
VERSIONS = {"Gradiente_Expert_GPC-1": (0, 0), "Philips_NMS_8245": (1, 0x80), "Panasonic_FS-A1ST": (3, 0)}   # and 50 Hz
# The hard disk of the first one cannot be taken out: E is not for it
# Network (N none, A before the timer, B after it) and exit (see dostest.c); S is C with Ctrl+STOP
CASES = "NR", "NX", "NC", "NS", "NE", "ND", "AR", "AX", "AC", "AE", "AD", "BX", "BC"
# Hooks, EXTBIO, HIMEM, slots; mode of the screen; registers of the VDP that text modes use; PSG; palette
SYSTEM = """set r {}; foreach {a n} {0xFD9A 560 0xFFCA 5 0xFC4A 2 0xFCC1 4 0xF380 90 0xFCAF 1 0xFFE7 16} { append r [binary encode hex [debug read_block memory $a $n]] { } }
    ; foreach q {8 9 10} { append r [debug read {PSG regs} $q] { } }; append r [expr {[debug read {PSG regs} 7] & 63}] { | }
    ; foreach q {0 1 2 4 7 8 9 10 11 18 19 23 25 26 27} { append r [expr {$q < [debug size {VDP regs}] ? [debug read {VDP regs} $q] : 0}] { } }
    ; append r | [expr {[debug size {VDP regs}] > 8 ? [binary encode hex [debug read_block {VDP palette} 0 32]] : {}}]""".replace("\n", " ")


# Even at the prompt, the BIOS puts another slot in page 3 for an instant (0.3% of the time in the NMS 8245), and the hooks read as FF.
# The slot is read in the same command as the memory: nothing runs between them
def system(m):
    slots = [m.tcl("expr {[debug read ioports 0xA8] >> 6}") for _ in range(9)]
    usual = max(slots, key=slots.count)
    for _ in range(20):
        slot, data = m.tcl(f"{SYSTEM}; set r \"[expr {{[debug read ioports 0xA8] >> 6}}] $r\"").split(" ", 1)
        if slot == usual:
            return data
    check(False, "page 3 always in another slot")


def differences(before, after):
    text = []
    for i, (x, y) in enumerate(zip(before.split(), after.split())):
        if len(x) > 8:
            text += [f"block {i} + {j // 2:X}h: {x[j:j + 10]} {y[j:j + 10]}" for j in range(0, len(x), 10) if x[j:j + 10] != y[j:j + 10]]
        elif x != y:
            text.append(f"value {i}: {x} {y}")
    return "\n".join(text)


def run(t):
    spec, case, args = t
    w = bench.World([True]); m = w.m[0]; folder = Path(tempfile.mkdtemp(prefix="dos_", dir=base._dir))
    a = argparse.Namespace(bios=args.bios, dos=args.dos, delay=1, program=PROGRAM, redirect="", rom="ROM_32K")
    network, how = case
    screen, start, steps = "", time.time(), []

    def until(cond, s, what):
        end = time.time() + s
        while not cond():
            check(time.time() < end, f"{what}, {result()}")
            time.sleep(.1)
        steps.append(f"{time.time() - start:.0f}/{float(m.tcl('machine_info time')):.0f}")

    result = lambda: [int(x) for x in m.tcl("set r {}; for {set i 0} {$i < 10} {incr i} { append r [debug read memory [expr {0xF975 + $i}]] { } }; set r").split()]

    def prompt():
        nonlocal screen
        m.no_date()
        screen = m.text()
        if "Retry" in screen.split("\n")[-1]:              # The shell wanted the disk before it was back
            m.tcl('type_via_keybuf r'); time.sleep(.5)      # One answer: a second one would stay in the prompt
            return False
        last = screen.split("\n")[-1].strip()                # In Japanese machines the \\ is a yen
        return last[:1] == "A" and last[-1:] == ">" and m.tcl("debug read memory 0xFCAF") in "01"

    try:
        signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))   # so that the emulator is also closed
        m.boot(w, *spec.split(":"), folder, a)
        m.tcl("set throttle off")
        until(prompt, 25, "MSX-DOS did not start")         # AUTOEXEC.BAT ran the program without arguments: it ends at once
        if "8245" in spec:                                  # One of the machines with 80 columns
            m.tcl('type_via_keybuf "mode 80\\r"'); time.sleep(2)
        time.sleep(1); prompt(); before = system(m)
        # Everything twice: what is left behind by the first may only show in the second
        for again in range(2):
            m.tcl("debug write memory 0xF975 0")
            m.tcl(f'type_via_keybuf "dostest {network} {"C" if how == "S" else how}\\r"')
            until(lambda: result()[0] == 0x55, 15, "the program did not run")
            if how == "C":
                time.sleep(.5); m.tcl("keymatrixdown 6 2; after time .1 {keymatrixdown 3 1}; after time .4 {keymatrixup 3 1; keymatrixup 6 2}")
            if how == "S":
                time.sleep(.5); m.tcl("keymatrixdown 6 2; after time .1 {keymatrixdown 7 16}; after time .4 {keymatrixup 7 16; keymatrixup 6 2}")
            if how == "E":                                  # The disk is out, and comes back after the abort
                m.tcl("diska eject"); m.tcl("debug write memory 0xF975 1"); until(lambda: result()[3] == 1, 12, "the disk error did not end the program")
                m.tcl(f"diska {{{folder}/dos2/disk}}")
            until(prompt, 12, "no prompt after the program")
            time.sleep(.5); prompt()
            mark, version, info, quits, was_set, bad, t0, t1, *_ = result()
            check(was_set == 1 and t0 + t1 * 256 >= 60, f"timer: {result()}")
            check(quits == 1 and not bad, f"quit function: {result()}")
            check((version, info & 0x80) == VERSIONS[spec.split(":")[0]], f"BIOS: {version} {info:x}")
            after = system(m)
            check(after == before, "system changed:\n" + differences(before, after))
        m.tcl('type_via_keybuf "dir /w\\r"'); until(lambda: "free" in m.text().split("dir /w")[-1].lower(), 10, "DIR")
        return True, f"{spec} {case}: {' '.join(steps)}"
    except (AssertionError, IndexError, ValueError) as e:
        return False, f"{spec} {case}: {steps} {e!r}\n[{screen[-600:]}]"
    finally:
        if "p" in m.__dict__:
            m.p.terminate()


def main():
    p = argparse.ArgumentParser(description=__doc__); p.add_argument("--bios", type=Path, required=True); p.add_argument("--dos", type=Path, required=True)
    p.add_argument("--only"); p.add_argument("--times", action="store_true", help="when each step ended: seconds here / in the MSX"); p.add_argument("machines", nargs="*", default=MACHINES); a = p.parse_args()
    base.build()
    cases = a.only.split(",") if a.only else CASES
    res = []
    with ProcessPoolExecutor(6, get_context("fork")) as ex:
        for ok, text in ex.map(run, [(m, c, a) for c in cases for m in a.machines if not (c[1] == "E" and "nextor" in m)]):
            res.append(ok)
            if not ok or a.times:
                print("ok  " if ok else "FAIL", text[:1800], flush=True)
    base.clean()
    print(f"{sum(res)} of {len(res)} tests ok")
    sys.exit(not all(res))


if __name__ == "__main__":
    main()

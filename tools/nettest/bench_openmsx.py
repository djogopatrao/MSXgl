#!/usr/bin/env python3
"""projects/netbench in an emulated MSX, with the simulated WiFi module and different delays of the module.

Usage: PICOVERSE=<firmware clone> python3 bench_openmsx.py --bios ESP8266.rom --dos FOLDER
           [--delay MS ...] [MACHINE:KIND[:EXTENSION] ...]
The time of the BIOS (Z80) and of the UART are those of an SM-X. The delay of the module is an assumption:
only hardware tells it. Run NETBENCH.COM there."""
import argparse
import os
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import base
import bench_peer
import test_openmsx as emu

COM = base.HERE.parents[1] / "projects/netbench/out/netbench.com"


class World(emu.World):
    """The datagrams of the MSX arrive to bench_peer.py, and its answers come back."""
    def udp_out(self, m):
        import ctypes as C
        to, port, d = C.create_string_buffer(6), C.c_uint16(), C.create_string_buffer(256)
        while n := m.l.fw_saiu(to, C.byref(port), d):
            if int.from_bytes(to.raw[4:], "little") == bench_peer.PORT:
                for r in bench_peer.answer(d.raw[:n]):
                    m.l.fw_chegar(bytes([10, 0, 0, 99]) + bench_peer.PORT.to_bytes(2, "little"), r, len(r))


def bench(spec, delay, a):
    a = argparse.Namespace(**{**vars(a), "delay": delay, "program": COM, "redirect": "" if "nextor" in spec else " > R.TXT"})
    w = World([True])
    folder = Path(tempfile.mkdtemp(prefix="bench_", dir=base._dir))
    m = w.m[0]
    m.boot(w, *spec.split(":"), folder, a)
    try:
        m.tcl("set throttle off")
        end = time.time() + 45
        result = folder / spec.split(":")[1] / "disk"
        f = None
        while time.time() < end:
            time.sleep(.3)
            if not m.thread.is_alive() or m.p.poll() is not None:
                return "the emulator or the simulated module stopped"
            m.no_date()
            f = next((f for f in result.iterdir() if f.name.upper() == "R.TXT"), None)
            t = f.read_text("latin1") if f else m.text() if "nextor" in spec else ""
            if "End" in t or "No " in t:
                return t.replace("\r", "")
        return "no result:\n" + m.text()
    finally:
        m.p.terminate()
        m.p.wait(10)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("machines", nargs="*", default=["Panasonic_FS-A1ST:dos2"])
    p.add_argument("--bios", type=Path, required=True); p.add_argument("--dos", type=Path, required=True)
    p.add_argument("--delay", type=float, nargs="+", default=[0, 1, 2, 5]); p.add_argument("--rom", default="ROM_32K")
    a = p.parse_args()
    # One process for each: the simulated module is slow in Python, and they do not depend on each other
    jobs = [(s, d) for s in a.machines for d in a.delay]
    if len(jobs) == 1:
        print(f"=== {jobs[0][0]}, module delay {jobs[0][1]} ms\n{bench(*jobs[0], a)}")
    else:
        with ThreadPoolExecutor(max(1, min(4, (os.cpu_count() or 4) // 4))) as pool:
            for r in pool.map(lambda j: subprocess.run([sys.executable, __file__, "--bios", a.bios, "--dos", a.dos, "--delay", str(j[1]), "--", j[0]],
                                                       capture_output=True, text=True, timeout=90), jobs):
                print(r.stdout + r.stderr, flush=True)
    base.clean()


if __name__ == "__main__":
    main()

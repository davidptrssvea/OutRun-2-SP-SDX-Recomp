"""Validate a completed OR2_MOTION_LOG against the matching stderr log.

Run on the PC that captured the test. Each argument is a CSV with a
sibling .log from the same seat. Supply both seats for a paired run.
"""
import csv
import ctypes
from math import ceil
from pathlib import Path
import re
import sys


def require(ok, message):
    if not ok:
        raise ValueError(message)


def measure(path, frequency):
    log = path.with_suffix(".log").read_text(errors="replace")
    matches = re.findall(r"\[native120\] f\d+ ops (\d+) indexed (\d+)/(\d+) moved (\d+) world (\d+) history (\d+) GL (\w+)", log)
    require(len(matches) >= 3, "Missing geometry telemetry")
    require(all(int(n) and int(a) and a == b and err == "0" for n, a, b, _, _, _, err in matches),
            "Incomplete geometry replay or OpenGL error")
    require(any(int(moved) and int(world) for _, _, _, moved, world, _, _ in matches),
            "No change in the world camera")
    require("geometry redraws" in log and "interpolated frames" not in log,
            "Incorrect render mode")
    require("[exit] process is exiting" in log, "Incomplete session")
    with path.open(newline="") as stream:
        rows = [tuple(map(int, row)) for row in csv.reader(stream)]
    require(all(len(row) in (10, 13) for row in rows), "Bad timing row")
    rows = [row for row in rows if row[7] > 0]
    require(len(rows) >= 240, "Too few race samples")
    ticks = [row for row in rows if row[1] == 1]
    require(len(ticks) >= 120 and len(rows) - len(ticks) >= 120, "Missing second renders")
    for a, b in zip(rows, rows[1:]):
        require(b[2] > a[2], "Non-monotonic timestamps")
        if a[1] == 0:
            require(b[1] == 1 and a[0] == b[0] and a[7:10] == b[7:10],
                    f"Guest state changed within tick {a[0]}")
        else:
            require(b[0] == a[0]+1, f"Unexpected tick after {a[0]}")
    if ticks[0][9]:
        require(all(a[9]+1 == b[9] for a, b in zip(ticks, ticks[1:])),
                "Missing link packet or additional packet per step")
    intervals = sorted((b[2]-a[2])*1000/frequency for a, b in zip(rows, rows[1:]))
    hz = (len(ticks)-1)*frequency/(ticks[-1][2]-ticks[0][2])
    fps = 1000*len(intervals)/sum(intervals)
    print(f"{path.stem}   {len(ticks)} ticks   {len(rows)-len(ticks)} extra draws   "
          f"{hz:.3f} Hz   {fps:.3f} FPS   "
          f"p99 {intervals[ceil(.99*len(intervals))-1]:.3f} ms   "
          f"max {max(intervals):.3f} ms   >12.5 ms {sum(i>12.5 for i in intervals)}")
    return [t[9] for t in ticks]


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        raise SystemExit("Usage: python check_native120.py p1.csv [p2.csv]")
    hz = ctypes.c_longlong()
    require(ctypes.windll.kernel32.QueryPerformanceFrequency(ctypes.byref(hz)), "No QPC")
    packets = [measure(Path(name), hz.value) for name in sys.argv[1:]]
    if len(packets) == 2:
        require(packets[0][0] and packets[0] == packets[1], "Different seat packet sequences")

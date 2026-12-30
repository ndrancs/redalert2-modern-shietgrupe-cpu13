# SPDX-License-Identifier: GPL-3.0-or-later
"""Shared parser for rolling HUD snapshots and full benchmark receipts."""
import re
import statistics

RESULT = re.compile(r"bench: DONE fps=([\d.]+) low1=([\d.]+) p95_ms=([\d.]+) worst_ms=([\d.]+) frames=(\d+) resolution=(\d+x\d+)")
WINDOW = re.compile(r"perf: fps=([\d.]+) low1=([\d.]+).*?resolution=(\d+x\d+).*?samples=(\d+)")
START = re.compile(r"bench: STARTED resolution=(\d+x\d+)")
PHASE = re.compile(r"phase: (\w+) calls=(\d+) total_ms=([\d.]+) peak_ms=([\d.]+)")


def measured(log):
    if "bench: INVALID" in log:
        raise ValueError("Benchmark scene changed")
    if "bench: STARTED" not in log and "bench: DONE" not in log:
        return log, {}
    start, done = START.search(log), RESULT.search(log)
    if (not start or not done or start.end() >= done.start() or start[1] != done[6]
            or log.count("bench: STARTED") != 1 or log.count("bench: DONE") != 1
            or not int(done[5])):
        raise ValueError("Incomplete or inconsistent benchmark receipt")
    return log[start.end():done.start()], dict(fps=float(done[1]), low1=float(done[2]),
        p95_ms=float(done[3]), worst_ms=float(done[4]), frames=int(done[5]), resolution=done[6])


def phases(body):
    result = {}
    for name, calls, total, peak in PHASE.findall(body):
        row = result.setdefault(name, dict(calls=0, total_ms=0.0, peak_ms=0.0))
        row["calls"] += int(calls)
        row["total_ms"] = round(row["total_ms"] + float(total), 3)
        row["peak_ms"] = max(row["peak_ms"], float(peak))
    return result

def trend(body):
    """First and last 12 full five-second HUD reports for each stable run."""
    windows = [(float(f), float(low), res) for f, low, res, count in WINDOW.findall(body)
               if int(count) == 240]
    if len(windows) < 24 or len({w[2] for w in windows}) != 1:
        return {}

    def medians(block):
        return dict(fps=statistics.median(w[0] for w in block),
                    low1=statistics.median(w[1] for w in block))

    return dict(first12=medians(windows[:12]), last12=medians(windows[-12:]),
                windows=len(windows), resolution=windows[0][2])

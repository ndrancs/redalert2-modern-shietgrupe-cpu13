#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run a fixed YR skirmish on the selected Android device without changing launcher settings."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shlex
import statistics
import subprocess
import time

from metrics import WINDOW, measured, phases, trend

PACKAGE = "io.github.ra2native.RA2"
FILES = "/sdcard/Android/data/" + PACKAGE + "/files"
LOG = FILES + "/Logs/ra2-native.log"
def target_orders(target):
    if target == "all":
        return "+1 mixbegin all 10; +200 mixstatus; +260 hunt all; +1200 mixstatus"
    count = int(target)
    attack = max(90, (count + 9) // 10 + 30)
    return f"+1 mixbegin {count} 10; +{attack} mixstatus; +{attack + 30} hunt all; +1200 mixstatus"


def parse_target(value):
    if value == "all":
        return value
    try:
        count = int(value)
    except (TypeError, ValueError):
        raise argparse.ArgumentTypeError("target must be 'all' or an integer from 1 to 5000")
    if not 1 <= count <= 5000:
        raise argparse.ArgumentTypeError("numeric target must be from 1 to 5000 units per side")
    return str(count)


def shell(*args, check=True):
    return subprocess.run(["adb", "shell", shlex.join(args)], check=check,
                          capture_output=True, text=True, errors="replace", timeout=30).stdout.strip()


def thermal():
    temp = re.search(r"temperature:\s*(-?\d+)", shell("dumpsys", "battery", check=False))
    status = re.search(r"Thermal Status:\s*(\d+)", shell("dumpsys", "thermalservice", check=False))
    return {"battery_c": int(temp[1]) / 10 if temp else None, "thermal": int(status[1]) if status else None}


def summary(log, path, legacy=False, warmup=15, seconds=60):
    if log.count("mod: direct skirmish launch ->") != 1:
        raise ValueError("Expected exactly one skirmish launch")
    match = re.search(r"mod: direct skirmish launch -> (.*?) \(scen=", log)
    if not match or match[1].replace("\\", "/").casefold() != path.casefold():
        raise ValueError("No matching skirmish launch receipt")
    body, data = measured(log[match.end():])
    if "progress: dialog " in body:
        raise ValueError("Dialog interrupted the skirmish")
    windows = [(float(f), float(l), res) for f, l, res, n in WINDOW.findall(body) if int(n) == 240]
    if not data:
        skip, needed = (warmup + 4) // 5, (seconds + 4) // 5
        if not legacy or len(windows) < skip + needed:
            raise ValueError("No complete benchmark")
        windows = windows[skip:skip + needed]
        data["resolution"] = windows[0][2]
    else:
        data["phases"] = phases(body)
        data["trend"] = trend(body)
    if any(w[2] != data["resolution"] for w in windows):
        raise ValueError("Resolution changed during benchmark")
    data["windows"] = len(windows)
    if windows:
        data.update(window_fps=statistics.median(w[0] for w in windows),
                    window_low1=statistics.median(w[1] for w in windows))
    return data


def compare(prior, data):
    if not prior.get("complete"):
        raise ValueError("Incomplete baseline")
    if prior.get("scenario_sha256") or data.get("scenario_sha256"):
        if prior.get("scenario_sha256") != data.get("scenario_sha256"):
            raise ValueError("Different scenario_sha256")
    elif prior.get("map") != data.get("map"):
        raise ValueError("Different map")
    for field in ("settings_sha256", "screen", "model", "device_sha256", "resolution", "seconds", "warmup"):
        if prior.get(field) != data.get(field):
            raise ValueError("Different " + field)
    if prior["start"]["thermal"] != data["start"]["thermal"]:
        raise ValueError("Different starting thermal status")
    delta = {k: round(data[k] - prior[k], 3) for k in
             ("fps", "low1", "window_fps", "window_low1") if k in prior and k in data}
    if not delta:
        raise ValueError("No common metrics")
    return delta


def scenario(path, opponents, credits, side):
    spec = f"map={path}\nplayer_side={side}\nai_count={opponents}\ngame_speed=1\ncredits={credits}\nunit_count=0\n"
    for i in range(1, opponents + 1):
        spec += f"ai{i}_side=1\nai{i}_diff=1\n"
    return spec


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", required=True)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--opponents", type=int, choices=range(1, 8), default=1)
    parser.add_argument("--credits", type=int, default=10000)
    parser.add_argument("--side", type=int, default=0)
    parser.add_argument("--seconds", type=int, default=60)
    parser.add_argument("--warmup", type=int, default=15)
    parser.add_argument("--startup-timeout", type=int, default=600,
                        help="Extra seconds allowed for mod and scenario startup")
    parser.add_argument("--target", type=parse_target, default="all",
        help="Units per side (1-5000), or all loaded unit/infantry/aircraft types")
    parser.add_argument("--orders",
        help="Deterministic RA2_NATIVE_ORDERS payload passed through the shell")
    parser.add_argument("--legacy", action="store_true", help="Collect B38 rolling windows only")
    parser.add_argument("--pgo", action="store_true",
                        help="Write an instrumented native PGO profile after the measured run")
    parser.add_argument("--compare", type=Path)
    a = parser.parse_args()
    if a.orders is None:
        a.orders = target_orders(a.target)
    path = a.map.replace("\\", "/")
    if (path.startswith("/") or ".." in path or len(path.encode()) >= 260 or
            any(ord(c) < 32 for c in path) or not path.lower().endswith((".map", ".yrm", ".mpr"))):
        parser.error("Use a relative map path from the catalog")
    if not 10 <= a.seconds <= 3600 or not 0 <= a.warmup <= 600 or not 60 <= a.startup_timeout <= 1800:
        parser.error("Invalid duration, warmup, or startup timeout")
    if not 0 <= a.credits <= 2147483647 or not 0 <= a.side < 32:
        parser.error("Invalid credits or side")
    if shell("pidof", PACKAGE, check=False):
        parser.error("Close the running game before measuring a new skirmish")
    settings = shell("cat", "/sdcard/Documents/Ra2Native/settings")
    if not any(line in ("game=yr", "game=ra2") for line in settings.splitlines()):
        parser.error("Select RA2 or YR in the launcher first")
    apk = shell("pm", "path", PACKAGE).splitlines()[0].split(":", 1)[1]
    a.out.mkdir(parents=True, exist_ok=False)
    # The modified shell creates and forwards its own skirmish settings file
    # when its lobby Launch button is pressed. Do not pass a second
    # RA2_NATIVE_SKIRMISH_LAUNCH path through ra2_env: that overrides the
    # shell-generated path and can point at a file the app has already removed.
    env = "|".join(["RA2_NATIVE_SKIP_MOVIES=1",
                    "RA2_NATIVE_SOAK_SEED=7",
                    "RA2_NATIVE_ORDERS=" + a.orders,
                    "RA2_NATIVE_ENHANCEMENTS=perflog=on", "RA2_NATIVE_BENCH_SECONDS=" + str(a.seconds),
                    "RA2_NATIVE_BENCH_WARMUP=" + str(a.warmup)])
    if a.pgo:
        env += "|RA2_NATIVE_PGO_FILE=/data/user/0/" + PACKAGE + "/files/ra2-pgo-%m.profraw"
    serial = subprocess.check_output(["adb", "get-serialno"]).strip()
    data = dict(complete=False, device_sha256=hashlib.sha256(serial).hexdigest(),
                map=path, model=shell("getprop", "ro.product.model"), screen=shell("wm", "size"),
                apk_sha256=shell("sha256sum", apk).split()[0], seconds=a.seconds, warmup=a.warmup,
                settings_sha256=hashlib.sha256(settings.encode()).hexdigest(), start=thermal(),
                launch_route="LauncherActivity -> ModShellActivity lobby -> RA2Activity",
                legacy=a.legacy)
    # Android may deny shell deletion of the app-owned external log, and the
    # engine may truncate it on startup. Track marker values, not just count.
    prior_log = shell("cat", LOG, check=False)
    previous_markers = {line for line in prior_log.splitlines()
                        if line.startswith("ra2-native: session started ")}
    log = ""
    started = False
    try:
        response = shell("am", "start", "-W", "-n", PACKAGE + "/.LauncherActivity",
                         "--ez", "ra2_bench_auto", "true", "--es", "ra2_bench_map", path,
                         "--es", "ra2_bench_env", env)
        if "Status: ok" not in response:
            raise RuntimeError(response)
        started = True
        deadline = time.monotonic() + a.warmup + a.seconds + a.startup_timeout
        while time.monotonic() < deadline:
            time.sleep(3)
            alive = bool(shell("pidof", PACKAGE, check=False))
            all_log = shell("cat", LOG, check=False)
            lines = all_log.splitlines()
            session_lines = [i for i, line in enumerate(lines)
                             if line.startswith("ra2-native: session started ")
                             and line not in previous_markers]
            fresh_session = bool(session_lines)
            if fresh_session:
                log = "\n".join(lines[session_lines[0]:]) + "\n"
            if fresh_session and not a.legacy:
                if any(marker in log for marker in ("bench: DONE", "bench: INVALID", "skirmish aborted")):
                    break
            if fresh_session and a.legacy and "mod: direct skirmish launch ->" in log:
                tail = log.split("mod: direct skirmish launch ->")[-1]
                if sum(int(w[3]) == 240 for w in WINDOW.findall(tail)) >= (a.warmup + 4) // 5 + (a.seconds + 4) // 5:
                    break
            if not alive:
                if not fresh_session:
                    log = all_log
                data["failure"] = "RA2 process exited before the benchmark completed"
                raise ValueError(data["failure"])
            if fresh_session:
                focus = shell("dumpsys", "window", "windows", check=False)
                resumed = [line for line in focus.splitlines() if "mCurrentFocus=Window{" in line]
                if resumed and not any(PACKAGE in line for line in resumed):
                    raise ValueError("Game moved out of foreground")
        if not log:
            log = shell("cat", LOG, check=False)
        try:
            data.update(summary(log, path, a.legacy, a.warmup, a.seconds))
        except Exception as error:
            data["complete"] = False
            data["failure"] = str(error)
            crash = re.search(
                r"^ra2-native: crash: signal (\d+) \(([^)]+)\).*?\[pc=([^ ]+)", log, re.M)
            if crash:
                data["native_crash"] = {
                    "signal": int(crash[1]), "name": crash[2], "pc": crash[3]}
            attempts = re.findall(
                r"^harness-mix progress (h-?\d+) attempted=(\d+) created=(\d+)/(\d+) last=(\S+)", log, re.M)
            if attempts:
                house, index, created, roster_size, unit_type = attempts[-1]
                data["last_mix_attempt"] = {
                    "house": house, "index": int(index), "created": int(created),
                    "target": int(roster_size), "unit_type": unit_type}
                data["mix_progress_samples"] = len(attempts)
            data["fps_samples"] = [
                {"fps": float(fps), "low1": float(low), "frame_ms": float(frame),
                 "worst_ms": float(worst), "rss_mb": int(rss)}
                for fps, low, frame, worst, rss in re.findall(
                    r"^perf: fps=([\d.]+) low1=([\d.]+) frame_ms=([\d.]+) "
                    r"worst_ms=([\d.]+) resolution=\S+ rss_mb=(\d+)", log, re.M)]
            raise
        mix = re.findall(
            r"^harness-mix status types=(\d+) player=h\d+ created=(\d+)/(\d+) attempts=\d+ failures=(\d+) blocked=(\d+) .*"
            r"enemy=h\d+ created=(\d+)/(\d+) attempts=\d+ failures=(\d+) blocked=(\d+)", log, re.M)
        if not mix:
            raise ValueError("No completed all-types status receipt; inspect the saved native log for the last attempted unit")
        (types, player_count, player_target, player_failures, player_blocked,
         enemy_count, enemy_target, enemy_failures, enemy_blocked) = map(int, mix[-1])
        data["unit_types"] = types
        data["population"] = {"player": player_count, "enemy": enemy_count,
                              "target_per_side": player_target}
        data["unit_type_failures"] = {"player": player_failures, "enemy": enemy_failures,
                                      "player_blocked": bool(player_blocked),
                                      "enemy_blocked": bool(enemy_blocked)}
        data["unplaced_types"] = sorted(set(re.findall(
            r"^harness-mix skipped h\d+ type=(\S+)", log, re.M)))
        if a.target == "all":
            data["roster_coverage"] = {
                "loaded_types": types,
                "placed_distinct_types_per_side": types - len(data["unplaced_types"]),
                "unplaced_distinct_types": len(data["unplaced_types"])}
        if player_count != player_target or enemy_count != enemy_target:
            raise ValueError(f"All-types battle incomplete: player {player_count}/{player_target}, enemy {enemy_count}/{enemy_target}")
        if player_blocked or enemy_blocked:
            raise ValueError("Mix harness stopped making placement progress before reaching its target")
        if a.target == "all":
            expected = max(1000, types)
            if player_target != expected or enemy_target != expected:
                raise ValueError(f"Expected at least one of all {types} loaded types per side ({expected} vs {expected})")
        data["orders"] = a.orders
        data["seed"] = 7
        expected = f"side={a.side}, ai={a.opponents}, credits={a.credits}, units=0)"
        if not any(expected in line and "mod: direct skirmish launch ->" in line for line in log.splitlines()):
            raise ValueError("Engine did not launch the requested skirmish settings")
        data["complete"] = True
        if a.compare:
            prior = json.loads(a.compare.read_text())
            data["delta"] = compare(prior, data)
            data["prior_start"] = prior["start"]
    finally:
        data["end"] = thermal()
        if started:
            all_log = shell("cat", LOG, check=False)
            lines = all_log.splitlines()
            session_lines = [i for i, line in enumerate(lines)
                             if line.startswith("ra2-native: session started ")
                             and line not in previous_markers]
            if session_lines:
                log = "\n".join(lines[session_lines[0]:]) + "\n"
            shell("am", "force-stop", PACKAGE)
        (a.out / "ra2-native.log").write_text(log)
        (a.out / "summary.json").write_text(json.dumps(data, indent=2) + "\n")
    print(json.dumps(data, indent=2))


if __name__ == "__main__":
    main()

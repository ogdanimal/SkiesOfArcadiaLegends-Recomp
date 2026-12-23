#!/usr/bin/env python3
"""Summarize a fixed-rate (32 kHz stereo signed 16-bit) Deck run with SDL demand logging."""
from pathlib import Path
import json
import re
import sys


def return_stats(lines):
    """Summarize only the selective return interval, ignoring later world-map hitches."""
    active = False
    previous = None
    read_ms = 0.0
    slowest_read = {}
    read_count = 0
    prefetch_count = 0
    input_blocks = 0
    measured_blocks = 0
    peak = {}
    extra = 0
    drops = 0
    gaps, levels = [], []
    for line in lines:
        if line.startswith("[battle-di]") and " s " in line:
            active = line.endswith(" s return")
            previous = None
            continue
        if line.startswith("[return-prefetch] started"):
            prefetch_count += 1
        if not active:
            continue
        fields = dict(re.findall(r"(\w+)=(-?[0-9.]+)", line))
        if line.startswith("[audio-recover]"):
            extra += int(fields["extra"])
        elif "dropped a block" in line:
            drops += 1
        elif line.startswith("[audio-demand]") and "gap" in fields:
            gaps.append(float(fields["gap"]))
            levels.append(float(fields["queued"]))
        elif line.startswith("[return-read]"):
            read_ms += float(fields["ms"])
            read_count += 1
            if int(fields.get("blocks", -1)) >= 0:
                measured_blocks += 1
                input_blocks += int(fields["blocks"])
            if float(fields["ms"]) > slowest_read.get("ms", -1):
                slowest_read = {k: float(v) if float(v) >= 0 else None for k, v in fields.items()}
        elif line.startswith("[return-push]"):
            current = {k: float(v) for k, v in fields.items()}
            if previous:
                delta = {k: round(current[k] - previous[k], 3)
                         for k in ("wall", "cpu", "sleep", "fence", "end", "full", "video")}
                if delta["wall"] > peak.get("wall", 0):
                    if current["cpu"] < 0:
                        delta["cpu"] = None
                    # The per-frame stats report can reset cumulative wait counters.
                    for key in ("fence", "end", "full"):
                        if delta[key] < 0:
                            delta[key] = None
                    peak = dict(delta, at_guest_s=current["guest"])
            previous = current
    return dict(added_ms=round(extra / 32, 2), drops=drops,
                max_demand_gap_ms=max(gaps, default=None),
                min_sampled_queue_ms=min(levels, default=None),
                max_sampled_queue_ms=max(levels, default=None),
                read_count=read_count, prefetch_count=prefetch_count,
                game_thread_input_blocks=input_blocks if read_count and measured_blocks == read_count else None,
                total_read_ms=round(read_ms, 3) if read_count else None,
                slowest_read=slowest_read, slowest_interval_ms=peak)


def summarize(path):
    short = missing = requested = pushes = calls = 0
    drops = expanded = recoveries = 0
    max_gap = max_queue = 0
    peak = {}
    stage = "load"
    deficits = {}
    speeds = []
    textures = ""
    times = {}
    lines = path.read_text(errors="replace").splitlines()
    for line in lines:
        if line.startswith("[battle-di]") and " s " in line:
            stage = line.split()[-1]
            times[stage] = line.split()[1]
        if "pcwin.mlk" in line and stage == "battle":
            stage = "victory"
            times[stage] = line.split("(")[-1].split()[0]
        if "dropped a block" in line:
            drops += 1
        if line.startswith("[host] speed "):
            speeds.append(float(line.split()[2].rstrip("x")))
        if line.startswith("[textures]") and " failed" in line:
            textures = line.split(" MB")[0][11:]
        data = dict(re.findall(r"(\w+)=([0-9.]+)", line))
        if line.startswith("[audio-demand]") and "bps" in data:
            if int(data["bps"]) != 128000:
                raise ValueError("Expected 32 kHz stereo")
            diff = int(data["missing"]) - missing
            if diff:
                deficits[stage] = deficits.get(stage, 0) + diff
            short, missing, requested, pushes, calls = [
                int(data[k]) for k in ("short", "missing", "requested", "push", "calls")]
            max_gap = max(max_gap, float(data["gap"]))
            max_queue = max(max_queue, float(data["queued"]))
        if line.startswith("[audio-recover]"):
            expanded += int(data["extra"])
            recoveries += 1
        if line.startswith("[hd-"):
            key = line.split("]")[0][4:]
            ms = float(data["ms"])
            if ms > peak.get(key, [0])[0]:
                peak[key] = [ms, data["id"]]
    if not calls or not requested:
        raise ValueError("Missing audio callback counters in " + str(path))
    return dict(run=path.parent.name, pushes=pushes, calls=calls, short=short,
                missing_ms=round(missing/128, 1), pct=round(100*missing/max(1,requested), 3),
                by_phase_ms={k: round(v/128, 1) for k, v in deficits.items()},
                max_gap_ms=max_gap, max_queue_ms=max_queue, drops=drops, stretched=recoveries,
                added_ms=round(expanded/32, 1), min_speed=min(speeds, default=0),
                peak_ms_id=peak, textures=textures, times=times,
                return_window=return_stats(lines))


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("Usage: python3 tools/sa-av-report.py LOG [LOG ...]")
    for name in sys.argv[1:]:
        print(json.dumps(summarize(Path(name))))

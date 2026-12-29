#!/usr/bin/env python3
"""Is a comparison of runs worth believing? Reads their logs, before anyone looks at the numbers.

  check-runs.py build           --old A1.log A2.log --new B1.log B2.log --proof "songs read ahead"
  check-runs.py AURORA_HD_FRAME_MB --old ...        --new ...           --proof-old "no limit" ...

The first word is the ONE thing that differs: "build", or the name of a switch (old = without it or with the old value).
--proof TEXT      a line that only the new side can write: in every new log, in no old one
--proof-old TEXT  the same for the old side
--both TEXT       a line that both sides must have (the place, the fight, the picture reached)
--build-old X, --build-new X  the commits they are meant to be
--may-differ NAME a switch that names a file of the run, so it is another in each
--one             one run a side is enough (pictures, not times)

Checks: every log is another run; within a side the same build and switches; between the sides only the named thing
differs; the proof is there. Ends with VALID (0) or NOT VALID (1). VALID says the test tested what it says, not that the
result is good. A build before the [run] lines can't name itself: then only --proof counts.
"""
import argparse
import hashlib
import re
import sys


def read(path):
    data = open(path, "rb").read()
    text = data.decode("utf-8", "replace")
    build = re.search(r"^\[run\] build (\S+)", text, re.M)
    switches = dict(m.split("=", 1) for m in re.findall(r"^\[run\] switch (\S+?=.*?)\r?$", text, re.M))
    whole = re.search(r"^\[run\] switches: (\d+)", text, re.M)
    return {"path": path, "sum": hashlib.sha256(data).hexdigest(), "text": text, "build": build and build[1],
            "switches": switches, "whole": whole and int(whole[1]) == len(switches),
            "starts": len(re.findall(r"^\[run\] build ", text, re.M))}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what")
    p.add_argument("--old", nargs="+", required=True)
    p.add_argument("--new", nargs="+", required=True)
    p.add_argument("--proof", action="append", default=[])
    p.add_argument("--proof-old", action="append", default=[])
    p.add_argument("--both", action="append", default=[])
    p.add_argument("--build-old")
    p.add_argument("--build-new")
    p.add_argument("--may-differ", action="append", default=[], metavar="SWITCH")
    p.add_argument("--one", action="store_true")
    a = p.parse_args()
    bad, notes = [], []
    old, new = [read(f) for f in a.old], [read(f) for f in a.new]
    every = old + new
    for r in every:
        r["switches"] = {k: v for k, v in r["switches"].items() if k not in a.may_differ}

    seen = {}
    for r in every:
        if r["sum"] in seen:
            bad.append(f"{r['path']} is the same log as {seen[r['sum']]}")
        seen[r["sum"]] = r["path"]
        if not r["text"].strip():
            bad.append(f"{r['path']} is empty")
        if r["starts"] > 1:
            bad.append(f"{r['path']} holds {r['starts']} starts of the game")
        if r["build"] and not r["whole"]:
            bad.append(f"{r['path']}: the list of switches is not whole")
    if not a.one:
        for name, side in (("old", old), ("new", new)):
            if len(side) < 2:
                bad.append(f"only {len(side)} {name} run: two at least")

    for name, side, want in (("old", old, a.build_old), ("new", new, a.build_new)):
        builds = {r["build"] for r in side}
        if len(builds) > 1:
            bad.append(f"the {name} side mixes builds: " + ", ".join(f"{r['path']} = {r['build']}" for r in side))
        for r in side:
            if want and r["build"] and not (r["build"].startswith(want) or want.startswith(r["build"].rstrip("+"))):
                bad.append(f"{r['path']} is build {r['build']}, not {want}")
            if not r["build"]:
                notes.append(f"{r['path']} doesn't name its build")
            elif r["build"].endswith("+") or r["build"] == "unknown":
                notes.append(f"{r['path']}: build {r['build']}, so its source is not surely a commit's")
        first = side[0]
        for r in side[1:]:
            if r["build"] and first["build"] and r["switches"] != first["switches"]:
                bad.append(f"the {name} side mixes switches: {first['path']} and {r['path']}")

    o, n = old[0], new[0]
    if a.what == "build":
        if o["build"] and o["build"] == n["build"]:
            bad.append(f"both sides are build {o['build']}")
    elif not o["build"] or not n["build"]:
        bad.append("a switch can't be checked: a side doesn't list its switches")
    else:
        if o["build"] != n["build"]:
            bad.append(f"the builds differ too: {o['build']} and {n['build']}")
        if o["switches"].get(a.what) == n["switches"].get(a.what):
            bad.append(f"{a.what} is the same on both sides: {o['switches'].get(a.what)}")
    if o["build"] and n["build"]:
        for s in sorted(set(o["switches"]) | set(n["switches"])):
            if s != a.what and o["switches"].get(s) != n["switches"].get(s):
                bad.append(f"{s} differs too: {o['switches'].get(s)} and {n['switches'].get(s)}")

    if not a.proof and not a.proof_old:
        bad.append("no proof given: name a line that only one side can write")
    for texts, has, hasnt in ((a.proof, new, old), (a.proof_old, old, new)):
        for t in texts:
            bad += [f"{r['path']} lacks \"{t}\"" for r in has if t not in r["text"]]
            bad += [f"{r['path']} has \"{t}\", which only the other side can write" for r in hasnt if t in r["text"]]
    bad += [f"{r['path']} never got to \"{t}\"" for t in a.both for r in every if t not in r["text"]]

    for line in notes:
        print("note:", line)
    for line in bad:
        print("WRONG:", line)
    print("NOT VALID" if bad else f"VALID: {len(old)} old, {len(new)} new, only {a.what} differs"
          + ("" if all(r["build"] for r in every) else " as far as the proof shows"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

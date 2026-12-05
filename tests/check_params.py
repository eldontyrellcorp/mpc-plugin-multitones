#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check_params.py - the plugin's parameter list against tests/params.lock.

    python3 tests/check_params.py [--update]      (after a native build: reads build/params.json)

The engine parameters are made from the firmware's descriptors (MultiTones.cpp), so importing a newer
firmware could rename, add or move one. Projects store parameters by id and the MPC's automation and
Q-Links by index: the list may only grow at its end. (The places of the ENGINE pages report the name of the
parameter they stand for: the lock has them as the default engine, SWARM, names them.) This fails when an entry of the lock changed;
--update writes the lock again (only after appending, never after a change in the middle).
"""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOCK = os.path.join(ROOT, "tests", "params.lock")


def entries():
    with open(os.path.join(ROOT, "build", "params.json")) as f:
        d = json.load(f)
    return ["%d\t%s" % (p["index"], p["name"]) for p in d["params"]]


def main():
    now = entries()
    if "--update" in sys.argv[1:] or not os.path.exists(LOCK):
        with open(LOCK, "w") as f:
            f.write("# index, name (the places: their names with SWARM selected): MultiTones' parameters (tests/check_params.py)\n")
            f.write("\n".join(now) + "\n")
        print("params: wrote tests/params.lock (%d parameters)" % len(now))
        return 0
    with open(LOCK) as f:
        locked = [l.rstrip("\n") for l in f if l.strip() and not l.startswith("#")]
    bad = [(a, b) for a, b in zip(locked, now) if a != b]
    for a, b in bad[:10]:
        print("params: FAIL  was %r, is %r" % (a, b))
    if len(now) < len(locked):
        print("params: FAIL  %d parameters, the lock has %d" % (len(now), len(locked)))
        return 1
    if bad:
        return 1
    print("params: the %d locked parameters are as they were%s" %
          (len(locked), "" if len(now) == len(locked) else " (%d appended: --update)" % (len(now) - len(locked))))
    return 0


if __name__ == "__main__":
    sys.exit(main())

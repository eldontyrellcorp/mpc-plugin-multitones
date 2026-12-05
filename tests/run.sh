#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# MultiTones' tests (after python3 tools/build.py, or at least its native build):
#  1. the reference: when the firmware checkouts are there (Mini-Tone: $MINI_TONE or ~/felucca/Mini-Tone,
#     Mini-Vision: $MINI_VISION or ~/mini-vision), their own host renderer (tests/hostsim.c) plays every
#     factory sound (tests/firmware_ref.c)
#  2. the core (tests/core_test.cpp): every sound plays, sample for sample the firmware's output (with 1),
#     copies reset and independent, voices and tails end, the cost
#  3. the parameter list against tests/params.lock
#  4. the plugin through VST2 (tests/plugin_test.cpp), and the SDK's host simulator
set -e
cd "$(dirname "$0")/.."
SDK=${SDK:-../mpc-plugin-builder-sdk}
MT=${MINI_TONE:-$HOME/felucca/Mini-Tone}
MV=${MINI_VISION:-$HOME/mini-vision}
ZIG=$(find "$SDK/.sdk-tools/zigenv" -name zig -type f 2>/dev/null | head -1)
CXX=${CXX:-${ZIG:+$ZIG c++}}
CXX=${CXX:-clang++}                      # (the firmware's C99 array designators need clang, as the MPC build)
mkdir -p build/tests

REF=""
if [ -f "$MT/tests/hostsim.c" ] && [ -f "$MV/tests/hostsim.c" ]; then
  rm -rf build/tests/ref && mkdir -p build/tests/ref
  cc -O2 -ffp-contract=off -w -I"$MT/build/gen" -I"$MT/firmware/src" -I"$MT/tests" tests/firmware_ref.c -o build/tests/ref_minitone -lm
  cc -O2 -ffp-contract=off -w -I"$MV/build/gen" -I"$MV/firmware/src" -I"$MV/tests" tests/firmware_ref.c -o build/tests/ref_minivision -lm
  for e in 14 15 16 17 19 20 21 25; do
    n=$(./build/tests/ref_minitone $e -1 x)
    for p in $(seq 0 $((n - 1))); do ./build/tests/ref_minitone $e $p build/tests/ref; done
  done
  n=$(./build/tests/ref_minivision 13 -1 x)
  for p in $(seq 0 $((n - 1))); do ./build/tests/ref_minivision 13 $p build/tests/ref; done
  REF=build/tests/ref
  echo "reference: $(ls build/tests/ref | wc -l) sounds rendered by the firmwares"
else
  echo "(no firmware checkouts in $MT and $MV: the core is not compared with the firmwares)"
fi

$CXX -std=c++17 -O2 -Isrc tests/core_test.cpp src/core.cpp -o build/tests/core_test
./build/tests/core_test $REF

python3 tests/check_params.py

if [ -f build/native/multitones.so ]; then
  c++ -std=c++17 -O2 -I"$SDK/framework" tests/plugin_test.cpp -ldl -o build/tests/plugin_test
  ./build/tests/plugin_test build/native/multitones.so | grep -v '^PASS' || true
  ./build/tests/plugin_test build/native/multitones.so >/dev/null
  "$SDK/.sdk-tools/host_sim" build/native/multitones.so test --seconds 2 --notes 48,60,64,67 --wav build/test.wav | tail -1
  "$SDK/.sdk-tools/host_sim" build/native/multitones.so test --sr 48000 --seconds 1 --notes 60 | tail -1
else
  echo "(no native build: run python3 tools/build.py first for the plugin tests)"
fi

# MultiTones

A **multi-engine synthesizer** for Akai MPC standalone hardware, built with the MPC Plugin SDK. It
plays nine engines of two firmwares for the M-VAVE FM-1, **with the firmwares' own code**: the
same C files, compiled unchanged, so every sound is the FM-1's, sample for sample.

| Engine | What it is | From |
|---|---|---|
| **SWARM** | a super-saw cluster: a main oscillator and six detuned ones, animation, noise modulation, a resonant filter | Mini-Tone |
| **FMTONE** | four-operator FM (operators C, A, B1, B2), eight algorithms, two envelopes, harmonics, feedback | Mini-Tone |
| **WAVETONE** | two wavetable oscillators with phase distortion, sync / ring / FM, a noise generator | Mini-Tone |
| **CHIP** | 120 chip waves (static, animated, tables, pulse widths) and a fast arpeggiator of four notes | Mini-Tone |
| **DUALVCO** | two oscillators with their own decays: mixed, ring or frequency modulated, a pitch bend, overdrive | Mini-Tone |
| **ANALOG4** | two oscillators, sub and noise, two multimode filters (series or parallel), two envelopes | Mini-Tone |
| **WTSYNTH** | two wavetable layers (63 tables), a wave shaper, phase modulation, 9 filters (2 and 4 poles, three ladders) | Mini-Vision |
| **FMDRUM** | a three-operator FM drum: pitch sweep, four routings, a wavefolder, 62 transients (clicks, rims, woods, metals, claps, zaps), noise | Mini-Tone |
| **HHLAB** | hats and cymbals from six tuned square oscillators (after the Syntakt's HH LAB): a band-pass colour, decay, overdrive, choke, the voice filter | Mini-Tone |

Around the engine, as on the FM-1: the amplifier envelope (with ENV SYNC to the tempo), the
envelope's and the LFO's modulation of pitch, filter and shape, a four-slot modulation matrix
(LFO, envelope, velocity, key, random, mod wheel, aftertouch, expression...), POLY / MONO /
LEGATO / UNISON with glide, SPREAD, then distortion, the INSERT (drives, crusher, phaser, flanger,
chorus), the SLICER, and the chorus, delay and reverb (ROOM, SPRING, HALL, ELEK) buses.

**87 factory sounds**: the engines' own presets, as MPC programs (FMDRUM's ten are programs 69..78, HHLAB's eight 79..86).

---

## Requirements and installation

- MPC OS **3.10.1 or later**, with *Preferences → Enhancements (Beta) → Enable Enhancements and
  External Plugin Support* switched on
- any MPC standalone (Gen1 32-bit and Gen2 64-bit builds are both in the folder)

Copy the folder `build/Stephane Schmitz - VST - MultiTones` into a folder named `VST2 Plugins`
on an MPC drive (internal storage, SD card or USB drive), restart MPC, and pick **MultiTones**
as a plugin program's instrument.

## Playing

- **Programs**: the 87 factory sounds, named by engine (`SWARM SUPER LEAD` .. `HHLAB
  DIRTY HAT`). A program loads a sound as the FM-1 does: the engine, its parameters and the sound's
  envelope, LFO, voice, sends and matrix. It leaves Level, Pan, the SLICER, the delay / reverb /
  chorus settings, Tune, Volume and Bend Range as they are. MIDI program changes 0..86 pick them too.
- **Engine**: switching it keeps each engine's own settings (every engine has parameters of its
  own), so you can go back to a sound you were editing.
- **MIDI**: notes and velocity, pitch bend (Bend Range, 2 semitones by default), mod wheel (CC 1),
  channel aftertouch and expression (CC 11) as the matrix's MODW, AT and EXPR sources, sustain
  pedal (CC 64), all notes off. The tempo follows the MPC (tempo-synced LFO, ENV SYNC, delay
  times in note values, CHIP's arpeggiator speeds, the SLICER).

## The pages

Four function keys; press a key again for its next page:

| Key | Pages |
|---|---|
| PLAY | **PLAY**: the engine's name, the amp envelope as a graph you can drag, Engine, Volume, Level, Pan, Attack, Decay, Sustain, Release. **VOICE**: voice mode, priority, allocation, unison detune; glide, glide mode, spread, bend range; the envelope's modulation of filter, pitch and shape |
| MOD | **LFO** (its waveform drawn), **MATRIX** (the four slots: source, destination, amount) |
| FX | **SENDS**: the sends, the INSERT (A, B and C captioned for its type: DRIVE TONE LEVEL, BITS RATE LPF, RATE DEPTH FDBK), the SLICER. **BUSES**: delay, reverb, chorus, Tune |
| ENGINE | **OSC**, **FILTER**, **ENV**, **MORE**: the selected engine's parameters only |

The ENGINE pages have a strip on top with the engine's name and a button per engine (tap one to switch).
Below it, the pages show only what the selected engine has, laid out as the FM-1's EDIT pages.

On every page a row of four is one Q-Link bank, top row first: on an MPC with four knobs they turn the
highlighted row, left to right (touch a control to bring its row under the knobs).

- **OSC**: the oscillators. Wave choices show their waveform, FMTONE its algorithm as a diagram,
  CHIP and DUALVCO a note on their codes (CHIP's waves and speeds, DUALVCO's CNFG).
- **FILTER**: the filter's response for its TYPE and CUT, drawn with the firmware's cutoff values
  (at C4), then TYPE CUT RES KEY (ANALOG4: both filters; WTSYNTH: DRIVE).
- **ENV**: ANALOG4's filter envelope and WTSYNTH's oscillator envelope as graphs you can drag, FMTONE's A
  and B envelopes. WTSYNTH's oscillator envelope (it moves the position and the mix: TO POS, TO MIX) is an
  ADSR: with SUS 0, as in every factory sound, it is the attack and decay to 0 it was; with SUS above 0 it
  holds at SUS while the key is held and falls at REL's rate after the release (Mini-Vision's SUS and REL).
- **MORE**: the rest (FMTONE's delays, key tracking and fine tuning, WAVETONE's noise generator,
  ANALOG4's second envelope).

Every control shows its value as the FM-1 does: ms and s, Hz and kHz, %, dB, note values, ratios,
the waves' and filters' names. WTSYNTH's wavetables are named (`12 Staircase`), and WAVETONE's
wave positions name the frames they stand between (`SAW>PUL25 40%`).

The Q-Links on the ENGINE pages turn 40 parameters of their own, `OSC 1` .. `MORE 12` (a page's
places). Each one stands for the parameter the selected engine has in that place: the plugin keeps
the two equal, and the MPC's parameter list names each place after it (`SWM DTN`; `-` when the
engine has nothing there). The ENGINE pages' controls on the screen are these places too, so a knob and the
screen always show the same value. The layout is in `tools/layout.py`; `tools/make_skin.py` draws the
pages from it and writes `src/layout.h`, which tells the plugin which parameter each place has.

A knob on a place whose parameter is a choice or a short range (a wave, a filter type, ALGO) moves it one step a
tick, as the FM-1's pots do.

**Trace (for testing on the MPC):** put an empty file named `trace.on` in the plugin's folder (next to
`plugin.json`) and restart MPC: each MultiTones instance then writes `trace.txt` there, a line for every parameter
write from the MPC (`H`) or by the plugin (`m`), every value the plugin reports (`N`), display update (`U`) and
program (`P`), with the time in ms (`A`: on the audio thread). Remove `trace.on` afterwards.

In the MPC's parameter list the engine parameters carry the engine's short name: `SWM` SWARM,
`FMT` FMTONE, `WVT` WAVETONE, `CHP` CHIP, `DVC` DUALVCO, `AN4` ANALOG4, `WTS` WTSYNTH, `FDR` FMDRUM, `HHL` HHLAB.

## What is not here

- The FM-1's sequencer, arpeggiator (ARP), chord keys and scale keyboard: they are the firmware's
  sequencer code, not its sound. Use the MPC's sequencer and its arpeggiator.
- The other engines of Mini-Tone (FM6, DRUM, SID, BRAIDS, TB303, TR808) and the FM-1's FX
  hold layer (the performance effects of its keys).
- One part per instance (the FM-1 has six): use several MPC tracks to layer sounds.

## CPU, memory, instances

The core is the FM-1's fixed-point DSP. It runs at 44.1 kHz, in blocks of 32 frames (0.7 ms: a
MIDI event starts the block it falls in). At another rate the output is resampled (cubic). Eight
voices at most per instance. An engine plays at most as many as it does on the FM-1: SWARM,
WAVETONE, CHIP, DUALVCO and ANALOG4 four, FMTONE six, WTSYNTH eight. On a desktop computer eight
WTSYNTH voices take about 1 % of one core, and the other engines less. The MPC's ARM cores are a
few times slower, which is still small (`tests/run.sh` prints the figures).

The firmware keeps its state in static variables, so the plugin holds **16 copies** of the core
and each instance takes one: **up to 16 MultiTones instances** play at once (a 17th is silent
until another is removed). A copy costs memory only once it is used (about 250 KB, mostly the
delay and reverb lines).

## Building and testing

Needs the MPC Plugin SDK next to this folder (`../mpc-plugin-builder-sdk`, or `$SDK`), Python 3.

```sh
python3 tools/build.py          # layout header, native build, parameter check, touch pages, arm32 + arm64, validator
tests/run.sh                    # the tests below
```

`tests/run.sh`:

1. With the firmware checkouts (`~/felucca/Mini-Tone`, `~/mini-vision`, or `$MINI_TONE`,
   `$MINI_VISION`), each firmware's own host renderer (its `tests/hostsim.c`: the whole firmware DSP)
   plays every factory sound with a chord, a bend, the mod wheel and a release. **The plugin's core
   must give the same output, sample for sample, for all 87** (WTSYNTH against Mini-Vision's).
2. The core: a copy used again renders as a fresh one, two copies at once as each alone, the
   voices end, the tails die out; the cost of each engine.
3. The parameter list against `tests/params.lock` (see below).
4. The plugin through VST2 (`tests/plugin_test.cpp`): programs, engine switching, what a program
   leaves alone, value texts, the INSERT's names, A4 at 440 Hz at 44.1 and 48 kHz, the sustain
   pedal, MIDI program changes, the project state, the ENGINE pages' places following the engine and
   their parameters, 17 instances. Then the SDK's host simulator.

### The firmware sources

`firmware/` holds the firmware files the plugin compiles, **copied unchanged** by
`tools/import_firmware.py`. `firmware/SOURCES.md` records the commits. To follow a newer firmware:

```sh
python3 tools/import_firmware.py      # from ~/felucca/Mini-Tone and ~/mini-vision
python3 tools/build.py && tests/run.sh
```

How they are built (`src/core.cpp`, `src/fw/`): as the firmware's `tests/hostsim.c` builds its DSP
on a computer (core, engines, `params.c`, `mod.c`, `voice.c`, `slicer.c`, `fx.c`), compiled as C++
because the SDK builds `.cpp` files, without the sequencer, UI, USB and MIDI. `src/fw/engines_mt.c`
replaces the firmware's engine table with these nine engines, at the firmware's own engine
numbers. `src/fw/fw_libc.h` is `libc.c` without its `memset` / `memcpy` / `memcmp`.
`src/fw/fw_api.h` is what the plugin calls.

The engine parameters are made from the firmware's descriptors (labels, ranges, value names), so
a firmware update can change them. MPC projects keep a plugin's parameters by id, and automation and
Q-Links by number, so `tests/check_params.py` (run by `tools/build.py`) fails when the list differs
from `tests/params.lock`. New parameters may only be appended (then `--update`).

## Sources and licences

MultiTones is free software under the **GNU General Public License, version 3 only**
(`GPL-3.0-only`, `LICENSE`), because the code it is built from is:

- **Mini-Tone** (<https://github.com/eldontyrellcorp/Mini-Tone>) and **Mini-Vision**
  (<https://github.com/eldontyrellcorp/Mini-Vision>), by Stephane Schmitz: firmwares for the M-VAVE
  FM-1, based on **Felucca** 1.5 by Leo Kuroshita (Hügelton Instruments), GPL-3.0-only. The core
  (voices, modulation, effects, `dsp.c`, `params.c`) is Felucca's; the nine engines are the
  forks'. `firmware/mini-tone/LICENSING.md` is the firmwares' licensing note.
- The MPC Plugin SDK's framework (`mpc_plugin.h`), MIT, by inMusic Brands.

The engines are original implementations after published descriptions of instruments (Elektron's
Digitone II, Syntakt and Analog Four, Roland's n/vision). They contain no code or data of those
instruments, and their sounds and wavetables are generated (see the firmwares' READMEs).

If you distribute MultiTones (its folder, a zip, a catalog entry), you must also offer its
complete source under the same licence: this repository.

"VST" is a trademark of Steinberg Media Technologies GmbH. "MPC" and "Akai Professional" are
trademarks of inMusic Brands, Inc. "FM-1" is M-VAVE's. Elektron, Roland, Digitone, Syntakt,
Analog Four and n/vision belong to their owners. No product of theirs is affiliated with this one.

# SPDX-License-Identifier: GPL-3.0-only
"""The touch pages' layout: what tools/make_skin.py draws and what src/layout.h (written from it) tells the plugin.

COMMON: pages that show the same parameters whatever the engine, as rows of four MPC parameter names.

ENGINE PAGES: the ENGINE key's sub-pages OSC, FILTER, ENV, MORE. Each engine puts its parameters (names without its
prefix, "SWM " ...) in the places of a page; a place is also a Q-Link. The Q-Links of a page are fixed parameter
numbers, so each place has a parameter of its own, "OSC 1" .. "MORE 12" (the slots): the plugin keeps a slot equal to
the parameter the current engine has in that place (src/layout.h), and the Q-Links turn the slots.
"""

ENGINES = ["SWARM", "FMTONE", "WAVETONE", "CHIP", "DUALVCO", "ANALOG4", "WTSYNTH", "FMDRUM", "HHLAB"]
ABBR = {"SWARM": "SWM", "FMTONE": "FMT", "WAVETONE": "WVT", "CHIP": "CHP", "DUALVCO": "DVC", "ANALOG4": "AN4", "WTSYNTH": "WTS", "FMDRUM": "FDR", "HHLAB": "HHL"}

# (function key, page name, layout, rows, extras). Layouts: "screen" (the engine screen and the amp envelope, then two
# rows), "plain" (four rows). extras: ("env", rect, [A D S R], title)
COMMON = [
    (0, "PLAY", "screen", [["Engine", "Volume", "Level", "Pan"],
                           ["Attack", "Decay", "Sustain", "Release"]]),
    (0, "VOICE", "plain", [["Voice Mode", "Priority", "Voice Alloc", "Unison Det"],
                           ["Glide", "Glide Mode", "Spread", "Bend Range"],
                           ["Env>Filter", "Env>Pitch", "Env>Shape", "Env Sync"]]),
    (1, "LFO", "plain", [["LFO Wave", "LFO Rate", "LFO Sync", "LFO Trig"],
                         ["LFO Polarity", "LFO Phase", "LFO Fade", None],
                         ["LFO>Pitch", "LFO>Filter", "LFO>Shape", "LFO>Amp"]]),
    (1, "MATRIX", "plain", [["Mod1 Source", "Mod1 Dest", "Mod1 Amount", None],
                            ["Mod2 Source", "Mod2 Dest", "Mod2 Amount", None],
                            ["Mod3 Source", "Mod3 Dest", "Mod3 Amount", None],
                            ["Mod4 Source", "Mod4 Dest", "Mod4 Amount", None]]),
    (2, "SENDS", "plain", [["Distortion", "Chorus Send", "Delay Send", "Reverb Send"],
                           ["Insert", "Insert A", "Insert B", "Insert C"],
                           ["Insert Mix", None, None, None],
                           ["Slicer", "Slicer Pat", "Slicer Rate", "Slicer Depth"]]),
    (2, "BUSES", "plain", [["Delay Time", "Delay Fdbk", "Delay Color", "Delay Mix"],
                           ["Reverb Type", "Reverb Size", "Reverb Damp", None],
                           ["Chorus Rate", "Chorus Depth", None, None],
                           ["Tune", None, None, None]]),
]

ENGINE_KEY = 3
# the engine pages: name, rows, graph ("filter", "env" or None: the area above the rows)
EPAGES = [("OSC", 3, None), ("FILTER", 2, "filter"), ("ENV", 2, "env"), ("MORE", 3, None)]
NSLOTS = {name: rows * 4 for name, rows, _ in EPAGES}

E = None
EPAGE = {
    "SWARM": {
        "OSC": [["WAVE", "SWRM", "OCT", "DTN"], ["MIX", "ANIM", "NOIS", "CUT"]],
        "FILTER": [["TYPE", "CUT", "RES", "KEY"]],
    },
    "FMTONE": {
        "OSC": [["ALGO", "RAT C", "RAT A", "RAT B"], ["HARM", "DTN", "FB", "MIX"]],
        "FILTER": [["TYPE", "CUT", "RES", "KEY"]],
        "ENV": [["A ATK", "A DEC", "A END", "A LEV"], ["B ATK", "B DEC", "B END", "B LEV"]],
        "MORE": [["DEL A", "DEL B", "TRK A", "TRK B"], ["FTO A", "FTO B1", "FTO B2", E]],
    },
    "WAVETONE": {
        "OSC": [["WAV1", "PD1", "LEV1", "TUN1"], ["WAV2", "PD2", "LEV2", "TUN2"], ["TABL", "INTR", "OFS1", "OFS2"]],
        "FILTER": [["TYPE", "CUT", "RES", "KEY"]],
        "MORE": [["NTYP", "NLEV", "NCUT", "NDEC"], ["DRFT", "PHAS", E, E]],
    },
    "CHIP": {
        "OSC": [["TUNE", "WAVE", "SPD", "DEC"], ["OF2", "OF3", "OF4", "OVER"]],
        "FILTER": [["TYPE", "CUT", "RES", "KEY"]],
    },
    "DUALVCO": {
        "OSC": [["TUNE", "DET", "DEC1", "DEC2"], ["CNFG", "BEND", "BAL", "OVER"]],
        "FILTER": [["TYPE", "CUT", "RES", "KEY"]],
    },
    "ANALOG4": {
        "OSC": [["WAV1", "PW1", "TUN1", "SUB"], ["WAV2", "PW2", "TUN2", "FIN2"], ["LEV1", "LEV2", "NOIS", "SYNC"]],
        "FILTER": [["TYPE", "CUT1", "RES1", "DRV"], ["F2MD", "CUT2", "RES2", "KEY"]],
        "ENV": [["FATK", "FDEC", "FSUS", "FREL"], ["F1EN", E, E, E]],
        "MORE": [["E2AT", "E2DC", "E2AM", "E2DS"]],
    },
    "WTSYNTH": {
        "OSC": [["WAV1", "WAV2", "POS", "MIX"], ["OCT2", "RANGE", "WS", "PM"]],
        "FILTER": [["TYPE", "CUT", "RES", "KEY"], ["DRIVE", E, E, E]],
        "ENV": [["A", "D", "SUS", "REL"], ["TO POS", "TO MIX", E, E]],
    },
    "FMDRUM": {
        "OSC": [["TUNE", "SWTM", "SWDP", "ALGO"], ["WVC", "WVAB", "FB", "FOLD"], ["RTA", "RTB", "RTC", E]],
        "ENV": [["HOLD", "DECY", "ENVR", "PHSC"]],
        "MORE": [["MAC", "MBA", "MBC", E], ["TRLV", "TRSL", "TRLP", E], ["NLEV", "NDCY", "NCOL", E]],
    },
    "HHLAB": {
        "OSC": [["OSC1", "OSC2", "OSC3", "OSC4"], ["OSC5", "OSC6", "DEC", "OVER"]],
        "FILTER": [["TYPE", "CUT", "RES", "KEY"], ["TONE", "CHOK", E, E]],
    },
}

# what the graph area of FILTER and ENV shows: the filter's response (every engine), the envelope (A D S R names)
ENV_GRAPH = {"ANALOG4": (["FATK", "FDEC", "FSUS", "FREL"], "FILTER 1 ENVELOPE"),
             "WTSYNTH": (["A", "D", "SUS", "REL"], "OSC ENVELOPE   (SUS 0: attack and decay to 0)")}
# a note in the graph area or an empty row, per engine and page (text)
NOTES = {
    ("FMTONE", "ENV"): "Envelopes of the operator groups A and B: attack, decay to END (held), LEV = how much they modulate.",
    ("CHIP", "OSC"): "WAVE: SINE..NOISE static, ANIM / PWM change at the arpeggio's speed, .TRI..TBL3 tables, P1%..P99% pulse width.  "
                     "SPD: the arpeggio's speed (S..Hz: once, then holds).  OF2..OF4: notes added to the root (0 ends the list).",
    ("WAVETONE", "MORE"): "The noise generator: type, level, its own low-pass and decay.  DRFT: random pitch drift.  PHAS: oscillators reset (RST) or free.",
    ("ANALOG4", "MORE"): "Envelope 2: attack, decay, amount, destination (pitch up / down, pulse widths, filter 2).",
    ("FMDRUM", "FILTER"): "FMDRUM has no filter. Its FM routing, set by ALGO (OSC):\n"
                          "STCK\tB > A > C\tthe amounts MBA, MAC\n"
                          "PARA\tA + B > C\tMAC, MBC\n"
                          "SPLT\tB > A,  B > C  (out C + A)\tMBA, MBC\n"
                          "FULL\tB > A > C,  B > C\tall three\n"
                          "\n"
                          "RTA RTB RTC (OSC): the operators' ratios: 0 = x1, 16 = x2, 32 = x3 ..;  below 0: -16 = x0.5.\n"
                          "MORE: the FM amounts MAC MBA MBC;  the transient: TRLV its level, TRSL one of 62 (clicks, rims, woods, metals, "
                          "claps, zaps), TRLP its low-pass;  the noise: NLEV, NDCY its decay, NCOL red .. white .. lo-fi.",
    ("HHLAB", "OSC"): "Six square oscillators, summed, then a band-pass (TONE, on FILTER) and a high-pass an octave under it: the metal.  "
                       "OSC1..OSC6: their pitches at C4 (the keys move all six); the presets' 202 298 370 523 546 807 Hz: the classic analog hat's six, within 2 %.  "
                       "DEC: the hit's decay (it plays its own: a key-off does not stop it).  OVER: overdrive.  CHOK (FILTER): a new hit ends the ringing ones.",
    ("FMDRUM", "ENV"): "The body: HOLD at full, then DECY.  ENVR: how much the FM amounts fall with it (brightness with loudness).  "
                       "PHSC: C's start phase.  A drum plays its own envelopes: the PLAY page's ADSR does not shape it; a key-off does not stop it.",
}


def slots():
    """[(page, place)] in parameter order: OSC 1..12, FILTER 1..8, ENV 1..8, MORE 1..12"""
    return [(name, i) for name, rows, _ in EPAGES for i in range(rows * 4)]


def engine_slot_names(engine):
    """the MPC parameter names engine has in each slot (None: none there)"""
    out = []
    for name, rows, _ in EPAGES:
        grid = EPAGE[engine].get(name, [])
        for r in range(rows):
            for c in range(4):
                lab = grid[r][c] if r < len(grid) and c < len(grid[r]) else None
                out.append(None if lab is None else ABBR[engine] + " " + lab)
    return out


def slot_param_name(page, i):
    return "%s %d" % (page, i + 1)

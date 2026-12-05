// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Stephane Schmitz
//
// The firmware core as the plugin sees it (core.cpp builds it).
//
// The core is the audio side of the Mini-Tone firmware for the M-VAVE FM-1 (voices, envelopes, LFO,
// modulation matrix, distortion, INSERT, SLICER, chorus, delay, reverb), with the SWARM, FMTONE,
// WAVETONE, CHIP, DUALVCO and ANALOG4 engines, and Mini-Vision's WTSYNTH. It runs at 44.1 kHz in
// blocks of 32 stereo frames, in fixed point, as on the FM-1. Of its six parts only the first one
// plays: a MultiTones instance is one part.
//
// The firmware keeps its state in file-level statics. core.cpp therefore compiles it kCopies times,
// each copy in a namespace of its own, and a plugin instance claims one copy for its lifetime. One
// more copy (not claimable) answers the metadata questions below.
#pragma once

#include <cstdint>

namespace mtcore {

constexpr int kRate = 44100;     // the firmware's FS
constexpr int kBlock = 32;       // the firmware's CTL: frames per block
constexpr int kCopies = 16;      // plugin instances that can play at the same time

// Track parameter ids (core.h P_*) the plugin uses; core.cpp checks them against the firmware's.
enum Track {
    T_LEVEL = 0, T_ATK = 1, T_DEC = 2, T_SUS = 3, T_REL = 4,
    T_ED_FLT = 5, T_ED_PIT = 6, T_ED_SHP = 7,
    T_LRATE = 9, T_LWAVE = 10, T_LPHASE = 11, T_LFADE = 12,
    T_LD_PIT = 13, T_LD_FLT = 14, T_LD_SHP = 15, T_LD_AMP = 16,
    T_DIST = 33, T_CHOR = 34, T_DLY = 35, T_REV = 36,
    T_VOICE = 37, T_GLIDE = 38, T_PAN = 39, T_MUTE = 40,
    T_GLMODE = 41, T_PRIO = 42, T_ALLOC = 43, T_DETUNE = 44,
    T_SLCR = 45, T_SLPAT = 46, T_SLRATE = 47, T_SLDEPTH = 48,
    T_M1SRC = 49,                               // 4 slots of SRC, DST, AMT: T_M1SRC + 3 k + 0..2
    T_SLOT0 = 61,                               // the 20 operator slots P_FM1_ATK .. P_FM4_LEVEL
    T_LSYNC = 91, T_LTRIG = 92, T_LPOL = 93,
    T_SPRD = 95, T_ITYPE = 96, T_IA = 97, T_IB = 98, T_IC = 99, T_IMIX = 100,
    T_FTYPE = 101, T_ESYNC = 102,
    T_E0 = 103,                                 // the engine's eight EDIT parameters
    T_COUNT = 111
};
constexpr int kSlots = 20;

// Global parameter ids (core.h G_*).
enum Global {
    G_BPM = 0, G_TUNE = 3,
    G_DTIME = 4, G_DFDBK = 5, G_DCOLOR = 6, G_DMIX = 7,
    G_RSIZE = 8, G_RDAMP = 9, G_CRATE = 10, G_CDEPTH = 11,
    G_RTYPE = 24, G_COUNT = 27
};

// One copy of the core. Every call but none is for the audio thread of the instance that claimed it.
struct Api {
    void (*reset)();                            // as at power-on: no voice, FX buffers silent, defaults
    void (*setTrack)(int id, int value);        // part 1's parameter (Track)
    void (*setGlobal)(int id, int value);       // Global
    void (*setEngine)(int number);              // the engine (firmware number) plays at once; voices cut
    void (*noteOn)(int note, int velocity);
    void (*noteOff)(int note);
    void (*allOff)();                           // release every note
    void (*bend)(int q8);                       // pitch bend, semitones x 256
    void (*controllers)(int wheel, int aftertouch, int expression);   // 0..127 (the matrix's MODW, AT, EXPR)
    void (*block)(int32_t* out);                // kBlock frames, stereo interleaved, 16-bit full scale
    int (*voices)();                            // voices sounding
};

const Api* claim();                             // a free copy, reset; nullptr when all kCopies are in use
void release(const Api* api);

// ---- metadata (any thread but the audio one; the calls are serialised inside)
struct Desc {
    const char* label = nullptr;                // nullptr: the engine does not use this slot
    int fmt = 0, min = 0, max = 0, def = 0;
    const char* const* names = nullptr;         // value names (min..max) of an enum
    const char* unit = nullptr;
    bool isEnum = false;
};

constexpr int kEngines = 9;
constexpr int kEnginesV1 = 7;                   // the engines of MultiTones 1.0; FMDRUM (7), HHLAB (8) came after: their parameters are appended
int engineNumber(int k);                        // k: the plugin's order (SWARM .. WTSYNTH) -> firmware number
const char* engineName(int k);
Desc editDesc(int k, int i);                    // EDIT i (0..7)
Desc slotDesc(int k, int s);                    // operator slot s (0..19), label nullptr if unused
int filterTypes(int k);                         // TYPE (P_FTYPE): how many filter types the engine has
const char* filterTypeName(int k, int i);
Desc trackDesc(int id);                         // the firmware's TP[id]
Desc globalDesc(int id);                        // GP[id]
Desc insertDesc(int type, int k);               // INSERT A, B, C (k) as TYPE names them
Desc envSyncDesc(int k);                        // ATK, DEC, REL (k 0..2) with ENV SYNC on
int numPresets(int k);
const char* presetName(int k, int i);
// The sound preset i of engine k sets (ui.c apply_preset_to), from the defaults: every track parameter.
void presetValues(int k, int i, int16_t out[T_COUNT]);
// WTSYNTH's wavetable i (1..63): its name (Mini-Vision's nvision_wt.h NV_NAME).
const char* wtTableName(int i);
// FMDRUM's transient for TRSL v (0..127): its name (Mini-Tone's felucca_transients.h TR_NAME, v x 62 / 128).
const char* transientName(int v);
// "value unit" as the FM-1 shows it (params.c param_format).
void format(const Desc& d, int value, char* out, int size);

}  // namespace mtcore

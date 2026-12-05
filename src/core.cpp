// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Stephane Schmitz
//
// The firmware core, compiled as C++ (the SDK builds src/*.cpp), kCopies + 1 times: see core.h.
// The firmware files in ../firmware are the firmwares' own, unchanged (tools/import_firmware.py);
// src/fw/ has what MultiTones adds around them.

#include "core.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"

#define __attribute__(x)                 // the firmware's section and inlining hints (the FM-1's linker script)
#define _Static_assert static_assert
#define FELUCCA_FMDRUM 1                 // the engine numbers up to HHLAB (25: core.h's chain of switches); engines_mt.c
#define FELUCCA_SID 1                    // builds only the nine MultiTones plays (BRAIDS, TB303, TR808, SID: ENG_GONE)
#define FELUCCA_BRAIDS 1
#define FELUCCA_TB303 1
#define FELUCCA_TR808 1
#define FELUCCA_HHLAB 1

// The generated tables are constants: once for all the copies.
#include "../firmware/mini-tone/felucca_tables.h"
#include "../firmware/mini-vision/nvision_wt.h"
#include "../firmware/mini-tone/felucca_transients.h"   // FMDRUM's transients (40 kB)

namespace mt0 {
#include "fw/core_copy.inc"
}
namespace mt1 {
#include "fw/core_copy.inc"
}
namespace mt2 {
#include "fw/core_copy.inc"
}
namespace mt3 {
#include "fw/core_copy.inc"
}
namespace mt4 {
#include "fw/core_copy.inc"
}
namespace mt5 {
#include "fw/core_copy.inc"
}
namespace mt6 {
#include "fw/core_copy.inc"
}
namespace mt7 {
#include "fw/core_copy.inc"
}
namespace mt8 {
#include "fw/core_copy.inc"
}
namespace mt9 {
#include "fw/core_copy.inc"
}
namespace mt10 {
#include "fw/core_copy.inc"
}
namespace mt11 {
#include "fw/core_copy.inc"
}
namespace mt12 {
#include "fw/core_copy.inc"
}
namespace mt13 {
#include "fw/core_copy.inc"
}
namespace mt14 {
#include "fw/core_copy.inc"
}
namespace mt15 {
#include "fw/core_copy.inc"
}
namespace mtmeta {                       // the metadata copy (never plays)
#include "fw/core_copy.inc"
}

#pragma GCC diagnostic pop
#pragma clang diagnostic pop

namespace mtcore {

// core.h's ids are the firmware's
namespace m = mtmeta;
static_assert(T_LEVEL == m::P_LEVEL && T_ATK == m::P_ATK && T_REL == m::P_REL && T_ED_FLT == m::P_ED_FLT && T_ED_SHP == m::P_ED_SHP, "ids");
static_assert(T_LRATE == m::P_LRATE && T_LFADE == m::P_LFADE && T_LD_PIT == m::P_LD_PIT && T_LD_AMP == m::P_LD_AMP, "ids");
static_assert(T_DIST == m::P_DIST && T_REV == m::P_REV && T_VOICE == m::P_VOICE && T_PAN == m::P_PAN && T_MUTE == m::P_MUTE, "ids");
static_assert(T_GLMODE == m::P_GLMODE && T_DETUNE == m::P_DETUNE && T_SLCR == m::P_SLCR && T_SLDEPTH == m::P_SLDEPTH, "ids");
static_assert(T_M1SRC == m::P_M1SRC && T_M1SRC + 11 == m::P_M4AMT && T_SLOT0 == m::P_FM1_ATK && T_SLOT0 + kSlots - 1 == m::P_FM4_LEVEL, "ids");
static_assert(T_LSYNC == m::P_LSYNC && T_LPOL == m::P_LPOL && T_SPRD == m::P_SPRD && T_ITYPE == m::P_ITYPE && T_IMIX == m::P_IMIX, "ids");
static_assert(T_FTYPE == m::P_FTYPE && T_ESYNC == m::P_ESYNC && T_E0 == m::P_E0 && T_COUNT == m::P_COUNT, "ids");
static_assert(G_BPM == m::G_BPM && G_TUNE == m::G_TUNE && G_DTIME == m::G_DTIME && G_DMIX == m::G_DMIX, "ids");
static_assert(G_RSIZE == m::G_RSIZE && G_CDEPTH == m::G_CDEPTH && G_RTYPE == m::G_RTYPE && G_COUNT == m::G_COUNT, "ids");
static_assert(kRate == FS && kBlock == CTL, "the firmware's rate and block");

// ---------------------------------------------------------------- the copies
static const Api* const kApis[kCopies] = {
    &mt0::api, &mt1::api, &mt2::api, &mt3::api, &mt4::api, &mt5::api, &mt6::api, &mt7::api,
    &mt8::api, &mt9::api, &mt10::api, &mt11::api, &mt12::api, &mt13::api, &mt14::api, &mt15::api,
};
static std::atomic<bool> inUse[kCopies];

const Api* claim()
{
    for (int i = 0; i < kCopies; ++i)
    {
        bool expected = false;
        if (inUse[i].compare_exchange_strong(expected, true))
        {
            kApis[i]->reset();
            return kApis[i];
        }
    }
    return nullptr;
}

void release(const Api* api)
{
    for (int i = 0; i < kCopies; ++i)
        if (kApis[i] == api) inUse[i].store(false);
}

// ---------------------------------------------------------------- metadata
static std::mutex metaLock;
static bool metaReady = false;
static void metaInit()                    // (under metaLock)
{
    if (!metaReady) { m::mt_reset(); metaReady = true; }
}

static const int kNumber[kEngines] = {14, 15, 16, 19, 20, 21, 13, 17, 25};   // SWARM FMTONE WAVETONE CHIP DUALVCO ANALOG4 WTSYNTH FMDRUM HHLAB

// WTSYNTH's filter types: Mini-Vision's params.c N_FTYPE (that file is not part of the build: it is Mini-Vision's
// whole parameter table; Mini-Tone's has LP BP HP, which the other six engines use)
static const char* const kWtFilter[] = {"LP12", "BP12", "HP12", "LP24", "BP24", "HP24", "LP.R", "LP.M", "LP.S"};

static Desc toDesc(const m::param_desc_t* d)
{
    Desc r;
    if (d == nullptr || d->label == nullptr) return r;
    r.label = d->label;
    r.fmt = d->fmt;
    r.min = d->min;
    r.max = d->max;
    r.def = d->def;
    r.names = d->names;
    r.unit = d->unit;
    r.isEnum = d->fmt == m::F_ENUM;
    return r;
}

static const m::engine_t* eng(int k) { return m::ENGINES[kNumber[k < 0 || k >= kEngines ? 0 : k]]; }

int engineNumber(int k) { return kNumber[k < 0 || k >= kEngines ? 0 : k]; }
const char* engineName(int k) { return eng(k)->name; }
Desc editDesc(int k, int i) { return toDesc(i >= 0 && i < 8 ? &eng(k)->edit[i] : nullptr); }
Desc slotDesc(int k, int s)
{
    const m::engine_t* e = eng(k);
    if (s < 0 || s >= kSlots || e->tdesc == nullptr) return Desc();
    return toDesc(e->tdesc((uint32_t)(T_SLOT0 + s)));
}
int filterTypes(int k) { return engineNumber(k) == 13 ? 9 : engineNumber(k) == 17 ? 0 : 3; }   // (FMDRUM: no filter)
const char* filterTypeName(int k, int i)
{
    if (engineNumber(k) == 13) return kWtFilter[i < 0 ? 0 : i > 8 ? 8 : i];
    return m::TP[m::P_FTYPE].names[i < 0 ? 0 : i > 2 ? 2 : i];
}
Desc trackDesc(int id) { return toDesc(id >= 0 && id < T_COUNT ? &m::TP[id] : nullptr); }
Desc globalDesc(int id) { return toDesc(id >= 0 && id < G_COUNT ? &m::GP[id] : nullptr); }
Desc insertDesc(int type, int k) { return toDesc(m::ins_desc(type, (uint32_t)(k < 0 ? 0 : k > 2 ? 2 : k))); }
Desc envSyncDesc(int k) { return toDesc(&m::ESYNC_DESC[k < 0 ? 0 : k > 2 ? 2 : k]); }
int numPresets(int k) { return eng(k)->npresets; }
const char* presetName(int k, int i)
{
    const m::engine_t* e = eng(k);
    return i >= 0 && i < e->npresets ? e->presets[i].name : "";
}

const char* transientName(int v) { return TR_NAME[(v < 0 ? 0 : v > 127 ? 127 : v) * TR_N / 128]; }

const char* wtTableName(int i) { return NV_NAME[i < 1 ? 0 : i > NV_NTAB ? NV_NTAB - 1 : i - 1]; }

void presetValues(int k, int i, int16_t out[T_COUNT])
{
    std::lock_guard<std::mutex> g(metaLock);
    metaInit();
    for (int j = 0; j < T_COUNT; ++j) m::trk[0].p[j] = j < m::P_E0 ? m::TP[j].def : 0;
    m::mt_preset((uint32_t)engineNumber(k), (uint32_t)i);
    std::memcpy(out, m::trk[0].p, sizeof(int16_t) * T_COUNT);
}

void format(const Desc& d, int value, char* out, int size)
{
    if (out == nullptr || size <= 0) return;
    out[0] = 0;
    if (d.label == nullptr) return;
    std::lock_guard<std::mutex> g(metaLock);       // (param_format keeps a static)
    m::param_desc_t pd = {d.label, (uint8_t)d.fmt, (int16_t)d.min, (int16_t)d.max, (int16_t)d.def, d.names, d.unit};
    char val[32] = {0};
    const char* unit = "";
    m::param_format(&pd, value, val, &unit);
    if (unit != nullptr && unit[0]) std::snprintf(out, (size_t)size, "%s %s", val, unit);
    else std::snprintf(out, (size_t)size, "%s", val);
}

}  // namespace mtcore

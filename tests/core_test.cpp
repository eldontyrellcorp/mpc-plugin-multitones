// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Stephane Schmitz
//
// Tests of the plugin's core (src/core.cpp), without the MPC:
//   core_test [REFDIR]
// 1. every factory sound plays the notes of render_seq.h; with REFDIR (firmware_ref.c's renders of the
//    firmwares themselves) each one must be the firmware's output sample for sample
// 2. a copy used again (a new instance) renders as a fresh one: the reset leaves nothing behind
// 3. two copies rendering at once render as each alone: the copies share no state
// 4. the voices end after the release; the tails decay to silence
// 5. the engines' cost per block (this computer: a ratio for the MPC)
#include "core.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace mtcore;

#define SEQ_NO_FIRMWARE
#include "render_seq.h"

static int bad = 0;
static void check(const std::string& what, bool ok)
{
    if (!ok || getenv("VERBOSE")) std::printf("core: %-90s %s\n", what.c_str(), ok ? "ok" : "FAIL");
    bad += !ok;
}

static void load(const Api* a, int k, int pi)
{
    int16_t p[T_COUNT];
    presetValues(k, pi, p);
    a->setEngine(engineNumber(k));
    for (int i = 0; i < T_COUNT; ++i) a->setTrack(i, p[i]);
    a->setGlobal(G_RTYPE, 0);         // ROOM, as hostsim.c's renders (the FM-1 powers on with HALL)
}

static void events(const Api* a, uint32_t b)
{
    for (size_t i = 0; i < SEQ_N; ++i)
    {
        if (SEQ[i].block != b) continue;
        switch (SEQ[i].type)
        {
            case SE_ON: a->noteOn(SEQ[i].a, SEQ[i].b); break;
            case SE_OFF: a->noteOff(SEQ[i].a); break;
            case SE_BEND: a->bend(SEQ[i].a); break;
            case SE_WHEEL: a->controllers(SEQ[i].a, 0, 127); break;
        }
    }
}

static std::vector<int16_t> render(const Api* a, int k, int pi, uint32_t blocks = SEQ_BLOCKS)
{
    std::vector<int16_t> out;
    int32_t o[2 * kBlock];
    load(a, k, pi);
    for (uint32_t b = 0; b < blocks; ++b)
    {
        events(a, b);
        a->block(o);
        for (int i = 0; i < 2 * kBlock; ++i) out.push_back((int16_t)(o[i] > 32767 ? 32767 : o[i] < -32768 ? -32768 : o[i]));
    }
    return out;
}

static double rms(const std::vector<int16_t>& v, size_t from, size_t to)
{
    double s = 0;
    for (size_t i = from; i < to && i < v.size(); ++i) s += (double)v[i] * v[i];
    return std::sqrt(s / (double)(to > from ? to - from : 1));
}

int main(int argc, char** argv)
{
    const char* ref = argc > 1 ? argv[1] : nullptr;
    int compared = 0, exact = 0;

    // 1. every sound, against the firmware
    const Api* a = claim();
    check("a copy can be claimed", a != nullptr);
    if (!a) return 1;
    for (int k = 0; k < kEngines; ++k)
        for (int pi = 0; pi < numPresets(k); ++pi)
        {
            a->reset();
            std::vector<int16_t> v = render(a, k, pi);
            const std::string name = std::string(engineName(k)) + " " + presetName(k, pi);
            int peak = 0;
            for (int16_t x : v) peak = std::abs((int)x) > peak ? std::abs((int)x) : peak;
            check(name + ": sounds", peak > 1000);
            if (!ref) continue;
            char path[512];
            std::snprintf(path, sizeof path, "%s/%d-%d.raw", ref, engineNumber(k), pi);
            FILE* f = std::fopen(path, "rb");
            if (!f) continue;
            std::vector<int16_t> r(v.size());
            const size_t got = std::fread(r.data(), 2, r.size(), f);
            std::fclose(f);
            ++compared;
            size_t first = v.size();
            double maxd = 0;
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double d = std::fabs((double)v[i] - (i < got ? r[i] : 0));
                if (d > 0 && first == v.size()) first = i;
                if (d > maxd) maxd = d;
            }
            const bool same = got == v.size() && first == v.size();
            exact += same;
            char msg[160];
            if (same) std::snprintf(msg, sizeof msg, "%s: the firmware's output, sample for sample", name.c_str());
            else std::snprintf(msg, sizeof msg, "%s: differs from the firmware from frame %zu (max %.0f)", name.c_str(), first / 2, maxd);
            check(msg, same);
        }
    if (ref) std::printf("core: %d of %d sounds the firmware's output exactly\n", exact, compared);

    // 2. a copy used again renders as a fresh one
    {
        a->reset();
        std::vector<int16_t> fresh = render(a, 4, 1);            // DUALVCO FM BELL
        release(a);
        const Api* b = claim();                                  // the same copy (the first free one)
        render(b, 2, 3, 900);                                    // WAVETONE, reverb tails, delay ...
        release(b);
        const Api* c = claim();
        check("the copy is claimed again", c == a);
        std::vector<int16_t> again = render(c, 4, 1);
        check("a copy used again renders as a fresh one (bit for bit)", again == fresh);
        a = c;
    }

    // 3. two copies at once
    {
        const Api* b = claim();
        check("a second copy", b != nullptr && b != a);
        a->reset();
        std::vector<int16_t> alone = render(a, 0, 4);            // SWARM HOOVER
        a->reset();
        b->reset();
        load(a, 0, 4);
        load(b, 6, 2);                                           // WTSYNTH FM BELLS
        std::vector<int16_t> va, vb;
        int32_t o[2 * kBlock];
        for (uint32_t blk = 0; blk < SEQ_BLOCKS; ++blk)
        {
            events(a, blk);
            events(b, blk);
            a->block(o);
            for (int i = 0; i < 2 * kBlock; ++i) va.push_back((int16_t)(o[i] > 32767 ? 32767 : o[i] < -32768 ? -32768 : o[i]));
            b->block(o);
        }
        check("two copies rendering at once: each as it is alone", va == alone);
        int n = 2;
        const Api* more[kCopies];
        int got = 0;
        while ((more[got] = claim()) != nullptr) ++got;
        check("kCopies copies in all, then none", got + n == kCopies);
        for (int i = 0; i < got; ++i) release(more[i]);
        release(b);
    }

    // 4. the voices end, the tails die out
    for (int k = 0; k < kEngines; ++k)
    {
        a->reset();
        std::vector<int16_t> v = render(a, k, 0, SEQ_BLOCKS + 5000);
        check(std::string(engineName(k)) + ": no voice 3.6 s after the last note-off", a->voices() == 0);
        check(std::string(engineName(k)) + ": the tail is silent after 3.6 s", rms(v, v.size() - 2 * 4410, v.size()) < 2.0);
    }

    // 5. cost
    {
        int32_t o[2 * kBlock];
        for (int k = 0; k < kEngines; ++k)
        {
            a->reset();
            load(a, k, 0);
            a->setTrack(T_REL, 127);
            a->setTrack(T_VOICE, 0);                             // POLY: as many voices as the engine plays
            for (int nt = 0; nt < 8; ++nt) a->noteOn(48 + 3 * nt, 100);
            const int blocks = 4000;
            const auto t0 = std::chrono::steady_clock::now();
            for (int b2 = 0; b2 < blocks; ++b2) a->block(o);
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / blocks;
            std::printf("core: %-9s %d voices: %5.1f us a block of 32 frames (%.2f %% of real time on this computer)\n",
                        engineName(k), a->voices(), us, us / (1e6 * kBlock / kRate) * 100.0);
        }
    }
    release(a);
    std::printf("core: %s (%d failures)\n", bad ? "FAIL" : "all ok", bad);
    return bad ? 1 : 0;
}

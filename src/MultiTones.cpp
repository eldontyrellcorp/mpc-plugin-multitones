// MultiTones - seven synth engines of the Mini-Tone and Mini-Vision firmwares (M-VAVE FM-1) for the
// Akai MPC, by Stephane Schmitz
//
// SPDX-License-Identifier: GPL-3.0-only
//
// The sound is the firmwares' own code, compiled unchanged (core.h, core.cpp, ../firmware): one part
// of the Mini-Tone core, which plays one engine at a time:
//   SWARM     seven-oscillator super-saw cluster              (Mini-Tone)
//   FMTONE    four-operator FM, operators C A B1 B2           (Mini-Tone)
//   WAVETONE  two wavetable oscillators, phase distortion     (Mini-Tone)
//   CHIP      chip waves and a fast arpeggiator               (Mini-Tone)
//   DUALVCO   two oscillators: mix, ring, FM, bend, drive     (Mini-Tone)
//   ANALOG4   two oscillators, sub, noise, two filters        (Mini-Tone)
//   WTSYNTH   two wavetable layers, wave shaper, 9 filters    (Mini-Vision)
// Around the engine, as on the FM-1: the amp envelope, the LFO, the modulation matrix, POLY / MONO /
// LEGATO / UNISON with glide, then distortion, the INSERT, the SLICER, pan, and the chorus, delay and
// reverb buses. The core runs at 44.1 kHz in blocks of 32 frames (resampled when the MPC runs at
// another rate). The FM-1's sequencer, arpeggiator, chord keys and scales are not part of it.
//
// Bridge:
//   MPC parameters  --syncParams(), audio thread, every process call-->  the part's parameters
//   MIDI notes, bend, wheel, aftertouch, expression, sustain  -->  the part
//   core: 32 frames, 16-bit fixed point  -->  float, Volume, resampler  -->  MPC
//
// The MPC's parameters are the only state (the framework's chunk). Each engine has parameters of its
// own (its eight EDIT values, the operator slots it names, its filter TYPE), so switching ENGINE keeps
// every engine's sound; the common ones (envelope, LFO, voice, sends, INSERT, matrix, SLICER) belong to
// the part; the effect buses (delay, reverb, chorus) and TUNE are the FM-1's global settings. A program
// is one of the engines' factory sounds: it sets the engine, its parameters and the sound's common
// ones, as the FM-1 loads a sound; the buses, Level, Pan, the SLICER, Volume and Bend Range stay.
//
// Parameter order is permanent (the SDK's "identity is permanent" rule): only append. The engine
// parameters are made from the firmware's descriptors; tests/params.lock holds the list, and
// tests/run.sh fails when a firmware update would change it.

#include "mpc_plugin.h"

#include "core.h"
#include "layout.h"
#include "trace.h"

#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

using namespace mtcore;

// set while this thread runs process() (for the trace)
thread_local bool tInAudio = false;

// The engines' short names for the MPC's parameter list.
const char* const kEngAbbr[kEngines] = {"SWM", "FMT", "WVT", "CHP", "DVC", "AN4", "WTS", "FDR", "HHL"};
const char* const kEngId[kEngines] = {"swarm", "fmtone", "wavetone", "chip", "dualvco", "analog4", "wtsynth", "fmdrum", "hhlab"};

// FMTONE names its two envelopes' slots alike (ATK DEC END DEL LEV): A's are slots 0..4, B's 5..9.
std::string slotLabel(int k, int s, const char* label)
{
    if (engineNumber(k) == 15 && s < 10 && std::strncmp(label, "DEL", 3) != 0) return std::string(s < 5 ? "A " : "B ") + label;
    return label;
}

std::string idOf(const std::string& s)
{
    std::string r;
    for (char c : s)
    {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) r += c;
        else if (c >= 'A' && c <= 'Z') r += (char)(c - 'A' + 'a');
        else if (c == '+') r += "p";
        else if (!r.empty() && r.back() != '_') r += '_';
    }
    while (!r.empty() && r.back() == '_') r.pop_back();
    return r;
}

// The common parameters: firmware id, MPC id, MPC name.
struct Common { int id; const char* key; const char* name; };
const Common kTrackParams[] = {
    {T_LEVEL, "level", "Level"},
    {T_PAN, "pan", "Pan"},
    {T_ATK, "attack", "Attack"},
    {T_DEC, "decay", "Decay"},
    {T_SUS, "sustain", "Sustain"},
    {T_REL, "release", "Release"},
    {T_ESYNC, "env_sync", "Env Sync"},
    {T_ED_FLT, "env_filter", "Env>Filter"},
    {T_ED_PIT, "env_pitch", "Env>Pitch"},
    {T_ED_SHP, "env_shape", "Env>Shape"},
    {T_LRATE, "lfo_rate", "LFO Rate"},
    {T_LWAVE, "lfo_wave", "LFO Wave"},
    {T_LSYNC, "lfo_sync", "LFO Sync"},
    {T_LTRIG, "lfo_trig", "LFO Trig"},
    {T_LPOL, "lfo_pol", "LFO Polarity"},
    {T_LPHASE, "lfo_phase", "LFO Phase"},
    {T_LFADE, "lfo_fade", "LFO Fade"},
    {T_LD_PIT, "lfo_pitch", "LFO>Pitch"},
    {T_LD_FLT, "lfo_filter", "LFO>Filter"},
    {T_LD_SHP, "lfo_shape", "LFO>Shape"},
    {T_LD_AMP, "lfo_amp", "LFO>Amp"},
    {T_VOICE, "voice_mode", "Voice Mode"},
    {T_GLIDE, "glide", "Glide"},
    {T_GLMODE, "glide_mode", "Glide Mode"},
    {T_PRIO, "priority", "Priority"},
    {T_ALLOC, "alloc", "Voice Alloc"},
    {T_DETUNE, "unison_det", "Unison Det"},
    {T_SPRD, "spread", "Spread"},
    {T_DIST, "dist", "Distortion"},
    {T_CHOR, "chorus_send", "Chorus Send"},
    {T_DLY, "delay_send", "Delay Send"},
    {T_REV, "reverb_send", "Reverb Send"},
    {T_ITYPE, "ins_type", "Insert"},
    {T_IA, "ins_a", "Insert A"},
    {T_IB, "ins_b", "Insert B"},
    {T_IC, "ins_c", "Insert C"},
    {T_IMIX, "ins_mix", "Insert Mix"},
    {T_SLCR, "slicer", "Slicer"},
    {T_SLPAT, "slicer_pat", "Slicer Pat"},
    {T_SLRATE, "slicer_rate", "Slicer Rate"},
    {T_SLDEPTH, "slicer_depth", "Slicer Depth"},
    {T_M1SRC + 0, "m1_src", "Mod1 Source"}, {T_M1SRC + 1, "m1_dst", "Mod1 Dest"}, {T_M1SRC + 2, "m1_amt", "Mod1 Amount"},
    {T_M1SRC + 3, "m2_src", "Mod2 Source"}, {T_M1SRC + 4, "m2_dst", "Mod2 Dest"}, {T_M1SRC + 5, "m2_amt", "Mod2 Amount"},
    {T_M1SRC + 6, "m3_src", "Mod3 Source"}, {T_M1SRC + 7, "m3_dst", "Mod3 Dest"}, {T_M1SRC + 8, "m3_amt", "Mod3 Amount"},
    {T_M1SRC + 9, "m4_src", "Mod4 Source"}, {T_M1SRC + 10, "m4_dst", "Mod4 Dest"}, {T_M1SRC + 11, "m4_amt", "Mod4 Amount"},
};
const Common kGlobalParams[] = {
    {G_DTIME, "dly_time", "Delay Time"},
    {G_DFDBK, "dly_fdbk", "Delay Fdbk"},
    {G_DCOLOR, "dly_color", "Delay Color"},
    {G_DMIX, "dly_mix", "Delay Mix"},
    {G_RTYPE, "rev_type", "Reverb Type"},
    {G_RSIZE, "rev_size", "Reverb Size"},
    {G_RDAMP, "rev_damp", "Reverb Damp"},
    {G_CRATE, "cho_rate", "Chorus Rate"},
    {G_CDEPTH, "cho_depth", "Chorus Depth"},
    {G_TUNE, "tune", "Tune"},
};

// A factory sound: its engine and every track value it sets (core.h presetValues).
struct Sound { int engine; std::string name; int16_t p[T_COUNT]; };
std::vector<Sound> gSounds;
std::once_flag gSoundsOnce;
void buildSounds()
{
    std::call_once(gSoundsOnce, [] {
        for (int k = 0; k < kEngines; ++k)
            for (int i = 0; i < numPresets(k); ++i)
            {
                Sound s;
                s.engine = k;
                s.name = std::string(engineName(k)) + " " + presetName(k, i);
                presetValues(k, i, s.p);
                gSounds.push_back(s);
            }
    });
}

// ui.c param_kept: what a sound load leaves as it is (of the parameters here: Level, Pan, the SLICER)
bool keptBySound(int id) { return id == T_LEVEL || id == T_PAN || (id >= T_SLCR && id <= T_SLDEPTH); }

// Cubic (Catmull-Rom) resampling of the core's 44.1 kHz to the MPC's rate.
struct Resampler
{
    double step = 1.0, pos = 0.0;     // core frames per output frame; the position past hist[1]
    float hist[4][2] = {};            // the last four core frames
    void setRate(double hostRate)
    {
        step = (double)kRate / (hostRate > 0 ? hostRate : (double)kRate);
        pos = 0.0;
        std::memset(hist, 0, sizeof(hist));
    }
    bool passThrough() const { return std::fabs(step - 1.0) < 1e-9; }
    void push(float l, float r)
    {
        for (int i = 0; i < 3; ++i) { hist[i][0] = hist[i + 1][0]; hist[i][1] = hist[i + 1][1]; }
        hist[3][0] = l;
        hist[3][1] = r;
    }
    float at(int c) const
    {
        const float t = (float)pos;
        const float y0 = hist[0][c], y1 = hist[1][c], y2 = hist[2][c], y3 = hist[3][c];
        const float a = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
        const float b = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float cc = -0.5f * y0 + 0.5f * y2;
        return ((a * t + b) * t + cc) * t + y1;
    }
};

}  // namespace

class MultiTones : public mpc::Plugin
{
public:
    MultiTones() : mpc::Plugin(makeInfo())
    {
        buildSounds();
        const Sound& init = gSounds[0];          // the default sound: SWARM SUPER LEAD

        add({Slot::Volume, 0, -1}, mpc::floatParam("volume", "Volume", -24.0f, 6.0f, 0.0f, "dB", 1));
        {
            std::vector<std::string> names;
            for (int k = 0; k < kEngines; ++k) names.push_back(engineName(k));
            idxEngine_ = add({Slot::Engine, 0, -1}, mpc::choiceParam("engine", "Engine", names, init.engine));
        }
        idxBend_ = add({Slot::Bend, 0, -1}, mpc::intParam("bend_range", "Bend Range", 0, 24, 2, "st"));
        for (const Common& c : kTrackParams)
        {
            const Desc d = trackDesc(c.id);
            const int j = add({Slot::Track, c.id, -1}, paramOf(c.key, c.name, d, keptBySound(c.id) ? d.def : init.p[c.id]));
            if (c.id == T_ITYPE) idxIType_ = j;
            if (c.id == T_ESYNC) idxESync_ = j;
        }
        for (const Common& c : kGlobalParams)
        {
            const Desc d = globalDesc(c.id);
            add({Slot::Global, c.id, -1}, paramOf(c.key, c.name, d, d.def));
        }
        // each engine of MultiTones 1.0: EDIT 1..8, its filter TYPE, the operator slots it names (the defaults: its
        // first sound). The engines added since are appended at the end (addEngine below)
        for (int k = 0; k < kEnginesV1; ++k) addEngine(k);
        // the places of the ENGINE pages (layout.h): each one the parameter the current engine has there
        firstPlace_ = numParams();
        for (int s = 0; s < layout::kPlaces; ++s)
        {
            mpc::Param p = mpc::floatParam(layout::kPlaceIds[s], layout::kPlaceNames[s], 0.0f, 1.0f, 0.0f, "", 3);
            add({Slot::Place, s, -1}, p);
        }
        {
            // what the screen shows as the engine (its LCD, the ENGINE pages' controls and buttons): set by the plugin
            std::vector<std::string> names;
            for (int k = 0; k < kEngines; ++k) names.push_back(engineName(k));
            mpc::Param p = mpc::choiceParam("engine_view", "Engine View", names, init.engine);
            p.automatable = false;
            idxEngineView_ = add({Slot::EngineView, 0, -1}, p);
        }
        // the engine parameters a firmware added after 1.0, then the engines added since: at the end, so a project's
        // parameters keep their numbers
        for (const Late& l : kLate)
        {
            int16_t first[T_COUNT];
            presetValues(l.engine, 0, first);
            addSlot(l.engine, l.slot, first);
        }
        for (int k = kEnginesV1; k < kEngines; ++k) addEngine(k);
        // each place's parameter, by name, among all the engine parameters (those appended after the places too)
        for (int k = 0; k < kEngines; ++k)
            for (int s = 0; s < layout::kPlaces; ++s)
            {
                placeTarget_[k][s] = -1;
                const char* want = layout::kMap[k][s];
                for (int j = 0; want != nullptr && j < numParams(); ++j)
                    if (slots_[(size_t)j].kind == Slot::Engine1 && param(j).name == want) placeTarget_[k][s] = j;
            }
        built_ = true;
        engineSel_.store(init.engine);
        followEngine(init.engine);
        {
            std::vector<std::string> names;
            for (int i = 0; i < numParams(); ++i) names.push_back(param(i).name);
            trace_.start([names](int i) { return i >= 0 && i < (int)names.size() ? names[(size_t)i] : std::string("?"); });
        }

        for (const Sound& s : gSounds) addProgram(s.name.c_str(), {});
        api_ = claim();
        for (int16_t& v : applied_) v = INT16_MIN;
        for (int16_t& v : appliedG_) v = INT16_MIN;
    }

    ~MultiTones() override
    {
        trace_.stop();
        if (api_ != nullptr) release(api_);
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        rs_.setRate(sampleRate);
        avail_ = 0;
    }

    void reset() override
    {
        // on resume and after a project or program load: silence the keys, keep the sound
        if (api_ != nullptr) api_->allOff();
        sustain_ = false;
        std::memset(sustained_, 0, sizeof(sustained_));
        std::memset(held_, 0, sizeof(held_));
    }

    void process(mpc::ProcessContext& ctx) override
    {
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        const int n = ctx.numFrames;
        tInAudio = true;
        tellHost();
        if (api_ == nullptr || outL == nullptr) { tInAudio = false; return; }     // more instances than kCopies: silent

        syncParams(ctx);
        const float gain = std::pow(10.0f, get(0) / 20.0f) / 32768.0f;
        int ev = 0;
        if (rs_.passThrough())
        {
            // 44.1 kHz: the core's blocks as they are; an event starts the block it falls in (0.7 ms)
            int pos = 0;
            while (pos < n)
            {
                if (avail_ == 0)
                {
                    while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset <= pos) handleMidi(ctx.midi[ev++]);
                    renderBlock();
                }
                const int take = avail_ < n - pos ? avail_ : n - pos, rd = kBlock - avail_;
                for (int i = 0; i < take; ++i)
                {
                    outL[pos + i] = (float)buf_[2 * (rd + i)] * gain;
                    if (outR) outR[pos + i] = (float)buf_[2 * (rd + i) + 1] * gain;
                }
                avail_ -= take;
                pos += take;
            }
        }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                while (rs_.pos >= 1.0)
                {
                    if (avail_ == 0)
                    {
                        while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset <= i) handleMidi(ctx.midi[ev++]);
                        renderBlock();
                    }
                    const int rd = kBlock - avail_;
                    rs_.push((float)buf_[2 * rd], (float)buf_[2 * rd + 1]);
                    --avail_;
                    rs_.pos -= 1.0;
                }
                outL[i] = rs_.at(0) * gain;
                if (outR) outR[i] = rs_.at(1) * gain;
                rs_.pos += rs_.step;
            }
        }
        while (ev < ctx.numMidiEvents) handleMidi(ctx.midi[ev++]);
        tellHost();
        tInAudio = false;
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
        if (index < 0 || index >= (int)slots_.size()) return false;
        const Slot& s = slots_[(size_t)index];
        if (s.kind == Slot::Place)
        {
            // a place shows the value of the parameter it stands for
            const int t = placeTarget_[currentEngine()][s.id];
            if (t < 0) { out = "-"; return true; }
            const float tp = get(t);
            if (!formatValue(t, tp, out)) out = param(t).display(tp);
            return true;
        }
        if (index == idxEngine_) { out = engineName(currentEngine()); return true; }   // the knob's value is not the engine
        if (s.kind != Slot::Track && s.kind != Slot::Global && s.kind != Slot::Engine1) return false;
        if (param(index).kind == mpc::Param::Kind::Choice) return false;
        const int v = (int)std::lround(plain);
        char buf[48];
        if (s.kind == Slot::Engine1 && engineNumber(s.engine) == 13 && (s.id == T_E0 || s.id == T_E0 + 1))
        {
            std::snprintf(buf, sizeof buf, "%d %s", v, wtTableName(v));        // WTSYNTH's wavetables by name
            out = buf;
            return true;
        }
        if (s.kind == Slot::Engine1 && engineNumber(s.engine) == 25 && s.id >= T_E0 && s.id <= T_E0 + 5)  // HHLAB's OSC1..6: in Hz at C4
        {
            const double hz = 440.0 * std::pow(2.0, (24.0 + 0.75 * v - 69.0) / 12.0);       // (eng_hhlab.c: 24 + 0.75 v semitones)
            if (hz < 1000.0) std::snprintf(buf, sizeof buf, "%d Hz", (int)std::lround(hz));
            else std::snprintf(buf, sizeof buf, "%.2f kHz", hz / 1000.0);
            out = buf;
            return true;
        }
        if (s.kind == Slot::Engine1 && engineNumber(s.engine) == 17 && s.id == T_SLOT0 + 16)          // FMDRUM's TRSL (P_FM4_DEC)
        {
            std::snprintf(buf, sizeof buf, "%d %s", v, transientName(v));
            out = buf;
            return true;
        }
        if (s.kind == Slot::Engine1 && engineNumber(s.engine) == 16 && (s.id == T_E0 || s.id == T_E0 + 4))
        {
            out = wavetoneWave(s.engine, v);
            return true;
        }
        const Desc d = descOf(s);
        if (d.label == nullptr) return false;
        format(d, v, buf, (int)sizeof(buf));
        out = buf;
        return true;
    }

    // The places follow their parameters (and the other way round) whatever thread a change comes from. The MPC
    // delivers knob and touch changes on the audio thread, inside its own call: what it must hear of is queued and
    // told from process() (tellHost). The screen never needs the names: its captions are the skin's.
    void parameterChanged(int index, float /*plain*/) override
    {
        if (!built_ || index < 0 || index >= (int)slots_.size()) return;
        const bool own = mirroring_.load(std::memory_order_relaxed) > 0;
        trace_.add(own ? mttrace::OwnSet : mttrace::HostSet, index, getNormalised(index), tInAudio);
        if (index == idxEngineView_ && loading_.load(std::memory_order_relaxed)) viewLoaded_ = true;
        if (own) return;
        mirroring_.fetch_add(1, std::memory_order_relaxed);
        const Slot& s = slots_[(size_t)index];
        const int k = currentEngine();
        if (index == idxEngine_)
        {
            // the MPC's own value, over the knob's whole turn (it moves it 1/128 a click); the screen follows
            // Engine View, which the plugin sets
            const int to = zone(getNormalised(index), kEngines);
            setEngine(to);
        }
        else if (index == idxEngineView_)
        {
            // the ENGINE pages' buttons: the engine, and ENGINE's knob to it
            const int to = (int)std::lround(getNormalised(index) * (float)(kEngines - 1));
            mirror(idxEngine_, (float)to / (float)(kEngines - 1), true);
            setEngine(to);
        }
        else if (s.kind == Slot::Place)
        {
            const int t = placeTarget_[k][s.id];
            if (t >= 0)
            {
                // the place's value is the parameter's (a choice: its step), over the knob's whole turn. After an
                // engine change the MPC is told the places' new values, and carries on from them (device trace).
                const float v = getNormalised(index);
                const int steps = stepsOf(t);
                const float n = steps >= 2 ? (float)zone(v, steps) / (float)(steps - 1) : v;
                mirror(t, n, true);                                  // pictures on the page are bound to it
                for (int p = 0; p < layout::kPlaces; ++p)
                    if (placeTarget_[k][p] == t && firstPlace_ + p != index) mirror(firstPlace_ + p, n, true);
            }
        }
        else if (s.kind == Slot::Engine1 && s.engine == k)
        {
            for (int p = 0; p < layout::kPlaces; ++p)
                if (placeTarget_[k][p] == index) mirror(firstPlace_ + p, getNormalised(index), true);
        }
        mirroring_.fetch_sub(1, std::memory_order_relaxed);
    }

    // ---------------------------------------------------------------- used by the dispatcher below
    // A program: one of the engines' factory sounds, loaded as the FM-1 loads a sound.
    void selectProgram(int i)
    {
        if (i < 0 || i >= (int)gSounds.size()) return;
        currentProgram_ = i;
        const Sound& snd = gSounds[(size_t)i];
        mirroring_.fetch_add(1, std::memory_order_relaxed);
        set(idxEngine_, (float)snd.engine);
        setEngine(snd.engine);
        mirroring_.fetch_sub(1, std::memory_order_relaxed);
        for (int j = 0; j < (int)slots_.size(); ++j)
        {
            const Slot& s = slots_[(size_t)j];
            if ((s.kind == Slot::Track && !keptBySound(s.id)) || (s.kind == Slot::Engine1 && s.engine == snd.engine))
                set(j, plainOf(j, snd.p[s.id]));
        }
        trace_.add(mttrace::Program, -1, (float)i, tInAudio);
    }

    // A project or preset state: its values as they are (no mirroring while they arrive), then the places
    // follow the engine it has.
    void beginLoad()
    {
        mirroring_.fetch_add(1, std::memory_order_relaxed);
        loading_.store(true, std::memory_order_relaxed);
        viewLoaded_ = false;
    }
    void endLoad()
    {
        loading_.store(false, std::memory_order_relaxed);
        // the engine: Engine View's (a state from before it existed: ENGINE's); a place of a stepped parameter keeps
        // the host's position it was saved with (the knob's); one of a continuous parameter is that parameter's value
        const int k = mpc::clamp((int)std::lround(getNormalised(viewLoaded_ ? idxEngineView_ : idxEngine_) * (float)(kEngines - 1)), 0, kEngines - 1);
        engineSel_.store(k, std::memory_order_relaxed);
        if (!viewLoaded_) setNormalised(idxEngineView_, (float)k / (float)(kEngines - 1));
        mirroring_.fetch_add(1, std::memory_order_relaxed);
        for (int p = 0; p < layout::kPlaces; ++p)
        {
            const int t = placeTarget_[k][p];
            if (t >= 0 && stepsOf(t) < 2) mirror(firstPlace_ + p, getNormalised(t), false);
        }
        mirroring_.fetch_sub(2, std::memory_order_relaxed);
    }

    // INSERT A, B and C are named as the INSERT's TYPE means them (DRIVE TONE LEVEL, BITS RATE LPF, RATE DEPTH FDBK).
    // A place is named as the parameter it stands for ("-" when the engine has none there).
    bool dynamicName(int index, char* out) const
    {
        if (out == nullptr || index < 0 || index >= (int)slots_.size()) return false;
        const Slot& s = slots_[(size_t)index];
        if (s.kind == Slot::Place)
        {
            const int t = placeTarget_[currentEngine()][s.id];
            mpc::copyString(out, 32, t < 0 ? "-" : param(t).name.c_str());
            return true;
        }
        if (s.kind != Slot::Track || s.id < T_IA || s.id > T_IC) return false;
        const int type = (int)std::lround(get(idxIType_));
        if (type <= 0) return false;
        const Desc d = insertDesc(type, s.id - T_IA);
        std::string name = std::string("Ins ") + d.label;
        for (size_t k = 5; k < name.size(); ++k) name[k] = (char)std::tolower((unsigned char)name[k]);
        mpc::copyString(out, 32, name.c_str());
        return true;
    }

private:
    struct Slot
    {
        enum Kind : uint8_t { Volume, Engine, Bend, Track, Global, Engine1, Place, EngineView };
        Kind kind;
        int id;          // Track / Engine1: the track parameter (core.h T_*); Global: G_*; Place: its number (layout.h)
        int engine;      // Engine1: the engine it belongs to (plugin order)
    };

    int currentEngine() const { return engineSel_.load(std::memory_order_relaxed); }

    // engine k's parameters: EDIT 1..8, its filter TYPE (if it has a filter), its operator slots (not those of kLate)
    void addEngine(int k)
    {
        int16_t first[T_COUNT];
        presetValues(k, 0, first);
        for (int i = 0; i < 8; ++i)
        {
            const Desc d = editDesc(k, i);
            const std::string key = std::string(kEngId[k]) + "_" + idOf(d.label);
            const std::string name = std::string(kEngAbbr[k]) + " " + d.label;
            add({Slot::Engine1, T_E0 + i, k}, paramOf(key.c_str(), name.c_str(), d, first[T_E0 + i]));
        }
        if (filterTypes(k) > 0)
        {
            std::vector<std::string> names;
            for (int i = 0; i < filterTypes(k); ++i) names.push_back(filterTypeName(k, i));
            const std::string key = std::string(kEngId[k]) + "_ftype", name = std::string(kEngAbbr[k]) + " TYPE";
            add({Slot::Engine1, T_FTYPE, k},
                mpc::choiceParam(key.c_str(), name.c_str(), names, mpc::clamp((int)first[T_FTYPE], 0, filterTypes(k) - 1)));
        }
        for (int s = 0; s < kSlots; ++s)
            if (!isLate(k, s)) addSlot(k, s, first);
    }

    // an engine's operator slot s as a parameter (nothing when the engine has none there)
    void addSlot(int k, int s, const int16_t* first)
    {
        const Desc d = slotDesc(k, s);
        if (d.label == nullptr) return;
        const std::string label = slotLabel(k, s, d.label);
        const std::string key = std::string(kEngId[k]) + "_" + idOf(label);
        const std::string name = std::string(kEngAbbr[k]) + " " + label;
        add({Slot::Engine1, T_SLOT0 + s, k}, paramOf(key.c_str(), name.c_str(), d, first[T_SLOT0 + s]));
    }

    // slots added to an engine after MultiTones 1.0 (appended to the list, see the constructor)
    struct Late { int engine, slot; };
    static constexpr Late kLate[] = {
        {6, 11},     // WTSYNTH: SUS of the oscillator envelope (Mini-Vision eng_wt.c WT_OS, P_FM3_DEC)
        {6, 15},     // WTSYNTH: REL (WT_OR, P_FM4_ATK)
    };
    static bool isLate(int k, int s)
    {
        for (const Late& l : kLate) if (l.engine == k && l.slot == s) return true;
        return false;
    }

    // a knob's value to one of n choices, each an equal part of the knob's turn (a choice's own value, k / (n - 1),
    // is in choice k's part)
    static int zone(float v, int n) { return mpc::clamp((int)(v * (float)n), 0, n - 1); }

    // the engine to k: Engine View (what the screen shows) to it, the places to its parameters
    void setEngine(int k)
    {
        k = mpc::clamp(k, 0, kEngines - 1);
        mirroring_.fetch_add(1, std::memory_order_relaxed);
        mirror(idxEngineView_, (float)k / (float)(kEngines - 1), true);
        mirroring_.fetch_sub(1, std::memory_order_relaxed);
        if (engineSel_.exchange(k, std::memory_order_relaxed) == k) return;
        followEngine(k);
    }

    // every place to the value of the parameter engine k has there (0 where it has none), told to the host
    void followEngine(int k)
    {
        mirroring_.fetch_add(1, std::memory_order_relaxed);
        for (int p = 0; p < layout::kPlaces; ++p)
        {
            const int t = placeTarget_[k][p];
            const float n = t >= 0 ? getNormalised(t) : 0.0f;
            mirror(firstPlace_ + p, n, true);
        }
        mirroring_.fetch_sub(1, std::memory_order_relaxed);
    }

    // the steps of parameter t when it is a choice or a whole number, else 0 (a place stores it on its step, so the
    // skin's pictures of it, e.g. DUALVCO's CNFG, show the value the sound has)
    int stepsOf(int t) const
    {
        const mpc::Param& p = param(t);
        if (p.kind == mpc::Param::Kind::Choice) return (int)p.choices.size();
        if (p.kind == mpc::Param::Kind::Bool) return 2;
        if (p.kind == mpc::Param::Kind::Int && p.max > p.min) return (int)std::lround(p.max - p.min) + 1;
        return 0;
    }

    // a parameter set to follow another one. tell: the host hears of it from process() (only of a real change:
    // the host's echo of it then changes nothing)
    void mirror(int i, float n, bool tell)
    {
        if (std::fabs(getNormalised(i) - n) < 1e-6f) return;
        setNormalised(i, n);
        if (tell && i < kMaxNotify) notify_[(size_t)(i >> 5)].fetch_or(1u << (i & 31), std::memory_order_relaxed);
    }

    // from process(): the queued values. Never a display update (audioMasterUpdateDisplay): on the MPC (Live III,
    // 3.10.1) it moved the Q-Links to another page's parameters while the screen stayed (device traces).
    void tellHost()
    {
        for (int w = 0; w < kMaxNotify / 32; ++w)
            for (uint32_t bits = notify_[(size_t)w].exchange(0, std::memory_order_relaxed); bits != 0; bits &= bits - 1)
            {
                const int i = w * 32 + __builtin_ctz(bits);
                trace_.add(mttrace::Automate, i, getNormalised(i), true);
                notifyHostParameterChanged(i);
            }
    }

    // WAVETONE's WAV1 / WAV2: the frames of its table family the position stands between (eng_wavetone.c: x = v * 3613 >> 8,
    // frame x >> 8, the way to the next x & 255); the family is the engine's TABL
    std::string wavetoneWave(int k, int v) const
    {
        static const char* const kFrames[2][8] = {
            {"SIN", "TRI", "SQR", "SAW", "PUL25", "PUL12", "SKTRI", "HALFSIN"},
            {"SINE", "1+2", "DRAWBAR", "ODD", "1/H", "FORMANT", "EVEN", "DENSE"}};
        int fam = 0;
        for (int j = 0; j < (int)slots_.size(); ++j)
            if (slots_[(size_t)j].kind == Slot::Engine1 && slots_[(size_t)j].engine == k && slots_[(size_t)j].id == T_SLOT0 + 1)
                fam = mpc::clamp((int)std::lround(get(j)), 0, 1);
        const int x = (mpc::clamp(v, 0, 127) * 3613) >> 8, f = x >> 8, frac = x & 255;
        if (f >= 7 || frac < 13) return kFrames[fam][f > 7 ? 7 : f];
        if (frac > 242) return kFrames[fam][f + 1];
        return std::string(kFrames[fam][f]) + ">" + kFrames[fam][f + 1] + " " + std::to_string(frac * 100 / 256) + "%";
    }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name = "MultiTones";
        info.vendor = "Stephane Schmitz";
        info.uniqueId = MPC_FOURCC('S', 'k', 'M', 'T');     // must equal "uid" in plugin.json
        info.version = 1000;
        info.isInstrument = true;
        info.numInputs = 0;
        info.numOutputs = 2;
        info.tailSamples = 0;
        return info;
    }

    int add(const Slot& s, const mpc::Param& p)
    {
        slots_.push_back(s);
        return addParam(p);
    }

    // A firmware parameter as an MPC parameter: an enum is a choice, anything else an integer of its range.
    static mpc::Param paramOf(const char* key, const char* name, const Desc& d, int def)
    {
        def = mpc::clamp(def, d.min, d.max);
        if (d.isEnum && d.names != nullptr && d.min == 0)
        {
            std::vector<std::string> names;
            for (int v = d.min; v <= d.max; ++v) names.push_back(d.names[v]);
            return mpc::choiceParam(key, name, names, def);
        }
        return mpc::intParam(key, name, d.min, d.max, def);   // (formatValue's text has the unit)
    }

    Desc descOf(const Slot& s) const
    {
        switch (s.kind)
        {
            case Slot::Global: return globalDesc(s.id);
            case Slot::Engine1:
                if (s.id >= T_E0) return editDesc(s.engine, s.id - T_E0);
                if (s.id >= T_SLOT0 && s.id < T_SLOT0 + kSlots) return slotDesc(s.engine, s.id - T_SLOT0);
                return Desc();
            case Slot::Track:
                if (s.id >= T_IA && s.id <= T_IC) return insertDesc((int)std::lround(get(idxIType_)), s.id - T_IA);
                if ((s.id == T_ATK || s.id == T_DEC || s.id == T_REL) && get(idxESync_) >= 0.5f)
                    return envSyncDesc(s.id == T_ATK ? 0 : s.id == T_DEC ? 1 : 2);
                return trackDesc(s.id);
            default: return Desc();
        }
    }

    // the firmware value v of parameter j as its plain MPC value (a choice is its index)
    float plainOf(int j, int v) const
    {
        const mpc::Param& p = param(j);
        if (p.kind == mpc::Param::Kind::Choice) return (float)mpc::clamp(v, 0, (int)p.choices.size() - 1);
        return (float)mpc::clamp(v, (int)p.min, (int)p.max);
    }

    // MPC parameters -> the part. Audio thread, once per process call; only what changed is written.
    void syncParams(const mpc::ProcessContext& ctx)
    {
        const int engine = currentEngine();
        const bool switched = engine != engine_;
        if (switched)
        {
            api_->setEngine(engineNumber(engine));
            engine_ = engine;
        }
        const int n = (int)slots_.size();
        for (int j = 0; j < n; ++j)
        {
            const Slot& s = slots_[(size_t)j];
            if (s.kind == Slot::Track || (s.kind == Slot::Engine1 && s.engine == engine))
            {
                const int v = getInt(j);
                if (v != applied_[s.id] || (switched && s.kind == Slot::Engine1))
                {
                    api_->setTrack(s.id, v);
                    applied_[s.id] = (int16_t)v;
                }
            }
            else if (s.kind == Slot::Global)
            {
                const int v = getInt(j);
                if (v != appliedG_[s.id])
                {
                    api_->setGlobal(s.id, v);
                    appliedG_[s.id] = (int16_t)v;
                }
            }
        }
        const int bpm = ctx.transport.tempoValid ? mpc::clamp((int)std::lround(ctx.transport.bpm), 40, 240) : 120;
        if (bpm != appliedG_[G_BPM])
        {
            api_->setGlobal(G_BPM, bpm);
            appliedG_[G_BPM] = (int16_t)bpm;
        }
        bendRange_ = getInt(idxBend_);
    }

    void renderBlock()
    {
        api_->block(buf_);
        avail_ = kBlock;
    }

    void handleMidi(const mpc::MidiEvent& e)
    {
        if (e.isNoteOn())
        {
            const int note = e.note() & 127;
            held_[note] = true;
            sustained_[note] = false;
            api_->noteOn(note, e.velocity());
        }
        else if (e.isNoteOff())
        {
            const int note = e.note() & 127;
            held_[note] = false;
            if (sustain_) sustained_[note] = true;
            else api_->noteOff(note);
        }
        else if (e.isPitchBend())
        {
            const int b = e.pitchBend();
            api_->bend(b * bendRange_ * 256 / (b < 0 ? 8192 : 8191));
        }
        else if (e.isAftertouch())
        {
            at_ = e.data[1] & 127;
            api_->controllers(wheel_, at_, expr_);
        }
        else if (e.isController())
        {
            const int cc = e.controller(), val = e.controllerValue();
            if (cc == 1 || cc == 11)
            {
                (cc == 1 ? wheel_ : expr_) = val;
                api_->controllers(wheel_, at_, expr_);
            }
            else if (cc == 64)
            {
                sustain_ = val >= 64;
                if (!sustain_)
                    for (int k = 0; k < 128; ++k)
                        if (sustained_[k])
                        {
                            sustained_[k] = false;
                            if (!held_[k]) api_->noteOff(k);
                        }
            }
            else if (cc == 120 || cc == 123)
            {
                api_->allOff();
                std::memset(sustained_, 0, sizeof(sustained_));
            }
        }
        else if (e.isProgramChange() && e.data[1] < gSounds.size())
            selectProgram(e.data[1]);
    }

    std::vector<Slot> slots_;
    int idxEngine_ = 0, idxBend_ = 0, idxIType_ = 0, idxESync_ = 0;
    const Api* api_ = nullptr;
    int engine_ = -1;
    int16_t applied_[T_COUNT];
    int16_t appliedG_[G_COUNT];
    int bendRange_ = 2;
    int wheel_ = 0, at_ = 0, expr_ = 127;
    bool sustain_ = false;
    bool held_[128] = {};
    bool sustained_[128] = {};
    int32_t buf_[2 * kBlock] = {};
    int avail_ = 0;                          // frames of the last core block not yet used
    Resampler rs_;
    int firstPlace_ = 0;
    int placeTarget_[kEngines][layout::kPlaces];   // the parameter engine k has in each place, -1: none
    bool built_ = false;
    std::atomic<int> mirroring_{0};
    std::atomic<int> engineSel_{0};              // the engine
    int idxEngineView_ = 0;
    std::atomic<bool> loading_{false};
    bool viewLoaded_ = false;       // each place's value as the host last set it
    static constexpr int kMaxNotify = 512;
    std::array<std::atomic<uint32_t>, kMaxNotify / 32> notify_{};
    mttrace::Trace trace_;
};

// ---------------------------------------------------------------------------------------------
// Entry point. The framework's dispatcher does everything but: a program is a sound (selectProgram)
// rather than a list of values, and INSERT A, B and C have the names their TYPE gives them.
// ---------------------------------------------------------------------------------------------
static VstIntPtr multiTonesDispatcher(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt)
{
    MultiTones* p = static_cast<MultiTones*>(static_cast<mpc::Plugin*>(e->object));
    if (p != nullptr)
    {
        switch (opcode)
        {
            case effSetProgram:
                p->selectProgram((int)value);
                return 0;
            case effGetParamName:
                if (p->dynamicName((int)index, static_cast<char*>(ptr))) return 0;
                break;
            case effSetChunk:
            {
                p->beginLoad();
                const VstIntPtr r = mpc::detail::dispatcher(e, opcode, index, value, ptr, opt);
                p->endLoad();
                return r;
            }
            default:
                break;
        }
    }
    return mpc::detail::dispatcher(e, opcode, index, value, ptr, opt);
}

extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)
{
    if (host != nullptr && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr;
    AEffect* e = mpc::detail::createEffect(new MultiTones(), host);
    if (e != nullptr) e->dispatcher = &multiTonesDispatcher;
    return e;
}

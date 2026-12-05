// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Stephane Schmitz
//
// The native plugin through the VST2 interface the MPC uses:
//   plugin_test build/native/multitones.so
// programs (the factory sounds), ENGINE keeping each engine's sound, what a program leaves alone, the
// value texts, the INSERT's names, pitch at 44.1 and 48 kHz, the sustain pedal, MIDI program changes,
// the project state, and more instances than the core has copies.
#include "mpc_vst2_abi.h"

#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

typedef AEffect* (*Entry)(audioMasterCallback);
static Entry entry;
static int fails = 0;
static double hostRate = 44100;
static int displayUpdates = 0;                      // what the plugin told the host: display updates,
static std::vector<int> automated;                  // the parameters it reported moved

static VstIntPtr host(AEffect*, VstInt32 op, VstInt32 index, VstIntPtr, void*, float)
{
    static VstTimeInfo ti;
    if (op == audioMasterVersion) return 2400;
    if (op == audioMasterUpdateDisplay) displayUpdates++;
    if (op == audioMasterAutomate) automated.push_back(index);
    if (op == audioMasterGetTime)
    {
        std::memset(&ti, 0, sizeof ti);
        ti.sampleRate = hostRate;
        ti.tempo = 120;
        ti.flags = kVstTempoValid;
        return (VstIntPtr)&ti;
    }
    return 0;
}
static void check(bool ok, const std::string& what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) fails++;
}

struct Plug
{
    AEffect* e = nullptr;
    explicit Plug(double rate = 44100)
    {
        e = entry(host);
        e->dispatcher(e, effOpen, 0, 0, nullptr, 0);
        e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, (float)rate);
        e->dispatcher(e, effSetBlockSize, 0, 256, nullptr, 0);
        e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0);
    }
    ~Plug()
    {
        e->dispatcher(e, effMainsChanged, 0, 0, nullptr, 0);
        e->dispatcher(e, effClose, 0, 0, nullptr, 0);
    }
    std::string name(int i) const { char b[128] = {0}; e->dispatcher(e, effGetParamName, i, 0, b, 0); return b; }
    std::string disp(int i) const { char b[128] = {0}; e->dispatcher(e, effGetParamDisplay, i, 0, b, 0); return b; }
    int find(const char* n) const
    {
        for (int i = 0; i < e->numParams; i++) if (name(i) == n) return i;
        std::printf("FAIL  no parameter %s\n", n);
        fails++;
        return 0;
    }
    float get(int i) const { return e->getParameter(e, i); }
    void set(int i, float v) { e->setParameter(e, i, v); }
    void program(int i) { e->dispatcher(e, effSetProgram, 0, i, nullptr, 0); }
    std::string programName(int i) const { char b[64] = {0}; e->dispatcher(e, effGetProgramNameIndexed, i, 0, b, 0); return b; }
    void midi(unsigned char a, unsigned char b, unsigned char c)
    {
        static struct { VstEvents head; VstEvent* more[4]; VstMidiEvent m; } ev;
        std::memset(&ev, 0, sizeof ev);
        ev.head.numEvents = 1;
        ev.m.type = kVstMidiType;
        ev.m.byteSize = sizeof(VstMidiEvent);
        ev.m.midiData[0] = (char)a;
        ev.m.midiData[1] = (char)b;
        ev.m.midiData[2] = (char)c;
        ev.head.events[0] = (VstEvent*)&ev.m;
        e->dispatcher(e, effProcessEvents, 0, 0, &ev, 0);
    }
    // frames of audio (blocks of 256); returns the left channel
    std::vector<float> run(int frames)
    {
        std::vector<float> out;
        static float L[256], R[256];
        float* o[2] = {L, R};
        while ((int)out.size() < frames)
        {
            e->processReplacing(e, nullptr, o, 256);
            out.insert(out.end(), L, L + 256);
        }
        return out;
    }
};

static double rms(const std::vector<float>& v, size_t from = 0)
{
    double s = 0;
    for (size_t i = from; i < v.size(); ++i) s += (double)v[i] * v[i];
    return std::sqrt(s / (double)(v.size() > from ? v.size() - from : 1));
}
static double dB(double x) { return 20 * std::log10(x + 1e-12); }

// the frequency of a steady tone: rising zero crossings, interpolated
static double freq(const std::vector<float>& v, double rate, size_t from)
{
    double first = -1, last = -1;
    int n = 0;
    for (size_t i = from + 1; i < v.size(); ++i)
        if (v[i - 1] < 0 && v[i] >= 0)
        {
            const double t = (double)(i - 1) + v[i - 1] / (v[i - 1] - v[i]);
            if (first < 0) first = t;
            last = t;
            ++n;
        }
    return n > 1 ? (n - 1) * rate / (last - first) : 0;
}

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    void* lib = dlopen(argv[1], RTLD_NOW);
    if (!lib) { std::printf("FAIL  %s\n", dlerror()); return 1; }
    entry = (Entry)dlsym(lib, "VSTPluginMain");

    {
        Plug p;
        AEffect* e = p.e;
        check(e->numPrograms == 87, "87 programs: " + std::to_string(e->numPrograms));
        check(p.programName(0) == "SWARM SUPER LEAD" && p.programName(68) == "WTSYNTH GRIT NOISE",
              "programs named by engine and sound: \"" + p.programName(0) + "\" .. \"" + p.programName(68) + "\"");
        const int vol = 0, engine = p.find("Engine"), level = p.find("Level"), rsize = p.find("Reverb Size");
        const int swmDtn = p.find("SWM DTN"), fmtRatA = p.find("FMT RAT A"), wtsPos = p.find("WTS POS"), attack = p.find("Attack");
        check(p.name(vol) == "Volume", "parameter 0 is Volume");
        check(p.disp(engine) == "SWARM", "the default engine is SWARM: " + p.disp(engine));

        p.midi(0x90, 60, 100);
        std::vector<float> v = p.run(22050);
        check(dB(rms(v, 4410)) > -40, "a note sounds (" + std::to_string((int)dB(rms(v, 4410))) + " dBFS)");
        p.midi(0x80, 60, 0);
        p.run(44100 * 4);
        check(dB(rms(p.run(4410))) < -90, "silence 4 s after the note-off");

        // ENGINE keeps each engine's own sound
        p.set(swmDtn, 10.0f / 127.0f);
        const std::string dtn = p.disp(swmDtn);
        p.set(engine, 1.0f / 6.0f);
        p.run(512);
        check(p.disp(engine) == "FMTONE", "ENGINE: FMTONE");
        p.set(engine, 0.0f);
        p.run(512);
        check(p.disp(swmDtn) == dtn, "back on SWARM, its DTN is as it was (" + dtn + ")");

        // a program sets the engine and its sound, not the buses or the Level
        p.set(level, 0.5f);
        p.set(rsize, 0.25f);
        const float lv = p.get(level), rs = p.get(rsize);
        p.program(10);                                      // FMTONE BELL
        check(p.disp(engine) == "FMTONE", "program 10 (FMTONE BELL) selects FMTONE");
        check(p.disp(fmtRatA) == "3.5", "... and its sound: RAT A " + p.disp(fmtRatA));
        check(p.get(level) == lv && p.get(rsize) == rs, "... and leaves Level and the reverb as they were");
        p.program(57);                                      // WTSYNTH SAW SWEEP .. (57 = WTSYNTH's 4th)
        check(p.disp(engine) == "WTSYNTH", "program 57 is a WTSYNTH sound (" + p.programName(57) + ")");
        check(p.disp(wtsPos) != "", "WTSYNTH POS shows a value: " + p.disp(wtsPos));

        // MIDI program change
        p.midi(0xC0, 30, 0);
        p.run(256);
        check(p.disp(engine) == "CHIP", "MIDI program change 30: " + p.programName(30) + " (" + p.disp(engine) + ")");

        // texts
        check(p.disp(attack).find("ms") != std::string::npos || p.disp(attack).find(" s") != std::string::npos,
              "Attack in time units: " + p.disp(attack));
        const int itype = p.find("Insert"), insA = p.find("Insert A");
        p.set(itype, 1.0f / 8.0f);                          // SOFT
        check(p.name(insA) == "Ins Drive", "Insert A is named as the INSERT's type: \"" + p.name(insA) + "\"");
        p.set(itype, 5.0f / 8.0f);                          // CRUSH
        check(p.name(insA) == "Ins Bits", "... CRUSH: \"" + p.name(insA) + "\"");
        p.set(itype, 0.0f);
        const int cut = p.find("SWM CUT");
        check(p.disp(cut).find("Hz") != std::string::npos, "SWM CUT in Hz: " + p.disp(cut));

        // the state brings every engine's sound back
        p.set(swmDtn, 99.0f / 127.0f);
        p.set(engine, 6.0f / 6.0f);
        void* chunk = nullptr;
        const VstIntPtr size = e->dispatcher(e, effGetChunk, 0, 0, &chunk, 0);
        std::vector<char> saved((char*)chunk, (char*)chunk + size);
        const std::string d1 = p.disp(swmDtn), en1 = p.disp(engine);
        p.program(0);
        e->dispatcher(e, effSetChunk, 0, (VstIntPtr)saved.size(), saved.data(), 0);
        check(p.disp(swmDtn) == d1 && p.disp(engine) == en1, "a project state restores the engine and SWARM's DTN (" + d1 + ")");

        // the ENGINE pages' places: the Q-Links turn them, they stand for the current engine's parameters
        {
            // the places: 40 parameters, OSC 1 .. OSC 12 first, just before Engine View
            const int osc1 = p.find("Engine View") - 40, osc4 = osc1 + 3;
            check(e->numParams <= 512, "at most 512 parameters (MultiTones::kMaxNotify)");
            auto told = [&](int i) { for (int a : automated) if (a == i) return true; return false; };
            p.set(engine, 0.0f);                            // SWARM
            p.run(256);
            automated.clear();
            displayUpdates = 0;
            p.set(engine, 1.0f / 6.0f);                     // FMTONE, as a knob turns it
            p.run(256);
            p.set(engine, 2.0f / 6.0f);                     // ... and on: WAVETONE
            p.run(4096);
            check(displayUpdates == 0 && !automated.empty(), "an engine change: the MPC hears Engine View and the places moved");
            automated.clear();
            p.run(44100);
            check(displayUpdates == 0 && automated.empty(), "and never a display update (it moves the MPC's Q-Links to another page)");
            p.set(engine, 0.0f);
            p.run(256);
            check(p.name(osc1) == "SWM WAVE" && p.name(osc4) == "SWM DTN", "OSC 1 / OSC 4 stand for SWARM's WAVE / DTN: " + p.name(osc1) + ", " + p.name(osc4));
            {
                // ENGINE as the MPC's knob turns it: the engines over the knob's whole turn (1/128 a click)
                const int view = p.find("Engine View");
                p.set(engine, 0.0f);
                p.run(256);
                automated.clear();
                p.set(engine, 14.0f / 128.0f);
                check(p.disp(engine) == "SWARM", "ENGINE 14 clicks up: still SWARM (" + p.disp(engine) + ")");
                p.set(engine, 15.0f / 128.0f);
                check(p.disp(engine) == "FMTONE" && p.disp(view) == "FMTONE", "15 clicks (a ninth of the turn): FMTONE (" + p.disp(engine) + ", screen " + p.disp(view) + ")");
                p.run(256);
                check(told(view) && !told(engine), "the MPC hears Engine View moved, not the knob it turns");
                p.set(engine, 1.0f);
                check(p.disp(engine) == "HHLAB", "the end of the turn: HHLAB (" + p.disp(engine) + ")");
                automated.clear();
                p.set(view, 5.0f / 8.0f);                   // an ENGINE page button
                p.run(256);
                check(p.disp(engine) == "ANALOG4" && p.disp(view) == "ANALOG4" && told(engine),
                      "a button sets its engine, and the knob is told: " + p.disp(engine));
                p.set(engine, 0.0f);                        // a set to the end
                check(p.disp(engine) == "SWARM", "a set goes where it points: " + p.disp(engine));
                p.set(engine, 0.0f);
                p.run(256);
            }
            {
                const int wave = p.find("SWM WAVE");
                p.set(wave, 0.0f);                          // SAW
                const float at = p.get(osc1);
                (void)at;
                const char* want[] = {"SAW", "SAW", "SQR", "TRI", "TRI", "SIN", "SIN"};
                bool spread = true;
                std::string seen;
                for (int c = 0; c <= 6; ++c)
                {
                    p.set(osc1, c / 6.0f * 0.98f + 0.01f);  // OSC 1 over its whole turn
                    spread = spread && p.disp(wave) == want[c];
                    seen += p.disp(wave) + " ";
                }
                check(spread, "OSC 1 spreads SWARM's four waves over the knob's whole turn: " + seen);
                p.set(osc1, 1.0f);
                check(p.disp(wave) == "SIN", "a set goes where it points: " + p.disp(wave));
            }
            p.run(256);
            automated.clear();
            p.set(osc4, 40.0f / 127.0f);
            check(p.disp(swmDtn) == p.disp(osc4), "turning OSC 4 turns SWM DTN (" + p.disp(swmDtn) + ")");
            p.run(256);
            check(told(swmDtn) && !told(osc4), "the host hears SWM DTN moved (not the place it turned)");
            automated.clear();
            p.set(swmDtn, 90.0f / 127.0f);
            check(std::fabs(p.get(osc4) - 90.0f / 127.0f) < 1e-4f, "and SWM DTN moves OSC 4");
            p.run(256);
            check(told(osc4), "the host hears OSC 4 moved");
            automated.clear();
            p.set(osc4, p.get(osc4));                       // the host's echo of it
            p.run(256);
            check(automated.empty(), "an echo changes nothing and is not reported again");
            p.set(engine, 6.5f / 9.0f);                     // WTSYNTH (the 7th of 9 parts of the turn)
            check(p.name(osc1) == "WTS WAV1" && p.disp(osc1) == p.disp(p.find("WTS WAV1")),
                  "on WTSYNTH, OSC 1 is WTS WAV1: " + p.disp(osc1));
            check(p.disp(p.find("WTS WAV1")).find(' ') != std::string::npos, "WTSYNTH's wavetables by name: " + p.disp(p.find("WTS WAV1")));
            check(p.name(osc1 + 11) == "-", "a place WTSYNTH has nothing in is named \"-\"");
            {
                // ENV 3 / ENV 4 (after OSC 1..12 and FILTER 1..8): WTSYNTH's SUS and REL, appended after the places
                const int env3 = osc1 + 12 + 8 + 2, sus = p.find("WTS SUS"), rel = p.find("WTS REL");
                check(p.name(env3) == "WTS SUS" && p.name(env3 + 1) == "WTS REL", "on WTSYNTH, ENV 3 / ENV 4 are SUS / REL: " + p.name(env3) + ", " + p.name(env3 + 1));
                p.set(env3, 0.5f);
                p.set(env3 + 1, 0.75f);
                check(std::fabs(p.get(sus) - 0.5f) < 0.01f && std::fabs(p.get(rel) - 0.75f) < 0.01f, "and turning them turns SUS and REL: " + p.disp(sus) + ", " + p.disp(rel));
            }
            p.program(69);                                  // FMDRUM 808 KICK, the first program after 1.0's 69
            check(p.programName(69) == "FMDRUM 808 KICK" && p.disp(engine) == "FMDRUM", "program 69 is FMDRUM 808 KICK: " + p.programName(69));
            check(p.name(osc1) == "FDR TUNE" && p.disp(p.find("FDR TRSL")).find("KICK1") != std::string::npos,
                  "on FMDRUM, OSC 1 is FDR TUNE, TRSL names its transient: " + p.disp(p.find("FDR TRSL")));
            p.program(79);                                  // HHLAB CL HAT, after FMDRUM's ten
            check(p.programName(79) == "HHLAB CL HAT" && p.disp(engine) == "HHLAB", "program 79 is HHLAB CL HAT: " + p.programName(79));
            check(p.name(osc1) == "HHL OSC1" && p.disp(osc1) == "202 Hz", "on HHLAB, OSC 1 is HHL OSC1, in Hz: " + p.disp(osc1));
            p.program(17);                                  // WAVETONE SYNC LEAD
            check(p.name(osc1) == "WVT WAV1" && p.disp(osc1) == p.disp(p.find("WVT WAV1")),
                  "after a program, the places follow its engine: " + p.disp(osc1));
            p.set(engine, 0.0f);
        }

        // WTSYNTH's oscillator envelope: SUS 0 is the attack / decay to 0 it was; SUS holds it while the key is held
        {
            auto held = [&](float sus) {
                p.program(55);                              // a WTSYNTH sound
                p.set(p.find("WTS A"), 0.0f);
                p.set(p.find("WTS D"), 20.0f / 127.0f);
                p.set(p.find("WTS TO POS"), 1.0f);          // the envelope moves the position all the way
                p.set(p.find("WTS SUS"), sus);
                p.set(p.find("Sustain"), 1.0f);
                p.run(8820);
                p.midi(0x90, 60, 100);
                std::vector<float> v = p.run(44100);
                p.midi(0x80, 60, 0);
                p.run(44100);
                return std::vector<float>(v.begin() + 33075, v.end());     // the last quarter second, the key still held
            };
            const std::vector<float> a = held(0.0f), b = held(1.0f);
            double d = 0, r = 0;
            for (size_t i = 0; i < a.size(); ++i) { d += (a[i] - b[i]) * (a[i] - b[i]); r += a[i] * a[i]; }
            check(d > 0.05 * r, "WTSYNTH: SUS holds the oscillator envelope while the key is held (the sound differs from SUS 0)");
            // REL: after the key's release, the envelope falls at its rate (the amp's release long, so the tail is heard)
            auto tail = [&](float relv) {
                p.program(55);
                p.set(p.find("WTS A"), 0.0f);
                p.set(p.find("WTS D"), 20.0f / 127.0f);
                p.set(p.find("WTS TO POS"), 1.0f);
                p.set(p.find("WTS SUS"), 1.0f);
                p.set(p.find("WTS REL"), relv);
                p.set(p.find("Sustain"), 1.0f);
                p.set(p.find("Release"), 1.0f);
                p.run(8820);
                p.midi(0x90, 60, 100);
                p.run(22050);
                p.midi(0x80, 60, 0);
                std::vector<float> v = p.run(22050);
                p.run(44100 * 4);
                return std::vector<float>(v.begin() + 11025, v.end());      // 0.25 .. 0.5 s after the release
            };
            const std::vector<float> fast = tail(0.0f), slow = tail(1.0f);
            double dr = 0, rr = 0;
            for (size_t i = 0; i < fast.size(); ++i) { dr += (fast[i] - slow[i]) * (fast[i] - slow[i]); rr += slow[i] * slow[i]; }
            check(dr > 0.05 * rr, "WTSYNTH: REL sets how fast the oscillator envelope falls after the release");
            p.program(55);
            check(p.disp(p.find("WTS SUS")) == "0 %", "a WTSYNTH program sets SUS to 0: " + p.disp(p.find("WTS SUS")));
        }

        // sustain pedal
        p.program(36);                                      // DUALVCO 808 KICK .. any: what matters is the voices
        p.program(14);                                      // FMTONE PLUCK LEAD? (a sound that holds)
        const int sus = p.find("Sustain"), rel = p.find("Release");
        p.set(sus, 1.0f);
        p.set(rel, 0.0f);
        p.run(4410);
        p.midi(0xB0, 64, 127);
        p.midi(0x90, 64, 100);
        p.run(2205);
        p.midi(0x80, 64, 0);
        std::vector<float> held = p.run(22050);
        check(dB(rms(held, 11025)) > -50, "the sustain pedal holds a released key (" + std::to_string((int)dB(rms(held, 11025))) + " dBFS)");
        p.midi(0xB0, 64, 0);
        p.run(44100 * 3);
        check(dB(rms(p.run(4410))) < -80, "... until it is lifted");
    }

    // pitch at 44.1 and 48 kHz: CHIP's sine, A4
    for (double rate : {44100.0, 48000.0})
    {
        hostRate = rate;
        Plug p(rate);
        p.program(27);                                      // CHIP ARP MAJOR: CHIP, then a plain sine
        p.set(p.find("CHP WAVE"), 0.0f);                    // SINE
        p.set(p.find("CHP OF2"), 0.5f);                     // no arpeggio (offsets 0)
        p.set(p.find("CHP OF3"), 0.5f);
        p.set(p.find("CHP OF4"), 0.5f);
        p.set(p.find("CHP DEC"), 1.0f);
        p.set(p.find("CHP TUNE"), 0.5f);
        p.set(p.find("Env>Filter"), 64.0f / 127.0f);
        p.set(p.find("Delay Send"), 0.0f);
        p.set(p.find("Reverb Send"), 0.0f);
        p.set(p.find("Chorus Send"), 0.0f);
        p.set(p.find("Sustain"), 1.0f);
        p.set(p.find("LFO>Pitch"), 64.0f / 127.0f);
        p.run(2048);
        p.midi(0x90, 69, 100);
        std::vector<float> v = p.run((int)rate);
        const double f = freq(v, rate, (size_t)(rate / 4));
        check(std::fabs(f - 440.0) < 1.0, "A4 at " + std::to_string((int)rate) + " Hz plays " + std::to_string(f) + " Hz");
    }
    hostRate = 44100;

    // more instances than copies
    {
        std::vector<Plug*> all;
        for (int i = 0; i < 17; ++i) all.push_back(new Plug());
        Plug& last = *all.back();
        last.midi(0x90, 60, 100);
        check(dB(rms(last.run(8820), 2205)) < -120, "a 17th instance is silent (16 copies of the core)");
        delete all[3];
        all[3] = new Plug();
        all[3]->midi(0x90, 60, 100);
        check(dB(rms(all[3]->run(8820), 2205)) > -40, "an instance made after one was closed plays (its copy is free again)");
        for (Plug* q : all) delete q;
    }

    std::printf("%s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}

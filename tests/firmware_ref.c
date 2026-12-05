/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Stephane Schmitz */
/* The reference: a firmware's own host renderer (its tests/hostsim.c: the whole firmware DSP, every engine, the
 * sequencer idle) plays each preset of one engine on part 1 as core_test.cpp plays it on the plugin's core, and
 * writes the output (16-bit stereo, 44.1 kHz) to DIR/<engine>-<preset>.raw. Built by tests/run.sh against the
 * firmware checkout (Mini-Tone, or Mini-Vision for WTSYNTH), one process a sound (the firmware's FX buffers are statics):
 *   firmware_ref ENGINE PRESET DIR      (PRESET -1: print the engine's number of presets) */
#define main hostsim_main
#include "hostsim.c"
#undef main

#include "../tests/render_seq.h"

int main(int argc, char **argv)
{
    uint32_t e;
    int32_t pi;
    if (argc < 4)
        return 2;
    e = (uint32_t)atoi(argv[1]);
    pi = atoi(argv[2]);
    if (pi < 0) {
        printf("%u\n", (unsigned)ENGINES[e]->npresets);
        return 0;
    }
    {
        char path[512];
        FILE *f;
        int32_t o[2 * CTL];
        uint32_t b, i;
        memset(trk, 0, sizeof trk);
        host_tracks_init();
        host_preset(&trk[0], e, (uint32_t)pi);
        snprintf(path, sizeof path, "%s/%u-%d.raw", argv[3], e, pi);
        f = fopen(path, "wb");
        if (!f)
            return 1;
        for (b = 0; b < SEQ_BLOCKS; b++) {
            seq_events(b, &trk[0]);
            mix_block(o, CTL);
            for (i = 0; i < 2 * CTL; i++) {
                int16_t s = (int16_t)(o[i] > 32767 ? 32767 : o[i] < -32768 ? -32768 : o[i]);
                fwrite(&s, 2, 1, f);
            }
        }
        fclose(f);
    }
    return 0;
}

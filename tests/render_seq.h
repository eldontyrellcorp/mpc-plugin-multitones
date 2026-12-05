/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Stephane Schmitz */
/* The notes firmware_ref.c and core_test.cpp play, at block starts (32 frames): a chord, a bend, the mod wheel,
 * a fourth note over the others, the release, then the tails. 2.4 s. */
#define SEQ_BLOCKS 3300u
enum { SE_ON, SE_OFF, SE_BEND, SE_WHEEL };
static const struct { uint32_t block; uint8_t type; int16_t a, b; } SEQ[] = {
    {4, SE_ON, 48, 100}, {4, SE_ON, 55, 90}, {4, SE_ON, 60, 110}, {4, SE_ON, 64, 80},
    {600, SE_BEND, 128, 0},            /* +0.5 semitone (q8) */
    {900, SE_WHEEL, 100, 0},
    {1000, SE_ON, 72, 127},
    {1300, SE_BEND, 0, 0},
    {1500, SE_OFF, 48, 0}, {1500, SE_OFF, 55, 0}, {1500, SE_OFF, 60, 0}, {1500, SE_OFF, 64, 0}, {1500, SE_OFF, 72, 0},
    {2400, SE_ON, 67, 64}, {2440, SE_OFF, 67, 0},
};
#define SEQ_N (sizeof SEQ / sizeof SEQ[0])

#ifndef SEQ_NO_FIRMWARE
static void seq_events(uint32_t b, track_t *t)
{
    uint32_t i;
    for (i = 0; i < SEQ_N; i++) {
        if (SEQ[i].block != b)
            continue;
        switch (SEQ[i].type) {
        case SE_ON: trk_note_on(t, (uint32_t)SEQ[i].a, (uint32_t)SEQ[i].b); break;
        case SE_OFF: trk_note_off(t, (uint32_t)SEQ[i].a); break;
        case SE_BEND: midi_bend_target[0] = SEQ[i].a; break;
        case SE_WHEEL: t->mw = (uint8_t)SEQ[i].a; break;
        }
    }
}
#endif

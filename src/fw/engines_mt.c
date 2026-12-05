/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments (engines.c, which this follows)
 * Copyright (C) 2026 Stephane Schmitz */
/* MultiTones' engine table, in place of the firmware's engines.c: the same engine numbers (the firmware's
 * ENGINES[] is append-only and the engines test their own number), the same per-part engine memory, and only
 * the nine engines MultiTones plays. Every other number is ENG_GONE (silence), as the firmware's removed ones.
 *   13 WTSYNTH   Mini-Vision's eng_wt.c (its number there; 13 is a removed engine in Mini-Tone)
 *   14 SWARM  15 FMTONE  16 WAVETONE  17 FMDRUM  19 CHIP  20 DUALVCO  21 ANALOG4  25 HHLAB   Mini-Tone's eng_*.c */
#include "../../firmware/mini-tone/dsp.c"

#define ENG_MEM_PART 2048u
static union {
    uint64_t align;
    uint8_t b[ENG_MEM_PART];
} eng_mem[NPART];
static uint8_t eng_mem_owner[NPART];
#define ENG_MEM(p) ((void *)eng_mem[p].b)
#define ENG_MEM_FITS(name, size) static_assert((size) <= ENG_MEM_PART, name " state over ENG_MEM_PART")

#include "../../firmware/mini-tone/eng_swarm.c"
#include "../../firmware/mini-tone/eng_fmtone.c"
#include "../../firmware/mini-tone/eng_wavetone.c"
#include "../../firmware/mini-tone/eng_chip.c"
#include "../../firmware/mini-tone/eng_dual.c"
#include "../../firmware/mini-tone/eng_ana4.c"
#include "../../firmware/mini-vision/eng_wt.c"
#include "../../firmware/mini-tone/eng_fmdrum.c"
#include "../../firmware/mini-tone/eng_hhlab.c"

static void gone_note_on(track_t *t, voice_t *v) { (void)t; (void)v; }
static void gone_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    (void)t; (void)v; (void)out; (void)n; (void)m;
}
#define GONE_E {"-", F_INT, -128, 127, 0, 0, 0}
static const engine_t ENG_GONE = {
    .name = "-",
    .page_title = {"-", "-"},
    .edit = {GONE_E, GONE_E, GONE_E, GONE_E, GONE_E, GONE_E, GONE_E, GONE_E},
    .note_on = gone_note_on,
    .render = gone_render,
    .knob = {P_E4, P_E5, P_E6, P_REL},
};

static const engine_t *const ENGINES[NENGINES] = {
    &ENG_GONE, &ENG_GONE, &ENG_GONE, &ENG_GONE, &ENG_GONE,         /* 0..4 */
    &ENG_GONE, &ENG_GONE, &ENG_GONE, &ENG_GONE, &ENG_GONE,         /* 5..9 */
    &ENG_GONE, &ENG_GONE, &ENG_GONE, &ENG_WT, &ENG_SWARM,          /* 10..12, 13 WTSYNTH, 14 SWARM */
    &ENG_FMTONE, &ENG_WAVETONE, &ENG_FMDRUM, &ENG_GONE, &ENG_CHIP, /* 15 FMTONE, 16 WAVETONE, 17 FMDRUM, 18, 19 CHIP */
    &ENG_DUAL, &ENG_ANA4, &ENG_GONE, &ENG_GONE, &ENG_GONE,         /* 20 DUALVCO, 21 ANALOG4, 22 BRAIDS, 23 TB303, 24 TR808 (not here) */
    &ENG_HHLAB,                                                    /* 25 HHLAB */
};
static_assert(NENGINES == 26, "MultiTones builds the firmware up to HHLAB (25): core.cpp's FELUCCA_* switches");

static inline uint32_t eng_idx(uint32_t e) { return e < NENGINES ? e : 0u; }

/* engines.c eng_mem_claim: part t's engine memory goes to its engine, zeroed when another engine had it */
static void eng_mem_claim(const track_t *t)
{
    uint32_t p = (uint32_t)(t - trk), e, k, n;
    uint32_t *w;
    if (p >= NPART)
        return;
    e = eng_idx(t->engine);
    n = ENGINES[e]->mem;
    if (!n || eng_mem_owner[p] == e + 1u)
        return;
    w = (uint32_t *)ENG_MEM(p);
    for (k = 0; k < (n + 3u) / 4u; k++)
        w[k] = 0;
    eng_mem_owner[p] = (uint8_t)(e + 1u);
}

/* what the firmware's params.c and voice.c name of the engines not built here (DRUM, FM6): never selected */
#define ENGI_FM6 12u
#define FM6_OWN 8u
static const char *const N_FM6_PATCH[] = {"-"};
static int fm6_slot_ok(int32_t s) { (void)s; return 0; }
static const char *const N_DRUM_KIT[] = {"-"};
#define DK_COUNT 1
static const uint8_t DK_PLAYS[1] = {0};
static const engine_t ENG_DRUM = {.name = "DRUM"};
static voice_t *drum_reuse(track_t *t, uint32_t note) { (void)t; (void)note; return 0; }
/* ... and of TR808 (voice.c: a note on a ringing TR808 voice), not built here either */
#define ENGI_TR808 24u
static voice_t *t8_reuse(track_t *t, uint32_t note) { (void)t; (void)note; return 0; }

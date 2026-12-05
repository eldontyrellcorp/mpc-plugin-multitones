/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Stephane Schmitz */
/* HHLAB: a hi-hat of six oscillators, in the manner of the HH LAB machine of Elektron's Syntakt, as its published
 * description has it: six separately tuned oscillators (OSC1 .. OSC6), a decay (DEC) and an overdrive (OVER). Felucca's
 * own implementation, written from that description (no Elektron code or data): what is Elektron's is the idea of six
 * tunable oscillators, a decay and an overdrive; everything below is this engine's own.
 *
 * Six square waves (the metal of the analog drum machines' hats and cymbals: their sum is a dense, inharmonic chord whose
 * partials beat against each other) are summed, then a band-pass (the hat's colour, TONE) and a high-pass an octave under
 * it take the body away and leave the metal. An exponential decay (DEC, the scale of the track's DEC) is the hit's level,
 * then the overdrive (OVER), then the voice filter (TYPE CUT RES KEY, dsp.c rsvf: as CHIP's).
 *
 * OSCn: 0 .. 127 is a pitch of 24 + 0.75 x value semitones at C4 (33 Hz .. 7.9 kHz), all six moved by the played key from
 * C4 (and the bend, the track's TUNE): 42 51 56 64 65 74 (202 298 370 523 546 807 Hz, within 2 %) are the nearest steps to the six
 * frequencies of the classic analog hat circuits (205 304 370 523 540 800 Hz). The squares are not band limited: their aliases are more of the same metal.
 * TONE: the band-pass centre, 0 .. 127 = about 1.2 .. 7.6 kHz (127, the slot's TP default, is the bright hat).
 * CHOK: ON, a new hit on the track ends the ones still sounding in about 3 ms (the closed hat stops the open one).
 * OVER: the hit into a tanh, 2x (a touch of warmth) .. 26x (a square-ish fuzz), its level about the dry one.
 *
 * EDIT 1 (OSC):   OSC1 OSC2 OSC3 OSC4        EDIT 2 (OSC 2): OSC5 OSC6 DEC OVER
 * COLOR:          TONE CHOK                  FILTER:         TYPE CUT RES KEY
 * The last two pages are track parameters in the operator slots P_FM1_ATK .. P_FM4_LEVEL (engine_t.tdesc names them; the
 * pages show for HHLAB only: page_t.own). A factory preset sets them (hhl_track_loaded).
 *
 * The voice's own envelope is its amplitude (engine_t.ownenv): a key-off does not stop a hit, it ends when its decay has
 * died away; velocity scales it. At most 4 voices a part; a note on a sounding voice restarts its decay and keeps the
 * oscillators running (no click). */
#define HHL_POLY 4               /* engine_t.poly */
#define ENGI_HHLAB 25u           /* engines.c ENGINES[] (append-only) */

#define HP_CHOK P_FM1_ATK        /* the operator slots as HHLAB names them: CHOK (TP default 0: off) */
#define HP_CUT P_FM1_SUS         /* the voice filter: CUT (127), RES (0), KEY (127), as CHIP's */
#define HP_RES P_FM1_REL
#define HP_KEY P_FM1_LEVEL
#define HP_TONE P_FM2_SUS        /* (TP default 127: the bright hat) */

static const char *const N_HHL_CHOK[] = {"OFF", "ON"};

typedef struct {
    uint32_t ph[6];              /* the oscillators */
    int32_t env;                 /* the hit's level, Q24 */
    int32_t g;                   /* its gain at the end of the last block, Q15 */
    int32_t b1, b2, h1, h2;      /* the band-pass and the high-pass (rsvf states, Q8) */
    int32_t f1, f2;              /* the voice filter */
    uint8_t live, started, choke;
    uint8_t rsv;
} hhl_slot_t;
ENG_MEM_FITS("HHLAB", sizeof(hhl_slot_t) * HHL_POLY);

static const param_desc_t HHL_TD[P_FM4_LEVEL - P_FM1_ATK + 1] = {
    [HP_CHOK - P_FM1_ATK] = {"CHOK", F_ENUM, 0, 1, 0, N_HHL_CHOK, 0},
    [HP_CUT - P_FM1_ATK] = {"CUT", F_CUTOFF, 0, 127, 127, 0, 0},
    [HP_RES - P_FM1_ATK] = {"RES", F_PCT, 0, 127, 0, 0, 0},
    [HP_KEY - P_FM1_ATK] = {"KEY", F_PCT, 0, 127, 127, 0, 0},
    [HP_TONE - P_FM1_ATK] = {"TONE", F_PCT, 0, 127, 127, 0, 0},
};
static const param_desc_t *hhl_tdesc(uint32_t id)
{
    const param_desc_t *d = &HHL_TD[id - P_FM1_ATK];
    return d->label ? d : 0;
}

static hhl_slot_t *hhl_slot_of(track_t *t, voice_t *v)
{
    uint32_t i;
    if (t < &trk[0] || t >= &trk[NPART])
        return 0;
    i = (uint32_t)(v - t->v);
    return i < HHL_POLY ? (hhl_slot_t *)ENG_MEM(t - trk) + i : 0;
}

static void hhl_note_on(track_t *t, voice_t *v)
{
    hhl_slot_t *S = hhl_slot_of(t, v), *base;
    uint32_t i, k;
    if (!S)
        return;
    base = (hhl_slot_t *)ENG_MEM(t - trk);
    if (t->p[HP_CHOK] > 0)                                /* CHOK: the other hits on the track end */
        for (i = 0; i < HHL_POLY; i++)
            if (base + i != S && base[i].live)
                base[i].choke = 1;
    if (!S->live) {                                       /* from silence: the oscillators from spread phases, the filters at rest */
        for (k = 0; k < 6u; k++)
            S->ph[k] = (k + 1u) * 0x9E3779B9u + (uint32_t)(v - t->v) * 0x85EBCA6Bu;
        S->b1 = S->b2 = S->h1 = S->h2 = 0;
        S->f1 = 0;
        S->f2 = rsvf_seed(t->p[HP_RES]);
        S->g = 0;
    }
    S->live = 1;
    S->started = 0;
    S->choke = 0;
    S->env = 1 << 24;
    v->env_out = 32767;                                   /* (as FMDRUM: the hit starts at its level) */
    v->env = 1 << 24;
}

/* the hit is over: its decay has died away (once per control tick) */
static int hhl_done(track_t *t, voice_t *v)
{
    hhl_slot_t *S = hhl_slot_of(t, v);
    if (!S || !S->live)
        return 1;
    if (S->env > (1 << 12) || S->g > 4)
        return 0;
    S->live = 0;
    return 1;
}

#define HHL_CHOKE_K 14000u       /* the choke's fall a block, Q16 (about 3 ms to silence) */
static void hhl_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    hhl_slot_t *S = hhl_slot_of(t, v);
    uint32_t inc[6], ph[6], i, k, fty = (uint32_t)clamp(p[P_FTYPE], 0, 2);
    int32_t dec = clamp(p[P_E6], 0, 127), over = clamp(p[P_E7], 0, 127), tone = clamp(p[HP_TONE], 0, 127);
    int32_t key = m->pitch16 - 960, g0, g1, dg, vg = (int32_t)v->vel * 258, drive = 256 + over * 24;
    int32_t fcut = clamp(p[HP_CUT], 0, 127), fres = clamp(p[HP_RES], 0, 127), fon = fcut < 127 || fres > 0 || fty;
    int32_t b1, b2, h1, h2, f1, f2, bpc;
    rsvf_t bp, hp, rf;
    if (!S || !S->live)
        return;
    if (n > CTL)
        n = CTL;
    /* this block's level: the decay (or the choke's fall), ramped over the block */
    S->env -= mulq16(S->env, S->choke ? HHL_CHOKE_K : ENV_EXP[dec]);
    g1 = S->env >> 9;
    g0 = S->started ? S->g : g1;
    dg = (g1 - g0) >> CTL_LOG2;
    S->g = g1;
    S->started = 1;
    for (k = 0; k < 6u; k++) {
        inc[k] = cents_inc(clamp(384 + clamp(p[P_E0 + k], 0, 127) * 12 + key, 0, 2047), 0, m->fine);
        ph[k] = S->ph[k];
    }
    bpc = (70 << 8) + tone * 85;                          /* TONE 0..127: knob cutoff 70 .. 112 (about 1.2 .. 7.6 kHz) */
    rsvf_coef(&bp, bpc, 40);
    rsvf_coef(&hp, bpc - (14 << 8), 0);                   /* an octave under it (a semitone is 1.17 knob steps) */
    if (fon)
        rsvf_coef(&rf, rsvf_key(fcut, m->cutoff, clamp(p[HP_KEY], 0, 127), m->pitch16), fres);
    b1 = S->b1;
    b2 = S->b2;
    h1 = S->h1;
    h2 = S->h2;
    f1 = S->f1;
    f2 = S->f2;
    for (i = 0; i < n; i++) {
        int32_t s = 0, y;
        for (k = 0; k < 6u; k++) {                        /* the six squares, +-2700 each (six of them: +-16200) */
            s += ph[k] < 0x80000000u ? 2700 : -2700;
            ph[k] += inc[k];
        }
        y = rsvf_run(&bp, s, &b1, &b2, 1u);               /* the colour */
        y = rsvf_run(&hp, y, &h1, &h2, 2u);               /* the metal: the body taken away */
        y *= 3;                                           /* (the filters leave about a third of the squares' level: made up) */
        g0 += dg;
        y = mulq15(y, g0);
        if (over)                                         /* OVER: 2x .. 26x into a tanh (out: twice our scale, so halved) */
            y = softclip((y * drive) >> 7) >> 1;
        if (fon)
            y = rsvf_run(&rf, y, &f1, &f2, fty);
        out[i] += voice_amp(mulq15(y << 1, vg), m, i);
    }
    for (k = 0; k < 6u; k++)
        S->ph[k] = ph[k];
    S->b1 = b1;
    S->b2 = b2;
    S->h1 = h1;
    S->h2 = h2;
    S->f1 = f1;
    S->f2 = f2;
}

/* ---------------------------------------------------------------------------------------------- presets --- */
/* name, {OSC1 OSC2 OSC3 OSC4 OSC5 OSC6 DEC OVER}, {A D S R}, fenv, mono, fx, pattern */
static const preset_t HHL_PRESETS[] = {
    {"CL HAT", {42, 51, 56, 64, 65, 74, 46, 0}, {0, 70, 127, 40}, 0, 0, FX(0, 0, 10, 10), PAT(12)},
    {"OP HAT", {42, 51, 56, 64, 65, 74, 88, 0}, {0, 70, 127, 40}, 0, 0, FX(0, 0, 10, 20), PAT(12)},
    {"PEDAL HAT", {42, 51, 56, 64, 65, 74, 36, 0}, {0, 70, 127, 40}, 0, 0, FX(0, 0, 10, 10), PAT(12)},
    {"METAL HAT", {50, 61, 66, 73, 79, 86, 48, 40}, {0, 70, 127, 40}, 0, 0, FX(0, 0, 15, 15), PAT(12)},
    {"CYMBAL", {38, 47, 55, 62, 69, 77, 104, 10}, {0, 70, 127, 40}, 0, 0, FX(0, 0, 15, 30), PAT(12)},
    {"RIDE", {58, 63, 71, 76, 84, 90, 92, 0}, {0, 70, 127, 40}, 0, 0, FX(0, 0, 15, 25), PAT(12)},
    {"COWBELL", {65, 74, 65, 74, 65, 74, 58, 0}, {0, 70, 127, 40}, 0, 0, FX(0, 0, 15, 20), PAT(12)},
    {"DIRTY HAT", {42, 51, 56, 64, 65, 74, 46, 100}, {0, 70, 127, 40}, 0, 0, FX(20, 0, 10, 10), PAT(12)},
};
/* the slots of each preset (hhl_track_loaded): TONE, CHOK, then the voice filter: RES, 127 - CUT, 127 - KEY, TYPE */
static const int8_t HHL_X[NELEM(HHL_PRESETS)][6] = {
    {127, 1, 0, 0, 0, 0},        /* CL HAT: chokes the open one */
    {127, 1, 0, 0, 0, 0},        /* OP HAT */
    {110, 1, 0, 0, 0, 0},        /* PEDAL HAT */
    {127, 1, 20, 10, 0, 2},      /* METAL HAT: a high-pass on the voice */
    {90, 0, 0, 0, 0, 0},         /* CYMBAL */
    {50, 0, 0, 0, 0, 0},         /* RIDE: a lower colour, the bell */
    {20, 0, 30, 40, 0, 0},       /* COWBELL: the two squares through a low band-pass */
    {127, 1, 0, 0, 0, 0},        /* DIRTY HAT */
};

static const engine_t ENG_HHLAB = {
    .name = "HHLAB",
    .page_title = {"OSC", "OSC 2"},
    .edit = {
        {"OSC1", F_INT, 0, 127, 42, 0, 0},
        {"OSC2", F_INT, 0, 127, 51, 0, 0},
        {"OSC3", F_INT, 0, 127, 56, 0, 0},
        {"OSC4", F_INT, 0, 127, 64, 0, 0},
        {"OSC5", F_INT, 0, 127, 65, 0, 0},
        {"OSC6", F_INT, 0, 127, 74, 0, 0},
        {"DEC", F_TIME, 0, 127, 46, 0, 0},
        {"OVER", F_PCT, 0, 127, 0, 0, 0},
    },
    .presets = HHL_PRESETS,
    .npresets = NELEM(HHL_PRESETS),
    .note_on = hhl_note_on,
    .render = hhl_render,
    .tdesc = hhl_tdesc,
    .knob = {P_E0, P_E3, P_E6, P_E7},
    .poly = HHL_POLY,
    .ownenv = 1,
    .done = hhl_done,
    .mem = sizeof(hhl_slot_t) * HHL_POLY,
};

/* the preset a track just loaded (ui.c apply_preset_to, tests/hostsim.c): its slots */
static void hhl_track_loaded(track_t *t)
{
    const int8_t *x;
    if (t->eng_req != ENGI_HHLAB)
        return;
    x = HHL_X[(uint32_t)t->preset % NELEM(HHL_X)];
    t->p[HP_TONE] = x[0];
    t->p[HP_CHOK] = x[1];
    t->p[HP_RES] = x[2];
    t->p[HP_CUT] = 127 - x[3];
    t->p[HP_KEY] = 127 - x[4];
    t->p[P_FTYPE] = x[5];
}

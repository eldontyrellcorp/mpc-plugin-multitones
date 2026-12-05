/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Stephane Schmitz */
/* Inside each copy of the core (core_copy.inc): the calls src/core.h names, on part 1 (trk[0]). The other five
 * parts stay at their defaults with no voice: mix_block runs them as the firmware does, at the cost of an LFO
 * tick each. */

static void events_block(uint32_t n) { (void)n; }        /* seq.c's (the sequencer, the arpeggiator, MIDI):
                                                          * the plugin hands its notes to the part itself */

/* the values the statics below start with, taken before anything runs (the reset puts them back) */
static const decltype(pf) pf_init = pf;
static const uint32_t rng_init = rng_state, mod_seed_init = mod_seed;
static const int32_t lim_env_init = lim_env;
static const uint8_t dly_pp_init = fx_dly_pp;

#define MT_ZERO(x) memset((void *)&(x), 0, sizeof(x))

/* as hostsim.c host_tracks_init, the firmware's power-on (felucca_init): defaults, no pattern, MASTER at its top */
static void mt_defaults(void)
{
    uint32_t i, k;
    for (i = 0; i < G_COUNT; i++)
        song.g[i] = GP[i].def;
    for (k = 0; k < NTRK; k++) {
        for (i = 0; i < P_E0; i++)
            trk[k].p[i] = TP[i].def;
        for (i = 0; i < NSTEP; i++)
            trk[k].step[i].time = ST_REST;
    }
    song.master_q12 = 4096;
}

/* every mutable static of the core to its power-on value (a copy is used again by the next instance) */
static void mt_reset(void)
{
    MT_ZERO(trk); MT_ZERO(song); MT_ZERO(eng_mem); MT_ZERO(eng_mem_owner);
    /* voice.c, mod.c */
    MT_ZERO(midi_bend_q8); MT_ZERO(midi_bend_target); MT_ZERO(vage); MT_ZERO(voice_kills); MT_ZERO(esync_k);
    MT_ZERO(mod);
    mod_seed = mod_seed_init;
    rng_state = rng_init;
    /* fx.c: the buses, the reverbs, the INSERT, the master */
    MT_ZERO(dly_buf); MT_ZERO(cho_buf); MT_ZERO(rev_comb); MT_ZERO(rev_u); MT_ZERO(hl); MT_ZERO(ek_line); MT_ZERO(ek);
    MT_ZERO(fx); MT_ZERO(ins); MT_ZERO(dly_sd); MT_ZERO(dly_st); MT_ZERO(part_buf); MT_ZERO(spread_buf); MT_ZERO(spread_on);
    MT_ZERO(send_c); MT_ZERO(send_d); MT_ZERO(send_r); MT_ZERO(wet); MT_ZERO(mix_l); MT_ZERO(mix_r);
    MT_ZERO(dc_l); MT_ZERO(dc_r); MT_ZERO(dce_l); MT_ZERO(dce_r); MT_ZERO(lc_l1); MT_ZERO(lc_l2); MT_ZERO(lc_r1); MT_ZERO(lc_r2);
    MT_ZERO(lce); MT_ZERO(sb_env); MT_ZERO(sb_h1); MT_ZERO(sb_h2); MT_ZERO(sb_hl);
    MT_ZERO(sb_lp1); MT_ZERO(sb_lp2); MT_ZERO(sb_lp3); MT_ZERO(sb_lp4);
    MT_ZERO(scope_buf); MT_ZERO(scope_w);
    lim_env = lim_env_init;
    fx_dly_pp = dly_pp_init;
    MT_ZERO(fx_dly_half);
    /* perform.c (the FX hold layer, never held here), slicer.c */
    pf = pf_init;
    MT_ZERO(perf_act); MT_ZERO(perf_held); MT_ZERO(perf_k); MT_ZERO(perf_kill); MT_ZERO(perf_latched); MT_ZERO(perf_solo);
    MT_ZERO(fl_buf); MT_ZERO(sl); MT_ZERO(sl_buf); MT_ZERO(sl_lent);
    mt_defaults();
}

/* ui.c param_kept: what a sound load leaves as it is (the mix, ARP, SCL, the pattern, the SLICER, the chord keys) */
static int mt_kept(uint32_t i)
{
    return i == P_LEVEL || i == P_PAN || i == P_MUTE || (i >= P_AMODE && i <= P_SGATE) ||
           (i >= P_SLCR && i <= P_SLDEPTH) || i == P_CHRD || i == P_VOIC || i == P_SQNT;
}

/* engine e's preset pi into part 1, as ui.c apply_preset_to sets it (the sound, the sends, the engine's own slots) */
static void mt_preset(uint32_t e, uint32_t pi)
{
    static const uint8_t FX_DEF[4] = {0, 24, 28, 36};
    track_t *t = &trk[0];
    const engine_t *en = ENGINES[eng_idx(e)];
    const preset_t *p;
    uint32_t i;
    t->eng_req = (uint8_t)e;
    for (i = 0; i < 8u; i++)
        t->p[P_E0 + i] = en->edit[i].def;
    if (!en->npresets)
        return;
    pi %= en->npresets;
    p = &en->presets[pi];
    t->preset = (uint8_t)pi;
    for (i = 0; i < P_E0; i++)
        if (!mt_kept(i))
            t->p[i] = TP[i].def;
    for (i = 0; i < 8u; i++)
        t->p[P_E0 + i] = p->e[i];
    t->p[P_ATK] = p->env[0];
    t->p[P_DEC] = p->env[1];
    t->p[P_SUS] = p->env[2];
    t->p[P_REL] = p->env[3];
    t->p[P_ED_FLT] = p->fenv;
    t->p[P_VOICE] = p->mono ? V_LEGATO : V_POLY;
    for (i = 0; i < 4u; i++)
        t->p[P_DIST + i] = (int16_t)(p->fx[i] ? p->fx[i] - 1 : FX_DEF[i]);
    fmt_track_loaded(t);                              /* FMTONE: its operator slots */
    wvt_track_loaded(t);                              /* WAVETONE */
    fdr_track_loaded(t);                              /* FMDRUM */
    hhl_track_loaded(t);                              /* HHLAB */
    a4_track_loaded(t);                               /* ANALOG4 */
    swm_track_loaded(t);                              /* SWARM, CHIP, DUALVCO: the filter */
    chip_track_loaded(t);
    dual_track_loaded(t);
    wt_track_loaded(t);                               /* WTSYNTH: the filter and the oscillator envelope */
}

static void mt_set_track(int id, int v)
{
    if (id >= 0 && id < P_COUNT)
        trk[0].p[id] = (int16_t)v;
}
static void mt_set_global(int id, int v)
{
    if (id >= 0 && id < G_COUNT)
        song.g[id] = (int16_t)v;
}
/* the engine plays at once (hostsim.c host_preset): the voices of the one before are cut, its memory cleared */
static void mt_set_engine(int e)
{
    track_t *t = &trk[0];
    uint32_t i;
    if ((uint32_t)e == t->engine && t->eng_req == t->engine)
        return;
    for (i = 0; i < NVOICE; i++)
        t->v[i].active = 0;
    t->nheld = t->nmono = t->mono_note = 0;
    t->xf_on = t->xf = 0;
    t->eng_req = (uint8_t)e;
    t->engine = (uint8_t)e;
    eng_mem_claim(t);
}
static void mt_note_on(int note, int vel) { trk_note_on(&trk[0], (uint32_t)note & 127u, (uint32_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel)); }
static void mt_note_off(int note) { trk_note_off(&trk[0], (uint32_t)note & 127u); }
static void mt_all_off(void) { trk_all_off(&trk[0]); }
static void mt_bend(int q8) { midi_bend_target[0] = q8; }
static void mt_controllers(int wheel, int at, int expr)
{
    trk[0].mw = (uint8_t)(wheel & 127);
    trk[0].at = (uint8_t)(at & 127);
    trk[0].ex_off = (uint8_t)(127 - (expr & 127));
}
static void mt_block(int32_t *out) { mix_block(out, CTL); }
static int mt_voices(void)
{
    int i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += trk[0].v[i].active != 0;
    return n;
}

static const mtcore::Api api = {
    mt_reset, mt_set_track, mt_set_global, mt_set_engine, mt_note_on, mt_note_off, mt_all_off,
    mt_bend, mt_controllers, mt_block, mt_voices,
};

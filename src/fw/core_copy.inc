/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Stephane Schmitz */
/* One copy of the firmware core: core.cpp includes this inside a namespace of its own, kCopies + 1 times. The
 * firmware files are the ones hostsim.c (the firmware's host renderer) builds the DSP from, less the sequencer, the
 * UI, USB and MIDI: libc.c (fw_libc.h here), core.h, the engines (engines_mt.c), params.c, mod.c, voice.c,
 * slicer.c, fx.c (with perform.c and click.c). */
#include "fw_libc.h"
static struct { volatile uint32_t notes, buttons; } fm1_in;   /* the FM-1's keys (perform.c reads them): none here */
#include "../../firmware/mini-tone/core.h"
#include "engines_mt.c"
#include "../../firmware/mini-tone/params.c"
#include "../../firmware/mini-tone/mod.c"
#include "../../firmware/mini-tone/voice.c"
#include "../../firmware/mini-tone/slicer.c"
#include "../../firmware/mini-tone/fx.c"
#include "fw_api.h"

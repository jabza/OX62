/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - DeepCW on running audio: text out of the receiver's audio as it comes (deepcw_stream.c)
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 *
 *  Changed for OX62, December 2026: a step gives its characters with the moment each was heard, in place of two texts.
 */

#pragma once

#include "deepcw_model.h"

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DEEPCW_RATE     4000    /* deepcw_feed() wants this rate: the CW receiver's (cw_decoder/rx_defs.h) */
#define DEEPCW_WINDOW_S 8       /* the audio a step reads again, at most */

typedef struct deepcw deepcw_t;

/* On a loaded model, which stays the caller's. NULL: no memory */
deepcw_t *deepcw_new(deepcw_model_t *model);
void      deepcw_free(deepcw_t *d);

/* The audio and the text not yet given are forgotten: a new station, a new frequency */
void deepcw_reset(deepcw_t *d);

/* Audio at DEEPCW_RATE, kept for the next steps (the last 16 s) */
void deepcw_feed(deepcw_t *d, const float *x, size_t n);

typedef struct {
    char  text;     /* one of deepcw_chars, a ' ' between words */
    bool  settled;  /* given now for good; the others are the reading of the last stretch as it stands */
    float at;       /* seconds since the reset, about the middle of what it was read from */
    float likely;   /* settled ones: the log of how likely this and nothing else is between its neighbours, 0 at best */
} deepcw_letter_t;

#define DEEPCW_LETTERS 512      /* a step gives fewer: they are from 16 s at most */

/* One step: the model over the last DEEPCW_WINDOW_S of audio, reading the station at tone_hz (the three 12.5 Hz bins
 * around it), and where nothing is keyed there one within 50 Hz of it, joined with the steps before. out gets first
 * what is settled now, in order, never given twice (a word's ' ' as soon as its pause is settled), then the reading of
 * the audio after it, to show ahead: that is replaced at every step. A character settles about 2 s after it was heard:
 * until then later audio may still change it. last: the end of a listening period, everything heard so far is settled
 * and given, and a reset follows. Returns how many. With less than a second of audio since a reset nothing is read. One
 * thread at a time with deepcw_feed() */
int deepcw_step(deepcw_t *d, float tone_hz, bool last, deepcw_letter_t out[DEEPCW_LETTERS]);

#ifdef __cplusplus
}
#endif

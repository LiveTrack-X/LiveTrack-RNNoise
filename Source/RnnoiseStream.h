// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#pragma once

#include <rnnoise.h>

#ifdef __cplusplus
extern "C" {
#endif

// Only call with the immutable embedded model during processor construction.
int livetrack_prepare_embedded (const DenoiseState* state);

// The two prepared states must be distinct and belong to the same audio stream.
void livetrack_continue_stream (DenoiseState* next, const DenoiseState* current);

typedef struct LiveTrackPair LiveTrackPair;

// Prepare one scratch buffer for two distinct V1 states. Unsupported CPUs,
// incompatible models and allocation failure all use the normal single path.
LiveTrackPair* livetrack_create_pair (DenoiseState* left, DenoiseState* right);
void livetrack_destroy_pair (LiveTrackPair* work);

/** Compute two V1 frames using independent recurrent state. Returns the maximum
    VAD probability, with separate scalar calls when vectorisation is unavailable. */
float livetrack_process_pair (LiveTrackPair* work, DenoiseState* left, DenoiseState* right,
                              float* outLeft, float* outRight, const float* inLeft, const float* inRight);

#ifdef __cplusplus
}
#endif

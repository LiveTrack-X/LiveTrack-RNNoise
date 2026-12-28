// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#ifndef LIVETRACK_PACKED_H
#define LIVETRACK_PACKED_H

#include "nnet.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { LT_MATRIX_COUNT = 6, LT_TILE_LANES = 4, LT_TILE_HEADER = 2 * LT_TILE_LANES + 1 };

/* A tile describes four groups of eight rows. The nine header values are
 * four destination offsets, the shared length and four tail lengths.
 * Column offsets follow in consumption order, with 32 coefficients each.
 * The common prefix interleaves the four groups. Tails follow by group. */
typedef struct LiveTrackPacked {
    const int *index;
    const float *weights;
} LiveTrackPacked;

/* Only for the plug-in's decoded, immutable, module-lifetime weight blob.
 * The first call builds the optional layout once for this module. An
 * allocation or layout failure leaves the original path active until unload.
 * Never pass temporary or per-instance weights here. */
int livetrack_prepare_packed(const LinearLayer *const layers[LT_MATRIX_COUNT]);
const LiveTrackPacked *livetrack_find_packed(const LinearLayer *layer);

/* The same ownership rule applies to these two optional convolution
 * layouts. For each group of 32 outputs all input columns are contiguous. */
int livetrack_prepare_convolutions(const LinearLayer *first, const LinearLayer *second);
const float *livetrack_find_convolution(const LinearLayer *layer);

#ifdef __cplusplus
}
#endif
#endif

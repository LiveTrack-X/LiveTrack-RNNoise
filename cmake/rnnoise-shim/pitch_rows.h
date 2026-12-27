// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack

#ifndef LIVETRACK_PITCH_ROWS_H
#define LIVETRACK_PITCH_ROWS_H

#include "pitch.h"

/* Link the same SSE2 kernel into the pitch search and its reference test.
 * Compiling an inline copy in a host that defaults to FMA changes rounding. */
void livetrack_pitch_xcorr(const float *x, const float *y, float *dst, int length, int count);

#endif

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "kiss_fft.h"

/* Specialize the pinned RNNoise float plan. Input and output must be separate. */
void livetrack_fft960(const kiss_fft_state *plan, const kiss_fft_cpx *input, kiss_fft_cpx *out);

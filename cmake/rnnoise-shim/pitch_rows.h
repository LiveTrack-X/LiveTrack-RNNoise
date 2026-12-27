// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack

#ifndef LIVETRACK_PITCH_ROWS_H
#define LIVETRACK_PITCH_ROWS_H

#include "pitch.h"
#include <xmmintrin.h>

/* SSE2 is baseline on x64. Each lane accumulates a different pitch lag,
 * visiting every sample in the reference order. Only whole vectors are
 * read. The last partial group uses the original correlation routine. */
static inline void livetrack_pitch_xcorr(const float *x, const float *y, float *dst,
                                         int length, int count)
{
    int i = 0;
    for (; i + 16 <= count; i += 16)
    {
        __m128 a = _mm_setzero_ps(), b = a, c = a, d = a;
        for (int j = 0; j < length; ++j)
        {
            const __m128 value = _mm_set1_ps(x[j]);
            const float *s = y + i + j;
            a = _mm_add_ps(a, _mm_mul_ps(value, _mm_loadu_ps(s)));
            b = _mm_add_ps(b, _mm_mul_ps(value, _mm_loadu_ps(s + 4)));
            c = _mm_add_ps(c, _mm_mul_ps(value, _mm_loadu_ps(s + 8)));
            d = _mm_add_ps(d, _mm_mul_ps(value, _mm_loadu_ps(s + 12)));
        }
        _mm_storeu_ps(dst + i, a);
        _mm_storeu_ps(dst + i + 4, b);
        _mm_storeu_ps(dst + i + 8, c);
        _mm_storeu_ps(dst + i + 12, d);
    }
    if (i < count)
        rnn_pitch_xcorr(x, y + i, dst + i, length, count - i);
}
#endif

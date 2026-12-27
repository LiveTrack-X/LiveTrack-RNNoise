// SPDX-License-Identifier: GPL-3.0-or-later AND BSD-2-Clause
// Copyright (C) 2026 LiveTrack
// Four independent lanes of the RNNoise v0.2 KISS-FFT butterflies.
/*Copyright (c) 2003-2004, Mark Borgerding
  Lots of modifications by Jean-Marc Valin
  Copyright (c) 2005-2007, Xiph.Org Foundation
  Copyright (c) 2008,      Xiph.Org Foundation, CSIRO

  All rights reserved.

  Redistribution and use in source and binary forms, with or without
   modification, are permitted provided that the following conditions are met:

    * Redistributions of source code must retain the above copyright notice,
       this list of conditions and the following disclaimer.
    * Redistributions in binary form must reproduce the above copyright notice,
       this list of conditions and the following disclaimer in the
       documentation and/or other materials provided with the distribution.

  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
  POSSIBILITY OF SUCH DAMAGE.*/

#include "fft960.h"
#include <emmintrin.h>
#include <string.h>

#if defined(_MSC_VER)
#define LT_INLINE static __forceinline
#else
#define LT_INLINE static inline __attribute__((always_inline))
#endif

/* The five stages of rnn_kfft have radices 4,4,4,3,5. Preserve the order of
 * every multiply, add and subtract. Keep four real values and four imaginary
 * values together between stages, using only the caller's output storage. */
typedef struct
{
    __m128 r, i;
} Quad;
typedef struct
{
    Quad a, b, c, d;
} Group;
typedef char CheckPlanSizes
    [(sizeof(Quad) == 4 * sizeof(kiss_fft_cpx) && sizeof(kiss_twiddle_cpx) == sizeof(kiss_fft_cpx)) ? 1 : -1];

LT_INLINE __m128i load_one(const unsigned char *p)
{
    long long pair;
    memcpy(&pair, p, sizeof(pair));
    return _mm_cvtsi64_si128(pair);
}

LT_INLINE Quad gather(const void *source, int stride)
{
    const unsigned char *p = (const unsigned char *)source;
    const int step = stride * sizeof(kiss_fft_cpx);
    __m128 a, b;
    if (stride == 1)
    {
        memcpy(&a, p, sizeof(a));
        memcpy(&b, p + sizeof(a), sizeof(b));
    }
    else
    {
        a = _mm_castsi128_ps(_mm_unpacklo_epi64(load_one(p), load_one(p + step)));
        b = _mm_castsi128_ps(_mm_unpacklo_epi64(load_one(p + 2 * step), load_one(p + 3 * step)));
    }
    Quad v;
    v.r = _mm_shuffle_ps(a, b, _MM_SHUFFLE(2, 0, 2, 0));
    v.i = _mm_shuffle_ps(a, b, _MM_SHUFFLE(3, 1, 3, 1));
    return v;
}
LT_INLINE Quad get(const kiss_fft_cpx *p)
{
    Quad v;
    memcpy(&v, p, sizeof(v));
    return v;
}
LT_INLINE void put(kiss_fft_cpx *p, Quad v)
{
    memcpy(p, &v, sizeof(v));
}
LT_INLINE void write_result(kiss_fft_cpx *p, Quad v)
{
    __m128 a = _mm_unpacklo_ps(v.r, v.i);
    __m128 b = _mm_unpackhi_ps(v.r, v.i);
    memcpy(p, &a, sizeof(a));
    memcpy(p + 2, &b, sizeof(b));
}
LT_INLINE Quad plus(Quad a, Quad b)
{
    Quad v;
    v.r = _mm_add_ps(a.r, b.r);
    v.i = _mm_add_ps(a.i, b.i);
    return v;
}
LT_INLINE Quad minus(Quad a, Quad b)
{
    Quad v;
    v.r = _mm_sub_ps(a.r, b.r);
    v.i = _mm_sub_ps(a.i, b.i);
    return v;
}
LT_INLINE Quad scale(Quad a, float factor)
{
    Quad v;
    __m128 gain = _mm_set1_ps(factor);
    v.r = _mm_mul_ps(a.r, gain);
    v.i = _mm_mul_ps(a.i, gain);
    return v;
}
LT_INLINE Quad mult(Quad a, Quad b)
{
    Quad v;
    v.r = _mm_sub_ps(_mm_mul_ps(a.r, b.r), _mm_mul_ps(a.i, b.i));
    v.i = _mm_add_ps(_mm_mul_ps(a.r, b.i), _mm_mul_ps(a.i, b.r));
    return v;
}
LT_INLINE void butterfly4(Group *o)
{
    const Quad u = plus(o->a, o->c);
    const Quad v = minus(o->a, o->c);
    const Quad w = plus(o->b, o->d);
    const Quad x = minus(o->b, o->d);
    o->a = plus(u, w);
    o->c = minus(u, w);
    o->b.r = _mm_add_ps(v.r, x.i);
    o->b.i = _mm_sub_ps(v.i, x.r);
    o->d.r = _mm_sub_ps(v.r, x.i);
    o->d.i = _mm_add_ps(v.i, x.r);
}
LT_INLINE void finish4(Group *v, Quad u1, Quad u2, Quad u3, kiss_fft_cpx *p, int span)
{
    v->b = mult(v->b, u1);
    v->c = mult(v->c, u2);
    v->d = mult(v->d, u3);
    butterfly4(v);
    put(p, v->a);
    put(p + span, v->b);
    put(p + 2 * span, v->c);
    put(p + 3 * span, v->d);
}

/* Fuse the first two stages so the bit reversal needs only 60 table entries. */
static void first16(const kiss_fft_state *st, const kiss_fft_cpx *x, kiss_fft_cpx *y)
{
    const Quad u1 = gather(st->twiddles, 60);
    const Quad u2 = gather(st->twiddles, 120);
    const Quad u3 = gather(st->twiddles, 180);
    for (int i = 0; i < 60; i++)
    {
        /* bitrev[i + 60*j + 240*k] = bitrev[i] + 4*j + k */
        Group v;
        v.a = scale(gather(x + i, 60), st->scale);
        v.b = scale(gather(x + i + 240, 60), st->scale);
        v.c = scale(gather(x + i + 480, 60), st->scale);
        v.d = scale(gather(x + i + 720, 60), st->scale);
        butterfly4(&v);
        _MM_TRANSPOSE4_PS(v.a.r, v.b.r, v.c.r, v.d.r);
        _MM_TRANSPOSE4_PS(v.a.i, v.b.i, v.c.i, v.d.i);
        finish4(&v, u1, u2, u3, y + st->bitrev[i], 4);
    }
}

static void groups64(const kiss_twiddle_cpx *w, kiss_fft_cpx *y)
{
    for (int i = 0; i < 16; i += 4)
    {
        const Quad u1 = gather(w + 15 * i, 15);
        const Quad u2 = gather(w + 30 * i, 30);
        const Quad u3 = gather(w + 45 * i, 45);
        for (int base = i; base < 960; base += 64)
        {
            kiss_fft_cpx *p = y + base;
            Group v = {get(p), get(p + 16), get(p + 32), get(p + 48)};
            finish4(&v, u1, u2, u3, p, 16);
        }
    }
}

static void groups192(const kiss_twiddle_cpx *w, kiss_fft_cpx *y)
{
    for (int i = 0; i < 64; i += 4)
    {
        const Quad u1 = gather(w + 5 * i, 5);
        const Quad u2 = gather(w + 10 * i, 10);
        for (int base = i; base < 960; base += 192)
        {
            kiss_fft_cpx *p = y + base;
            const Quad a = get(p);
            const Quad b = mult(get(p + 64), u1);
            const Quad c = mult(get(p + 128), u2);
            const Quad s = plus(b, c);
            const Quad t = minus(a, scale(s, .5f));
            const Quad d = scale(minus(b, c), w[320].i);
            Quad u, v;
            u.r = _mm_sub_ps(t.r, d.i);
            u.i = _mm_add_ps(t.i, d.r);
            v.r = _mm_add_ps(t.r, d.i);
            v.i = _mm_sub_ps(t.i, d.r);
            put(p, plus(a, s));
            put(p + 64, u);
            put(p + 128, v);
        }
    }
}

static void finish960(const kiss_twiddle_cpx *w, kiss_fft_cpx *y)
{
    const kiss_twiddle_cpx a = w[192], b = w[384];
    for (int i = 0; i < 192; i += 4)
    {
        kiss_fft_cpx *p = y + i;
        const Quad x = get(p);
        const Quad x1 = mult(get(p + 192), gather(w + i, 1));
        const Quad x2 = mult(get(p + 384), gather(w + 2 * i, 2));
        const Quad x3 = mult(get(p + 576), gather(w + 3 * i, 3));
        const Quad x4 = mult(get(p + 768), gather(w + 4 * i, 4));
        const Quad r = plus(x1, x4), s = plus(x2, x3);
        const Quad u = minus(x1, x4), v = minus(x2, x3);
        const Quad first = plus(x, plus(scale(r, a.r), scale(s, b.r)));
        const Quad second = plus(x, plus(scale(r, b.r), scale(s, a.r)));
        const Quad q = plus(scale(u, a.i), scale(v, b.i));
        const Quad j = scale(v, a.i), k = scale(u, b.i);
        Quad z, h;
        z.r = q.i;
        z.i = _mm_xor_ps(q.r, _mm_set1_ps(-0.f));
        h.r = _mm_sub_ps(j.i, k.i);
        h.i = _mm_sub_ps(k.r, j.r);
        write_result(p, plus(x, plus(r, s)));
        write_result(p + 192, minus(first, z));
        write_result(p + 384, plus(second, h));
        write_result(p + 576, minus(second, h));
        write_result(p + 768, plus(first, z));
    }
}

void livetrack_fft960(const kiss_fft_state *st, const kiss_fft_cpx *x, kiss_fft_cpx *y)
{
    extern const kiss_fft_state rnn_kfft;
    if (st != &rnn_kfft)
    {
        rnn_fft_c(st, x, y);
        return;
    }
    first16(st, x, y);
    groups64(st->twiddles, y);
    groups192(st->twiddles, y);
    finish960(st->twiddles, y);
}

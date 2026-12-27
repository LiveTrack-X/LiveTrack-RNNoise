// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack

#include "livetrack_dispatch.h"
#include <immintrin.h>

/* Each RNNoise sparse block contains four columns of eight contiguous
 * coefficients. Keep their accumulation order identical to compute_linear_c.
 * Independent accumulators let the CPU work on four row groups at once. */
static inline __m256 add_block(__m256 sum, const float *w, const float *x)
{
    for (int column = 0; column < 4; ++column)
        sum = _mm256_add_ps(sum, _mm256_mul_ps(_mm256_loadu_ps(w + 8 * column),
                                               _mm256_broadcast_ss(x + column)));
    return sum;
}

static void sparse_rows(float *out, const float *w, const int *index, int rows, const float *in)
{
    for (int row = 0; row < rows; row += 32)
    {
        int count[4];
        const int *columns[4];
        const float *weights[4];
        int shared = *index;
        for (int i = 0; i < 4; ++i)
        {
            count[i] = *index++;
            if (count[i] < shared) shared = count[i];
            columns[i] = index;
            weights[i] = w;
            index += count[i];
            w += count[i] * 32;
        }

        __m256 a = _mm256_setzero_ps(), b = a, c = a, d = a;
        for (int j = 0; j < shared; ++j)
        {
            a = add_block(a, weights[0] + 32*j, in + columns[0][j]);
            b = add_block(b, weights[1] + 32*j, in + columns[1][j]);
            c = add_block(c, weights[2] + 32*j, in + columns[2][j]);
            d = add_block(d, weights[3] + 32*j, in + columns[3][j]);
        }
        /* Counts vary by group, including empty groups. Finish each tail. */
        for (int j = shared; j < count[0]; ++j) a = add_block(a, weights[0] + 32*j, in + columns[0][j]);
        for (int j = shared; j < count[1]; ++j) b = add_block(b, weights[1] + 32*j, in + columns[1][j]);
        for (int j = shared; j < count[2]; ++j) c = add_block(c, weights[2] + 32*j, in + columns[2][j]);
        for (int j = shared; j < count[3]; ++j) d = add_block(d, weights[3] + 32*j, in + columns[3][j]);
        _mm256_storeu_ps(out + row, a);
        _mm256_storeu_ps(out + row + 8, b);
        _mm256_storeu_ps(out + row + 16, c);
        _mm256_storeu_ps(out + row + 24, d);
    }
}

static void dense_rows(float *out, const float *w, int rows, int cols, const float *in)
{
    for (int row = 0; row < rows; row += 32)
    {
        __m256 a = _mm256_setzero_ps(), b = a, c = a, d = a;
        for (int col = 0; col < cols; ++col)
        {
            const float *p = w + col * rows + row;
            const __m256 x = _mm256_broadcast_ss(in + col);
            a = _mm256_add_ps(a, _mm256_mul_ps(_mm256_loadu_ps(p), x));
            b = _mm256_add_ps(b, _mm256_mul_ps(_mm256_loadu_ps(p + 8), x));
            c = _mm256_add_ps(c, _mm256_mul_ps(_mm256_loadu_ps(p + 16), x));
            d = _mm256_add_ps(d, _mm256_mul_ps(_mm256_loadu_ps(p + 24), x));
        }
        _mm256_storeu_ps(out + row, a);
        _mm256_storeu_ps(out + row + 8, b);
        _mm256_storeu_ps(out + row + 16, c);
        _mm256_storeu_ps(out + row + 24, d);
    }
}

void livetrack_float_rows_avx(const LinearLayer *layer, float *out, const float *in)
{
    const int rows = layer->nb_outputs;
    const int cols = layer->nb_inputs;
    if (layer->weights_idx)
        sparse_rows(out, layer->float_weights, layer->weights_idx, rows, in);
    else
        dense_rows(out, layer->float_weights, rows, cols, in);

    if (layer->bias)
        for (int row = 0; row < rows; row += 8)
            _mm256_storeu_ps(out + row, _mm256_add_ps(_mm256_loadu_ps(out + row),
                                                       _mm256_loadu_ps(layer->bias + row)));
    if (layer->diag)
        for (int i = 0; i < cols; ++i)
        {
            out[i] += layer->diag[i] * in[i];
            out[cols + i] += layer->diag[cols + i] * in[i];
            out[2 * cols + i] += layer->diag[2 * cols + i] * in[i];
        }
}

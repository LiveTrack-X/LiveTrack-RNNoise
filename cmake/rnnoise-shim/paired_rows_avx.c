// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack

#include "livetrack_dispatch.h"
#include <immintrin.h>

/* The two channels have different histories. Load a block of eight
 * coefficients once, keeping the scalar accumulation order on each side. */
typedef struct { __m256 left, right; } RowPair;

static inline void add_column(RowPair *pair, const float *w, __m256 a, __m256 b)
{
    const __m256 weights = _mm256_loadu_ps(w);
    pair->left = _mm256_add_ps(pair->left, _mm256_mul_ps(weights, a));
    pair->right = _mm256_add_ps(pair->right, _mm256_mul_ps(weights, b));
}

static inline void add_sparse_block(RowPair *pair, const float *w,
                                    const float *left, const float *right)
{
    for (int col = 0; col < 4; ++col)
        add_column(pair, w + col * 8, _mm256_broadcast_ss(left + col),
                   _mm256_broadcast_ss(right + col));
}

static inline void store_pair(float *left, float *right, const RowPair *pair)
{
    _mm256_storeu_ps(left, pair->left);
    _mm256_storeu_ps(right, pair->right);
}

void livetrack_pair_rows_avx(const LinearLayer *layer, float *out_l, float *out_r,
                             const float *left, const float *right)
{
    const int rows = layer->nb_outputs;
    const int cols = layer->nb_inputs;
    const int *index = layer->weights_idx;
    const float *w = layer->float_weights;
    for (int row = 0; row < rows; row += 32)
    {
        const RowPair empty = { _mm256_setzero_ps(), _mm256_setzero_ps() };
        RowPair a = empty, b = empty, c = empty, d = empty;
        if (index)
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
            for (int j = 0; j < shared; ++j)
            {
                add_sparse_block(&a, weights[0] + 32 * j, left + columns[0][j], right + columns[0][j]);
                add_sparse_block(&b, weights[1] + 32 * j, left + columns[1][j], right + columns[1][j]);
                add_sparse_block(&c, weights[2] + 32 * j, left + columns[2][j], right + columns[2][j]);
                add_sparse_block(&d, weights[3] + 32 * j, left + columns[3][j], right + columns[3][j]);
            }
            for (int j = shared; j < count[0]; ++j)
                add_sparse_block(&a, weights[0] + 32 * j, left + columns[0][j], right + columns[0][j]);
            for (int j = shared; j < count[1]; ++j)
                add_sparse_block(&b, weights[1] + 32 * j, left + columns[1][j], right + columns[1][j]);
            for (int j = shared; j < count[2]; ++j)
                add_sparse_block(&c, weights[2] + 32 * j, left + columns[2][j], right + columns[2][j]);
            for (int j = shared; j < count[3]; ++j)
                add_sparse_block(&d, weights[3] + 32 * j, left + columns[3][j], right + columns[3][j]);
        }
        else
        {
            for (int col = 0; col < cols; ++col)
            {
                const float *p = w + col * rows + row;
                const __m256 x = _mm256_broadcast_ss(left + col);
                const __m256 y = _mm256_broadcast_ss(right + col);
                add_column(&a, p, x, y);
                add_column(&b, p + 8, x, y);
                add_column(&c, p + 16, x, y);
                add_column(&d, p + 24, x, y);
            }
        }
        store_pair(out_l + row, out_r + row, &a);
        store_pair(out_l + row + 8, out_r + row + 8, &b);
        store_pair(out_l + row + 16, out_r + row + 16, &c);
        store_pair(out_l + row + 24, out_r + row + 24, &d);
    }
    if (layer->bias)
        for (int row = 0; row < rows; row += 8)
        {
            const __m256 bias = _mm256_loadu_ps(layer->bias + row);
            _mm256_storeu_ps(out_l + row, _mm256_add_ps(_mm256_loadu_ps(out_l + row), bias));
            _mm256_storeu_ps(out_r + row, _mm256_add_ps(_mm256_loadu_ps(out_r + row), bias));
        }
    if (layer->diag)
        for (int base = 0; base < rows; base += cols)
            for (int i = 0; i < cols; i += 8)
            {
                const __m256 scale = _mm256_loadu_ps(layer->diag + base + i);
                float *yl = out_l + base + i;
                float *yr = out_r + base + i;
                _mm256_storeu_ps(yl, _mm256_add_ps(_mm256_loadu_ps(yl), _mm256_mul_ps(scale, _mm256_loadu_ps(left + i))));
                _mm256_storeu_ps(yr, _mm256_add_ps(_mm256_loadu_ps(yr), _mm256_mul_ps(scale, _mm256_loadu_ps(right + i))));
            }
}

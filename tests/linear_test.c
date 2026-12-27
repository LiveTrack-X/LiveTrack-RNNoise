/* Compare the optimized and reference paths element-for-element, including sparse
 * GRU blocks, diagonal terms, biases, and the fallback on every machine. */
#include "livetrack_dispatch.h"
#include "pitch_rows.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static uint32_t seed = 0x1234ef17u;
static float value(void)
{
    seed = 1664525u * seed + 1013904223u;
    return ((int)(seed >> 9) - 4194304) * (1.0f / 4194304.0f);
}

static int pitch_parity(void)
{
    float x[240], y[240 + 147 - 1], reference[147], output[147];
    const int widths[] = {1, 3, 4, 15, 16, 17, 32, 37, 146, 147};
    for (int k = 0; k < 40; ++k)
    {
        const int length = k % 2 ? 240 : 137;
        for (int i = 0; i < length; ++i) x[i] = k ? value() * 1000.f : 0.f;
        for (int j = 0; j < length + 146; ++j) y[j] = value() * 1000.f;
        for (size_t w = 0; w < sizeof(widths) / sizeof(*widths); ++w)
        {
            memset(reference, 0x5a, sizeof(reference));
            memset(output, 0x5a, sizeof(output));
            rnn_pitch_xcorr(x, y, reference, length, widths[w]);
            livetrack_pitch_xcorr(x, y, output, length, widths[w]);
            if (memcmp(output, reference, sizeof(output)) != 0)
            {
                fprintf(stderr, "pitch mismatch for %d samples, %d lags\n", length, widths[w]);
                return 1;
            }
        }
    }
    return 0;
}

static int test(int rows, int cols, int sparse, int diagonal, int avx)
{
    static float weights[1152 * 384], x[1536], bias[1152], diag[1152];
    static int index[1152 / 8 * (384 / 4 + 1)];
    float actual[1152], expected[1152];
    float x_r[1536], actual_r[1152], expected_r[1152];
    int n = 0;
    LinearLayer linear = {0};
    linear.nb_inputs = cols;
    linear.nb_outputs = rows;
    linear.float_weights = weights;
    linear.bias = (rows == 32 && cols == 16) ? NULL : bias;
    linear.diag = diagonal ? diag : NULL;
    linear.weights_idx = sparse ? index : NULL;
    if (sparse)
    {
        for (int i = 0; i < rows; i += 8)
        {
            const int begin = n++;
            for (int j = 0; j < cols; j += 4)
                if (i != 8 && (i == 16 || value() < -0.25f)) index[n++] = j;
            index[begin] = n - begin - 1;
        }
    }
    for (int i = 0; i < rows * cols; ++i) weights[i] = value();
    for (int i = 0; i < rows; ++i)
    {
        bias[i] = value();
        diag[i] = value();
    }
    for (int k = 0; k < 32; ++k)
    {
        for (int j = 0; j < cols; ++j) x[j] = value();
        compute_linear_c(&linear, expected, x);
        for (int mode = 0; mode <= avx; ++mode)
        {
            memset(actual, 0, sizeof(actual));
            livetrack_linear(&linear, actual, x, mode);
            if (memcmp(actual, expected, (size_t)rows * sizeof(float)) != 0)
            {
                fprintf(stderr, "linear %dx%d sparse=%d diagonal=%d AVX=%d mismatch\n",
                        rows, cols, sparse, diagonal, mode);
                return 1;
            }
        }
        if (avx && rows % 32 == 0)
        {
            for (int j = 0; j < cols; ++j) x_r[j] = value();
            compute_linear_c(&linear, expected_r, x_r);
            memset(actual, 0, sizeof(actual));
            memset(actual_r, 0, sizeof(actual_r));
            livetrack_pair_rows_avx(&linear, actual, actual_r, x, x_r);
            if (memcmp(actual, expected, (size_t)rows * sizeof(float)) != 0
                || memcmp(actual_r, expected_r, (size_t)rows * sizeof(float)) != 0)
            {
                fprintf(stderr, "stereo %dx%d sparse=%d diagonal=%d mismatch\n",
                        rows, cols, sparse, diagonal);
                return 1;
            }
        }
    }
    return 0;
}

int main(void)
{
    const int avx = livetrack_has_avx();
    printf("Testing fallback and %s\n", avx ? "AVX" : "baseline-only CPU");
    return test(128, 195, 0, 0, avx) || test(384, 384, 0, 0, avx)
        || test(1152, 384, 1, 0, avx) || test(1152, 384, 1, 1, avx)
        || test(8, 384, 1, 0, avx) || test(32, 16, 1, 0, avx)
        || test(32, 1536, 0, 0, avx) || test(1, 1536, 0, 0, avx)
        || pitch_parity();
}

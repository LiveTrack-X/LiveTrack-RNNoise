// SPDX-License-Identifier: GPL-3.0-or-later
// Compare the production transform with the unmodified KISS-FFT implementation.
#include "fft960.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern const kiss_fft_state rnn_kfft;
enum
{
    length = 960
};
static uint32_t sequence = 0x72512ee4u;

static float random_float(void)
{
    sequence = 1664525u * sequence + 1013904223u;
    return (int32_t)(sequence >> 8) * (1.f / 8388608.f) - 1.f;
}

static int compare(int index, const kiss_fft_cpx *x)
{
    kiss_fft_cpx reference[length];
    kiss_fft_cpx guard[length + 4];
    int offset = 1 + index % 3;
    kiss_fft_cpx *out = guard + offset;
    memset(guard, 0x5a, sizeof(guard));
    rnn_fft_c(&rnn_kfft, x, reference);
    livetrack_fft960(&rnn_kfft, x, out);
    for (int k = 0; k < length; ++k)
    {
        if (memcmp(out + k, reference + k, sizeof(*out)) != 0)
        {
            fprintf(stderr, "FFT mismatch in case %d at bin %d\n", index, k);
            return 1;
        }
    }
    for (size_t j = 0; j < sizeof(guard); ++j)
        if ((j < offset * sizeof(*out) || j >= (offset + length) * sizeof(*out)) &&
            ((unsigned char *)guard)[j] != 0x5a)
        {
            fprintf(stderr, "Output overrun in case %d\n", index);
            return 1;
        }
    return 0;
}

int main(void)
{
    kiss_fft_cpx storage[length + 3];
    const int factors[] = {5, 192, 3, 64, 4, 16, 4, 4, 4, 1};
    int count = 0;
    if (rnn_kfft.nfft != length || rnn_kfft.shift > 0)
        return 1;
    for (size_t k = 0; k < sizeof(factors) / sizeof(factors[0]); ++k)
        if (rnn_kfft.factors[k] != factors[k])
            return 1;
    for (int i = 0; i < 60; ++i)
        for (int j = 0; j < 4; ++j)
            for (int k = 0; k < 4; ++k)
                if (rnn_kfft.bitrev[i + 60 * j + 240 * k] != rnn_kfft.bitrev[i] + 4 * j + k)
                    return 1;
    memset(storage, 0, sizeof(storage));
    if (compare(count++, storage))
        return 1;
    for (int i = 0; i < length; ++i)
    {
        storage[i].r = 1.f;
        if (compare(count++, storage))
            return 1;
        storage[i].r = 0.f;
        storage[i].i = -1.f;
        if (compare(count++, storage))
            return 1;
        storage[i].i = 0.f;
    }
    for (int i = 0; i < 512; ++i)
    {
        const float scale = ldexpf(1.f, (i * 13) % 205 - 127);
        kiss_fft_cpx *x = storage + i % 4;
        for (int k = 0; k < length; ++k)
        {
            x[k].r = i % 7 == 0 ? -0.f : scale * random_float();
            x[k].i = i % 3 == 0 ? 0.f : scale * random_float();
        }
        if (i % 4 == 2)
            for (int k = length / 2 + 1; k < length; ++k)
            {
                x[k].r = x[length - k].r;
                x[k].i = -x[length - k].i;
            }
        if (compare(count++, x))
            return 1;
    }
    printf("Matched all %d transforms at %d points.\n", count, length);
    return 0;
}

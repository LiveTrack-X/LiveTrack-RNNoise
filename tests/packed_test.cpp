// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
//
// Each fixture runs in its own process. The packed matrices live for the
// lifetime of the module and can never be replaced by another model.
#include "LiveTrackRNNoiseModelData.h"
#include "RnnoiseStream.h"

extern "C" {
#include "livetrack_dispatch.h"
#include "packed.h"
#include "rnnoise_data.h"
}

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf (stderr, "Line %d failed: %s\n", __LINE__, #condition); \
    std::abort(); \
} } while (false)

namespace
{
constexpr int width = 384, rows = 3 * width;
using LayerSet = std::array<const LinearLayer*, LT_MATRIX_COUNT>;
using Input = std::array<float, width>;
using Output = std::array<float, rows>;

struct Fixture
{
    std::array<float, rows> bias {}, diag {};
    std::vector<float> weights;
    std::vector<int> codes;
    LinearLayer layer {};

    void init (int id)
    {
        // Empty and full groups, alternating lengths, repeated lengths and
        // rows with large tails. Exercise non-monotone column order too.
        for (int r = 0; r < rows / 8; ++r)
        {
            int count = (r * 71 + 13 * id) % (width / 4 + 1);
            if (id == 0) count = 0;
            if (id == 1) count = width / 4;
            if (id == 2) count = (r & 1) ? 3 : 4;
            if (id == 3) count = (r % 4 == 0) ? 1 : 55;
            codes.push_back (count);
            for (int c = 0; c < count; ++c)
            {
                codes.push_back (((c * 29 + r) % (width / 4)) * 4);
                for (int i = 0; i < 32; ++i)
                    weights.push_back (std::sin (float (c * 379 + i * 47 + r * 27)) / 8.0f);
            }
        }
        if (weights.empty())
            weights.resize (1);
        for (int i = 0; i < rows; ++i)
        {
            bias[i] = std::cos (float (i * 19)) / 16.0f;
            diag[i] = std::sin (float (i * 31)) / 4.0f;
        }
        layer.float_weights = weights.data();
        layer.weights_idx = codes.data();
        layer.nb_inputs = width;
        layer.nb_outputs = rows;
        layer.bias = id == 4 ? nullptr : bias.data();
        layer.diag = (id % 2) ? diag.data() : nullptr;
    }
};

void compare (const LinearLayer& m, int k)
{
    Input left, right;
    Output a {}, b {}, x {}, y {};
    for (int i = 0; i < width; ++i)
    {
        left[i] = k ? std::cos (float (11*i + 3*k)) * std::ldexp (1.0f, (k % 12) - 6) : -0.0f;
        right[i] = k ? std::sin (float (19*i + 7*k)) : 0.0f;
    }
    compute_linear_c (&m, a.data(), left.data());
    compute_linear_c (&m, b.data(), right.data());
    const auto check = [&]
    {
        CHECK (std::memcmp (x.data(), a.data(), rows * sizeof (float)) == 0);
        CHECK (std::memcmp (y.data(), b.data(), rows * sizeof (float)) == 0);
    };
    livetrack_linear (&m, x.data(), left.data(), 1);
    livetrack_linear (&m, y.data(), right.data(), 1);
    check();
    x.fill (-3.5f);
    y.fill (5.0f);
    livetrack_pair_rows_avx (&m, x.data(), y.data(), left.data(), right.data());
    check();
}

void run (LayerSet layers)
{
    for (auto* m : layers)
    {
        CHECK (!livetrack_find_packed (m));
        compare (*m, 0);
    }

    // Concurrent constructors and readers. A successful prepare must
    // publish all matrices before any of that constructor's reads.
    std::atomic<bool> go { false };
    std::vector<std::thread> hosts;
    for (int i = 0; i < 8; ++i)
    {
        hosts.emplace_back ([&, i]
        {
            while (!go.load())
                std::this_thread::yield();
            if (i % 2 == 0)
            {
                CHECK (livetrack_prepare_packed (layers.data()) == 1);
                for (auto* m : layers)
                    CHECK (livetrack_find_packed (m));
            }
            for (int k = 0; k < LT_MATRIX_COUNT; ++k)
                compare (*layers[(k+i) % LT_MATRIX_COUNT], k+i);
        });
    }
    go.store (true);
    for (auto& h : hosts)
        h.join();

    for (const auto* m : layers)
    {
        auto* pack = livetrack_find_packed (m);
        CHECK (pack && pack->index && pack->weights);
        CHECK (reinterpret_cast<std::uintptr_t> (pack->weights) % 64 == 0);
        auto different = *m;
        different.weights_idx = nullptr;
        CHECK (!livetrack_find_packed (&different));
        different = *m;
        --different.nb_inputs;
        CHECK (!livetrack_find_packed (&different));
        different = *m;
        different.float_weights = nullptr;
        CHECK (!livetrack_find_packed (&different));
        for (int i = 0; i < 64; ++i)
            compare (*m, i);
    }
    CHECK (livetrack_prepare_packed (layers.data()) == 1);
    std::swap (layers[1], layers[0]);
    CHECK (livetrack_prepare_packed (layers.data()) == 0);
    for (auto* m : layers)
        CHECK (livetrack_find_packed (m));
    std::puts ("Matched reference in 438 mono and stereo comparisons");
}
} // namespace

int main (int argc, char** argv)
{
    if (argc != 2)
        return 2;
    if (!livetrack_has_avx())
        return 77;
    CHECK (!livetrack_prepare_embedded (nullptr));
    CHECK (!livetrack_prepare_packed (nullptr));
    CHECK (!livetrack_find_packed (nullptr));
    const auto mode = [&] (const char* name) { return std::strcmp (argv[1], name) == 0; };
    if (mode ("embedded"))
    {
       #if LIVETRACK_RNNOISE_HAS_MODEL
        WeightArray* data = nullptr;
        CHECK (parse_weights (&data, kLiveTrackRNNoiseModelData, kLiveTrackRNNoiseModelDataSize) > 0);
        RNNoise m {};
        CHECK (init_rnnoise (&m, data) == 0);
        std::free (data);
        run ({ &m.gru1_input, &m.gru1_recurrent, &m.gru2_input, &m.gru2_recurrent,
               &m.gru3_input, &m.gru3_recurrent });
        // A second instance shares the same model bytes, not the layer objects.
        auto* model = rnnoise_model_from_buffer (kLiveTrackRNNoiseModelData, kLiveTrackRNNoiseModelDataSize);
        CHECK (model);
        auto* state = rnnoise_create (model);
        CHECK (state && livetrack_prepare_embedded (state) == 1);
        rnnoise_destroy (state);
        rnnoise_model_free (model);
        return 0;
       #else
        return 77;
       #endif
    }

    static Fixture data[LT_MATRIX_COUNT];
    LayerSet layers;
    for (int i = 0; i < LT_MATRIX_COUNT; ++i)
    {
        data[i].init (i);
        layers[i] = &data[i].layer;
    }
    if (mode ("synthetic"))
    {
        run (layers);
        // Foreign weights with identical dimensions must use the original path.
        Fixture extra;
        extra.init (4);
        CHECK (!livetrack_find_packed (&extra.layer));
        compare (extra.layer, 1);
        auto changed = data[1].layer;
        changed.nb_outputs = rows - 8;
        layers[1] = &changed;
        CHECK (!livetrack_prepare_packed (layers.data()));
        CHECK (livetrack_find_packed (&data[1].layer));
        return 0;
    }
    if (mode ("column")) data[1].codes[1] = width;
    else if (mode ("unaligned")) data[1].codes[1] = 3;
    else if (mode ("count")) data[0].codes[0] = width / 4 + 1;
    else if (mode ("shape")) data[3].layer.nb_outputs -= 8;
    else if (mode ("negative")) data[5].codes[0] = -1;
    else if (mode ("absent")) layers[5] = nullptr;
    else return 2;
    CHECK (!livetrack_prepare_packed (layers.data()));
    for (auto* m : layers)
        CHECK (!livetrack_find_packed (m));
    return 0;
}

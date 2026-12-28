// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
//
// Exercise the real embedded weights and two independent histories. Compare
// both output streams and the linked VAD with the single-channel API.
#include "RnnoiseStream.h"
#include "LiveTrackRNNoiseModelData.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>

#if defined(LIVETRACK_AVX_DISPATCH)
extern "C" int livetrack_has_avx (void);
#endif

namespace
{
using State = std::unique_ptr<DenoiseState, decltype (&rnnoise_destroy)>;
using Frame = std::array<float, 480>;

bool compare (RNNModel* modelL, RNNModel* modelR, bool expectPair, const char* label)
{
    State left (rnnoise_create (modelL), rnnoise_destroy);
    State right (rnnoise_create (modelR), rnnoise_destroy);
    State independentL (rnnoise_create (modelL), rnnoise_destroy);
    State independentR (rnnoise_create (modelR), rnnoise_destroy);
    if (!left || !right || !independentL || !independentR)
    {
        std::fprintf (stderr, "%s state creation failed\n", label);
        return false;
    }

    using Pair = std::unique_ptr<LiveTrackPair, decltype (&livetrack_destroy_pair)>;
    Pair work (livetrack_create_pair (left.get(), right.get()), livetrack_destroy_pair);
    Pair alias (livetrack_create_pair (left.get(), left.get()), livetrack_destroy_pair);
    const bool paired = work != nullptr;
    if (paired != expectPair || alias)
    {
        std::fprintf (stderr, "%s unexpected dispatch %d\n", label, paired);
        return false;
    }

    std::uint32_t seed = 0x41c6ce57U;
    auto noise = [&seed]()
    {
        seed = seed * 1664525U + 1013904223U;
        return (static_cast<int> (seed >> 16) - 32768) * 0.01f;
    };
    Frame a {}, b {}, x {}, y {}, refX {}, refY {};
    for (int frame = 0; frame < 160; ++frame)
    {
        // R only, L only, both, long silence, and a transient after restart.
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            const auto t = static_cast<double> (frame * a.size() + i);
            a[i] = frame < 16 || (frame >= 86 && frame < 129)
                       ? 0.0f : noise() + 830.0f * static_cast<float> (std::sin (0.035 * t));
            b[i] = (frame >= 16 && frame < 43) || (frame >= 82 && frame < 121)
                       ? 0.0f : noise() + 51.0f * static_cast<float> (std::sin (0.073 * t));
        }
        if (frame == 129)
            a[177] = -26500.0f;
        const float gainL = (frame / 11) % 2 == 0 ? 0.0f : 0.03162278f;
        const float gainR = (frame / 17) % 2 == 0 ? 0.25f : 0.0f;
        for (auto* state : { left.get(), independentL.get() })
            rnnoise_set_gain_floor (state, gainL);
        for (auto* state : { right.get(), independentR.get() })
            rnnoise_set_gain_floor (state, gainR);

        const auto vadL = rnnoise_process_frame (independentL.get(), refX.data(), a.data());
        const auto vadR = rnnoise_process_frame (independentR.get(), refY.data(), b.data());
        // Drop the workspace briefly, then resume with the same two states.
        // This also checks fallback during a change of model or allocation failure.
        auto* scratch = frame >= 64 && frame < 68 ? nullptr : work.get();
        const auto vad = livetrack_process_pair (scratch, left.get(), right.get(), x.data(), y.data(),
                                                 a.data(), b.data());
        if (vad != std::max (vadL, vadR)
            || std::memcmp (refX.data(), x.data(), x.size() * sizeof (float)) != 0
            || std::memcmp (refY.data(), y.data(), y.size() * sizeof (float)) != 0)
        {
            std::fprintf (stderr, "%s frame %d differs from two independent states\n", label, frame);
            return false;
        }
    }
    std::printf ("%s: 160 frames matched (%s)\n", label, paired ? "paired" : "independent");
    return true;
}
} // namespace

int main()
{
    if (rnnoise_get_frame_size() != 480 || !compare (nullptr, nullptr, false, "Original"))
        return 1;
   #if LIVETRACK_RNNOISE_HAS_MODEL
    if (reinterpret_cast<std::uintptr_t> (kLiveTrackRNNoiseModelData) % 64 != 0)
    {
        std::fprintf (stderr, "V1 weights lost 64-byte alignment\n");
        return 1;
    }
    std::unique_ptr<RNNModel, decltype (&rnnoise_model_free)> model (
        rnnoise_model_from_buffer (kLiveTrackRNNoiseModelData, kLiveTrackRNNoiseModelDataSize),
        rnnoise_model_free);
    bool supported = false;
   #if defined(LIVETRACK_AVX_DISPATCH)
    supported = livetrack_has_avx() != 0;
   #endif
    if (!model || !compare (model.get(), model.get(), supported, "V1 before preparation"))
        return 1;
    State probe (rnnoise_create (model.get()), rnnoise_destroy);
    if (!probe || (livetrack_prepare_embedded (probe.get()) != 0) != supported)
        return 1;
    probe.reset();
    if (!compare (model.get(), model.get(), supported, "V1 after preparation")
        || !compare (nullptr, model.get(), false, "Original + V1")
        || !compare (model.get(), nullptr, false, "V1 + Original"))
        return 1;
   #endif
    return 0;
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <utility>
#include "packed.h"

namespace {
constexpr int inputs = 384, outputs = inputs * 3;
constexpr int groups = outputs / 8;
constexpr int blockSize = 4 * 8;
constexpr int lanes = LT_TILE_LANES;
static_assert (groups % lanes == 0 && lanes == 4);
static_assert (sizeof (float) == 4);

struct Group
{
    const float* weights;
    const int* columns;
    int row, count;
};

struct Matrix
{
    const int* originalIndex = nullptr;
    const float* originalWeights = nullptr;
    std::unique_ptr<int[]> index;
    std::unique_ptr<float[]> storage;
    LiveTrackPacked view {};

    bool matches (const LinearLayer& l) const noexcept
    {
        return l.nb_inputs == inputs && l.nb_outputs == outputs &&
               l.float_weights == originalWeights && l.weights_idx == originalIndex;
    }

    bool init (const LinearLayer& l) noexcept
    {
        if (l.nb_inputs != inputs || l.nb_outputs != outputs ||
            l.weights_idx == nullptr || l.float_weights == nullptr)
            return false;

        // RNNoise has already parsed the parameter sizes. This additional
        // layout is optional. Do not touch the model or its original indices.
        // Stable insertion sort by length minimizes the number of tail
        // blocks. Never reorder any of the terms contributing to a row.
        Group row[groups];
        int total = 0;
        auto* src = l.weights_idx;
        for (int i = 0; i < groups; ++i)
        {
            const int count = *src++;
            if (count < 0 || count > inputs / 4)
                return false;
            for (int j = 0; j < count; ++j)
                if (src[j] < 0 || src[j] > inputs - 4 || src[j] % 4)
                    return false;
            int at = i;
            while (at > 0 && row[at - 1].count > count)
            {
                row[at] = row[at - 1];
                --at;
            }
            row[at] = { l.float_weights + blockSize * total, src, 8 * i, count };
            src += count;
            total += count;
        }

        index.reset (new (std::nothrow) int[total + groups / lanes * LT_TILE_HEADER]);
        storage.reset (new (std::nothrow) float[total * blockSize + 16]);
        if (!index || !storage)
            return false;
        auto* codes = index.get();
        auto* weights = storage.get();
        const auto gap = (64u - (reinterpret_cast<std::uintptr_t> (weights) & 63u)) & 63u;
        weights += gap / sizeof (float);
        view = { codes, weights };
        originalIndex = l.weights_idx;
        originalWeights = l.float_weights;
        const auto emit = [&] (const Group& r, int j)
        {
            *codes++ = r.columns[j];
            std::memcpy (weights, r.weights + j * blockSize, blockSize * sizeof (float));
            weights += blockSize;
        };
        // Four independent accumulators consume interleaved blocks in order.
        // Store each unfinished row contiguously, including empty tails.
        for (int base = 0; base < groups; base += lanes)
        {
            const int common = row[base].count;
            for (int i = 0; i < lanes; ++i) *codes++ = row[base + i].row;
            *codes++ = common;
            for (int i = 0; i < lanes; ++i) *codes++ = row[base + i].count - common;
            for (int j = 0; j < common; ++j)
                for (int i = 0; i < lanes; ++i)
                    emit (row[base + i], j);
            for (int i = 0; i < lanes; ++i)
                for (int j = common; j < row[base + i].count; ++j)
                    emit (row[base + i], j);
        }
        return codes == index.get() + total + groups / lanes * LT_TILE_HEADER &&
               weights == view.weights + total * blockSize;
    }
};

struct Bank
{
    std::array<Matrix, LT_MATRIX_COUNT> layers;
    bool ready = false;

    explicit Bank (const LinearLayer* const* input) noexcept
    {
        // On failure free every partial allocation on this same thread.
        decltype (layers) pending;
        for (int i = 0; i < LT_MATRIX_COUNT; ++i)
            if (input[i] == nullptr || !pending[i].init (*input[i]))
                return;
        layers = std::move (pending);
        ready = true;
    }
};

static_assert (std::atomic<const Bank*>::is_always_lock_free);
std::atomic<const Bank*> published { nullptr };
} // namespace

extern "C" int livetrack_prepare_packed (const LinearLayer* const layers[LT_MATRIX_COUNT])
{
    if (layers == nullptr)
        return 0;

    // C++ serializes local static initialization on the construction threads.
    // Audio threads only load the published pointer. Old and new layouts
    // perform exactly the same arithmetic, even during concurrent startup.
    static const Bank bank (layers);
    if (!bank.ready)
        return 0;
    for (int i = 0; i < LT_MATRIX_COUNT; ++i)
        if (!layers[i] || !bank.layers[i].matches (*layers[i]))
            return 0;
    published.store (&bank, std::memory_order_release);
    return 1;
}

extern "C" const LiveTrackPacked* livetrack_find_packed (const LinearLayer* layer)
{
    if (layer == nullptr || layer->nb_inputs != inputs || layer->nb_outputs != outputs)
        return nullptr;
    if (const Bank* bank = published.load (std::memory_order_acquire))
    {
        for (const Matrix& m : bank->layers)
            if (m.matches (*layer))
                return &m.view;
    }
    return nullptr;
}

// SPDX-License-Identifier: GPL-3.0-or-later
// LiveTrack RNNoise v1.0.0. See docs/BUILD_AND_RELEASE.ko.md.
// Smoke test only. Use the trusted V1 file after checking its SHA-256.
#include <rnnoise.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <vector>

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "Usage: v1_smoke <livetrack_rnnoise_model.bin>\n");
        return 1;
    }
    std::ifstream file(argv[1], std::ios::binary | std::ios::ate);
    constexpr int bytes = 5682880;
    if (!file || file.tellg() != std::streampos(bytes)) {
        std::fprintf(stderr, "Expected the v1.0.0 model (%d bytes).\n", bytes);
        return 2;
    }
    // The storage must outlive the model, and the model must outlive its states.
    std::vector<char> data(bytes);
    if (!file.seekg(0).read(data.data(), bytes))
        return 3;
    using Model = std::unique_ptr<RNNModel, decltype(&rnnoise_model_free)>;
    using State = std::unique_ptr<DenoiseState, decltype(&rnnoise_destroy)>;
    Model model(rnnoise_model_from_buffer(data.data(), bytes), rnnoise_model_free);
    if (!model)
        return 4;
    State v1(rnnoise_create(model.get()), rnnoise_destroy);
    State original(rnnoise_create(nullptr), rnnoise_destroy);
    constexpr int frame = 480;
    if (!v1 || !original || rnnoise_get_frame_size() != frame) {
        std::fprintf(stderr, "Check the patched LiveTrack rnnoise target.\n");
        return 5;
    }

    // 1 s at 48 kHz, mono. No microphone, playback, or audio files.
    std::array<float, frame> input{}, output{}, reference{};
    double delta = 0;
    for (int block = 0; block < 100; ++block) {
        for (int i = 0; i < frame; ++i) {
            const double t = (block * frame + i) / 48000.0;
            const auto sample = static_cast<float>(0.15 * std::sin(1382.30 * t)
                                                 + 0.03 * std::sin(4123.10 * t));
            input[i] = sample * 32767.0f;
        }
        const float vad = rnnoise_process_frame(v1.get(), output.data(), input.data());
        rnnoise_process_frame(original.get(), reference.data(), input.data());
        if (!std::isfinite(vad))
            return 6;
        for (int i = 0; i < frame; ++i) {
            const float normalized = output[i] / 32767.0f;
            delta += std::abs(normalized - reference[i] / 32767.0f);
        }
    }
    if (!std::isfinite(delta) || delta == 0) {
        std::fprintf(stderr, "Invalid or identical outputs.\n");
        return 7;
    }
    std::printf("PASS: V1 and Original differ over 100 frames (mean abs diff %.8f).\n",
                delta / (100 * frame));
    return 0;
}

# Models in LiveTrack RNNoise V1

[Version 1.0.0](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0)
includes both models below. The plug-in needs no model download. A new
instance selects **LiveTrack RNNoise**. A saved project restores its own selection.

| Model menu | Weights | Inputs to the gain and voice probability outputs |
|---|---|---|
| **LiveTrack RNNoise** | LiveTrack V1, epoch 28, trained on speech and singing | 1,536 values from the second convolution and all three GRUs |
| **Original** | Xiph RNNoise v0.2, compiled from the release's `rnnoise_data.c` | 384 values from the final GRU |

The shipped V1 file is `models/livetrack_rnnoise_model.bin` in the source tree.
Its size is 5,682,880 bytes and its SHA-256 is
`9d47341704189318a191c23890e5dbc9dc955cc45c09894ebcc08203f2e9b51a`.
The plug-in and standalone binaries embed these weights. The downloaded ZIP
has its own [checksum](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt). The weights are unchanged from v0.0.1. See the [compatibility results](../docs/BUILD_AND_RELEASE.ko.md#버전-간-호환성-검사).

The [training record](../STATUS.md#training) describes the December 2026 run.
Validation loss reached 0.0881 at epoch 28 and training stopped at epoch 36.
The [final evaluation](../docs/V1_FINAL_QA.ko.md) compared single-teacher and
multi-teacher models. V1 remains the default. Those candidates and the earlier
[development builds](../docs/MODEL_COMPARISON.ko.md) are outside the release.

## Using V1 in an application

The [developer ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-developer.zip) includes the weights, patched build, C++ example and [offline build instructions](../developer/README.md).
Use its `LiveTrack::V1` target, or build `rnnoise` from the [full plug-in source](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip).
Stock RNNoise v0.2 cannot create a state with these 1,536-input weights.
See the [integration guide](../docs/BUILD_AND_RELEASE.ko.md#응용-프로그램에-v1-연동하기)
and [C++ example](../examples/v1_smoke.cpp) for loading, frame processing and cleanup.

## If a model is unavailable

- A source build with a missing or empty blob defaults to **Original**.
  The editor disables the LiveTrack choice when it cannot prepare that model.
- If a preset, host or build selects **LiveTrack RNNoise** and that model is
  unavailable on any required channel, the processor **mutes the output**.
  It keeps the selection, even at Mix 0%. Restart audio to retry or select
  **Original** explicitly if the engine is ready. **Bypass** passes the dry input.
- An engine initialization failure prevents both models from processing audio.
  See the [warning messages and recovery steps](../docs/USER_GUIDE.ko.md#하단에-경고가-나타나면).

## Replacing the LiveTrack RNNoise model

1. Export a compatible network. In the V1 toolchain,
   `dump_rnnoise_weights.py --quantize` produced C data. The RNNoise
   `src/write_weights.c` utility built with that data produced the binary
   weights for `rnnoise_model_from_buffer()`. Keep the stock arrays intact
   for **Original**.
2. Place the nonempty binary at `models/livetrack_rnnoise_model.bin`.
   [Configure and rebuild](../README.md#building). CMake generates
   `LiveTrackRNNoiseModelData.h`. The processor probes the loaded weights
   by constructing a denoiser state.
3. Run the engine and editor tests and the [VST3 restart and model-switch
   test](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v1.0.0/tests/vst3_restart/main.cpp). Confirm that selecting Original
   changes the output and that switching back restores the expected result.
   Recheck the model hash and audio quality before distributing a replacement.

## Training data licenses

The [dataset list](../README.md#training-datasets) records sources and
attribution for V1, including AI 허브 / AI Hub. The repository distributes
the trained weights and excludes the original audio.

| Dataset | Role | License | Attribution | In shipped model |
|---|---|---|---|---|
| AI Hub 다화자 가창 465 / 다음색 가이드보컬 473 | singing | AI Hub terms | 출처: AI 허브 (aihub.or.kr) | yes |
| AI Hub KsponSpeech 123 / 자유대화 스튜디오 109 | speech | AI Hub terms | 출처: AI 허브 (aihub.or.kr) | yes |
| xiph RNNoise data | speech / noise / RIR | public data (media.xiph.org) | xiph.org | yes |
| VocalSet / Choral Singing Dataset | singing | CC BY 4.0 | dataset authors | yes |
| PJS corpus | singing | CC BY-SA 4.0 | dataset authors | yes |
| Zeroth-Korean / FLEURS (ko) | speech | CC BY 4.0 | dataset authors | yes |
| LJSpeech | speech | public domain | — | yes |
| DEMAND | noise | CC BY-SA 3.0 | dataset authors | yes |
| FSD50K keyboard subset | noise | CC0 / CC-BY per clip | clip uploaders | yes |
| Wyzowl SFX Kit | noise | CC0 | Wyzowl | yes |

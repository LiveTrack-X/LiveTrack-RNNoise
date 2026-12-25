# Models

The plug-in ships with two selectable models:

| Model | Source |
|---|---|
| Original | The stock RNNoise v0.2 model, compiled into RNNoise itself (`rnnoise_data.c` from the upstream release tarball). Always available; kept for A/B comparison. |
| LiveTrack RNNoise (default) | A general-purpose retrained RNNoise model (speech 70 % / singing 30 % by effective voiced time, balanced male/female voices). **Included**: `livetrack_rnnoise_model.bin` (5,682,880 bytes, SHA256 `9d47341704189318a191c23890e5dbc9dc955cc45c09894ebcc08203f2e9b51a`), trained 2026-12-25, best epoch 28 (early stopping at 36), validation loss 0.0881. Specialised variants (talk / singing / female voice) may be added as further menu entries later; the embedding mechanism below generalises to one blob per variant. |

## Replacing the LiveTrack RNNoise model

1. Export the retrained weights as a binary blob in the format consumed by
   `rnnoise_model_from_buffer()` (the LPCNet/RNNoise weights-blob format
   produced by the training toolchain).
2. Save it as **`models/livetrack_rnnoise_model.bin`** in this repository.
3. Rebuild. CMake detects the file at configure time, embeds it into the
   plug-in binary (`cmake/EmbedModel.cmake` generates `LiveTrackRNNoiseModelData.h`),
   enables the **LiveTrack RNNoise** entry in the Model selector, and makes it the
   default selection.

No code changes are needed. Without the blob, builds still succeed: the
LiveTrack RNNoise entry is shown disabled in the editor and the engine falls back to
the Original model (so presets/automation stay compatible between builds).

> Note: `dump_rnnoise_weights.py --quantize` produces C source
> (`rnnoise_data.c/h`) for replacing the *default* model. That is a
> different path — this plug-in keeps the Original model intact for A/B
> comparison and loads the retrained one from the embedded blob instead.
> If the training pipeline only emits C source, export the binary blob as
> well (the weights writer in the RNNoise tree, `src/write_weights.c`,
> shows the blob layout).

## Training data licenses

The dataset list, licenses, and attributions (including the required
AI 허브 / AI Hub source attribution) are maintained in the main
[README](../README.md#training-datasets). That table is updated to
match the data manifest exactly before any model release; only
datasets whose licenses allow this use may be included in a shipped
model, and original dataset audio is never redistributed here.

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

# Project status

Last updated: 2026-12-25 15:26 KST

## Data

- **AI Hub datasets** (다화자 가창 465, 다음색 가이드보컬 473,
  KsponSpeech 123, 자유대화 스튜디오 109 — 출처: AI 허브,
  aihub.or.kr): downloading to the training machine (DEU),
  ~184 GB total at ~30 MB/s, estimated completion ~17:00 KST today.
- **Public datasets** (xiph RNNoise data, VocalSet, Zeroth-Korean,
  Common Voice ko, FLEURS ko, VCTK, LibriVox, DEMAND, FSD50K subset,
  SFX Kit, FoleySet): acquisition in progress. See the dataset table
  in [README.md](README.md#training-datasets); the final list is
  confirmed by the data manifest before a model release.

## Training

- Not started yet. After data acquisition completes, the first
  general-purpose model (speech 70 % / singing 30 %, balanced
  male/female) will be trained on DEU with early stopping.
- Later experiments (see README roadmap): loss-function γ tuning.
  RNNoise-Ex feature extension was evaluated, performed worse, and
  has been dropped.

## Plug-in

- Plug-in is complete with the Original RNNoise weights as a
  placeholder: VAD Threshold / VAD Grace Period / Retroactive VAD
  Grace Period / Mix / Attenuation Limit, Model selector
  (Original / LiveTrack RNNoise), sample-rate adaptation
  (8–192 kHz → 48 kHz sinc resampling), latency reporting
  (30 ms + retroactive grace + resampler delay), editor footer with
  "Created by LiveTrack", version, and GitHub update check.
- Verified locally on Linux: CMake configure + VST3/Standalone build,
  engine tests pass (44.1/48/96 kHz latency & alignment, gate,
  attenuation limit, resampling). Windows/macOS builds run in
  GitHub Actions.
- The retrained model drops in as `models/livetrack_rnnoise_model.bin`
  plus a rebuild — no code changes (see [models/README.md](models/README.md)).
  Until then the LiveTrack RNNoise model entry is disabled and the
  Original model is used.

## Next

1. Finish data downloads; confirm dataset manifest.
2. Train general-purpose model (early stopping); A/B listening test
   vs. Original.
3. Embed model blob, tag a release.

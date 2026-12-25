# Project status

Last updated: 2026-12-25 17:07 KST

## Data

- **Public datasets**: acquisition complete on the training machine,
  89.6 GB / 69 files (xiph tts_speech 67 GB + background/foreground/
  contrib/synthetic noise + measured RIRs, VocalSet, Zeroth-Korean,
  FLEURS ko, keyboard/click transients). Common Voice ko is blocked
  behind an account/consent step and is not included. See the
  dataset table in [README.md](README.md#training-datasets).
- **AI Hub datasets** (다화자 가창 465, 다음색 가이드보컬 473,
  KsponSpeech 123, 자유대화 스튜디오 109 — 출처: AI 허브,
  aihub.or.kr): 26 of 28 files downloaded (122 GB). Complete:
  KsponSpeech 7/7, 다화자 가창 12/12. Two large files remain
  (가이드보컬 1 file, 자유대화 스튜디오 1 file) and are being
  re-fetched; training data preparation is proceeding with the
  completed sets in the meantime.

## Training

- Data preparation and pilot pipeline setup are in progress on a
  local GPU (feature extraction, loudness normalisation, effective
  voiced-time ratio check for speech 70 % / singing 30 %, fixed
  listening smoke-test set). The plug-in currently runs the Original
  RNNoise weights as a placeholder and no retrained-model
  performance is claimed. The first
  general-purpose model (speech 70 % / singing 30 %, balanced
  male/female, largely Korean speech/singing data, keyboard/typing
  noise emphasised as a priority noise type) will be trained on a
  local GPU with early stopping. Design goals to verify by A/B
  listening tests vs. Original: stronger keyboard-noise removal,
  reduced singing artefacts (long tones/vibrato), reduced
  high-harmonic damage on female voices, no talk-quality regression.
- Later experiments (see README roadmap): loss-function γ tuning.
  RNNoise-Ex feature extension was evaluated, performed worse, and
  has been dropped.

## Plug-in

- Plug-in is complete with the Original RNNoise weights as a
  placeholder. Signal flow: input → [resample] → RNNoise denoising →
  Mix / Attenuation Limit → [optional VAD gate stage] → output. The
  VAD gate is a separate stage with its own **VAD Gate on/off**
  parameter (default on, preserving previous behaviour/presets);
  off = pure noise suppression, VAD Threshold (0–100 %, default
  60 % — deliberately below werman's 85 % so singing / female voices
  pass the gate; ~60 % recommended for singing/female voices,
  talk-only use can raise it towards 85–95 %) / Grace /
  Retroactive Grace / Gate Floor (−60–0 dB, default −20 dB; closed
  gate is not full silence) / Gate Attack (0–100 ms, default 5 ms) /
  Gate Release (0–500 ms, default 20 ms) inert and
  retroactive-grace latency removed. Every parameter is adjustable
  with a recommended default.
  Also: Model selector (Original / LiveTrack RNNoise), sample-rate
  adaptation (8–192 kHz → 48 kHz sinc resampling), latency reporting
  (30 ms + retroactive grace while the gate is on + resampler delay;
  re-reported on gate toggle), editor grouped into Noise Suppression /
  VAD Gate sections (gate sliders grey out while off), footer with
  "Created by LiveTrack", version, and GitHub update check.
- Verified locally on Linux: CMake configure + VST3/Standalone build,
  engine tests pass (44.1/48/96 kHz latency & alignment, gate on/off
  incl. gate-off purity and latency, attenuation limit, resampling).
- CI (`.github/workflows/build.yml`, local commit only — push blocked:
  the available token lacks Contents/Workflows write permission on
  this repository, 403 on upload): VST3 (+ AU/Standalone
  where supported) matrix for Windows / Linux / macOS-14, engine tests
  on Linux, per-OS zips, GitHub release on `v*` tags. **VST2 cannot be
  built in CI on any platform** (SDK redistribution prohibited since
  Steinberg ended VST2 licensing in 2018); it remains local-build-only
  via `-DLIVETRACK_RNNOISE_BUILD_VST2=ON -DVST2_SDK_PATH=...`.
- The retrained model drops in as `models/livetrack_rnnoise_model.bin`
  plus a rebuild — no code changes (see [models/README.md](models/README.md)).
  Until then the LiveTrack RNNoise model entry is disabled and the
  Original model is used.

## Roadmap notes (post-first-model experiments)

- **Loss-function improvements:** beyond γ tuning, evaluate asymmetric
  loss (heavy penalty for over-attenuating valid voice/singing),
  harmonic loss (preserve F0/harmonics) and temporal loss (suppress
  frame-to-frame gain fluctuation), combined as
  `L_total = L_RNNoise + λh·L_harmonic + λt·L_temporal`. Not all at
  once: baseline retrained model first, then one term at a time
  (ablation study). Training-time only — no inference-architecture,
  latency, or CPU-cost change; model blob swap only.
- **Adaptive Gain Floor (long-term):** current per-band Gain Floor
  (Attenuation Limit) is kept. Later, bands likely to contain harmonics
  could get a stricter attenuation limit and noise-like bands harder
  suppression. Deferred until after first-model evaluation and
  introduced separately, to avoid too many variables for attribution.

## Next

1. Finish data downloads; confirm dataset manifest.
2. Train general-purpose model (early stopping); A/B listening test
   vs. Original.
3. Embed model blob, tag a release (CI workflow push needs the
   `workflow` token scope first).

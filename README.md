# LiveTrack RNNoise

Noise suppression for singing voices, as a VST3 (and optionally VST2 / AU /
Standalone) plug-in.

LiveTrack RNNoise is built on [RNNoise](https://github.com/xiph/rnnoise) — a
recurrent-neural-network noise suppressor originally trained for speech.
The stock model tends to treat long tones and vibrato as noise and can
damage high harmonics of female voices, so this project retrains RNNoise
and ships both models in one plug-in for direct A/B comparison:

- **Original** — the stock RNNoise v0.2 model.
- **LiveTrack RNNoise** — a general-purpose retrained model (speech/singing mix,
  balanced male/female voices), aimed at keeping talk performance while
  reducing singing artefacts. *Training in progress; builds without the
  model blob fall back to Original. See
  [models/README.md](models/README.md) for how the blob is embedded.
  Specialised variants (talk / singing / female voice) may be added to
  the Model menu later.*

The parameter scheme and gate behaviour follow the original RNNoise VST
plug-in, [werman/noise-suppression-for-voice](https://github.com/werman/noise-suppression-for-voice)
(GPL-3.0); this implementation was written independently. Two deliberate
differences are noted below (gate floor, sample-rate support).

## Installation

Download the zip for your OS from
[GitHub Releases](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases)
(or build it yourself, see Building), then copy the plug-in bundle to
your host's plug-in folder:

| OS | VST3 location |
|---|---|
| Windows | `C:\Program Files\Common Files\VST3\` |
| macOS | `~/Library/Audio/Plug-Ins/VST3/` (AU: `~/Library/Audio/Plug-Ins/Components/`) |
| Linux | `~/.vst3/` |

A standalone app is included in each zip for quick testing without a
host. Note the current builds use the Original RNNoise weights for both
model entries until the retrained model lands (see Roadmap); everything
else — parameters, sample-rate adaptation, latency reporting — is final
behaviour.

## Parameters

| Parameter | Range | Default | Notes |
|---|---|---|---|
| VAD Threshold | 0–100 % | 85 % | If the probability of the sound being voice is below this, the output is gated. 85–95 % is the recommended range; higher is stricter. Lower it if soft singing is being gated. |
| VAD Grace Period | 0–5000 ms | 200 ms | How long after the last voice detection the gate stays open; helps when ends of words/phrases are cut off. Values below 200 ms are raised to 200 ms, as in the original plug-in. |
| Retroactive VAD Grace Period | 0–100 ms, 10 ms steps | 0 ms | Like the grace period but for starts of words/phrases: frames just before a voice detection are unmuted. **Adds latency equal to its value** (see Latency). |
| Mix | 0–100 % | 100 % | Dry/wet blend. 0 % is dry input only, 100 % is fully processed. The dry signal is delayed by the same amount as the wet, so they stay aligned. Lowering Mix dilutes artefacts. |
| Attenuation Limit | 0–40 dB / MAX | 15 dB | Maximum suppression RNNoise may apply, as a floor on its per-band gains. The top of the slider is **MAX** (unlimited, stock RNNoise behaviour). A limit around 15 dB keeps suppression artefacts and pumping down while still removing most noise; lower values are gentler. |
| Model | Original / LiveTrack RNNoise | Original¹ | ¹LiveTrack RNNoise when the retrained model is embedded in the build. |
| Bypass | on/off | off | Engine keeps running while bypassed, so re-engaging is seamless. |

### Gate floor (difference from the original)

The original plug-in hard-mutes gated audio to silence, block by block.
LiveTrack RNNoise instead closes the gate to a fixed **−20 dB floor** with
attack/release smoothing (5 ms / 20 ms). Rationale: hard muting chops
singing tails and reverb and can click at block boundaries, which
matters more for singing than for voice chat; the RNNoise wet signal is
already suppressed, so the floor leaks very little noise. This is a
fixed behaviour, not a parameter — use Mix or Attenuation Limit if you
want more of the original signal back.

### Attenuation Limit implementation

RNNoise's public API only exposes processed audio, not its per-band
gains, so a true attenuation limit needs either (a) mixing dry signal
back in broadband as a floor, or (b) clamping the band gains inside
RNNoise. This plug-in does (b): a small patch
(`cmake/RnnoiseGainFloorPatch.cmake`, applied to the fetched RNNoise
v0.2 sources at configure time) adds a per-state gain floor and a
`rnnoise_set_gain_floor()` setter. The broadband alternative was
rejected because it leaks dry noise under the voice in every band,
whereas the gain floor only raises bands whose suppression would
exceed the limit. Model weights are untouched, so Original and
retrained models behave identically apart from the limit; at MAX the
floor is 0 and processing is exactly stock RNNoise.

## Latency

Fixed latency is **30 ms** (1440 samples at 48 kHz: one 10 ms FIFO frame
+ RNNoise's two-frame lookahead) plus the Retroactive VAD Grace Period,
in 10 ms steps. For example, 20 ms of retroactive grace gives 50 ms.
Latency is reported to the host for delay compensation; note some hosts
only re-read it when the plug-in is re-activated, so changing the
retroactive grace while audio runs may need a re-activation to take
effect in the host's compensation.

## Sample rates

RNNoise itself only works at 48 kHz. The original plug-in therefore
requires 48 kHz input; LiveTrack RNNoise instead resamples: host rates from
8 kHz to 192 kHz are converted to 48 kHz and back with
Blackman-windowed sinc resamplers (the approach used by DirectPipe's
built-in noise removal). Gate timing always runs at 48 kHz. The
resamplers add a small extra delay on top of the 30 ms + retroactive
grace (about 3.5 ms at 44.1 kHz), which is included in the latency
reported to the host. Mono and stereo (dual-mono, linked gate) are
supported.

## Updates

When the editor opens, it checks the latest GitHub release once in the
background and shows whether an update is available in the footer
(next to "Created by LiveTrack" and the version). The check never
blocks audio; if it fails (offline, no release yet), the footer simply
says the check was unavailable. On Linux this needs libcurl at build
time (see below); without it the check is unavailable.

## Building

Requirements: CMake ≥ 3.22 and a C++17 compiler. JUCE 7.0.12 and RNNoise
v0.2 are fetched automatically at configure time (network access needed
on first configure). The plug-in version is the CMake project version
in `CMakeLists.txt` — the single place to bump it.

### Windows (Visual Studio 2022)

```bat
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

Artefacts land in `build\LiveTrackRNNoise_artefacts\Release\` (`VST3\LiveTrack RNNoise.vst3`,
`Standalone\LiveTrack RNNoise.exe`). Copy the `.vst3` bundle to
`C:\Program Files\Common Files\VST3\`.

### macOS (Xcode)

```sh
cmake -B build -G Xcode
cmake --build build --config Release --parallel
```

Artefacts in `build/LiveTrackRNNoise_artefacts/Release/` (`VST3/`, `AU/`,
`Standalone/`). Copy to `~/Library/Audio/Plug-Ins/VST3/` (or
`Components/` for the AU).

### Linux

Install the JUCE system dependencies first (Debian/Ubuntu):

```sh
sudo apt-get install libasound2-dev libjack-jackd2-dev libfreetype6-dev \
  libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev \
  libxext-dev libxinerama-dev libxrandr-dev libxrender-dev \
  libgl1-mesa-dev libcurl4-openssl-dev
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Artefacts in `build/LiveTrackRNNoise_artefacts/Release/` (`VST3/LiveTrack RNNoise.vst3`,
`Standalone/LiveTrack RNNoise`). Copy the `.vst3` bundle to `~/.vst3/`.

Engine tests (latency/alignment at 44.1/48/96 kHz, gate, resampling)
can be built and run with:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLIVETRACK_RNNOISE_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### GitHub Actions

`.github/workflows/build.yml` builds Windows, Linux, and macOS on every
push/PR (running the engine tests on Linux) and uploads per-OS zip
artefacts. Pushing a `v*` tag additionally creates a GitHub release with
those zips attached.

## VST2

VST2 is **not** built by default or in CI, for a licensing reason rather
than a technical one: Steinberg discontinued VST2 SDK licensing in
October 2018 and the SDK may not be redistributed, so it cannot be
fetched by CI or vendored here.

The build system still supports it if you hold a VST2 SDK from before the
cutoff (this is also why JUCE is pinned to 7.0.12 — JUCE 8 removed VST2
support entirely):

```sh
cmake -B build -DLIVETRACK_RNNOISE_BUILD_VST2=ON -DVST2_SDK_PATH=/path/to/vstsdk2.4
cmake --build build --config Release --parallel
```

`VST2_SDK_PATH` must point at the SDK root containing
`pluginterfaces/vst2.x`. The resulting `LiveTrack RNNoise.dll` / `.so` / `.vst`
appears under `LiveTrackRNNoise_artefacts/.../VST/`.

## How the retrained model is made

The LiveTrack RNNoise model is RNNoise retrained from scratch on a
speech/singing mix, following the upstream RNNoise training pipeline:

1. **Data preparation** — all audio converted to 48 kHz 16-bit PCM.
   The clean-signal mix for the first (general-purpose) model is
   roughly 70 % speech / 30 % singing with balanced male/female
   voices. Noise and room impulse responses come from the datasets
   listed below.
2. **Feature extraction** — `dump_features` from the RNNoise tree mixes
   clean signal with foreground/background noise at varied SNRs,
   applies filtering, pauses, and RIR reverberation, and writes
   training features.
3. **Training** — `train_rnnoise.py` trains the network (same
   architecture as stock RNNoise, so latency and CPU cost are
   unchanged).
4. **Export & embedding** — the trained weights are exported as a
   binary blob and embedded into the plug-in at build time
   (`models/livetrack_rnnoise_model.bin`, see
   [models/README.md](models/README.md)). Replacing the model is a
   blob swap plus rebuild; no code changes.

Acceptance criteria for a model release are listening tests against the
Original model: talk quality must not regress, while singing artefacts
(long tones, vibrato) and high-harmonic damage on female voices must
reduce. No performance figures are claimed until those tests are done.

## Training datasets

> The final dataset list is confirmed by the data manifest before a
> model release; the table below is the current candidate/confirmed
> set and will be updated to match the manifest exactly. Only datasets
> whose licenses allow this use are included in a shipped model.
> Original dataset audio is never redistributed in this repository.

### AI Hub (한국지능정보사회진흥원 AI 허브)

The following datasets are provided by **AI 허브 (AI Hub,
[aihub.or.kr](https://aihub.or.kr))**. Source attribution is required
by the AI Hub terms; the original data must not be redistributed.

| Dataset | AI Hub ID | Role |
|---|---|---|
| 다화자 가창 | 465 | singing |
| 다음색 가이드보컬 | 473 | singing |
| KsponSpeech | 123 | speech |
| 자유대화 스튜디오 | 109 | speech |

출처: AI 허브 (aihub.or.kr) — 위 데이터셋은 AI 허브에서 제공받았습니다.

### Public datasets

| Dataset | Role | License |
|---|---|---|
| xiph RNNoise data (`tts_speech_48k`, background/foreground noise, measured RIRs) | speech / noise / RIR | public data from [media.xiph.org](https://media.xiph.org/rnnoise/data/) |
| VocalSet | singing | CC BY 4.0 |
| Zeroth-Korean | speech | CC BY 4.0 |
| Common Voice (ko) | speech | CC0 |
| FLEURS (ko) | speech | CC BY 4.0 |
| VCTK | speech | see dataset terms (to be confirmed in manifest) |
| LibriVox | speech | public domain recordings (to be confirmed in manifest) |
| DEMAND | noise | see dataset terms (to be confirmed in manifest) |
| FSD50K | noise | CC0 / CC-BY subset only |
| SFX Kit | noise | CC0 |
| FoleySet | noise | CC BY 4.0 |

Datasets with non-commercial licenses (e.g. CC BY-NC-SA singing corpora)
are excluded from shipped models.

## Roadmap

- [x] Plug-in complete with Original RNNoise weights: VAD Threshold /
      Grace / Retroactive Grace / Mix, sample-rate adaptation,
      latency reporting, update check.
- [ ] General-purpose retrained model (speech 70 % / singing 30 %,
      balanced male/female) embedded as the **LiveTrack RNNoise**
      model entry, after A/B listening tests vs. Original.
- [ ] Specialised model variants added to the Model menu as they are
      trained and verified: talk, singing, female voice.
- [ ] VST2 builds if a VST2 SDK becomes available to the project
      (see the VST2 section for the licensing situation).

### Experiment notes

- **Loss-function γ (attenuation aggressiveness):** tuning the γ
  exponent in the RNNoise training loss — which trades suppression
  strength against artefacts — is planned as a later experiment, after
  the first general-purpose model is evaluated. Not part of the first
  model.
- **RNNoise-Ex feature extension: dropped.** Extending the input
  features (RNNoise-Ex style) was evaluated and performed worse, so it
  is not being pursued; the stock RNNoise feature set and architecture
  are kept.

---

Created by LiveTrack

## License

LiveTrack RNNoise is licensed under the **GNU General Public License v3.0** —
see [LICENSE](LICENSE).

RNNoise is BSD 3-Clause; JUCE is used under its GPLv3 option; the
parameter scheme follows werman/noise-suppression-for-voice (GPL-3.0).
Full notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

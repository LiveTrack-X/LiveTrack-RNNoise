# LiveTrack RNNoise

**V1 · v0.0.1 · In development.** Earlier release files and tags were
withdrawn. This version is being evaluated locally and has no published
release. Use the build instructions below for the current source.

Noise suppression for singing voices, as a VST2 / VST3 (and AU /
Standalone where supported) plug-in.

[한국어 사용 설명서](docs/USER_GUIDE.ko.md) · Installation, control roles,
and tuning for speech, singing, and live monitoring.

![V1 editor with reported latency, noise suppression and voice gate controls](docs/images/v1-editor.png)

Hover over the model selector, sliders and switches for help. The
**Latency** readout includes sample-rate conversion and active lookahead.
It shows the delay reported to the host, excluding the audio device and
host buffers. Before the audio engine is ready it shows two dashes.

**Quick start.** Add the plug-in to the microphone track and leave the
LiveTrack RNNoise model selected. New instances built from `main` start
at **Mix 95%, Attenuation Limit 30 dB, Attack 3 ms**. To try these
settings on an archived v0.0.3 build, change those controls from 100%, 15 dB and
5 ms. Existing sessions retain their saved values. See the
[measurements and compatibility checks](docs/DEFAULTS.ko.md) (Korean).

**How does this compare with werman?** In an offline test with both
Windows VST3s at their startup settings, V1 kept more of the soft
singing examples. werman v1.22 did better on quiet speech mixed with
typing. Normal speech with typing was close. Read the
[paired measurements and limitations](docs/WERMAN_COMPARISON.ko.md)
(Korean) or [compare your own audio locally](tools/compare_vst3.py).
The Original entry in LiveTrack selects the stock Xiph weights inside
this plug-in. The werman comparison loads a separate VST3.
Add `--controls` to the [comparison command](docs/WERMAN_COMPARISON.ko.md#내-파일로-비교하는-방법)
to test both LiveTrack models with the factory attenuation limit and
with MAX. This keeps Mix and all gate parameters fixed.
Use `--wet` to compare fully processed signals, `--clean` to check
speech by itself, and `--candidate` to test an additional VST3 at its
own defaults. Combine `--candidate` with `--controls` to copy every
V1 setting into the candidate and verify the values. Adding `--wet`
also tests the candidate at Mix 100%, MAX and Gate Off. Inspect the
recorded settings alongside each score.

With `--audio`, you can also [break down overlap error](tools/analyze_overlap.py)
using the same voice and noise stems. This shows how much of the error
tracks the voice level, changing attenuation, and device waveform, and
how much remains unexplained. It reads local WAV files and never runs the
plug-ins a second time.

LiveTrack RNNoise is built on [RNNoise](https://github.com/xiph/rnnoise) — a
recurrent-neural-network noise suppressor originally trained for speech.
To address loss of sustained notes and high harmonics, this project
retrains RNNoise and ships both models for direct A/B comparison:

- **Original** — the stock RNNoise v0.2 model.
- **LiveTrack RNNoise** — a general-purpose retrained model (speech 70 % /
  singing 30 % by effective voiced time, balanced male/female voices,
  largely Korean speech/singing data), aimed at keeping talk performance
  while reducing singing artefacts. It is the default Model selection;
  switch to **Original** for a direct A/B comparison. See
  [models/README.md](models/README.md) for the embedded model details.
  Specialised variants (talk / singing / female voice) may be added to
  the Model menu later.

## Design goals

The retraining and the plug-in around it target the following. A/B
measurements against Original are summarised in [STATUS.md](STATUS.md)
and the release notes; listening judgement remains the final gate.

- **Stronger keyboard-noise removal** — keyboard/typing noise is a
  priority noise type in the training mix, so the retrained model is
  aimed at suppressing it harder than the stock model does.
- **Female-voice handling** — balanced male/female voices in training,
  aimed at reducing the high-harmonic damage the stock model can cause
  on female voices.
- **Singing handling** — singing is part of the training mix (see
  below), aimed at keeping long tones and vibrato from being treated
  as noise.
- **Korean training data** — the clean-signal mix is built largely
  from Korean speech and singing datasets (see
  [Training datasets](#training-datasets)), rather than the
  English-centric data behind the stock model.
- **Expanded parameters** — beyond the original plug-in's scheme, the
  VAD gate is a separable stage you can switch off, with adjustable
  Gate Floor and attack/release smoothing, plus an Attenuation Limit
  (maximum suppression, up to MAX) and sample-rate adaptation
  (8–192 kHz hosts). See [Parameters](#parameters); every parameter
  has a recommended default.

The parameter scheme and gate behaviour follow the original RNNoise VST
plug-in, [werman/noise-suppression-for-voice](https://github.com/werman/noise-suppression-for-voice)
(GPL-3.0); this implementation was written independently. Deliberate
differences are noted below (separable VAD gate stage with on/off,
gate floor, sample-rate support, and a lower VAD Threshold default —
60 % instead of werman's 85 % — so singing and female voices pass the
gate; see Parameters).

## Installation

Use a local build (see [Building](#building)). Extract the ZIP if
applicable, then copy the VST3 bundle to the appropriate host folder.
Keep only one copy with the same plug-in ID. A withdrawn build also
used version 0.0.1, so check the source revision or binary checksum
before replacing a local file and rescan the plug-in in the host.

| OS | VST3 location |
|---|---|
| Windows | `C:\Program Files\Common Files\VST3\` |
| macOS | `~/Library/Audio/Plug-Ins/VST3/` (AU: `~/Library/Audio/Plug-Ins/Components/`) |
| Linux | `~/.vst3/` |

The default build also produces a standalone app for testing without a
host. Both models are included, **LiveTrack RNNoise** (retrained,
default) and **Original** (stock RNNoise v0.2) for direct A/B
comparison.

## Parameters

Signal flow — denoising and gating are separate stages:

```
input → [resample to 48 kHz] → RNNoise with Attenuation Limit
      → Mix with aligned input → [optional VAD gate stage]
      → [resample back] → output
```

The **Noise Suppression** panel contains Model, Mix, and Attenuation
Limit. The **VAD Gate** panel controls how the output level changes
between detected vocal passages. With **Enabled** off, all six gate
controls are disabled, their settings are kept, and the additional
Lookahead latency is removed. With **Enabled** on, the gate is applied
after Mix, so it also affects any dry signal in the blend.

On startup the first rendered frame uses the saved Mix and gate settings.
For a timing reference, turn the gate off and set Mix to 0% before
starting playback. At 48 kHz the dry signal then follows the input
by 1,440 samples. During playback, Mix automation has a 10 ms time
constant. Bypass sends the input straight through.

The table uses the current editor labels. The former labels appear
in parentheses where they changed.

| Parameter | Range | Default | Notes |
|---|---|---|---|
| Enabled (VAD Gate) | on/off | on | Enables the separate VAD gate after denoising and Mix. Turn it off to hear noise suppression on its own. |
| Threshold (VAD Threshold) | 0–100 % | 60 % | The minimum voice probability that opens or holds the gate. A lower setting can preserve soft singing; a higher setting can keep the gate closed during noises it mistakes for speech. |
| Grace Period (VAD Grace Period) | 0–5000 ms | 200 ms | How long the gate stays open after the last voice detection. Values below 200 ms use a 200 ms hold. Increase it to keep short gaps and phrase endings open. |
| Lookahead (Retroactive VAD Grace Period) | 0–100 ms, 10 ms steps | 0 ms | Opens the gate for queued frames immediately before voice detection. Try it if word starts are clipped. It adds the same amount of latency while the gate is enabled. |
| Closed Level (Gate Floor) | −60–0 dB | −20 dB | The closed gate's target gain. Lower it for quieter gaps, or raise it to preserve room tone and tails. At 0 dB the closed gate applies unity gain. |
| Attack (Gate Attack) | 0–100 ms | 3 ms | How quickly the gate moves towards open after detecting voice. Shorter lets onsets through sooner. At 0 ms the gain changes immediately. |
| Release (Gate Release) | 0–500 ms | 20 ms | How quickly the gate moves towards Closed Level after the Grace Period ends. Longer makes the fade gentler. At 0 ms the gain changes immediately. |
| Mix | 0–100 % | 95 % | Blends time-aligned dry input (0 %) and denoised audio (100 %) before the gate. The default blends in 5% dry input to help preserve quiet syllables. Some original noise also returns. |
| Attenuation Limit | 0–40 dB / MAX | 30 dB | Caps the attenuation of each RNNoise band before Mix. Higher values allow deeper suppression. **MAX** removes the cap. Actual reduction depends on the input, the model and Mix. |
| Model | Original / LiveTrack RNNoise | LiveTrack RNNoise | The retrained model is embedded in the build and selected by default; switch to Original (stock RNNoise v0.2) for a direct A/B comparison. |
| Bypass | on/off | off | Outputs the unprocessed input directly while the engine keeps running internally. The unprocessed input does not incur the engine delay. |

### Typing while speaking

Loop a short recording that includes both typing over speech and typing
in a pause. Start with the defaults. If typing still comes through
during speech, try **Mix** at 97% and then 100%. Another option is to
keep Mix at 95% and raise **Attenuation Limit** to 36 dB. Listen for
lost consonants, softer syllables and changes in tone. If the voice
sounds thin, return Mix to 95% and try 24 dB or 15 dB.

Use **Closed Level** for noise in the pauses. The gate stays open for
at least 200 ms after the last voice detection. Raising **Threshold** can
cut off soft words and offers little help with typing while the gate
is already open. For sustained singing, compare the same note with the
gate off and on to check whether **Grace Period** or **Release** needs
adjustment.

### Gate floor (difference from the original)

The original plug-in hard-mutes gated audio to silence, block by block.
LiveTrack RNNoise instead closes the gate to an adjustable **Gate Floor**
(**−20 dB by default**, −60–0 dB) with adjustable attack/release
smoothing (Gate Attack / Gate Release, defaults 3 ms / 20 ms) — so a
closed gate is not complete silence unless you
turn the floor down towards −60 dB. Rationale: hard muting chops
singing tails and reverb and can click at block boundaries, which
matters more for singing than for voice chat; the RNNoise wet signal is
already suppressed, so the floor leaks very little noise. Raise the
Gate Floor if tails/reverb feel chopped, lower it for a harder mute,
or switch the VAD Gate off entirely for ungated noise suppression.
Toggling the gate ramps the gate gain over the Gate Attack time
instead of switching instantly, so it does not click (unless Attack
is set to 0 ms).

### Attenuation Limit implementation

The plug-in clamps band gains inside RNNoise. A small patch
(`cmake/RnnoiseGainFloorPatch.cmake`, applied to the fetched RNNoise
v0.2 sources at configure time) adds a per-state gain floor and a
`rnnoise_set_gain_floor()` setter. The floor raises only the bands
whose suppression would exceed the limit. The same floor applies to
both models. At MAX the floor is zero, so each model can apply its
full attenuation. Mix then blends the result with the aligned input
across all bands. Use Mix 100% to hear only the denoised signal.

## Latency

Fixed latency is **30 ms** (1440 samples at 48 kHz: one 10 ms FIFO frame
+ RNNoise's two-frame lookahead) plus — only while the VAD Gate is on —
Lookahead (formerly Retroactive VAD Grace Period), in 10 ms steps. For example, 20 ms of
retroactive grace gives 50 ms with the gate on, and switching the gate
off removes that delay again (back to 30 ms) because the retroactive
look-back queue exists only for the gate stage. Latency is reported to
the host for delay compensation and is re-reported whenever the gate is
toggled or the retroactive grace changes; note some hosts only re-read
it when the plug-in is re-activated, so changing either while audio
runs may need a re-activation to take effect in the host's
compensation.

## Sample rates

RNNoise itself only works at 48 kHz. The original plug-in therefore
requires 48 kHz input; LiveTrack RNNoise instead resamples: host rates from
8 kHz to 192 kHz are converted to 48 kHz and back with
Blackman-windowed sinc resamplers. Gate timing always runs at 48 kHz. The
resamplers add a small extra delay on top of the 30 ms + retroactive
grace (about 3.5 ms at 44.1 kHz), which is included in the latency
reported to the host. Mono and stereo (dual-mono, linked gate) are
supported.

## Updates

When the editor opens, it checks the latest GitHub release once in the
background and shows whether an update is available in the footer
(next to "Created by LiveTrack" and the version). The check never
blocks audio; if it fails (for example while offline), the footer simply
says the check was unavailable. On Linux this needs libcurl at build
time (see below). The check is also unavailable while there is no
published release. This does not interrupt processing.

## Building

Requirements: CMake ≥ 3.22 and a C++17 compiler. JUCE 7.0.12 and RNNoise
v0.2 are fetched automatically at configure time (network access needed
on first configure). The plug-in version is the CMake project version
in `CMakeLists.txt` — the single place to bump it.

Native x64 builds on Windows and Linux check CPU and OS support for AVX
when preparing RNNoise. The optimized float kernels keep the reference
accumulation order. Pass `-DLIVETRACK_RNNOISE_AVX=OFF` to build only the
reference path. On all platforms, identical left/right input shares a
single inference until the first differing frame. Histories then stay
separate, even when the two inputs become identical again.

On supported x64 systems, V1 can reuse a weight load across two active
channels. Each channel keeps its own pitch, recurrent state and band gains.
The linked gate uses the higher voice probability. The plug-in reserves
about 48 KiB of scratch space during stereo preparation. If preparation
cannot reserve that space, the two channels run independently. The
reported latency and saved parameters stay the same.

The same x64 build also evaluates 16 pitch lags at once using baseline
SSE2. Each lag visits samples in order. The remaining lags use the
upstream function. The 960-point analysis and synthesis FFT uses four
SSE2 lanes on these builds. It retains the original twiddle factors
and arithmetic order. The weights, mix and reported latency stay the same.
See the [VST3 timing comparison](docs/WERMAN_COMPARISON.ko.md#960점-fft-최적화와-vst3-직접-측정).

Use the CMake option above to disable the x64 optimizations.
Enable the regression tests with `-DLIVETRACK_RNNOISE_BUILD_TESTS=ON`.
On optimized x64 builds, `fft_parity` compares every complex output
against the original transform on 2,433 inputs.

### Windows (Visual Studio 2022)

```bat
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

Artefacts land in `build\LiveTrackRNNoise_artefacts\Release\`
(`VST\LiveTrack RNNoise.dll`, `VST3\LiveTrack RNNoise.vst3`,
`Standalone\LiveTrack RNNoise.exe`). Copy the `.vst3` bundle to
`C:\Program Files\Common Files\VST3\` (the VST2 `.dll` goes to your
host's VST2 folder).

### macOS (Xcode)

```sh
cmake -B build -G Xcode
cmake --build build --config Release --parallel
```

Artefacts in `build/LiveTrackRNNoise_artefacts/Release/` (`VST/`, `VST3/`,
`AU/`, `Standalone/`). Copy to `~/Library/Audio/Plug-Ins/VST3/` (AU:
`Components/`, VST2: `VST/`).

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

Artefacts in `build/LiveTrackRNNoise_artefacts/Release/`
(`VST/libLiveTrack RNNoise.so`, `VST3/LiveTrack RNNoise.vst3`,
`Standalone/LiveTrack RNNoise`). Copy the `.vst3` bundle to `~/.vst3/`.

Tests — engine (latency/alignment at 44.1/48/96 kHz, gate on/off,
resampling, and that the embedded retrained model actually loads and
differs from Original) and editor (model choices, parameter defaults,
slider reset values and saved settings) — can be
built and run with:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLIVETRACK_RNNOISE_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure   # headless: xvfb-run -a ctest ...
```

### GitHub Actions

`.github/workflows/build.yml` builds **VST2 and VST3 for Windows, Linux,
and macOS** (matrix: `windows-latest`, `ubuntu-latest`, `macos-15`; AU
and Standalone are included where the platform supports them) on every
push/PR, runs the engine and editor tests on Linux (under Xvfb), and
uploads versioned per-OS zip artefacts
(`LiveTrackRNNoise-v<version>-<platform>.zip`). Pushing a `v*` tag
additionally creates a GitHub release with those zips attached.

## VST2

VST2 is built by default on all three platforms, in CI and locally.
Steinberg discontinued VST2 SDK licensing in October 2018 and the SDK
may not be redistributed, so the build does not use it: like
[werman/noise-suppression-for-voice](https://github.com/werman/noise-suppression-for-voice),
it uses the vendored [FST](thirdparty/FST) headers (GPL-3.0,
reverse-engineered VST2 interface headers) instead. JUCE is pinned to
7.0.12 because JUCE 8 removed VST2 support entirely.

If you hold a real VST2 SDK from before the cutoff and prefer it, point
`VST2_SDK_PATH` at the SDK root containing `pluginterfaces/vst2.x`:

```sh
cmake -B build -DVST2_SDK_PATH=/path/to/vstsdk2.4
cmake --build build --config Release --parallel
```

The resulting `LiveTrack RNNoise.dll` / `.so` / `.vst` appears under
`LiveTrackRNNoise_artefacts/.../VST/`. Disable with
`-DLIVETRACK_RNNOISE_BUILD_VST2=OFF`.

## How the retrained model is made

The LiveTrack RNNoise model is RNNoise retrained from scratch on a
speech/singing mix, following the upstream RNNoise training pipeline:

1. **Data preparation** — all audio converted to 48 kHz 16-bit PCM.
   The clean-signal mix for the first (general-purpose) model is
   roughly 70 % speech / 30 % singing with balanced male/female
   voices, drawn largely from Korean speech/singing datasets. Noise
   and room impulse responses come from the datasets listed below,
   with keyboard/typing noise emphasised as a priority noise type.
2. **Feature extraction** — `dump_features` from the RNNoise tree mixes
   clean signal with foreground/background noise at varied SNRs,
   applies filtering, pauses, and RIR reverberation, and writes
   training features.
3. **Training** — `train_rnnoise.py` trains the network. Note the
   current upstream training architecture feeds `dense_out`/`vad_dense`
   from the concatenation [conv2, gru1, gru2, gru3] (1536 inputs),
   while the stock RNNoise v0.2 release model uses gru3 alone (384).
   The build patches the fetched RNNoise sources
   (`cmake/RnnoiseGainFloorPatch.cmake`) so both run in one binary:
   the stock arrays keep a separate 384-wide init, the retrained blob
   gets the 1536-wide init and concat path. The withdrawn builds
   `46b2879` and `eda85a8` fell back to Original. Commit `581f207`
   fixed the loader and added regression tests. V1 includes that fix.
4. **Export & embedding** — the trained weights are exported as a
   binary blob and embedded into the plug-in at build time
   (`models/livetrack_rnnoise_model.bin`, see
   [models/README.md](models/README.md)). Replacing the model is a
   blob swap plus rebuild; no code changes.

Acceptance criteria for a model release are listening tests against the
Original model: talk quality must not regress, while keyboard-noise
removal must improve and singing artefacts (long tones, vibrato) and
high-harmonic damage on female voices must reduce. A/B measurements for
the first model are summarised in [STATUS.md](STATUS.md) and the
release notes; listening judgement remains the final gate.

## Training datasets

> The table below is the dataset set used for the first
> general-purpose model, confirmed against the training data
> manifest. Only datasets whose licenses allow this use are included
> in a shipped model. Original dataset audio is never redistributed
> in this repository.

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
| xiph RNNoise data (`tts_speech_48k`, background/foreground/contrib/synthetic noise, measured RIRs) | speech / noise / RIR | public data from [media.xiph.org](https://media.xiph.org/rnnoise/data/) |
| VocalSet | singing | CC BY 4.0 |
| Choral Singing Dataset | singing | CC BY 4.0 |
| PJS corpus | singing | CC BY-SA 4.0 |
| Zeroth-Korean | speech | CC BY 4.0 |
| FLEURS (ko) | speech | CC BY 4.0 |
| LJSpeech | speech | public domain |
| DEMAND | noise | CC BY-SA 3.0 (bundled terms; treated conservatively) |
| FSD50K (keyboard/typing subset) | noise | CC0 / CC-BY clips only, filtered per clip |
| Wyzowl SFX Kit (keyboard/click) | noise | CC0 |

Datasets with non-commercial licenses (e.g. CC BY-NC-SA singing corpora)
are excluded from shipped models.

## Roadmap

- [x] Plug-in complete with Original RNNoise weights: VAD Threshold /
      Grace / Retroactive Grace / Mix, sample-rate adaptation,
      latency reporting, update check.
- [x] VAD gate separated from denoising: **VAD Gate on/off** (default
      on) as its own stage after Mix; off = pure noise suppression with
      the VAD parameters inert and retroactive-grace latency removed.
- [x] General-purpose retrained model (speech 70 % / singing 30 %,
      balanced male/female, largely Korean data, keyboard noise
      emphasised) embedded as the **LiveTrack RNNoise** model entry
      (default selection; Original kept for A/B comparison).
- [ ] Specialised model variants added to the Model menu as they are
      trained and verified: talk, singing, female voice.
- [x] VST2 builds on Windows / Linux / macOS via the vendored FST
      headers (see the VST2 section).

### Experiment notes

- **Loss-function improvements (after the first model):** beyond tuning
  the γ exponent in the RNNoise training loss (attenuation
  aggressiveness vs. artefacts), the following are candidates, combined
  as `L_total = L_RNNoise + λh·L_harmonic + λt·L_temporal`:
  - *Asymmetric loss* — penalise over-attenuation of valid voice/singing
    much more heavily than under-suppression of noise, so the model
    errs on the side of preserving the signal.
  - *Harmonic loss* (`L_harmonic`) — preserve the fundamental frequency
    and its harmonics, targeting the long-tone/vibrato and
    female-voice high-harmonic damage that motivated this project.
  - *Temporal loss* (`L_temporal`) — penalise rapid frame-to-frame gain
    fluctuation, reducing pumping/musical-noise artefacts.
  These are **not** applied all at once: first train and evaluate the
  baseline retrained model, then add one term at a time (ablation
  study) so each change's effect can be attributed. Because they only
  change the training loss, they need **no inference-architecture
  change** — same network, same latency and CPU cost, model blob swap
  only.
- **Adaptive Gain Floor (long-term, after first-model evaluation):**
  the current per-band Gain Floor (Attenuation Limit) is kept as is.
  Longer term it could become band-adaptive — bands likely to contain
  harmonics get a stricter attenuation limit, bands likely to be noise
  may be suppressed harder. Deferred until the first retrained model
  is evaluated, and introduced on its own: stacking it with the loss
  changes above would create too many variables to attribute cause and
  effect.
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

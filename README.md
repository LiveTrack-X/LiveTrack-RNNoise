# LiveTrack RNNoise

방송 마이크와 보컬 트랙의 배경 소음을 실시간으로 줄이는 플러그인입니다. **[v1.0.0](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0)**에는 모델과 기본 설정이 모두 들어 있습니다.

Real-time noise suppression for speech and singing. Download one ZIP for your platform. Both models and the **Default** program are built in.

| 다운로드 / Download | 압축을 풀면 / Folders |
|---|---|
| **[Windows x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-windows.zip)** | `VST2` · `VST3` · `EXE` |
| [macOS Apple silicon](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-macos.zip) | `VST2` · `VST3` · `AU` · `Standalone` |
| [Linux x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-linux.zip) | `VST2` · `VST3` · `Standalone` |

**Windows**에서 VST3를 쓰려면 `VST3` 안의 **LiveTrack RNNoise.vst3 폴더 전체**를 `C:\Program Files\Common Files\VST3\`에 복사하고 플러그인을 다시 검색하세요. VST2 전용 호스트는 `VST2`의 DLL을 사용합니다. 단독 실행은 `EXE` 폴더의 `LiveTrack RNNoise.exe`를 여세요.

기본 설정은 **LiveTrack RNNoise · MAX · Mix 100% · Attack 3 ms**입니다. 48 kHz에서 플러그인 지연은 **30 ms**입니다. 목소리가 약해지면 MAX를 유지하고 Mix만 97%로 내려 비교하세요. 원음 3%가 섞여 타건과 클릭도 일부 돌아옵니다.

[한국어 사용 설명서](docs/USER_GUIDE.ko.md) · [설치와 업데이트](docs/USER_GUIDE.ko.md#설치와-첫-실행) · [릴리스 검증](docs/BUILD_AND_RELEASE.ko.md#버전-간-호환성-검사) · [음질 비교](docs/V1_FINAL_QA.ko.md) · [SHA-256](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt)

[Installation](#installation) · [Quick start](#quick-start) · [Controls](#parameters) · [Latency](#latency) · [Updates](#updates) · [Audio comparisons](#comparing-local-recordings) · [Build from source](#building)

## Singing demo

**0:00** Original RNNoise → **0:13** LiveTrack RNNoise V1 · 노래 / Vocals [이설이 (CHZZK)](https://chzzk.naver.com/live/a4e95e25be2bf9898a8c33e0dd6399b7)

**소리를 켜고** 같은 구절을 두 번 들어보세요. **0:10**과 **0:23**에서 고음이 끝까지 이어지나요?<br>
**Unmute the video** to hear the same phrase twice. Compare how long the high note lasts at **0:10** and **0:23**.

https://github.com/user-attachments/assets/fbce5b9c-aee7-4753-b01c-80156506b5ec

## Quick start

![LiveTrack RNNoise v1.0.0 기본 화면 / Default controls](docs/images/v1-editor.png)

| 증상 / Symptom | 먼저 확인할 설정 | What to try |
|---|---|---|
| 한쪽에서만 들림 / Mic on one side | [Mono → Auto L/R](docs/USER_GUIDE.ko.md#한쪽-마이크만-들릴-때)을 선택하세요. | Select **Mono → Auto L/R**. If both sides register with one mic, try **Auto Level −84 dB** or select the connected side. |
| 시작 잡음 / Noise at startup | [Soft + On signal](docs/USER_GUIDE.ko.md#시작-순간-잡음이-들릴-때)을 켜고 첫 음절을 확인하세요. | Start with **Soft + On signal**. If **Startup pending** appears, press **Apply** before speaking. |
| 약한 목소리 / Weak speech | [게이트](docs/USER_GUIDE.ko.md#vad-gate)를 잠시 꺼서 첫 자음이 돌아오는지 확인하세요. | Compare **Mix 100%** and **97%** at **MAX**. If only the gate cuts the first syllable, lower **Threshold**. |
| 출력이 무음일 때 / No output | [하단 경고](docs/USER_GUIDE.ko.md#하단에-경고가-나타나면)와 입력 채널을 확인하세요. | Check the input and footer. If **LiveTrack unavailable. Muted.** appears, restart the audio engine or select **Original**. |

**민감한 내용을 입력할 때는 송출 앱에서 마이크를 음소거하세요.** MAX에서도 타건음이 남을 수 있습니다. Bypass를 켜면 원음이 나갑니다.

**Mute the microphone in the sending app before typing sensitive text.** Keystrokes can remain audible at MAX. Bypass sends the unprocessed input.

## Installation

1. Choose **one** [v1.0.0 platform ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0).
   Compare its SHA-256 with [SHA256SUMS.txt](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt). GitHub's
   [Source code ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip) contains the build inputs and documentation.
2. Save your settings, close the host and move the old copy outside all scan folders.
   Extract the ZIP. Copy only the item for your host from the table below.
3. Rescan and load **LiveTrack RNNoise** on the microphone or vocal track.
   Open the editor and check for **v1.0.0** in the footer. Keep one copy of
   each format in the scan path to avoid loading an older build.
4. Record the final output before going live. Listen for soft consonants, typing during a phrase and the end of a sustained note.

| Format | Copy or open | Destination |
|---|---|---|
| Windows VST3 | `VST3/LiveTrack RNNoise.vst3` as a complete folder | `C:\Program Files\Common Files\VST3\` |
| macOS VST3 | `VST3/LiveTrack RNNoise.vst3` bundle | `~/Library/Audio/Plug-Ins/VST3/` |
| Linux VST3 | `VST3/LiveTrack RNNoise.vst3` directory | `~/.vst3/` |
| macOS Audio Unit | `AU/LiveTrack RNNoise.component` | `~/Library/Audio/Plug-Ins/Components/` |
| VST2 | From `VST2/`, use the Windows `.dll`, macOS `.vst` or Linux `.so` | Your host's VST2 scan path |
| Standalone | Windows `EXE/LiveTrack RNNoise.exe`, macOS `Standalone/LiveTrack RNNoise.app` or Linux `Standalone/LiveTrack RNNoise` | Run directly after extraction |

The Windows binaries are unsigned. The macOS build targets Apple silicon
and is not notarized. In the standalone app, use headphones and start at
low volume. Select the input and output under **Options → Audio/MIDI Settings**
before enabling input monitoring.

### Default and saved settings

A new instance starts with LiveTrack RNNoise, MAX, Mix 100%, Attack 3 ms,
Stereo and Soft startup. An existing project restores its saved state.
The host's program selector can display **Default** even after you adjust a control.
To restore one slider, double-click it. To start fresh, save your settings
and open a new instance with the host's own preset overrides disabled.

If your VST3 host supports preset import, you can also load
[Default.vstpreset](https://raw.githubusercontent.com/LiveTrack-X/LiveTrack-RNNoise/v1.0.0/Presets/Default.vstpreset) to restore the factory state.
It sets the model, gate, channels, startup and skin together.
The file is optional and lives in the source archive under `Presets/`.
To roll back, close the host, restore the backed-up plug-in and project, and rescan.

## Parameters

The signal follows this path with Bypass off.

```
input → channel selection → [resample to 48 kHz]
      → RNNoise with Attenuation Limit → Mix with aligned input
      → [VAD gate] → [resample back] → channel output → Startup → output
```

When the VAD gate is on, it acts on the entire mix, including the dry signal.
Disabling it preserves the gate settings and removes the separate Lookahead delay.

| Parameter | Range | Default | Notes |
|---|---|---|---|
| Enabled (VAD Gate) | on/off | on | Enables the separate VAD gate after denoising and Mix. Turn it off to hear noise suppression on its own. |
| Threshold (VAD Threshold) | 0–100% | 60% | The gate opens when the model's voice probability reaches this value. The engine caps the effective threshold at 99%. At 0% the gate stays open. |
| Grace Period (VAD Grace Period) | 0–5,000 ms in 10 ms steps | 200 ms | Holds the gate open after the last detection. Settings from 0 to 190 ms all use the 200 ms minimum. |
| Lookahead (Retroactive VAD Grace Period) | 0–100 ms, 10 ms steps | 0 ms | Opens the gate for queued frames immediately before voice detection. Try it if word starts are clipped. It adds the same amount of latency while the gate is enabled. |
| Closed Level (Gate Floor) | −60–0 dB | −20 dB | The closed gate's target gain. Lower it for quieter gaps, or raise it to preserve room tone and tails. At 0 dB the closed gate applies unity gain. |
| Attack (Gate Attack) | 0–100 ms | 3 ms | How quickly the gate moves towards open after detecting voice. Shorter lets onsets through sooner. At 0 ms the gain changes immediately. |
| Release (Gate Release) | 0–500 ms | 20 ms | How quickly the gate moves towards Closed Level after the Grace Period ends. Longer makes the fade gentler. At 0 ms the gain changes immediately. |
| Mix | 0–100 % | 100 % | Blends aligned input (0%) and denoised audio (100%) before the gate. Try 97% if soft syllables lose strength. The 3% dry share also brings back some noise. |
| Attenuation Limit | 0–39.5 dB in 0.5 dB steps, then MAX | MAX | Limits suppression in each RNNoise band. The top position (parameter value 40) removes the cap. A click can still pass at MAX. |
| Model | Original / LiveTrack RNNoise | LiveTrack RNNoise | The retrained model is embedded in the build and selected by default. Switch to Original (stock RNNoise v0.2) for a direct A/B comparison. |
| Channel Mode | Mono / Stereo | Stereo | Preserves two independent channels with a linked gate, or folds the selected source to both outputs. A one-channel host bus stays mono. |
| Mono Source | Average / Auto L/R / Left only / Right only | Average | Chooses the input to denoise in Mono on a stereo bus. Auto L/R keeps a single active side at full input level. |
| Auto Level | −100 / −84 / −72 / −60 dB | −100 dB | Sets the peak above which each input counts as active in Mono with Auto L/R. Activity lasts 250 ms after the last crossing. |
| Startup | Off / Soft (1 ms) / Quiet (120 ms) | Soft (1 ms) | Controls the opening envelope at audio startup or after a manual restart. Quiet adds a 100 ms mute and a 20 ms fade. |
| On signal | On / Off | Off | With Soft or Quiet, starts the timer on the selected input instead of the first host block. |
| Startup Level | Any / −84 / −72 / −66 dB | Any | With On signal enabled, waits for the first sample whose absolute value exceeds the selected peak in dBFS. Any accepts any nonzero sample. |
| Bypass | on/off | off | Outputs the unprocessed input directly while the engine keeps running internally. The unprocessed input does not incur the engine delay. |

**Skin** changes the editor colours and is saved with the instance.
**Apply** and **Re-arm** are editor actions. A double-click on
a slider resets just that control. In the editor's percentage fields,
typing `1` sets 1%. A host may display normalized automation values.

### A microphone on only one side

On a stereo track, **Average** halves the input amplitude when one side is silent.
**Auto L/R** uses a single active side at full level. **Auto L** and **Auto R**
show which side is active. **Auto L+R** averages both. If the unused input
picks up noise, raise **Auto Level** or choose **Left only** or **Right only**.
[Right-hand mic example](docs/images/v1-auto-right.png)

### Starting from silence

**Soft** mutes the output for the reported delay, then fades in over 1 ms.
**Quiet** adds 100 ms of silence and a 20 ms fade. It can hide the first
syllable. Neither mode adds latency.

If the host runs before the mic opens, enable **On signal**. Start with
**Any**. If background noise starts the timer early, try **−84 dB**.
If **Waiting** persists while you speak, check the selected channel and
return to **Any**. Use **Apply** for pending settings or **Re-arm** to
repeat the same opening before speaking. Both can interrupt live audio.

**Mix 0%** skips the startup envelope but retains processing latency and the
gate. **Bypass** also skips channel selection, processing delay and the gate.
Check the host and interface for parallel monitoring paths.

### Typing while speaking

**MAX** lets RNNoise attenuate each band as much as the model requests.
**Mix 97%** adds 3% aligned input across all bands. This can restore both
consonants and clicks. Lowering **Closed Level** only helps when the gate
closes. It stays open for at least 200 ms after the last voice detection.

## Latency

At **48 kHz**, the base delay is **1,440 samples (30 ms)**. This includes
one 10 ms buffer and two 10 ms frames of RNNoise lookahead. The VAD
gate's separate **Lookahead** control adds 0–100 ms in 10 ms steps
while the gate is enabled.

| Host rate | Default delay in samples | Editor display |
|---|---:|---:|
| 44.1 kHz | 1,478 | 33.5 ms |
| 48 kHz | 1,440 | 30.0 ms |
| 96 kHz | 3,104 | 32.3 ms |

At 48 kHz, 40 ms of gate Lookahead gives 70 ms total. Disabling the
gate returns the delay to 30 ms. Startup mute and fade affect which
sounds you hear at the start and leave the reported delay unchanged.
The host may need to reactivate the plug-in to update compensation.
Device, host and encoder buffers add their own delay.

## Sample rates

RNNoise and the gate run at 48 kHz. LiveTrack supports host rates from
8 to 192 kHz. At other supported rates, Blackman-windowed sinc resamplers
convert to 48 kHz and back. The values above include both resamplers and
the host-rate output queue. Stereo keeps separate channels with a linked
gate that uses the higher of the two voice probabilities.

## Updates

Each time you open the editor, it checks the
[latest GitHub release](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/latest)
once in the background. It compares the numeric version in the tag with
the plug-in version. It does not verify hashes, download a ZIP or install anything.

| Footer | Meaning |
|---|---|
| **Up to date** | The installed version is equal to or newer than the published version. |
| **Update available** followed by a tag | A higher version is available. Back up your settings before [installing](#installation). |
| **Update check unavailable** | The network request or version check failed. Audio keeps running. Reopen the editor to retry. |

Preparation errors take priority over this display. The Linux build
needs libcurl for update checks.

## DirectPipe and DPWIM

| 프로젝트 / Project | 어떤 때 쓰나요? / When to use it |
|---|---|
| [**DirectPipe**](https://github.com/LiveTrack-X/DirectPipe) · [다운로드 / Download](https://github.com/LiveTrack-X/DirectPipe/releases/latest) | 마이크에 여러 효과를 걸고 방송·통화 앱으로 보내는 실시간 플러그인 호스트입니다.<br>Host a microphone effects chain, switch presets and route audio to your streaming or call app. |
| [**DPWIM**](https://github.com/LiveTrack-X/DPWIM) · [다운로드 / Download](https://github.com/LiveTrack-X/DPWIM/releases/latest) | Windows에서 마이크에 앱이나 데스크톱 소리를 더하고 소스별 음량과 싱크를 맞춥니다.<br>DirectPipe Windows Input Mixer is a Windows x64 VST2/VST3 effect for mixing up to four app or desktop sources with the incoming audio. |

## Models

LiveTrack uses [Xiph RNNoise](https://github.com/xiph/rnnoise) for analysis and synthesis.
**LiveTrack RNNoise** selects V1, trained on speech and singing. **Original**
selects the stock RNNoise v0.2 weights. To compare them, replay the same
passage with identical controls and change only **Model**.
[Embedded weights and compatibility](models/README.md) · [Training record](STATUS.md#training)

## Comparing local recordings

[작은 한국어 발성 48문장 비교](docs/V1_FINAL_QA.ko.md)에서 V1은 werman v1.22 기본값보다 기계식 타건이 1.19 dB 더 남았고 글자 오류율은 3.36%p 낮았습니다. 별도 클릭 시험에서는 클릭이 7.37 dB 덜 남았습니다. 사용한 기기와 음성 인식기에 따라 결과가 달라질 수 있습니다.

In a [48-utterance Korean speech test](docs/V1_FINAL_QA.ko.md), V1 at its
defaults left 1.19 dB more mechanical typing than werman v1.22 at its defaults.
The character error rate was 3.36 percentage points lower for V1. In a
separate mouse test, V1 left 7.37 dB less click noise. These results cover
one recognizer and a limited set of devices. Listen to your own recordings
before choosing settings.

Run this command from the [source ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip) or a checkout. The [comparison tools](tools/) require a local plug-in and reference audio. Use the path to your own extracted VST3 bundle in place of the example path.

For a direct test of the two Mix settings at MAX, use the [voice comparison
tool](tools/compare_voice.py) with time-aligned mono 48 kHz inputs and a
new output folder. Install the dependencies in the [comparison guide](docs/WERMAN_COMPARISON.ko.md#내-파일로-비교하는-방법).

```powershell
python tools/compare_voice.py --livetrack "LiveTrack RNNoise.vst3" --voice ../voice.wav --noise ../keys.wav --out build/my-comparison --audio
```

Open `build/my-comparison/listen.html` to switch between **Mix 100% and 97%** at the same playback position. Keep the limit at MAX.
Omit `--audio` for a numeric report. Audio exports include the original voice.

[기본값 비교](docs/DEFAULTS.ko.md) · [werman 비교](docs/WERMAN_COMPARISON.ko.md) · [모델별 측정](docs/MODEL_COMPARISON.ko.md) · [연속 타건과 클릭](docs/REPEATS.ko.md) · [음색 변화](docs/TIMBRE.ko.md) · [시작 무음 검사](docs/STARTUP_QA.ko.md)

## Building

Start from the [v1.0.0 source archive](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip) or check out the matching tag.
Use CMake 3.22 or newer, Git, and compilers for C99 and C++17. A first
configure needs network access to fetch JUCE 7.0.12 and RNNoise v0.2.
For the packaged file layout, checksums and compatibility tests, see
[Build and release](docs/BUILD_AND_RELEASE.ko.md) and [Release checks](STATUS.md).

<details>
<summary>Platform commands, tests and packaging</summary>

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

To match the Apple silicon CI build, set the deployment target in the
environment as well as the CMake cache. JUCE's helper configures its own
build and inherits the environment.

```sh
export MACOSX_DEPLOYMENT_TARGET=13.0
cmake -B build -G Xcode -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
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
  libgl1-mesa-dev libcurl4-openssl-dev xvfb
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Artefacts in `build/LiveTrackRNNoise_artefacts/Release/`
(`VST/libLiveTrack RNNoise.so`, `VST3/LiveTrack RNNoise.vst3`,
`Standalone/LiveTrack RNNoise`). Copy the `.vst3` bundle to `~/.vst3/`.

### Running tests

The engine tests cover latency, resampling, gate behavior, resets and
model selection. The editor tests cover routing, startup, defaults and
state restoration. For a single-configuration Linux build, run the
following commands. On Windows or Xcode builds, add `--config Release`
to the build command and `-C Release` to CTest.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLIVETRACK_RNNOISE_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure   # headless: xvfb-run -a ctest ...
```

To check the built VST3 itself, run the following after the Release build.
The offline host uses the JUCE SDK headers already in `build/_deps`. It loads
only this build, without opening a device or installing the plug-in.

```sh
cmake -S tests/vst3_restart -B build/qa-restart -DCMAKE_BUILD_TYPE=Release
cmake --build build/qa-restart --config Release --parallel 2
ctest --test-dir build/qa-restart -C Release --output-on-failure
```

On headless Linux, prefix the CTest commands with `xvfb-run -a`.
The offline host checks restart behavior, model switching, bypass,
channel selection and startup timing.

### VST2

The build uses the bundled [FST headers](thirdparty/FST) by default.
Set `-DLIVETRACK_RNNOISE_BUILD_VST2=OFF` to skip VST2 for local testing,
or set `VST2_SDK_PATH` to an SDK root containing `pluginterfaces/vst2.x`.

### Packaging a local Release build

A full build produces JUCE targets and intermediate files in `build/`.
With Python 3.9 or newer, run `python -B tools/package_release.py` from the
repository root to create one native ZIP under `dist/`. Include VST2,
Standalone and the V1 weights when building a distribution package.
The [packer](tools/package_release.py) reads the named products from
`build/LiveTrackRNNoise_artefacts/Release/` or the single-configuration
equivalent. It checks the candidate before replacing a local ZIP.

With one ZIP from each platform in `dist/`, run
`python -B tools/verify_release.py dist` to check the layout, module version,
embedded weights, preset class ID and license text against the same
source revision. The [technical guide](docs/BUILD_AND_RELEASE.ko.md) lists
the exact paths and compatibility tests. Use the [release downloads](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0)
for installation. Local and CI builds can have the same filenames with different hashes.

</details>

## Training datasets

These tables describe the V1 training sources. The released plug-ins
contain model weights. Original dataset audio and personal recordings
are excluded from the public repository and release packages.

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

## License

LiveTrack RNNoise is licensed under the **GNU General Public License v3.0** —
see [LICENSE](LICENSE).

RNNoise uses the BSD 3-Clause license. JUCE is used under its GPLv3 option. The
parameter scheme follows werman/noise-suppression-for-voice (GPL-3.0).
Full notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

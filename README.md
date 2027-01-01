# LiveTrack RNNoise

방송 마이크와 보컬 트랙의 배경 소음을 줄이는 플러그인입니다. **[v1.0.0](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0)**은 v0.0.1의 V1 모델과 기본 소리를 유지하고 설치 파일을 형식별로 나눴습니다.

Real-time noise suppression for speech and singing. Version 1.0.0 keeps the V1 model and audio settings from v0.0.1. Each download contains the ready-to-use formats for one platform.

| 다운로드 / Download | 압축을 풀면 / Folders |
|---|---|
| **[Windows x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-windows.zip)** | `VST2` · `VST3` · `EXE` |
| [macOS Apple silicon](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-macos.zip) | `VST2` · `VST3` · `AU` · `Standalone` |
| [Linux x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-linux.zip) | `VST2` · `VST3` · `Standalone` |

**Windows에서 어떤 폴더를 열까요?** 호스트가 VST3를 지원하면 `VST3` 안의 **LiveTrack RNNoise.vst3 폴더 전체**를 `C:\Program Files\Common Files\VST3\`에 복사하고 플러그인을 다시 검색하세요. VST2 전용 호스트는 `VST2`의 DLL을 사용합니다. 프로그램만 열어 보려면 `EXE`를 선택하세요.

**처음에는 그대로 써 보세요.** VST2와 VST3 모두 기본 프로그램은 **Default** 하나입니다. 모델과 프리셋을 따로 받을 필요가 없습니다. 기본값은 **LiveTrack RNNoise · MAX · Mix 100% · Attack 3 ms**입니다. 48 kHz 기준 플러그인 지연은 **30 ms**입니다.

[한국어 사용 설명서](docs/USER_GUIDE.ko.md) · [설치와 업데이트](docs/USER_GUIDE.ko.md#설치와-첫-실행) · [릴리스 검증](docs/BUILD_AND_RELEASE.ko.md#버전-간-호환성-검사) · [음질 비교](docs/V1_FINAL_QA.ko.md) · [SHA-256](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt)

**For a VST3 host**, copy the entire `LiveTrack RNNoise.vst3` bundle from `VST3/`, then rescan. Use `VST2/` for a VST2-only host. Run `EXE/` on Windows or `Standalone/` on macOS and Linux to try the app without a host. VST2 and VST3 both start with a single **Default** program. No extra downloads are required.

[Installation](#installation) · [Singing demo](#singing-demo) · [DirectPipe and DPWIM](#directpipe-and-dpwim) · [Controls](#parameters) · [Latency](#latency) · [Updates](#updates) · [Release checks](STATUS.md) · [Build from source](#building)

## Singing demo

**0:00** Original RNNoise → **0:13** LiveTrack RNNoise V1 · 노래 / Vocals [이설이 (CHZZK)](https://chzzk.naver.com/live/a4e95e25be2bf9898a8c33e0dd6399b7)

**소리를 켜고** 같은 구절을 두 번 들어보세요. **0:10**과 **0:23**에서 고음이 끝까지 이어지나요?<br>
**Unmute the video** to hear the same phrase twice. Compare how long the high note lasts at **0:10** and **0:23**.

https://github.com/user-attachments/assets/fbce5b9c-aee7-4753-b01c-80156506b5ec

## DirectPipe and DPWIM

| 프로젝트 / Project | 어떤 때 쓰나요? / When to use it |
|---|---|
| [**DirectPipe**](https://github.com/LiveTrack-X/DirectPipe) · [다운로드 / Download](https://github.com/LiveTrack-X/DirectPipe/releases/latest) | 마이크에 여러 효과를 걸고 방송·통화 앱으로 보내는 실시간 플러그인 호스트입니다.<br>Host a microphone effects chain, switch presets and route audio to your streaming or call app. |
| [**DPWIM**](https://github.com/LiveTrack-X/DPWIM) · [다운로드 / Download](https://github.com/LiveTrack-X/DPWIM/releases/latest) | Windows에서 마이크에 앱이나 데스크톱 소리를 더하고 소스별 음량과 싱크를 맞춥니다.<br>DirectPipe Windows Input Mixer is a Windows x64 VST2/VST3 effect for mixing up to four app or desktop sources with the incoming audio. |

**DirectPipe의 Auto 기본 구성에는 DPWIM이 없습니다.** 마이크만 송출할 때는
DPWIM을 추가할 필요가 없습니다. Windows에서 앱 소리까지 보내려면 마이크 효과 뒤에
DPWIM을 직접 추가하세요. 앱 소리는 소음 억제가 끝난 뒤 합쳐집니다.
[DirectPipe 버전별 추가 방법과 OBS 중복 방지](docs/USER_GUIDE.ko.md#directpipe와-dpwim-함께-쓰기)

**DirectPipe's default Auto chain excludes DPWIM.** For a mic alone, leave
it out. To mix in app audio, manually add DPWIM after the microphone effects
in [DirectPipe](https://github.com/LiveTrack-X/DirectPipe/blob/main/docs/USER_GUIDE.md)
or another compatible Windows host. Keep **Dry Input** on for the processed
mic. Avoid capturing the same app again in OBS.
[DPWIM v0.3.5](https://github.com/LiveTrack-X/DPWIM/releases/tag/v0.3.5) is a
public preview. App capture requires Windows build 20348 or later.

두 프로젝트는 선택 사항입니다. 하단의 **Skin**은 색상만 바꿉니다.
Both projects are optional. Changing **Skin** only changes the editor colours.

## Quick start

VST3를 직접 설치할 때는 압축을 풀어 `VST3` 안의 **LiveTrack RNNoise.vst3 폴더 전체**를 [설치 경로](#installation)에
복사하고 호스트에서 다시 검색하세요. 아래는 마이크가 오른쪽에만 연결된 설정 예시입니다.
[처음 열었을 때의 화면](docs/images/v1-editor.png)과 비교할 수 있습니다.

![V1 with a right-hand mic, Auto R, Quiet and On signal at -84 dB](docs/images/v1-auto-right.png)

In DirectPipe, check the active chain before adding an effect. If a bundled
LiveTrack RNNoise is running, use **Edit** to check its version. Installing
an external VST3 does not replace the bundled copy. [DirectPipe v4.5.6](https://github.com/LiveTrack-X/DirectPipe/blob/v4.5.6/docs/QUICKSTART.md)
uses a separate plug-in scan. [Newer Auto code](https://github.com/LiveTrack-X/DirectPipe/blob/f3a6b8122dd21574bc3a91787f61a63770febce6/host/Source/Audio/VSTChain.cpp#L689-L710)
can select a bundled LiveTrack RNNoise when available. Compare with one
denoiser enabled at a time.

The example uses one right-hand microphone on a stereo track. The
**Auto R** indicator confirms the right input is active. New instances
start in Stereo with Soft, On signal off and Startup Level set to Any.
For Mono with Auto L/R, Auto Level defaults to −100 dB.
Hover over controls for help. The
**Latency** readout includes sample-rate conversion and active lookahead.
It shows the delay reported to the host, excluding the audio device and
host buffers. Before the audio engine is ready it shows two dashes.

Use **Skin** at the bottom to match your workspace. Choose **DirectPipe**
(default, violet), [**DPWIM**](docs/images/v1-dpwim.png) (blue) or
[**LiveTrack**](docs/images/v1-livetrack.png) (mint). Each instance
remembers its colours in the project. The selector changes only the editor.
Audio settings and automation stay the same. A preparation warning takes
priority over the footer until the engine is available again.

**색상은 하단의 Skin에서 변경합니다.** [세 가지 스킨과 저장 방식](docs/USER_GUIDE.ko.md#화면-색상-바꾸기)을 확인하세요.

**한쪽 마이크만 들리면** `Channel Mode → Mono`를 선택하고
`Mono Source → Auto L/R`로 바꾸세요. 한쪽이 완전히 비어 있으면
신호가 있는 쪽의 입력 레벨을 유지해 양쪽으로 보냅니다. 마이크가 하나인데
`Auto L+R`이 계속 뜨고 목소리가 작아지면 `Auto Level → −84 dB`를
시험하세요. 연결된 쪽을 안다면 `Left only` 또는 `Right only`로 고정하는
방법도 있습니다. Auto Level은 작동 중에도 좌우 입력을 계속 확인합니다.
기본 `Stereo`는 두 채널을 분리해 둡니다. Mono의 자동 선택 결과는
`Auto L`(왼쪽), `Auto R`(오른쪽), `Auto L+R`(양쪽 평균)로 표시됩니다.

**첫 소리가 새면** 먼저 `Startup → Soft`와 **On signal**을 써 보세요.
기본 설정은 호스트가 처리를 시작한 뒤 표시된 지연만큼 출력을 막고
1 ms 동안 엽니다. On signal을 켜면 선택한 입력을 기다린 뒤 시간을 셉니다.

- **오디오가 열리기 전에도 잡음이 있으면** Startup 오른쪽의 `Any`를
  `−84 dB`로 바꿔 보세요. 순간 크기가 이 값을 넘어야 한 번 시작합니다.
  `Waiting > -84 dB`가 계속 보이고 목소리가 안 나오면 `Any`로 돌리세요.
- **시작 잡음이 더 길고 첫말 전에 여유가 있으면** `Quiet`을 쓰세요.
  지연 뒤 100 ms를 더 막고 20 ms 동안 엽니다. 바로 말하면 첫 음절도
  가려집니다. 첫말이 중요하면 **Soft**를 권합니다.
- **Startup pending**이 보이면 말하기 전에 **Apply**를 누르세요.
  같은 설정으로 무음부터 한 번 더 시작하려면 **Re-arm**을 누르세요.
  두 버튼은 호스트가 오디오를 계속 처리할 때 쓸 수 있습니다.
  이미 송출된 소리는 되돌릴 수 없습니다.

호스트의 별도 원음 경로나 오디오 인터페이스의 직접 모니터도 확인하세요.
[입력 선택과 시작 설정](docs/USER_GUIDE.ko.md#한쪽-마이크만-들릴-때)

**하단에 `LiveTrack unavailable. Muted.`가 뜨면** 선택한 모델이 필요한
채널에서 준비되지 않은 상태입니다. 오디오를 다시 준비하거나
`Model → Original`을 직접 고르세요. Bypass를 켜면 원음이 나갑니다.
[경고 문구와 복구 방법](docs/USER_GUIDE.ko.md#하단에-경고가-나타나면)

**타건 억제 기본값은 Attenuation Limit MAX, Mix 100%입니다.** 목소리가
약해지거나 자음이 흐려지면 **MAX를 유지하고 Mix 97%와 비교**하세요.
원음 3%가 더해져 타건과 클릭도 일부 돌아옵니다. 기존 프로젝트에는
저장한 값이 적용됩니다. 게이트가 닫힐 때만 첫소리가 약해지면 Threshold도 확인하세요.
[설정별 비교와 한계](docs/DEFAULTS.ko.md) · [werman 기본값과 비교](docs/WERMAN_COMPARISON.ko.md)
· [내 목소리로 100%와 97% 비교](docs/WERMAN_COMPARISON.ko.md#목소리를-먼저-비교하려면)
· [음량과 음색 변화, 타건이 더 큰 구간 확인](docs/TIMBRE.ko.md)
· [크게 남는 타건과 클릭 비교](docs/WERMAN_COMPARISON.ko.md#소리가-큰-타건과-클릭을-따로-보면)
· [연속 타건·더블클릭과 직후 말소리 확인](docs/REPEATS.ko.md)

### V1 음질 비교

[최종 미세학습 비교](docs/V1_FINAL_QA.ko.md)에서 단일·다중 교사 후보를 평가한 뒤
기존 V1을 유지했습니다. 한국어 48문장을 작은 목소리로 처리한 결과,
기계식 타건이 겹치면 V1의 글자 오류율은 werman 기본값보다 3.36%p 낮았고
타건은 1.19 dB 더 남았습니다. 클릭을 섞은 별도 시험에서는 클릭이 7.37 dB 덜 남았습니다.
같은 플러그인에서 Original을 선택한 경우와 비교하면 V1에서 타건이 4.20 dB,
클릭이 18.16 dB 덜 남았습니다. 녹음 환경과 발성에 따라 차이가 달라질 수 있습니다.

[시작 무음이 있는 V1과 werman 기본값을 비교했습니다](docs/WERMAN_COMPARISON.ko.md#시작-무음을-적용한-v1과-비교).
작은 한국어 말과 무선 키보드가 겹친 24문장(1,050자)에서 글자 오류는
werman 295개, **V1 MAX 100% 266개, MAX 97% 237개**였습니다.
V1에서 이전 설정인 30 dB·95%를 쓰면 208개로 줄지만 타건이 더 남았습니다.
V1 기본값은 werman보다 타건 성분이 1.66 dB 더 남았고,
마우스 클릭만 말과 겹친 구간에서는 SNR이 1.27 dB 높았습니다.
[97%에서 돌아오는 타건과 클릭](docs/DEFAULTS.ko.md#현재-v1에서-mix를-97로-낮추면)과
작은 자음, 말끝을 함께 들어 보세요.

**민감한 내용을 입력하기 전에는 송출 앱에서 마이크를 음소거하세요.**
조용해진 타건에도 입력 시점이나 소리의 특징이 남을 수 있습니다.
MAX와 게이트만으로 입력 내용의 노출을 막을 수는 없습니다.
Bypass를 켜면 처리 전 원음이 나갑니다.
[말끝에 타건이 새는지, 첫 음절이 잘리는지 함께 확인하기](docs/WERMAN_COMPARISON.ko.md#말을-멈춘-뒤의-타건과-첫-음절을-함께-확인하려면)

### Setting up a microphone

Load LiveTrack RNNoise on the microphone track. Keep Stereo for separate
left and right signals. For a single mic on a stereo bus, try
[Mono → Auto L/R](#a-microphone-on-only-one-side). If the host sends silence
before opening the mic, use [Soft with On signal](#starting-from-silence).
For weak speech, keep MAX and compare **Mix 97%** with 100%. At 97%, 3% of
the input returns before the gate. This can bring back some typing.
Saved projects restore their own settings.

**Mute the microphone in the sending app before typing sensitive text.**
Residual clicks can remain audible at MAX. Bypass sends the dry input.

### V1 results

**[Final V1 evaluation](docs/V1_FINAL_QA.ko.md) (Korean).** The current
weights remain in place. On 48 new quiet Korean utterances mixed with
mechanical typing, V1 had a 3.36 percentage point lower character error
rate and 1.19 dB more residual typing than werman v1.22 at its defaults.
With mouse clicks instead, V1 left 7.37 dB less of the click component.
The results include a single recognizer and a limited set of devices.

**Earlier wireless keyboard comparison.** With Soft startup enabled, V1
left 1.66 dB more of the wireless keyboard component than werman v1.22
during quiet speech. In the mouse-only noise condition, overlap SNR was
1.27 dB higher for V1. See [the matched results](docs/WERMAN_COMPARISON.ko.md#시작-무음을-적용한-v1과-비교)
for 24 quiet Korean sentences, the built-in Original model, the previous
settings and the separate Orbit 11 candidate.

An earlier Windows VST3 comparison used different typing audio and
predated the Startup control. Quiet Korean speech with typing scored 4.45 dB for
LiveTrack and 4.57 dB for werman v1.22 (24 sentences). This small
difference was inconclusive. In 12 noisy singing scenes LiveTrack
averaged 12.505 dB and werman 8.318 dB. In 14 noisy speech scenes
LiveTrack averaged 9.287 dB and werman 9.725 dB. These are reference
SNRs. Higher scores mean less total error from voice changes and
residual noise. They cannot establish listening preference. See the
[paired measurements and limitations](docs/WERMAN_COMPARISON.ko.md)
(Korean) or [compare your own audio locally](tools/compare_vst3.py).

The [local comparison tools](#comparing-local-recordings) let you compare
Mix settings, Original, a candidate build or a separate werman plug-in with
your own WAV files.

## Models

LiveTrack uses [Xiph RNNoise](https://github.com/xiph/rnnoise) to analyze
and reconstruct audio. **Model** selects one set of weights at a time.

| Choice | What runs |
|---|---|
| **LiveTrack RNNoise** (default) | V1 epoch 28, trained on approximately 70% speech and 30% singing by voiced time. Its output layers use 1,536 values from four layers. |
| **Original** | Stock RNNoise v0.2 weights. Its output layers use the last GRU's 384 values. |

The [model guide](models/README.md) identifies the embedded file and describes
what happens if preparation fails. The single-teacher and multi-teacher
models were evaluated offline and are outside the release.

## Design goals

- **Speech and singing.** Training included Korean speech, long notes,
  vibrato and a range of voices. The [training record](STATUS.md#training)
  separates labelled voices from material without a gender label.
- **Typing and clicks.** The mix included real and synthetic device sounds.
  The [evaluation](docs/V1_FINAL_QA.ko.md) measures voice changes and
  residual noise separately. High notes and quiet consonants still need a
  listening check in your own setup.
- **Live routing.** The plug-in accepts mono and stereo buses at 8–192 kHz.
  You can select one input, limit per-band attenuation and tune the gate
  independently. The gate follows Mix.

The controls draw on [werman/noise-suppression-for-voice](https://github.com/werman/noise-suppression-for-voice).
LiveTrack implements its own processing path. Its gate starts at a
60% voice threshold. The werman v1.22 build used for comparison starts
at 85%. Select **Original** to compare the two internal models with the
same gate. Use a separate werman plug-in to compare products.

## Installation

1. Choose **one** [v1.0.0 platform ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0).
   Compare its SHA-256 with [SHA256SUMS.txt](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt). GitHub's
   [Source code ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip) contains the build inputs and documentation.
2. Close the host, save your settings and move the old copy outside all scan folders.
   Extract the ZIP. Copy only the item for your host from the table below.
3. Rescan and load **LiveTrack RNNoise** on the microphone or vocal track.
   Open the editor and check for **v1.0.0** in the footer. Keep one copy of
   each format in the scan path to avoid loading an older build.
4. Make a short private recording with quiet speech, typing and a sustained note.
   Listen to the first word and the end of the note. For weak speech, keep
   MAX and compare Mix 100% with 97%. The extra dry signal also brings back some noise.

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
The 32 presets distributed with [v0.0.1](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v0.0.1)
remain available there for existing sessions. To revert, close the host,
restore the backed-up plug-in and project, and rescan.

## Parameters

The normal signal path runs in this order.

```
input → channel selection → [resample to 48 kHz]
      → RNNoise with Attenuation Limit → Mix with aligned input
      → [VAD gate] → [resample back] → channel output → Startup → output
```

The **Noise Suppression** panel contains Model, Mix, Attenuation Limit,
Channel Mode, Mono Source, Auto Level, Startup, On signal and Startup Level.
The **VAD Gate** panel controls
how the output level changes between vocal passages. With **Enabled**
off, all six gate controls are disabled, their settings are kept, and
the additional Lookahead latency is removed. With **Enabled** on, the gate is applied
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

**Apply** and **Re-arm** are editor actions. **Skin** is saved with the
instance. None of these adds an automation parameter. A double-click on
a slider resets just that control. In the editor's percentage fields,
typing `1` sets 1%. A host may display normalized automation values.

### A microphone on only one side

Choose **Mono → Auto L/R** when a stereo device carries one microphone
and one silent channel. Average uses half of each channel, so a single
mic loses 6.02 dB at the input to the model. Auto L/R uses the active
side at unity and returns to Average when both are present. Each side
stays active for 250 ms after the last sample whose magnitude exceeded
**Auto Level**. With no active side and the other input exactly zero,
even a first sample at or below that level passes at unity. Such a
sample does not start the 250 ms timer.
During initial digital silence on both channels, restoring a channel
choice takes effect immediately. Once either input carries a signal,
mode and source changes use a 10 ms transition.

In a Windows VST3 check, the Auto L/R output matched a true mono
track sample for sample on both outputs in all 264 cases. We put
48 Korean speech mixtures and 18 test signals on the left and then
on the right, with **On signal** off and on. The unused side was
digitally silent.

**If Auto L+R stays lit with just one microphone**, try changing
**Auto Level** from −100 to −84 dB. A faint electrical signal may have
kept the unused input active. Try −72 or −60 dB only if necessary. Check
that the correct side still lights up during your quietest words. Allow
about 250 ms plus the 10 ms transition for old activity to expire.
This control sets a per-channel peak threshold in dBFS, without adding
gain or muting quiet samples. It is visible only on a stereo input
with **Mono → Auto L/R**.

In a Windows VST3 check, the unused input carried synthetic electrical
noise peaking at −90 dBFS. Relative to selecting the connected side,
the mean output level over active speech was −6.010 dB with the default
detector and −0.001 dB at −84 dB. The test used 24 quiet Korean
development utterances without typing, 48 kHz, 512-sample blocks,
MAX, 100% Mix and Soft. Larger thresholds need a separate check of
soft onsets. See the [measurements and limitations](docs/USER_GUIDE.ko.md#auto-level로-빈-채널의-잡음-구분하기).

Choose **Left only** or **Right only** if the connection is fixed, the
other input is noisy, or the two inputs have opposite polarity. The
selection affects the signal sent to the model and the dry portion of
Mix. Bypass preserves the original channels. The input label describes
the host bus, independent of the mode selected in the editor.

### Reading the input status

The right side of **Noise Suppression** shows the host channel count.
**Auto L**, **Auto R** and **Auto L+R** report recent channel activity
in Mono with Auto L/R. L+R means both sides contribute equally after the
transition. Very faint samples can pass below the detection threshold
without lighting an indicator. Activity alone cannot confirm speech or
noise suppression.

- **Waiting for signal** means On signal is armed. **Waiting > -84 dB**
  shows the selected peak threshold when using a numeric level.
  **Startup mute** and
  **Fading in** show the opening stages. The display samples the latest
  processed block ten times a second, so brief stages may pass between updates.
- **Startup pending** means the current stream still uses the previous
  settings. **Apply** uses your choices on the next nonempty block.
  **Re-arm** repeats the same opening after it finishes. **Queued** means
  the button is waiting for an audio block. These actions leave the
  running model, gate history and reported delay intact.
  Use them before speaking. Soft and Quiet mute the output again.
  Applying Off cancels the opening, including a wait for signal.
- **Bypass (dry)** sends the original inputs. **Mix 0%** removes the
  model's contribution while routing and the gate can still affect output.
  Both skip the opening envelope.

### Starting from silence

With **Soft**, the output stays silent for the full reported latency,
including any active lookahead, then fades in for 1 ms. **Quiet** holds
silence for another 100 ms and fades in for 20 ms. At 48 kHz with
default latency, full gain returns after 31 ms or 150 ms respectively.
Quiet discards the first part of immediate speech. **Off** preserves
the original processed onset. All three have the same reported latency.

If the host restores Lookahead or switches the VAD Gate during the
initial mute, the opening follows the new delay. For example, enabling
100 ms of Lookahead early in a 48 kHz Quiet start moves the fade from
130–150 ms to 230–250 ms. When the delay decreases, the plug-in keeps
any previously rendered audio covered until it drains or the original
mute ends. After the fade starts, changing delay does not restart it.

Some hosts feed digital silence to the plug-in before opening the
microphone. With **On signal** turned off, that silence can use up the
whole fade. Turn it on to wait for input. In stereo either channel
can start the timer. In Mono only the selected or folded input counts.

**Startup Level** appears next to Soft or Quiet when On signal is enabled.
**Any** starts the timer on the first nonzero sample. If a tiny click or
background hiss starts it too soon, try **−84 dB**. With a peak level of
−90 dBFS, for example, the timer will wait. **−72 dB** and **−66 dB**
require successively larger peaks. The comparison is strict and uses
either polarity. An input that never crosses the selected level stays
muted. Try Any if very soft speech fails to open the output.

The model still receives the full input while the output is muted.
This one-time trigger is separate from the VAD gate and Auto L/R activity.
It cannot distinguish a loud startup click from the first word.

**Presets restored after startup.** A host may send silence while
restoring a project. You can still change Startup, On signal and Startup
Level until the selected input first meets the start condition. With
On signal off, time already spent processing silence counts toward the
mute and fade. Turning it on during digital silence makes the timer
wait for input. Once triggered, the current opening continues until you
press **Apply** or the host resets processing. If the first faint noise
has already triggered Any, choose a level, then press **Apply** before
the next sound you want to protect.

When a VST3 host disables processing with
`setProcessing(false)`, the next stream starts with fresh input detection,
silent model history, empty delay queues and the saved gate and Mix settings.
This also applies with Startup Off. Resetting uses state prepared ahead of
time and does not reload the model.

Some hosts keep processing during transport stops. Pauses between words
and gate openings do not restart the fade. Press **Re-arm** once before
opening the microphone, or reset audio for a fresh stream. The click
is local to the editor and is not saved or automated. It cannot undo
audio already sent. Bypass and Mix 0% skip startup and disable the button.
Before preparation, after
release, at unsupported rates or with an inconsistent channel count,
the processor outputs silence unless Bypass is explicitly on. The
plug-in cannot mute a route that is already live before it loads.

If any active channel fails to initialize the selected LiveTrack model,
the output stays silent, including at Mix 0%. An amber notice in the footer
identifies the problem. Restart audio to retry, or explicitly select
**Original** if it is available. The processor checks all active channels
after preparation and discards queued sound before processing resumes.
Explicit Bypass still passes the input. If the engine itself fails to
initialize, neither model can process audio.

Older sessions retain their saved controls. Missing settings load as
Stereo, Average, Auto Level −100 dB, Soft, On signal off and Startup Level
Any. An absent or unknown skin selects DirectPipe. To match a build
from before Startup was introduced, set Startup to Off before the next
audio preparation. Use builds with the same controls for matched
candidate comparisons.

**Windows x64 VST3 check.** At 48 kHz we rendered 147 inputs with
and without 14,777 leading zero samples. After that much silence,
Quiet alone had already finished in every case. With On signal enabled,
Soft returned exact zeros for the first 1,440 samples after the first
input signal. Quiet returned zeros for the first 6,240. Both outputs
matched Startup Off sample for sample once the respective fade ended.
These are offline plug-in measurements. A DAW's monitoring path and an
audio interface's direct output are outside that test.

The [VST3 host test](tests/vst3_restart/main.cpp) also changes Lookahead
and VAD Gate during startup, with and without a silent pre-roll. It checks
the muted samples against zero and the signal after the fade against the
same automation with Startup Off. One case shortens the delay in the
middle of a 48 kHz frame with 350 samples still buffered.

The same test compares 48 delayed preset restores to having the
settings in place from the start. In a larger Windows check with
44.1, 48 and 96 kHz input, all 288 late On signal changes and all
720 late routing changes matched the corresponding reference exactly.
On the previous Windows VST3 at `247912d`, 288 and 336 cases respectively
produced differences. These tests use deliberate parameter changes.
They cannot identify the source of a particular sound in a live setup.

An offline Windows VST3 test at 48 kHz used **Mono Auto L/R, MAX 100%**
and **On signal**. Each of 48 Korean speech clips had four starts and
seven types of leading audio. With a **−90 dBFS peak** before a keypress
or click, **Any** started Quiet early. The median level in the first
100 ms of the delayed output was −34.4 dBFS for keys and −49.5 dBFS
for clicks. **−84 dB** kept this window at digital zero in all 48 cases
per device. It also muted the first 100 ms if speech started immediately.
With **Soft** and the same leading noise, the largest extra delay in
triggering on speech alone was 3.31 ms. The largest loss in the first
100 ms was 0.109 dB compared with starting Soft at the first speech
sample. These measurements cover the test clips and the VST3 path only.

You can [check startup locally](tools/compare_startup.py) at 48 kHz.
Use the [comparison tool dependencies](docs/WERMAN_COMPARISON.ko.md#내-파일로-비교하는-방법)
and your own trusted VST3. The test runs without audio playback.

```powershell
python tools/compare_startup.py --livetrack "C:\Audio\LiveTrack RNNoise.vst3" --out "build/startup-01.json"
```

The tool tests an immediate input and an input after about 308 ms of
zeros. It compares single-sided **Mono → Auto L/R** and identical stereo
inputs against a mono bus. It also checks the dry delay and explicit
Bypass. A `silent` cell means all samples in that window are zero.
`off` disables only the startup fade. All five rows use the trained
model. See the [Korean guide](docs/USER_GUIDE.ko.md#시작-구간을-직접-검사하려면)
to repeat the test with a mono WAV file.

To keep the **actual lead-in** to a sound, mark its time from the
beginning of the unprocessed mono file. For example, if the key lands
350 ms into the recording, run the following on a build with Startup Level.

```powershell
python tools/compare_startup.py --livetrack "C:\Audio\LiveTrack RNNoise.vst3" --input "C:\Audio\start.wav" --event-ms 350 --out "build/startup-event-01.json"
```

The extra table uses the original input up to the marker and up to
500 ms after it, padding short clips with zeros. It adds 14 mono renders
(70 total, or 157 with both checks below). The `factory` row uses a fresh
instance with no parameter writes. Compare the peak in the first 30 ms
of processing (`Start 0-30`) with the first 30 ms after the marker
(`Event 0-30`). The second window can include earlier sounds. A peak
there alone cannot establish that Bypass was active. The next two
columns show peak and RMS over the following 100 ms. The last column
times the first output above −84 dBFS from the marker. Audibility depends on
your listening setup. Use a short, unprocessed
clip. The JSON includes neither the input filename nor the audio.

In a 48 kHz Windows VST3 check, the first 30 ms of processing were
silent in all 1,152 V1 factory runs. With 308 ms of silence before
typing, output exceeded −84 dBFS within 30 ms of the marked keystroke
in 46 of 48 cases. Soft with On signal and Any reduced that count to
zero. A −90 dBFS pre-roll still triggered Any in all 48. With the
threshold set to −84 dB, the count fell to zero again. This checks
opening time, not whether the later keystroke is audible.
[See the keyed and mouse-click results](docs/USER_GUIDE.ko.md#실제-vst3에서-확인한-시작-구간).

For a build that includes Startup Level, add `--check-levels` and
choose a fresh `--out` path. This adds 60 renders to the 56 standard
checks. The extra checks use synthetic front-end noise at peak levels of
−90, −78 and −69 dBFS even if a WAV file is supplied.

For a build with Auto Level, `--check-auto` adds 27 renders with secondary
input peaks at −90, −78 and −65 dBFS. It checks the dry level, both
processed channels against true mono, and a transition with the channels
swapped. Combine both options for 143 renders in total.

```powershell
python tools/compare_startup.py --livetrack "C:\Audio\LiveTrack RNNoise.vst3" --check-levels --check-auto --out "build/startup-auto-01.json"
```

### Typing while speaking

Start with **MAX and 100% Mix** to give the model its full range and
keep unprocessed keystrokes out of the dry path. MAX removes the cap on
per-band attenuation. The model still chooses how much sound to pass in
each band. A click that coincides with a consonant can remain audible.

Try a short recording of ordinary speech, a quieter phrase and a pause,
with the same keyboard in all three. If consonants, soft syllables or
sung tails weaken, leave MAX selected and compare **97% Mix**. This
blends 3% aligned input with 97% processed audio by amplitude. It
does not imply that only 3% of the noise survives.

To compare brief hits, [measure the same phrases at three device levels](docs/WERMAN_COMPARISON.ko.md#같은-목소리에서-타건-세기만-바꾸려면).
The [local tool](tools/compare_strength.py) keeps the speech fixed and
tests full, half and quarter keyboard or mouse amplitude. It reports
5 ms residual levels alongside estimates of voice loss. It saves
aggregate measurements and plug-in settings without audio or event times.

If you have only a clean voice recording, the [voice-only
check](tools/compare_phrases.py) marks soft starts and endings for review.
It compares MAX at 100% and 97% with a third pass at 100% with the gate
off. The tool writes a numeric report by default. Add `--audio` for a
local player that switches files at the same position. Keep that folder
private. See the [instructions](docs/WERMAN_COMPARISON.ko.md#목소리-파일-하나로-첫소리와-말끝을-확인하려면)
and the [measurements and limitations](docs/MODEL_COMPARISON.ko.md#첫소리와-말끝을-따로-확인한-결과)
in Korean.

The gate stays open while it detects speech and for at least 200 ms after the
last voice detection. **Closed Level** helps in longer pauses. Raising
**Threshold** may cut quiet words. For sustained singing, compare the
same note with the gate off and on before adjusting Grace Period or
Release. The [local gate test](tools/compare_gate.py) compares soft
onsets with a keystroke or click at six delays after speech. It accepts
separate voice and device recordings and writes numbers only.

**Typing privacy.** [Research on recorded keyboard
sounds](https://arxiv.org/abs/2308.01074) has demonstrated key
inference in specific experimental conditions. Quieter strokes can
still carry timing and acoustic cues. Our audio measurements do not
measure the chance of recovering typed text. For sensitive entry,
mute the microphone in the sending app first and check any parallel
recording, monitor or streaming routes. Bypass passes unprocessed
audio. The denoiser processes audio without monitoring keyboard input.

### Gate floor (difference from the original)

The werman v1.22 comparison build mutes closed blocks. Both internal
models in LiveTrack use the same adjustable **Closed Level** (−20 dB by
default). Smoothing helps preserve sung tails and room sound. Even
−60 dB can leave an audible signal. Use a separate mute for silence.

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

## Comparing local recordings

Run the commands from the [source ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip) or a checkout. The [comparison tools](tools/) require a local plug-in and reference audio. Use the path to your own extracted VST3 bundle in the commands below.

For a direct test of the two MAX settings, use the [voice comparison
tool](tools/compare_voice.py) with time-aligned mono 48 kHz inputs and a
new output folder. Install the dependencies in the [comparison guide](docs/WERMAN_COMPARISON.ko.md#내-파일로-비교하는-방법).

```powershell
python tools/compare_voice.py --livetrack "LiveTrack RNNoise.vst3" --voice ../voice.wav --noise ../keys.wav --out build/my-comparison --audio
```

Open `build/my-comparison/listen.html` to compare both settings without seeing their names.
Switch between speech alone and speech with noise at the same playback
position. Add `--werman PATH` for a separate werman VST3 or
`--candidate PATH` for another LiveTrack build at both Mix values.
Omit `--audio` to save only the JSON measurements. Audio exports include
the unprocessed speech. Keep private recordings local.
For a 44.1 kHz source, add `--voice-source-rate 44100`.
Use the recording rate before resampling. The input files must still be at
48 kHz. The [band results](docs/WERMAN_COMPARISON.ko.md#어느-주파수에서-목소리가-약해지는지-확인하려면)
help check for loss of high frequencies even when the overall
signal-to-noise ratio improves. A 16 kHz source cannot test the upper
two bands.

To separate level changes from changes in spectral shape, use
[`compare_timbre.py`](tools/compare_timbre.py) with the original voice sample rate.
Its optional `--polarity` check reverses only the noise stem and repeats the
render. See the [measurement guide](docs/TIMBRE.ko.md) for the input levels,
band limits and interpretation. The tool writes a JSON report only.

To check rapid typing or double clicks, use
[`compare_repeats.py`](tools/compare_repeats.py). It places the same final
hit at the same point in speech, then adds earlier hits at two spacings.
Inspect both the peak response and the next 200 ms of speech. The
[guide](docs/REPEATS.ko.md) explains why this test alone cannot establish
whether someone can infer what was typed.

If typing becomes more noticeable when you stop speaking, add
`--after-speech` to that command. It compares one isolated hit with a
five-hit sequence at 50, 150, 250, 450 and 650 ms after a speech cut.
Use `--background-dbfs -60` to repeat the test with fixed synthetic
background noise. The [pause results](docs/REPEATS.ko.md#말을-멈춘-뒤의-타건과-클릭)
show why the largest residual and the number of completely silent outputs
can favor different settings.

For multiple takes, [compare a CSV of recording pairs](docs/WERMAN_COMPARISON.ko.md#여러-문장과-마이크를-함께-비교하려면).
Group microphones by sentence to give each sentence equal weight.
The offline report lets you swap settings, inspect frequency bands and
check how many sentences support each estimate. It saves aggregate
results and plug-in settings without input paths or audio.

The Original entry selects the stock Xiph model inside this plug-in.
The trained model uses 1,536 inputs to the output layers and adjusts gain
history for changes in band energy. Original uses 384 inputs and stores
the preceding gains directly. The werman comparison loads a separate VST3.
Add `--controls` to the [comparison command](docs/WERMAN_COMPARISON.ko.md#내-파일로-비교하는-방법)
to test both LiveTrack models with the factory attenuation limit and
with MAX. This keeps Mix and all gate parameters fixed. When the
loaded build already starts at MAX these two limits coincide.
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

## Building

Start from the [v1.0.0 source archive](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip) or check out the matching tag.
Use CMake 3.22 or newer, Git, and compilers for C99 and C++17. A first
configure needs network access to fetch JUCE 7.0.12 and RNNoise v0.2.
`CMakeLists.txt` supplies the plug-in version, editor version and ZIP
filenames. Release notes and download links are maintained separately.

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

On Windows and Linux x64 with AVX, V1 also groups the weights of six
sparse GRU matrices once when the embedded model loads. Instances of
the same module share about 3.49 MiB of extra storage for the current
weights. If preparation fails, the original kernels still work. In the
Windows comparison, the output was bit-identical. Offline processing
was faster, while some timed blocks under load took longer. See the
[latency and CPU tests](docs/WERMAN_COMPARISON.ko.md#v1의-gru-가중치-읽기-최적화).

V1 also groups the coefficients of the two input convolutions into
blocks of 32 outputs at model load. This uses another 0.66 MiB per
module on the same x64 systems. The plug-in keeps the existing kernel
available if the allocation fails. The arithmetic order stays the same.
In the [Windows VST3 measurements](docs/WERMAN_COMPARISON.ko.md#v1의-합성곱-가중치-읽기-최적화),
all four timed workloads used fewer CPU cycles. The 128-sample mono
case had more blocks that took longer than one buffer period.

The same x64 build also evaluates 16 pitch lags at once using baseline
SSE2. Each lag visits samples in order. The remaining lags use the
upstream function. The 960-point analysis and synthesis FFT uses four
SSE2 lanes on these builds. It retains the original twiddle factors
and arithmetic order. The weights, mix and reported latency stay the same.
See the [VST3 timing comparison](docs/WERMAN_COMPARISON.ko.md#960점-fft-최적화와-vst3-직접-측정).

**Empty inputs.** During preparation V1 verifies that one more frame of
digital silence leaves the model state unchanged and produces zero audio
and zero speech probability. If that check succeeds, the engine skips
repeated inference on a channel that has received only exact zeros.
The first nonzero frame uses normal processing. Later pauses preserve
the full history. This also leaves the gate, mix, startup envelope and
host timing active during the lead-in.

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

On headless Linux, prefix the last command with `xvfb-run -a`. The test interrupts
audio mid-frame, then restarts with only `setProcessing`, with reactivation,
or with a new processing setup. It checks all 72 combinations of restart
path, sample rate (44.1, 48 or 96 kHz), mono/stereo, shared/separate buffers
and silent/active input. Silence must remain silent. Replaying the same input
must match a clean start sample for sample, including the initial mute.

The same host sends VST3 automation without opening an editor. It switches
to Original and back in six rate and bus combinations. Original must
produce different audio and the restored model must reproduce the factory
output exactly. This check assumes the V1 model is embedded.

In 24 additional runs, the host explicitly enables Bypass from the first
block, then disables it either during startup or after the fade. While
Bypass is on, the output must equal the input. From the first sample after
Bypass turns off, it must match a continuously active instance exactly.

For 48 more cases the host places very quiet opening samples after a
silent pre-roll and sends the signal to just one input. With Mono and
Auto L/R selected, both outputs must match a true mono track. These cases
also check Soft and Quiet with **On signal** off and on. The host verifies
silence during the startup mute and sample equality once the fade ends.
The host also tests 72 starts with low-level input before a louder
signal. This covers three thresholds, three rates, either active side,
both opening modes and in-place and separate output buffers.
For Auto Level, 18 combinations of rate, buffer layout and threshold
compare a fixed microphone with automatic selection in both directions,
check the previous threshold, and reverse a delayed microphone onset.
Audio sent through other paths before the host loads the VST3 is outside
this test.

### GitHub Actions

The [build workflow](.github/workflows/build.yml) runs on main, pull requests,
manual runs and version tags. It checks the offline tools and ZIP layout,
builds the platform formats, runs native tests on Linux and tests VST3
stop and restart on all three systems. The last job checks all three
packages together and computes `SHA256SUMS.txt`. Publishing requires a
version tag matching `CMakeLists.txt`.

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

The [V1 training record](STATUS.md#training) describes the run used for
the released model. The public repository includes its weights, the
plug-in and offline evaluation tools.

1. **Data preparation.** Source audio was converted to 48 kHz, 16-bit PCM.
   The V1 mix used about 70% speech and 30% singing by voiced time, with
   Korean speech and singing among the sources. The foreground pool
   included real keyboard recordings and synthetic typing and clicks.
2. **Feature extraction.** RNNoise's `dump_features` mixed clean signals
   with foreground and background noise at different signal-to-noise
   ratios and applied filtering, pauses and room impulse responses.
3. **Training.** The V1 training code fed `dense_out` and `vad_dense`
   from the concatenated outputs of conv2, gru1, gru2 and gru3 (1,536
   inputs). Stock RNNoise v0.2 uses only gru3 (384 inputs).
   The build patches the fetched RNNoise sources
   to support both sizes. The withdrawn builds `46b2879` and `eda85a8`
   fell back to Original. Commit `581f207` fixed the loader. The current
   processor probes the selected model and mutes processing if it
   cannot prepare the required channels.
4. **Export and embedding.** CMake embeds
   `models/livetrack_rnnoise_model.bin` into each binary. See the
   [model guide](models/README.md) for the export format, compatibility
   requirements and verification steps.

The [final comparison](docs/V1_FINAL_QA.ko.md) covers speech, overlapping
typing, clicks, sustained notes, vibrato and high harmonics. V1 retained
the existing weights. Listening preference and live broadcast performance
require separate checks.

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

## Roadmap

### Released in v1.0.0

- LiveTrack RNNoise and Original in one plug-in, per-band attenuation
  limits, a separate VAD gate and reported latency at 8–192 kHz.
- Mono and stereo routing, automatic single-input selection, Soft and
  Quiet startup, On signal, manual re-arming and three editor skins.
- Separate install files, source and documentation. One factory program
  shared by VST2 and VST3. See [project status](STATUS.md) for verification.

### Experiment notes

The [single-teacher and multi-teacher comparison](docs/V1_FINAL_QA.ko.md#왜-바꾸지-않았나)
included asymmetric penalties for voice loss and residual noise. The
selected student missed all five improvement targets. The V1 epoch 28
weights remain the default. The RNNoise-Ex feature experiment was dropped.

For live use, check the first quiet syllable after typing, sustained notes
and the final signal after compression in a private recording. Specialized
models and adaptive per-band limits are research ideas outside this release.

---

Created by LiveTrack

## License

LiveTrack RNNoise is licensed under the **GNU General Public License v3.0** —
see [LICENSE](LICENSE).

RNNoise is BSD 3-Clause; JUCE is used under its GPLv3 option; the
parameter scheme follows werman/noise-suppression-for-voice (GPL-3.0).
Full notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

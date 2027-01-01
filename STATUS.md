# Project status

Updated 2027-01-02 KST · [한국어 사용 설명서](docs/USER_GUIDE.ko.md) · [기술 문서](docs/BUILD_AND_RELEASE.ko.md)

## v1.0.0

[Download the platform ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0) · [SHA256SUMS.txt](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt) · [Source and manuals](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip) · [Installation](README.md#installation)

This release separates the host-ready products from the source tree.
Windows has three folders, `VST2`, `VST3` and `EXE`. Linux uses `Standalone`
for the application. The Apple silicon package also has `AU`.
VST2 and VST3 share one factory program, **Default**. An optional
[Default.vstpreset](https://raw.githubusercontent.com/LiveTrack-X/LiveTrack-RNNoise/v1.0.0/Presets/Default.vstpreset) restores the factory state in compatible VST3 hosts.
The source archive also contains this file. Existing projects keep their own settings.

### Compatibility with v0.0.1

The V1 epoch 28 model, Original weights, processor code and plug-in IDs
are unchanged. [Windows x64 checks](docs/BUILD_AND_RELEASE.ko.md#버전-간-호환성-검사)
compared the v1.0.0 Release build with the downloaded v0.0.1 build.

| Check | Result |
|---|---|
| VST3 signal and delay | 189 input and block-size combinations matched sample for sample, including startup. Default latency remains 1,440 samples at 48 kHz. |
| VST2 and VST3 | The single program, 17 default values, output and delay matched at 44.1, 48 and 96 kHz. Both formats restored a state saved with the earlier build of the same format. |
| Presets | The 32 older VST3 presets matched across three sample rates. The new Default file restored the initial settings. |
| Host checks | Both formats passed pluginval levels 5 and 10 without GUI tests. The Steinberg validator reported no failed tests and one duplicate compatibility metadata warning. |

The speech, singing and keyboard comparisons below concern the V1 model
selection process. This packaging update makes no new audio-quality claim.
Windows files are unsigned and the macOS build is not notarized.
Check your own routing and latency before broadcasting.

### Public download verification

On January 2, 2027 KST we downloaded all three platform ZIPs and
[SHA256SUMS.txt](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt) from
[GitHub Releases](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0). Each ZIP matched the checksum list,
GitHub's asset digest and the ZIP produced by [the tag build](https://github.com/LiveTrack-X/LiveTrack-RNNoise/actions/runs/53185831567)
at [68c51bc](https://github.com/LiveTrack-X/LiveTrack-RNNoise/commit/68c51bc25ae721b31b9d1f5d7ba940a34c6af29d). All ten native modules
contain the same V1 weights. Each platform passed VST3 stop and restart
in CI. The Windows binaries report 1.0.0 in their file and product versions.

| Platform | Binaries | ZIP SHA-256 |
|---|---:|---|
| [Windows x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-windows.zip) | 3 | `1088d2bbbf4774c72f37d87cf6bf30e122bfc389183a362bfa6d1a7e33af12ff` |
| [macOS Apple silicon](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-macos.zip) | 4 | `1629e34c8ea81aff8599fb6727ac2556876789099548e68a8f6be2c43331e972` |
| [Linux x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-linux.zip) | 3 | `b5ff36a4da182cfb42e496296e667cf9fc4e24d8f898b114e3660356f2efcc22` |

Both GitHub source archives matched all 89 tracked files at the tag.
The source ZIP also passed a clean Windows build, 13 native tests, the
VST3 restart test and local ZIP creation. No compiled plug-ins or
standalone executables ship in those source archives.

The [compatibility checks](#compatibility-with-v001) were repeated with
the downloaded Windows plug-ins. Testing used an offline host, without
opening the microphone or installing the binaries. The macOS and Linux
results cover automated builds, VST3 restart tests and archive checks.

## V1 · v0.0.1

**[v0.0.1](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v0.0.1)** was published on January 1, 2027.
The [release build](https://github.com/LiveTrack-X/LiveTrack-RNNoise/actions/runs/53139525532)
used [commit `e6b703f`](https://github.com/LiveTrack-X/LiveTrack-RNNoise/commit/e6b703f8916a936ec6cf65c76cf5a336f5fce3d7).
A withdrawn build at `46b2879` also displayed 0.0.1. Use the
[original checksums](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v0.0.1/SHA256SUMS.txt)
to identify that earlier release. The table below records the checks
on v0.0.1 at publication.

| What was checked | Result for the published files |
|---|---|
| Windows x64, macOS Apple silicon, Linux x64 | All three builds and VST3 stop/restart tests passed. Each public ZIP matched its tagged build. All ten binaries contain the same V1 weights. Each ZIP includes 32 VST3 presets. |
| Windows VST2 and VST3 | Both passed pluginval levels 5 and 10 with GUI checks excluded. The Steinberg VST3 validator had zero failures. A duplicate compatibility metadata warning remains. |
| Windows VST3 outputs | Startup and output matched the V1 reference in 189 input and buffer combinations. The 32 presets matched at three sample rates. Speech and vocal metrics matched in 324 repeat checks, including reused material. |
| Live use | At 48 kHz the default plug-in delay is 1,440 samples (30 ms). The tests exclude the device and broadcast chain. Long sessions, real dropouts and listening preferences still need checks in the intended setup. |

For the [pre-release timing test](docs/V1_FINAL_QA.ko.md#처리-시간-측정),
no processing call alone exceeded its buffer period in 81,000 calls.
Including scheduling delays, 65 calls finished late. Check the complete
broadcast path with a private recording. The Windows files are unsigned
and the Apple silicon build is not notarized.

### Model decision

The [final V1 comparison](docs/V1_FINAL_QA.ko.md) covered five runs of
2,048 updates each, including matched single-teacher and multi-teacher
training with asymmetric penalties. The selected single-teacher model at
step 32 missed all five improvement targets. **The release keeps the V1
epoch 28 weights**. Only LiveTrack RNNoise and Original are selectable.

In 48 quiet Korean utterances mixed with mechanical typing, V1 made
466 character errors versus 539 for werman v1.22 defaults (2,172 reference
characters). V1 left 1.19 dB more typing. In a separate click condition,
V1 left 7.37 dB less click noise. These tests used one recognizer and
a limited set of recordings. The [earlier wireless keyboard tests](docs/WERMAN_COMPARISON.ko.md)
used different material.

### Starting settings

New instances start at **Attenuation Limit MAX, Mix 100% and
Gate Attack 3 ms**. If your voice sounds weak, leave MAX in place
and try Mix 97%. The model weights and the ranges of existing controls are unchanged.
Saved values take precedence. The default favors less keyboard and mouse
bleed during speech. A closed gate still passes some signal. Mute the
sending app before entering sensitive text.

### Related projects

[DirectPipe](https://github.com/LiveTrack-X/DirectPipe) hosts the effects chain.
[DPWIM](https://github.com/LiveTrack-X/DPWIM) adds app or desktop sound on
Windows. DirectPipe's default Auto chain excludes DPWIM. Add it manually
after LiveTrack RNNoise only if you want to include app or desktop audio.
See the [setup guide](docs/USER_GUIDE.ko.md#directpipe와-dpwim-함께-쓰기) for bundled
and separate plug-ins. The other projects are optional. DirectPipe can bundle
a different version of LiveTrack RNNoise from the one installed in a system
VST3 folder. Check the version in the editor before comparing them.

### Editor colours

The footer offers DirectPipe, DPWIM and the original LiveTrack palette.
DirectPipe is the default for new instances and states without a known skin.
The per-instance colour choice is part of the saved plug-in state. There
is no new automation parameter. Changing it preserves the running engine.
The footer yields to preparation errors.

### Input channels and the first sound

- Leave **Stereo** selected for separate left and right signals. For a
  single mic on a stereo bus, choose **Mono → Auto L/R**. One active
  channel enters the model at unity. Two active channels are averaged.
  **Auto Level** determines which inputs count as active. It defaults to
  −100 dBFS, including with states saved before this control was added.
  Try −84 dBFS if noise on the unused input causes persistent Auto L+R.
  −72 and −60 dBFS are available for stronger noise. If the microphone
  stays on one side, you can select that side directly.
- The editor shows Auto L/R activity, the opening envelope and startup
  changes waiting for **Apply**. **Re-arm** repeats the current opening
  on a running stream. Both actions preserve the model and gate history.
  Bypass and zero Mix skip the envelope and disable these actions.
  **Auto Level** follows **Startup Level** in the host parameter list.
- **Soft** starts with silence for the reported latency, then fades in
  over 1 ms. **Quiet** holds silence for another 100 ms and fades in over
  20 ms. At 48 kHz and default settings the fade ends after 31 ms or
  150 ms. Quiet can cut an immediate first word.
- Lookahead and VAD Gate changes during the startup mute move its end
  to follow the new processing delay. Reducing delay also accounts for
  already rendered output. A running fade stays active without restarting.
- A preset received while both physical channels are still digitally
  silent sets the routing immediately. After either input becomes active,
  routing changes use the existing ramp. Startup, On signal and Startup
  Level can change before the first qualifying input. With the timer
  running from host start, any preceding silence counts toward the fade.
- Enable **On signal** when a host sends zero samples before opening the
  input. At **Any**, the first nonzero routed sample starts the timer
  once. Optional thresholds of −84, −72 and −66 dBFS require the absolute
  sample value to exceed the selected level. A signal that stays below
  this level remains muted. Preparation or an explicit host reset arms
  it again. Stopping transport may leave the stream running.
- The processor clears queued audio when a host stops VST3 processing. An unsuccessful
  initialization of the selected LiveTrack model mutes processing and
  shows a warning. Explicit Bypass passes the input. A host's parallel
  dry path or an interface's direct monitor remains outside this control.

## Development checks before release

The following development results predate the [v0.0.1 public ZIP checks](docs/V1_FINAL_QA.ko.md#공개-파일-재검증).
For the new layout, see [v1.0.0](#v100).

### Startup and channel routing

The [Windows checks](README.md#starting-from-silence) use real plug-in
binaries in an offline host. The [VST3 regression test](tests/vst3_restart/main.cpp)
covers 72 restarts, six model switches and returns, 48 one-sided starts,
24 bypass transitions, 48 changes to startup latency, a mid-frame
delay reduction, 48 preset restores during digital silence and 72 starts
with a low-level signal before the louder input. The Auto Level check
adds 18 combinations of rate, buffer layout and detection level. Each
compares the two sides with a fixed input, includes a lower threshold
as a control and repeats a late microphone onset with swapped inputs.
In a separate 48 kHz Windows VST3 check, 48 development utterances ×
four scenes × seven pre-rolls × ten renders gave 13,440 renders,
including controls. With a −90 dBFS peak before a keypress or mouse click,
Quiet with On signal at −84 dB kept the first 100 ms of the delayed
event silent for all 48 inputs per device. Quiet also suppressed speech
that began immediately. [Test conditions and trade-offs](docs/USER_GUIDE.ko.md#시작-순간-잡음이-들릴-때)
are documented in the Korean guide.

With the previous Windows VST3 at `2b62bfe`, changing
Lookahead by 100 ms during the first 117 ms of a Quiet start produced
early output in all 84 delay increases and late opening in all 84
decreases. Repeating these same deliberately selected cases at 44.1,
48 and 96 kHz produced zero early or late openings on the revised build.
The cases included gate toggles with Lookahead already set. They do
not measure how often a host issues such a change. Live monitoring in
the intended audio setup still needs a listening check.

Separate Windows comparisons checked timing against the same preset
loaded before processing. At `247912d`, restoring On signal after empty
input affected 288 of 288 tests. Delayed channel changes affected 336
of 720. With the revised controls, the outputs matched exactly in all
1,008 cases at 44.1, 48 and 96 kHz.

In the Windows Auto Level comparison against `c8a36bf`, the 848 cases
with automatic selection disabled matched all 56,219,880 samples.
With automated source changes including Auto L/R, the switch to a
symmetric gain ramp affected 106 of the 848 cases. The other cases
matched. Two separate sets of 424 stereo tests with mirrored inputs
matched sample for sample on this build, including during transitions.

A separate 2,448-render Windows VST3 comparison used 48 Korean
development utterances in three scenes and simulated electrical noise
on the unused input. Swapping sides preserved every sample in 1,152
pairs of renders. With a −90 dBFS peak on the unused channel, moving
Auto Level to −84 dB brought the mean output level of 24 quiet speech
clips within 0.002 dB of fixed-side selection. With a −65 dBFS noise
peak and the highest threshold, three of the 24 clips had more onset
frames with over 6 dB of speech attenuation. The Korean guide describes
the [measurement and fixed-side alternative](docs/USER_GUIDE.ko.md#auto-level로-빈-채널의-잡음-구분하기).

At preparation the engine checks whether an additional frame of zeros
changes the model state or yields any audio or speech probability. Only
a stable state may skip inference on a channel still receiving exact
zeros. A nonzero input or an in-stream model switch ends that shortcut.
Across 13 sample rates, 1,560 engine checks matched 93,744,720 samples
from the previous implementation. The Orbit 11 candidate changes its
internal state during silence and followed the normal path throughout.

### MAX defaults and voice quality

These comparisons predate the Startup control. The [later Soft startup
comparison](docs/WERMAN_COMPARISON.ko.md#시작-무음을-적용한-v1과-비교) repeated the
wireless keyboard test. At the old 30 dB and 95% Mix setting, that run gave
208 errors on 1,050 characters, compared with 212 in the earlier test.

The Windows x64 VST3 at MAX and 100% Mix scored 4.449 dB on 24 quiet
Korean sentences overlapping recorded typing. The previous 30 dB, 95%
setting scored 3.555 dB, and MAX with 97% Mix scored 4.357 dB. Switching
from 100% to 97% recovered 0.16 dB of the estimated speech component and
8.03 dB of typing in this set. A separate wireless keyboard test produced
different levels. See [the two tests](docs/DEFAULTS.ko.md).

For that wireless keyboard test, a local Korean recognizer made 266
character errors at 100% and 237 at 97% on 1,050 reference characters.
Before Soft startup, the 30 dB, 95% setting had 212 errors and werman had 295.
The 100% comparison against werman was inconclusive at the sentence
level. The same 24 quiet utterances without typing had 42 errors at
either MAX setting. These are development clips and one decoder.
[Counts and limitations](docs/WERMAN_COMPARISON.ko.md#작은-한국어-말에서-들리는-자음과-말끝)

The local [voice comparison](tools/compare_voice.py) adds a clean pass,
paired voice-loss estimates and optional blind listening for each MAX
setting. The Windows run verified five conditions, ten pairs and twelve
WAV files with two additional plug-in binaries. The offline player was
checked in muted Chromium across nine viewport widths.

In the [werman comparison](docs/WERMAN_COMPARISON.ko.md) the difference
with quiet typing was inconclusive. V1 averaged 4.19 dB higher on 12 noisy
singing scenes and 0.44 dB lower on 14 noisy speech scenes. At 100% Mix,
8 of 28 quiet word starts lost more than 6 dB with typing. This dropped
to 7 at 97% Mix. These are signal tests. They cannot establish subjective
voice quality or guarantee privacy.

The earlier MAX build passed five native tests. In the Windows host, its VST3
bundle and single file agreed at 15 rate and block combinations. Twelve
saved state and preset cases were checked. Restoring 30 dB with 95% Mix
reproduced all 144 speech buffers and 170 full evaluation metrics from
the earlier V1 comparison. The model file remains unchanged.

The [5 ms overlap check](docs/WERMAN_COMPARISON.ko.md#소리가-큰-타건과-클릭을-따로-보면)
compares three device levels while holding the voice fixed. On 24 quiet
Korean sentences, the average within-sentence 90th percentile of the
residual device estimate was 1.95 dB higher for V1 than for werman for
typing, and 3.49 dB lower for clicks. Reducing Mix to 97% increased
those estimates by 0.86 dB and 8.43 dB relative to V1 defaults.
The test estimates acoustic leakage. It cannot guarantee typing privacy.

### Previous V1 settings and compatibility

The previous V1 setting was 95% Mix, 30 dB and 3 ms. The archived
build at `581f207` used 100%, 15 dB and 5 ms. The following measurements
compare those two settings, before the change to MAX.

The Windows VST3 comparison covered 35 combinations, including 10
full evaluations. On 24 Korean sentences mixed with recorded typing,
overlap SNR rose from 9.02 to 9.89 dB for regular speech and from
0.89 to 3.56 dB for quiet speech. On 40 additional sentences with
room noise, typing and clicks, mean active-speech SNR rose from
12.72 to 13.09 dB. Three of 30 broader scenes had lower SNR, with
a largest drop of about 0.03 dB. See the
[method, trade-offs and measurements](docs/DEFAULTS.ko.md).

### Previous comparison with werman v1.22

The earlier V1 defaults (95% Mix and 30 dB) and werman's startup
settings on Windows produced nearly the same
overlap SNR on regular speech with typing (9.89 dB each). With quiet
speech and typing werman scored 4.57 dB and V1 scored 3.56 dB. For
regular speech with mouse clicks the scores were 13.00 and 13.44 dB.
For 12 noisy singing scenes they were 8.32 and 12.58 dB. The
[detailed comparison](docs/WERMAN_COMPARISON.ko.md) includes uncertainty,
limitations, matched controls, and an offline comparison tool.

### CPU and compatibility

The x64 kernels in `fddcca1` group convolution coefficients in
blocks of 32. The [CPU comparison](docs/WERMAN_COMPARISON.ko.md)
separates output equality from elapsed time and overruns under load.

The V1 embedded weights are unchanged. Supported x64 builds
prepare a read-only layout for the sparse GRU matrices during processor
construction. The new Windows VST3 matched the MAX build in 126 direct
comparisons and 624 timed pairs. Paired median processing time for
8 seconds of input fell 3.87–7.65% in the offline test. Some high-load
128-sample blocks took longer, and concurrent use of the same file
can change the timing results. See the [controls and measurements](docs/WERMAN_COMPARISON.ko.md#v1의-gru-가중치-읽기-최적화).
The Windows AVX build passed 13 native tests. The reference build passed
two. These tests used the v0.0.1 development build.

On one Windows Ryzen 7 5800X, median offline processing time fell
21–28% for mono and 26–32% for different left and right signals. Two
identical channels took 58–61% less time than before. The VST3 output
matched the previous arithmetic in the CPU optimization tests, including
a one-sample difference between channels. Real-time scheduling and other
processors still need independent checks.

Build `c215eb5` added stereo inference with separate
histories and vectorized coarse pitch search. On the same PC at 48 kHz,
the Windows VST3 built from `c215eb5` used 19.2% less time for different
stereo channels, 5.8% less for mono and 6.2% less for identical channels.
Some processing blocks still exceeded their time budget under load.
The two builds produced matching samples in all 1,632 timed
comparisons, plus 180 stereo checks. See the [timing method and
limitations](docs/WERMAN_COMPARISON.ko.md#v1-스테레오-추론과-음높이-검색).

In that test under concurrent training, the 48 kHz stereo engine exceeded the time
of a 128-sample block on 13 of 60,240 calls, down from 34. At 64
samples the count rose from 54 to 59 of 120,460. At 96 kHz, some block
sizes also had more overruns. Offline timing includes scheduling delays.
We have no device dropout count from a live DAW for this build.

A subsequent x64 update vectorizes the 960-point FFT. With the same
weights and settings at 48 kHz and 128 samples, median paired time in
the VST3 process call fell 20.15% for different stereo signals, 15.64%
for identical signals and 15.25% for mono, relative to `c215eb5`.
The two builds produced identical output in all 216 timed pairs.
The measurement covers offline VST3 callbacks under load. See the
[method and limitations](docs/WERMAN_COMPARISON.ko.md#960점-fft-최적화와-vst3-직접-측정).

The local Windows build passed the linear, FFT, engine, stereo and editor tests.
GCC on Linux also passed the FFT, linear, engine and stereo tests with
AddressSanitizer and UndefinedBehaviorSanitizer.
The build without AVX passed the engine and stereo tests.
pluginval at strictness 5 passed 19 checks each for VST2 and VST3,
including the editor, and 16 non-GUI checks for the single VST3.
The engine initializes Mix and the gate from the first rendered
frame. Previously the gain could start low even with the gate off.
At 48 kHz with Mix at 0% and the gate off, the delay-compensated output
now matches the input from the first sample. This intentionally changes
startup audio for some presets. The new VST3 restored four sets of
values through both state and preset data. The bundle and single file
matched in 15 sample-rate, channel and block-size combinations.
These are offline checks. Live monitoring in the intended host still
needs a listening check.

## Data

The [V1 training sources and credits](README.md#training-datasets) cover
speech, singing, room responses, background noise and keyboard and mouse
transients. The original audio stays out of the repository and the release
packages. Personal recordings were excluded from training and model selection.

The historical AI Hub collection covered KsponSpeech (123), 다화자 가창
(465), the validation split of 다음색 가이드보컬 (473) and the studio-2
portion of 자유대화 스튜디오 (109). The original run omitted the guide vocal
training source and studio-1 source. Common Voice Korean and non-commercial
singing corpora were excluded. 출처: AI 허브 (aihub.or.kr)

## Training

- **Pilot run complete** (public data only): speech/singing mix with
  loudness normalisation (per-clip RMS, segment-wise for long singing
  takes), RIR reverberation, foreground transient noise raised to
  25 % of sequences (keyboard/click ≈ 12.5 %). 16,000 feature
  sequences, 14 epochs, best validation loss 0.0831 (epoch 13;
  per-condition validation: male/female talk, male/female singing).
  A/B smoke samples vs. Original (fixed 10-segment set: male/female
  talk, male/female singing, keyboard+talk, click+talk, soft female
  long tone, female vibrato, breathy male singing+keyboard, female
  belt+fan noise) showed larger changes on singing than on speech.
  The pilot model stayed out of the release.
- **V1 training finished on 2026-12-25.** The [original training record](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v0.0.1/STATUS.md#training)
  reports 48,000 feature sequences from a 61.5 h clean pool. By voiced
  time, speech accounted for 69.9% and singing for 30.1%. Female and
  male labels covered 26.6% and 24.9% of voiced time respectively. The
  remaining speech had no gender label. Sources include Xiph
  speech, KsponSpeech, 자유대화 스튜디오, Zeroth-Korean, FLEURS ko,
  LJSpeech for speech and 다화자 가창, 가이드보컬, VocalSet, Choral
  Singing Dataset and PJS (singing). Backgrounds included Xiph
  recordings, synthetic noise and DEMAND. Foreground noise appeared
  in 25% of sequences. Keyboard and click sounds accounted for about
  15% of all sequences. Batch size was 64. The run allowed 80 epochs
  with early stopping after eight epochs without improvement on mean
  validation loss across six conditions (male/female talk, singing
  and Korean singing). It stopped at epoch 36. Validation loss fell
  from 0.124 at epoch 1 to 0.0881 at the selected epoch 28.
  The [embedded model](models/README.md) is 5,682,880 bytes.
- **A/B vs. Original** (fixed 10-segment smoke set, 30 s each,
  background noise at 5 dB SNR unless noted; pause-frame RMS /
  active-frame SI-SDR): singing improves sharply (female singing
  SI-SDR 0.8 → 16.0 dB, male singing 8.4 → 15.1 dB, soft female long
  tone −26.2 → 17.4 dB, female vibrato −15.8 → 13.5 dB); talk is
  roughly neutral (overall SNR male 9.67 → 9.53 dB, female
  12.98 → 12.63 dB); keyboard pause RMS −51.6 → −58.2 dBFS and
  click pause RMS −52.6 → −56.3 dBFS with talk SI-SDR maintained.
  These measurements do not establish listener preference.
- The RNNoise-Ex feature extension performed worse in development and
  was dropped. The final teacher experiments used the V1 model as their
  starting point. See the [five training conditions](docs/V1_FINAL_QA.ko.md#어떤-후보를-비교했나).

### Model experiments

At the same MAX settings, the Hush 15 weights improved quiet Korean
speech SNR by 0.49 dB with typing and 0.66 dB with clicks on the
24-sentence set. On separate wireless keyboard recordings they caused
more voice dropouts. The Orbit 11 VST3 improved the lower vocal bands
during simultaneous singing and device noise. It lost more vocal detail
at 8–16 kHz despite stronger suppression. These are development results.
The [matched weights and band tests](docs/MODEL_COMPARISON.ko.md#max에서-모델만-교체했을-때)
include actual plug-in checks, controls and limitations. Neither trial
has replaced the V1 weights.

The embedded file remains the v1 model from epoch 28. A separate v2
run used 96,000 feature sequences. It resumed from the saved weights
at epoch 12 with a fresh AdamW state. Early stopping ended the run at
epoch 49. Its lowest mean loss on the six general validation
conditions was 0.09567, compared with 0.08813 for v1.

The follow-up runs mixed typing, clicks and quiet vocal examples with the
original task. A separate Windows x64 VST3 test build used epoch 9 of the
voice-preservation run and a distinct plug-in ID. It passed the engine and
editor tests. The bundle and single-file module passed 16 non-GUI pluginval
checks at strictness 5. This model was used only for local comparisons.

Three 12-epoch follow-up runs from the best v2 weights (480 updates per epoch,
half typing/click/quiet-vocal examples and half original task) have
finished. By the shared selection score (general 50 %, simultaneous
device noise 35 %, voice preservation 15 %, lower is better) the
voice-preservation run peaked at epoch 9 (0.948), the plain-loss run
at epoch 6 (0.953), and the simultaneous-event-weighted run at epoch 8
(0.957). All three candidates were exported and tested with the same
speech, device-noise and singing inputs.

The 12-epoch fine-tune from v1 regressed after its first epoch. After
480 updates, an eager replay matched the accelerated run's weights,
mean loss and validation scores. Its highest-ranked checkpoint was
at update 150. A separate overlap-weighted
run starting from v1 also selected update 150. Its **Keys 150** Windows
VST3 test build uses a distinct plug-in ID. The engine and editor tests
and 16 non-GUI pluginval checks passed for both the bundle and the
single-file module. Both rendered the same samples as the verified
Keys 150 model. A gain-only follow-up completed 1,440 updates with the
convolution, recurrent layers and voice activity detector frozen.

The gains in simultaneous typing and clicks were small and varied
with voice level and model. The embedded model remains v1.
See the [model comparison and verification](docs/MODEL_COMPARISON.ko.md)
for the measurements and the checks against the archived v0.0.3 binary.

## Plug-in

- The plug-in embeds the retrained LiveTrack RNNoise model and offers
  Original for comparison. The model selector changes the active model
  in the same plug-in. [Details of the two models](docs/MODEL_COMPARISON.ko.md).
- Audio runs through channel selection, optional conversion to 48 kHz,
  RNNoise with the selected attenuation limit, Mix, optional VAD gate,
  conversion to the host rate, channel output and startup gain.
- Turning off VAD Gate disables Threshold, Grace Period, Lookahead,
  Closed Level, Attack and Release. This also removes the latency added by
  Lookahead. With the gate on, Closed Level defaults to −20 dB. A closed
  gate can still pass sound. [Controls and tuning](docs/USER_GUIDE.ko.md).
- Supported host rates range from 8 to 192 kHz. The processor reports
  30 ms plus resampling delay and any active Lookahead. Microphone,
  interface and host buffering add further latency.
- Verified locally on Linux: CMake configure + VST3/Standalone build,
  engine tests pass (44.1/48/96 kHz latency & alignment, gate on/off
  incl. gate-off purity and latency, attenuation limit, resampling).
- The retrained model is embedded from
  `models/livetrack_rnnoise_model.bin` at build time
  (see [models/README.md](models/README.md)).

## Earlier builds and next checks

- The single-teacher and multi-teacher comparisons are complete. The
  asymmetric penalties were part of those training runs. Harmonic and
  temporal penalties, a band-adaptive floor and specialized model menu
  entries are outside V1. The plug-in continues to use one attenuation
  limit across the 32 bands.
- For a live rehearsal, check soft Korean consonants, a sustained note,
  repeated typing after speech and the following word. Include any
  compressor or limiter used on the output. The
  [listening checklist](docs/V1_FINAL_QA.ko.md#처리-시간-측정) explains
  the conditions behind the 48 kHz, 256-sample starting suggestion.

### Development history

- Commit `581f207` fixed loading the embedded LiveTrack model. The
  engine and editor tests cover model creation, and the engine test
  checks that the embedded model produces different output from Original.
- The original editor redesign included that fix. Windows x64 Release builds
  of VST2, VST3 and Standalone succeeded. The engine and editor tests
  passed. pluginval v1.0.4 passed both plug-in formats at strictness 5,
  including editor, state and automation tests. The standalone window
  was checked at 125% display scaling. See the
  [Korean user guide](docs/USER_GUIDE.ko.md) for controls and tuning.
- [CI for that redesign](https://github.com/LiveTrack-X/LiveTrack-RNNoise/actions/runs/51902861467)
  passed on Windows, Ubuntu and macOS. The later `6287d36` change set
  the host program name to `Default` after the Steinberg program scan
  failed on an empty name. The published VST3 passed that check.

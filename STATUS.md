# Project status

Last updated: 2027-01-01

## V1 · v0.0.1

The [V1 release](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v0.0.1)
retains the original LiveTrack V1 weights. The same version number
appeared on a withdrawn build at `46b2879`. Use the archive hashes in
`SHA256SUMS.txt` on the release page to identify the current packages.

The [final V1 comparison](docs/V1_FINAL_QA.ko.md) retained the existing
weights after five 2,048-step runs. The selected student fell short of
all five improvement targets. Revision `6287d36` names the default program
for hosts. The original scan failed on the empty program name. The
corrected Windows x64 VST3 passed the standalone Steinberg validator and
matched the earlier offline audio results. Live routing, on-air monitoring
and human listening preferences still need separate evaluation.

New instances start at **Attenuation Limit MAX, Mix 100% and
Gate Attack 3 ms**. If your voice sounds weak, leave MAX in place
and try Mix 97%. The model weights and the ranges of existing controls are unchanged.
Saved values take precedence. The default favors less keyboard and mouse
bleed during speech. A closed gate still passes some signal. Mute the
sending app before entering sensitive text.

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
- The editor reads one lock-free snapshot of the last block. It shows
  Auto L/R activity, the opening envelope and changes waiting for an
  audio restart. Bypass and zero Mix take priority. The indicator adds
  no host parameter, audio buffer or delay. Auto Level is a separate
  parameter appended after Startup Level.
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

The Windows x64 VST3 at MAX and 100% Mix scored 4.449 dB on 24 quiet
Korean sentences overlapping recorded typing. The previous 30 dB, 95%
setting scored 3.555 dB, and MAX with 97% Mix scored 4.357 dB. Switching
from 100% to 97% recovered 0.16 dB of the estimated speech component and
8.03 dB of typing in this set. A separate wireless keyboard test produced
different levels. See [the two tests](docs/DEFAULTS.ko.md).

For that wireless keyboard test, a local Korean recognizer made 266
character errors at 100% and 237 at 97% on 1,050 reference characters.
The earlier 30 dB, 95% setting had 212 errors and werman had 295.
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
two. The plug-in remains at v0.0.1.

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
The latest engine initializes Mix and the gate from the first rendered
frame. Previously the gain could start low even with the gate off.
At 48 kHz with Mix at 0% and the gate off, the delay-compensated output
now matches the input from the first sample. This intentionally changes
startup audio for some presets. The new VST3 restored four sets of
values through both state and preset data. The bundle and single file
matched in 15 sample-rate, channel and block-size combinations.
These are offline checks. Live monitoring in the intended host still
needs a listening check.

## Data

- **Public datasets**: acquisition complete on the training machine,
  89.6 GB / 69 files (xiph tts_speech + background/foreground/
  contrib/synthetic noise + measured RIRs, VocalSet, Zeroth-Korean,
  FLEURS ko, keyboard/click transients), plus a second public batch
  (LJSpeech, Choral Singing Dataset, PJS, FSD50K keyboard subset,
  DEMAND). Common Voice ko is blocked behind an account/consent step
  and is not included. Non-commercial (NC) singing corpora are
  excluded from product training. See the dataset table in
  [README.md](README.md#training-datasets).
- **AI Hub datasets** (다화자 가창 465, 다음색 가이드보컬 473,
  KsponSpeech 123, 자유대화 스튜디오 109 — 출처: AI 허브,
  aihub.or.kr): 26 of 28 files downloaded. Complete: KsponSpeech,
  다화자 가창 (all genres). The two remaining files (가이드보컬
  training source, 자유대화 스튜디오 studio-1 source) are very large
  and were **dropped for this training run** after the training
  machine's disk filled during download; the completed sets already
  cover Korean singing (465 + 가이드보컬 validation split) and
  Korean studio speech (자유대화 studio-2), so re-downloading them is
  optional for a later run, not a blocker. Original AI Hub audio is
  never redistributed; only derived model weights ship.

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
  belt+fan noise) show large singing improvements and roughly neutral
  talk; full metrics will be published with the main model. The pilot
  model is not shipped.
- **Main training started 2026-12-25 ~17:05 KST** on a local GPU:
  48,000 feature sequences from a 61.5 h clean pool assembled to
  speech 69.9 % / singing 30.1 % by **effective voiced time**
  (silence excluded; known-gender voiced time female 26.6 % /
  male 24.9 %, remainder gender-unlabelled speech). Sources: xiph
  speech, KsponSpeech, 자유대화 스튜디오, Zeroth-Korean, FLEURS ko,
  LJSpeech (speech); 다화자 가창, 가이드보컬, VocalSet, Choral
  Singing Dataset, PJS (singing). Noise: xiph background/contrib/
  synthetic + DEMAND; foreground 25 % of sequences, of which
  keyboard/click 15 % (FSD50K real keyboard + synthesised
  keyboard/click). Batch 64, up to 80 epochs (60,000 updates),
  early stopping (patience 8) on mean validation loss across six
  conditions (male/female talk, male/female singing, Korean
  male/female singing). **Finished**: early stopping at epoch 36,
  best epoch 28, validation loss 0.0881 (epoch 1: 0.124). Quantised
  weights exported (`dump_rnnoise_weights.py --quantize`) and the
  5.5 MB blob (`models/livetrack_rnnoise_model.bin`, SHA256
  `9d473417…b51a`) is embedded; Linux VST3/Standalone rebuild and
  engine tests pass with the model enabled.
- **A/B vs. Original** (fixed 10-segment smoke set, 30 s each,
  background noise at 5 dB SNR unless noted; pause-frame RMS /
  active-frame SI-SDR): singing improves sharply (female singing
  SI-SDR 0.8 → 16.0 dB, male singing 8.4 → 15.1 dB, soft female long
  tone −26.2 → 17.4 dB, female vibrato −15.8 → 13.5 dB); talk is
  roughly neutral (overall SNR male 9.67 → 9.53 dB, female
  12.98 → 12.63 dB); keyboard pause RMS −51.6 → −58.2 dBFS and
  click pause RMS −52.6 → −56.3 dBFS with talk SI-SDR maintained.
  These measurements do not establish listener preference.
- Later experiments (see README roadmap): loss-function γ tuning.
  RNNoise-Ex feature extension was evaluated, performed worse, and
  has been dropped.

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

Follow-up runs mix typing, clicks and quiet vocal examples with the
original training task. A separate Windows x64 VST3 test build uses
epoch 9 of the voice-preservation run. It has its own plug-in ID and
can load alongside V1. The engine and editor tests
passed. Both the bundle and single-file module passed 16 non-GUI
pluginval checks at strictness 5. This test model remains local while
speech, singing and simultaneous device noise are evaluated.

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

## Releases and next work

- Commit `581f207` fixed loading the embedded LiveTrack model. The
  engine and editor tests cover model creation, and the engine test
  checks that the embedded model produces different output from Original.
- The original editor redesign included that fix. Windows x64 Release builds
  of VST2, VST3 and Standalone succeeded. The engine and editor tests
  passed. pluginval v1.0.4 passed both plug-in formats at strictness 5,
  including editor, state and automation tests. The standalone window
  was checked at 125% display scaling. See the
  [Korean user guide](docs/USER_GUIDE.ko.md) for controls and tuning.
- [Continuous integration for the editor redesign](https://github.com/LiveTrack-X/LiveTrack-RNNoise/actions/runs/51902861467)
  passed on Windows, Ubuntu and macOS. Current development continues
  on `main`.
- The V1 comparison is complete. No student model was selected for
  deployment. Listening in the intended host remains a separate check.

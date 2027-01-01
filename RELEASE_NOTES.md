**LiveTrack RNNoise V1 · v0.0.1**은 방송 말소리와 노래의 배경 소음을 줄이는 플러그인입니다. 한국어 말소리와 노래를 함께 학습한 기존 V1 모델을 기본으로 사용합니다. 별도 모델 다운로드는 필요하지 않습니다.

[한국어 사용 설명서](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v0.0.1/docs/USER_GUIDE.ko.md) · [음질 비교와 검증 결과](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v0.0.1/docs/V1_FINAL_QA.ko.md) · [English manual](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v0.0.1/README.md#installation)

## 다운로드와 설치

| 환경 / Platform | 파일 / Download | 형식 / Formats |
|---|---|---|
| Windows x64 | [Windows ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v0.0.1/LiveTrackRNNoise-v0.0.1-windows.zip) | VST3, VST2, Standalone |
| macOS Apple silicon | [macOS ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v0.0.1/LiveTrackRNNoise-v0.0.1-macos.zip) | VST3, AU, VST2, Standalone |
| Linux x64 | [Linux ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v0.0.1/LiveTrackRNNoise-v0.0.1-linux.zip) | VST3, VST2, Standalone |

1. 운영체제에 맞는 ZIP을 내려받습니다. 이전에 철회한 빌드도 같은 버전 번호를 썼으므로 [SHA256SUMS.txt](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v0.0.1/SHA256SUMS.txt)와 파일 해시를 비교하세요.
2. 방송 앱과 호스트를 닫고 기존 설정과 플러그인을 백업합니다. 압축을 풀어 **LiveTrack RNNoise.vst3 폴더 전체**를 [플러그인 경로](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v0.0.1/README.md#installation)에 복사하세요. Windows에서는 `C:\Program Files\Common Files\VST3\`를 사용합니다.
3. 기존 번들을 검색 경로 밖으로 옮긴 뒤 호스트에서 플러그인을 다시 검색합니다. 마이크 트랙에 추가하고 송출 전 비공개 녹음으로 확인하세요. Windows 파일은 코드 서명이 없고 macOS 파일은 공증을 받지 않았습니다.

## 방송용 기본값

- **LiveTrack RNNoise · MAX · Mix 100% · Attack 3 ms**로 시작합니다. 음성 감지 임계값은 60%, 유지 시간은 200 ms입니다. 48 kHz의 기본 플러그인 지연은 30 ms이며 오디오 장치와 호스트의 지연은 별도입니다.
- 소리가 한쪽에만 들어오면 **Mono → Auto L/R**을 선택합니다. 좌우가 다른 신호라면 **Stereo**를 유지합니다.
- 시작 잡음을 줄이는 **Soft**는 처리 지연만큼 무음으로 시작해 1 ms 동안 소리를 키웁니다. **Quiet**은 100 ms를 더 기다리므로 바로 말하면 첫 음절이 잘릴 수 있습니다.
- 작은 말이 약해지면 MAX를 유지하고 **Mix 97%**와 비교하세요. 원음 3%가 섞여 타건과 클릭도 일부 돌아옵니다. `Presets`에 있는 VST3 프리셋 32개는 전체 설정을 불러옵니다. 먼저 현재 설정을 저장하세요.
- **Original**은 RNNoise v0.2의 기본 가중치입니다. 새로 평가한 단일·다중 교사 모델은 포함하지 않았습니다. 기존 프로젝트는 저장된 설정을 사용합니다.

타건이 남을 수 있습니다. **민감한 내용을 입력하기 전에는 송출 앱에서 마이크를 음소거하세요.** Bypass는 처리 전 소리를 통과시킵니다.

## English

V1 uses the existing LiveTrack speech and singing model by default. Select **Original** for the built-in RNNoise v0.2 weights. No separate model download is needed.

- Choose the ZIP for your platform above. A withdrawn build used the same version number. Compare the archive with **SHA256SUMS.txt** before replacing an older copy. Windows files are unsigned and the Apple silicon build is not notarized.
- Close the host, back up the old plug-in and project settings, then copy the complete **LiveTrack RNNoise.vst3** bundle to the [host folder](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v0.0.1/README.md#installation). Keep one copy in the scan path and rescan. The ZIP includes the manual, screenshots, notices and 32 optional VST3 presets. Presets recall the full state.
- Start with **MAX, Mix 100%, Attack 3 ms**. Default plug-in latency is **30 ms at 48 kHz**, before device and host buffers. For weak speech, compare Mix 97% with 100%. More typing and clicks can return with the dry signal.
- Keep **Stereo** for separate channels or choose **Mono → Auto L/R** for one active microphone. **Soft** starts muted for the reported latency, then fades in over 1 ms. Check the first word and vocal tails in a private recording before going live.
- Some keystrokes may remain audible. Mute the microphone in the sending app before typing sensitive information. Bypass passes the unprocessed input.

[Source and build instructions](https://github.com/LiveTrack-X/LiveTrack-RNNoise/tree/v0.0.1) · [Model and training credits](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v0.0.1/README.md#training-datasets) · [Third-party notices](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v0.0.1/THIRD_PARTY_NOTICES.md)

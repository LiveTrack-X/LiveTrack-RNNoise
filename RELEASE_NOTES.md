**운영체제에 맞는 ZIP 하나만 받으세요.** VST2와 VST3 모두 기본 프로그램 **Default** 하나로 시작합니다. v0.0.1과 같은 V1 모델과 기본 소리를 유지했습니다.

| 다운로드 / Download | 필요한 폴더 / Choose one |
|---|---|
| **[Windows x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-windows.zip)** | `VST2` · `VST3` · `EXE` |
| [macOS Apple silicon](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-macos.zip) | `VST2` · `VST3` · `AU` · `Standalone` |
| [Linux x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-linux.zip) | `VST2` · `VST3` · `Standalone` |

### Windows에서 설치하기

- **VST3 호스트**에서 쓰려면 `VST3` 안의 **LiveTrack RNNoise.vst3 폴더 전체**를 `C:\Program Files\Common Files\VST3\`에 복사하고 호스트에서 다시 검색하세요.
- **VST2 호스트**에서는 `VST2`의 DLL을 해당 호스트의 VST2 검색 폴더에 복사하세요.
- **단독 실행**은 `EXE` 안의 `LiveTrack RNNoise.exe`를 엽니다.

기존 프로젝트는 같은 형식으로 교체하고 설정을 백업하세요. 처음에는 **MAX · Mix 100% · Attack 3 ms**로 사용합니다. 48 kHz에서 플러그인 지연은 **30 ms**입니다. 소리가 약해지면 MAX를 유지하고 Mix 97%를 비교하세요. 타건과 클릭이 일부 돌아올 수 있습니다. 민감한 내용을 입력할 때는 송출 앱에서 마이크를 음소거하세요.

[한국어 설명서와 설치 경로](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v1.0.0/docs/USER_GUIDE.ko.md#설치와-첫-실행) · [이전 설정 호환성](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/main/docs/BUILD_AND_RELEASE.ko.md#버전-간-호환성-검사) · [DirectPipe와 DPWIM](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v1.0.0/docs/USER_GUIDE.ko.md#directpipe와-dpwim-함께-쓰기)

DirectPipe와 DPWIM은 선택 사항입니다. **DirectPipe의 Auto 기본 구성에는 DPWIM이 없습니다.** Windows에서 앱 소리까지 섞을 때만 마이크 효과 뒤에 직접 추가하세요.

### Installation

Download one ZIP above and check [SHA256SUMS.txt](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt). Close the host, back up the previous plug-in and settings, and copy the **entire** `LiveTrack RNNoise.vst3` bundle from `VST3/` to the [scan folder](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v1.0.0/README.md#installation). Keep the same format for existing projects. For a host-free test, open `EXE/` on Windows or `Standalone/` on macOS and Linux. The Windows files are unsigned and the Apple silicon build is not notarized.

The V1 model, Original model and **Default** program are built in. No extra presets or model downloads are needed. Older VST3 presets can still be imported. Start at MAX and Mix 100%. Mute the microphone in the sending app before typing sensitive information.

### 직접 빌드할 때만 / For developers

[소스와 문서 ZIP / Source code and manuals](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip) · [Build instructions](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v1.0.0/README.md#building) · [기술 문서](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v1.0.0/docs/BUILD_AND_RELEASE.ko.md) · [Credits](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/v1.0.0/README.md#training-datasets)

**LiveTrack RNNoise**는 방송 마이크와 보컬 트랙의 배경 소음을 실시간으로 줄입니다.

운영체제에 맞는 **ZIP 하나만** 받아 압축을 푸세요. 모델과 기본 설정이 포함되어 있습니다.

| 다운로드 / Download | 포함된 형식 / Formats |
|---|---|
| **[Windows x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-windows.zip)** | VST3 · VST2 · EXE |
| [macOS Apple silicon](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-macos.zip) | VST3 · VST2 · AU · Standalone |
| [Linux x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-linux.zip) | VST3 · VST2 · Standalone |

### Windows에서 시작하기

- **VST3**를 지원하면 `VST3` 안의 **LiveTrack RNNoise.vst3 폴더 전체**를 `C:\Program Files\Common Files\VST3\`에 복사한 뒤 플러그인을 다시 검색하세요.
- **VST2**를 사용하면 `VST2` 안의 `LiveTrack RNNoise.dll`을 앱의 VST2 검색 폴더에 복사하세요.
- **바로 실행**하려면 `EXE` 안의 `LiveTrack RNNoise.exe`를 여세요.

업데이트 전에는 설정을 백업하고 기존 프로젝트에서 쓰던 플러그인 형식을 유지하세요.

[한국어 사용 설명서 · 운영체제별 설치 경로](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/main/docs/USER_GUIDE.ko.md#설치와-첫-실행)

### Quick start

Download one ZIP for your system. Both models are included. Copy the **entire** `LiveTrack RNNoise.vst3` folder to your [plug-in folder](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/main/README.md#installation) and rescan. To run without a host, open `EXE` on Windows or `Standalone` on macOS and Linux.

[설치 파일 확인 / SHA-256](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt)

<details>
<summary>응용 개발용 파일과 연동 방법 / Developer resources</summary>

- [v1.0.0 소스 ZIP · 가중치와 호환 패치 포함](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip) · [V1 가중치만 받기 (.bin)](https://raw.githubusercontent.com/LiveTrack-X/LiveTrack-RNNoise/v1.0.0/models/livetrack_rnnoise_model.bin)
- [앱 연동 및 빌드 방법](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/main/docs/BUILD_AND_RELEASE.ko.md#응용-프로그램에-v1-연동하기) · [C++ 예제](https://raw.githubusercontent.com/LiveTrack-X/LiveTrack-RNNoise/main/examples/v1_smoke.cpp) · [모델 사양과 SHA-256](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/main/models/README.md)
- V1을 앱에서 직접 실행하려면 소스 ZIP의 CMake 구성으로 `rnnoise`를 빌드하세요. 기본 RNNoise v0.2는 이 가중치를 불러올 수 없습니다.

</details>

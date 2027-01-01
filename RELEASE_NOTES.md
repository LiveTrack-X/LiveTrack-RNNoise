방송 마이크와 보컬 트랙의 배경 소음을 실시간으로 줄입니다.<br>
Real-time noise suppression for streaming microphones and vocal tracks.

**운영체제에 맞는 ZIP 하나만 받으세요. 모델과 기본 설정이 포함돼 있습니다.**<br>
**Download one ZIP for your system. Models and default settings are included.**

| 다운로드 / Download | 포함된 형식 / Formats |
|---|---|
| **[Windows x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-windows.zip)** | VST3 · VST2 · EXE |
| [macOS Apple silicon](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-macos.zip) | VST3 · VST2 · AU · Standalone |
| [Linux x64](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-linux.zip) | VST3 · VST2 · Standalone |

### Windows에서 시작하기 / Windows quick start

압축을 풀고 사용할 형식을 고르세요. 플러그인을 복사한 뒤에는 앱에서 다시 검색하세요.<br>
Extract the ZIP and choose a format. After copying a plug-in, rescan in your host.

| 형식 / Format | 설치 또는 실행 / Install or run |
|---|---|
| **VST3** | `VST3` 안의 **LiveTrack RNNoise.vst3 폴더 전체**를 `C:\Program Files\Common Files\VST3\`에 복사하세요.<br>Copy the **entire LiveTrack RNNoise.vst3 folder** from `VST3` to `C:\Program Files\Common Files\VST3\`. |
| **VST2** | `VST2\LiveTrack RNNoise.dll`을 앱의 VST2 검색 폴더에 복사하세요.<br>Copy `VST2\LiveTrack RNNoise.dll` to your host’s VST2 folder. |
| **EXE** | 단독으로 사용하려면 `EXE\LiveTrack RNNoise.exe`를 여세요.<br>Run `EXE\LiveTrack RNNoise.exe` to try it without a host. |

업데이트 전에는 설정을 백업하고 기존 프로젝트에서 쓰던 형식을 유지하세요.<br>
Before updating, back up your settings and keep the plug-in format your projects use.

[한국어 설명서 및 OS별 설치 경로](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/main/docs/USER_GUIDE.ko.md#설치와-첫-실행) · [Installation guide for all platforms](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/main/README.md#installation) · [설치 ZIP 검증 / Platform ZIP checksums](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt)

<details>
<summary>응용 개발용 ZIP / Developer ZIP</summary>

**[개발용 ZIP 다운로드 / Download developer ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-developer.zip)**

V1 가중치, RNNoise v0.2 소스와 호환 패치, CMake 구성, C++ 예제, 연동 설명서가 들어 있습니다. 압축을 풀고 `README.md`부터 확인하세요.

Includes V1 weights, RNNoise v0.2 source, the compatibility patch, CMake project, C++ example and integration guide. Extract the ZIP and start with `README.md`.

[연동 안내 / Integration guide](https://github.com/LiveTrack-X/LiveTrack-RNNoise/blob/main/developer/README.md)

Developer ZIP SHA-256<br>
`a5fc931afad0bea8ebc84a9da476f8da692793c2925333f4dd39df03f2fcfd40`

</details>

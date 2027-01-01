# LiveTrack RNNoise v1.0.0 빌드와 배포

[설치와 첫 실행](USER_GUIDE.ko.md#설치와-첫-실행) · [설치 파일](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0) · [빌드용 소스 ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip) · [오디오 검증](#버전-간-호환성-검사) · [모델 학습 기록](V1_FINAL_QA.ko.md)

**v1.0.0은 설치 파일 구성과 버전 표기를 변경했습니다.** v0.0.1에서 사용한 V1 28회차 모델, Original 모델, 오디오 처리 코드와 플러그인 식별자를 유지합니다. 설치하려면 운영체제 ZIP 하나를 받으면 됩니다. 직접 컴파일할 때는 태그의 소스 ZIP을 사용하세요.

## 무엇을 받으면 되나요

| 목적 | 파일 | 내용 |
|---|---|---|
| Windows x64 | [LiveTrackRNNoise-v1.0.0-windows.zip](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-windows.zip) | `VST2`, `VST3`, `EXE` |
| macOS Apple silicon | [LiveTrackRNNoise-v1.0.0-macos.zip](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-macos.zip) | `VST2`, `VST3`, `AU`, `Standalone` |
| Linux x64 | [LiveTrackRNNoise-v1.0.0-linux.zip](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-linux.zip) | `VST2`, `VST3`, `Standalone` |
| 다운로드 확인 | [SHA256SUMS.txt](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt) | 위 세 ZIP의 SHA-256. 파일별 확인 명령은 [사용 설명서](USER_GUIDE.ko.md#운영체제에-맞는-파일-고르기)에 있습니다. |
| 직접 빌드하거나 문서를 오프라인으로 읽기 | [Source code (zip)](https://github.com/LiveTrack-X/LiveTrack-RNNoise/archive/refs/tags/v1.0.0.zip) | 태그의 소스, 모델, 라이선스, 테스트, 도구, README와 `docs/`. GitHub의 `tar.gz`도 같은 태그를 가리킵니다. |
| VST3 초기값 불러오기 | [Default.vstpreset](https://raw.githubusercontent.com/LiveTrack-X/LiveTrack-RNNoise/v1.0.0/Presets/Default.vstpreset) | 첫 실행과 같은 상태로 복원하는 선택 파일입니다. 소스 ZIP의 `Presets/`에도 있습니다. |

### 응용 개발용 ZIP

[LiveTrackRNNoise-v1.0.0-developer.zip](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/LiveTrackRNNoise-v1.0.0-developer.zip)은 앱에서 V1을 직접 실행할 때 쓰는 독립 패키지입니다. 압축을 풀고 [개발용 README](../developer/README.md)에 따라 CMake로 빌드하세요. V1 가중치와 RNNoise 원본 소스, 호환 패치, 예제가 모두 포함됩니다. 개발용 ZIP의 SHA-256은 [릴리스](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0)의 **응용 개발용 ZIP** 항목에서 확인하세요.

### Windows 설치 ZIP

```text
LiveTrackRNNoise-v1.0.0-windows.zip
├── VST2/
│   └── LiveTrack RNNoise.dll
├── VST3/
│   └── LiveTrack RNNoise.vst3/
│       └── Contents/
│           ├── Resources/
│           │   ├── LICENSES.txt
│           │   └── moduleinfo.json
│           └── x86_64-win/
│               └── LiveTrack RNNoise.vst3
└── EXE/
    └── LiveTrack RNNoise.exe
```

VST3 설치 단위는 바깥쪽 **LiveTrack RNNoise.vst3 폴더 전체**입니다. 내부의 같은 이름을 가진 모듈만 복사하면 버전과 호환성 정보가 빠집니다. VST2는 DLL 한 개를 호스트의 검색 경로에 복사합니다. EXE는 자체 오디오 입출력을 여는 프로그램입니다. 호스트를 쓰는 동안 EXE를 따로 실행할 필요가 없습니다.

세 OS 모두 GPL과 제3자 고지, 학습 데이터 출처를 `LICENSES.txt`에 함께 담습니다. Windows와 Linux는 위와 같이 VST3의 `Contents/Resources/`에 둡니다. macOS는 빌드 후 번들 내용을 유지하기 위해 `VST3/LICENSES.txt`로 함께 제공합니다. 재배포할 때는 [라이선스](../LICENSE)와 [제3자 고지](../THIRD_PARTY_NOTICES.md)를 확인하세요.

## 소스와 빌드 결과의 구분

| 위치 | 역할 |
|---|---|
| [CMakeLists.txt](../CMakeLists.txt) | 프로젝트 버전, JUCE와 RNNoise 버전, 플러그인 종류와 테스트 대상을 정합니다. |
| [Source/PluginProcessor.cpp](../Source/PluginProcessor.cpp) | 호스트 파라미터, 상태 저장과 복원, 채널 선택, 오디오 처리 호출을 담당합니다. |
| [Source/DenoiseEngine.cpp](../Source/DenoiseEngine.cpp) | 48 kHz 처리, 표본 주파수 변환, 모델 선택, 감쇠, 게이트와 처리 지연을 관리합니다. |
| [Source/PluginEditor.cpp](../Source/PluginEditor.cpp) | 편집기, 스킨, 지연과 시작 상태 표시, GitHub의 최신 버전 확인을 담당합니다. |
| [models/](../models/README.md) | 빌드 때 내장할 V1 가중치와 모델 설명입니다. Original은 RNNoise v0.2에 들어 있는 가중치를 사용합니다. |
| [cmake/](../cmake/) · [thirdparty/FST/](../thirdparty/FST/) | 의존성 패치, 모델 헤더 생성, 최적화 코드와 VST2 인터페이스 헤더입니다. |
| [tests/](../tests/) · [tools/](../tools/) | 오디오·편집기 회귀 검사, 오프라인 비교, 설치 ZIP 생성 및 검증을 담당합니다. |
| [Presets/](../Presets/) · [docs/](./) | 복원용 VST3 파일 한 개와 사용 설명서, 비교 결과, 화면 예시가 있습니다. |
| `build/` | 구성 후 생기는 의존성, 생성 헤더, 중간 파일, 테스트 실행 파일과 JUCE 결과물이 있습니다. |
| `dist/` | 패키징 도구가 검증을 통과한 운영체제 ZIP을 저장합니다. |

### 응용 프로그램에 V1 연동하기

- **플러그인을 불러오는 앱**에서는 [운영체제별 ZIP](#무엇을-받으면-되나요)의 VST3 등을 호스트에 연결합니다. 플러그인이 모델, 채널 처리, 리샘플링, Mix, 게이트와 시작 무음을 관리합니다. 지연 보상에는 호스트에 보고되는 값을 사용하세요.
- **앱에서 직접 추론**하려면 [응용 개발용 ZIP](#응용-개발용-zip)의 `LiveTrack::V1` 타깃을 연결하세요. [모델 정보와 해시](../models/README.md)

아래는 플러그인 전체 소스에서 `rnnoise` 타깃을 빌드하는 방법입니다. 개발용 ZIP을 사용한다면 [패키지 전용 빌드 명령](../developer/README.md)을 따르세요.

V1은 출력층에 네 층의 특징 1,536개를 입력합니다. 기본 RNNoise v0.2는 384개를 받아 V1 파일로 상태를 생성할 수 없습니다. 이 저장소의 [CMake 구성](../CMakeLists.txt)은 RNNoise v0.2를 내려받아 [호환 패치](../cmake/RnnoiseGainFloorPatch.cmake)를 적용합니다. 앱을 빌드할 때 이 구성의 `rnnoise` 정적 라이브러리를 사용하세요. 첫 구성에는 [빌드 도구와 네트워크](#직접-빌드하기)가 필요합니다.

#### Windows x64에서 로드와 처리 확인

v1.0.0 소스 ZIP을 푼 뒤 [C++ 예제 원본](https://raw.githubusercontent.com/LiveTrack-X/LiveTrack-RNNoise/main/examples/v1_smoke.cpp)을 최상위 `CMakeLists.txt` 옆에 `v1_smoke.cpp`로 저장하세요. 예제는 태그가 만들어진 후 추가되어 ZIP과 별도로 받습니다. Visual Studio 2022의 **Developer PowerShell**을 x64 대상으로 열고 그 폴더에서 실행합니다.

```powershell
$weights = 'models\livetrack_rnnoise_model.bin'
$sha = '9d47341704189318a191c23890e5dbc9dc955cc45c09894ebcc08203f2e9b51a'
if ((Get-FileHash $weights -Algorithm SHA256).Hash -ne $sha) { throw 'V1 model hash mismatch' }
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target rnnoise
cl /nologo /std:c++17 /EHsc /MD /O2 /Ibuild\_deps\rnnoise-src\include v1_smoke.cpp build\Release\rnnoise.lib /Fobuild\v1_smoke.obj /Febuild\v1_smoke.exe
.\build\v1_smoke.exe $weights
```

[예제 코드](../examples/v1_smoke.cpp)는 마이크나 재생 장치를 열지 않고 48 kHz 모노 합성 신호 100프레임을 V1과 Original에 각각 넣습니다. `PASS`는 두 상태를 생성했고 두 출력의 평균 절대 차이가 유한한 양수라는 뜻입니다. 음질이나 플러그인 전체의 출력 일치 여부는 별도 검사 대상입니다. 신뢰할 수 있는 가중치만 사용하고 로드 전에 해시를 확인하세요. 예제 자체는 파일 크기만 검사합니다.

#### 실시간 처리 시 주의사항

1. 오디오 콜백 밖에서 가중치를 읽고 `rnnoise_model_from_buffer()`를 호출합니다. 반환값과 `rnnoise_create(model)`의 성공 여부를 모두 확인하세요. `rnnoise_create(nullptr)`는 Original을 선택하므로 V1이 실패하면 오류를 처리하세요.
2. 독립된 입력 채널마다 상태를 하나씩 만들고 프레임 사이에 유지합니다. 48 kHz에서 채널당 480샘플(10 ms)을 모아 `rnnoise_process_frame()`에 전달하세요. 입력이 ±1 범위의 float이면 32,767을 곱하고, 출력은 같은 값으로 나눕니다. 반환값은 음성 확률이며 처리된 샘플은 출력 버퍼에 기록됩니다.
3. 종료할 때 모든 상태를 `rnnoise_destroy()`로 해제한 뒤 `rnnoise_model_free()`를 호출하고 마지막에 가중치 버퍼를 해제합니다.
4. 프레임 길이 10 ms와 완성된 플러그인의 기본 지연 30 ms는 다릅니다. 직접 연동하면 버퍼링, 샘플레이트 변환과 게이트 등을 앱에서 구성하고 전체 지연을 측정하세요. 구현은 [DenoiseEngine.cpp](../Source/DenoiseEngine.cpp)와 [PluginProcessor.cpp](../Source/PluginProcessor.cpp)를 참고하세요.

배포 전 [라이선스](../LICENSE), [외부 구성 요소 고지](../THIRD_PARTY_NOTICES.md), [학습 데이터 출처](../README.md#training-datasets)를 확인하세요.

### 직접 빌드하기

태그 `v1.0.0`의 소스 ZIP을 풀고 `CMakeLists.txt`가 있는 위치에서 시작합니다. CMake 3.22 이상, Git, C99와 C++17을 지원하는 컴파일러가 필요합니다. 첫 구성에서 JUCE 7.0.12와 RNNoise v0.2를 내려받으므로 네트워크가 필요합니다. Windows에서는 Visual Studio 2022의 C++ 데스크톱 개발 도구를 사용합니다. macOS와 Linux의 필수 패키지 및 명령은 [OS별 빌드 안내](../README.md#building)를 참고하세요.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DLIVETRACK_RNNOISE_BUILD_TESTS=ON
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
cmake -S tests/vst3_restart -B build/qa-restart
cmake --build build/qa-restart --config Release --parallel 2
ctest --test-dir build/qa-restart -C Release --output-on-failure
```

기본 구성에서는 VST2와 독립 실행 앱도 함께 빌드합니다. 개별 개발용 빌드에서 이 대상을 끄거나 모델 파일을 빼면 설치 ZIP 검사가 실패합니다. V1 모델 파일의 SHA-256은 `9d47341704189318a191c23890e5dbc9dc955cc45c09894ebcc08203f2e9b51a`입니다. [모델을 준비할 수 없을 때의 동작](../models/README.md#if-a-model-is-unavailable)을 참고하세요.

### 설치 ZIP 만들기

Python 3.9 이상에서 실행합니다. 패키징과 ZIP 검사에는 Python 표준 라이브러리만 사용합니다. 한 운영체제에서 실행하면 해당 운영체제의 ZIP 하나를 생성합니다.

```powershell
python -B tests/package_release_test.py
python -B tools/package_release.py --build-dir build --output-dir dist
```

[패키징 도구](../tools/package_release.py)는 `build/LiveTrackRNNoise_artefacts/Release/`를 먼저 확인합니다. 구성에 따라 `Release/`가 없으면 바로 위 폴더를 사용합니다. 빌드의 `VST/`는 설치 ZIP의 `VST2/`에, Windows의 `Standalone/`은 `EXE/`에 대응합니다. 지정한 제품과 번들 리소스만 가져오므로 중간 파일, 설명서, 모델 원본, 별도 프리셋은 설치 ZIP에 들어가지 않습니다. 임시 ZIP 검사를 통과한 뒤 출력 파일을 교체합니다.

같은 태그의 세 운영체제 ZIP을 한 폴더에 모으면 다음 명령으로 다시 검사할 수 있습니다. 하나만 확인할 때는 [파일별 SHA-256 확인](USER_GUIDE.ko.md#운영체제에-맞는-파일-고르기)을 사용하세요.

```powershell
python -B tools/verify_release.py dist
```

[검사 도구](../tools/verify_release.py)는 ZIP의 파일 목록과 CRC, 중복·누락 파일, 실행 권한, 라이선스, VST3 버전과 복원 파일의 클래스 ID, 총 10개 바이너리의 V1 가중치를 확인합니다. 이 검사는 ZIP 안의 코드를 실행하지 않습니다. 태그를 바꾸거나 다른 버전의 문서와 모델을 섞으면 비교 기준이 달라집니다. 직접 빌드하면 컴파일러와 빌드 시각에 따라 공식 파일과 다른 해시가 나올 수 있습니다.

## 버전 간 호환성 검사

비교 기준은 [v0.0.1의 공개 ZIP](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v0.0.1)과 v1.0.0의 Windows x64 Release 빌드입니다. 설치 경로 밖에 압축을 풀고 별도 테스트 호스트에서 실행했습니다. 비교용 오디오는 장치로 재생하지 않았습니다.

| 확인한 항목 | 조건과 결과 |
|---|---|
| 기본 설정 | VST2와 VST3에 **Default** 한 개가 표시됩니다. 17개 파라미터의 초기값과 `Default.vstpreset`의 값이 일치했습니다. |
| 이전 VST3와 신호 비교 | 3개 표본 주파수 × 3개 입력 종류 × 3개 채널 구성 × 7개 버퍼 조건으로 총 189건을 확인했습니다. 시작 무음, 보고 지연, 출력 샘플이 모두 같았습니다. |
| 보고 지연 | 44.1 kHz에서 1,478샘플, 48 kHz에서 1,440샘플, 96 kHz에서 3,104샘플입니다. 오디오 장치와 방송 앱의 버퍼는 별도입니다. |
| VST2와 VST3 | 44.1 kHz·64샘플, 48 kHz·257샘플, 96 kHz·512샘플에서 같은 합성 스테레오 신호를 처리했습니다. 두 형식의 기본 출력과 지연이 일치했고 이전 VST2에서 저장한 상태도 복원했습니다. |
| 기존 설정 | v0.0.1에 배포한 VST3 프리셋 32개를 세 표본 주파수에 적용한 96건에서 두 버전의 출력이 일치했습니다. 별도로 변경한 프로젝트 상태와 기본값 복원도 각각 세 주파수에서 검사했습니다. |
| 정지와 재시작 | [VST3 호스트 검사](../tests/vst3_restart/main.cpp)에서 재시작 72회, 모델 왕복 6회, Bypass 전환 24회, 한쪽 입력 48회를 통과했습니다. |
| 독립 검사 도구 | VST2와 VST3 모두 pluginval 레벨 5와 10을 통과했습니다. GUI 검사는 제외했습니다. Steinberg VST3 검사에서는 기본 47개, 확장 537개, 인스턴스 분리 47개가 각각 실패 0개였습니다. 항목 일부가 겹칩니다. |

Steinberg 검사에서 `moduleinfo.json`과 모듈이 모두 호환성 정보를 제공한다는 경고가 남습니다. 검사기는 `moduleinfo.json`을 우선 사용했습니다. 실제 방송 앱에서 오랫동안 사용할 때의 안정성이나 청취 선호까지 이 결과로 판단할 수는 없습니다.

## 배포 파일 검증

[GitHub Actions](../.github/workflows/build.yml)는 세 운영체제의 빌드 및 VST3 재시작 검사와 Linux의 엔진·편집기 및 오프라인 비교 검사를 실행합니다. 마지막 작업에서 세 ZIP을 다시 모아 검사하고 SHA-256 목록을 만듭니다. `main` 빌드는 릴리스를 만들지 않습니다. `CMakeLists.txt`의 버전과 일치하는 `v` 태그를 빌드할 때만 릴리스에 파일을 올립니다.

### v1.0.0 공개 파일 재검증

2027년 1월 2일(한국 시간) [릴리스](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0)에서 세 ZIP과 체크섬을 다시 받았습니다. 각 ZIP은 [태그 빌드](https://github.com/LiveTrack-X/LiveTrack-RNNoise/actions/runs/53185831567)에서 꺼낸 파일과 바이트 단위로 같았습니다. 세 ZIP의 SHA-256은 GitHub가 표시한 값과 [SHA256SUMS.txt](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/download/v1.0.0/SHA256SUMS.txt)에도 모두 일치했습니다. [파일별 해시와 검사 범위](../STATUS.md#public-download-verification)를 참고하세요.

- **설치 파일** · 실행 파일 10개에 V1 가중치가 들어 있습니다. 세 운영체제에서 VST3 재시작 검사를 통과했습니다. macOS와 Linux는 자동 빌드와 재시작, 패키지 대조까지 확인했습니다.
- **Windows 공개본** · 위 호환성 검사를 공개 ZIP에서 꺼낸 파일로 반복했습니다. 추가로 [시작 구간 검사](STARTUP_QA.ko.md#시작-구간을-직접-검사하려면)를 143회 렌더링해 시작 무음, 한쪽 입력, 지연과 Bypass를 확인했습니다. 감쇠 한도는 0~39.5 dB의 0.5 dB 간격 80개와 MAX까지 총 81개 위치입니다.
- **소스** · GitHub의 ZIP과 tar.gz에 포함된 89개 파일이 모두 태그의 소스와 일치했습니다. 같은 커밋의 소스 ZIP에서 의존성을 새로 받아 Windows 기본 빌드, 네이티브 검사 13개, VST3 재시작 검사와 ZIP 생성을 마쳤습니다.
- **이전 버전** · [v0.0.1](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v0.0.1)의 태그와 배포 파일, 체크섬은 그대로 유지했습니다.

[공개 ZIP과 재검증 기록](../STATUS.md#public-download-verification) · [v0.0.1 때 사용한 측정 자료](V1_FINAL_QA.ko.md#공개-파일-재검증) · [개발용 비교 자료와 한계](WERMAN_COMPARISON.ko.md)

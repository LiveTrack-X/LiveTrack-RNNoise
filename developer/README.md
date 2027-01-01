# LiveTrack RNNoise V1 · 응용 개발용 패키지 v1.0.0

앱에서 V1 가중치로 48 kHz 음성을 처리하는 예제와 정적 라이브러리입니다. 이 문서의 경로와 명령은 **개발용 ZIP을 푼 폴더** 기준입니다. [릴리스에서 받기](https://github.com/LiveTrack-X/LiveTrack-RNNoise/releases/tag/v1.0.0)

## 1. 빌드하고 확인하기

CMake 3.22 이상과 C99, C++17 컴파일러가 필요합니다. 압축을 푼 뒤 이 README와 `CMakeLists.txt`가 있는 폴더에서 실행하세요. 의존 소스가 포함돼 있어 빌드 중에 네트워크를 사용하지 않습니다.

### Windows x64

Visual Studio 2022의 C++ 데스크톱 개발 도구를 설치하고 Developer PowerShell에서 실행하세요.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\v1_smoke.exe .\models\livetrack_rnnoise_model.bin
```

### Linux와 macOS

Make 또는 Ninja를 쓰는 단일 구성 빌드 예시입니다.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/v1_smoke models/livetrack_rnnoise_model.bin
```

`PASS`가 나오면 V1과 Original이 각각 1초 분량의 합성 신호를 처리했고 두 출력의 평균 절대 차이가 유한한 양수였다는 뜻입니다. 마이크, 재생 장치, 실제 녹음은 사용하지 않습니다. 음질, 처리 속도, 완성된 플러그인과의 출력 일치는 별도 확인이 필요합니다.

## 2. 파일 구성

| 파일 | 용도 |
|---|---|
| `CMakeLists.txt` | 가중치와 원본 소스의 SHA-256 확인, 호환 패치 적용, 라이브러리 및 예제 빌드 |
| `models/livetrack_rnnoise_model.bin` | LiveTrack V1 학습 가중치, 5,682,880바이트 |
| `vendor/rnnoise-0.2.tar.gz` | [Xiph RNNoise v0.2 원본 소스](https://github.com/xiph/rnnoise/releases/tag/v0.2). CMake가 빌드 폴더에서 자동으로 풉니다. |
| `cmake/RnnoiseGainFloorPatch.cmake` | V1의 1,536개 입력과 Original의 384개 입력을 구분하고 대역별 감쇠 한도, 이득 이력과 모델 수명 처리를 지원합니다. |
| `cmake/rnnoise-shim/os_support.h` | RNNoise 소스에서 참조하는 보조 헤더 |
| `examples/v1_smoke.cpp` | 모델과 채널 상태 생성, 프레임 처리, Original 대조, 자원 해제 |
| `SHA256SUMS.txt` | 이 ZIP 안의 파일별 SHA-256 목록 |
| `LICENSE`, `RNNOISE_NOTICES.md`, `TRAINING_DATASETS.md` | 프로젝트 라이선스, RNNoise 고지와 학습 데이터 출처 |

## 3. 프로젝트에 연결하기

이 폴더를 앱 소스의 `external/livetrack-v1`에 두고 CMake에서 앱 타깃을 만든 다음 아래 두 줄을 추가합니다. `my_app`은 실제 타깃 이름으로 바꾸세요. 하위 프로젝트로 사용하면 예제는 빌드하지 않습니다.

```cmake
add_subdirectory(external/livetrack-v1)
target_link_libraries(my_app PRIVATE LiveTrack::V1)
```

앱에서 `#include <rnnoise.h>`를 사용합니다. 동일한 이름의 함수를 제공하는 다른 RNNoise 라이브러리를 함께 연결하지 마세요. V1 파일은 정적 라이브러리에 자동 내장되지 않습니다. 앱 리소스로 함께 배포하고 실행 시 경로를 지정하거나 앱이 관리하는 버퍼에서 읽으세요.

1. **초기화** — 오디오 콜백 밖에서 가중치 파일을 읽고 SHA-256을 확인합니다. `rnnoise_model_from_buffer(data, size)`에 전달한 메모리는 모델을 해제할 때까지 변경하거나 옮기지 마세요.
2. **채널** — 각 채널에 `rnnoise_create(model)`로 독립된 상태를 만들고 프레임 사이에 유지합니다. 모델과 상태가 모두 유효한지 확인하세요. `rnnoise_create(nullptr)`는 Original을 선택합니다. 기본 RNNoise v0.2는 V1의 출력층을 지원하지 않아 호환 패치가 필요합니다.
3. **오디오** — 48 kHz 모노 480샘플(10 ms)씩 모아 `rnnoise_process_frame(state, out, in)`을 호출합니다. ±1 float 입력은 32,767을 곱하고 처리 결과는 32,767로 나눕니다. 반환값은 음성 확률입니다. 프레임과 앱 버퍼 길이가 다르면 남은 샘플을 다음 호출까지 유지하세요.
4. **정리** — 처리를 멈추고 채널별 `rnnoise_destroy(state)`, `rnnoise_model_free(model)`, 가중치 버퍼 해제 순으로 정리합니다.

플러그인에서 쓰는 채널 선택, 리샘플링, Mix, VAD 게이트, 시작 무음 및 별도 CPU 최적화는 이 추론 예제에 포함되지 않습니다. 앱 지연은 입출력과 버퍼링을 포함해 측정하세요. 전체 구현은 [v1.0.0 소스](https://github.com/LiveTrack-X/LiveTrack-RNNoise/tree/v1.0.0/Source)에서 확인할 수 있습니다.

## 4. 무결성과 문제 해결

- V1 SHA-256은 `9d47341704189318a191c23890e5dbc9dc955cc45c09894ebcc08203f2e9b51a`입니다. 구성 단계에서 해시가 다르면 원본 ZIP을 다시 받아 새 폴더에 풀어 보세요. 예제 실행 파일은 모델 크기만 확인하므로 신뢰할 수 있는 파일만 사용하세요.
- 헤더나 심벌을 찾지 못하면 빌드 폴더를 새로 지정하고 위의 CMake 타깃을 사용했는지 확인하세요. 모델 로드가 실패하면 패치된 라이브러리가 연결됐는지 확인하세요.
- 배포 전에 포함된 라이선스와 출처 고지를 확인하세요. 원본 학습 음원과 학습용 체크포인트는 포함되지 않습니다.

## English quick start

Extract the developer ZIP and run the commands above from its root. CMake 3.22+, C99 and C++17 tools are required. The local RNNoise source archive is verified and patched during configuration. Run CTest to compare V1 and Original on synthetic mono input. For integration, link `LiveTrack::V1` and ship the V1 model separately with your app. Keep the weights alive until all states and the model have been freed. See `examples/v1_smoke.cpp` for 48 kHz frame processing.

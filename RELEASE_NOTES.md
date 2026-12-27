# LiveTrack RNNoise V1 · v0.0.1

**Development build · 공개 전 검증 중**

## 한국어

기본 모델은 말과 노래를 함께 학습한 LiveTrack RNNoise입니다. Model에서 Original을 선택하면 같은 플러그인 안에서 RNNoise v0.2 기본 모델의 출력을 비교할 수 있습니다.

- 새 인스턴스는 Attenuation Limit MAX, Mix 100%, Gate Attack 3 ms로 시작합니다. 목소리가 약해지면 MAX는 유지하고 Mix만 97%로 내려 보세요. 음성 감지 임계값은 60%, 유지 시간은 200 ms입니다.
- 기존 프로젝트를 열면 호스트가 저장한 설정을 사용합니다. 감쇠와 게이트를 개별 조정할 수 있으며 48 kHz에서 기본 처리 지연은 30 ms입니다.
- 시작할 때 저장한 Mix와 게이트 설정을 첫 처리 프레임부터 적용합니다. 게이트가 꺼져 있어도 첫 소리가 작아지던 문제를 수정했습니다. 재생 중에는 기존처럼 Mix가 부드럽게 변합니다.
- 과거에 동일한 버전 번호가 쓰였습니다. 기존 빌드와 구분할 때 소스 커밋과 파일 해시를 확인하세요. 옛 빌드에서 학습 모델이 로드되지 않던 문제는 수정됐습니다.

[사용 설명서](docs/USER_GUIDE.ko.md) · [기본값 평가](docs/DEFAULTS.ko.md) · [werman 비교와 CPU 측정](docs/WERMAN_COMPARISON.ko.md)

## English

V1 starts with the retrained speech and singing model. Select Original to compare the stock RNNoise v0.2 weights in the same plug-in.

- New sessions start at 100% Mix, MAX attenuation limit, 3 ms gate attack, 60% voice threshold and 200 ms grace. For a weak voice, keep MAX and try 97% Mix. Saved settings take precedence.
- The default latency is 30 ms at 48 kHz. The voice gate and denoising controls operate independently.
- The first rendered frame uses the saved Mix and gate settings. This fixes a level dip at startup with the gate off. Mix automation still ramps during playback.
- Supported x64 processors use AVX float kernels. Duplicate stereo input shares inference until the first differing frame for each model.
- A withdrawn build used the same version number. Check the source revision and checksum when identifying a build. V1 includes the retrained-model loader fix.

See the [project status](STATUS.md) for evaluation conditions and remaining listening checks.

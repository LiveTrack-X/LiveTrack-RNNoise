# LiveTrack RNNoise V1 · v0.0.1

**Development build · 공개 전 검증 중**

## 한국어

기본 모델은 말과 노래를 함께 학습한 LiveTrack RNNoise입니다. Model에서 Original을 선택하면 같은 플러그인 안에서 RNNoise v0.2 기본 모델의 출력을 비교할 수 있습니다.

- 새 인스턴스는 Attenuation Limit MAX, Mix 100%, Gate Attack 3 ms로 시작합니다. 목소리가 약해지면 MAX는 유지하고 Mix만 97%로 내려 보세요. 음성 감지 임계값은 60%, 유지 시간은 200 ms입니다.
- 한쪽 입력에만 마이크를 연결했다면 **Mono → Auto L/R**을 선택하세요. 빈 채널에도 잡음이 있으면 마이크가 연결된 쪽을 **Left only** 또는 **Right only**로 고정하세요. 두 채널을 따로 유지하려면 **Stereo**를 사용합니다.
- 마이크가 한 대인데 **Auto L+R**이 계속 뜨고 목소리가 작아지면 **Auto Level**을 기본 −100 dB에서 −84 dB로 바꿔 보세요. 필요하면 −72 또는 −60 dB도 시험하고 가장 작은 발성도 감지되는지 확인하세요. 좌우를 계속 확인하는 기준이며 시작 레벨은 따로 정합니다.
- Noise Suppression 오른쪽에 입력과 시작 상태가 표시됩니다. **Startup pending**이 보이면 **Apply**로 새 값을 적용할 수 있습니다. **Re-arm**은 같은 시작 설정을 한 번 더 실행합니다. 다음 오디오 블록부터 무음과 페이드가 반복되므로 말하기 전에 사용하세요.
- 시작할 때 기본 **Soft**는 처리 지연 동안 무음을 내고 1 ms에 걸쳐 소리를 키웁니다. **Quiet**은 100 ms 더 기다린 뒤 20 ms에 걸쳐 소리를 키웁니다. 48 kHz 기본 설정에서는 각각 31 ms, 150 ms에 정상 레벨에 도달합니다. 바로 말하면 Quiet에서 첫 음절이 잘릴 수 있습니다.
- 시작 무음 중 호스트가 Lookahead나 VAD Gate 값을 복원할 때, 초기 잡음이 먼저 들리거나 첫말이 불필요하게 잘리는 문제를 수정했습니다. 이미 페이드가 시작됐다면 다시 음소거하지 않습니다.
- 마이크가 열리기 전부터 무음이 들어오면 **On signal**을 켜세요. **Any**는 0이 아닌 첫 입력에서 시작합니다. 작은 잡음 때문에 너무 일찍 시작하면 옆 메뉴에서 **−84 dB**를 시험하세요. −72, −66 dB는 더 큰 입력까지 기다립니다. 말해도 무음이면 Any로 돌아가세요.
- 디지털 무음 중에 프로젝트를 복원하면 채널 선택이 바로 적용됩니다. 선택한 신호가 시작 조건을 충족한 뒤에는 **Apply**를 누르거나 호스트가 오디오를 다시 준비할 때 새 시작 설정이 반영됩니다. 버튼을 누르면 현재 모델과 게이트의 처리 이력은 유지됩니다.
- 처음부터 무음인 채널은 내부 상태가 변하지 않고 출력과 음성 확률이 0임을 확인한 경우에만 반복 계산을 줄입니다. 작은 첫 입력과 발화 사이의 쉼은 정상 처리합니다.
- VST3 처리를 중지했다가 다시 켜면 남아 있던 소리를 비웁니다. 선택한 LiveTrack 모델을 준비할 수 없으면 하단에 경고가 뜨고 출력은 무음으로 유지됩니다. Bypass를 켜면 원음이 통과합니다. 호스트의 별도 원음 경로나 오디오 장치의 직접 모니터링은 플러그인에서 제어할 수 없습니다.
- 기존 프로젝트를 열면 호스트가 저장한 설정을 사용합니다. 감쇠와 게이트를 개별 조정할 수 있으며 48 kHz에서 기본 처리 지연은 30 ms입니다.
- 시작할 때 저장한 Mix와 게이트 설정을 첫 처리 프레임부터 적용합니다. 게이트가 꺼져 있어도 첫 소리가 작아지던 문제를 수정했습니다. 재생 중에는 기존처럼 Mix가 부드럽게 변합니다.
- 과거에 동일한 버전 번호가 쓰였습니다. 기존 빌드와 구분할 때 소스 커밋과 파일 해시를 확인하세요. 옛 빌드에서 학습 모델이 로드되지 않던 문제는 수정됐습니다.

[사용 설명서](docs/USER_GUIDE.ko.md) · [기본값 평가](docs/DEFAULTS.ko.md) · [werman 비교와 CPU 측정](docs/WERMAN_COMPARISON.ko.md)

## English

V1 starts with the retrained speech and singing model. Select Original to compare the stock RNNoise v0.2 weights in the same plug-in.

- New sessions start at 100% Mix, MAX attenuation limit, 3 ms gate attack, 60% voice threshold and 200 ms grace. For a weak voice, keep MAX and try 97% Mix. Saved settings take precedence.
- Choose **Mono → Auto L/R** for one mic on a stereo bus. Select **Left only** or **Right only** if the unused input carries noise. **Stereo** keeps both channels separate.
- If a low noise floor keeps both channels active, try **Auto Level** at −84 dB. The default is −100 dB. Use −72 or −60 dB only if your quietest speech still registers. Auto Level tracks the channels continuously. Startup Level controls the first opening.
- The input indicator shows Auto L, Auto R, Auto L+R and startup progress. **Startup pending** offers **Apply** for new settings. **Re-arm** repeats a completed opening on the next block. Use it before speaking. The model and gate keep running.
- **Soft** mutes the output for the reported latency and fades in over 1 ms. **Quiet** adds 100 ms of silence and a 20 ms fade. At 48 kHz and default settings, full gain returns after 31 ms or 150 ms respectively. Quiet can cut the first syllable.
- The startup mute follows delays restored by Lookahead or VAD Gate before the fade starts. This prevents early output or unnecessarily clipped speech when the delay changes during startup.
- Enable **On signal** to wait for input. **Any** starts on the first nonzero sample, as in older projects. For low-level noise before the mic opens, try **−84 dB**. The −72 and −66 dB choices require larger peaks. Return to Any if quiet speech fails to open the output.
- VST3 deactivation clears pending sound. A failure to prepare the selected LiveTrack model triggers a warning and silence. Explicit Bypass passes the input. Separate host and hardware monitoring routes remain outside the plug-in.
- The default latency is 30 ms at 48 kHz. The voice gate and denoising controls operate independently.
- The first rendered frame uses the saved Mix and gate settings. This fixes a level dip at startup with the gate off. Mix automation still ramps during playback.
- Channel presets restored during digital silence apply immediately. Startup, On signal and Startup Level can be restored before the selected input triggers the timer. Use Apply or reset audio for later changes. With On signal off, time spent processing silence counts toward the fade.
- V1 can skip repeated inference on a channel receiving only digital zeros after verifying that another silent frame leaves the state unchanged and returns zero audio and speech probability. The first nonzero frame and later pauses use the normal path.
- Supported x64 processors use AVX float kernels. Duplicate stereo input shares inference until the first differing frame for each model.
- A withdrawn build used the same version number. Check the source revision and checksum when identifying a build. V1 includes the retrained-model loader fix.

See the [project status](STATUS.md) for evaluation conditions and remaining listening checks.

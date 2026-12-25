# LiveTrack RNNoise v0.0.3

## English

**Important fix: the retrained model now actually runs.** In v0.0.1
and v0.0.2, selecting **LiveTrack RNNoise** in the Model menu silently
ran the **Original** model instead. The retrained model was trained
with the current upstream RNNoise training architecture, whose
`dense_out`/`vad_dense` layers take the concatenation
[conv2, gru1, gru2, gru3] (1536 inputs), while the stock RNNoise v0.2
runtime the plug-in was built against only accepts the stock model's
384-wide dense input — so model creation failed and the engine fell
back to Original without telling anyone. v0.0.3 patches the RNNoise
runtime so both models run in one binary (stock arrays keep a
separate 384-wide init; the retrained blob gets the 1536-wide init
and concat path, including the current upstream gain smoothing), and
adds regression tests that fail if the embedded model does not load
or if its output matches Original. If you compared models on
v0.0.1/v0.0.2 and heard no difference, that is why — please compare
again on v0.0.3.

Download file names carry the version
(for example `LiveTrackRNNoise-v0.0.3-windows.zip`).

VST2 and VST3 builds for Windows / Linux / macOS are attached (plus
AU / Standalone where the platform supports them). VST2 is built with
the GPL-3.0 FST headers instead of the Steinberg SDK.

### Highlights

- **Stronger keyboard and mouse-click removal** — keyboard/click
  transient noise was prioritised in the training noise pool.
- **Female-voice handling** — gender-balanced training aimed at
  reducing damage to female high harmonics.
- **Singing handling** — a general-purpose model trained on speech
  70 % / singing 30 % (by effective voiced time), aimed at reducing
  artefacts where long tones and vibrato are mistaken for noise.
- **Korean training data** — built mainly from Korean speech and
  singing corpora. See the README for the dataset list and
  attribution.
- **Original model included** — switch between the original RNNoise
  v0.2 model (Original) and the retrained model (LiveTrack RNNoise,
  the default) in the Model menu for direct A/B comparison.
- Sample-rate adaptation (8–192 kHz host → 48 kHz internal
  processing), latency reporting, and a footer with version and
  update status.

### Parameter defaults

Every parameter is adjustable; these are the recommended defaults.

| Parameter | Default | Notes |
|---|---:|---|
| Model | LiveTrack RNNoise | Switch to Original for A/B comparison |
| VAD Gate | on | Off = pure noise suppression only |
| VAD Threshold | 60 % | Adjustable 0–100 %. Set low so singing / female voices pass |
| VAD Grace Period | 200 ms | Avoids cutting word endings |
| Retroactive VAD Grace Period | 0 ms | Raising it adds the same amount of latency |
| Gate Floor | −20 dB | Adjustable −60–0 dB. A closed gate is not full silence |
| Gate Attack | 5 ms | Adjustable |
| Gate Release | 20 ms | Adjustable |
| Mix | 100 % | Dry/wet blend |
| Attenuation Limit | 15 dB | Maximum attenuation, adjustable up to MAX (unlimited) |

### A/B numbers (vs. Original)

Measured offline with the retrained model running in the training
runtime, on a fixed 10-segment listening set with background noise at
5 dB SNR. Final judgement is by ear.

| Condition | Metric | Original | LiveTrack RNNoise |
|---|---|---:|---:|
| Female singing | Active SI-SDR | 0.8 dB | 16.0 dB |
| Male singing | Active SI-SDR | 8.4 dB | 15.1 dB |
| Soft female long tone | SI-SDR | −26.2 dB | 17.4 dB |
| Female vibrato | SI-SDR | −15.8 dB | 13.5 dB |
| Keyboard + speech | Pause RMS | −51.6 dBFS | −58.2 dBFS |
| Click + speech | Pause RMS | −52.6 dBFS | −56.3 dBFS |
| Male talk | Overall SNR | 9.67 dB | 9.53 dB |
| Female talk | Overall SNR | 12.98 dB | 12.63 dB |

Singing and female-voice artefacts and keyboard/click residue are
reduced, while talk performance is essentially maintained.

---

## 한국어

**중요 수정: 이제 재학습 모델이 실제로 동작합니다.** v0.0.1과
v0.0.2에서는 Model 메뉴에서 **LiveTrack RNNoise**를 골라도 실제로는
**Original** 모델이 조용히 대신 돌고 있었습니다. 재학습 모델은
현재 upstream RNNoise 학습 아키텍처로 학습됐는데, 이 구조는
`dense_out`/`vad_dense` 입력이 [conv2, gru1, gru2, gru3] 연결
(1536차원)인 반면, 플러그인이 빌드된 stock RNNoise v0.2 런타임은
기존 모델의 384차원 입력만 받아들여서 모델 생성이 실패했고,
엔진이 아무 표시 없이 Original로 폴백했습니다. v0.0.3은 RNNoise
런타임을 패치해 두 모델이 한 바이너리에서 모두 돌게 했고(기존
배열은 384차원 init을 따로 유지, 재학습 블롭은 1536차원 init과
연결 경로 및 현재 upstream 게인 스무딩 적용), 내장 모델이 로드되지
않거나 출력이 Original과 같으면 실패하는 회귀 테스트를 추가했습니다.
v0.0.1/v0.0.2에서 모델을 비교했는데 차이가 없었다면 그 때문입니다.
v0.0.3에서 다시 비교해 주세요.

다운로드 파일 이름에 버전이 들어갑니다
(예: `LiveTrackRNNoise-v0.0.3-windows.zip`).

Windows / Linux / macOS용 VST2·VST3(및 플랫폼별 AU·Standalone)
zip이 첨부되어 있습니다. VST2는 Steinberg SDK 대신 GPL-3.0 FST
헤더로 빌드했습니다.

### 주요 특징

- **키보드·마우스 클릭 소리 제거 강화** — 키보드/클릭 과도 노이즈를
  학습 노이즈에서 우선순위로 다뤘습니다.
- **여성 목소리 대응** — 남녀 균형 학습으로 여성 고조파가 깎이는
  현상을 줄이는 것을 목표로 했습니다.
- **노래 소리 대응** — 말소리 70 % / 노래 30 %(유효 발성 시간 기준)
  범용 모델로, 롱톤·비브라토를 노이즈로 오인해 깎는 아티팩트를
  줄이는 것을 목표로 했습니다.
- **한국어 학습 데이터** — 한국어 말소리·가창 데이터를 중심으로
  구성했습니다. 데이터셋 목록과 출처 표기는 README를 참고하세요.
- **Original 모델 동봉** — Model 메뉴에서 기존 RNNoise v0.2
  (Original)와 재학습 모델(LiveTrack RNNoise, 기본값)을 바로
  비교할 수 있습니다.
- 샘플레이트 적응(8–192 kHz 호스트 → 내부 48 kHz 처리), 지연 보고,
  UI 하단 버전·업데이트 표시를 포함합니다.

### 파라미터 기본값

모든 파라미터는 조정 가능하며, 아래는 추천 기본값입니다.

| 파라미터 | 기본값 | 비고 |
|---|---:|---|
| Model | LiveTrack RNNoise | Original로 A/B 비교 가능 |
| VAD Gate | on | 끄면 순수 노이즈 제거만 동작 |
| VAD Threshold | 60 % | 0–100 % 조정. 노래·여성 목소리 통과를 위해 낮게 설정 |
| VAD Grace Period | 200 ms | 어미 잘림 방지 |
| Retroactive VAD Grace Period | 0 ms | 올리면 그만큼 지연 추가 |
| Gate Floor | −20 dB | −60–0 dB 조정. 닫힌 게이트가 완전 무음이 아님 |
| Gate Attack | 5 ms | 조정 가능 |
| Gate Release | 20 ms | 조정 가능 |
| Mix | 100 % | dry/wet 블렌드 |
| Attenuation Limit | 15 dB | 최대 감쇠 한도, MAX(무제한)까지 조정 가능 |

### A/B 수치 요약 (Original 대비)

재학습 모델을 학습 런타임에서 실행해 측정한 오프라인 수치입니다.
고정 청음 세트 10구간, 배경잡음 5 dB SNR 기준입니다.
최종 판정은 청취 기준입니다.

| 조건 | 지표 | Original | LiveTrack RNNoise |
|---|---|---:|---:|
| 여자 노래 | 활성 SI-SDR | 0.8 dB | 16.0 dB |
| 남자 노래 | 활성 SI-SDR | 8.4 dB | 15.1 dB |
| 여린 여성 롱톤 | SI-SDR | −26.2 dB | 17.4 dB |
| 여성 비브라토 | SI-SDR | −15.8 dB | 13.5 dB |
| 키보드+말소리 | 무음구간 RMS | −51.6 dBFS | −58.2 dBFS |
| 클릭+말소리 | 무음구간 RMS | −52.6 dBFS | −56.3 dBFS |
| 남자 토크 | 전체 SNR | 9.67 dB | 9.53 dB |
| 여자 토크 | 전체 SNR | 12.98 dB | 12.63 dB |

노래·여성 목소리 아티팩트와 키보드/클릭 잔류는 줄었고, 토크는
사실상 유지되는 수준입니다.

---

Created by LiveTrack

# LiveTrack RNNoise v0.0.1

첫 패키지 릴리스입니다. Windows / Linux / macOS용 VST3(및 플랫폼별
AU·Standalone) zip이 첨부되어 있습니다. VST2는 SDK 라이선스 문제로
CI 빌드에 포함되지 않으며, 자체 SDK를 지정한 로컬 빌드만 가능합니다.

## 주요 특징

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

## 파라미터 기본값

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

## A/B 수치 요약 (Original 대비)

고정 청음 세트 10구간, 배경잡음 5 dB SNR 기준 측정입니다.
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

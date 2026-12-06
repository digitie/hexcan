# HexCAN의 CANView ESP-NOW·OTA 프로토콜

두 Waveshare ESP32-C6 프로젝트는 CANView ESP-NOW v1.3과 CVOTA002 v2의 공통 C 코드를 사용한다. 현재의 C6 전용 무선 프로필과 실제 수신 경로는 [벤치 연동](../firmware/espnow-mock/README.md), OTA 설치는 [C6 OTA](c6-ota.md), 최종 시험 결과는 [통합 검증](casper-bench-results.md)에 있다. 아래는 원본 도입 시점의 계약과 비교 기준이다.

## 가져온 소스와 버전

CANView `main`의 **c60641f218ca5a9966781cc1e8d417df26bb2712**를 기준으로 삼았다. HexCAN의 [원본 사본](../firmware/third_party/canview/)은 CANView 디렉터리 구조와 [라이선스](../firmware/third_party/canview/LICENSE)를 유지한다. C 소스의 SPDX 식별자는 `GPL-3.0-only`다. HexCAN 전용 빌드 설정과 시험은 사본 밖에 둔다. [고정한 CANView 소스](https://github.com/digitie/canview/tree/c60641f218ca5a9966781cc1e8d417df26bb2712)

| 용도 | 원본 사본 | HexCAN 진입점 |
| --- | --- | --- |
| ESP-NOW wire 코덱·메시지 계약·세션·페어링 | [C API](../firmware/third_party/canview/shared/protocol/include/), [스키마](../firmware/third_party/canview/protocol/schema/espnow-v1.3.yaml), [기준 패킷](../firmware/third_party/canview/protocol/golden/espnow-v1.3/) | [canview_espnow](../firmware/components/canview_espnow/CMakeLists.txt) |
| OTA 컨테이너·manifest·이미지 검증·수신 순서 | [C API와 구현](../firmware/third_party/canview/shared/ota/src/), [스키마](../firmware/third_party/canview/protocol/schema/ota-container-v2.yaml), [서명된 시험 패키지](../firmware/third_party/canview/tests/fixtures/ota-signed-golden/) | [canview_ota](../firmware/components/canview_ota/CMakeLists.txt), [PC 패키지 도구](../firmware/third_party/canview/tools/ota/) |
| 호스트 회귀시험 | [원본 테스트](../firmware/third_party/canview/tests/) | [CTest와 패키지 시험](../firmware/tests/canview/) |

## ESP-NOW에서 TPMS까지

v1.3 프레임은 `CV`로 시작한다. 32바이트 헤더에는 버전, 메시지 유형, 세션 ID, 순번, 송신 시각, 상관 ID, payload 길이와 CRC-32/ISO-HDLC가 들어간다. 다중 바이트 정수는 little-endian이며 payload는 최대 208바이트, 프레임은 최대 240바이트다. 수신기는 CRC와 길이를 검사하고 실제 무선 peer, 암호화 여부, 역할과 세션 상태를 메시지 계약과 대조한다. [원본 ESP-NOW 설계](https://github.com/digitie/canview/blob/c60641f218ca5a9966781cc1e8d417df26bb2712/docs/architecture/protocols/esp-now.md)

TPMS의 정식 경로는 **Communicator → 암호화 유니캐스트 `CAN_BATCH` (0x20) → Controller의 수신 허용 목록 → 로컬 DBC 디코더 → 뷰어 모델**이다. `CAN_BATCH`는 재전송하지 않으므로 샘플 시각과 수신 경과 시간으로 품질을 판정한다. 스키마의 `SIGNAL_BATCH` (0x21)는 `enabled: false`다. 구현 시 COM3가 Communicator를 모의하고 COM4는 읽기 전용 Controller 역할을 맡으면 된다. [메시지 계약](../firmware/third_party/canview/protocol/schema/espnow-v1.3.yaml)

실차 후보는 `TPMS11` (CAN ID `0x593`, DLC 6)이다. CANView 카탈로그에는 네 압력 필드가 있지만 단위가 비어 있다. 실차 적용 전 캡처로 단위·배율·무효값·바퀴 위치를 확인해야 한다. 현재 벤치는 생성 시점부터 값이 0.1 psi 단위이며 정상·경고·유실·시간초과 UI를 시험한다. [CANView 신호 카탈로그](https://github.com/digitie/canview/blob/c60641f218ca5a9966781cc1e8d417df26bb2712/docs/vehicle/signal-catalog.md) · [벤치 포맷과 판정 기준](../firmware/espnow-mock/README.md)

## CVOTA002 업데이트 경로

CANView v1은 장치가 자체 Wi-Fi AP를 열고 브라우저에서 서명된 파일을 업로드하는 방식을 정의한다. 업데이트 동안 ESP-NOW 캡처를 중지한다. ESP-NOW로 펌웨어 전체를 전송하는 기능은 v1 범위 밖이다. [원본 OTA 설계](https://github.com/digitie/canview/blob/c60641f218ca5a9966781cc1e8d417df26bb2712/docs/architecture/ota.md)

1. 24바이트 헤더의 magic `CVOTA002`, 버전 2와 길이를 확인한다. 최대 16 KiB의 정규 CBOR manifest를 64바이트 ECDSA-P256/SHA-256 서명으로 검증한다. 신뢰할 공개키, 역할, 보드, 레이아웃과 허용 버전 하한은 수신 장치에서 제공한다.
2. 서명된 길이로 각 이미지의 64 KiB 정렬 오프셋을 계산한다. 순서, 0 패딩, 전체 길이와 이미지별 SHA-256을 검사한다. 저장 어댑터는 승인된 비활성 영역에 기록하고 다시 읽어 native 이미지의 서명과 메타데이터를 검증한다.
3. 공통 C API의 `stage_open → stage_feed → stage_finish` 성공 상태는 `NATIVE_MATCHED`다. 이후 C6 앱에서 로컬 설치 조건을 재검사하고 부팅 슬롯 전환, 시험 부팅, 자체 진단 후 확정 또는 롤백을 수행해야 한다. [수신·저장 어댑터 계약](../firmware/third_party/canview/shared/ota/src/stage.h)

## 2026-12-06 최초 소스 도입 당시 검증

| 실행 대상 | 확인한 결과 |
| --- | --- |
| ESP32-C6 빌드 | ESP-IDF v6.1.1에서 뷰어·mock 모두 두 컴포넌트를 컴파일하고 앱 빌드 성공 |
| 호스트 호환성 | CTest 13/13, ESP-NOW Python 기준 시험 5/5, 프로토콜 생성물 일치 확인 |
| OTA 호스트 검증 | 패키지 시험 3/3. 원본 서명본 통과, 수신 보드 불일치·서명 변조·본문 변조 거부. 394,310바이트 합성 Communicator 패키지에서 ESP와 STM의 native 서명 및 메타데이터 대조 성공 |
| 기존 실물 벤치 | COM3 송신·COM4 수신, 정상·경고·개별 유실 확인. 송신 중단 후 2,029 ms에 stale, 10,059 ms에 unavailable, 순번 9에서 복구 |

이번 시험에서 플래시는 갱신하지 않았다. 새 프로토콜의 C6 간 암호화 통신과 C6 OTA 설치·롤백은 실기 시험이 남아 있다. OTA 시험 패키지의 보드 식별자는 `synthetic-board`이며 동봉한 공개키는 시험용이다.

호스트 C 시험은 C 컴파일러와 Ninja가 설정된 개발자 셸에서 저장소 루트를 기준으로 실행한다. Python 패키지 시험에는 [잠금 파일](../firmware/third_party/canview/tools/requirements-ota.lock)의 의존성이 필요하다.

```powershell
cmake -S firmware/tests/canview -B "$env:TEMP/hexcan-protocol-tests" -G Ninja
cmake --build "$env:TEMP/hexcan-protocol-tests"
ctest --test-dir "$env:TEMP/hexcan-protocol-tests" --output-on-failure
python -B firmware/tests/canview/test_cvota_package.py
Push-Location firmware/third_party/canview
python -B tools/generate_protocol.py --check
python -B tests/protocol/test_espnow_reference.py
Pop-Location
```

## 최초 도입 때 정한 작업 순서 (이력)

1. **페어링과 세션을 C6 무선 드라이버에 연결한다.** 원본 페어링·역할 계약을 사용하고, C6에서 장치별 키 저장, 암호화 peer 등록, 재부팅 후 세션 재수립을 구현한다. 두 보드에서 정상 연결, 미등록 peer 거부, 재접속을 확인한다.
2. **TPMS 수신 허용 목록과 DBC 해석을 가져온다.** COM3가 합성 CAN 레코드를 보내고 COM4가 `CAN_BATCH`를 검증한 뒤 기존 TPMS 모델에 공급한다. 벤치의 네 바퀴 정상·경고·유실·복구 시나리오를 재사용하고, 실차 신호의 품질 등급은 별도로 유지한다.
3. **OTA 저장·복구 계약을 C6에 맞춘다.** 현재 뷰어 파티션은 3 MiB factory 앱 하나다. C6 역할별 보드·레이아웃 ID, 신뢰 키, 비활성 앱 슬롯과 `otadata`를 먼저 정하고 업로드·재판독·시험 부팅·확정을 연결한다. 서명 오류, 다른 보드 이미지, 설치 중 전원 차단, 새 앱 부팅 실패에서 기존 정상 앱으로 복구되는지 실물로 확인한다. [현재 파티션](../firmware/tpms-viewer/partitions.csv)

# 95800-2W200의 휠 입력 선택

**0x386 휠 속도는 조건부 원본 복사, 0x387 휠 펄스는 관측된 캐스퍼에서 6바이트 도너 후보로의 복사 차단**을 선택했다. 두 공개 DBC는 서로 일치하지만, 당근파일럿의 캐스퍼 EV 주행 로그에는 0x387이 8바이트로 기록돼 있다. 2W200이 실제로 6바이트를 요구하면 펄스는 변환 생성 대상이다. 수신기에 필요한 입력과 도너 형식이 확인될 때까지 실차 규칙은 둘 다 비활성이다.

## 어떤 차의 자료인가

DM 차종을 명시한 Racelogic OBD 프로필의 휠 속도는 0x1F1이다. 95800-2W200 접속점에 0x386·0x387이 존재하는지, 있다면 길이와 주기가 얼마인지 확인할 도너 로그는 확보 전이다. [부품 적용·DM 자료 조사와 판정](2w200-dm-evidence.md)

| 자료 | 확인한 범위 |
| --- | --- |
| 당근파일럿의 캐스퍼 EV 2024 | `HYUNDAI_CASPER_EV`는 Classic `HyundaiPlatformConfig`를 사용한다. 기본 동력계 DBC는 `hyundai_kia_generic`이다. Classic CarState는 네 휠 속도를 읽는다. 소프트웨어의 DBC 선택과 소비 신호를 확인할 수 있으나 사용자 차량의 접속 지점에서 두 ID가 실제 보이는지는 캡처해야 한다. [차종](https://github.com/ajouatom/openpilot/blob/62d004320d5a8683b919379f16811a832a894cf5/opendbc_repo/opendbc/car/hyundai/values.py#L448-L452) · [DBC 선택](https://github.com/ajouatom/openpilot/blob/62d004320d5a8683b919379f16811a832a894cf5/opendbc_repo/opendbc/car/hyundai/values.py#L173-L178) · [파서](https://github.com/ajouatom/openpilot/blob/62d004320d5a8683b919379f16811a832a894cf5/opendbc_repo/opendbc/car/hyundai/carstate.py#L451-L458) |
| 싼타페 DM의 비교 자료 | `hyundai_2015_ccan.dbc`는 DM과 연대가 겹치는 C-CAN 참조 파일이다. 등록 PR에 대상 차종·트림이 명시되지 않았다. 당근파일럿의 `HYUNDAI_SANTA_FE` 항목도 2019–20년형이므로 DM 실측 근거로 쓸 수 없다. 당근파일럿과 comma opendbc의 DBC는 같은 계보에서 나왔다. [DBC 등록 이력](https://github.com/commaai/opendbc/pull/63) · [싼타페 연식](https://github.com/ajouatom/openpilot/blob/62d004320d5a8683b919379f16811a832a894cf5/opendbc_repo/opendbc/car/hyundai/values.py#L319-L325) |
| DM High Line 정비 자료 | 센서가 휠의 특정 각도에서 RF를 보내면 수신기는 각 바퀴의 ABS 펄스와 대조해 위치를 학습한다. 따라서 자동 위치 학습의 첫 시험 후보는 0x387이다. 이 설명은 95800-2W200의 필수 CAN ID, 0x386의 필요성, 등록 완료 후 압력·온도 수신 조건을 특정하지 않는다. [DM 센서와 위치 학습](https://www.hsfmanual.com/tpms_sensor_description_and_operation-430.html) · [수신기](https://www.hsfmanual.com/tpms_receiver_description_and_operation-432.html) |

## 프레임 대조

비트 위치는 DBC의 시작 비트이며 정수 필드는 모두 little-endian unsigned, 오프셋 0이다. 아래 두 자료 모두 송신자를 ABS로 표기하고 네 바퀴 값의 수신자에 TPMS를 포함한다. [당근파일럿 캐스퍼용 Classic](https://github.com/ajouatom/openpilot/blob/62d004320d5a8683b919379f16811a832a894cf5/opendbc_repo/opendbc/dbc/hyundai_kia_generic.dbc#L337-L366) · [당근파일럿 2015 C-CAN](https://github.com/ajouatom/openpilot/blob/62d004320d5a8683b919379f16811a832a894cf5/opendbc_repo/opendbc/dbc/hyundai_2015_ccan.dbc#L329-L358) · [comma Classic](https://github.com/commaai/opendbc/blob/7ee5b97b6e8b6d456c2c257bf55ec481d99de42c/opendbc/dbc/generator/hyundai/hyundai_can.dbc#L337-L366) · [comma 2015 C-CAN](https://github.com/commaai/opendbc/blob/7ee5b97b6e8b6d456c2c257bf55ec481d99de42c/opendbc/dbc/hyundai_2015_ccan.dbc#L329-L358)

| ID·항목 | 캐스퍼 선택 DBC | DM 연대의 2015 C-CAN 참조 |
| --- | --- | --- |
| 0x387 `WHL_PUL11` | DLC 6. FL·FR·RL·RR 순서로 byte 0…3, 각 8비트. raw × 0.5 pulse count | 동일 |
| 0x387 방향·무결성 | byte 4의 bit 0·2·4·6에서 두 비트씩 FL·FR·RL·RR 방향. byte 5는 8비트 체크섬 | 동일. 방향 코드별 의미와 체크섬 계산식은 이 정의에 없음 |
| 0x386 `WHL_SPD11` | DLC 8. bit 0·16·32·48에서 14비트씩 FL·FR·RL·RR 속도. raw ÷ 32 km/h | 동일 |
| 0x386 카운터·무결성 | bit 14·30에 카운터의 하위·상위 두 비트, bit 46·62에 체크섬의 하위·상위 두 비트 | 동일. 휠 속도만 재인코딩하면 각 word의 상위 두 비트를 잃음 |

comma Classic 수신 검사에는 0x386을 버스 0, DLC 8, 100 Hz로 기대하는 설정이 있다. 일반 프로필은 4비트 카운터와 체크섬을 확인하며 legacy 프로필은 둘을 무시한다. 일반 프로필의 체크섬 후보는 속도 데이터 56비트에서 1의 개수를 세고 9와 XOR한 하위 4비트다. 이는 로그를 해석할 때 대조할 후보 값이다. DM 실물에서 주기, 허용 지터, 알고리즘을 확인해야 한다. 0x387의 주기나 체크섬은 이 검사로 알 수 없다. [opendbc 프로필](https://github.com/commaai/opendbc/blob/7ee5b97b6e8b6d456c2c257bf55ec481d99de42c/opendbc/safety/modes/hyundai.h#L45-L55) · [체크섬 검사](https://github.com/commaai/opendbc/blob/7ee5b97b6e8b6d456c2c257bf55ec481d99de42c/opendbc/safety/modes/hyundai.h#L106-L118)

## 공개 캐스퍼 EV 주행 로그와 대조

공개 after-route의 manifest에서 세그먼트 0·1의 `rlog.zst`를 받아 압축 파일의 SHA-256을 당근파일럿 문서와 대조했다. Zstandard 압축 해제 후 경로 빌드 `a0f1a004`의 cereal 스키마로 읽었다. 각 구간의 `carParams.carFingerprint`는 `HYUNDAI_CASPER_EV`다. 전체 구간에서 `Event.can` 중 `src == 0`만 골라 ID별 개수와 데이터 길이를 셌다. 평균 간격은 세그먼트별로 (마지막 `logMonoTime` − 첫 `logMonoTime`) / (건수 − 1)이다. 이는 로거 이벤트의 단조 시각을 사용한 수신 간격이며 CAN 선상의 개별 프레임 지터는 별도 계측 대상이다. [경로·원본 해시](https://github.com/ajouatom/openpilot/blob/abbe9fa525cbd420188f91623fd11580698d7dac/docs/casper_c3_ui_after_20261003.md#L26-L42) · [원본 파일 목록](https://upload.shind0.synology.me/routes/HYUNDAI_CASPER_EV%20UnregisteredDevice/00001e84--ae3755779e--0:2/manifest)

| ID | 구간 0 건수 / 평균 간격 | 구간 1 건수 / 평균 간격 | bus 0에서 본 길이와 첫 payload 예 |
| --- | --- | --- | --- |
| 0x386 | 3,169 / 20.000 ms | 2,999 / 19.997 ms | 전부 8바이트. `238A234A108A1B8A` |
| 0x387 | 3,170 / 19.994 ms | 2,999 / 19.997 ms | 전부 8바이트. `0426F77B00A00400` |

- **0x386**의 6,168건 모두 위의 Classic 체크섬 후보와 일치했다. 구간 안에서 비교한 6,166개 카운터 전이 중 6,165개는 +1 (mod 16), 한 개는 +2였다. 실측 수신 빈도는 약 50 Hz다. 도너가 요구하는 빈도·결손 허용 범위는 별도로 확인한다. 100 Hz 검사 설정을 근거로 프레임을 두 번 송신하지 않는다.
- **0x387**의 일곱째 바이트(byte 6)는 구간 안의 6,167개 전이에서 `(이전 값 + 1) % 15`였다. 6,169건 모두에서 `byte 5 == (byte 0 + byte 1 + byte 2 + byte 3 + byte 6) mod 256`이었다. byte 4와 7은 항상 0이어서 이들이 합산 대상인지는 판별할 수 없다. 꼬리 두 바이트를 자르면 적어도 byte 6의 정보가 사라진다. 이 주행 표본만으로는 방향·펄스 배율이나 도너의 체크섬을 확정할 수 없다. 표본은 공개 차량 한 대의 두 구간이며, 사용자의 캐스퍼와 싼타페 DM의 원본 로그는 아직 없다.

## 차량 RX → 2W200 전용 CAN의 규칙

1. 캐스퍼 장착 지점과 같은 품번을 사용한 도너 차량에서 별도로 수신 캡처한다. 차종·연식·수신기 품번, CAN 채널, bitrate, 표준 데이터 프레임 여부, DLC, 하드웨어 수신 시각을 원본과 함께 기록한다. 정차·직진·회전·후진·IGN 전환을 포함해 바퀴 순서, 회전당 펄스 수, 펄스 래핑·방향·무효 상태, 속도 배율, 카운터·체크섬·주기 분포를 각 ID별로 대조한다.
2. 0x386은 두 캡처의 의미·무결성·타이밍이 일치하고 도너 단독 벤치에서 해당 조건을 통과하면 **원본 전체 복사**한다. 원본 도착당 최대 한 번, ID·DLC·모든 바이트와 프레임 간 순서를 보존하고 도너 버스까지의 지연·지터를 측정한다. 0x387은 관측된 8바이트 → 참조 6바이트 경로에서 복사를 금지한다. 추후 도너 실물도 동일한 8바이트 형식을 사용한다는 증거가 나오면 그때 별도 프로필로 복사를 재평가한다.
3. 차이가 실측되면 해당 ID의 복사를 차단한다. 독립적인 네 휠 입력과 도너 인코딩·타임베이스·무효 상태·체크섬이 규명된 경우에만 **도너 쪽 변환 생성**을 설계한다. 캡처에서 확보한 정답 프레임으로 인코더를 검증한 후 같은 벤치 시험을 반복한다. 평균 차속이나 0x386 속도만으로 RF 수신 시점의 개별 휠 위상을 복원할 근거는 없다. 펄스 원본이 없고 개별 위상도 검증할 수 없으면 0x387은 비활성으로 둔다.
4. 캐스퍼 HS1은 수신 전용이며 TX ARM을 개방한다. 수신 소실·bus-off·sleep·리셋 때 도너 HS2 송신을 멈추고 큐를 비운다. 마지막 펄스·속도를 반복하거나 결측을 정차 0으로 대체하면 실험 결과가 바뀐다. [물리 배선과 게이트 조건](2w200-gateway.md)

## 네 조건의 시험과 판정

| COM3 조건 | 가상 도너에 도달하는 휠 입력 | 실물 시험에서 비교할 질문 |
| --- | --- | --- |
| `WHEEL NONE` | 없음 | 외부 휠 정보 없이 기등록 센서의 압력·온도가 갱신되는가? 미등록 센서 위치가 학습되는가? |
| `WHEEL PULSE` | 0x387만 | 네 휠 펄스와 방향만 주면 바퀴별 위치 학습이 재현되는가? |
| `WHEEL SPEED` | 0x386만 | 이동·정차 판정, 데이터 갱신 또는 위치 학습이 달라지는가? |
| `WHEEL BOTH` | 0x387과 0x386 | 단독 조건에서 실패한 기능이 복구되는가? 동시에 공급해야 하는가? |

COM3 시험은 도너 참조 형식의 같은 합성 표본 6건을 각 조건에 넣어 가상 도너 출력의 ID·DLC·전체 payload를 대조한다. 이어서 공개 캐스퍼의 실제 8바이트 표본 두 건으로 0x386의 원본 통과와 0x387의 길이 불일치 거절을 각각 확인한다. PULSE의 6바이트 표본은 도너 후보 입력을 모의한다. 캐스퍼 펄스 변환기를 구현한 단계가 아니다. 입출력은 USB이며 휠 프레임은 ESP-NOW 압력·온도 데이터와 분리된다. COM3에는 도너 CAN 트랜시버나 RF 센서가 연결되어 있지 않다. [명령과 실행 방법](../firmware/espnow-mock/README.md#휠-입력-시험)

실물 시험에서는 네 조건을 **기등록 센서의 측정값 갱신**과 **신규 위치 학습**에 각각 적용한다. 매 회차 같은 초기 학습 상태로 복원하고 IGN·전원, 센서 세트와 위치, 주행 패턴, 무선 활성 시간, 진단 질의와 CAN ACK 조건을 기록한다. 센서 RF 각도와 휠 펄스가 같은 회전에 대응하는 조건에서 학습을 시험한다. 다른 주행에서 가져온 펄스를 재생해 학습에 실패한 결과만으로 입력을 배제할 수 없다. 각 조건 제거·재인가 후 반복하고 마지막에는 휠 입력을 끊는다.

센서별 압력과 온도를 변화시켜 실제 값·위치·갱신 시각을 독립 계기 및 진단기와 비교한다. 마지막 값 유지, 재부팅 후 위치 유지, DTC, 도너의 전류·wake/sleep, 양 채널 CAN 오류를 함께 기록한다. 기등록 값 표시와 신규 위치 학습은 각각 판정하고 필요한 최소 입력만 승인한다. 현재 미검증 항목은 2W200 실물 응답, 학습과 측정에 필요한 최소 입력, 양쪽 차량의 캡처 및 지연이다.

## 2026-12-07 벤치 결과

| 확인 경로 | 관측 |
| --- | --- |
| COM3 USB, ESP-IDF v6.1.1 mock release 3 | 6개 입력당 NONE 0건, PULSE 3건, SPEED 3건, BOTH 6건 출력. 선택된 모든 ID·DLC·payload 일치. 공개 0x387 표본 길이 거절, 공개 0x386 표본 8바이트 일치. 중복·역순 시각, 래핑, 잘못된 ID·길이·문자, 입력 중단, 모드 변경, 리셋 시험 통과 |
| COM3 → ESP-NOW → COM4 | 기존 두 보드 시험 통과. 정상·저압·결측, 2.035초 stale·10.016초 unavailable 후 복구, 개별 보드 재부팅과 세션 재연결 확인. 공개 도너 진단 fixture는 네 압력 36.4·39.6·35.8·35.2 psi와 네 온도 45·49·34·30 °C로 수신 |
| 호스트와 설치 | 프로토콜·OTA·도너 정책 CTest 14/14 통과. COM3 서명 OTA 설치 중 PC가 마지막 HTTP 응답을 읽을 때 연결이 끊겼다. 별도 USB 리셋 후 `ota_1 release=3` 부팅과 위 실기 시험으로 설치·지속성을 확인했다. |

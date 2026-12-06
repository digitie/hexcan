# COM3 도너 게이트웨이 벤치

COM3은 기동 시 **DONOR** 모드다. USB로 받은 도너 버스의 허용된 수신 레코드를 CANView ESP-NOW v1.3 `CAN_BATCH`에 담아 COM4로 보낸다. PC가 관측한 원본 CAN을 기록하는 절차는 [2W200 설계](../../docs/2w200-gateway.md)에 있다. 시리얼은 115200으로 열고 각 명령 끝에 LF를 붙인다.

| USB 입력 | 목적 |
| --- | --- |
| `DONOR` | 관측 레코드 전달. USB를 통해 차량/도너에 보내는 CAN TX 경로는 없음 |
| `593 ` + 12개 hex 문자 | 표준 Classic CAN ID 0x593 DLC 6 한 건. 4개 pressure 후보 바이트를 raw로 표시 |
| `7DE ` + 48개 hex 문자 | 도너 전용 캡처에서 순서대로 받은 진단 응답 FF·CF1·CF2. 후보 압력·온도 표시 |
| `MOCK` | 합성 데이터 초당 1회. 정상, RL 저압, RR 유실 각 3회, 첫 9회 뒤 12초 휴지 후 복구. 버스 0 전용 온도 레코드를 동반 |

## 휠 입력 시험

이 폴더에서 ESP-IDF Python으로 `python -B tests/wheel_matrix.py`를 실행한다. 시험은 COM3 장치 ID를 확인하고 리셋한 뒤 동일한 합성 표본을 네 번 재생한다. 기대 출력은 NONE에서 0건, PULSE에서 0x387만 3건, SPEED에서 0x386만 3건, BOTH에서 6건이다. COM4는 기존 압력·온도 시험에 사용한다. [선택 근거와 실물 시험 조건](../../docs/2w200-wheel-input.md)

| USB 명령 | 동작 |
| --- | --- |
| `WHEEL NONE`, `WHEEL PULSE`, `WHEEL SPEED`, `WHEEL BOTH` | 조건을 선택하고 두 ID의 이전 시각을 초기화한다. 압력·온도 소스는 DONOR가 된다. 기동 시와 `DONOR`·`MOCK` 전환 시 휠 출력은 비활성이다. |
| `WFRAME 387 0000000A FE017EA4E41B` | 0x387, 가상시각 10 ms, DLC 6. PULSE 또는 BOTH일 때 USB에 `WHEEL OUT 387 6 FE017EA4E41B`가 나온다. |
| `WFRAME 386 0000000A 23C15682458312C4` | 같은 시각 0x386, DLC 8. SPEED 또는 BOTH일 때 USB에 원본 8바이트가 나온다. |

시각은 8자리 16진수, 단위는 ms다. 각 ID에서 시각이 앞으로 진행해야 하며 32비트 래핑을 허용한다. 비선택 ID나 중복·역순 시각에는 `WHEEL DROP`, ID·DLC·hex 형식 오류에는 `WHEEL ERROR`가 나온다. wheel 출력은 입력당 USB 한 줄이며 CAN 송신이나 주기적 재전송을 수행하는 태스크는 없다. 가상시각을 수신과 처리에 함께 쓰므로 이 시험에서의 표본 나이는 항상 0이다. 실제 주기·전송 지연·소스 만료는 차량과 별도 도너 CAN에서 계측한다.

## 두 보드 유선 페어링

COM3 STA `D4:05:92:B7:54:7C`는 Communicator, COM4 STA `D4:05:92:B6:B4:F0`는 읽기 전용 Controller다. 두 앱은 채널 1, 고정된 대상 MAC, peer별 CCMP LMK를 쓴다. commissioning은 두 endpoint를 USB로 직접 결속하는 벤치 방식이다. [페어링 도구](../tools/commission_pair.py)

1. 소유자만 접근할 수 있는 저장소 외부의 **새** 경로를 지정해 ESP-IDF Python에서 `python firmware/tools/commission_pair.py <새-비공개-폴더>`를 실행한다. 한 쌍의 `sender.bin`·`viewer.bin`을 함께 보관한다. 이 전용 1:1 벤치는 pair마다 고유한 PMK·LMK·프레임 인증 키를 서로 다른 도메인에서 파생하고 양 endpoint에 설치한다. 두 C6에서 PMK를 다르게 넣었을 때 MAC ACK만 증가하고 수신 콜백은 0건이었다. 같은 pair PMK로 바꾼 뒤 수신을 확인했다. 다른 pair나 제품 전체가 이 키를 공유하면 안 된다. 영구 eFuse를 설정하지 않는 개발 보드이며 paircfg는 평문 NVS다.
2. 두 보드의 MAC/플래시 크기와 기존 16 MiB 백업을 대조한다. [C6 OTA 안내](../../docs/c6-ota.md)에 따라 각 역할에 맞는 초기 부트로더·파티션표·factory를 유선 설치한다. 생성된 파티션표에서 `paircfg`가 0xF90000, 크기 0x6000인지 확인한 후 `python -m esptool --chip esp32c6 -p COM3 write-flash 0xf90000 <sender.bin>`, COM4에는 같은 오프셋의 `viewer.bin`을 기록한다. 이후 일반 앱 OTA는 paircfg를 유지한다. MAC 또는 역할이 일치하지 않으면 세션이 열리지 않는다.
3. 두 보드가 부팅하면 암호화 HELLO에서 각자의 nonce와 상대 challenge를 확인한다. 새 세션 ID에서 역할·capability, 시간 동기 세 차례, 상태 snapshot을 교환한다. 하트비트와 TPMS 샘플의 freshness는 독립적이다. peer 하나만 리셋해도 새 세션을 만든다.
4. 두 포트의 모니터를 닫고 이 폴더에서 `python -B tests/bench.py`를 실행한다. 시험은 USB 장치 식별자를 확인하고 두 보드를 재기동한다. 모의 데이터·시간초과·한쪽 재부팅·공개 진단 캡처 주입을 확인하고 DONOR 모드로 끝난다.

### 호환 범위

CANView 표준 프레임에는 추가 바이트를 붙이지 않는다. C6 벤치 프로필은 각 프레임마다 별도의 20바이트 `HXA1` 메시지(header 4 + HMAC-SHA256의 앞 16바이트)를 보낸다. 키는 pair 전용이고 인증 범위는 발신 MAC과 CANView 프레임 전체다. ESP-IDF 수신 콜백에는 프레임별 CCMP 검증 비트가 없어 양쪽 메시지가 일치해야만 애플리케이션이 전달받는다. 등록 peer·역할·세션·재전송 윈도우·허용 목록을 추가 검사한다. 한쪽 datagram이 누락된 표본은 폐기하고 완료 콜백 후 다음 datagram을 큐에 넣는다.

**이 프로필의 상호운용 대상은 USB로 결속한 두 HexCAN 보드다.** 원본 CANView 장치에는 이 proof와 벤치 profile ID가 없어 직접 연결되지 않는다. 원본의 무선 최초 DISCOVERY/PAIR_REQUEST/CHALLENGE/CONFIRM/RESULT 및 제품 provisioning A/B는 이 벤치에 구현하지 않았다. 제품용 C6 runtime이 준비되면 원본 peer와 실제 상호운용을 따로 시험한다.

## 보존 기록

[2026-12-04 시험 로그](tests/bench-20261204.txt)는 이전 17바이트 평문 벤치의 기록이다. COM3 최초 펌웨어 백업은 `F:\dev\esp-samples\backups\COM3-d40592b7547c-20261204-084230.bin`, SHA-256은 `d8413df6432611b912c0b6562a845f0d59bab6c5fa3e4ff098e282a96848bfe9`다.

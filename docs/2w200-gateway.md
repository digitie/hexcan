# 95800-2W200 독립 구동과 HexCAN 게이트웨이 설계

첨부 설계서의 Option B 채택 근거, 진단 형식 대조, 수동 관측 결과 판독, 냉간 권장압 설정은 [PDF 반영 설계](2w200-pdf-design.md)에 정리했다.

목표는 캐스퍼 EV에 별도로 장착할 95800-2W200이 네 센서에서 얻은 **압력과 온도**를 HexCAN 디스플레이에 보내는 것이다. 차량 정보는 차량 전용 입구에서 읽고, 2W200의 동작에 필요한 입력만 도너 전용 입구 쪽으로 전달하거나 생성한다. 현재 작업대에는 두 Waveshare C6 보드만 연결돼 있다. 아래 품번의 실물 출력, 센서 학습, 차량 접속, Add-on 펌웨어는 검증 전이다.

## 두 CAN 영역과 보드 역할

```text
캐스퍼 EV CAN ─ HS1 / U202 ─┐
                           ├─ U201 STM32G473 → UART → Base U104 → ESP-NOW → COM4 표시
2W200 전용 CAN ─ HS2 / U215 ─┘           │
               ↑                       │
               └─ 도너 전용 TX ARM ← 허용 목록 / 주기 생성기
```

| 회로 | 캡처 시 설정 | 도너 구동 시 변경 |
| --- | --- | --- |
| 차량 HS1 | Add-on J203.2 H, .3 L, .1 GND. U202 RXD→U201 PA11. JP201 개방, FDCAN bus-monitoring, 추가 종단 비활성 | 2W200 실험 중에도 차량 TX ARM 개방. 별도 차량 명령 기능은 별도 승인·출력 경로 |
| 도너 HS2 | J203.4 H, .5 L. U215 RXD→U201 PB5. JP202 개방으로 시작. SW202 종단은 독립 버스 실측 후 결정 | 전용 시험 버스에서만 JP202 및 하드웨어 게이트를 허용. Physical ACK와 데이터 프레임 송신 허용은 별도로 기록 |
| Add-on→Base | A 슬롯 J201.7→J102.7→U104 GPIO7. 수신 기록에 물리 버스와 샘플 시각을 보존 | STM32가 시간·허용 목록을 소유하고 C6는 표시용 스트림을 운반 |
| 초기 USB 벤치 | 도너 전용 USB-CAN → PC 수신 도구 → COM3의 USB 입력 → 암호화 무선 → COM4 | 두 USB 보드로 검증 가능한 대체 입력. PC 도구에는 CAN 송신 API 호출이 없음 |

두 CAN H/L은 분리하고 GND는 설계에 따라 공유한다. 이 구성에는 갈바닉 절연이 없다. 구형 통합 Add-on과 공통 Add-on의 커넥터 명칭을 현물과 대조한다. 차량 측에 새 종단을 추가하지 않는다. J203은 도너 전원 포트가 아니다. Base C6-MINI의 4 MB 플래시와 Waveshare 16 MB 플래시의 레이아웃이 다르다. 이 PR의 C6 이미지는 Waveshare 두 장용이다. [Add-on 연결표](../hardware/verification/Addon-netlist.xml) · [Base 연결표](../hardware/verification/Base-netlist.xml)

## 2W200을 켜기 전에 확인할 사항

- 품번은 판매 카탈로그에 Santa Fe DM 계열 `MODULE ASSY-TPMS`로 나온다. Continental의 대만 인증 등록 모델명도 일치하고, 시험 부록은 433.92 MHz 수신기를 가리킨다. 센서는 이 수신기에 등록·학습 가능한 품번과 리전을 현물 라벨로 맞춘다. [카탈로그](https://www.sparekorea.com/product/parts/1098779/958002W200/hyundai-module-assy-tpms) · [등록 자료](https://fccid.io/NCC/CCAE14LP3210T0) · [시험 부록](https://fccid.io/m/ad21b8285a7318a76137a6a71909e795929c1a299ed619b7be37b2408c6b012c.pdf)
- DM 계열 정비 자료에는 receiver 6핀, 배터리 전원·IGN·GND·CAN과 교환 후 학습이 나온다. **보유 모듈의 커넥터 단자 번호와 방향은 확인되지 않았다.** 블록도 번호로 배선하지 않는다. 도너 연식 전기도와 하네스 끝단을 대조한 후 퓨즈·전류 제한 12 V 전원으로 B+와 IGN을 각각 인가하고 OFF 대기 전류와 기동 전류를 기록한다. [DM 정비 자료, receiver](https://vidgerdir.is/wp-content/uploads/2024/02/Third-Generation-DM-2013%E2%80%932018-Hyundai-Santa-Fe-Service-Manual-V2.pdf#page=166)
- DM High Line의 자동 위치 학습은 센서 가속도와 ABS 휠 펄스의 상관을 쓸 수 있다. 정비기로 센서 ID/위치를 등록한 상태와 미등록 상태를 따로 시험한다. 전원 복귀 후 기억 유지, 센서 휴면·해제, 한 센서씩 위치 대응을 기록한다. [DM receiver 동작](https://www.jdmfsm.info/Auto/Other/Hyundai/Santa%20Fe/2013%20Santa%20Fe%20Sport%20DMA%202.0%20T-GDI%20Shop%20Manual/shop/html/11_1_5_2_1.html)
- 전원 차단 상태에서 독립 CAN 종단 저항과 두 채널 간 비연결을 확인한다. 도너와 silent logger만 있으면 송신 프레임에 ACK를 줄 노드가 없어 재시도할 수 있다. **도너 버스에만** 정상 ACK 제공 노드를 추가한 경우와 비교한다. 절전 시에도 차량 버스의 오류·웨이크 횟수와 소비전류를 대조한다.

## 압력과 온도가 나오는 경로

| 근거 | 확인한 것 | 구현·판정 |
| --- | --- | --- |
| DM 정비 자료 | 휠 센서가 압력·온도 등을 RF로 ECU에 전송 | RF 온도가 있어도 수신기 CAN의 주기 방송 여부는 별도 측정. [센서 설명](https://vidgerdir.is/wp-content/uploads/2024/02/Third-Generation-DM-2013%E2%80%932018-Hyundai-Santa-Fe-Service-Manual-V2.pdf#page=150) |
| comma opendbc Classic Hyundai | `TPMS11` 1427(0x593), 표준 데이터 프레임, DLC 6, 송신자 표기는 BCM. byte 0에 경고등, byte 1에 STATUS/UNIT, byte 2–5가 FL/FR/RL/RR. 물리 단위·온도·무효 코드는 기재되지 않음 | 전용 도너 버스에서만 캡처. 발견 시 네 바이트를 **raw**로 표시. 0x593을 수신기가 단독 방송한다고 가정하지 않는다. [DBC](https://github.com/commaai/opendbc/blob/7ee5b97b6e8b6d456c2c257bf55ec481d99de42c/opendbc/dbc/generator/hyundai/hyundai_can.dbc#L220-L232) |
| 당근파일럿 Hyundai carstate | Classic 경로에서 UNIT=0일 때 1, 그 외 `0.725 × UNIT`를 raw 압력에 곱함. CAN FD의 0x3A0은 다른 프레임 | 도너 보정값 후보로만 비교. 0x3A0과 0x593을 같은 디코더로 받지 않는다. [carrot Classic 파서](https://github.com/ajouatom/openpilot/blob/62d004320d5a8683b919379f16811a832a894cf5/opendbc_repo/opendbc/car/hyundai/carstate.py#L595-L599) |
| OBDb Santa Fe 2014 실측 fixture | `7DE` 응답의 `61 06` 뒤 16바이트에 FL/FR/RL/RR 네 레코드. 이 자료와 맞는 후보 해석은 압력 raw/5 psi, 온도 raw−50 °C | 독립 CAN에서 **이미 관측된** 3개 ISO-TP 응답 프레임만 재조립한다. 예제는 36.4/39.6/35.8/35.2 psi, 45/49/34/30 °C. 통합시험의 입력은 공개 예제다. 2W200 실측으로 승격하기 전까지 화면에 `candidate`를 표시한다. [공개 측정값](https://github.com/OBDb/Hyundai-Santa-Fe/blob/e245d97282d121ae352e1c148db7d8144bbe81e8/tests/test_cases/2014/commands/7D6.7DE.2106.yaml) · [필드 정의](https://github.com/OBDb/Hyundai-Santa-Fe/blob/e245d97282d121ae352e1c148db7d8144bbe81e8/signalsets/v3/default.json#L216-L226) |
| COM3 모의 모드 | 실물 RF/도너 없이 압력·온도·누락·경고를 반복. 0x701 온도 레코드는 **실험 전용** | 모의 버스 0과 도너 버스 1을 구분. 도너에서 0x701을 받아 온도로 변환하는 경로 없음 |

도너 진단 후보에서는 압력과 온도 유효성을 각각 판정한다. 극단 코드와 범위 밖 온도는 보수적으로 숨긴다. 임계값은 2W200의 공식 센서 상태 정의가 아니다. 신선한 진단 후보와 raw 방송이 겹치면 진단 후보를 우선하며, raw 방송은 과거 온도 측정 시각을 갱신하지 않는다. 2초 stale·10초 unavailable은 **전송 표본**의 수명이다. 도너 ECU가 캐시한 RF 값을 반복 응답하는 조건은 이 타이머로 판별할 수 없다.

## 도너 입력의 bypass와 생성

공개 캐스퍼 EV의 0x386 휠 속도는 조건부 원본 복사 후보이다. 0x387 휠 펄스는 관측된 8바이트와 동시대 도너 참조의 6바이트가 달라 단순 복사를 차단한다. 변환 생성 기준, 로그 측정값과 COM3 네 조건 시험은 [2W200 휠 입력 설계](2w200-wheel-input.md)에 있다.

먼저 차량과 분리한 수신기에 B+/IGN만 인가해 기동, 센서 학습, 방송·진단 응답을 확인한다. 그 다음 실차량에서 **수신만 해서 얻은** IGN/READY 상태, 차속, 네 휠 펄스 또는 휠 속도 후보를 하나씩 검토한다. 차속과 휠 펄스는 다른 물리량이다. 공급 필요성을 보여주는 결손 시험 없이 네 필드를 모두 내보내지 않는다.

| 입력 | 선택 방식 | 허용 조건과 실패 동작 |
| --- | --- | --- |
| B+, IGN, GND | 도너 하네스의 실제 전원·IGN | CAN 값으로 물리 전원을 대신하지 않는다. 전원 인가 순서·부하 실측 |
| 원본과 도너의 형식이 같은 상태 프레임 | **단방향 복사**. 검증된 source bus·표준 ID·DLC·데이터 프레임만 허용 | 원본 채널이 차량 RX인지 확인. 오래된 표본·중복·TX echo·RTR·FD·오류·역순 제외. 도너 측 ID와 주기 제한은 고정 프로필 소유 |
| 정비 자료와 캡처에서 고정 payload가 검증된 주기 입력 | **도너 측 생성**. 전원 상태와 허용 주기 동안만 고정값 방출 | 확인된 도너 타입만 등록. 실제 동적 counter·checksum·wheel pulse가 있으면 이 생성기를 사용하지 않는다 |
| 서로 다른 포맷의 휠 속도/펄스·카운터 메시지 | 단위·바퀴 순서·타임베이스·카운터·무효코드를 양쪽에서 확인한 뒤 별도 도너 인코더 설계 | 추정 상수를 계속 송신하지 않는다. 소스 소실·sleep·bus-off·재부팅 때 TX 종료. 구동·정지 조합별 HIL을 통과해야 등록 |

[도너 정책 모듈](../firmware/components/donor_gateway/donor_gateway.c)은 단방향 복사·고정 주기 생성과 차단 조건을 구현한다. 출력 타입에는 차량 목적지가 없다. 실제 도너 규칙 목록은 비어 있다. STM32 BSP 소유자는 검증된 규칙마다 독립 스케줄을 두고 상태 전이/복구 때 초기화하며, 송신 큐를 비우고 하드웨어 TX ARM·bus health·차량 awake 조건을 검사해야 한다. 현재 Waveshare 앱은 실물 Add-on의 FDCAN 드라이버를 포함하지 않는다. [호스트 정책 테스트](../firmware/tests/canview/test_donor.c)

## 작업대와 인수 시험

1. PC에서 ESP-IDF v6.1.1 환경을 열고 두 장을 유선 commissioning한다. COM3 기본 모드는 DONOR다. `MOCK` USB 명령 또는 [두 보드 자동 시험](../firmware/espnow-mock/tests/bench.py)으로 모의 입력을 선택한다. [무선 페어링·재현](../firmware/espnow-mock/README.md)
2. 도너 CAN 어댑터를 별도 PC/채널에 연결한다. `python-can`, `pyserial`과 PCAN 사용 시 `uptime`을 준비한다. 예를 들어 PCAN이면 `python firmware/tools/donor_bridge.py --interface pcan --channel PCAN_USBBUS1 --port COM3 --bitrate <측정값> --log donor-first.asc`로 새 원본 로그를 만든다. SocketCAN은 해당 인터페이스가 UP, listen-only, 측정 bitrate인지 먼저 확인한다. 도구는 관측한 모든 ID를 기록하고 0x593 및 완성된 0x7DE 후보만 표시기로 보낸다. 정비기가 필요한 경우 **도너 시험 버스**에 연결한다. [수신 도구](../firmware/tools/donor_bridge.py)
3. 기록에는 전원·IGN·센서 ID/위치·RF 트리거/정비기 조작 시각·학습 상태·표시값을 넣는다. 디지털 압력계와 독립 온도 기준기를 사용해 센서마다 두 점 이상에서 값·부호·배율·상태 전이를 확인한다. 센서 하나를 제거하거나 휴면시켜 ECU의 마지막 유효값 보존 시간을 측정한다. 센서 하나씩 변화시키고 다른 세 바퀴 값을 확인한다.
4. 주기 방송만으로 온도가 없다면 도너 단독 진단에서 압력·온도가 함께 나오는지 확인한다. 실패 시 센서 RF에서는 의미가 있는 온도라도 디스플레이에는 미수신으로 남긴다. 진단 응답 주소·서비스를 실물에서 확인하기 전 능동 질의를 기본 펌웨어에 넣지 않는다.
5. 도너 입력 필요성은 입력 없음→후보 한 개→제거→재인가 순으로 확인한다. 각 조건에서 압력·온도 유무, 오류/재전송, 학습 유지, wake·sleep 전류를 비교한다. 차량 쪽 송신 프레임·추가 ACK·오류 카운터 증가 및 불필요한 웨이크가 없는지 독립 분석기로 대조한다. 도너 배선 단락·분리·게이트웨이 재부팅·OTA 중에도 차량 포트 TX 차단을 계측한다.
6. 장착 승인 시 원본 로그, 커넥터 시점 사진, 실제 수신기/센서 품번, 프로필 버전, 보정 결과와 두 포트 동시 측정 기록을 남긴다. EV 표시 제안과 향후 차량 TX 권한은 별도 문서에서 관리한다. [캐스퍼 EV 디스플레이 제안](casper-ev-display-proposal.md)

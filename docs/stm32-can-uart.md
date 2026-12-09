# STM32 Add-on CAN과 Controller UART

STM32G473CEU6 한 장이 로컬 CAN 채널 HS1·HS2·FT를 소유하고, ESP32-C6는 어느 슬롯에서 수신했는지를 붙여 표시·기록 계층에 넘긴다. 최초 구현은 **슬롯 하나, HS1 Classic CAN**부터 연결한다. STM32의 송신 경로는 내부 루프백에서 정해진 시험 프레임을 송수신해 검증한다. 차량 쪽 기본 프로필은 버스 모니터 모드이며 정상 ACK도 내보내지 않는다.

## 설계 근거

| 참조 | 반영한 결정 |
| --- | --- |
| [panda CAN 큐](https://github.com/commaai/panda/blob/2ac5253ddb7f7533b7f082796cb7016ef71fdd1e/board/drivers/can_common.h) · [호스트 프레이밍](https://github.com/commaai/panda/blob/2ac5253ddb7f7533b7f082796cb7016ef71fdd1e/board/can_comms.h) | CAN 수신·호스트 전송 사이에 유한 버퍼와 손실 계수를 둔다. UART 바이트 경계와 CAN 프레임 경계를 분리한다. PC용 panda USB 포맷·큐 크기는 이 MCU에 이식하지 않는다. |
| [opendbc 송신 검사](https://github.com/commaai/opendbc/blob/3846073c45e548167ffb62d1a85b8f4932c5966a/opendbc/safety/safety.h) · [파서](https://github.com/commaai/opendbc/blob/3846073c45e548167ffb62d1a85b8f4932c5966a/opendbc/can/parser.py) | CAN 주소·버스·길이와 별개로 최종 송신 허가를 STM에서 결정한다. 신호 해석과 수신 주기·카운터·체크섬 판정은 해당 DBC와 도너 로그가 확정된 신호별 계층에서 한다. CRC가 맞는 UART 패킷만으로 차량 송신을 허용하지 않는다. |
| [저장소의 CANView 코덱](../firmware/third_party/canview/shared/protocol/include/canview_wire.h) | 검증된 UART 1.0 envelope, COBS, CRC-32/ISO-HDLC 및 Classic CAN batch 코덱을 재사용한다. 아래 두 메시지는 HexCAN 런타임 전용이다. |

## 배선과 소유권

| 자원 | STM32 Add-on | ESP32-C6 Controller |
| --- | --- | --- |
| 앱 UART | USART2 PA2 TX, PA3 RX, PA1 RTS, PA0 CTS, AF7 | UART1. 슬롯 A의 TX/RX/RTS/CTS는 GPIO6/7/18/19, 슬롯 B는 GPIO20/21/22/23. 3.3 V, 1 Mbaud, 8N1, 양방향 RTS/CTS |
| 리셋 | J201.11 NRST | 슬롯 A GPIO3, B GPIO14. 선택한 슬롯의 UART 준비 후 리셋 해제. 서비스 전용 빌드는 기존처럼 두 장 모두 리셋에 둔다. |
| HS1 | FDCAN1 PA11 RX / PA12 TX, HS1_STB=PA4, REQ=PB0, OE=PB13 | UART로 raw ID·DLC·payload 수신 |
| HS2·FT | HS2 PB5/PB6, REQ=PB1, OE=PB11. FT PB3/PB4, REQ=PB2, OE=PB15. TX_COMMIT=PC6 | 후속 채널 확장. FT는 TJA1055 동작 모드·속도를 별도로 검증한다. |

STM32는 세 TX 요청과 커밋 클럭을 Low로 유지한다. 수신 모드에서 HS1 송신 핀은 CAN AF에 연결하지 않는다. UART0은 J105 콘솔·유선 OTA 전용으로 유지한다. 같은 UART1을 사용하는 슬롯 A/B 동시 수신, ROM 8E1 및 런타임 8N1 간 전환은 이번 실행 경로에 없다. 최신 하드웨어 작업트리와 기준 해시는 [STM32 OTA 문서의 배선표](stm32-uart-ota-design.md)에 기록되어 있다.

하드웨어 대조에는 주 작업트리의 KiCad XML을 사용했다. Base XML SHA-256은 `0f5747d0416fddfa645914702b28616870a805fbe0a89c1ee31ccfa80ed2da65`, Add-on XML은 `0e8758492f8c794a92f05fa63fcf74c1f472bdba61b07e660ae30082f2061eb7`이다. J201과 J203의 HS1 접속점은 같은 버스이며, 차량과 도너를 분리하려면 다른 물리 채널을 사용한다.

## 런타임 계약

C6가 POLL(0xF0)을 보내면 STM은 SNAPSHOT(0xF1) 하나를 반환한다. 두 메시지 모두 UART envelope의 flags=0, session=0을 사용한다. POLL의 본문은 비어 있고 sequence는 매 요청 변경되는 0 이외의 값, correlation은 0이다. SNAPSHOT은 요청 sequence를 correlation에 복사한다. 본문은 모드 1바이트(0=수동 모니터, 1=내부 루프백), 이후 CANView Classic CAN batch다. HS1의 로컬 bus_id는 0이다. 11/29비트 ID와 DLC 0–8을 보존한다. 타임스탬프는 STM이 FIFO에서 꺼낸 시각(µs)이며 각 보드 부팅 기준이다. C6는 물리 슬롯과 현재 대기 중인 correlation을 확인하고, 손상·지연·중복 응답을 폐기한다.

제어 루프는 CAN FIFO와 UART RX/TX를 번갈아 유한량씩 처리한다. CTS가 막힌 동안에도 CAN을 읽고, 소프트웨어 큐가 가득 차면 새 프레임을 버리고 손실을 알린다. HW FIFO 손실 플래그는 누락 발생을 뜻하며 정확한 개수는 알 수 없다. CRC 오류는 다음 0 구분자에서 복구한다. 응답 유실 시 호스트는 새 POLL로 진행한다. 이 raw 스트림은 손실 가능하며 무손실 블랙박스 용도로 검증되지 않았다.

STM은 마지막 유효 POLL 토큰과 직렬화한 응답 하나를 보관한다. 같은 토큰이 연속으로 들어오면 기존 응답을 돌려주고 RX 큐는 한 번만 소비한다. 임의의 과거 요청을 재생하는 기능은 없다. C6는 시작 후 1초 무응답, 연결·단절·복구 전환을 기록한다. 손실만 있고 프레임 수가 0인 배치도 손실 하한을 남긴다. STM 자체 리셋에서는 큐·캐시와 시간이 초기화된다.

## 외부 CAN 송신 확장

차량 측은 기본 수신 전용, 2W200 측은 별도 버스다. 후속 외부 TX는 슬롯·채널·ID·길이·주기·기한을 가진 로컬 허용 목록, 수신 근거의 신선도, 물리 점퍼·전압 감독·래치 피드백이 전부 일치할 때만 송신 큐에 수용한다. 큐 등록, 버스에서의 전송 완료, 거절·타임아웃을 별개 결과로 기록한다. 링크 단절·버스오프·리셋·OTA 인계 때 대기 TX를 폐기하고 송신 허가를 해제한다. 차량↔도너 자동 전달이나 무제한 raw 송신 명령을 정의하지 않는다. 도너의 실제 입력 형식이 검증되면 해당 채널의 허용 목록을 추가한다.

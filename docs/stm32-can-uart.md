# STM32 Add-on CAN과 Controller UART

슬롯 A와 B의 STM32G473CEU6가 각각 HS CAN 두 채널과 fault-tolerant CAN 한 채널을 소유한다. 이 문서의 런타임 계약은 기존 Classic 제어 경로다. 일반 게이트웨이 설정·CAN FD·자동 감지·원시 기록에는 [6채널 게이트웨이 사용법](controller-capabilities.md)의 `GW` 콘솔을 사용한다. C6의 두 슬롯 프로필은 여섯 채널을 함께 수신한다. 매 부팅 시 모든 채널은 읽기 전용(RO)이며, 쓰기(RW)는 슬롯별·채널별로 로컬 콘솔에서 요청한다. 차량↔도너 자동 전달은 별도 기능이다.

## 설계 근거

| 참조 | 반영한 결정 |
| --- | --- |
| [panda CAN 큐](https://github.com/commaai/panda/blob/2ac5253ddb7f7533b7f082796cb7016ef71fdd1e/board/drivers/can_common.h) · [호스트 프레이밍](https://github.com/commaai/panda/blob/2ac5253ddb7f7533b7f082796cb7016ef71fdd1e/board/can_comms.h) | CAN 수신·호스트 전송 사이에 유한 버퍼와 손실 계수를 둔다. UART 바이트 경계와 CAN 프레임 경계를 분리한다. PC용 panda USB 포맷·큐 크기는 이 MCU에 이식하지 않는다. |
| [opendbc 송신 검사](https://github.com/commaai/opendbc/blob/3846073c45e548167ffb62d1a85b8f4932c5966a/opendbc/safety/safety.h) · [파서](https://github.com/commaai/opendbc/blob/3846073c45e548167ffb62d1a85b8f4932c5966a/opendbc/can/parser.py) | CAN 주소·버스·길이와 별개로 최종 송신 허가를 STM에서 결정한다. 신호 해석과 수신 주기·카운터·체크섬 판정은 해당 DBC와 도너 로그가 확정된 신호별 계층에서 한다. CRC가 맞는 UART 패킷만으로 차량 송신을 허용하지 않는다. |
| [저장소의 CANView 코덱](../firmware/third_party/canview/shared/protocol/include/canview_wire.h) | 검증된 UART 1.0 envelope, COBS, CRC-32/ISO-HDLC 및 Classic CAN batch 코덱을 재사용한다. 아래 네 메시지는 HexCAN 런타임 전용이다. |

## 기본 BOM과 슬롯 배선

| J203 (H/L) | 채널 및 속도 | FDCAN RX/TX | 송신 허용 점퍼 | 요청/OE 피드백 |
| --- | --- | --- | --- | --- |
| 2/3 | HS1, 500 kbit/s | FDCAN1 PA11/PA12 AF9 | JP201 | PB0/PB13 |
| 4/5 | HS2, 500 kbit/s | FDCAN2 PB5/PB6 AF9 | JP202 | PB1/PB11 |
| 6/7 | FT, 125 kbit/s | FDCAN3 PB3/PB4 AF11 | JP203 | PB2/PB15 |

J203.1은 GND다. 세 점퍼의 기본 조립은 OPEN이며 Legacy J101용 R228–R233은 모두 DNP다. 슬롯 A/B의 표가 동일하다. RO는 FDCAN의 bus monitoring과 TX 핀 격리를 함께 사용한다. TCAN1044A의 STB는 수신할 때 Low, TJA1055의 STB와 EN은 정상 수신할 때 모두 High다. FT는 저속 fault-tolerant CAN PHY이며 보드에 4.7 kΩ 바이어스가 있다. FT 수신 중 INH·대기전류와 다른 노드의 바이어스 영향은 실측 대상이다. [기본 BOM](BOM.md) · [TCAN1044A](https://www.ti.com/lit/ds/symlink/tcan1044a-q1.pdf) · [TJA1055](https://www.nxp.com/docs/en/data-sheet/TJA1055.pdf)

하드웨어 대조에는 주 작업트리의 KiCad XML을 사용했다. Base XML SHA-256은 `0f5747d0416fddfa645914702b28616870a805fbe0a89c1ee31ccfa80ed2da65`, Add-on XML은 `0e8758492f8c794a92f05fa63fcf74c1f472bdba61b07e660ae30082f2061eb7`이다. 기본 조립에서는 HS1 트랜시버가 J203.2/.3에 연결되고, R228·R229가 미실장이므로 J201.13/.14는 HS1에서 분리된다. Legacy J101 옵션으로 두 0 Ω 저항을 실장하면 J201에도 같은 HS1이 연결된다. 차량과 도너는 각각 다른 물리 채널에 연결한다. [조립 BOM](BOM.md)

## 모드 전환과 실패 처리

1. 로컬 MODE 요청은 한 슬롯의 HS1·HS2·FT 세 비트를 함께 지정한다. RW 전환 시 STM은 TX 핀을 우선 분리하고, 기존 하드웨어 송신 대기를 지운 뒤 요청선·PC6 커밋과 래치 Q 세 개를 대조한다. RW에는 전압 감독 신호 PB12 High도 필요하다. 기본 OPEN 점퍼에서는 RW가 거절되고 해당 슬롯은 RO로 복귀한다. 전환 중에는 같은 STM의 세 FDCAN을 재설정하므로 수신 공백이 생길 수 있다.
2. RW에서는 CAN 컨트롤러가 정상 프레임에 ACK를 보낼 수 있다. 명시적인 데이터 송신은 STM에 컴파일한 채널·ID·IDE·DLC·최소 주기 허용 목록으로 한 번 더 검사한다. 기본 목록은 격리 벤치용 표준 ID 0x321, DLC 4, 채널별 최소 100 ms다. 자동 재전송은 꺼져 있고 한 Add-on에서 한 번에 하나의 하드웨어 발신만 대기한다. 도너용 메시지는 도너 실측 후 별도 프로필로 추가한다. [기본 송신 규칙](../firmware/stm32-addon/app/bench_tx_rules.inc)
3. 송신 요청 때와 RW 유지 중에 감독 신호와 OE를 확인한다. 버스오프, 래치 불일치, 30 ms 이상 밀린 송신을 감지하면 그 슬롯의 송신을 해제한다. Q는 래치되므로 점퍼를 여는 것만으로 이미 허용한 송신을 즉시 취소할 수 없다. 점퍼는 BOM 지시대로 전원을 끄고 조립한다. STM은 새 양방향 제어 확인이 300 ms 끊겨도 RO로 복귀한다.
4. C6는 명시적인 SET 성공 후에만 해당 마스크로 TX를 허용하고, 연결이 유지되는 동안 GET으로 상태를 확인한다. C6–STM 오류 뒤에는 새 SET가 필요하다. 로컬 콘솔을 닫는 것만으로는 C6–STM 링크가 끊어지지 않으므로 작업 종료 시 RO를 명시한다. 유효한 C6 OTA manifest 확인 후 첫 플래시 쓰기 전에 사용 중인 슬롯들을 리셋에 둔다. 설치가 중단돼도 다음 부팅까지 유지한다.

300 ms는 STM 실행 루프가 동작할 때의 UART 기한이다. CPU 정지는 LSI 기반 IWDG가 별도로 감시한다. 리셋 이후 RO 복귀 과정과 전압 감독·TX 래치·CAN 동시 계측 절차는 [워치독과 CAN 복구](watchdog-recovery.md)에 있다.

## Add-on 자동 감지

Controller 로컬 콘솔의 `CAN SLOTS`는 같은 시점의 두 슬롯 상태와 응답 중인 Add-on 수를 반환한다. 예를 들어 `HXCAN addons=1 A=NO_REPLY B=ONLINE`은 슬롯 B의 STM만 응답한 경우다. 슬롯은 J102=A, J103=B의 전용 UART 배선으로 식별한다. 기본 BOM의 Base 소켓에는 장착 여부를 읽는 전용 접점이 없다. 미장착, 무전원, UART 단선, STM 격리는 모두 응답이 끊길 수 있다. [보드 리셋과 슬롯 배선](stm32-uart-ota-design.md)

| 표시 | 판정 |
| --- | --- |
| PROBING | 이 프로필에서 사용할 슬롯이다. 폴링 시작 후 첫 1초 동안 응답을 기다린다. |
| ONLINE | 최근 1초 내 이 슬롯의 현재 POLL에 CRC와 형식, 요청 번호가 맞는 SNAPSHOT을 받았다. CAN 레코드가 0개여도 집계한다. |
| NO_REPLY | 활성 슬롯에서 1초 이상 유효한 응답을 받지 못했다. 이후 정상 응답 한 건으로 다시 집계한다. |
| DISABLED | 현재 프로필에서 이 슬롯용 UART를 사용하지 않는다. |
| INHIBITED | 펌웨어가 슬롯 실행을 차단했다. 카운트에서 제외한다. |

DUAL 빌드 한 개로 0장, A만, B만, 2장을 모두 판별한다. 단독 A/B 또는 서비스 전용 빌드에서는 사용하지 않는 소켓이 DISABLED다. 기존 UART 폴링이 감지에 필요한 정보를 제공한다. 조회는 캐시만 읽고, 슬롯을 리셋하거나 CAN에 프레임을 보내지 않는다. 연결 상태가 바뀌면 슬롯 작업자가 로컬 로그에 개수와 A/B 상태를 기록하고 설정된 무선 진단 경로로도 전달한다. 화면에 ONLINE으로 남는 1초는 쓰기 허가와 독립적이다. 명령에는 기존의 50/100 ms 시간 제한 및 STM의 300 ms 허가 만료가 적용된다.

## C6–STM UART 자원

모든 슬롯은 3.3 V, 1 Mbaud, 8N1, RTS/CTS를 사용한다. STM은 USART2(PA2 TX, PA3 RX, PA1 RTS, PA0 CTS)를 쓴다. C6의 TX/RX/RTS/CTS는 A=GPIO6/7/18/19, B=GPIO20/21/22/23이다. NRST는 A=GPIO3, B=GPIO14다.

| C6 빌드 | 슬롯 UART | 실행 중 콘솔·유선 OTA |
| --- | --- | --- |
| 서비스 전용(기존 기본값) | 두 슬롯 모두 리셋 | J105 UART0 |
| A 또는 B 단독 | UART1을 해당 슬롯에 배정 | J105 UART0 |
| DUAL, 총 여섯 버스 | A=UART1, B=UART0 | J104 네이티브 USB Serial/JTAG. J105의 런타임 서비스는 J104로 이동한다. |

두 슬롯에 독립 UART·파서·요청 상태가 있고 C6 작업자 하나가 두 포트를 번갈아 서비스한다. STM은 세 RX FIFO를 순환하고 원본 프레임에 로컬 bus_id(0=HS1, 1=HS2, 2=FT)를 보존한다. 타임스탬프는 해당 STM이 FIFO에서 꺼낸 시각(부팅 기준 µs)이다. 슬롯당 큐 32개, 응답당 최대 12개이며, 손실 계수는 해당 슬롯의 합계 하한이다. [ESP32-C6 UART](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-reference/peripherals/uart.html)

## UART와 로컬 명령의 결과

C6 POLL(0xF0)에 STM은 SNAPSHOT(0xF1, 모드 1바이트+CANView Classic CAN 배치)을 돌려준다. 같은 POLL을 다시 받으면 캐시한 배치를 반환한다. CONTROL(0xF2)과 RESULT(0xF3)는 그 POLL 토큰과 부팅별로 시드한 SNAPSHOT 번호에 결합한다. 한 쌍에 한 명령만 허용하며 동일 명령 재수신은 캐시된 결과를 반환한다. 이 상관관계와 CRC는 PCB 내부 UART의 중복·손상 처리용이다. ESP-NOW 로그 수신기로부터 CAN 명령을 받는 경로는 없다.

| 명령 | 본문 | 결과의 의미 |
| --- | --- | --- |
| GET_MODE | op | STM이 보고한 현재 3비트 RW 마스크 |
| SET_MODE | op, mask | 요청과 실제 허용 마스크 대조. 거절 시 결과에 실제 마스크 동봉 |
| TX | op, bus, IDE, DLC, 32비트 LE ID, 0–8바이트 | HW_QUEUED는 TX FIFO 접수다. 전선에서 ACK됐는지는 독립 분석기로 검증한다. |

TIMEOUT_UNKNOWN은 응답을 확인하지 못한 경우다. C6는 단발 TX를 자동 재시도하지 않는다. RO/RW 전환, 상태 확인, 송신 예시는 [빌드 및 벤치 절차](../firmware/stm32-addon/README.md)에 있다.

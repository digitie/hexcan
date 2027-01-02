# TwoCAN Rev D

12 V 차량용 **CAN FD 2채널 + LIN 1채널** 단일 보드. STM32G474CEU6 한 개가 세 버스를 제어한다. [HexCAN의 76db8ca](https://github.com/digitie/hexcan/tree/76db8ca)에서 STM32, CAN 트랜시버와 보호소자, 클럭, SWD 핀 구성을 가져왔다. ESP32-C6가 무선 통신과 송신 허가를 담당한다. 별도 로직이 두 MCU의 생존 신호와 허가 신호를 확인해 세 TXD 경로를 함께 개폐한다.

[KiCad 10 프로젝트](../../hardware/TwoCAN/twocan.kicad_pro) · [회로도 PDF](../schematics/TwoCAN/twocan.pdf) · [PCB](../../hardware/TwoCAN/twocan.kicad_pcb) · [BOM](BOM.md) · [전원 성능과 안정성](power.md) · [검증과 잔여 시험](checks.md) · [방열 경로 확대도](thermal-vias.png)

| 항목 | 설계 |
|---|---|
| 케이스 | Fischer AKG 41 16 50, PCB 48.00 × 32.90 × 1.60 mm, 4층 |
| 전원 | 외부 퓨즈가 있는 12 V 입력 → 역극성 보호·TVS → 5 V 벅 → 3.3 V 벅 |
| CAN 1·2 | 독립 TCAN1044AVDRBRQ1 두 개, 공통 GND, 120 Ω 종단 각각 기본 미실장 |
| LIN | TLIN2029ADRQ1, 지휘 노드 기본 실장, 응답 노드로 변경 가능 |
| 무선 | ESP32-C6-MINI-1U-H4, 외장 2.4 GHz 안테나 필요 |
| 클럭 | HSE 16 MHz, LSE 32.768 kHz |
| 디버그 | J202 2×3, 2.54 mm SWD·NRST·BOOT0 패드, 헤더 미실장 |

**시제품 설계 단계**다. 차량용 적합성, 패널 가공, 하네스 체결, 실물 통신, 대기전류는 검증 전이다. 펌웨어는 포함하지 않는다.

**기본 상태는 송신 차단이다.** Rev A의 LIN EN은 PA4에서 PC4로 이동했다. 두 MCU 모두 [기동 순서와 송신 허가 규약](interlock.md)을 구현해야 한다.

Rev D는 TPS3842A011DRLRQ1 두 개(U103과 U105)가 각각 STM32·송신 타이머와 ESP32-C6의 3.3 V 저전압을 감시한다. C110은 22 µF로 증설했다. 두 MCU의 디버그 리셋은 서로 독립적이다.

## 커넥터

**기존 HexCAN FT 하네스를 그대로 연결하지 않는다.** J203의 6번은 LIN, 7번은 GND로 바뀌었다. 두 CAN 버스는 서로 직접 연결되지 않는다. 핀 번호는 PCB 패드 기준이다. J203은 하면에 있어 플러그를 보는 방향과 보드 위에서 보는 방향을 구분한다.

| 핀 | J101 상면 전원 | J203 하면 버스 | J202 상면 디버그 |
|---:|---|---|---|
| 1 | +12 V | GND | GND |
| 2 | GND | CAN1 H | 3.3 V VTREF |
| 3 | | CAN1 L | SWDIO |
| 4 | | CAN2 H | SWCLK |
| 5 | | CAN2 L | NRST |
| 6 | | LIN | BOOT0 |
| 7 | | GND | |

J101은 JST PH S2B-PH-SM4-TB, J203은 JST SH SM07B-SRSS-TB(LF)(SN)이다. ST-Link의 VTREF는 보드 전압 감지용으로 사용한다. J202는 기판을 케이스에서 빼고 접근한다.

## 핀 맵과 기동 상태

| 기능 | STM32 수신 | STM32 송신 | 제어 |
|---|---|---|---|
| FDCAN1 | PA11 / 33 | PA12 / 34 | PA8 / 30 → STB |
| FDCAN2 | PB5 / 43 | PB6 / 44 | PB14 / 27 → STB |
| USART2 LIN | PA3 / 11 | PA2 / 10 | PC4 / 16 → EN |

- FDCAN은 AF9, USART2는 AF7을 사용한다. PA13·PA14는 SWD, PG10은 NRST, PB8은 BOOT0로 확보했다. 디버거 연결 시 NRST 동작과 BOOT0 관련 옵션 바이트를 확인한다.
- 리셋 중 CAN STB와 TXD는 10 kΩ으로 High, LIN EN은 10 kΩ으로 Low, LIN TXD·RXD는 10 kΩ으로 High가 되도록 했다. LIN RXD는 오픈 드레인이다.
- 전원이 살아있는 동안 CAN STB와 LIN EN은 각각 제어할 수 있다. TXD 차단은 세 채널 공통이며 수신 선로는 게이트를 거치지 않는다. 송신 차단 중 CAN 컨트롤러는 버스 모니터 모드로 둔다.
- 외부에서 차단 가능한 퓨즈 전원에 연결한다. 주차 시 전원 유지 제어는 구현하지 않았다.

## MCU 간 연결

| 신호 | ESP32-C6 U104 | STM32 U201 |
|---|---|---|
| SPI CS_N | IO20 · 26 | PA4 · 12 |
| SCK | IO21 · 27 → R115 22 Ω | PA5 · 13 |
| MISO | IO22 · 28 | PA6 · 14 |
| MOSI | IO23 · 29 | PA7 · 15 |
| IRQ_N | IO19 · 25 | PB0 · 17 |
| 생존 펄스 | IO14 · 19 → U401.10 | PB1 · 18 → U401.2 |
| 송신 허가 | IO18 · 24 → U403.6 | 공통 허가 로직에 직접 연결 |

하면 TP101~105는 차례로 GND, EN, IO9, ESP TX, ESP RX다. 3.3 V UART 어댑터의 RX를 TP104, TX를 TP105에 연결한다. 별도 전원은 연결하지 않는다. 외장 안테나 케이블의 체결 높이와 패널 인출 경로는 케이스 실물로 확인한다.

## 실장 선택

| 역할 | D302 | R304 | C303 | C302 | 실장 수 |
|---|---|---|---|---|---:|
| LIN 지휘 노드 | BAV21WS-7-F | 1 kΩ / 0.5 W | 470 pF | 220 pF | 109 |
| LIN 응답 노드 | 미실장 | 미실장 | 미실장 | 220 pF | 106 |

지휘 노드는 VIN_PROT → D302 → R304 → LIN 경로로 바이어스를 공급한다. 다른 지휘 노드가 있는 차량 LIN에 연결하려면 D302·R304·C303을 빼고 펌웨어도 응답 모드로 설정한다. CAN 종단은 버스 물리 끝단에서 필요할 때만 R261(CAN1) 또는 R262(CAN2)를 실장한다.

## 기판

상면 왼쪽에 전원 입력과 변환부, 중앙에 STM32와 클럭, 오른쪽에 두 CAN 채널 및 LIN을 배치했다. 하면에는 ESP32-C6, 인터록 로직, UART 점검 패드와 버스 커넥터, 전원 보호소자 및 선택 종단을 배치했다. 그림은 제조 동박과 실크를 렌더링한 것으로 부품 실장 전 모습이다.

![상면](pcb_top.png)
![하면](pcb_bottom.png)

[양면 부품 배치도](../../hardware/verification/TwoCAN/placement.png)에서 사선은 하면 부품이다. [기본 실장 좌표](../../hardware/verification/TwoCAN/positions.csv)는 좌하단 기준 mm 단위이며 [두 구성의 BOM](../../hardware/TwoCAN/BOM.csv)과 함께 검토한다.

KiCad 10 표준 라이브러리와 프로젝트 상대 경로의 TwoCAN 라이브러리를 사용한다. [KiCad 라이브러리 라이선스](../../hardware/TwoCAN/KiCad9-libraries-LICENSE.md)를 포함했다. 프로젝트 전용 풋프린트는 HexCAN의 Gateway 및 HexCAN_KiCad9에서 옮겨 3D 모델 경로를 변경했다.

ESP32 풋프린트는 HexCAN에 포함된 [Espressif 라이브러리](../../hardware/TwoCAN/Espressif-LICENSE.md)에서 가져왔다. 외부 3D 모델은 별도 설치가 필요하다.

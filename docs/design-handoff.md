# HexCAN 설계 인수인계

## 다음 작업

### HexCAN Controller 범용 펌웨어

**6번 버튼 없는 STM32 업데이트**는 C6가 서명과 슬롯·UID를 확인하고 STM 내장 ROM을 통해 일반 앱을 직접 기록하는 구조다. 최신 Base의 TCA9538 A/B NRST·BOOT0 제어와 PC4 송신 준비 IRQ에 맞췄으며 실물 검증이 남아 있다. 최초 출고 준비, 운영 명령과 실물 인수 항목은 [STM32 설치·복구](stm32-spi-ota.md)에 있다.

6채널의 포트별 RO/RW, 단·양방향 게이트웨이, HS CAN FD, 속도 감지, 자유 포트 매핑과 기록 도구는 [Controller 6채널 사용법·인수 기준](controller-capabilities.md)에 있다. Add-on 두 장과 독립 분석기로 처리량·무송신·FD 타이밍을 검증한다.

STM32가 SPI 필터와 독립적으로 포트별 CAN ID를 RAM에 누적하고 C6가 필요할 때 조회하는 경로를 구현했다. [포트별 CAN ID 목록](controller-capabilities.md#포트별-can-id-목록)

포트·ID별 SPI 필터를 구현했다. STM32가 모니터 큐에 넣기 전에 선별하며, 동일 STM32의 직접 전달과 활성 교차 슬롯 전달은 필터를 우회한다. 실물 혼합 부하 검증은 남아 있다. [필터 사용법과 검증 조건](controller-capabilities.md#spi로-내보낼-can-프레임-필터)

### 2W200 설치 프로필

TPMS 전용 기능의 추가 구현은 별도 지시가 있을 때 재개한다. 기존 TPMS 경로는 공통 필터를 검증하는 예제로 사용한다. 아래 1~5번은 캐스퍼 EV와 2W200을 사용하는 첫 설치 프로필의 기록과 후속 과제다. COM3·COM4 시험은 Display와 무선 경로의 벤치 근거다. [COM3·COM4 시험 기록](2w200-pdf-design.md)

| 순서 | 추가 구현과 담당 | 완료 판정 |
| --- | --- | --- |
| 1. 실제 수신 경로 | **구현 완료.** 설치 프로필의 `GW DONOR`로 물리 슬롯·포트를 지정한다. 기본 설계 예는 한 Add-on의 HS1=차량, HS2=도너다. 호스트에서 동일 CAN ID의 다른 포트와 이전 세대, 잘못된 프레임 형식을 차단했다. [Controller 설정](controller-capabilities.md#tpms-수신-포트) | 실물에서 두 슬롯에 같은 ID를 재생해 선택한 출처만 Display에 도착하는지 확인한다. CAN 단선·슬롯 재시작·큐 포화 시 표시가 만료되고 양쪽 CAN의 송신이 0건인지 독립 분석기로 확인한다. |
| 2. 압력·온도 | `0x593` 원시 방송과 `0x7DE` 진단 후보를 실제 Controller 수신 경로에 연결했다. 브로드캐스트에 온도는 없으며, 진단 후보는 선택한 물리 포트에서만 조립한다. [수신 경로와 검증 범위](2w200-pdf-design.md#controller의-수동-수신) | 실물에서 각 바퀴의 압력·온도를 두 기준점 이상에서 대조하고 센서 위치·단위·배율·결측 조건을 버전 있는 2W200 프로필로 확정한다. |
| 3. 도너 구동 | **STM32 Add-on**의 도너 전용 송신 경로에 근거가 확보된 규칙을 연결한다. 기존 정책 모듈은 Classic 프레임 복사와 주기 상수를 다루며, 현재 STM 송신 목록은 벤치용 `0x321`이다. 휠 변환·생성 또는 온도 획득용 능동 진단은 실제 수신기가 요구한 기능만 추가한다. | 도너 접속점 전체 로그에서 `0x1F1/0x386/0x387`의 DLC·주기·방향·배율·체크섬을 대조하고, 입력 없음/속도만/펄스만/둘 다에서 등록 센서 수신과 신규 위치 학습을 각각 확인한다. 차량 HS1은 계속 RO이며, 입력 만료·오류·리셋 때 도너 송신이 중단된다. [기존 정책](../firmware/components/donor_gateway/donor_gateway.c) · [기본 송신 목록](../firmware/stm32-addon/app/bench_tx_rules.inc) · [현장 기록 도구](2w200-wheel-capture.md) |
| 4. 캐스퍼 EV 표시 데이터 | **STM32·C6**에서 확인된 차량 신호를 해석해 출처·단위·유효 시각과 함께 Display로 보낸다. 표시 SOC, 팩 전압·전류로 구한 구동/회생 전력, 충전 상태·전력을 우선한다. Controller의 HS 포트는 Classic과 FD를 기록할 수 있다. | 장착 접속점에서 Classic/FD와 비트율을 먼저 확인한다. FD에서만 얻는 항목은 해당 신호의 출처와 디코더, Display 전달 계약을 정의한다. 클러스터·충전기 대조와 신호 유실·절전 복귀 재생시험을 통과한 값부터 공개한다. [EV 신호 제안](casper-ev-display-proposal.md) |
| 5. 주차·기상 | **Controller·Add-on**에 차량 휴면, 도너 전원 유지·차단, PHY·무선 절전, 재기동 후 RO 복귀 정책을 적용한다. 전압과 유지 시간은 실제 하네스와 도너를 측정해 정한다. | B+/IGN 조합별 12 V 전체 분기 전류, 불필요한 차량 wake 유무, 기상 후 첫 유효 샘플까지 걸린 시간, 도너 센서 학습 유지 여부를 기록한다. [전원 시험 조건](2w200-pdf-design.md) |

**차량 CAN 명령**은 위 TPMS 경로와 별도 확장이다. 실제 사용할 기능이 정해지면 차량 상태, 물리 송신 허가, 명령 만료와 응답 판정을 기능별로 정의한다. **Wi-Fi 병행·ESP-NOW v2 대용량 전송**도 기존 무선 OTA의 지연·처리량을 세 노드에서 측정한 뒤 도입 여부를 결정한다. [차량 명령 확장](casper-ev-display-proposal.md) · [무선 병행안](c6-radio-topology.md)

1번과 2번의 호스트 시험은 기존 COM3·COM4 시험의 합성 입력 벡터를 사용했다. 실물이 오면 기존 PCAN/SocketCAN 수신 도구로 2W200 접속점의 전체 ID와 정비기 측정값을 함께 기록한다. Controller의 초당 요약 로그만으로는 주기나 유실을 판정하기 어렵다. [원본 기록 절차](2w200-wheel-capture.md)

### 보드별 실물 인수와 후속 작업

STM32G473 Add-on 입고 시 [여섯 CAN 채널의 실물 인수 절차](../firmware/stm32-addon/README.md)를 따른다. 기본 점퍼 OPEN에서 무송신과 RW 거절을 확인한 후, 격리 벤치에서 슬롯별·채널별 RW와 ACK, 두 슬롯 동시 부하·손실 및 전원 복귀를 확인한다. 도너용 메시지 규칙과 차량 DBC 연동은 별도 작업이다. [CAN·SPI 설계](stm32-can-spi.md)

같은 지그에서 `CAN SLOTS`의 0장·A만·B만·2장 판정과 워치독 재기동 전후의 NRST·송신 허가 래치·오류 프레임을 대조한다. 호스트 시험으로 확인한 범위와 실물 측정 항목은 [워치독과 CAN 복구](watchdog-recovery.md)에 기록했다.

HexCAN Debug는 순정 Seeed Studio XIAO ESP32C6를 사용한다. XIAO·Controller·Waveshare Display 실물이 모이면 세 보드를 등록하고, Debug 연결·분리와 대상별 OTA 중 양쪽 로그 및 TPMS 갱신 간격을 측정한다. Controller 실물에서는 J105 유선 업데이트도 확인한다. [무선 인수 조건](c6-radio-topology.md) · [펌웨어 설치·시험 기록](c6-radio-update.md)

Add-on 실물에서 BOOT0·NRST로 진입하는 ROM 복구, A/B 슬롯 독립성, 차량 CAN 송신 차단 파형을 확인한다. [STM32 SPI 업데이트 설계](stm32-spi-ota.md)

2W200 도너 입고 시 [압력·온도 검증 순서 및 로그 판독](2w200-pdf-design.md)을 사용한다.

2W200 작업은 [도너 게이트웨이 인수 시험](2w200-gateway.md)을 따른다. 두 C6 벤치 다음 단계는 실물 도너 단독 CAN과 정비기 관측을 대조해 압력·온도와 꼭 필요한 입력을 확정하는 일이다. [캐스퍼 EV 신호 우선순위](casper-ev-display-proposal.md)

휠 입력은 95800-2W200 장착이 확인된 DM 수신기 접속점에서 전체 ID를 기록하는 일이 먼저다. DM의 OBD 휠 속도 프로필은 0x1F1이고 수신기가 쓰는 ID는 미확인이다. 도너의 DLC·펄스 형식·주기를 확인한 뒤 네 조건에서 등록 센서 측정과 신규 위치 학습을 비교한다. [도너 자료와 캡처 조건](2w200-dm-evidence.md) · [휠 입력 설계와 COM3 시험](2w200-wheel-input.md)

RT‑6080에 맞춰 Base의 전면 공간을 활용하고 공통 Add-on PCB의 길이를 50.20 mm로 줄였다. 기구 및 패널 기준은 [RT‑6080 기구 설계](mechanical/RT6080-fit.md)에 있다.

1. Add-on U214.1의 `TX_READY_NCLR` 분기, `FT_TX_OE`, `HS1_TX_ARMED_REQ` 등 남은 송신 인터록을 연결한다. [Add-on DRC](../hardware/verification/Addon-drc.json)
2. Base J102의 전원·접지·리셋 분기, `VIN_OR` 분기와 J101–J102/J103 하네스의 미연결 채널을 배선한다. [Base DRC](../hardware/verification/Base-drc.json)
3. 두 보드의 구리면을 채우고 미연결, DRC 위반, 회로도 불일치, ERC 오류를 확인한다. A/B 슬롯을 조립한 상태에서 케이블 체결과 리셋 접근성을 확인한다.

## Add-on FT 핀 확정

STM32G473CEU6의 48핀 UFQFPN에서 FT는 FDCAN3의 AF11을 사용한다.

| 신호 | MCU·송신 버퍼 쪽 | 상대 핀 |
| --- | --- | --- |
| `FT_RXD` | 41번 PB3 · FDCAN3_RX | U204 6번 출력 |
| `FT_TX_MCU` | 42번 PB4 · FDCAN3_TX | U210 2번 입력 |
| `FT_TX_PHY` | U210 4번 출력 | U203 2번 TXD |

기존 PB10(22번)과 PB11(24번)은 회로도에서 미사용으로 표시했다. DS12712 Rev 5 표 13의 PB10/PB11 FDCAN3 표기는 제조사가 확인한 문서 오류다. 디버그에는 PA13/PA14의 SWD를 사용하고 PB3/PB4는 FT 신호에 할당한다. [ST 데이터시트 표 12·13](https://www.st.com/resource/en/datasheet/stm32g473cb.pdf) · [ST 정정 답변](https://community.st.com/stm32-mcus-products-25/stm32g473-fdcan-pinout-contradiction-163472)

새 패드는 U204·U210 쪽인 U201의 왼쪽 가장자리에 있다. 패드 중심 간 평면 거리는 RX 13.31 → 6.39 mm, TX 10.03 → 3.91 mm로 줄었다. U201은 앞면, U204·U210은 뒷면에 있어 층 전환이 필요하다. 주변 부품과 간격을 확보할 수 있는 U204·U210 이동 후보를 찾지 못해 두 IC의 기존 위치를 사용한다.

FT TX 입력 풀업 R242는 뒷면 (91.75, 100.50) mm, 180°로 이동했다. R242.2에서 U210.2까지 패드 중심 거리는 11.65 → 4.76 mm로 줄었다. R242.1에 3.3 V 연결을 추가하고, 전면과 후면의 접지 동박에 스티칭 비아 네 개를 추가해 L2 접지면에 연결했다.

R242.2–U210.2, PB3–U204.6, PB4–U210.2 및 U210.4–U203.2의 동박 연결을 확인했다. U201 주변의 `BOOT0`, `TX_COMMIT`, `SWCLK`를 다시 배선하고 층 전환 공간을 확보했다. MCU 전원 분기를 복구하고 L3의 5 V 영역을 국소 확장했다.

### Add-on 전원 및 인터록 재배선

J201의 `5V_CAN` 1·2번과 `3V3_SYS` 3·4번을 각각 커넥터 안쪽으로 빼고 전원망에 연결했다. J201.19–R213.1의 `FT_BAT_AON` 경로도 연결했다. 전면과 후면 접지 영역을 L2로 잇는 스티칭 비아를 추가했다.

| 부품 | 위치 (KiCad 좌표) | 연결 |
| --- | --- | --- |
| R210 | 앞면 (108.00, 91.00) mm | 5 V 풀업과 U203.2의 `FT_TX_PHY` |
| R219 | 앞면 (86.00, 88.25) mm | 5 V 풀업과 U204.1의 `FT_RX_5V` |
| R252 | 뒷면 (89.00, 94.25) mm | U214.3의 `TX_COMMIT`과 접지 |

R219와 U203.3 사이의 `FT_RX_5V` 분기는 미연결이다. A/B 두 슬롯에서 R252의 공칭 부품 외곽이 Base 상면 부품과 평면상 겹치지 않는 것을 확인했다.

### Add-on 리셋·디버그·인터록 배선

- C201을 뒷면 (85.50, 100.75) mm로 옮겨 `MCU_NRST` 분기를 재배선했다. C201.2와 R247.2에 각각 L2 접지 비아를 추가했다. 두 슬롯 모두에서 C201의 공칭 부품 외곽과 Base 상면 부품의 평면 간섭이 없음을 확인했다.
- U201.7과 J202.5를 연결했다. 리셋 비아 주변의 `HSE_OUT`과 Y201.2 접지를 다시 배선하고 U201–Y201 및 C203 연결을 확인했다. 리셋 배선에 L2를 국소 사용했으며 접지 구리면은 채움 후 하나의 영역으로 이어져 있다.
- J202.3–U201.36의 `SWDIO`와 U213.1–U213.13의 `TX_READY_NCLR`를 연결했다.
- J201.11과 U211.3의 `MCU_NRST`를 U201.7 및 J202.5에 연결했다. U208.3과 C228.2는 비아를 통해 L2 접지면에 연결했다. `5V_CAN`과 `3V3_SYS`의 인접 분기도 재배선해 다시 연결했다.
- U211.6–U201.25의 `TX_READY_NCLR`와 U201.29–U214.3의 `TX_COMMIT`을 연결했다. `TX_COMMIT`은 R252.1까지 이어진다. `TX_READY_NCLR`의 U213·U214 분기에는 미연결 2건이 남아 있다.

| 재배치 부품 | 뒷면 위치 (KiCad 좌표) | 확인한 연결 |
| --- | --- | --- |
| R245 | (84.25, 94.00) mm · 180° | 2번 접지 |
| R249 | (107.25, 99.75) mm · 90° | 2번 접지, 1번–JP201.2 |
| Q204 | (73.00, 99.00) mm · 180° | 2번 접지, 1번–R223.2 `FT_EN_NPN_B` |

R245.1의 `FT_TX_OE`와 Q204.3의 `FT_EN_NPN_C`는 미연결이다. 재배치한 세 부품의 공칭 외곽을 A/B 두 슬롯에 대입해 Base 상면 부품과의 평면 간섭이 없음을 확인했다.

## RT‑6080 기구 설계

| 항목 | 설계 기준 |
| --- | --- |
| 케이스 | Case4U RT‑6080, 80 × 60 × 30 mm |
| Base PCB | 최대 외형 76.30 × 54.70 mm, 4,030.375 mm² |
| 공통 Add-on PCB | 외형 50.20 × 19.00 mm, 장당 953.80 mm² |
| 후면 CAN 포트와 A/B 슬롯 중심 간격 | 27.50 mm |
| 전면 PWR–SMA 가로 간격 | 25.10 mm, SMA 위치는 검토용 |

Add-on의 CAN 보호소자와 기존 J203–트랜시버 배선을 유지했다. Base J103을 B 슬롯 바깥쪽으로 11.70 mm 옮기고 네 지지 홀을 공통 Add-on의 H201·H202와 대조했다. 두 Add-on 외곽 사이 거리는 8.50 mm다. 전후면 패널은 RT‑6080 기본 패널에 케이블 개구를 가공하는 방식이다. [조립 STEP](mechanical/RT6080-assembly.step)

### RT‑6080 재배치와 재배선

Add-on의 앞쪽 연장부를 18.30 mm 줄였다. J202를 앞면 (69.90, 99.35) mm에 배치하고 접지, 3.3 V, SWD, 리셋 및 BOOT0를 연결했다. H201과 이에 대응하는 Base의 H101·H103을 옮겼다.

Base 전면 J106과 D101·D102·C104·C116을 새 전면 패널 쪽으로 재배치했다. J106은 뒷면에서 전방으로 체결한다. `BPLUS_IN`, `IG1_IN`, `VIN_OR`를 새 위치에 맞춰 재배선하고, `VIN_OR`의 연장부 상면 11.95 mm 구간을 1.00 mm 폭으로 넓혔다. 층 전환부와 내층 구간의 전류 용량 및 부하 시 온도는 확인이 남아 있다. B 슬롯의 기존 J103 연결을 복구하고 `B_HOST_CTS_N`, `B_NRST`를 연결했다. [Molex J106 도면](https://www.molex.com/content/dam/molex/molex-dot-com/products/automated/en-us/salesdrawingpdf/504/504050/5040500391_sd.pdf)

Base의 SW101·R129와 USB·UART 서비스 접점 J104·J105를 두 슬롯 앞쪽에 배치했다. J101 하네스 접점과 C103은 전원 입력 쪽으로, FT 상시전원 승압부 U106·L102·D115와 주변 소자는 전면 하단으로 옮겼다. 기판면 간격 1.50 mm를 적용한 조립 모델에서 두 Add-on 장착 시 SW101 상부의 수직 접근 공간을 확인했다. 기존 `PCB_Outline.pdf`는 Fischer 케이스 기준이다. RT‑6080 외곽은 각 KiCad 보드의 `Edge.Cuts`와 조립 STEP을 사용한다. [기구 검사](../hardware/verification/mechanical-check.json)

## 마지막으로 확인된 배선 상태

| 보드 | DRC 오류 (미연결 제외) | 미연결 | 회로도–PCB 오류 | 남은 작업 |
| --- | ---: | ---: | ---: | --- |
| Add-on | 0 | 57 | 0 | 남은 송신 인터록과 신호 배선 |
| Base | 0 | 60 | 0 | 남은 전원 분기, 접지, 호스트 및 Legacy 신호 |

KiCad 10.0.6으로 두 보드의 구리 영역을 재충전한 뒤 검사했다. Add-on 길이 조정 전후 미연결은 65 → 57건이다. `GND`, `MCU_NRST`, `TX_COMMIT`, `3V3_SYS`, `5V_CAN`, `FT_BAT_AON`, `FT_TX_PHY`는 0건이다.

Base 재배치 전후 미연결은 75 → 60건이다. J106 입력이 J101과 각 보호 다이오드에 이어지는 것을 확인했다. SW101–R129, J104의 USB 두 신호, U106–L102·D115 승압 스위칭 분기의 동박 연결도 확인했다. [Base DRC](../hardware/verification/Base-drc.json)

두 보드의 ERC 오류는 0건이다. 기존 풋프린트 라이브러리 경고는 Base 105건, Add-on 95건이다. 기존 회로도–PCB 경고는 Base 179건, Add-on 176건이다. 저장소의 DRC·ERC 보고서는 오류 심각도로 생성했다.

후면 커넥터 J203에서 보호소자와 트랜시버까지 HS1·HS2·FT의 H/L 6개 경로를 다시 확인했다. 두 보드의 L2 접지 동박은 충전 후 각각 하나의 영역으로 이어져 있다. 현재 상태는 제작 동결 전이다. [동박 경로 검사](../hardware/verification/path-check.json)

## 작업 파일

아래 경로는 HexCAN 로컬 작업 사본 기준이다.

| 경로 | 내용 |
| --- | --- |
| `hardware/Gateway_Addon/Gateway_Addon.kicad_pro` | 공통 Add-on KiCad 프로젝트 |
| `hardware/Gateway_Base/Gateway_Base.kicad_pro` | Base KiCad 프로젝트 |
| `hardware/verification/Addon-drc.json`, `Base-drc.json` | 보드별 마지막 DRC 결과 |
| `hardware/verification/path-check.json` | CAN 신호 경로 연결 검사 |
| `hardware/verification/mechanical-check.json` | 기구 검사 산출물 |
| `docs/Gateway_Design.docx` | 기존 설계서 |
| `docs/mechanical/` | PCB 외형과 패널 가공 참고 자료 |

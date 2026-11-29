# HexCAN 설계 인수인계

## 다음 작업

Add-on 배선을 먼저 완료한다. A와 B 슬롯은 공통 Add-on PCB를 사용하므로 `hardware/Gateway_Addon/Gateway_Addon.kicad_pro`에서 작업한다. 최신 Base 배선 변경 범위는 전면 J106 주변 전원 및 감지 회로다.

1. `TX_READY_NCLR`의 U213·U214 분기, `FT_TX_OE`, `HS1_TX_ARMED_REQ`의 U213.2 분기 등 남은 송신 인터록을 먼저 연결한다. [Add-on DRC](../hardware/verification/Addon-drc.json)에서 미연결의 패드와 위치를 확인할 수 있다.
2. Add-on의 남은 신호를 배선한 뒤 HS1·HS2·FT의 H/L 경로를 다시 확인한다.
3. Add-on의 미연결, DRC 위반, 회로도 불일치, ERC 오류가 모두 0건인지 확인하고 검증 결과를 갱신한다. 케이스 실물 체결 확인은 별도로 남아 있다.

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

## 확정한 설계

| 항목 | 설계 기준 |
| --- | --- |
| 케이스 | Fischer AKG 41 16 50 |
| Base PCB 본체 | 48.00 × 32.90 mm |
| 공통 Add-on PCB | 최대 외형 49.05 × 14.80 mm, A/B 슬롯 공용 |
| 후면 패널 | 안쪽에 깊이 0.80 mm의 PCB 수용 포켓. CAN 플러그는 기존 후면 창을 통해 직접 체결 |
| 후면 CAN 포트 중심 간격 | 15.80 mm |
| 전면 PWR–SMA 가로 간격 | 15.65 mm |

Add-on의 CAN 보호소자 세 개는 후면 커넥터 바로 위에 배치했다. 트랜시버 CAN 핀은 후면을 향하고, 바이패스 커패시터는 각 전원 핀 가까이 배치했다. 이 배치에 맞춰 L3 전원면을 조정했다. 이전 세션에서는 두 슬롯의 공칭 조립 모델에서 간섭 0건을 보고했다. 실물 체결은 확인하지 않았다.

### Add-on 전방 연장

PCB 앞쪽 끝을 Base 조립 기준 X9.10 mm에서 X0.50 mm까지 연장했다. 외곽 면적은 598.66 → 658.78 mm²다. J202 서비스 패드를 앞쪽 연장부의 상면 (69.90, 99.35) mm로 옮겼다. Add-on A가 Base 리셋 스위치 SW101 위를 덮고, Add-on B는 J105 서비스 영역 일부 위를 덮는다.

Base 전면 전원 커넥터 J106을 뒷면으로 옮겨 Add-on과 같은 쪽으로 돌출하던 간섭을 해소했다. 커넥터의 평면 위치와 전방 체결 방향을 유지했다. 주변 전원 보호소자 D101·D102와 C104·C116을 재배치하고 전원·감지 배선을 다시 이었다. 전면 PWR 패널 개구의 수직 위치는 하부 장착 기준으로 실물 대조 후 확정한다. [Molex J106 도면](https://www.molex.com/content/dam/molex/molex-dot-com/products/automated/en-us/salesdrawingpdf/504/504050/5040501091_sd.pdf)

두 슬롯의 평면 투영을 대조해 Base 상면 C103·C110을 피하는 절개를 적용했다. 연장부 밑의 SW101과 L102는 공칭 기판 간격 1.50 mm를 기준으로 높이를 대조했다. 기존 외형 PDF는 개정 전 도면이며, 개정된 외곽의 기준은 Add-on KiCad의 `Edge.Cuts`다. 실물 조립 공차와 서비스 접근성 확인이 남아 있다. [기구 검사](../hardware/verification/mechanical-check.json) · [C&K SW101 데이터시트](https://www.ckswitches.com/media/1465/kxt3.pdf) · [Murata L102 데이터시트](https://www.murata.com/~/media/webrenewal/products/inductor/chip/tokoproducts/wirewoundmetalalloychiptype/m_dfe252012f.ashx)

## 마지막으로 확인된 배선 상태

| 보드 | DRC 오류 (미연결 제외) | 미연결 | 회로도–PCB 오류 | 남은 작업 |
| --- | ---: | ---: | ---: | --- |
| Add-on | 0 | 66 | 0 | 남은 송신 인터록과 신호 배선 |
| Base | 0 | 79 | 0 | 하네스–DF40 CAN 신호 8개를 포함한 미연결 해소 |

KiCad 10.0.6으로 Add-on 구리 영역을 재충전한 뒤 검사했다. 미연결은 101 → 89 → 86 → 79 → 74 → 66건이다. `GND`, `MCU_NRST`, `TX_COMMIT`, `3V3_SYS`, `5V_CAN`, `FT_BAT_AON`, `FT_TX_PHY`는 0건이다.

Base의 J106 하부 배치 후 BPLUS와 IG1이 각각 하네스 및 보호 다이오드에 연결되고, J106 접지 핀이 뒷면 접지 동박에 연결되는 것을 확인했다. Base 미연결은 80 → 79건으로 줄었으며, 감소한 항목은 `VIN_OR`다. [Base DRC](../hardware/verification/Base-drc.json)

ERC 오류는 0건이다. 기존 라이브러리 관련 경고는 PCB 95건, 회로도 16건이다. KiCad 10.0.6의 기존 회로도–PCB 경고 176건 중 112건은 PCB에 없는 Assembly 및 LCSC 필드, 64건은 계층 이름의 슬래시 표기 차이다. 저장소의 DRC·ERC 보고서는 오류 심각도로 생성했다.

후면 커넥터 J203에서 보호소자와 트랜시버까지 HS1·HS2·FT의 H/L 6개 경로에 동박 연결이 있는 것을 확인했다. L2 접지 동박은 충전 후 하나의 영역으로 이어져 있다. 현재 상태는 제작 동결 전이다.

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

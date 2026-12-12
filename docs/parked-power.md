# 주차 암전류와 대기전력 검토

## 상시 로직 전원으로 변경한 Base

U102(LMR36520ADDAR)는 입력 OR 다이오드와 TVS 뒤의 `VIN_OR`에서 직접 3.36 V를 만든다. IG1과 두 FT의 INH가 모두 해제돼 U107이 5V_CAN을 끈 뒤에도 C6, U111, 두 STM32와 네 TCAN1044AV의 VIO에 전원이 남는다. Q109 소스와 R134를 이 3.36 V에 연결해 C6 GPIO2가 5 V 차단 상태에서도 주 전원을 요청할 수 있다. R127은 5V_CAN에서 공급하므로 주차 중 배터리 측정 분압기는 꺼진다. 이때 GPIO4의 ADC 값으로 배터리 저전압을 판정할 수 없다. [Base 전원 회로](../hardware/Gateway_Base/Base_LogicRail.kicad_sch) · [HOLD 회로](../hardware/Gateway_Base/Base_Power.kicad_sch) · [TI LMR36520](https://www.ti.com/lit/ds/symlink/lmr36520.pdf)

| 기상원 | 주차 시 준비 상태 | 전원 복귀와 확인 |
| --- | --- | --- |
| A·B의 HS1·HS2 | 5V_CAN OFF, VIO ON, STB High. 각 STM32는 NRST 해제와 PA11·PB5의 하강 에지 EXTI를 유지한다. | 유효한 WUP가 만든 RXD 펄스를 STM32가 받아 PC4의 슬롯 IRQ를 Low로 유지한다. C6는 양쪽 IRQ를 감시해 GPIO2 HOLD를 올린다. A는 GPIO3, B는 GPIO14이므로 C6 일반 Light-sleep의 GPIO 기상 설정이 필요하다. 기상에 쓴 첫 CAN 프레임의 완전한 수신은 보장하지 않는다. [TI TCAN1044AV 표 8-2](https://www.ti.com/lit/ds/symlink/tcan1044a-q1.pdf) |
| ESP-NOW | 기존 C6가 같은 채널·STA MAC·페어링 키로 주기적인 RF 수신 창을 유지한다. 수신 창 밖에 도착한 단발 패킷은 유실될 수 있다. | 인증된 요청을 받은 뒤 GPIO2를 올린다. 송신기는 요청과 인증 증명을 함께 재전송하고 중복을 억제해야 한다. 5 V 복귀 후 제품이 RO로 준비됐다는 응답을 별도로 확인한다. [ESP-IDF ESP-NOW 절전](https://docs.espressif.com/projects/esp-idf/en/latest/esp32c6/api-reference/network/esp_now.html) |
| IG1, A·B의 FT | 기존 두 FT는 각각 Go-to-sleep 절차를 끝내 INH를 해제한다. | IG1이나 FT INH가 하드웨어로 U107을 켠다. 로직은 계속 동작하므로 전원 재인가 리셋을 기대할 수 없다. 두 STM32의 PB12에서 감독기 출력 상승을 감지해 C6에 알린다. 5 V 정상·래치 Q Low를 확인한 뒤 RO로 복귀한다. |

현용 펌웨어에는 위 주차 상태 전이, RXD 인터럽트 무장, 무선 수신 창과 승인된 wake 요청 처리, GPIO2 전원 제어가 남아 있다. 5 V가 꺼졌을 때도 슬롯이 SPI로 RO 응답을 보낼 수 있어 이 응답만으로 전원 복구를 판정할 수 없다. U110의 5 V 감시 출력은 TP111에서 측정하며 Add-on U212가 각 채널의 TX 래치를 비동기로 차단한다. MCU 고장이나 리셋에서 송신 승인이 저절로 복구되지 않는지 확인한다.

주차 진입 전에 두 슬롯의 TX 래치 Q가 Low인지 확인한다. STM32의 독립 감시 타이머는 현재 235~271 ms다. Stop 1 진입용 옵션 바이트(IWDG_STOP, nRST_STOP)를 읽어 확인하고, 감시 타이머를 계속 돌리는 정책이면 최단 시간 이내의 주기 기상과 그 전류를 예산에 포함한다. SPI 응답과 기상 원인은 별도로 보관하고 어느 하나라도 남아 있으면 PC4를 Low로 유지한다. C6는 Light-sleep 진입 전에 IRQ를 Low 레벨로 설정한 뒤 이미 들어온 요청도 재확인한다. 무선 데이터와 인증 증명의 400 ms 짝맞춤 외에, 기상 메시지의 용도 구분·피어별 재사용 방지·중복 처리와 슬롯별 전원 복귀 확인이 필요하다. [STM32G4 RM0440](https://www.st.com/resource/en/reference_manual/dm00355726-stm32g4-series-advanced-arm-based-32-bit-mcus-stmicroelectronics.pdf)

**주차 전류 예산.** 3.36 V에서 R248 두 개 약 672 µA(5 V OFF), U211 감지 분압기 두 개 약 215 µA, R119·R120 약 143 µA(두 MCU 리셋 해제)가 흐른다. 이 세 경로만 12 V 입력에서 이상적으로 약 0.29 mA다. 상온, C6 Light-sleep, STM32 두 개 Stop 1, 네 HS VIO Standby 및 두 FT Sleep, buck 효율 80%를 가정한 12 V 부분 예산은 약 **0.58 mA**이며 RF 수신 창과 재시도의 평균 전류는 추가된다. 이전 0.1 mA 비교 목표를 이 구성의 보증 수치로 사용할 수 없다. 주차 환경에서 24시간 B+ 전하, 유효 기상 지연과 고온 전류를 측정해야 한다. [STM32G473 전류 표](https://www.st.com/resource/en/datasheet/stm32g473ce.pdf) · [C6 모듈 데이터시트](https://documentation.espressif.com/esp32-c6-mini-1_mini-1u_datasheet_en.pdf)

**전원 실측.** TP112에서 공칭 3.36 V, TP111에서 5 V 전원 양호를 관측한다. 배터리 입력 저온 시동·역극성·과도전압, 각 슬롯만 장착한 경우, GPIO2 단독 기동, IG1·FT 동시 기상, 각 HS 단독 기상을 시험한다. 선정한 U102는 TI 카탈로그 등급이다. 차량 양산 승인에는 요구 온도·인증 등급과 입력 펄스 시험 조건을 대조해야 한다. U102는 U107의 과전압 차단보다 앞에 있고 VIN_OR 4.2–65 V가 권장 동작 범위다. 12 V 단자에서 4.2 V까지 내려가는 시동 파형의 로직 유지 여부는 전단 다이오드 강하와 함께 시험한다. 무선 TX 부하 과도, 출력 리플, 5 V 차단 시 남는 잔류전압·역전류, 송신 인터록과 양방향 CAN도 다시 확인한다.

**실장과 기구.** RT‑6080 모델에서 하면 U102와 케이스의 최소 거리는 4.15 mm, L103은 1.35 mm다. PCB 하면 높이 7.85 mm, 이 위치의 케이스 바닥 안쪽 높이 2.00 mm를 기준으로 계산했다. PCB 처짐과 기구·실장 공차는 실물에서 확인한다. U102 입력 핀에서 C142까지 VIN 2.58 mm, PGND 2.45 mm이며 두 경로는 하면에서 비아 없이 연결한다. U102.8에서 L103.1까지 3.82 mm다. D101 공통 출력에서 두 개의 0.125 mm 구간을 우회하는 0.65 mm VIN_OR 공급선(54.42 mm, 층 전환 Ø0.30 mm 비아 2개)을 추가했다. 0.45 mm 미만 배선을 제외해도 D101.1과 U102.2가 연결된다. 출력 커패시터는 하면 0.80 mm 동박으로 연결하고, 3.36 V 분배면에는 Ø0.30 mm 관통 비아 두 개를 병렬로 연결했다. 노출 패드의 도금 홀 8개를 충전·동도금하도록 제조사에 지정한다. [제조 지시](../hardware/fabrication/README.md)

Base 최종 KiCad 검사에서 미연결·DRC 위반·회로도 불일치·ERC 오류는 각각 0건이다. ERC에는 기존 NPN 심볼 라이브러리 경고 3건이 남았다. Gerber와 IPC-D-356를 대조한 1,035개 패드·비아에서 쇼트와 단선은 각각 0건이다. [DRC](../hardware/verification/Base-drc.json) · [ERC](../hardware/verification/Base-erc.txt) · [제조 패키지와 해시](../hardware/verification/fabrication-package.json)

## 변경 전 보드의 암전류 분석

아래의 회로·전류 예산 기준은 `main`의 `a8f5b7a`, 12 V 상시 B+에 연결한 Base 한 장과 송수신형 공통 Add-on 두 장이다. 두 회로도에서 다시 추출한 KiCad 넷리스트를 보관본과 대조해 모든 핀 연결과 부품값이 일치함을 확인했다. 아래 전류는 데이터시트와 회로에서 산출한 부분 예산이다. 본체·하네스·도너를 포함한 배터리 전류는 실측 전이다. [Base 넷리스트](../hardware/verification/Base-netlist.xml) · [Add-on 넷리스트](../hardware/verification/Addon-netlist.xml)

## 꺼지는 조건과 다시 켜지는 조건

| 상태 | 계속 동작하는 부분 | 가능한 기능 |
| --- | --- | --- |
| 통신 대기, 6채널 RO | 5V_CAN·3V3_SYS, C6 무선, 두 STM32와 정상 수신 모드의 6개 PHY | 여섯 채널의 프레임 수신. RO는 송신 권한 설정이다. |
| 주 전원 유지, PHY standby | 두 레일과 FT의 INH가 살아 있을 수 있다. | 전원이 공급된 HS PHY는 버스 wake 패턴을 RXD로 알릴 수 있다. 이 상태에서 전체 프레임을 기록하거나 첫 프레임을 확보하려면 별도 시험이 필요하다. |
| 장기 주차, 두 FT 모두 Sleep, IG1 OFF, HOLD 해제 | B+ → D101 → VIN_OR → D113 → FT_BAT_AON → 각 J201.19·R213 → U203 BAT/WAKE. U107 입력부도 상시 연결된다. | IG1, A의 FT, B의 FT가 Base 재기동 경로다. HS 네 채널의 TCAN1044AV에는 주 전원을 다시 켤 INH 배선이 없다. C6 타이머·무선도 3V3_SYS 차단 중 쓸 수 없다. |

두 FT의 INH는 각각 J201.12에서 Base D106·D114로 들어간다. IG1 요청, GPIO2의 PWR_HOLD와 함께 U107 EN/UVLO를 구동한다. 한 슬롯의 INH만 High여도 두 레일이 유지될 수 있다. TJA1055는 STB/EN이 00인 Standby에서 INH를 High로 유지한다. Sleep에서는 INH가 고임피던스가 된다. BAT를 처음 연결하거나 저전압으로 power-on 플래그가 설정되면 정상 모드를 거쳐야 Sleep에 들어간다. 현재 STM32의 `phy_standby()`는 11 → 10 → 00 순서로 **Go-to-sleep(01)을 의도적으로 건너뛴다.** 기존 서비스·오류 복구용 standby 동작은 유지하고 주차용 전이를 따로 두는 것이 적절하다. [STM32 보드 코드](../firmware/stm32-addon/platform/stm32g473/board.c) · [NXP TJA1055 §7.3·표 5](https://www.nxp.com/docs/en/data-sheet/TJA1055.pdf) · [NXP AH0801 §5.1](https://www.nxp.com/docs/en/application-note/AH0801.pdf)

## 12 V 입력 전력 예산

| 조건과 산출 근거 | 예상 기여 | 해석 |
| --- | ---: | --- |
| 6채널 정상 수신, 버스 recessive. HS 4개 × 4.5 mA, FT 2개 × 6 mA | 5 V 레일에서 전형 30 mA, 약 150 mW | 12 V로 환산하면 변환 손실을 제외하고도 이 부품들의 전형 기여만 약 12.5 mA다. C6·STM32·FT의 BAT 전류·I/O·바이어스는 추가된다. [TI TCAN1044A §6.6](https://www.ti.com/lit/ds/symlink/tcan1044a-q1.pdf) · [NXP TJA1055 표 8](https://www.nxp.com/docs/en/data-sheet/TJA1055.pdf) |
| 두 FT Sleep, BAT 계통 유지 | 14 V 규정 시험점에서 전형 25 µA/개, 최대 40 µA/개 | 데이터시트 조건은 RTL·WAKE·INH 전압이 BAT와 같은 경우다. 8–40 V 저전력 모드 표에는 같은 핀 조건에서 최대 75 µA/개가 명시돼 있다. 실장 회로의 INH 전압과 FT 버스 바이어스는 별도로 측정한다. [NXP TJA1055 표 8](https://www.nxp.com/docs/en/data-sheet/TJA1055.pdf) |
| U107 EN/UVLO = 0 V | 전형 2.87 µA, 최대 5 µA | 12 V 데이터시트 조건. U107 SW 뒤의 R130·R131 과전압 분압기는 셧다운 시 상시 직결 분압기로 합산하지 않는다. [TI LM7480-Q1 §7.5·9.4](https://www.ti.com/lit/ds/symlink/lm7480-q1.pdf) |
| R133 3.30 kΩ, IG1와 GND 사이 | IG1 = 12 V일 때 3.64 mA / 43.6 mW | IG1 = 0 V면 이 저항 양단의 소비는 0이다. IG1가 상시 B+로 연결되거나 외부에서 역급전되는 경우를 별도 시험한다. R133은 IG1 방전용이다. |

FT 두 개와 U107의 **서로 다른 데이터시트 시험점**에서 전형값만 합하면 약 53 µA다. 기존 설계 문서의 0.1 mA를 본체의 잠정 비교 목표로 쓸 수 있지만, 단일 12 V 조건에서 보증한 수치도 전체 모듈의 상한도 아니다. D102의 IG1 방향 역누설, D103 TVS, 전원 MOSFET, D113/D116의 바이어스 경로, FT 외부 종단·고장 전류, 온도와 외부 역급전을 포함해 측정한다. 예를 들어 12 V에서 0.1 mA를 30일 유지하면 72 mAh, 10 mA면 7.2 Ah다. 하루 1분간 100 mA로 재기동하는 경우에도 일평균 약 69 µA가 추가된다. [기존 도너 포함 전원 목표](2w200-pdf-design.md)

전원이 남았을 때는 저항 전류도 구분할 수 있다. INH가 전원 유지를 걸면 R101+R102(19.7 kΩ)에 12 V 기준 약 0.6 mA가 흐를 수 있다(실제 INH와 다이오드 강하에 따라 감소). VIN_PROT가 12 V이면 U101 기동 분압기 R137+R138(63.2 kΩ)에도 약 190 µA가 흐른다. 주차 후 이 경로에 전압이 남아 있으면 두 FT와 U107의 누설 전류를 추정하기 전에 전원 유지 원인을 찾는다.

## 최적화 순서

1. **양 슬롯의 주차 진입을 먼저 구현한다.** C6가 GPIO5에서 IG1 OFF를 확인하고 GPIO2로 전원을 유지한 동안, 정상 동작 중인 두 STM32의 송신 승인을 해제한다. 대기 송신을 정리하고 래치 Q·OE Low, TXD recessive를 확인한다. 각 FT는 VCC가 유효할 때 power-on 플래그를 해제한 뒤 STB Low·EN High를 50 µs보다 길게 유지해 Sleep을 요청한다. 양 슬롯 응답을 확인하고 IG1 재인가·새 wake가 없으면 C6가 마지막에 HOLD를 해제한다. 한쪽 무응답, 슬롯 재부팅, stuck-INH, 재기동 반복은 별도 실패 상태로 기록한다. INH는 C6에 개별 판독선이 없으므로 응답만으로 실제 차단을 확정할 수 없다. 복귀는 여섯 채널 RO에서 시작한다. [NXP AH0801 §5.1.3–5.1.6](https://www.nxp.com/docs/en/application-note/AH0801.pdf)
2. **전원이 켜진 동안 유휴 전류를 줄인다.** C6 슬롯 작업자는 다음 10 ms 주기 요청 또는 응답 IRQ까지 대기하고, 읽기 전용 STM32는 FDCAN·SPI 인터럽트로 깨는 CPU Sleep을 사용한다. C6 페어링 라디오는 `WIFI_PS_NONE`을 유지한다. 주차 모드를 구현할 때는 필요한 통신을 완료한 뒤 무선 탐색·송신을 종료할 수 있다. RW 링크 감시 기한, IRQ 누락 복구 경로와 주행 중 프레임 지연을 확인하며 전후 전류를 비교한다. [유휴 절전과 시험 조건](slot-spi.md#유휴-절전-및-주차-전원) · [무선 초기화](../firmware/components/hexcan_pair/pair_radio.c)
3. **주차 중 필요한 기상원을 회로 변경 기준으로 쓴다.** IG1·양 FT 기상만 필요하면 현 PCB에서 먼저 검증한다. HS 트래픽만으로 완전 차단 상태에서 기상해야 한다면 해당 채널에 배터리 도메인의 wake 수신기와 주 전원 EN 경로가 필요하다. 대안은 일부 PHY 전원을 유지하는 방식이며 그 전류를 주차 예산에 포함해야 한다. 주차 중 무선 호출이나 연속 프레임 기록이 필요하면 전원 유지 모드의 예산을 따로 정한다.
4. **전원 유지가 필요한 경우에만 경부하 효율을 추가 최적화한다.** U101 MODE는 BB_VCC, U102 MODE/SYNC는 5V_CAN에 직결돼 두 단 모두 강제 PWM이다. U106의 EN도 5V_CAN에 묶여 FT 보조 승압기가 함께 켜진다. 차기 PCB에서 PFM 설정과 보조 승압 제어를 검토하되, 저전압 기동 시 FT BAT 확보, 양 슬롯 부하 과도, 전원 리플과 EMI를 확인한다. Q101 경유 전압 측정 분압기는 3V3_SYS가 켜진 동안 연결된다. 이 항목들은 주 전원을 실제로 끈 뒤 남는 전류와 분리해 평가한다. [TI TPS552872-Q1 §7.4](https://www.ti.com/lit/ds/symlink/tps552872-q1.pdf) · [TI TPS628503-Q1 MODE/SYNC](https://www.ti.com/lit/ds/symlink/tps628503-q1.pdf)

## 실물 판정

- **전체 전류**는 J106.1(B+)에서 측정한다. J106.3(IG1)은 별도 계측해 IG1 ON·0 V·개방 조건을 구분한다. USB·UART·ST-LINK를 분리하고, 외부 도너·디스플레이도 먼저 분리한 뒤 최종 하네스로 반복한다. Base 단독, A 단독 장착, B 단독 장착, A+B 순으로 값을 기록한다.
- **전원 차단**은 IGN_REQ, 각 J201.12(INH), TP106(FT_BAT_AON), 5V_CAN, 3V3_SYS와 B+ 전류를 함께 관측한다. µA 측정 레인지의 전압 강하로 재기동을 방해하지 않도록 기동 구간과 안정 구간을 모두 수용하는 계측기를 쓴다. 양 슬롯 IDLE, IG1 OFF 후 정차 전이, 레일 소실 후 안정 전류, 재기동 전하와 24시간 적산을 구분한다.
- **반복 기상**은 IG1, A FT, B FT를 각각 단독으로 자극한다. 초기 BAT 인가, IG1 전환 중 FT 트래픽, 한 슬롯 무응답·버스 고착, 충전·주차 중 반복 wake, 상온·고온과 대표 배터리 전압에서 재시험한다. 기상부터 첫 유효 수신까지 지연, 의도하지 않은 송신·차량 wake 여부, 다시 Sleep으로 돌아가는지를 기록한다. 실측 후 본체·외부 장치별 주차 전류 한도와 허용 기상 지연을 확정한다.

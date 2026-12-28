# HexCAN 설계 인수인계

HexCAN KiCad 프로젝트는 [hardware/HexCAN](../hardware/HexCAN/)에 있다. 별도 단일 보드인 [TwoCAN Rev C](TwoCAN/README.md)의 [전원 검토](TwoCAN/power.md)와 [잔여 시험](TwoCAN/checks.md)은 해당 제품 문서에서 관리한다.

[Base 상시 전원 감시](parked-power.md#저전압과-복구) · U115가 ESP32-C6와 U111을 함께 리셋한다. 5V_CAN 차단만으로는 리셋되지 않는다. 두 슬롯의 송신 차단과 저전압 복구, 주차 중 무선 기상을 실측한다.

[J201 고정 · 공통 Add-on 배선 완료](addon-spi-first.md) · 54.20 × 23.00 mm. J101은 Base 하단 4홀 DNP다. 구리면 재충전 후 미연결 0건이며 24 MHz 실측 및 제조사 공정 확인이 남았다.

[Base 센서 허브 및 리셋 분리](base-sensors.md) · GPIO16·17과 J105 서비스 UART의 전환 조건은 이 문서를 우선 적용한다.

[하드웨어 변경 TODO · U111 소형화, Add-on 연장과 SPI, Base 센서 추가](hardware-todo.md)

[주차 대기 후속 구현 순서와 인수 시험](parking-roadmap.md)

> **제작 승인 보류** · [4층 SPI 배선, 비아 충전 지시 및 RT-6080 레일 가공 사양](preflight-rt6080.md)

## 4층 공통 보드 변경

U111은 PCA9538ABSHP로 교체했고 Add-on은 전면으로 2 mm 연장했다. 최신 수치와 센서 검토는 [변경 결과](hardware-todo.md), [SPI 검사](preflight-rt6080.md), [연장부 검사](../hardware/verification/RT6080-extension.json)를 따른다.

## 주차 기상 회로 변경

Base의 3.36 V 로직 전원은 VIN_OR에서 상시 공급한다. 전용 주차 펌웨어는 5 V 차단 중 HS 네 채널 및 ESP-NOW에서 기상하고, 두 슬롯의 전원 양호와 읽기 전용 복귀를 확인한다. [빌드와 실물 검증 조건](parked-power.md#빌드-및-검증) 아래 기존 리비전의 배선 길이·검사 수치는 해당 시점의 기록이다.

## 현재 구성 · 공통 Add-on 두 장

RT‑6080에는 [동일한 4층 Add-on](../hardware/HexCAN/Gateway_Addon/Gateway_Addon.kicad_pro)을 두 장 실장한다. 슬롯마다 MCU 한 개, HS CAN 두 채널, FT CAN 한 채널과 J203 한 개를 갖는다. J201을 A 슬롯의 J102 또는 B 슬롯의 J103에 꽂는다.

Base J105(ESP32-C6 UART0)와 각 Add-on J202(STM32 SWD·BOOT0)에 LXWCONN 2.54 mm 피치 2×3 수헤더 C54930135를 실장한다. Add-on의 ROM USART3 서비스 접점은 TP202·TP203이며 HS2 송신 허용 상태 입력은 PB11이다. 헤더 자리를 확보하면서 Y202와 부하 커패시터 두 개를 함께 회전·이동했고, SW201과 FT 식별 저항 R225를 재배치했다. Y202의 양쪽 MCU 신호는 앞면에서 연결된다. J202를 안쪽으로 옮긴 현재 설계에서 측면 레일 간격은 A 7.197 mm, B 5.897 mm다. 이 레일 간격은 J202 위치의 공칭 기구 검사값이다. [핀맵과 절차](stm32-programming.md) · [헤더·동박 검증 결과](../hardware/verification/service-headers.json)

외부 CAN은 J203, BOOT0는 J201.13, 전용 IRQ는 J201.14를 사용한다. J201.15~18은 NC다. J101은 Base 하단 2×2 전원 직결용 패드로, 기본 DNP다. 기존 5~16번 홀은 삭제했다. C6의 GPIO3·GPIO14는 각각 A/B IRQ로 연결하고, U111이 슬롯별 NRST와 BOOT0를 제어한다. CPU 단독 재시작 시 초기화 이전의 송신 차단 시간은 실물 확인이 필요하다. [확장 IC 부팅 검토](slot-boot.md) · [슬롯 IRQ 구현 당시 검증](../hardware/verification/slot-irq-expander.json)

현재 4층 원본에서 C6 SPI2와 각 STM32 SPI1은 슬롯별 SCK·MISO·MOSI·NSS로 연결된다. Add-on U208·U209·U210의 실제 DCK 핀표에 맞춰 2번을 GND, 3번을 MCU 송신 입력으로 재배선했다. 두 보드 모두 미연결·DRC 위반·회로도 불일치·ERC 오류와 경고 0건이고 Gerber·드릴과 IPC-D-356에서 Base 1,142개, Add-on 653개 패드·비아가 일치했다. 제작 승인은 보류한다. 24 MHz 앱 통신과 송신 인터록 고장 상태는 실측이 남았고 Base SPI 10개 구간에서 [신호 비아 절연부 밖 인접 GND 공백](preflight-rt6080.md)은 0 mm다. 비아 절연부를 포함한 공백 합은 16.91 mm다. [체크리스트 리뷰와 수정 내역](checklist-review.md) · [슬롯 핀맵과 타이밍](slot-spi.md) · [현재 PCB 및 제조 ZIP 해시](../hardware/verification/fabrication-package.json)

장당 54.20 × 23.00 mm 안에 종단 저항과 모든 배선을 수용했다. 간격 4.50 mm로 두 장을 설치했을 때 네 지지 홀의 중심이 일치하고 후면 CAN 개구 두 개와 리셋 버튼에 접근할 수 있다. [이전 50.20 mm 조립 배치도](../hardware/verification/RT6080-dual-addon.png) · [이전 공칭 조립 검사](../hardware/verification/Addon-slot-review.json)

KiCad 10.0.6에서 공통 PCB의 구리면 재충전 후 미연결, DRC 위반, 회로도–PCB 불일치 및 ERC 오류는 모두 0건이었다. 전용 심볼 적용 후 ERC 경고도 0건이다. 현재 PCB의 GND 패드는 다층 동박에서 연결된다. FT RX·송신 게이트 전후 3경로와 J203–보호소자–트랜시버의 CAN H/L 6경로를 실동박에서 확인했다. 현용 Add-on U201.49 노출 패드에는 외경 0.40 mm·드릴 0.20 mm 관통 비아가 여덟 개 있다. Base U111의 HVQFN 전환으로 해당 패드 내 비아 겹침은 해소했다. 양 보드의 4층 시제품 견적에서 비아 충전·동도금 캡과 페이스트 조건을 확인한다. 실물 체결 및 6채널 통신 시험은 남아 있다. [DRC](../hardware/verification/Addon-drc.json) · [ERC](../hardware/verification/Addon-erc.txt)

USB D+/D−는 7.110 / 7.110 mm, 기본 J203 HS2 H/L은 12.697 / 12.697 mm다. Y202 32.768 kHz는 양쪽 슬롯 모두 기본 실장이다. [이전 배선 개선 전후 비교와 잔여 실측 항목](routing-review.md) · [당시 검증 원자료](../hardware/verification/routing-rework.json)

## 2W200 도너 검증

### HexCAN Controller 범용 펌웨어

**6번 버튼 없는 STM32 업데이트**는 C6가 서명과 슬롯·UID를 확인하고 STM 내장 ROM을 통해 일반 앱을 직접 기록하는 구조다. 최신 Base의 PCA9538A A/B NRST·BOOT0 제어와 PC4 송신 준비 IRQ에 맞췄으며 실물 검증이 남아 있다. 최초 출고 준비, 운영 명령과 실물 인수 항목은 [STM32 설치·복구](stm32-spi-ota.md)에 있다.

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
| 5. 주차·기상 | **Controller·Add-on** 전용 프로필에서 5 V 차단, HS·FT·IGN·ESP-NOW 기상과 양 슬롯 RO 복귀를 구현했다. C6는 ESP-NOW 상시 수신을 유지한다. | B+/IGN 조합별 12 V 전체 분기 전류, 불필요한 차량 기상, 첫 유효 샘플까지 걸린 시간을 기록한다. TPMS 시험에서 도너의 전원 유지 시간과 센서 학습 유지 여부를 추가한다. [주차 펌웨어 및 검증](parked-power.md) · [도너 전원 시험](2w200-pdf-design.md) |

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

## Base 최초 배선 완료 기록

J102의 CAN·호스트 신호 4개와 전원부의 `OV_MID`, `HGATE`, `BB_VCC`를 연결해 마지막 미연결 7건을 해소했다. J102·J103과 리셋 버튼 위치를 유지하고 전원부를 포함한 부품 38개를 재배치했다. U107과 C124는 뒷면에서 비아 없이 1.46 mm로 연결했다. [Base KiCad 프로젝트](../hardware/HexCAN/Gateway_Base/Gateway_Base.kicad_pro) · [양면 배선도](../hardware/verification/RT6080-base-routing.png)

기존 4층과 관통 비아를 사용했다. KiCad 10.0.6에서 구리면을 재충전한 뒤 미연결, DRC 오류·경고, 회로도–PCB 불일치, ERC 오류가 모두 0건이었다. 기존 ERC 경고 3건은 저장된 심볼과 라이브러리의 차이다. L2 접지면은 한 영역으로 이어지고, 기존 패드 470개의 넷 할당도 유지됐다. 선택형 J101 하네스에서 보호소자 패드와 A/B 소켓까지 여섯 CAN 채널의 H/L 12경로를 최종 동박에서 추적했다. Gerber·드릴과 IPC-D-356 넷리스트의 패드·비아 999개를 대조해 단선·단락·동박 누락·드릴 누락이 모두 0건임을 확인했다. [Base DRC](../hardware/verification/Base-drc.json) · [Base ERC](../hardware/verification/Base-erc.txt) · [동박 및 기구 검사](../hardware/verification/Base-routing.json)

최초 배선 완료 시점에 관통 비아의 드릴이 표면실장 패드 동박에 걸치는 패드는 27개다. 이번 재배치에서 새로 해당하는 패드는 C120.2, R138.2, R148.2다. 조립 발주 시 해당 패드의 비아 충전·캡 및 페이스트 조건을 확인한다. 두 Add-on을 꽂은 상태의 최소 부품 간격, 전원 기동 및 6채널 통신은 실물 확인 항목이다. [RT‑6080 기구 검토](mechanical/RT6080-fit.md)

## 이전 A/B 통합 Add-on

**재사용 주의.** 이 형상의 A/B 송신 드라이버 시트와 PCB에는 이전 TXU 심볼의 2·3번 핀 오류가 남아 있다. 재사용 시 양 뱅크에서 실제 2번 GND·3번 입력을 회로도와 PCB에 반영하고 다시 검사해야 한다. 아래는 당시 측정 기록이다.

이전 RT‑6080 통합 설계는 한 장으로 두 슬롯에 체결하는 [A/B 통합 KiCad 프로젝트](../hardware/HexCAN/Gateway_Addon_AB/Gateway_Addon_AB.kicad_pro)다. A측 J201은 Base J102, B측 J301은 J103과 체결한다. MCU 두 개와 뱅크별 HS CAN 두 채널·FT CAN 한 채널을 유지한다. 외부 포트는 각각 J203·J303이다. 두 회로 사이에서 PCB가 직접 공유하는 넷은 GND 하나이며, 전원·리셋·송신 인터록은 뱅크별로 분리했다.

단일 슬롯 회로의 넷 97개와 핀 연결 388개를 두 뱅크에 각각 대조했다. FT에는 양쪽 모두 PB3(FDCAN3_RX)와 PB4(FDCAN3_TX)를 사용한다. 보드 외곽은 50.20 × 50.50 mm이고 이전 두 기판 사이에 종단 저항 네 개를 배치했다. [통합 넷리스트](../hardware/verification/Addon-AB-netlist.xml) · [양면 배치](../hardware/verification/RT6080-addon-AB-layout.png) · [기구 검증](mechanical/RT6080-fit.md)

4층 통합 PCB의 배선을 완료했다. KiCad 10.0.6에서 구리면을 다시 채운 뒤 미연결, DRC 오류·경고, 회로도–PCB 불일치, ERC 오류가 모두 0건이었다. ERC 경고 32건은 회로도에 저장된 심볼과 현재 설치된 심볼 라이브러리의 차이다. L2 접지면은 연결된 폴리곤 하나다. 두 뱅크의 FT RX·게이트 전후 TX 경로 6개와 커넥터–보호소자–트랜시버 간 CAN H/L 경로 12개를 완성된 동박에서 추적했다. [실동박 검사](../hardware/verification/Addon-AB-connectivity.json) · [통합 DRC](../hardware/verification/Addon-AB-drc.json) · [통합 ERC](../hardware/verification/Addon-AB-erc.txt)

각 뱅크에서 MCU와 메자닌 커넥터의 배선 공간을 분리했다. HS2 링크 저항 R230·R330을 뒷면으로 옮기고, C226·C326과 C228·C328의 위치를 바꿔 메자닌 15번 핀과 HS2 트랜시버 7번 핀의 CAN H 인출 공간을 확보했다. 기본 조립에서는 R230·R330을 미실장한다. 전원·리셋·송신 인터록과 선택형 하네스 경로까지 모두 배선했다.

U201·U301의 노출 접지 패드 49에는 각각 외경 0.42 mm, 드릴 0.20 mm의 관통 비아 두 개를 두었다. 조립업체와 해당 패드의 비아 처리·솔더 페이스트 조건을 확인한다. 실물에서는 두 메자닌의 동시 체결, 리셋 중 송신 차단, 여섯 채널의 송수신을 확인한다. [기구 검사](../hardware/verification/Addon-AB-mechanical.json) · [ST의 MCU 리플로 조립 지침](https://www.st.com/resource/en/application_note/an2639-solder-reflow-recommendations-stmicroelectronics.pdf)

## 이전 단일 슬롯 Add-on과 Base의 진행 기록

RT‑6080에 맞춰 Base의 전면 공간을 활용하고 공통 Add-on PCB의 길이를 52.20 mm로 늘렸다. 기구 및 패널 기준은 [RT‑6080 기구 설계](mechanical/RT6080-fit.md)에 있다.

1. Add-on의 U213 `TX_READY_NCLR` 분기와 나머지 송신 인터록을 연결한다. `HS1_STB`는 U201.12 분기 배선이 남아 있다. [Add-on DRC](../hardware/verification/Addon-drc.json)
2. Base의 D108.2–J102.16 `A_HS2_L`을 연결한다. J102.14의 `A_HS1_L` 연결을 유지하면서 A 슬롯 FT L과 호스트 송신·RTS 배선 공간을 확보한다. [Base DRC](../hardware/verification/Base-drc.json)
3. 두 보드의 구리면을 채우고 미연결, DRC 위반, 회로도 불일치, ERC 오류를 확인한다. A/B 슬롯을 조립한 상태에서 케이블 체결과 리셋 접근성을 확인한다.

### Add-on 송신 인터록 배선

`TX_SENSE3` 분압 저항 R254.2·R255.1을 전압 감시기 U211.1에 연결했다. FT 송신 경로 U210.4–U203.2를 재배선해 L2 접지면을 한 조각으로 유지했다. FDCAN3의 U201.41–U204.6, U201.42–U210.2는 당시 심볼 기준으로 확인했다. 현용 PCB의 TX 입력은 U210.3이다.

J201.14에서 `LEG_HS1_L`을 뒷면으로 2.58 mm 인출해 (100.908, 95.105) mm의 패드 밖 비아에 연결했다. 선폭은 0.21 mm, 비아 외경과 드릴은 각각 0.52 mm와 0.30 mm다. J201.20과 C227.2의 접지 분기도 재배선했다. 비아 중심에서 R229.2 중심까지 직선거리 5.48 mm가 남았다. 이 구간과 U213의 `TX_READY_NCLR` 분기는 아직 미연결이다.

Add-on 미연결은 23건에서 **22건**으로 줄었다. 구리면을 다시 채운 뒤 미연결 외 DRC 오류, 회로도–PCB 불일치, ERC 오류는 모두 0건이다. 기존 물리 패드 390개의 연결 그룹은 모두 유지됐다. DRC 경고 98건은 풋프린트 라이브러리 차이 95건, 기존 열린 배선 끝 2건, J201.14의 인출 비아 1건이다. [Add-on DRC](../hardware/verification/Addon-drc.json) · [패드 간 연결 검사](../hardware/verification/path-check.json)

### Add-on R229 재배치 당시의 배선

R229를 뒷면 (80.72, 91.23) mm에서 앞면 (104.80, 91.84) mm로 옮겼다. U202.6, D201.2, J203.3, R229.1 사이의 연결을 유지하면서 `HS1_L` 전체 동박 길이가 42.48 mm에서 10.67 mm로 줄었고 비아는 3개에서 1개로 줄었다. R229.2와 J201.14 사이의 직선거리는 18.54 mm에서 7.69 mm로 줄었다. 이 두 패드는 여전히 미연결이며 J201.14에서 나가는 경로를 확보해야 한다. A·B 슬롯에서 옮긴 R229와 RT‑6080 케이스, 패널, 커넥터, 스페이서의 공칭 모델 간섭은 0 mm³였다. [양면 배치](../hardware/verification/RT6080-layout-overview.png) · [R229 배선 전후](../hardware/verification/RT6080-R229-routing.png)

Base는 전원·제어 배선을 정리해 배선 세그먼트가 51개 줄었다. 최종 구리면 검사에서 미연결은 Base 8건, Add-on 23건이며, 두 보드 모두 미연결 외 DRC 오류, 회로도–PCB 불일치, ERC 오류는 0건이다. DRC 경고는 Base 113건, Add-on 97건이다. [배선과 연결 검사](../hardware/verification/path-check.json) · [슬롯별 기구 검사](../hardware/verification/mechanical-check.json)

### J102·J201 재배치 시험

Base J102·J103과 공용 Add-on J201을 KiCad 좌표에서 X −23.50 mm, Y −7.00 mm만큼 함께 옮겼다. 시험본의 중심 좌표는 J102 (89.50, 87.00), J103 (89.50, 59.50), J201 (74.50, 87.25) mm다. 두 슬롯 모두 20개 핀의 상대 위치와 장착 홀 중심이 기존 설계와 일치했다. 공칭 리셋 버튼 여유는 A 슬롯 6.659 mm, B 슬롯 6.550 mm이며 실물 체결은 미검증이다.

| 구리면 재충전 후 KiCad 검사 | 시험 당시 Base | 시험 Base | 시험 당시 Add-on | 시험 Add-on |
| --- | ---: | ---: | ---: | ---: |
| 미연결 | 19 | 31 | 36 | 38 |
| 미연결 외 DRC 오류 | 0 | 0 | 0 | 0 |
| DRC 경고 | 126 | 165 | 100 | 125 |
| 회로도–PCB 불일치 / ERC 오류 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |

시험본에서 J102.3·4는 U105.5(`3V3_SYS`), J102.19는 D116.1(`FT_BAT_AON`)까지 연결했다. J201의 7–10번과 12–18번은 각각 별도의 패드 밖 비아까지 배선했다. 이 11개 신호는 MCU·트랜시버·저항의 상대 패드까지 연결해야 한다.

기존에 연결됐던 A 슬롯 리셋(J102.11–U105.6)과 B 슬롯 CAN 일부가 재배치 후 열려 있어 기준 PCB는 기존 배치를 유지한다. 다음 재배선에서는 A 슬롯 리셋과 B 슬롯 HS1_L·HS2_H·FT_H를 먼저 복구하고, J201의 상대 패드 쪽 배선 공간을 확보한다. [시험용 KiCad 프로젝트와 DRC 원본](../hardware/verification/RT6080-mezzanine-trial.zip) · [배치와 J201 배선 그림](../hardware/verification/RT6080-mezzanine-trial.png) · [핀별 연결·기구 검사 결과](../hardware/verification/RT6080-mezzanine-trial.json)

기준 배선에서 미연결을 Base 17건·Add-on 34건까지 줄인 후, 커넥터 위치를 유지한 채 J102·J201 몸체에서 4.5 mm 이내의 인접 동박을 함께 재배선하는 시험도 수행했다. Base 시험본은 `HOLD_B`가 끊겨 미연결 18건과 비아 환형 링 폭 오류 8건이 나왔다. Add-on 시험본은 미연결 34건과 간격·선폭 등의 오류 12건이었다. 두 시험본 모두 추가로 연결된 넷이 없어 기준 PCB에는 적용하지 않았다.

### 기준 PCB에 반영한 배선

| 보드 | 신호 | 확인한 동박 경로 |
| --- | --- | --- |
| Base | `FT_BAT_AON` | J102.19–D116.1, 65.75 mm |
| Base | `A_HS2_H` | J102.15–D108.1, 57.40 mm. 짝선 J102.16은 미연결 |
| Base | `A_HOST_CTS_N` | J102.9–U104.25, 23.87 mm |
| Base | `HGATE` | Q106.4–R132.1, 22.23 mm. U107.8 분기는 미연결 |
| Add-on | `FT_INH` | J201.12–U203.1, 24.33 mm |
| Add-on | `HS1_TX_OE` | U213.5–U208.5, 15.30 mm |
| Add-on | `TERM_B_TAIL` | R265.1–R263.2, 28.02 mm |

Add-on의 아날로그 전원 공급 저항 R203과 1 µF 커패시터 C205를 앞면 (100.125, 87.875) mm와 (97.150, 88.300) mm로 옮겼다. R203.2–C205.1은 2.23 mm이고, MCU 바로 옆의 100 nF C204.1–U201.20은 2.00 mm다. R203.1에서 실제 채움 동박과 비아를 따라 `3V3_SYS`의 51개 패드가 모두 이어지며 C205.2는 L2 접지면에 닿는다. 두 슬롯에서 옮긴 부품과 케이스·패널·커넥터·스페이서·상대 PCB의 공칭 체적 간섭은 0이었다. [동박 경로](../hardware/verification/path-check.json) · [기구 간섭 검사](../hardware/verification/mechanical-check.json)

초기 J102.4 전원과 J102.16 HS2 L의 우회 배선 시험에서는 기존 J102.14 HS1 L이 끊겼다. Add-on의 U213.13–U214.1 송신 인터록 시험에서는 U213.14가 3.3 V에서 분리됐다. 기준 PCB에는 기존 연결이 유지되는 경로만 반영했다. 두 보드의 L2 접지면은 최종 채움 후 각각 한 영역이며 신호 무결성, 부하 상태의 전원 품질, 실차 동작은 실측 전이다.

## Add-on FT 핀 확정

STM32G473CEU6의 48핀 UFQFPN에서 FT는 FDCAN3의 AF11을 사용한다.

| 신호 | MCU·송신 버퍼 쪽 | 상대 핀 |
| --- | --- | --- |
| `FT_RXD` | 41번 PB3 · FDCAN3_RX | U204 6번 출력 |
| `FT_TX_MCU` | 42번 PB4 · FDCAN3_TX | U210 2번 입력 |
| `FT_TX_PHY` | U210 4번 출력 | U203 2번 TXD |

PB10(22번)은 미사용이며 PB11(24번)은 HS2 송신 허용 래치의 상태 입력이다. DS12712 Rev 5 표 13의 PB10/PB11 FDCAN3 표기는 제조사가 확인한 문서 오류다. 디버그에는 PA13/PA14의 SWD를 사용하고 PB3/PB4는 FT 신호에 할당한다. [ST 데이터시트 표 12·13](https://www.st.com/resource/en/datasheet/stm32g473cb.pdf) · [ST 정정 답변](https://community.st.com/stm32-mcus-products-25/stm32g473-fdcan-pinout-contradiction-163472)

새 패드는 U204·U210 쪽인 U201의 왼쪽 가장자리에 있다. 패드 중심 간 평면 거리는 RX 13.31 → 6.39 mm, TX 10.03 → 3.91 mm로 줄었다. U201은 앞면, U204·U210은 뒷면에 있어 층 전환이 필요하다. 주변 부품과 간격을 확보할 수 있는 U204·U210 이동 후보를 찾지 못해 두 IC의 기존 위치를 사용한다.

FT TX 입력 풀업 R242는 뒷면 (91.75, 100.50) mm, 180°로 이동했다. 당시 구 심볼의 R242.2에서 U210.2까지 패드 중심 거리는 11.65 → 4.76 mm로 줄었다. R242.1에 3.3 V 연결을 추가하고, 전면과 후면의 접지 동박에 스티칭 비아 네 개를 추가해 L2 접지면에 연결했다.

구 심볼 기준 R242.2–U210.2, PB3–U204.6, PB4–U210.2 및 U210.4–U203.2의 동박 연결을 확인했다. U201 주변의 `BOOT0`, `TX_COMMIT`, `SWCLK`를 다시 배선하고 층 전환 공간을 확보했다. MCU 전원 분기를 복구하고 L3의 5 V 영역을 국소 확장했다.

### Add-on 전원 및 인터록 재배선

J201의 `5V_CAN` 1·2번과 `3V3_SYS` 3·4번을 각각 커넥터 안쪽으로 빼고 전원망에 연결했다. J201.19–R213.1의 `FT_BAT_AON` 경로도 연결했다. 전면과 후면 접지 영역을 L2로 잇는 스티칭 비아를 추가했다.

| 부품 | 위치 (KiCad 좌표) | 연결 |
| --- | --- | --- |
| R210 | 앞면 (108.00, 91.00) mm | 5 V 풀업과 U203.2의 `FT_TX_PHY` |
| R219 | 앞면 (86.00, 88.25) mm | 5 V 풀업과 U204.1의 `FT_RX_5V` |
| R252 | 뒷면 (89.00, 94.25) mm | U214.3의 `TX_COMMIT`과 접지 |

U203.3의 `FT_RX_5V`는 R219.2와 U204.1에 연결했다. 인접한 `FT_VBAT` 구간의 선폭 0.125 mm를 유지하고 0.09 mm 옆으로 우회시켜 배선 길이를 4.74 mm에서 4.81 mm로 조정했다. A/B 두 슬롯에서 R252의 공칭 부품 외곽이 Base 상면 부품과 평면상 겹치지 않는 것을 확인했다.

### Add-on 리셋·디버그·인터록 배선

- C201을 뒷면 (85.50, 100.75) mm로 옮겨 `MCU_NRST` 분기를 재배선했다. C201.2와 R247.2에 각각 L2 접지 비아를 추가했다. 두 슬롯 모두에서 C201의 공칭 부품 외곽과 Base 상면 부품의 평면 간섭이 없음을 확인했다.
- U201.7과 J202.5를 연결했다. 리셋 비아 주변의 `HSE_OUT`과 Y201.2 접지를 다시 배선하고 U201–Y201 및 C203 연결을 확인했다. 리셋 배선에 L2를 국소 사용했으며 접지 구리면은 채움 후 하나의 영역으로 이어져 있다.
- J202.3–U201.36의 `SWDIO`와 U213.1–U213.13의 `TX_READY_NCLR`를 연결했다.
- J201.11과 U211.3의 `MCU_NRST`를 U201.7 및 J202.5에 연결했다. U208.3과 C228.2는 비아를 통해 L2 접지면에 연결했다. `5V_CAN`과 `3V3_SYS`의 인접 분기도 재배선해 다시 연결했다.
- U211.6–U201.25–U214.1의 `TX_READY_NCLR`와 U201.29–U214.3의 `TX_COMMIT`을 연결했다. `TX_COMMIT`은 R252.1까지 이어진다. `TX_READY_NCLR`의 U213.13 분기에는 미연결 1건이 남아 있다.

| 재배치 부품 | 뒷면 위치 (KiCad 좌표) | 확인한 연결 |
| --- | --- | --- |
| R245 | (91.70, 93.60) mm · 90° | 1번 `FT_TX_OE`, 2번 L2 접지 |
| R249 | (107.25, 99.75) mm · 90° | 2번 접지, 1번–JP201.2 |
| Q204 | (73.00, 99.00) mm · 180° | 2번 접지, 1번–R223.2 `FT_EN_NPN_B` |

Q204.3–R222.2의 `FT_EN_NPN_C`를 연결했다. R245를 뒷면의 `FT_TX_OE` 배선 가까이 옮겨 1번 패드를 연결하고, 2번 패드에 닿는 뒷면 접지 구역을 기존 비아를 통해 L2 접지면에 이었다. 공칭 배치에서 A/B 두 슬롯 모두 R245와 Base 상면 부품 사이에 평면 간섭이 없음을 확인했다. [동박 경로 검사](../hardware/verification/path-check.json)

## RT‑6080 기구 설계

| 항목 | 설계 기준 |
| --- | --- |
| 케이스 | Case4U RT‑6080, 80 × 60 × 30 mm |
| Base PCB | 최대 외형 76.30 × 54.70 mm, 4,030.375 mm² |
| 공통 Add-on PCB | 외형 54.20 × 23.00 mm, 장당 1,246.60 mm² |
| 후면 CAN 포트와 A/B 슬롯 중심 간격 | 27.50 mm |
| 전면 PWR–SMA 가로 간격 | 25.10 mm, SMA 위치는 검토용 |

Add-on의 CAN 보호소자와 기존 J203–트랜시버 배선을 유지했다. Base J103을 B 슬롯 바깥쪽으로 11.70 mm 옮기고 네 지지 홀을 공통 Add-on의 H201·H202와 대조했다. 두 Add-on 외곽 사이 거리는 4.50 mm다. 전후면 패널은 RT‑6080 기본 패널에 케이블 개구를 가공하는 방식이다. [조립 STEP](mechanical/RT6080-assembly.step)

### RT‑6080 재배치와 재배선

Add-on의 앞쪽 연장부를 18.30 mm 줄였다. J202를 앞면 (69.90, 99.35) mm에 배치하고 접지, 3.3 V, SWD, 리셋 및 BOOT0를 연결했다. H201과 이에 대응하는 Base의 H101·H103을 옮겼다.

인터록 배선 여유를 확보하기 위해 Add-on 폭을 23.00 mm로 늘리고, U214를 뒷면 (92.50, 85.90) mm, C233을 뒷면 (89.25, 85.65) mm에 배치했다. U214.1의 `TX_READY_NCLR`을 기존 메인 분기에 잇고, `FT_TX_ARMED_REQ`의 U214.2·JP203.2·R251.1과 `TX_SENSE5` 분기를 연결했다. A/B 슬롯 장착 위치에서 U214의 높이 여유를 확인했다. [기구 설계](mechanical/RT6080-fit.md)

Base 전면 J106과 D101·D102·C104·C116을 새 전면 패널 쪽으로 재배치했다. J106은 뒷면에서 전방으로 체결한다. `BPLUS_IN`, `IG1_IN`, `VIN_OR`를 새 위치에 맞춰 재배선하고, `VIN_OR`의 연장부 상면 11.95 mm 구간을 1.00 mm 폭으로 넓혔다. 층 전환부와 내층 구간의 전류 용량 및 부하 시 온도는 확인이 남아 있다. B 슬롯의 기존 J103 연결을 복구하고 `B_HOST_CTS_N`, `B_NRST`를 연결했다. [Molex J106 도면](https://www.molex.com/content/dam/molex/molex-dot-com/products/automated/en-us/salesdrawingpdf/504/504050/5040500391_sd.pdf)

Base의 SW101·R129와 USB·UART 서비스 접점 J104·J105를 두 슬롯 앞쪽에 배치했다. J101 하네스 접점과 C103은 전원 입력 쪽으로, FT 상시전원 승압부 U106·L102·D115와 주변 소자는 전면 하단으로 옮겼다. 기판면 간격 1.50 mm를 적용한 조립 모델에서 두 Add-on 장착 시 SW101 상부의 수직 접근 공간을 확인했다. 기존 `PCB_Outline.pdf`는 Fischer 케이스 기준이다. RT‑6080 외곽은 각 KiCad 보드의 `Edge.Cuts`와 조립 STEP을 사용한다. [기구 검사](../hardware/verification/mechanical-check.json)

## 이전 단일 슬롯 설계에서 확인한 배선 상태

| 보드 | DRC 오류 (미연결 제외) | 미연결 | 회로도–PCB 불일치 | 남은 작업 |
| --- | ---: | ---: | ---: | --- |
| Add-on | 0 | 23 | 0 | U213 송신 인터록, MCU–PHY 제어, Legacy 및 호스트 신호 |
| Base | 0 | 8 | 0 | A 슬롯 HS2 L·FT L, 호스트 TX·RTS와 전원 제어 분기 |

Base의 C144.1에서 U101.7까지 보호 전원 `VIN_PROT`를 0.33 mm 폭으로 연결했다. 패드 간 동박 경로는 14.13 mm다. R146을 앞면 (116.775, 85.925) mm로 옮겨 U102.5와의 피드백 경로를 3.17 mm로 연결했다. J102.6에서 슬롯 안쪽을 가로지르던 접지 배선은 0.73 mm 상면 배선으로 교체했다. J102.6과 J102.20이 상면 구리와 비아를 통해 같은 L2 접지면에 연결된다.

Base에서 C107을 뒷면 기준 X +0.030 mm, Y +0.165 mm 옮겨 J102.12의 비아 공간을 확보했다. A 슬롯의 FT 웨이크 경로 J102.12–D106.2는 34.61 mm다. C107에서 U101의 BOOT2·SW2까지 동박 연결을 확인했다. B 슬롯에서는 J103.7–U104.27 호스트 수신선을 14.02 mm로 배선하고 J103.3과 J103.4의 3.3 V 연결을 확인했다.

Add-on의 HS2 송신 요청선은 U201.18–JP202.1 사이 11.15 mm다. 버퍼 출력 U209.4에서 트랜시버 TXD인 U215.1까지는 26.53 mm이며, 풀업 저항 R206.2에서 U215.1까지는 6.07 mm다. R206은 뒷면 (88.80, 101.40) mm로, 전원 감시기 디커플링 커패시터 C226은 뒷면 (100.00, 101.95) mm로 옮겼다. 5 V 경로를 조정한 뒤 `3V3_SYS` 51개 패드와 `5V_CAN` 19개 패드의 연결, L2 접지면의 연속성을 확인했다. [동박 경로와 패드 검사](../hardware/verification/path-check.json)

공칭 RT‑6080 조립 모델에서 이동한 C107·R146·R206·C226과 케이스, 커넥터, 스페이서, 상대 보드 사이의 체적 간섭은 0 mm³다. A/B 슬롯 모두 이동한 부품과 상대 면 부품의 XY 투영이 겹치지 않았다. 실물 체결과 전기적 동작은 미검증이다. [기구 검사](../hardware/verification/mechanical-check.json)

J102의 새 비아 공간에는 A 슬롯 FT 웨이크를 배선했다. 같은 공간을 사용하는 J102.8의 호스트 TX와 J102.10의 RTS는 미연결이다. Add-on U213에서는 기존 전원 비아를 옮겨 13번 리셋 입력과 14번 전원을 함께 빼는 배치를 시험했다. 이 위치에서 찾은 두 비아 중심 사이 최대 거리는 0.389 mm로, 외경 0.42 mm와 동박 간격 0.115 mm에 필요한 0.535 mm에 못 미쳤다. 기준 PCB의 U213.14 전원 연결은 유지했다.

Base의 J102.4를 3.3 V 전원면에 연결했다. 채운 동박을 따라 J102.3과 J102.4, U105.5를 포함한 `3V3_SYS` 패드 27개가 모두 이어진다. 주변의 `A_HS1_L`과 `BB_FSW`를 재배선했고, J101.6–J102.14와 R135.1–U101.6의 연결을 확인했다. J102.16의 HS2 L은 아직 열려 있다. 현재 U101과 J102 위치에서 시험한 HS2 L 비아 두 곳은 모두 HS1 L 비아와 간섭했다.

Base의 `ADC_NCOL`은 R126.2–Q103.3을 연결했다. 100 nF C113을 앞면 (87.00, 78.40) mm로 옮겨 U103.4까지의 동박 경로를 20.34 mm에서 4.45 mm로 줄였다. C113.2에서 L2 접지 비아 중심까지는 0.80 mm다. FT 승압부의 사용하지 않는 스위칭 노드 배선 25.35 mm와 피드백 배선 52.14 mm를 제거한 뒤 U106–L102·D115와 U106–R124·R125의 기존 연결을 확인했다. [Base 검사](../hardware/verification/Base-drc.json) · [동박 검사](../hardware/verification/path-check.json)

Add-on의 `FT_ERR_5V`는 U203.4에서 U204.3과 R220.2까지, `FT_PRESENT_N`은 U201.2에서 R225.1까지 연결했다. MCU 쪽 `FT_ERR_N`은 별도 미연결이다. 32.768 kHz 크리스털의 10 pF 부하 커패시터 C234를 뒷면 (87.45, 99.425) mm로 이동했다. C234.1–Y202.1은 1.88 mm에서 3.06 mm가 됐고, C234.2는 0.64 mm 배선으로 기존 L2 접지 비아에 연결했다. 반대편 부하 커패시터 C235의 기존 접지 비아도 유지했다. 두 슬롯의 공칭 모델에서 C113과 C234의 간섭은 0건이다. 크리스털 기동 여유와 FT 상태 신호는 실측 전이다. [Add-on 검사](../hardware/verification/Addon-drc.json) · [기구 검사](../hardware/verification/mechanical-check.json)

Base 뒷면의 22 µF 출력 커패시터 C109·C143을 U101의 `BB_RAW_5V` 출력 분기에 연결했다. C109.1–C143.1은 5.63 mm, C143.1–U101.11은 기존 배선을 포함해 16.54 mm다. 새 전원 배선 폭은 0.50 mm이며, 각 커패시터의 접지 패드는 0.40 mm 배선 두 가닥과 외경 0.60 mm·드릴 0.30 mm 비아 두 개로 L2에 연결했다. 이 넷의 미연결은 0건이다. [Base DRC](../hardware/verification/Base-drc.json)

Add-on에서는 FT 독립 슬립 제어의 R221.1을 5 V에, R221.2를 R222.1과 Q203.1에 연결했다. MCU 아날로그 전원용 100 nF C204를 앞면으로 옮겨 U201.20까지 2.00 mm로 배선하고 C204.2의 L2 접지 경로를 확인했다. 이후 R203.2와 C205.1도 같은 망에 연결해 `VDDA_REF` 미연결을 0건으로 줄였다. [Add-on DRC](../hardware/verification/Addon-drc.json) · [패드 간 동박 경로](../hardware/verification/path-check.json)

배선 정리 단계에서 기존 패드 간 연결에 쓰이지 않는 동박과 비아를 Base에서 132.20 mm·13개, Add-on에서 57.67 mm·6개 제거했다. 새 배선을 반영한 뒤 기존 접지 외 패드 347개(Base)와 311개(Add-on)의 연결 그룹을 대조했다. 두 보드의 L2 접지면은 각각 한 영역이다. 두 슬롯에 옮긴 부품의 공칭 외곽을 적용해 RT‑6080 케이스·패널·커넥터·스페이서와의 체적 간섭이 0임을 확인했다. 실물 체결과 5 V 출력 리플은 미검증이다. [동박 검사](../hardware/verification/path-check.json) · [기구 검사](../hardware/verification/mechanical-check.json)

KiCad 10.0.6으로 두 보드의 구리 영역을 재충전한 뒤 검사했다. Add-on 미연결은 65 → 57 → 52 → 51 → 49 → 47 → 44 → 36 → 34 → 29 → 26 → 23건으로 줄었다. `FT_TX_OE`는 U201.28, U214.5, U210.5, R245.1까지 이어진다. `FT_EN_NPN_C`의 Q204.3–R222.2와 `HS1_STB`의 R205.2–U202.8도 연결했다. `GND`, `MCU_NRST`, `TX_COMMIT`, `FT_TX_ARMED_REQ`, `3V3_SYS`, `5V_CAN`, `FT_BAT_AON`, `FT_TX_PHY`의 미연결은 0건이다.

Base 미연결은 75 → 60 → 42 → 34 → 31 → 29 → 26 → 25 → 22 → 19 → 17 → 13 → 11 → 8건으로 줄었다. `5V_CAN`, `BB_FB`, `IG_POS`, `IGN_WIRE_OR`, `RST_A_RELEASE`, `OV_MID`의 분기들을 이어 배선했다. B 슬롯 FT 두 선은 J101에서 D112를 거쳐 J103까지 연결되며, D112에서 J103까지의 동박 경로 길이는 H/L 모두 약 43.0 mm다. B 슬롯 HS2는 J101–J103 H/L 동박 경로가 각각 52.84 mm, 52.09 mm로 연결됐다. A 슬롯 HS2는 D108.1–J102.15의 H 선까지 연결됐고, D108.2–J102.16의 L 선이 남았다. [Base DRC](../hardware/verification/Base-drc.json) · [동박 경로 검사](../hardware/verification/path-check.json)

`LOGIC_EN`의 R112.2–TP111.1–U102.2와 `ADC_PGATE`의 D119.2에서 Q101.1, R103.2, R126.1로 이어지는 경로를 연결했다. D119.2–Q101.1은 인접 배선을 피해 약 82.5 mm로 우회한다. [동박 경로 검사](../hardware/verification/path-check.json)

R120.1–U105.3의 `RST_B_RELEASE`와 U104.23–R118.2의 `ESP_BOOT_N`을 연결했다. 이어서 `ESP_BOOT_N`을 J105.6까지 연결하고, U104.16–J102.7 `A_HOST_RX`와 J105.4–U104.30 `ESP_U0RXD`를 연결했다. `ESP_U0RXD`의 비아를 배치하며 옮긴 `3V3_SYS` 경로도 복구했다. `A_HOST_RX`는 인접 비아와 배선을 피해 우회하며 현재 동박 경로는 57.34 mm다. 이 경로와 리셋·부트 경로를 정리할 때 `ADC_NBASE`, `B_NRST`, `ESP_U0TXD`의 연결을 함께 확인한다. [동박 경로 검사](../hardware/verification/path-check.json)

같은 층과 선폭으로 이어지는 배선의 중복 구간을 합치고 불필요한 꺾임을 줄였다. 새 분기를 추가하기 전 비교에서 Base의 직선 배선 조각은 359개, 길이는 7.84 mm 줄었다. Add-on은 각각 316개, 2.71 mm 줄었다. 정리 후 두 보드의 L2 접지면은 각각 하나의 영역으로 이어져 있다. [동박 경로 검사](../hardware/verification/path-check.json)

두 보드의 ERC 오류는 0건이다. PCB 넷의 시트 경로 표기와 풋프린트 필드를 회로도에 맞춰 동기화했다. 전체 심각도로 검사한 회로도–PCB 불일치는 두 보드 모두 0건이다. DRC 경고는 Base 113건(라이브러리 풋프린트 차이 105건, 끝이 열린 배선 8건), Add-on 97건(각각 95건, 2건)이다. 저장소의 DRC·ERC 보고서는 오류 심각도로 생성했다.

Base J102.6을 J102.20 접지로 연결했다. 경로를 확보하기 위해 인접한 `VIN_PROT` 비아를 약 0.07 mm 옮기고 상면 배선 폭 0.33 mm를 유지했다. U104.19–U105.3의 `RST_B_RELEASE`와 U107.11–C124.1의 `OV_CAP`도 연결했다.

Add-on R230을 앞면 (99.25, 102.00) mm에 배치해 1번 패드와 U215.7의 `HS2_H`를 연결했다. 2번 패드와 J201.15 사이의 `LEG_HS2_H`는 미연결이다. R243은 뒷면 (94.00, 91.60) mm에 배치했다. R243.1은 U208.5의 `HS1_TX_OE`에, R243.2는 뒷면 동박과 기존 비아를 거쳐 L2 접지면에 연결했다. U213.5도 U208.5에 연결해 이 신호의 미연결을 해소했다. 공칭 A/B 슬롯에서 R243과 Base 상면 부품 사이의 평면 간섭은 없었다. [동박 경로 검사](../hardware/verification/path-check.json)

후면 커넥터 J203에서 보호소자와 트랜시버까지 HS1·HS2·FT의 H/L 6개 경로를 다시 확인했다. 두 보드의 L2 접지 동박은 충전 후 각각 하나의 영역으로 이어져 있다. 현재 상태는 제작 동결 전이다. [동박 경로 검사](../hardware/verification/path-check.json)

### 전원 감시기와 FT 채널 배치 변경

Base C125를 C124 쪽에 배치해 `OV_MID` 분기를 연결했다. C125.2에서 0.98 mm 떨어진 곳에 접지 비아를 두어 L2로 연결했다. 5 V 감시기 U110과 R143·R144·C138을 같은 면에 모았다. U110.5–C138.1의 지연 신호는 1.66 mm, U110.1에서 두 분압 저항까지는 각각 2.13 mm와 1.47 mm다. U110.6에서 U102.2까지의 `LOGIC_EN`과 U110의 5 V 공급·접지 경로를 확인했다. Base의 `A_HS1_L`과 `B_HS1_H`에서는 사용하지 않는 분기 10.96 mm와 비아 1개를 제거하고 하네스·보호소자·슬롯 사이의 연결을 다시 확인했다.

Add-on의 FT 대기 제어용 Q201·Q202와 R214–R218을 앞면에 배치했다. R215.2–Q202.3은 2.33 mm이고 Q202.1에서 R216.2·R217.1까지는 각각 1.53 mm다. `FT_STB_5V`는 Q201.3에서 U203.5까지 연결되며, 동박 경로는 38.05 mm다. HS2 인터록 점퍼 JP202와 풀다운 저항 R250을 같은 면에 두어 JP202.2–R250.1을 1.43 mm로 연결했다. JP202.1–U201.18은 연결했고, JP202.2–U213.12 분기가 남았다.

FT 바이어스 저항을 U203 가까이 옮긴 뒤 측정한 동박 경로는 아래와 같다. 네 신호에서 패드 연결에 쓰이지 않는 동박 131.39 mm와 비아 10개를 제거했다. 재충전 후 J203–보호소자–트랜시버의 HS1·HS2·FT 경로와 두 슬롯에서의 Base 리셋 버튼 접근 공간을 확인했다. [동박 경로 검사](../hardware/verification/path-check.json) · [기구 검사](../hardware/verification/mechanical-check.json)

| 경로 | 배치 변경 직전 | 변경 후 |
| --- | ---: | ---: |
| R211.1–U203.11 (`FT_H`) | 62.07 mm | 14.28 mm |
| R211.2–U203.8 (`FT_RTH`) | 49.94 mm | 1.76 mm |
| R212.1–U203.12 (`FT_L`) | 미연결 | 4.84 mm |
| R212.2–U203.9 (`FT_RTL`) | 25.88 mm | 12.80 mm |

초기 J102.4 전원 시험본에서는 A 슬롯의 기존 HS1_L 경로가 끊겨 채택하지 않았다. Add-on J201의 호스트·Legacy 핀에서도 기존 동박을 고정한 채 패드 중심 ±4.3 mm 안에서 패드 밖 관통 비아를 탐색했다. 시험한 11개 핀(7–10, 12–18) 모두에서 현 배선과 공존하는 비아 자리를 찾지 못했다. 다음 배치 변경은 커넥터 양쪽의 기존 배선과 비아를 함께 다뤄야 한다.

## 작업 파일

아래 경로는 HexCAN 로컬 작업 사본 기준이다.

| 경로 | 내용 |
| --- | --- |
| `hardware/HexCAN/Gateway_Addon/Gateway_Addon.kicad_pro` | 공통 Add-on KiCad 프로젝트 |
| `hardware/HexCAN/Gateway_Base/Gateway_Base.kicad_pro` | Base KiCad 프로젝트 |
| `hardware/verification/Addon-drc.json`, `Base-drc.json` | 보드별 마지막 DRC 결과 |
| `hardware/verification/path-check.json` | CAN 신호 경로 연결 검사 |
| `hardware/verification/mechanical-check.json` | 기구 검사 산출물 |
| `docs/Gateway_Design.docx` | 기존 설계서 |
| `docs/mechanical/` | PCB 외형과 패널 가공 참고 자료 |

# HexCAN 하드웨어 설계 및 제조 검토 기준

Base와 공통 Add-on의 설계 변경부터 제조 승인까지 적용한다. 원문은 「회로 설계 리뷰 가이드 및 체크리스트」(2026.12, Rev. 1.0)다. 아래 81개 ID는 [기존 보드별 검토 기록](checklist-review.md)과 연결된다.

**제조 승인 조건** — P0에서 FAIL과 UNVERIFIED가 각각 0건이어야 한다. P1은 해결하거나 검증 근거·잔여 위험·책임자와 승인자를 기록해 예외 승인을 받는다. 예외는 P1 이하에만 허용한다. ERC·DRC 결과와 전기적 동작의 검증 근거를 각각 확인한다.

## 판정 방법

1. 대상 보드와 리비전, 사용 조건, 합격 기준을 정한다. 변경 시 해당 부품과 연결된 전원·신호·상대 보드·펌웨어까지 영향 범위를 추적한다.
2. 아래 표의 기본 등급을 실제 고장 영향에 맞춰 조정하고 근거를 남긴다. HexCAN에서는 의도치 않은 차량 CAN 송신으로 이어지는 S24를 **P0**로 올린다. 전원 안정성·보호·필수 통신도 고장 영향이 치명적이면 P0로 올린다.
3. 검토 기록에 보드별로 ID와 판정을 적는다. **P**는 근거를 확인한 PASS, **F**는 기준을 충족하지 못한 FAIL, **U**는 근거가 부족한 UNVERIFIED다. **N/A**는 적용 제외 사유를 적는다. 판정 근거가 바뀌면 다시 검증한다.

| 기본 등급 | 중요도 | 고장 영향과 조치 |
| --- | --- | --- |
| P0 | Critical | 부품 손상, 필수 기능 미동작, 안전 위험 또는 PCB 재제작 가능성. FAIL 또는 UNVERIFIED 해소 전 제조 진행 금지. |
| P1 | High | 간헐적 오동작, 성능 저하, 신뢰성·EMC 위험. 제조 전 해결 또는 검증 근거를 갖춘 예외 승인 필요. |
| P2 | Medium | 양산성, 유지보수성, 디버깅 편의성 저하. 개선 필요성을 검토하고 미반영 사유 기록. |
| P3 | Low | 가독성, 일관성, 추가 최적화. 일정·비용 대비 개선 효과 검토. |

## 검토 순서

| 단계 | 검토 단계 | 확인 대상 | 관련 ID |
| --- | --- | --- | --- |
| 01 | Schematic | 핀맵, 전원, 필수 주변회로, 전기적 호환성 | S01–S29 |
| 02 | Stack-up | Layer 구성, Reference Plane, 목표 임피던스 | P01, R01–R02, R10 |
| 03 | Placement | 부품 배치, 기능 구획, 핵심 전류 루프 | P02–P17 |
| 04 | Critical Routing | 전원, GND, Clock, 아날로그 및 고속 신호 | R01–R17 |
| 05 | Full Routing | 전체 배선, SI/PI, EMI, 제조성 | R01–R25 |
| 06 | Release | ERC/DRC, BOM, Gerber, 조립 및 기구 검증 | M01–M10 |
| 07 | Ruthless Review | 설계 가정, 잠재적 실패 요인, 미해결 항목 재검증 | 미해결 항목과 변경 영향 전체 |

본격적인 배선 전에 적층과 핵심 부품 배치를 검토해 승인한다. 전체 배선 후에는 구리면을 다시 채워 실제 동박을 추적한다. 제조 전에는 조립 업체에 전달할 파일을 독립적으로 검사한다.

## HexCAN에서 확인할 주요 경로

| 검토 대상 | 확인 방법과 기록 |
| --- | --- |
| 주차·기상 전원 S03·S10·S13 | 12 V 입력에서 시동, 주차, 복귀를 구분한다. 5V_CAN이 꺼지고 3V3_SYS가 유지될 때 역급전, 각 HS 채널의 개별 기상, 슬롯 IRQ, PWR_HOLD와 전원 복귀 파형을 기록한다. [주차 전원](parked-power.md) |
| 송신 인터록 S07·S24 | 두 슬롯에서 리셋·저전압·MCU 정지·통신 단절을 각각 시험한다. OE 해제 시간과 TXD 상태를 측정하고 재승인 전까지 송신이 차단되는지 확인한다. [부팅 검토](slot-boot.md) |
| SPI·USB·CAN R02·R10–R14 | 실제 제조 적층과 인접 기준면을 따라 귀환 전류를 추적한다. 에지 속도·경로 길이·타이밍 여유로 정합 조건을 정한다. J203에서 보호소자와 트랜시버까지 채널별 H/L을 확인한다. [슬롯 SPI](slot-spi.md) · [배선 검토](routing-review.md) |
| 기구·실장 P06·M06–M09 | Base와 공통 Add-on 두 장의 두께, J102·J103과 J201 체결, J202 레일 간격, J203 개구, 리셋 접근성을 확인한다. 공칭 모델과 실측을 구분하고 BOM·CPL의 실장 방향과 수량을 대조한다. [기구 검토](mechanical/RT6080-fit.md) · [제조 자료](../hardware/fabrication/README.md) |

## 설계 체크리스트

### 회로도 · 29개

| ID | 기본 등급 | 항목 | 세부 확인 기준 |
| --- | --- | --- | --- |
| S01 | P0 | Pin Mapping | 정확한 MPN 및 패키지 기준으로 Symbol의 핀 번호·핀 기능·핀 타입이 데이터시트와 일치하는가? |
| S02 | P0 | 전원 연결 | 모든 VDD, VSS, VDDA, VREF, VBAT, Exposed Pad 및 내부 Regulator 핀이 권장 방식으로 연결되었는가? |
| S03 | P0 | 전원 용량 | 최대 부하, 순간 Peak 전류, Inrush Current 및 기동 조건에서 전원 공급 능력이 충분한가? |
| S04 | P0 | 전압 레벨 | IC 간 I/O 전압, VIH/VIL, VOH/VOL 및 Level Shifter의 방향·전압 조건이 적합한가? |
| S05 | P0 | 필수 주변회로 | 제조사 Reference Schematic의 필수 저항·커패시터·내부 Regulator용 외부 부품 등이 누락되지 않았는가? |
| S06 | P0 | Decoupling Capacitor | 전원 핀별 요구 용량·수량·정격을 충족하며 DC Bias를 포함한 유효 용량이 확보되는가? |
| S07 | P0 | Boot / Reset / Enable | 초기 부팅, Reset 및 전원 차단 상태에서 모든 IC가 의도한 모드와 안전한 출력 상태를 유지하는가? |
| S08 | P0 | Pull-up / Pull-down | 필수 Pull 저항의 방향·값·누락 여부 및 내부 Pull과의 충돌, 초기 부팅 레벨을 검토했는가? |
| S09 | P0 | Clock / Crystal | 주파수, Load Capacitance, ESR, 발진 여유, Drive Level, 허용오차가 적합한가? |
| S10 | P0 | 전원 시퀀싱 | Power-up/down 순서, 안정화 시간, Reset 해제 시점 및 각 전원 Rail의 기동 조건이 적합한가? |
| S11 | P0 | 부품 정격 | 전압·전류·전력·온도 등 권장 동작 범위 및 과도조건의 Absolute Maximum Rating을 만족하는가? |
| S12 | P0 | Footprint 매칭 | Symbol, Footprint, Pin 1 방향 및 실제 주문할 MPN의 패키지 도면이 일치하는가? |
| S13 | P0 | 역전류 / 역급전 | 부분 전원 차단 시 I/O나 보호 다이오드를 통한 Back-powering, 역전류 문제가 없는가? |
| S14 | P1 | 전원회로 안정성 | DC/DC 및 LDO의 Feedback, Compensation, 출력 Capacitance, ESR 및 부하 범위가 적합한가? |
| S15 | P1 | 통신 인터페이스 | I²C Pull-up, SPI 방향, UART TX/RX, CAN 종단 및 USB 연결 등 프로토콜별 요구 조건이 적합한가? |
| S16 | P1 | 외부 보호회로 | ESD, TVS, Surge, 역극성, 과전류·과전압 보호가 예상 환경과 보호 대상에 적합한가? |
| S17 | P1 | 미사용 핀 처리 | NC, Reserved, 미사용 Input/Output을 제조사 가이드에 따라 처리했는가? |
| S18 | P1 | Signal Termination | 고속 신호의 반사와 Ringing을 고려한 종단 또는 직렬저항의 필요성과 값이 검토되었는가? |
| S19 | P1 | Analog Signal Chain | 입력 범위, Gain, Offset, 필터, ADC Reference 및 ADC 입력 구동·Settling 조건이 적합한가? |
| S20 | P1 | Noise Filtering | 전원·신호의 LC, RC, Ferrite Bead가 목표 주파수에 적합하며 공진·전압 강하 문제가 없는가? |
| S21 | P1 | Thermal Design | 최대 부하 및 주변 온도에서 Junction Temperature, 소자 손실, 방열 여유가 허용 범위 이내인가? |
| S22 | P1 | Worst-case Analysis | 부품 공차, 온도, MLCC DC Bias, 전원 편차, 노화 및 부하 변동에도 요구 성능을 만족하는가? |
| S23 | P1 | IC 간 동작 호환성 | Timing, Bus Contention, Address 충돌, 초기 출력 상태 및 입력 구동 조건을 검토했는가? |
| S24 | P1 | Fail-safe | 통신 단절, MCU 정지, Brownout, 센서 단선·단락 시 정의된 안전 상태로 전환되는가? |
| S25 | P2 | Debug / Programming | SWD, JTAG, UART, Bootloader로 최초 프로그래밍, 디버깅 및 복구가 가능한가? |
| S26 | P2 | Test Point | 주요 전원, Clock, Reset, 통신 및 아날로그 신호의 측정이 가능한가? 측정 부하도 적합한가? |
| S27 | P2 | Tuning / Rework | 0 Ω, DNP, 필터·종단저항 등 초기 Bring-up 및 튜닝을 위한 선택지가 적정한가? |
| S28 | P2 | BOM 최적화 | 부품 수급, 단종 가능성, 대체 부품의 전기·기구적 호환성, 공용화 및 비용을 검토했는가? |
| S29 | P3 | 회로도 가독성 | 기능 블록, Net Naming, 신호 방향, 전원 표기 및 회로 주석이 일관적인가? |

### 적층과 배치 · 17개

| ID | 기본 등급 | 항목 | 세부 확인 기준 |
| --- | --- | --- | --- |
| P01 | P0 | PCB Stack-up | Layer 역할, 인접 Reference Plane, 절연 두께 및 임피던스 요구사항이 적절히 정의되었는가? |
| P02 | P0 | Decoupling Capacitor | 해당 전원 핀에 가깝고, 전원 핀–Cap–GND 전체 루프의 면적·인덕턴스가 최소화되는가? |
| P03 | P0 | DC/DC Power Stage | 입력 Cap, MOSFET, Inductor, Diode 등 핵심 전력 부품의 배치가 Hot Loop를 최소화하는가? |
| P04 | P0 | Crystal / Oscillator | 발진 핀 인근에 제조사 가이드에 맞게 배치되며 Load Cap의 GND 경로가 적절한가? |
| P05 | P0 | 부품 방향 및 극성 | Pin 1, Diode, LED, 극성 Cap, 커넥터 핀 방향 등이 회로·실장 도면과 일치하는가? |
| P06 | P0 | 기구적 정합성 | PCB 외곽, 체결 홀, 커넥터, 케이스, 부품 높이 및 공차를 고려해 간섭이 없는가? |
| P07 | P1 | Functional Partitioning | 전원·디지털·아날로그·RF·외부 인터페이스를 적절히 구획하여 노이즈 결합을 줄였는가? |
| P08 | P1 | ESD / TVS 배치 | 외부 커넥터 근처에서 과도전류를 짧은 저임피던스 경로로 우회시키는가? |
| P09 | P1 | Termination 배치 | 직렬 종단은 신호원 측, 병렬 종단은 토폴로지상 요구되는 버스 끝 또는 수신단에 위치하는가? |
| P10 | P1 | Feedback 부품 배치 | DC/DC Feedback·Compensation 부품이 IC 근처 저노이즈 영역에 위치하는가? |
| P11 | P1 | Analog 부품 배치 | ADC Reference, Op-amp Feedback, 입력 필터 등이 해당 핀 가까이에 배치되었는가? |
| P12 | P1 | RF / Antenna | Antenna Keep-out, Matching Network, RF 부품 배치 및 모듈 제조사 가이드를 준수하는가? |
| P13 | P1 | Thermal Placement | 발열원 사이의 간격, 방열 면적 및 온도에 민감한 부품과의 이격이 충분한가? |
| P14 | P1 | Sensor Placement | 센서 계측축, 열원, PCB 휨, 체결 응력 및 진동 전달 특성을 고려했는가? |
| P15 | P2 | 조립성 | 부품 간격, 양면 실장, 커넥터 결합, 납땜 및 Rework 작업 공간이 확보되었는가? |
| P16 | P2 | 디버깅 접근성 | 실장·조립 후 Test Point, 디버그 커넥터 및 스위치에 접근할 수 있는가? |
| P17 | P3 | 배치 밀도 최적화 | 전기·기구·제조 조건을 유지하며 불필요한 공간 사용과 비효율적인 배치를 줄였는가? |

### 배선 · 25개

| ID | 기본 등급 | 항목 | 세부 확인 기준 |
| --- | --- | --- | --- |
| R01 | P0 | GND Plane | 연속적인 저임피던스 GND Plane을 확보하고 불필요한 분할·절단이 없는가? |
| R02 | P0 | Signal Return Path | 고속 신호 하단 Reference Plane이 연속적이며 귀환 전류의 우회가 최소화되는가? |
| R03 | P0 | Decoupling Loop | IC 전원 핀–Cap–GND 전체 전류 루프가 짧고 넓은 저임피던스 연결로 구성되었는가? |
| R04 | P0 | Switching Hot Loop | 높은 di/dt를 갖는 스위칭 전류 루프의 면적과 기생 인덕턴스가 최소화되었는가? |
| R05 | P0 | Power Trace | 전류, 온도 상승, 전압 강하에 적합한 선폭과 구리 두께·Plane 면적이 확보되었는가? |
| R06 | P0 | Power / GND Via | Via 수량·직경·도금 및 연결부가 필요한 전류 용량을 확보하며 병목이 없는가? |
| R07 | P0 | Clearance / Isolation | 사용 전압·환경·적용 안전 규격에 적합한 공간거리와 연면거리가 확보되었는가? |
| R08 | P0 | Clock Routing | 발진·Clock 배선이 짧고 불필요한 Via, Stub, 노이즈 신호와의 결합이 최소화되었는가? |
| R09 | P1 | Switching Node | SW Node의 면적이 필요 이상으로 크지 않고, 민감 신호·Feedback 배선 및 부품과 충분히 이격되었는가? |
| R10 | P1 | Controlled Impedance | USB, RF, 고속 인터페이스의 목표 임피던스와 허용오차가 Stack-up 및 배선 규칙에 반영되었는가? |
| R11 | P1 | Differential Pair | 차동 임피던스, Pair 간격, Skew, Via 구조 및 Reference Plane이 적합한가? |
| R12 | P1 | Length Matching | 실제 Timing 및 Skew 요구에 맞는 배선 길이 정합이 이루어졌으며 불필요한 Meander가 없는가? |
| R13 | P1 | Crosstalk | 고속·Clock·Switching 신호 사이의 평행 배선, 이격 및 노이즈 결합을 검토했는가? |
| R14 | P1 | Layer Transition | 신호 Layer 변경 시 Reference Plane 간 전류 귀환 경로 및 필요한 Return Via를 확보했는가? |
| R15 | P1 | Analog Routing | 고임피던스·미소신호 배선이 짧고 Leakage, 기생 Capacitance 및 노이즈에 강한 구조인가? |
| R16 | P1 | Feedback Routing | SW Node를 피하고 제조사 가이드에 따라 적절한 출력 지점에서 Feedback을 취하는가? |
| R17 | P1 | Kelvin Connection | Current Sense 및 정밀 전압 계측에서 전력 경로와 Sense 경로를 적절히 분리했는가? |
| R18 | P1 | ESD Discharge Path | ESD 유입 전류가 내부 회로를 불필요하게 통과하지 않고 적절한 방전 경로로 빠지는가? |
| R19 | P1 | Thermal Via | Exposed Pad와 전력 IC의 방열을 위한 Via, Copper Area 및 제조 방식이 적합한가? |
| R20 | P1 | Copper Bottleneck | Plane 분할, Pad 진입부, Via 주변 및 Thermal Relief에 전류 병목이 없는가? |
| R21 | P2 | Stub / Via 최소화 | 불필요한 Stub, Via 및 우회 배선을 제거했는가? 고속 신호에 중요한 Stub은 P1 이상으로 평가한다. |
| R22 | P2 | Ground Stitching | 필요한 영역과 Layer 전환부에 GND Stitching Via를 적절히 배치했는가? |
| R23 | P2 | Copper Pour | Floating Copper, Copper Island, 좁고 긴 Copper 영역이 의도에 맞게 처리되었는가? |
| R24 | P2 | DFM | 선폭, 간격, Drill, Annular Ring, Solder Mask, Paste 조건이 실제 PCB·실장 제조사 기준을 만족하는가? |
| R25 | P3 | Routing 최적화 | 전기적 이점 없이 복잡하거나 길어진 배선을 단순화할 수 있는가? |

### 제조 전 검증 · 10개

| ID | 기본 등급 | 항목 | 세부 확인 기준 |
| --- | --- | --- | --- |
| M01 | P0 | ERC | 모든 Error 및 Warning 검토 · 예외 사항의 기술적 근거와 승인 확인. |
| M02 | P0 | DRC | 미배선, Short, Clearance, 제조 규칙 위반 및 DRC 예외 재확인. |
| M03 | P0 | Netlist Consistency | 최종 회로도와 PCB의 Netlist, 부품 RefDes, 핀 연결 일치 여부 확인. |
| M04 | P0 | Library Verification | Symbol, Footprint, Pin Mapping, 실제 MPN 및 Pin 1 재검증. |
| M05 | P0 | Reference Design | 핵심 IC의 Datasheet, Errata, Reference Design, Layout Guide 준수 여부 확인. |
| M06 | P0 | BOM Verification | 부품 정격, 정확한 MPN, 실장/DNP 상태, 대체 부품 및 회로 Rev. 확인. |
| M07 | P0 | 3D / Mechanical | 케이스, 커넥터, 체결부, 부품 높이·방향·간섭 및 공차 확인. |
| M08 | P0 | Gerber / Drill Review | 최종 제조 파일의 Layer, Drill, Mask, Paste, 외곽 및 슬롯 확인. |
| M09 | P0 | Assembly Review | Pick & Place 좌표, 회전 방향, 실장 면, Pin 1, 극성 및 실장 도면 확인. |
| M10 | P1 | Bring-up Plan | 전류 제한 설정, 초기 전원 인가, 소비전류, 부팅, 통신 및 기능 검증 절차 확보. |

## DRC와 함께 확인할 레이아웃 6개 항목

실제 간격·비아 구조·길이 기준은 해당 IC의 데이터시트와 레이아웃 가이드를 따른다.

| 관련 ID | 검토할 물리 경로 |
| --- | --- |
| P02·R03 디커플링 | 전원 핀에서 커패시터, GND 비아, IC 접지까지 전체 루프의 면적과 기생 인덕턴스를 확인한다. |
| R01·R02 귀환 전류 | 고속 신호 아래의 기준면 단절과 층 전환에 따른 귀환 전류 우회를 찾는다. |
| P03·R04 스위칭 루프 | 벅 컨버터의 입력 커패시터와 VIN·PGND 사이 고주파 루프를 최소화한다. |
| P04·R08 발진 회로 | 발진 배선을 짧게 하고 기생 용량과 신호 결합을 줄인다. 접지와 배치 금지 영역은 제조사 지침을 따른다. |
| P07·R13 기능 구획 | 노이즈원과 민감 회로를 물리적으로 구획하고 GND 면의 연속성을 확인한다. |
| P08·R18 보호 경로 | 커넥터 가까이에 TVS를 두고 과도전류가 내부 회로를 거치지 않도록 저임피던스 방전 경로를 확보한다. |

## 최종 적대 리뷰

| 원칙 | 검토자가 확인할 사항 |
| --- | --- |
| Datasheet First | 해당 부품의 Datasheet, Errata, Application Note, Reference Design 및 Layout Guide를 우선한다. |
| Pin-by-Pin Review | 주요 IC의 모든 핀에 대해 연결 상태, 요구 조건 및 연결 근거를 개별 검증한다. |
| Net-by-Net Review | 주요 전원·신호 Net의 연결, 배선, 귀환 경로를 추적한다. |
| Current Path Review | 정상·과도 상태, 전원 차단, 외부 노이즈 유입 시 전류 경로를 확인한다. |
| Worst-case Review | Typical 조건뿐 아니라 공차·온도·전원·부하의 최악 조건을 검증한다. |
| Evidence-based Review | PASS는 근거가 있어야 한다. 자료·계산·측정 결과 등으로 검증한다. |
| No Unverified Assumption | 확인하지 못한 항목은 PASS 처리하지 않고 UNVERIFIED로 기록한다. |
| Minimum Complexity | 효과가 불분명한 부품, 필터, 보호회로 및 배선을 검토하되 필수 기능을 제거하지 않는다. |
| Root Cause First | 규칙 위반 지적에 그치지 않고 가능한 실패 현상, 원인 및 개선안을 명시한다. |
| Zero Critical Issues | 미해결 P0 없이 제조 단계로 넘어간다. |

## 검토 및 승인 기록 양식

[설계 인수인계](design-handoff.md)에 미해결 항목과 후속 조치를 연결하고, 원자료는 [검증 결과 폴더](../hardware/verification/)에 보관한다. 검증에 사용한 회로도·PCB·BOM·제조 파일의 리비전을 고정한다. 이후 변경된 경로의 기존 판정은 재검증 후 갱신한다.

### 항목별 기록

| ID / 적용 등급 | 보드·부품·넷·층·좌표 | 판정 | 기준 문서 절·페이지와 계산·측정값 | 원인과 예상 영향 | 조치·담당자·기한 | 재검증 결과·근거 링크 |
| --- | --- | --- | --- | --- | --- | --- |
|  |  |  |  |  |  |  |

### 제조 승인 기록

| 항목 | 기록할 내용 |
| --- | --- |
| 프로젝트·보드 | 보드명, 슬롯 구성, 실장 옵션 및 수량 |
| 설계 리비전 | 회로도·PCB 커밋 및 제조 적층 |
| 제조 리비전 | BOM·CPL·Gerber·드릴 파일 버전과 해시 |
| 미해결 건수 | P0 및 P1 각각의 FAIL·UNVERIFIED 건수 |
| 예외 및 잔여 위험 | ID, 근거, 영향, 책임자, 예외 승인자와 승인일 |
| 검토 이력 | 설계자, 검토자, 승인자, 검토일 |
| 최종 판정 | 승인 또는 보류, 판단 근거와 재검토 조건 |

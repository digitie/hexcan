# HexCAN 회로도·PCB 적합성 검토

2026-11-29 · KiCad 10.0.6 · Base 및 A/B 공용 Add-on

현용 두 보드의 12월 11일 수정 결과와 제작 보류 사유는 [체크리스트 리뷰](checklist-review.md)에 있다. 아래는 11월 29일 설계의 판정이다.

**당시 판정 — 두 보드 모두 제작 보류.** Add-on의 FT 채널은 MCU 핀 할당을 검토해야 한다. 두 보드의 PCB에는 동작에 필요한 전원·접지·제어 신호의 미연결이 남아 있다.

## 우선 해결 항목

| 우선순위 | 대상 | 근거와 조치 |
| --- | --- | --- |
| P0 | Add-on FT 회로도 | U201의 FT 송수신은 PB10/PB11에 연결되어 있으나 두 핀에는 FDCAN 대체 기능이 없다. 하드웨어 CAN을 사용할 경우 배선 완료 전에 FDCAN3 핀으로 수정한다. |
| P0 | Add-on PCB | 미연결 101건. `5V_CAN`, `GND`, `FT_BAT_AON`, `MCU_NRST`, `TX_READY_NCLR`, `/VDDA_REF`와 Base 연결용 UART 경로부터 처리한다. |
| P0 | Base PCB | 미연결 80건. `VIN_PROT`, `VIN_OR`, `5V_CAN`과 U101 `BB_VCC` 핀 18–MODE 핀 2가 포함된다. Base 작업 시 전원·접지와 전압 검출 경로를 우선 완결한다. |
| P1 | Add-on HS2 종단 | SW202는 24 V 차동 고장 조건에서 접점당 97.2 mA가 흐르는 구성이며, 24 V 개폐 정격은 25 mA다. 전원을 끈 상태에서 설정하도록 명시하거나 통전 중 조작에 맞는 회로로 변경한다. |
| P1 | Base·Add-on 보드 간 전원 | DF40의 정격은 0.3 A, 동작 상한은 85 °C다. 병렬 접점의 전류 분담, 기동 전류, 전압 강하, 케이스 내부 최고 온도를 확인한다. |

## 회로도

### CAN 채널과 보호

- **MCU 핀 할당.** U201 STM32G473CEU6의 PB10(핀 22)과 PB11(핀 24)은 각각 `FT_TX_MCU`, `FT_RXD`에 연결된다. HS1의 PA11/PA12와 HS2의 PB5/PB6는 각각 FDCAN1·FDCAN2에 맞는다. FT 경로에 FDCAN3를 사용할 경우, 현재 회로도에서 미사용인 PB3(RX)와 PB4(TX)를 후보로 검토할 수 있다. 디버그 기능과의 충돌도 확인한다. [ST DS12712 표 12, pp. 62, 65, 68–69](https://www.st.com/resource/en/datasheet/stm32g473cb.pdf)
- **PHY 핀과 ESD.** U202/U215의 VCC는 5 V, VIO는 3.3 V이며 CANL·CANH·STB는 각각 핀 6·7·8이다. D201–D203은 핀 1·2를 버스에, 핀 3을 GND에 연결한다. U203 TJA1055T/3의 RXD·ERR에는 풀업이 있고, 5.5 V 입력을 허용하는 U204가 3.3 V 로직으로 변환한다. FT PHY는 최대 125 kBd다. [TI TCAN1044A-Q1 표 5-1](https://www.ti.com/lit/ds/symlink/tcan1044a-q1.pdf) · [TI ESD2CAN24-Q1 표 4-1](https://www.ti.com/lit/ds/symlink/esd2can24-q1.pdf) · [NXP TJA1055 표 4–5](https://www.nxp.com/docs/en/data-sheet/TJA1055.pdf) · [TI SN74LVC2G17-Q1](https://www.ti.com/lit/ds/symlink/sn74lvc2g17-q1.pdf)
- **HS2 종단.** SW202의 두 접점을 모두 닫으면 `(120 + 120 + 6.8) Ω / 2 = 123.4 Ω`이다. 24 V 차동 조건에서 접점당 97.2 mA는 무개폐 정격 50 V/100 mA 범위에 들어가며, 24 V 개폐 정격 25 mA의 약 3.9배다. 한 접점만 닫으면 246.8 Ω이므로 두 접점을 함께 설정하는 절차를 명시한다. [Nidec CAS-220 전기 특성](https://www.nidec-components.com/eu/product/detail/00000188/)
- **송신 인터록.** JP201–JP203은 기본 개방이고 U211/U212의 오픈드레인 출력이 래치의 공통 클리어를 구동한다. `TX_READY_NCLR`에 연결된 U201 PB12가 High를 능동 구동하지 않도록 펌웨어를 검증한다. 기동·리셋·저전압·전원 차단 조건에서 TXD가 의도대로 비활성 상태인지 시험한다. [TI TPS3890](https://www.ti.com/lit/ds/symlink/tps3890.pdf) · [TI SN74HCS74](https://www.ti.com/lit/ds/symlink/sn74hcs74.pdf) · [TI TXU0101](https://www.ti.com/lit/ds/symlink/txu0101.pdf)

### 전원과 웨이크

| 항목 | 회로도 검토 |
| --- | --- |
| Base U101 | R139+R148(32.81 kΩ), R140(10 kΩ), FB 1.2 V로 공칭 **5.137 V**. ISP–ISN 50 mV와 R136 33 mΩ의 전체 레일 전류 제한은 공칭 **1.52 A**다. |
| Base U102 | R145+R149(46 kΩ), R146(10 kΩ), FB 0.6 V로 공칭 **3.360 V**다. |
| 전원 감시 | TPS389001의 SENSE 기준 1.15 V로 Base U110 약 **4.70 V**, Add-on U211 약 **3.19 V**, U212 약 **4.83 V**에서 하강을 감지한다. 부품 편차, 배선·접점 강하, 히스테리시스와 기동 과도를 포함한 마진은 확인이 필요하다. |
| 입력 보호·웨이크 | LM7480-Q1 U107의 RTN 패드 13은 개방으로 지정되어 있다. TVS와 OV 차단 뒤의 VIN_PROT, 상시 공급인 FT_BAT_AON 분기의 과도현상 응답을 각각 확인해야 한다. TJA1055 sleep 진입부터 VCC가 꺼진 상태의 버스 wake 및 INH 재기동까지 연속 시험이 필요하다. |

[TPS552872-Q1 §6.5, §7.3.13](https://www.ti.com/lit/ds/symlink/tps552872-q1.pdf) · [TPS62850x-Q1 전기 특성](https://www.ti.com/lit/ds/symlink/tps628503-q1.pdf?ts=1779345990505) · [TPS3890 §7.5, §8.2](https://www.ti.com/lit/ds/symlink/tps3890.pdf) · [LM7480-Q1 §10.4](https://www.ti.com/lit/ds/symlink/lm7480-q1.pdf) · [TJA1055 §7.2, 표 5](https://www.nxp.com/docs/en/data-sheet/TJA1055.pdf)

## PCB 레이아웃

### 배선과 기준면

- 두 보드는 4층이다. 신호 배선은 F.Cu/B.Cu에 있고, 각 보드에서 In1.Cu(L2)의 GND 구역은 하나의 채운 영역이다. 재충전 DRC에서 외층 GND와 패드의 미연결이 별도로 확인됐다.
- 기존 [경로 검사](../hardware/verification/path-check.json)는 Add-on의 J203에서 각 PHY까지 HS1·HS2·FT H/L 6개 경로가 연결되어 있음을 기록했다. 현재 DRC에 남은 HS2_H·FT_H 등의 분기 미연결을 기본 실장과 Legacy 옵션별로 확인한다. Base J101–DF40의 CAN 경로 12개 중 8개는 기존 경로 검사에서 미연결이며 Legacy 옵션에 해당한다.
- **Add-on HSE.** Y201은 B.Cu, U201과 C203은 F.Cu에 있다. `HSE_OUT`의 배선은 합계 7.58 mm이고 층 전환 비아가 2개다. 각 비아에서 가장 가까운 GND 비아는 2.95 mm와 3.12 mm 떨어져 있다. 결정과 부하 커패시터를 발진 핀 가까이 모아 루프와 층 전환을 줄이는 방향을 검토한다.
- **Base 전원과 USB.** `5V_CAN`과 `3V3_SYS`에 0.135 mm 폭의 외층 세그먼트가 있다. 전체 경로의 허용 전류는 병렬 구리면, 비아, DF40의 전류 분담을 포함해 산정해야 한다. USB 서비스 패드 쪽 `USB_DM`에는 배선 세그먼트가 없고 `USB_DP`는 층 전환이 3회다. USB 완결 시 두 경로와 기준면을 함께 확인한다.

### 배치, 조립과 열

- Add-on 외곽은 **40.45 × 14.80 mm**이고 배치 검사기의 courtyard 점유율은 앞면 **68%**, 뒷면 **65%**다. U203과 U215의 courtyard에서 보드 가장자리까지 각각 **0.07 mm**, **0.11 mm**다. 두 위치는 0.5 mm 계획 기준으로 선별한 조립 검토 대상이다. 부품 몸체와 패드 위치, 패널 절단 방식, 조립 업체 기준으로 판정한다.
- J203 courtyard는 Add-on 외곽을 약 **0.13 mm** 넘는다. J203은 후면 가장자리에서 체결하도록 설계됐고 절연 고정 탭에 0.30 mm 동박–외곽 규칙이 따로 있다. A/B 슬롯 모두 플러그 삽입 방향과 패널 공차를 실물로 확인한다. Base J106의 약 0.02 mm courtyard 돌출도 조립 시 확인한다.
- 최소 배선 폭은 Base **0.115 mm**, Add-on **0.108 mm**이며 최소 비아 드릴은 두 보드 모두 **0.20 mm**다. Add-on은 0201과 0.4 mm 피치 커넥터를 포함한 양면 실장이다. 제조·조립 업체와 패널 레일, 피듀셜, 제조 공차를 확정한다.
- 열 분석은 25 °C에서 Base U102 한 부품만 추정했다. Add-on은 소비전력 모델이 없어 추정치가 없다. DF40 플러그와 리셉터클의 동작 상한은 85 °C다. 밀폐 케이스의 온도와 전원·종단 부품의 발열을 실측해야 한다. [Hirose DF40 플러그](https://www.hirose.com/en/product/p/CL0684-4010-9-51) · [Hirose DF40 리셉터클](https://www.hirose.com/en/product/p/CL0684-4005-9-51)

## 검사 결과와 경고의 의미

| KiCad 10.0.6, 현재 원본 | Base | Add-on |
| --- | ---: | ---: |
| ERC 전기 오류 | 0 | 0 |
| ERC 라이브러리 심볼 차이 경고 | 3 | 16 |
| DRC 미연결 오류 | 80 | 101 |
| DRC 풋프린트 라이브러리 차이 경고 | 105 | 95 |
| 회로도–PCB 비교 경고 | 179 | 176 |

- 미연결 수는 이전 저장 보고서와 같다. 회로도–PCB 비교 경고 중 Base 46건과 Add-on 64건은 계층 시트명 안의 `/`와 `{slash}` 표기 차이로 확인했다. 나머지 133건·112건은 PCB에 `LCSC` 또는 `Assembly` 필드가 빠졌다는 경고다.
- 라이브러리 경고는 저장된 심볼·풋프린트와 설치된 라이브러리의 차이를 뜻한다. 변경이 필요한 항목은 핀 번호, 패드, 실크, courtyard를 제조사 도면과 대조해 선별한다.
- 배치 검사는 일반 간격·외곽 계획값과 0.25 mm 그리드를 적용했다. 해당 수치는 배치 검토의 출발점으로 사용했다. 위 표는 프로젝트에 저장된 규칙을 적용했으며, 단독 전역 라벨·풋프린트 필터 및 누락 courtyard 등 일부 검사는 비활성화되어 있다.

## 검토 범위

- KiCad CLI로 계층 BOM과 XML 넷리스트를 추출하고 ERC, 구리 영역 재충전 DRC, 회로도–PCB 비교를 수행했다. KiCad Happy의 회로도·전체 PCB·교차·EMC·열 분석기와 PCB Layout Design 배치 검사를 사용했다.
- 제조사 자료는 위에 명시한 부품과 인터페이스를 대상으로 대조했다. 전체 품번·LCSC 코드 대조와 수명주기 확인, 차량용 과도현상·EMC 시험과 실물 조립 시험이 남아 있다. 현재 환경에서 SPICE 실행 파일과 제작용 Gerber 세트가 확인되지 않아 시뮬레이션과 제작 파일 검증은 수행하지 않았다.
- 부품 목록은 [BOM](BOM.md), 작업 순서는 [설계 인수인계](design-handoff.md)를 참조한다.

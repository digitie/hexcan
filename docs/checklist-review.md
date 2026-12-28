# HexCAN 회로·레이아웃 체크리스트 리뷰

검토 항목별 세부 기준과 다음 리비전의 판정·승인 양식은 [하드웨어 설계 및 제조 검토 기준](hardware-design-guide.md)에 있다.

슬롯 GPIO 확장과 IRQ 반영 후의 부팅 예외, MOSI 단축 결과와 CAD 검사값은 별도로 갱신했다. 아래 수치는 최초 리뷰 시점의 기록이다. [부팅 검토](slot-boot.md) · [현재 배선 결과](slot-spi.md)

2026-12-11 · RT-6080 · Base 1장, 동일한 Add-on 2장 · KiCad 10.0.6

**제작 승인 보류.** Add-on의 세 CAN 송신 버퍼에서 입력과 접지의 패드 번호가 서로 바뀐 오류를 찾아 회로도와 PCB에서 수정했다. 두 보드의 CAD 연결 및 제조 동박 검사는 통과했다. 고속 신호 기준면, 정상 전압에서 MCU 정지 시 송신 차단, 차량 전원 부하와 과도 내성은 아직 승인할 수 없다. [보드 해시·패드 경로·항목별 결과](../hardware/verification/checklist-review.json)

**후속 수정.** 아래 81항목은 최초 리뷰 시점의 기록이다. 이후 4층에서 Base와 공통 Add-on을 재배선했다. 현재 Base A MISO의 인접 접지면 공백은 5.976 mm, Add-on SCK·MISO는 8.960 / 6.650 mm다. R02와 24 MHz 실물 시험은 미종결이다. [SPI 배선 후속 수정과 현재 측정값](slot-spi.md) · [검증 원자료](../hardware/verification/spi-return-rework.json)

## 현용 보드의 발주 판단

두 보드의 KiCad 비아 충전·캡 설정과 Base USB 임피던스 제어 설정에 제작 의도를 반영했다. 공통 원점을 적용한 Gerber·드릴, BOM/CPL, 조립도, 고객 측 핀 1 좌표를 보드별로 내보냈다. A·B 모두 같은 송수신형 BOM/CPL을 사용한다. 초기 전원 시험 후 두 장에 각각 송신 요청 점퍼 세 곳을 납땜해 검사한다. [시제품 발주 파일과 업체 전달 조건](../hardware/fabrication/README.md)

**격리 벤치용 초도 시제품은 제조 조건 확인 후 진행 가능하다. 차량 장착과 양산 승인은 보류한다.** KiCad 10.0.6에서 두 PCB의 DRC 위반·미연결·회로도 불일치와 ERC 오류는 모두 0건이다. 기존 ERC 경고는 Base 3건, Add-on 16건이다. [현용 PCB 해시 및 제조 동박 검사](../hardware/verification/slot-irq-expander.json)

- 하드웨어 독립 리뷰에서 Add-on U201.49의 Ø0.20 mm 관통 비아 3개와 당시 Base U111.6의 패드 내 비아를 확인했다. 이후 U111을 HVQFN으로 교체해 이 겹침은 해소됐다. 두 보드 모두 4층 견적에서 비아 충전·동도금 캡, 스텐실 조건, BOM/CPL의 핀 1과 실장 회전을 확인한다. Base USB 90 Ω 목표는 제조 적층으로 재확인한다. [JLCPCB 공정 사양](https://jlcpcb.com/capabilities/pcb-capabilities) · [USB 단면 계산](routing-review.md)
- 펌웨어 독립 리뷰에서 C6 단독 재시작 후 SCL Low를 해제하는 과정에 클럭 하나가 생길 수 있는 경로를 찾았다. 출력 래치 변경 전에 두 선을 읽도록 수정했고, GPIO 초기 상태 네 조합을 재시험했다. 정상 전압에서 MCU 정지·링크 단절 시 기존 CAN 송신 허용을 정해진 시간 안에 해제하는 독립 경로는 검증되지 않았다. [부팅 검토와 실측 지점](slot-boot.md)
- 전류 제한 12 V 전원에서 Base 단독, Add-on 1장, 2장 순서로 기동 전류·레일·발열을 확인한다. 24 MHz 슬롯 SPI 타이밍과 차량 전원 과도 내성은 미측정이다. [SPI 배선과 실물 합격 조건](slot-spi.md)

## 반영한 설계 변경

| 대상 | 변경 및 확인 결과 |
| --- | --- |
| Add-on U208·U209·U210 | 실장품 TXU0101DCKR의 DCK 패키지는 1 VCCA, **2 GND, 3 A**, 4 BY, 5 OE, 6 VCCB다. 이전 심볼은 2번과 3번을 바꿔 회로도와 PCB가 같은 오류를 공유했다. 공용 심볼과 현용 회로도를 바로잡고 세 버퍼의 실동박을 다시 배선했다. |
| FT 풀업 R242 | B.Cu (75.120, 87.776) mm로 옮겨 2번을 U210.3과 연결했다. 같은 면 최근접 코트야드 간격은 0.447 mm다. Base 대향 부품 코트야드와의 평면 투영 간격은 A 3.370 mm, B 3.450 mm다. 높이·공차를 포함한 실물 체결 시험은 남는다. |
| Base SPI | SCK·MISO 층 전환부 여섯 곳에 GND 비아를 추가했다. A 슬롯 MISO 아래의 국부 GND 면을 두 비아로 연결했다. 인접 GND 면 밖의 배선 길이 합이 15.533 → 13.760 mm로 줄었다. 3.3 V 공급면의 좁은 연결부가 끊어지는 더 큰 GND 형상은 채택하지 않았다. |
| 전원·클럭·커넥터 보호 | GND 패드 중심부터 가장 가까운 GND 비아까지 Base C133은 4.743 → 0.720 mm, Add-on HSE 부하캡 C202는 3.216 → 1.368 mm, FT 커넥터 보호소자 D203은 1.385 → 0.556 mm로 줄였다. |
| 실장 데이터 | 납땜 패드인 Base J101·J104를 자동실장 좌표에서 제외하고 공용 풋프린트 기본값도 수정했다. BOM과 좌표 파일의 부품 참조번호 집합이 Base 133개, Add-on 105개로 일치한다. 각 행의 좌표와 면을 PCB와 대조했다. |

실장품과 원제조사 DCK 핀표를 기준으로 확인했다. 1번과 6번은 U208·U209에서 모두 3.3 V이고 U210에서는 각각 3.3 V와 5 V다. 5번은 각 채널의 송신 허용 신호다. 아래 입력과 출력은 최종 PCB의 동박을 따라 확인했다. [TI TXU0101 데이터시트 표 4-1](https://www.ti.com/lit/ds/symlink/txu0101.pdf) · [현용 송신 회로도](../hardware/HexCAN/Gateway_Addon/Addon_TX_Drivers.kicad_sch)

| 채널 | STM32 → 버퍼 입력 | 버퍼 출력 → 트랜시버 |
| --- | --- | --- |
| HS1 | U201.34 → U208.3 | U208.4 → U202.1 |
| HS2 | U201.44 → U209.3 | U209.4 → U215.1 |
| FT | U201.42(PB4) → U210.3 | U210.4 → U203.2 |

변경 전후 넷리스트에서 소속 넷이 달라진 핀은 위 세 버퍼의 2·3번 여섯 개다. Base 핀맵과 양 보드 부품값·풋프린트·LCSC 코드는 이전과 일치한다. J201.7~10은 SPI, 13번은 BOOT0, 당시 14~18번은 NC였으며 외부 CAN은 J203을 사용한다. 이전 A/B 통합 Add-on에는 구 심볼과 배선이 남아 있어 재사용하려면 양 뱅크를 수정해야 한다.

## 검증 결과

| 검사 | Base | 공통 Add-on 1장 |
| --- | ---: | ---: |
| DRC 위반 / 미연결 / 회로도–PCB 불일치 | 0 / 0 / 0 | 0 / 0 / 0 |
| ERC 오류 / 경고 | 0 / 3 | 0 / 16 |
| Gerber·드릴 ↔ IPC-D-356 패드·비아 | 962 / 962 | 668 / 668 |
| 단선 / 단락 / 동박 누락 / 드릴 누락 | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 |
| 실장 좌표 ↔ BOM 부품 수 | 133 / 133 | 105 / 105 |

구리면 재충전 후 KiCad 규칙과 회로도 패리티를 검사했다. ERC 경고는 모두 저장 심볼과 라이브러리 차이이며, 전체 품번의 원제조사 핀표 대조는 미완료다. Gerber에서 4개 동박층·외곽·양면 마스크/페이스트·실크와 드릴을 출력하고 양면 렌더링을 확인했다. 실크와 마스크 개구가 겹친 면적은 래스터 검사에서 Base 앞면 0.002 mm², 나머지 면 0 mm²였다. 최종 실크 클리핑과 부품별 실장 회전은 제조사 확인 대상이다. [Base DRC](../hardware/verification/Base-drc.json) · [Add-on DRC](../hardware/verification/Addon-drc.json) · [Base ERC](../hardware/verification/Base-erc.txt) · [Add-on ERC](../hardware/verification/Addon-erc.txt)

## 제작 승인 전에 확인할 조건

1. **고속 귀환 경로(R02, FAIL).** Base A MISO는 13.760 mm, Add-on SCK·MISO는 각각 10.456 mm와 9.686 mm가 바로 인접한 GND 존 밖을 지난다. 값은 배선 중심선 투영 길이의 합이다. Add-on MOSI는 전체 48.890 mm에 비아 5개다. 전원면 협착을 유지하면서 연속 GND 위로 배선하는 안을 검토한다. 24 MHz는 앱 평가 목표로 두고 두 슬롯 각각의 수신 핀에서 SCK, MOSI, MISO 셋업·홀드, 듀티, 링잉을 측정한다. 두 슬롯의 짧은 프레임과 최대 길이 프레임 버스트에서 프레임 누락·CRC 오류·FIFO 오버런이 없고 필요한 서비스 지연을 만족해야 한다. ROM은 8 MHz 이하에서 검증한다. [슬롯 SPI 핀맵·타이밍 예산](slot-spi.md)
2. **송신 인터록(S24, 차량 적용 P0).** 전원 감시·리셋이 래치를 해제하는 경로는 있다. 전압이 정상인 상태에서 STM32가 정지하거나 C6 링크가 끊기면 이미 켜진 송신 허용이 유지될 수 있다. 허용할 최대 차단 시간을 먼저 정하고, 분리된 벤치 CAN에서 세 채널 각각의 OE·TXD·버스 상태를 기록한다. 리셋·저전압·CPU 정지·링크 단절 각각에서 기한 내 송신 해제와 의도한 재승인 전까지 차단 유지를 확인한다.
3. **전원과 보호(S03·S05·S11·S16, R05·R06).** 12 V 전류 제한 벤치 전원에서 슬롯 없이 시작하고 A, B, 양 슬롯 순서로 장착한다. 초기에는 JP201~203을 개방한다. 예상 기동 전류와 시험 하네스 정격에 맞춰 제한값을 정하고 무부하 시퀀스, 공칭 5.137 V·3.360 V, 슬롯별 기동 전류, 최대 동시부하에서 먼 쪽 전압과 부품 온도를 기록한다. 전류 제한 지속·비정상 발열·레일 오차가 있으면 중단한다. 일부 분기의 0.125 mm 동박, 전원 비아, 병렬 커넥터 접점은 부하별 전류 분담·전압강하로 검증한다. 고장·역접 및 과도펄스 시험은 적용 하네스 퓨즈·시험 레벨을 확정한 뒤 진행한다.
4. **제조·조립(M04·M07·M09).** 실장 전 전체 품번의 Pin 1·극성, 패드 내 비아 충전·캡과 페이스트 조건, 제조사 실장 회전을 확인한다. USB는 공칭 90.09 Ω이고 실제 제작 적층·임피던스 쿠폰/TDR 확인이 남는다. 양 슬롯과 케이스를 조립해 레일·헤더·케이블과 새 R242의 여유를 확인한다.

## 첨부 가이드 판정표

총 81항목 중 PASS 11건, FAIL 1건, UNVERIFIED 68건, N/A 1건이다. FAIL과 UNVERIFIED를 합산한 미종결 항목은 P0 32건, P1 28건, P2 8건, P3 1건이다. S24는 가이드 P1에서 차량 적용 P0으로 올렸다. 표의 PASS는 기재한 대상·범위에서 확인한 결과다.

### 회로도

| ID | 우선순위 | 항목 | 판정 | 근거와 남은 조건 |
| --- | --- | --- | --- | --- |
| S01 | P0 | Pin Mapping | UNVERIFIED | U208·U209·U210의 TI DCK 6핀 전부를 대조하고 2/3번을 수정했다. 전체 BOM의 패키지별 원제조사 핀 검토는 미완료다. |
| S02 | P0 | 전원 연결 | PASS | U201의 VBAT·VDD는 3V3_SYS, VDDA·VREF+는 필터 레일이다. 두 보드의 GND·3V3_SYS·5V_CAN 패드가 레일별 한 동박 그룹으로 연결된다. |
| S03 | P0 | 전원 용량 | UNVERIFIED | 5 V 전류 제한 공칭 1.52 A와 슬롯당 병렬 전원 접점의 정격이 서로 다르다. C6 RF 피크와 양쪽 슬롯 기동 시 전류 분담을 측정한다. |
| S04 | P0 | 전압 레벨 | UNVERIFIED | HS PHY는 VCC 5 V·VIO 3.3 V, U210은 3.3→5 V다. 전원 한쪽만 인가했을 때 PHY·MCU 핀 전류는 미측정이다. |
| S05 | P0 | 필수 주변회로 | UNVERIFIED | U101.18의 C120은 공칭 10 µF이고 TI는 유효 4.7 µF 초과를 요구한다. 실제 품번의 DC 바이어스 곡선과 온도 하한이 필요하다. |
| S06 | P0 | Decoupling Capacitor | UNVERIFIED | U201 디지털 VDD 세 핀에 100 nF를 확인했다. C133과 C202 접지를 보강했고 C206 접지 비아까지는 3.03 mm가 남는다. |
| S07 | P0 | Boot / Reset / Enable | UNVERIFIED | J201.13 BOOT0는 R202 47 kΩ 풀다운, A/B 리셋은 독립 구동이다. 실물 옵션 바이트, 리셋 폭 및 C6 스트랩 샘플링은 미검증이다. |
| S08 | P0 | Pull-up / Pull-down | PASS | TX 입력 R240/R241/R242는 3.3 V 풀업, NSS는 R256 10 kΩ 풀업이다. U214 미사용 플립플롭의 D·CLK·CLR은 GND, SET은 3.3 V에 연결했다. |
| S09 | P0 | Clock / Crystal | UNVERIFIED | HSE 16 MHz·LSE 32.768 kHz의 수정과 부하캡을 확인했다. 저온에서의 발진 여유와 기동 시간 측정이 필요하다. |
| S10 | P0 | 전원 시퀀싱 | UNVERIFIED | 이 리뷰 당시 U110이 로직 벅 EN을 제어했다. 상시전원 변경본은 TP111에서 5 V를 따로 감시한다. [변경 회로와 기상 시험](parked-power.md) 전원 천천히 인가·제거 및 차량 크랭킹 시 두 슬롯 NRST/OE 파형은 미측정이다. |
| S11 | P0 | 부품 정격 | UNVERIFIED | 입력 커패시터에 50 V·100 V품을 확인했다. 차량 과도전압, DF40 내부 온도, 종단 저항의 연속 고장전력 디레이팅은 미확정이다. |
| S12 | P0 | Footprint 매칭 | UNVERIFIED | TXU0101DCKR의 SOT-363 6핀·실장 면을 대조했다. 전 품번의 랜드패턴·극성에 대한 독립 제조도면 확인은 남는다. |
| S13 | P0 | 역전류 / 역급전 | UNVERIFIED | U107 공통 드레인 MOSFET 쌍과 별도의 FT 상시 전원 분기를 확인했다. 역접·무전원 서비스 케이블·한 슬롯 분리 조건의 역류는 미측정이다. |
| S14 | P1 | 전원회로 안정성 | UNVERIFIED | 5 V·3.36 V 피드백 분압과 R136 전류 검출 연결을 확인했다. 부하 스텝의 과도응답과 보상 여유는 미측정이다. |
| S15 | P1 | 통신 인터페이스 | UNVERIFIED | 두 슬롯의 독립 SPI 배선과 J203 CAN H/L를 확인했다. 24 MHz 수집, 두 슬롯 교대 및 CAN FIFO 오버런은 실물 시험이 필요하다. |
| S16 | P1 | 외부 보호회로 | UNVERIFIED | J106 입력 TVS와 J203 세 CAN 쌍의 ESD 경로를 추적했다. 하네스 퓨즈와 차량 펄스 조건, 클램프 잔류전압은 미확정이다. |
| S17 | P1 | 미사용 핀 처리 | PASS | J201.14~18 NC, U107 RTN 패드 및 U101 EXTVCC가 개방이다. TI는 각각 RTN 부유와 내부 LDO 사용 시 EXTVCC 부유를 허용한다. |
| S18 | P1 | Signal Termination | UNVERIFIED | HS2 내부 종단은 두 스위치를 함께 닫을 때 공칭 123.4 Ω이다. 전원을 끄고 설정하며 실제 버스 양 끝의 종단 중복을 점검해야 한다. |
| S19 | P1 | Analog Signal Chain | UNVERIFIED | VBAT 분압 100 kΩ+100 kΩ/10 kΩ은 공칭 1/21이다. ADC 획득 시간·누설·전원 차단 시 실제 오차는 미검증이다. |
| S20 | P1 | Noise Filtering | UNVERIFIED | 입력 TVS, 전원 디커플링, 아날로그 레일 필터를 확인했다. 공급 임피던스와 차량 노이즈에 대한 주파수 응답은 미측정이다. |
| S21 | P1 | Thermal Design | UNVERIFIED | RT-6080 밀폐 상태에서 레귤레이터·TVS·종단부 최고 온도 측정값이 없다. |
| S22 | P1 | Worst-case Analysis | UNVERIFIED | FB 분압·공칭 감시 임계값 계산이 있다. 부품 공차·온도·입력 전압과 양 슬롯 피크가 동시에 걸리는 코너는 미검증이다. |
| S23 | P1 | IC 간 동작 호환성 | UNVERIFIED | C6 SPI2 하나가 슬롯별 네 선을 교대로 구동하고 MISO는 분리되어 있다. 양 슬롯 동시 ROM 진입·슬롯 교대·NSS 타이밍 실증이 남는다. |
| S24 | P0 | Fail-safe | UNVERIFIED | 리셋·저전압은 U211/U212를 거쳐 래치를 해제한다. 정상 전압에서 MCU 또는 C6 통신이 멈출 때 이미 허용된 OE가 기한 내 해제되는지는 별도 검증이 필요하다. |
| S25 | P2 | Debug / Programming | UNVERIFIED | J202 SWD, TP202/203 USART3, J201 SPI ROM의 접점을 확인했다. 두 슬롯에서 실제 최초 기록·읽기 검증·리셋 중 접속이 남는다. |
| S26 | P2 | Test Point | UNVERIFIED | 서비스 패드·헤더로 전원·리셋·UART에 접근할 수 있다. 케이스와 두 모듈 조립 상태에서 SPI 수신단에 저용량 프로브를 댈 수 있는지 미확인이다. |
| S27 | P2 | Tuning / Rework | PASS | SCK의 소스 직렬 R151/R152, CAN 종단 SW202와 기본 개방 JP201~203이 있다. 기본 상태로 송신 차단 시험을 시작할 수 있다. |
| S28 | P2 | BOM 최적화 | UNVERIFIED | TXU0101DCKR 품번과 기존 수량을 유지했다. 전 BOM의 최신 수급과 대체품 동등성은 별도 발주 검토 항목이다. |
| S29 | P3 | 회로도 가독성 | PASS | 현용 드라이버 시트·프로젝트 라이브러리와 서비스 문서의 TXU 입력 핀 표기를 맞췄다. 이전 통합 보드는 문서 첫머리에서 구분했다. |

### 부품 배치

| ID | 우선순위 | 항목 | 판정 | 근거와 남은 조건 |
| --- | --- | --- | --- | --- |
| P01 | P0 | PCB Stack-up | UNVERIFIED | 두 보드는 4층이며 L2에 GND가 있다. 내층 신호·패드 개구와 제작사 확정 유전체·동박 단면까지 검증되지 않았다. |
| P02 | P0 | Decoupling Capacitor | UNVERIFIED | U201 VDD.23/.35/.48과 100 nF까지 동박 길이를 측정했다. C206 GND 리턴 및 U101 입력 루프에는 추가 검토가 필요하다. |
| P03 | P0 | DC/DC Power Stage | UNVERIFIED | U101.7–C133.1이 4.93 mm다. C133 접지 비아를 추가했지만 VIN–PGND 입력 루프의 과도 성능은 미측정이다. |
| P04 | P0 | Crystal / Oscillator | UNVERIFIED | HSE·LSE의 MCU–수정 네 경로를 추적했다. C202 접지 비아를 가깝게 추가했고 최종 부하·발진 여유는 미측정이다. |
| P05 | P0 | 부품 방향 및 극성 | UNVERIFIED | R242와 세 TX 버퍼의 면·패드 번호를 확인했다. 제조사 실장 라이브러리의 모든 Pin 1·극성 변환을 조립도와 대조해야 한다. |
| P06 | P0 | 기구적 정합성 | UNVERIFIED | 보드 외곽·홀·메자닌·J203 위치를 유지했다. 이동한 R242의 양 슬롯 공칭 대향 간격은 확인했고 공차 시편 체결은 남는다. |
| P07 | P1 | Functional Partitioning | UNVERIFIED | C6 외장 안테나·전원단·슬롯 CAN 블록을 확인했다. 스위칭 주파수 및 RF 송신 시 ADC·수정에 결합되는 노이즈는 미측정이다. |
| P08 | P1 | ESD / TVS 배치 | UNVERIFIED | J203에서 D201~D203까지 동박을 확인하고 D203 GND 귀환을 단축했다. 완성품 ESD 파형과 내성은 미측정이다. |
| P09 | P1 | Termination 배치 | UNVERIFIED | Base의 SCK 소스~직렬저항까지 A 1.64 mm, B 5.29 mm다. 22 Ω의 적정값은 수신단 오버슈트와 재교차로 판정한다. |
| P10 | P1 | Feedback 부품 배치 | UNVERIFIED | U101 ISP/ISN·출력 분압의 취출점을 확인했다. FB·보상망과 SW 노드 간 동적 결합은 미확인이다. |
| P11 | P1 | Analog 부품 배치 | UNVERIFIED | U201.20 VREF+ 및 .21 VDDA는 같은 필터 레일이다. 허용 리플·ADC 정착 오차의 목표와 실측이 필요하다. |
| P12 | P1 | RF / Antenna | UNVERIFIED | U104는 외장 안테나형 MINI-1U다. 케이스 내 동축 체결·굽힘과 완성품 RF 성능은 미검증이다. |
| P13 | P1 | Thermal Placement | UNVERIFIED | 전원부와 양면 실장에 대한 최고 온도·열 분포 측정이 없다. |
| P14 | P1 | Sensor Placement | N/A | 검토 대상 두 PCB에는 배치 축·진동 전달 특성을 검증할 관성 센서가 없다. |
| P15 | P2 | 조립성 | UNVERIFIED | R242의 같은 면 코트야드와 A/B 대향 부품을 검사했다. 0201 리워크·패드 내 비아 충전·실제 납땜 조건은 제조사 확인 대상이다. |
| P16 | P2 | 디버깅 접근성 | UNVERIFIED | J202와 TP202/203의 면 및 공칭 레일 여유는 확인했다. 체결 후 프로브·ST-LINK 케이블 접근은 미검증이다. |
| P17 | P3 | 배치 밀도 최적화 | PASS | R242를 기존 외곽 안에서 옮겼고 배치 검사와 두 기판 대향 투영 검사를 통과했다. |

### 배선·구리면

| ID | 우선순위 | 항목 | 판정 | 근거와 남은 조건 |
| --- | --- | --- | --- | --- |
| R01 | P0 | GND Plane | UNVERIFIED | GND 패드는 보드별 단일 전기적 그룹이다. L2 내층 배선이 만드는 국부 협착은 고주파 면 연속성과 별도로 평가해야 한다. |
| R02 | P0 | Signal Return Path | FAIL | Base A MISO와 공통 Add-on SCK·MISO에서 인접 GND 존을 벗어나는 구간이 남는다. 국부 보강 결과와 아래 파형 판정 조건을 참조한다. |
| R03 | P0 | Decoupling Loop | UNVERIFIED | C133·C202 리턴을 보강했다. C206 접지 비아까지 3.03 mm여서 MCU 전원핀의 실제 리플과 접지 루프 확인이 필요하다. |
| R04 | P0 | Switching Hot Loop | UNVERIFIED | 입력 커패시터의 새 GND 비아와 VIN 트랙을 확인했다. U101 VIN–PGND 루프 링잉·방사·부하 스텝은 미측정이다. |
| R05 | P0 | Power Trace | UNVERIFIED | VIN_OR·VIN_PROT와 3.3/5 V 레일에서 0.125 mm 국부 구간이 있다. 분기 전류·면 병렬 경로를 포함한 부하별 정격은 미확정이다. |
| R06 | P0 | Power / GND Via | UNVERIFIED | 주요 전원 비아의 최소 드릴은 0.20 mm다. 개별 전류, 도금 두께와 병렬 비아의 전류 분배는 미확정이다. |
| R07 | P0 | Clearance / Isolation | UNVERIFIED | 설정된 간격·기판 모서리 규칙의 DRC는 통과했다. 차량 펄스 전압·오염·코팅 조건에 대한 절연 설계 승인은 남는다. |
| R08 | P0 | Clock Routing | UNVERIFIED | STM32 HSE/LSE의 실동박 경로를 확인했다. 클럭 기동, 부하 용량 및 인접 신호 결합은 아직 검증되지 않았다. |
| R09 | P1 | Switching Node | UNVERIFIED | U101·L101 SW1/SW2의 넷을 확인했다. SW 노드 링잉과 민감 신호에 대한 결합을 측정해야 한다. |
| R10 | P1 | Controlled Impedance | UNVERIFIED | USB는 기존 공칭 단면 모델에서 90.09 Ω이다. 실제 적층 공차와 TDR 쿠폰 결과가 없다. |
| R11 | P1 | Differential Pair | UNVERIFIED | USB 두 선은 각각 7.110 mm, J203–U215 HS2 H/L은 각각 12.697 mm다. 커넥터·비아 포함 차동 임피던스는 미측정이다. |
| R12 | P1 | Length Matching | PASS | 위 USB 및 HS2 패드 간 동박 길이 차는 표시 정밀도에서 0.000 mm다. SPI 타이밍은 SCK 편도와 MISO 귀로 기준으로 따로 평가했다. |
| R13 | P1 | Crosstalk | UNVERIFIED | SCK/MISO 인접층 접지 공백을 계측했다. 전체 평행 구간의 결합과 동시 스위칭 잡음은 미측정이다. |
| R14 | P1 | Layer Transition | UNVERIFIED | Base SPI 층 전환부 및 A MISO 국부 기준면에 접지 비아를 추가했다. Add-on 고속 경로에는 연속 기준면 검토가 남는다. |
| R15 | P1 | Analog Routing | UNVERIFIED | VBAT_ADC와 VDDA_REF 경로를 확인했다. ADC 샘플 시점의 스위칭 노이즈·누설 오차는 미측정이다. |
| R16 | P1 | Feedback Routing | UNVERIFIED | Base U101 출력 및 U102 분압망은 연결되어 있다. 실제 FB 접점의 스위칭 리플과 부하 조정률은 미측정이다. |
| R17 | P1 | Kelvin Connection | UNVERIFIED | U101.12/.13에서 R136 양단까지 동박 경로는 각각 4.45/2.03 mm다. 패드 전류 분포를 포함한 검출 오차는 미측정이다. |
| R18 | P1 | ESD Discharge Path | UNVERIFIED | D103.2·D202.3에는 패드 중심 위치에 GND 비아가 있다. D203.3의 최근접 비아를 0.56 mm로 줄였고 방전 과도 시험이 남는다. |
| R19 | P1 | Thermal Via | UNVERIFIED | U106 WSON 열패드는 GND에, U107 RTN은 TI 지침대로 부유한다. 제조사 비아 충전·캡과 조립 후 열 성능은 미확정이다. |
| R20 | P1 | Copper Bottleneck | UNVERIFIED | A MISO 국부 GND 형상은 3.3 V 공급 경로를 보존하도록 줄였다. 전류가 큰 전체 레일에 대한 협착·최악 전압강하는 미검증이다. |
| R21 | P2 | Stub / Via 최소화 | UNVERIFIED | 불필요한 FT 풀업 분기를 재배치했다. Add-on MOSI 48.89 mm·비아 5개의 우회는 남는다. |
| R22 | P2 | Ground Stitching | PASS | Base의 SPI 전환부·MISO 기준면, Add-on의 FT 보호 및 수정 부근에 GND 비아를 보강하고 최종 동박에서 접속을 확인했다. |
| R23 | P2 | Copper Pour | UNVERIFIED | 최종 DRC의 고립 동박 위반은 0건이다. 고주파에서 좁은 구리면이 충분히 낮은 임피던스를 갖는지는 미확인이다. |
| R24 | P2 | DFM | UNVERIFIED | Gerber·PTH·NPTH·마스크·페이스트를 출력했다. 최소 선폭·미세 드릴·패드 내 비아의 조립 공정 승인은 남는다. |
| R25 | P3 | Routing 최적화 | UNVERIFIED | FT 입력 분기와 A MISO 귀환을 개선했다. 공통 Add-on MOSI 우회는 재배선 또는 실측 판정 대상이다. |

### 제조·검증

| ID | 우선순위 | 항목 | 판정 | 근거와 남은 조건 |
| --- | --- | --- | --- | --- |
| M01 | P0 | ERC | UNVERIFIED | ERC 오류 0건, 기존 심볼 라이브러리 차이 경고는 Base 3건·Add-on 16건이다. 오류로 이어질 수 있는 심볼 차이를 일괄 면제하지 않았다. |
| M02 | P0 | DRC | PASS | 구리면 재충전 후 보드별 DRC 위반과 미연결이 모두 0건이다. 프로젝트 특정 DRC 제외 항목도 0건이다. |
| M03 | P0 | Netlist Consistency | PASS | 수정한 심볼로 넷리스트를 다시 내보냈고 두 보드 모두 KiCad 회로도–PCB 패리티 위반 0건이다. |
| M04 | P0 | Library Verification | UNVERIFIED | TXU0101DCKR의 핀 1~6과 PCB 동박을 원제조사 표로 독립 검증했다. 다른 모든 부품의 제조사 패키지 마킹·라이브러리 완전 대조는 남는다. |
| M05 | P0 | Reference Design | UNVERIFIED | TXU0101, 감독기, 송수신기와 주 전원 IC 자료를 대조했다. 전체 적용 에라타 및 자동차 전원·EMC 검증은 남는다. |
| M06 | P0 | BOM Verification | UNVERIFIED | 기본 세트 수량은 133+105×2=343개다. TXU·R242 품번과 수량은 유지했고 전 BOM 정격·대체품의 독립 검증은 남는다. |
| M07 | P0 | 3D / Mechanical | UNVERIFIED | R242의 새 대향 간격과 현재 외곽·홀 위치를 검토했다. 양 슬롯·하네스·동축을 포함한 실물 체결은 미검증이다. |
| M08 | P0 | Gerber / Drill Review | PASS | 4층 Gerber·도금/비도금 드릴·양면 마스크/페이스트·외곽을 출력하고 IPC-D-356과 동박을 대조했다. 양면 렌더 결과도 확인했다. |
| M09 | P0 | Assembly Review | UNVERIFIED | J101/J104를 자동실장 좌표에서 제외하고 실장 Ref·XY·면을 대조했다. 조립사 부품별 회전 오프셋과 Pin 1 최종 승인은 남는다. |
| M10 | P1 | Bring-up Plan | UNVERIFIED | 아래 벤치 시험 순서와 중단 조건을 기록했다. 실물 전류·온도·클럭·통신·송신 차단 시험 기록은 아직 없다. |

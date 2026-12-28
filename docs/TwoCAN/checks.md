# TwoCAN Rev C 설계 검증

이 문서는 KiCad 10.0.6으로 확인한 시제품 설계 기록이다. 물리 시료에 대한 시험 성적서나 제조 승인서는 아니다.

## 기구 조건

[HexCAN에서 RT-6080을 적용하기 직전의 인수인계 기록](https://github.com/digitie/hexcan/blob/1ddf9d8/docs/design-handoff.md)에서 Fischer AKG 41 16 50과 48 × 32.9 mm PCB 본체를 확인했다. [Fischer 카탈로그 도면](https://www.lafotelektronik.com/wp-content/uploads/2025/03/cases.pdf#page=55)과 비교할 때 길이 50 mm 프로파일에 본체 길이 48 mm를 쓰면 길이 방향 공칭 여유의 합은 2 mm이다. 보드 중심을 맞추는 경우 앞뒤 각 1 mm다. 보드 두께는 1.6 mm이다.

- 단일 PCB라 이전 Add-on용 후면 포켓·슬롯과 전원부 돌출 형상은 사용하지 않았다. [배치 검사](../../hardware/verification/TwoCAN/placement.json)는 양쪽 긴 변에서 2.1 mm의 실장 금지 영역을 가정했다. 외곽과 패드 간격 규칙은 0.5 mm다. 금속 레일과 동박의 전기적 이격, 캡·나사 공차 및 슬라이드 삽입 여유는 별도로 확인한다.
- PCB 상면을 내려다보고 좌상단을 원점, 아래쪽을 +Y로 잡으면 J101 상면 중심선 Y=20.60 mm, J203 하면 중심선 Y=15.80 mm다. 개구 높이와 폭은 실제 플러그, 압착선, 삽입·분리 동작을 반영해 결정한다. 반대쪽에서 본 패널은 좌우가 뒤집힌다.
- 레일 금지 영역과 부품 외곽을 사용한 평면 배치 검사에서 오류·경고 0건이다. J101·U201·U202·U215·SW201·Y202 등의 모델은 설치된 KiCad 표준 3D 라이브러리에서 일부 빠져 있다. 케이스 조립 3D 간섭과 실물 체결은 미검증이다. 패널 가공 도면은 확정하지 않았다.

## 회로 결정

- [STM32G473CE 데이터시트](https://www.st.com/resource/en/datasheet/stm32g473ce.pdf)의 UFQFPN48 핀과 다중화 표를 기준으로 FDCAN1·2와 USART2를 할당했다. GND는 노출 패드 49를 통해 연결한다. VDDA와 VREF+에는 R203을 거쳐 3.3 V를 공급한다. VDD 3곳의 100 nF 패드 중심까지 직선거리는 1.29~1.34 mm다. 전원별 필수 커패시터의 실효 용량을 확인한다.
- [TCAN1044A-Q1 계열](https://www.ti.com/lit/ds/symlink/tcan1044a-q1.pdf)의 VIO 지원 AV형을 사용한다. VCC는 5 V, VIO는 3.3 V이며 각각 100 nF를 배치했다. CAN 보호소자와 J203 대응 핀은 투영 거리 1.85~2.03 mm다. R261·R262는 기존에 종단된 차량 버스에 부하를 더하지 않도록 기본 미실장이다.
- [TLIN2029A-Q1 회로 예](https://www.ti.com/lit/ds/symlink/tlin2029a-q1.pdf) 기준으로 LIN RXD 오픈 드레인에 외부 풀업을 두고 VSUP는 역극성 보호 뒤의 VIN_PROT에서 공급한다. [PESD1LIN](https://assets.nexperia.com/documents/data-sheet/PESD1LIN.pdf)은 1번을 GND, 2번을 LIN으로 연결했다. 지휘 노드의 명목 버스 용량은 690 pF, 응답 노드는 220 pF다. TVS·배선·하네스의 용량을 더한 파형을 확인한다. 1 kΩ에는 16 V가 모두 걸린다고 가정하면 0.256 W가 발생하므로 0.5 W 제품의 고온 경감 곡선을 확인한다.
- [LMR36510](https://www.ti.com/lit/ds/symlink/lmr36510.pdf) 표 8-1의 400 kHz, 5 V 예를 따라 22 µH, 100 kΩ / 24.9 kΩ, 출력 22 µF 두 개를 사용한다. 인덕터는 [SRN6045TA-220M](https://www.digikey.com/en/products/detail/bourns-inc/SRN6045TA-220M/6155109)이다. [TPS62162DSGR](https://www.ti.com/lit/ds/symlink/tps62162.pdf)는 고정 3.3 V형이다. FB를 AGND에 연결하고 VOS를 출력 커패시터 쪽으로 뺐다. L102는 74438335022다. [출력 필터와 재기동 검토](power.md)를 참조한다.
- 3.3 V에서 무선 500 mA와 나머지 100 mA를 가정하고 5 V → 3.3 V 변환 효율 85%로 계산하면 약 466 mA가 필요하다. CAN 쪽 200 mA를 더한 5 V 부하 예산은 약 666 mA다. 두 벅의 명목 정격은 각 1 A다. 실제 부하와 밀폐 상태 열 여유는 미검증이다. LIN VSUP는 VIN_PROT를 사용한다.
- [송신 차단 회로와 시험 절차](interlock.md), [추출 넷리스트 검사](../../hardware/verification/TwoCAN/interlock.txt)를 참조한다.

## PCB와 제조 데이터

| 검사 | 결과 |
|---|---|
| [ERC](../../hardware/verification/TwoCAN/erc.txt) | 오류 0, 경고 0 |
| [DRC](../../hardware/verification/TwoCAN/drc.json) | 구리면 재충전 후 위반 0, 미연결 0, 회로도 불일치 0 |
| [제조 동박과 IPC-D-356 대조](../../hardware/verification/TwoCAN/cam.txt) | 패드·비아 605개 일치, 단락·단선·동박 누락·드릴 누락 0 |
| 기본 실장 | TP 포함 108자리, 지휘 노드 실장 100개. 좌표와 회전·면을 대조했다. |
| 적층 | F.Cu 35 µm / L2 GND 15.2 µm / L3 3.3 V 및 국부 GND 15.2 µm / B.Cu 35 µm |
| 비아 | 관통 비아 193개 중 드릴이 패드와 교차하는 비아 38개. MCU 신호 패드도 포함한다. 충전·평탄화·동도금 캡 조건을 제조사와 확인한다. |

[배선별 측정값과 PCB 해시](../../hardware/verification/TwoCAN/routes.json)는 넷별 동박 중심선 합, 선폭, 비아 수, 인접 GND 투영을 기록한다. 종단 저항 분기와 패드 진입부를 포함하는 넷 전체 길이이므로 H/L 주 경로의 정합이나 전파 지연과는 구분한다.

- HSE 입력·출력의 동박 길이는 2.00 / 3.64 mm, LSE는 4.78 / 3.88 mm다. 모두 상면에 있고 비아와 L2 GND 공백은 0이다.
- SPI는 CS 1.10 mm, SCK 1.05 + 1.59 mm, MISO 2.56 mm, MOSI 3.22 mm다. 각 경로에 관통 비아 1개가 있다. 비아 수직 길이와 저항 본체는 합산하지 않았다. 해당 신호의 비아 반경 0.372 mm를 제외한 외층 배선 중심선의 인접 GND 공백은 모두 0 mm다. L3 국부 GND와 L2를 접지 비아로 연결했다.
- CAN H/L 외부 배선은 0.20~0.21 mm다. 선택 종단 분기까지 위와 같은 방식으로 측정한 GND 공백은 H/L 각각 0.001 mm 미만, LIN은 0 mm다. MCU 쪽의 HS1_TX_MCU는 하면 7.99 mm, HS2_TX_MCU는 하면 1.50 mm가 L3의 GND 밖에 있다. 3.3 V 면과 바이패스를 통한 귀환 경로, 최대 속도에서의 링잉과 누화를 시험한다. 이 측정으로 임피던스·타이밍은 보장되지 않는다.
- 전체 GND와 3.3 V는 각각 한 연결 그룹이다. 입력 J101 → D101은 0.60 mm 주 경로와 0.46 / 0.55 mm 병렬 구간, VIN_PROT는 0.26~0.70 mm다. BPLUS_IN 및 벅 입력 전환부에 비아를 병렬로 보강했다. 5 V는 0.26~0.70 mm, 3.3 V는 L3 면과 0.15~0.70 mm로 풀업과 센스 배선을 포함한다. 과도 입력·무선 피크 조건에서 전압 강하와 발열을 확인한다.

## 시제품 시험 순서

1. 전류 제한 전원에서 버스 미연결로 9 / 12 / 16 V를 인가한다. 5 V 전원은 4.75~5.25 V, 3.3 V 전원은 3.135~3.465 V를 목표로 한다. 리플·기동·전원 저하·온도와 입력 전류를 기록한다. 저온 크랭킹 중 동작 유지는 가정하지 않았다.
2. SWD로 부팅과 리셋 중 STB High, LIN EN Low, 양 CAN 및 LIN의 비의도 우성 출력이 없는지 확인한다. 전원 순서, 리셋 반복, 통신 오류 및 MCU 정지 시나리오도 시험한다. 두 MCU의 정지와 허가 해제를 각각 주입하고 TX_OE, 세 PHY의 TXD를 관측한다.
3. 분리된 시험 버스에서 CAN 한 채널씩, 두 채널 동시에, LIN 지휘·응답 각각을 시험한다. CAN은 500 kbit/s부터 시작해 목표 FD 데이터 속도까지 올리고 LIN은 19.2 kbit/s에서 헤더·응답·체크섬·슬립 및 웨이크 파형을 확인한다. 각 조건에서 10만 프레임 동안 의도하지 않은 송신, CRC 오류, 버스 오프가 없는 것을 초기 목표로 한다.
4. 입력 퓨즈 선정, 역극성·로드덤프·ESD·EMC, CAN/LIN 선로 고장, 주차 대기전류, 고온 밀폐, 실물 기구 체결을 별도 검증한다. 해당 검증을 마치기 전에는 차량 장착이나 양산을 승인하지 않는다.

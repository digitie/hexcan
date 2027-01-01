# TwoCAN Rev D 송신 인터록

세 트랜시버는 **공통 허가**를 사용한다. STM32가 버스 제어와 프레임 송수신을 맡고 ESP32-C6가 SPI 호스트와 송신 허가를 맡는다. 하드웨어 회로는 두 칩 밖에 있다. 펌웨어, 실물 시험 및 차량 안전 검증은 포함하지 않았다.

## 차단 경로

| 입력 또는 상태 | 하드웨어 동작 |
|---|---|
| U103 저전압 검출 또는 5 V·3.3 V 중 어느 한 PG가 Low, SW201 누름, 외부 NRST Low | MCU_NRST가 Low로 내려가고 U402가 U401의 두 타이머를 클리어한다. 정상 로직 전압 범위에서 TX_OE는 Low다. |
| ESP_GRANT가 Low 또는 고임피던스 | R405가 기본 Low를 설정하며, U403이 타이머 만료를 기다리지 않고 허가를 내린다. |
| STM_HB 또는 ESP_HB 상승 에지가 멎음 | 해당 타이머가 만료되면 공통 허가가 내려간다. 마지막 에지 직후에는 허가가 남을 수 있다. |
| STM_ALIVE, ESP_ALIVE, ESP_GRANT 모두 High | U403 출력이 High가 되어 세 TXD 버퍼가 열린다. STB와 LIN EN은 별도 제어한다. |

[74HC123PW](https://assets.nexperia.com/documents/data-sheet/74HC_HCT123.pdf) U401은 양쪽 A 입력이 GND다. 1B와 2B에 각각 STM32 PB1, C6 IO14의 상승 에지가 들어온다. U402 [슈미트 버퍼](https://www.ti.com/lit/ds/symlink/sn74lvc1g17.pdf)가 NRST를 정형한다. 두 RD 입력이 Low면 두 Q가 Low다. RD가 상승할 때 B가 이미 High여도 타이머가 시작될 수 있다. R403·R404로 기본 Low를 설정하고, 재기동 후에도 새 통신 검사가 끝나기 전에는 펄스와 허가를 내지 않는다.

R401·R402는 220 kΩ, C401·C402는 각 CEXT와 REXT/CEXT 사이 470 nF다. 데이터시트의 대표식은 tW = K × R × C다. 5 V의 K=0.45, 2 V의 K=0.55를 대입한 예는 46.5 ms와 56.9 ms다. **3.3 V에서의 최소·최대 보증값은 없다.** 온도, 공급 전압, X7R 실효 용량과 부품 편차에 따라 달라진다. 마감 시간 요구는 실측 뒤 정한다.

U403 [3입력 AND](https://www.ti.com/lit/ds/symlink/sn74lvc1g11.pdf)가 세 조건을 결합한다. R406은 TX_OE를 Low로 유지한다. U404~406 [TXU0101](https://www.ti.com/lit/ds/symlink/txu0101.pdf)은 양 전원을 3.3 V에 묶은 3상태 버퍼다. 비활성화 시 각 PHY TXD는 10 kΩ 풀업으로 열성 상태를 유지한다. RXD는 STM32로 직결된다.

| 버스 | MCU → 버퍼 A | 버퍼 BY → PHY TXD | PHY 풀업 |
|---|---|---|---|
| CAN 1 | U201.34 → U404.3 | U404.4 → U202.1 | R240 |
| CAN 2 | U201.44 → U405.3 | U405.4 → U215.1 | R241 |
| LIN | U201.10 → U406.3 | U406.4 → U301.4 | R303 |

## 펌웨어 구현 조건

1. [ESP32-C6-MINI-1U](https://www.espressif.com/sites/default/files/documentation/esp32-c6-mini-1_mini-1u_datasheet_en.pdf)의 EN은 U105에서 3.3 V 정상 복귀 뒤 대표 19.4 ms 지연한 후 해제된다. R110 10 kΩ과 C112 1 nF는 풀업과 입력 필터다. IO8·9는 10 kΩ 풀업이다. UART 다운로드는 IO8을 High로 두고 IO9를 Low로 만든 뒤 EN을 Low → High로 전환한다. 무선 동작 전에 외장 안테나를 연결한다.
2. IO18 허가와 양쪽 생존 출력을 Low로 시작한다. CAN STB는 High, LIN EN은 Low로 둔다. [STM32G474CE](https://www.st.com/resource/en/datasheet/stm32g474ce.pdf) SPI1은 PA4~7 AF5 슬레이브, ESP SPI2는 GPIO 매트릭스 호스트다. PB0은 오픈드레인 IRQ_N이다. CS_N과 IRQ_N에는 풀업이 있다. 초기 시험은 1 MHz부터 시작하고 24 MHz는 검증 목표로 둔다.
3. 두 MCU가 기동 세션, 순번, CRC와 응답 유효 시간을 확인한다. 기본 시험안은 5 ms 이내마다 새 유효 교환을 확인한 경우에만 양측이 짧은 생존 펄스를 한 번씩 내는 것이다. 자동 반복 PWM·DMA와 무조건 실행되는 타이머 ISR은 사용하지 않는다.
4. TXD를 열성으로 설정한 뒤 필터·속도·역할을 확인하고 두 타이머를 시작한다. 통신이 정상이고 송신 정책이 허용된 경우에만 IO18을 올린다. 수신 전용 CAN은 컨트롤러를 모니터 모드에 둔다. 차단된 상태에서 ACK를 기대하지 않는다.
5. 통신 이상·세션 변경 시 허가를 즉시 내리고 펄스를 중지한다. 송신 큐 폐기 후 새 세션과 명시적 재허가를 요구한다. 한 MCU가 멈추면 다른 쪽은 상대의 이전 펄스나 허가를 유효한 재기동 승인으로 간주하지 않는다.

## 고장 주입과 판정

- 차에서 분리한 시험 지그에서 5 V, 3.3 V, NRST, EN, 두 HB, IO18, TX_OE 및 세 PHY TXD를 관측한다. 전원 순서 변경, 느린 램프, 순간 저전압, SWD 정지, ESP 다운로드 모드와 개별 재부팅을 시험한다. 정상 전압 구간에서 허가 전 의도하지 않은 우성 출력이 없어야 한다.
- 한쪽 생존 핀을 Low와 High에 각각 고정하고 다른 쪽과 허가는 유지한다. 마지막 유효 에지부터 TX_OE가 떨어질 때까지 측정한다. 온도·전압별 최단 시간이 정상 갱신 지터를 충분히 넘고 최장 시간이 시스템 차단 요구를 만족하는지 확인한다. 요구와 부품 편차 검증 전에는 안전 차단 시간을 확정하지 않는다.
- 각 MCU TX를 Low로 유지한 채 허가를 해제한다. 세 PHY의 TXD가 모두 열성으로 복귀하는지, 정상 펄스만으로 허가를 재개하지 않는지 확인한다. 프레임 도중 차단하면 오류 프레임이 발생할 수 있다.
- U103·U105의 순차 해제와 개별 디버그 리셋을 시험한다. 한쪽만 재기동해도 새 세션 전에는 TX_OE가 열리면 안 된다. 전원과 버스 고장 시험은 [시제품 시험 순서](checks.md)와 함께 수행한다. 인터록은 프레임 내용을 검사하지 않는다. 계속 발생하는 잘못된 펄스, 게이트 고착, PHY 내부 고장 또는 버스 단락까지 차단할 수 없다. 전압이 논리 IC 보증 범위 밖일 때의 동작도 실측해야 한다.

KiCad 10과 Python 3 환경에서 `python hardware/verification/TwoCAN/check_interlock.py`로 [넷리스트 검사](../../hardware/verification/TwoCAN/interlock.txt)를 재현할 수 있다. 첫 인자로 kicad-cli 경로를 지정할 수 있다. 정적 연결 검사로 시간 동작을 판단할 수 없다.

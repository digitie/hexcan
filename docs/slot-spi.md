# C6–STM32 슬롯 SPI 설계 검토

## 속도와 사용 조건

ESP32-C6의 범용 SPI2가 호스트이고 동일한 Add-on 두 장의 STM32G473CEU6이 각각 SPI1 타깃이다. C6는 한 번에 한 슬롯을 선택한다. 두 슬롯을 번갈아 읽는 시간과 패킷 헤더는 처리량 예산에 포함한다. HS1과 HS2의 TCAN1044AVDRBRQ1은 CAN FD를 지원한다. FT의 TJA1055는 별도 저속 채널이다. CAN FD 중재·비트 타이밍·ACK는 STM32 FDCAN이 담당한다. SPI는 수신 프레임을 C6로 옮기고 송신 요청을 STM32에 전달한다. [TI HS 트랜시버](https://www.ti.com/product/TCAN1044A-Q1/part-details/TCAN1044AVDRBRQ1) · [NXP FT 트랜시버](https://www.nxp.com/products/TJA1055)

| 모드 | 설계 판단 |
| --- | --- |
| STM32 시스템 ROM | ST AN2606 표 118의 SPI1 전이중, 8비트 MSB first, Mode 0, 하드웨어 NSS, 최대 8 MHz. 실제 플래싱 프로토콜은 AN4286을 따른다. |
| 앱에서 양방향 전송 | 3.3 V, STM32 전압 스케일 Range 1, GPIO 출력 속도 Very High에서 슬레이브 송신·전이중 특성의 상한은 41 MHz다. 24 MHz를 우선 평가한다. 40 MHz는 상위 시험점이며 두 속도 모두 실물 검증 전이다. |
| C6 핀 선택 | C6의 SPI2 전용 핀은 SCK GPIO6, MOSI GPIO7, MISO GPIO2, CS0 GPIO16이다. 현재 GPIO2는 전원 유지, GPIO16은 서비스 UART0 TX다. Espressif는 40 MHz 이하에서 GPIO matrix와 IO_MUX의 동작을 동등하게 설명한다. |
| 시간 여유 | 기본 반 주기 샘플링에서 STM32의 최대 MISO 유효 지연 12 ns를 빼면 24 MHz는 8.83 ns, 40 MHz는 0.50 ns, 26.67 MHz는 6.75 ns, 20 MHz는 13 ns가 남는다. 여기서 C6 입력 셋업, SCK 편도와 MISO 귀로의 전파 지연, 지터·듀티 편차를 더 빼야 한다. 첫 비트는 NSS 설정 시간(최소 4 × STM32 주변클럭 주기)과 MISO 출력 활성 지연(최대 34 ns)을 별도로 만족시킨다. |
| 대역폭 | 24 MHz 원시 전송량은 방향당 3 MB/s이고, 64바이트 데이터와 메타데이터 16바이트 조건에서는 공백을 빼기 전 2.4 MB/s다. 40 MHz의 원시 전송량은 방향당 5 MB/s다. 예시로 64바이트 데이터에 메타데이터 16바이트를 붙이면 4 MB/s이며 CS 공백·DMA 대기·슬롯 교대는 추가 손실이다. 짧은 프레임 위주의 부하와 동시 버스트도 시험해야 한다. |

[ST STM32G473 전기 특성 표 84](https://www.st.com/resource/en/datasheet/stm32g473ce.pdf) · [ST ROM 인터페이스 표 118](https://www.st.com/resource/en/application_note/an2606-introduction-to-system-memory-boot-mode-stmicroelectronics.pdf) · [ST ROM SPI 프로토콜](https://www.st.com/resource/en/application_note/an4286-spi-protocol-used-in-the-stm32-bootloader-stmicroelectronics.pdf) · [Espressif SPI Master Driver](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-reference/peripherals/spi_master.html)

## 회로도·PCB에 반영한 핀맵

| J201 | 신호 | Base A / B, C6 GPIO | STM32G473CEU6 |
| ---: | --- | --- | --- |
| 5, 6 | GND | 공통 접지 | 공통 접지 |
| 7 | SCK | 7 / 21 | PA5 · 13번 · SPI1_SCK |
| 8 | MISO | 6 / 20 | PA6 · 14번 · SPI1_MISO |
| 9 | MOSI | 19 / 23 | PA7 · 15번 · SPI1_MOSI |
| 10 | NSS | 18 / 22 | PA4 · 12번 · SPI1_NSS |
| 11 | NRST | U111 P0 / P1 → U105 | PG10/NRST · 7번 |
| 13 | BOOT0 | U111 P2 / P3 → Q110/Q111 | PB8 · 46번 |
| 14 | IRQ_N | GPIO3 / GPIO14 직결 | PC4 · 16번 · 오픈드레인 |
| 15–18 | NC | 배선 없음 | 배선 없음 |

STM32 SPI1의 대체기능은 AF5다. PA4~PA7에 있던 HS1_STB, HS2_STB, FT_STB_CTL, FT_ERR_N은 각각 PA0, PA1, PB10, PB7로 옮기는 구성이다. SPI2도 ROM에서 지원하지만 PB14의 MISO 인출 공간이 작아 SPI1을 선택했다. 래치의 비동기 클리어와 CAN 송신 허용 하드웨어 경로는 MCU 입력과 별도로 유지한다. Base J105와 Add-on TP202·TP203은 각각 C6 디버그 UART와 STM32 ROM USART3 서비스에 사용한다.

핀 7·8은 커넥터의 5·6번 접지 바로 옆에 두고, SCK·MISO·MOSI·NSS는 슬롯별 점대점 배선으로 구성한다. STM32 ROM은 SPI 초기화 중 MISO를 High로 구동할 수 있다. 슬롯별 MISO를 물리적으로 분리하면 두 장이 ROM에 진입해도 출력끼리 충돌하지 않는다. 한 SPI 호스트를 교대할 때는 DMA 완료 후 두 NSS를 High로 유지하고 핀을 전환한다. 클럭 속도와 별도로 소프트웨어가 슬롯을 전환하는 시간도 측정한다.

## 4층 PCB 배선 결과

SCK는 C6 쪽에 직렬저항 실장 자리를 두고 초기값을 22 Ω으로 잡는다. 종단값은 C6 구동 강도, 실제 적층·커넥터와 부하에 따라 파형으로 결정한다. SCK와 MISO의 실제 동박 경로, 층 전환, 바로 인접한 기준면의 분할·개구를 확인한다. 층을 바꾸면 귀환 전류가 옮겨갈 GND 경로도 확보한다. 길이를 맞추려고 미앤더를 추가하면 MISO 왕복 시간은 더 늘어난다.

측정한 길이는 배선 중심선의 합이다. 접지면이 비는 길이는 배선 중심선을 바로 위·아래층의 채워진 GND 존에 투영해 구했다. 비아 배럴과 커넥터 내부의 길이는 제외했다. 이 검사는 귀환 경로의 취약 구간을 찾기 위한 것으로, 실제 전파 지연과 임피던스는 적층과 커넥터 특성에 따라 달라진다.

| 구간 | 배선 길이 | 비아 | 인접 GND 존 밖의 길이 |
| --- | ---: | ---: | ---: |
| Base A SCK, C6 → 직렬저항 → 슬롯 7번 | 1.64 + 27.46 mm | 1 + 4 | 0.83 + 4.20 mm |
| Base A MISO, 슬롯 8번 → C6 | 24.18 mm | 4 | 5.98 mm |
| Base B SCK, C6 → 직렬저항 → 슬롯 7번 | 5.29 + 10.89 mm | 2 + 2 | 2.75 + 2.14 mm |
| Base B MISO, 슬롯 8번 → C6 | 18.79 mm | 2 | 1.54 mm |
| 공통 Add-on SCK | 20.88 mm | 2 | 8.68 mm |
| 공통 Add-on MISO | 20.08 mm | 2 | 5.86 mm |
| 공통 Add-on MOSI | 21.21 mm | 3 | 11.68 mm |
| 공통 Add-on NSS | 36.67 mm | 4 | 31.27 mm |

Add-on MOSI를 48.89 mm·비아 5개에서 21.21 mm·3개로 줄였다. SCK·MISO의 인접 접지면 공백은 각각 8.68 mm, 5.86 mm다. NSS에는 31.27 mm가 남아 있어 R02는 미해결이다. [현재 PCB 동박 측정](../hardware/verification/slot-irq-expander.json)

Base·Add-on의 DRC 위반·미연결·회로도 불일치·ERC 오류는 모두 0건이다. 기존 ERC 경고는 각각 3건과 16건이다. Gerber·드릴에서 Base 1,011개와 Add-on 678개 패드·비아를 IPC-D-356과 대조해 단선·단락·누락 0건을 확인했다. [슬롯 부팅 및 IRQ 동작](slot-boot.md)

Add-on NSS 아래 L3에는 GND 비아 두 개로 연결한 11.04 mm²의 접지면을 두었다. Base USB D+/D−는 각각 7.110 mm, Add-on J203–U215 HS2 H/L은 각각 12.697 mm로 재확인했다.

## 운용 클럭 결정

SCK 편도와 MISO 귀로의 보드 배선 합은 A 94.24 mm, B 75.93 mm다. 전파 지연을 6 ps/mm로 가정하면 각각 0.57 ns와 0.46 ns다. 40 MHz에서 반 주기와 STM32의 최대 MISO 출력 지연 차이는 0.50 ns이므로 이 조건에서 두 슬롯 모두 타이밍 여유가 부족하다. 이 추정에는 커넥터·비아 지연, C6 입력 셋업과 지터가 빠져 있다. 실물에서 C6 수신 샘플 시점과 듀티를 조정할 때는 MISO 셋업과 홀드를 모두 측정한다. [Espressif SPI 샘플링 및 클럭 설정](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-reference/peripherals/spi_master.html)

실물 검증은 각 슬롯 하나만 장착한 경우와 두 장을 모두 장착한 경우에 수행한다. ROM은 8 MHz 이하에서 식별·쓰기·읽기 검증을 하고, 앱은 10 → 20 → 24 → 26.67 → 40 MHz에서 SCK 듀티·링잉, STM32 핀에서의 MOSI 셋업, C6 핀에서의 MISO 셋업·홀드를 측정한다. DMA 블록 CRC·시퀀스 누락, FDCAN FIFO 오버런, 슬롯별 최대 서비스 지연을 기록한다. 공급전압과 온도 범위에서 여유가 확인된 최고 단계가 운용 클럭이다. 각 단계에서 C6가 실제로 생성한 SCK 주파수도 기록한다. 실물 최고 속도는 미측정이다.

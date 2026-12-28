# Controller–Add-on 슬롯 SPI

> **제작 승인 보류** · [4층 SPI 배선, 비아 충전 지시 및 RT-6080 레일 가공 사양](preflight-rt6080.md)

Base의 ESP32-C6 SPI2가 호스트다. 두 Add-on의 STM32G473CE는 각각 SPI1 타깃이다. 3.3 V 전이중, Mode 0, 8비트 MSB first를 공통으로 사용한다. C6는 슬롯별 네 신호를 SPI2에 연결하고 NSS를 하나씩 선택한다. 두 MISO는 PCB에서 연결되어 있지 않다.

## 회로와 핀

| 신호 | Base 슬롯 A · J102 | Base 슬롯 B · J103 | Add-on J201 → STM32G473 |
| --- | --- | --- | --- |
| SCK | 7번 / GPIO7, R151 22 Ω | 7번 / GPIO21, R152 22 Ω | 7번 → PA5, AF5 |
| MISO | 8번 / GPIO6 | 8번 / GPIO20 | 8번 ← PA6, AF5 |
| MOSI | 9번 / GPIO19 | 9번 / GPIO23 | 9번 → PA7, AF5 |
| NSS | 10번 / GPIO18 | 10번 / GPIO22 | 10번 → PA4, AF5 · R256 10 kΩ 풀업 |
| NRST | 11번 / U111 P0 → U105 | 11번 / U111 P1 → U105 | 11번 → PG10/NRST |
| BOOT0 | 13번 / U111 P2 → Q110 | 13번 / U111 P3 → Q111 | 13번 → PB8 · R202 47 kΩ 풀다운 |
| IRQ_N | 14번 / GPIO3 입력 | 14번 / GPIO14 입력 | 14번 ← PC4 오픈드레인 |

Base GPIO8(SCL)·GPIO15(SDA)는 약 100 kHz의 오픈드레인 I²C로 U111(PCA9538ABSHP, 7비트 주소 `0x70`)에 연결된다. 두 핀의 외부 풀업은 각 4.7 kΩ이다. U111의 RESET은 C6와 공통 ESP_EN이다. GPIO3·14는 슬롯별 IRQ 입력이며 R155·R156의 10 kΩ 외부 풀업을 쓴다. U111의 INT는 미연결이다.

두 NSS를 High로 두고 U111 출력 래치에 `0x0C`를 먼저 기록한다. 반전과 방향을 0으로 설정한 뒤 레지스터와 포트 값을 확인한다. P0/P1은 0일 때 NRST를 유지한다. P2/P3은 0일 때 PMOS가 BOOT0를 High로 올린다. 정상 시작은 선택 슬롯의 NRST만 해제한다. ROM 진입은 대상 NRST를 유지한 상태에서 BOOT0를 바꾼다. 포트 쓰기는 직렬화하며, 쓰기 전후에 읽어 상대 슬롯 값을 보존한다. Controller는 부팅 검증 앱과 같은 오픈드레인 I²C 구현을 사용한다. I²C 전송이 실패하거나 읽기값이 다르면 현재 부팅 세션에서 두 슬롯 서비스를 차단하고 SCL을 더 클록하지 않는다. 복구 절차로 Base EN 공통 리셋을 사용한다. `UNCONFIRMED`는 물리 리셋 상태를 확인할 수 없다는 뜻이다. C6 CPU만 재시작하면 U111 출력이 유지될 수 있으므로 첫 I²C 명령 이전의 송신 차단 시점은 실물 확인이 필요하다. [NXP PCA9538A](https://www.nxp.com/docs/en/data-sheet/PCA9538A.pdf) · [ESP32-C6 스트랩 조건](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32c6/schematic-checklist.html)

Controller의 OTA 보드 ID는 `hexcan-base-c6-h4-spi-irq`다. GPIO3·14를 리셋 출력으로 쓰던 펌웨어는 이 PCB의 공장 이미지, OTA 파티션 및 롤백 후보에서 제외한다.

Add-on의 HS1_STB·HS2_STB는 PA0·PA1, FT_STB_CTL은 PB10, FT_ERR_N은 PB7이다. GPIO16·17은 P4 Low에서 J105 서비스 UART0, High에서 [센서 I²C](base-sensors.md)에 사용한다. J104 네이티브 USB는 별도 콘솔 설정에서 사용한다. Add-on J202의 SWD·BOOT0와 TP202/TP203 USART3는 직접 서비스 접점이다.

KiCad 10.0.6에서 [Base](../hardware/HexCAN/Gateway_Base/Gateway_Base.kicad_sch)와 [공통 Add-on](../hardware/HexCAN/Gateway_Addon/Gateway_Addon.kicad_sch)을 XML netlist로 다시 내보내 U111, U104, J102·J103·J201, U201의 연결을 대조했다. 현재 [PCB와 제조 파일 해시](../hardware/verification/fabrication-package.json)를 함께 확인한다.

## 클럭

| 동작 | 요청 | 현재 ESP32-C6의 실제 SCK |
| --- | --- | --- |
| STM 내장 ROM 설치 | 8 MHz | 8 MHz, PLL 80 MHz ÷ 10, AN4286 바이트 간 최소 15 µs |
| 앱 운용 | 24 MHz | 20 MHz, PLL 80 MHz ÷ 4. 24 MHz 이하에서 가능한 가장 높은 지원 설정 |

ESP32-C6 SPI2는 PLL 80 MHz, XTAL 40 MHz, RC_FAST를 선택하고 정수로 분주한다. PLL ÷ 3은 약 26.67 MHz여서 24 MHz를 넘는다. 초기화 시 ESP-IDF가 계산한 실제 값을 대조한다. 20 MHz에서 원시 링크는 방향당 2.5 MB/s이며, 슬롯 교대, NSS 간격, 빈 응답 조회, 앱과 CAN 큐 처리 비용을 빼야 한다. [ESP32-C6 TRM SPI2 클럭](https://documentation.espressif.com/esp32-c6_technical_reference_manual_en.pdf#page=348) · [ESP-IDF SPI Master](https://docs.espressif.com/projects/esp-idf/en/release-v6.1/esp32c6/api-reference/peripherals/spi_master.html) · [ST AN4286](https://www.st.com/resource/en/application_note/an4286-how-to-use-spi-protocol-in-bootloader-on-stm32-mcus-stmicroelectronics.pdf)

## 정상 앱 트랜잭션

NSS가 한 번 내려가는 동안 양방향 각각 520바이트를 교환한다. 헤더는 `HXS1` 4바이트, 16비트 LE 길이, 같은 길이의 비트 반전값이다. 데이터는 최대 512바이트짜리 CANView COBS 패킷 한 개와 0 패딩이다. 길이 0은 빈 블록이다. STM은 96 MHz APB2와 양방향 SPI DMA로 다음 전송을 준비한다. CAN 커널은 기존 16 MHz HSE를 사용한다. 현재 요청의 답은 뒤이은 빈 SPI 교환에서 수신한다. C6는 같은 슬롯의 NSS High 재선택 간격을 1 ms 이상 둔다. 기존 CANView CRC와 요청 번호·상관번호·게이트웨이 세대가 일치한 답만 적용한다. 프레임·모드·버전 조회와 포트별 송신 인터록은 상위 프로토콜을 따른다. [블록 코덱](../firmware/components/hexcan_slot/include/hexcan_spi_mailbox.h) · [CAN 명령·슬롯 감지](stm32-can-spi.md) · [SPI ROM OTA](stm32-spi-ota.md)

STM은 완성된 응답을 SPI DMA에 장착한 뒤 PC4를 Low로 내린다. NSS가 올라가거나 전송이 오류로 끝나면 IRQ를 해제한다. C6는 활성 슬롯 중 앱 응답을 기다리는 슬롯만 하강 에지 인터럽트를 켠다. GPIO ISR은 SPI 작업자에게 알리고, 실제 SPI 전송과 패킷 검증은 작업자에서 수행한다. 작업자는 인터럽트를 켠 직후 레벨을 읽어 이미 Low인 응답도 확인한다. IRQ가 1 ms NSS 재선택 간격보다 일찍 와도 간격이 끝난 뒤에 읽는다. IRQ가 오지 않거나 GPIO 등록에 실패하면 요청 또는 직전 응답 조회에서 3 ms 뒤에 다시 조회한다. 연속 IRQ 알림은 두 번마다 한 RTOS 틱을 양보한다.

작업자는 두 슬롯의 다음 교환 시각과 응답·연결 기한 중 가장 이른 시각까지 대기한다. 슬롯별 요청 주기 10 ms, 일반 응답 제한 50 ms, 연결 유효 시간 100 ms, STM 송신 임대 300 ms를 유지한다. 정비로 두 슬롯이 멈춰 있어도 최대 20 ms마다 정비 해제와 정지 요청을 확인하고 워치독을 갱신한다. 대기 시간의 분해능은 1 ms RTOS 틱이다. 신규 CAN 수신은 기존 10 ms 요청으로 가져오며 STM ROM은 8 MHz SPI 폴링을 사용한다.

실물에서는 A/B 단독과 두 장 동시 상태에서 BOOT0·NRST·IRQ·NSS, ROM 8 MHz 바이트 간격, 운용 20 MHz SCK와 MISO 셋업·홀드, DMA 블록 무결성, CAN 한 슬롯 업데이트 중 다른 슬롯의 유지 및 부하 손실을 확인한다. 24 MHz는 요구 상한으로 관리한다.

## 유휴 절전 및 주차 전원

STM32는 읽기 전용으로 동작하며 RX FIFO와 대기 중인 CAN TX가 비어 있고 SPI DMA가 다음 교환을 준비한 경우에 Cortex-M4의 Sleep(`WFI`)에 들어간다. SPI 완료 EXTI, FDCAN 세 채널의 FIFO0 신규 수신 또는 1 ms SysTick이 CPU를 깨운다. CAN 수신 IRQ는 Sleep 진입 구간에만 활성화한다. 인터럽트 마스크 상태에서 기존 수신 플래그를 지운 뒤 FIFO 레벨을 다시 검사하므로 진입 직전 프레임도 메인 루프에서 처리한다. CAN 데이터·오류 플래그 처리, 임대 만료 및 워치독 갱신은 메인 루프가 맡는다. 앱 명령의 분할 수신, DMA에 아직 올리지 않은 SPI 응답, NSS 활성 또는 RW 포트가 있을 때는 메인 루프를 이어서 실행한다.

Sleep 중에도 SPI1·DMA1·DMAMUX1, FDCAN, TIM2와 SysTick이 계속 동작하며 PHY 상태와 12 V 전원 경로가 유지된다. STM이 NSS가 Low인 상태로 깨어나면 직전 유휴 확인 시점을 사용해 5 ms 정지 검출 기한을 보수적으로 계산한다. STM의 300 ms 송신 임대와 IWDG용 독립 시간원도 계속 진행한다. [STM32G4 RM0440 전원·클럭](https://www.st.com/resource/en/reference_manual/rm0440-stm32g4-series-advanced-armbased-32bit-mcus-stmicroelectronics.pdf#page=238) · [Arm PRIMASK와 WFI](https://support.arm.com/documentation/ka001284/1-0/?lang=en)

상시 로직 전원이 있는 Base의 주차 프로필은 두 슬롯 IRQ의 Low 레벨, 각 STM32의 HS RXD 하강 에지 및 PB12 복귀를 GPIO2 전원 유지와 연결한다. ESP-NOW는 `WIFI_PS_NONE`으로 수신한다. 5 V 복구와 송신 차단이 확인된 슬롯은 RO에서 시작한다. [주차 펌웨어 및 검증 조건](parked-power.md#펌웨어-동작)

| 벤치 조건 | 확인할 항목 |
| --- | --- |
| 같은 보드·전압·RF 설정에서 구형과 새 펌웨어, 슬롯 없음·1장·2장 | USB 전원을 분리하고 12 V 입력 및 가능하면 3.3 V 전류의 평균과 피크를 비교한다. CAN 유휴·부하 중 값을 각각 기록한다. |
| IRQ 정상·단선·Low 고정, 두 슬롯 동시 요청, 한 슬롯 ROM OTA | IRQ–NSS 시간, 1 ms 최소 간격, 3 ms 폴백, 응답 제한, 다른 슬롯 연속 동작을 확인한다. |
| HS Classic 1 Mbit/s 짧은 프레임 버스트, HS FD BRS, FT, A/B 동시 RX | 읽기 전용에서 ACK·오류 송신이 없는지 확인하고 독립 분석기의 수신 수와 슬롯의 FIFO 손실 수를 비교한다. 서로 다른 프레임 부하에서 절전 이전보다 FIFO 손실이 늘지 않아야 한다. |
| RW·바이패스, 의도적인 링크 끊김·워치독 리셋 | 승인된 송신과 로컬 바이패스를 확인한 뒤 임대 만료·리셋 시 TX 차단과 읽기 전용 복귀를 측정한다. |
| 추후 주차 정책의 B+ 유지, IGN Off/On, FT 활동 | 12 V 대기 전류, 전원 레일과 IRQ 상태, 의도치 않은 차량 기상, 첫 유효 CAN·ESP-NOW 수신 시간을 기록한다. |

호스트 시험은 IRQ가 이미 Low인 응답, 폴백·두 슬롯 기한·정비 대기, SPI 미처리 데이터와 Sleep 진입 전후 CAN 수신을 모사한다. 실제 12 V 절감량, 기상 지연, 장시간 CAN 부하 손실은 실물 측정 항목이다.

## 4층 PCB 배선 결과

L2는 GND 중심, L3는 전원 및 국부 GND로 구성한다. 두 내층에도 신호가 있어 기준면 공백이 남아 있다. SCK 초기 직렬저항은 22 Ω이다. C6 구동 강도와 수신단 파형에 따라 조절한다. [신호별 길이와 기준면 검사](preflight-rt6080.md)를 참조한다.

### NSS 타이밍과 배선 길이

NSS는 한 블록 내내 Low를 유지한다. SCK와 등길이로 맞추기보다 U201의 PA4에서 첫·마지막 SCK 에지에 대한 여유와 블록 중 재전환 유무를 확인한다. [STM32G473CE 데이터시트의 SPI 타이밍](https://www.st.com/resource/en/datasheet/stm32g473ce.pdf#page=167)에 따른 슬레이브 최소 셋업은 PCLK 4주기, 홀드는 2주기다. PCLK2 96 MHz 앱 기준 각각 41.67 ns, 20.83 ns다. 24 MHz의 한 주기는 41.67 ns이므로 딱 한 주기의 셋업에는 여유가 없다. 실제 핀에서 이 최솟값보다 충분히 길게 유지한다. ROM은 클럭과 프로토콜이 달라 따로 확인한다.

Add-on NSS의 R256 분기 1.253 mm를 뺀 J201–U201 경로는 5.342 mm다. Base까지 합산하면 A 슬롯은 NSS 35.52 mm, SCK 33.16 mm이고 B 슬롯은 NSS 18.27 mm, SCK 18.88 mm다. SCK는 직렬저항 양쪽 배선을 포함했다. 6 ps/mm를 가정하면 배선 길이 차이만으로 NSS는 SCK보다 A에서 약 0.014 ns 늦게, B에서 약 0.004 ns 먼저 도달한다. 커넥터·비아·드라이버와 부하 차이는 제외했다. 두 슬롯을 장착해 링잉이나 누화로 NSS가 수신 임계값을 재통과하지 않는지 측정한다.

## 운용 클럭 결정

SCK 편도와 MISO 귀로의 보드 배선 합은 A 60.56 mm, B 41.51 mm다. 전파 지연을 6 ps/mm로 가정하면 각각 0.36 ns와 0.25 ns다. 40 MHz에서 반 주기와 STM32의 최대 MISO 출력 지연 차이는 0.50 ns다. 배선 지연을 빼면 A에 0.14 ns, B에 0.25 ns만 남으므로 40 MHz 동작을 보장하지 않는다. 이 추정에는 커넥터·비아 지연, C6 입력 셋업과 지터가 빠져 있다. 실물에서 C6 수신 샘플 시점과 듀티를 조정할 때는 MISO 셋업과 홀드를 모두 측정한다. [Espressif SPI 샘플링 및 클럭 설정](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-reference/peripherals/spi_master.html)

실물 검증은 각 슬롯 하나만 장착한 경우와 두 장을 모두 장착한 경우에 수행한다. ROM은 8 MHz 이하에서 식별·쓰기·읽기 검증을 하고, 앱은 10 → 20 → 24 → 26.67 → 40 MHz에서 SCK 듀티·링잉, STM32 핀에서의 MOSI 셋업, C6 핀에서의 MISO 셋업·홀드를 측정한다. DMA 블록 CRC·시퀀스 누락, FDCAN FIFO 오버런, 슬롯별 최대 서비스 지연을 기록한다. 공급전압과 온도 범위에서 여유가 확인된 최고 단계가 운용 클럭이다. 각 단계에서 C6가 실제로 생성한 SCK 주파수도 기록한다. 실물 최고 속도는 미측정이다.

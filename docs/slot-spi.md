# Controller–Add-on 슬롯 SPI

Base의 ESP32-C6 SPI2가 호스트다. 두 Add-on의 STM32G473CE는 각각 SPI1 타깃이다. 3.3 V 전이중, Mode 0, 8비트 MSB first를 공통으로 사용한다. C6는 슬롯별 네 신호를 SPI2에 연결하고 NSS를 하나씩 선택한다. 두 MISO는 PCB에서 연결되어 있지 않다.

## 회로와 핀

| 신호 | Base 슬롯 A · J102 | Base 슬롯 B · J103 | Add-on J201 → STM32G473 |
| --- | --- | --- | --- |
| SCK | 7번 / GPIO7, R151 22 Ω | 7번 / GPIO21, R152 22 Ω | 7번 → PA5, AF5 |
| MISO | 8번 / GPIO6 | 8번 / GPIO20 | 8번 ← PA6, AF5 |
| MOSI | 9번 / GPIO19 | 9번 / GPIO23 | 9번 → PA7, AF5 |
| NSS | 10번 / GPIO18 | 10번 / GPIO22 | 10번 → PA4, AF5 · R256 10 kΩ 풀업 |
| NRST | 11번 / GPIO3, U105 | 11번 / GPIO14, U105 | 11번 → PG10/NRST |
| BOOT0 | 13번 / GPIO8 → Q110 | 13번 / GPIO15 → Q111 | 13번 → PB8 · R202 47 kΩ 풀다운 |

GPIO8·GPIO15는 PMOS 게이트의 Active-Low 요청이다. Low일 때 해당 PB8이 High로 올라간다. 요청 해제는 C6 오픈드레인을 Hi-Z로 두고, Base R117·R150이 PMOS를 끄며 Add-on R202가 PB8을 Low로 당긴다. 초기화에서 두 NRST를 먼저 유지하고 BOOT0 요청 해제와 NSS High를 설정한 후 활성 슬롯만 리셋에서 해제한다. GPIO8·15의 C6 스트랩 샘플 시점과 전원 상승 중 실제 레벨은 실물에서 확인한다.

SPI 패키지는 이 핀맵의 제작 리비전에 적용한다. 이전 UART 핀맵과 배포 식별자를 구분한다.

Add-on의 HS1_STB·HS2_STB는 PA0·PA1, FT_STB_CTL은 PB10, FT_ERR_N은 PB7이다. J105의 GPIO16·17은 서비스 UART0으로 계속 쓸 수 있다. J104 네이티브 USB는 별도 콘솔 설정에서 사용한다. Add-on J202의 SWD·BOOT0와 TP202/TP203 USART3는 직접 서비스 접점이다.

KiCad 10.0.6으로 2026-12-11 하드웨어 작업 사본의 Base·공통 Add-on 회로에서 netlist를 다시 내보내 확인했다. 두 보드의 오류 등급 DRC·미연결·회로도 대비 불일치·ERC는 각각 0건이다. Base XML SHA-256은 `b03fb76d3fa7ec0fce40e53a78b1ff2b458d3d5e8d029b8bdb4e2faacce37edc`, Add-on은 `12814f16acad430163ea98a03b9ac1591f7806920a77cb87808bed8c898ee0e9`다.

## 클럭

| 동작 | 요청 | 현재 ESP32-C6의 실제 SCK |
| --- | --- | --- |
| STM 내장 ROM 설치 | 8 MHz | 8 MHz, PLL 80 MHz ÷ 10, AN4286 바이트 간 최소 15 µs |
| 앱 운용 | 24 MHz | 20 MHz, PLL 80 MHz ÷ 4. 24 MHz 이하에서 가능한 가장 높은 지원 설정 |

ESP32-C6 SPI2는 PLL 80 MHz, XTAL 40 MHz, RC_FAST를 선택하고 정수로 분주한다. PLL ÷ 3은 약 26.67 MHz여서 24 MHz를 넘는다. 초기화 시 ESP-IDF가 계산한 실제 값을 대조한다. 20 MHz에서 원시 링크는 방향당 2.5 MB/s이며, 슬롯 교대, NSS 간격, 빈 응답 조회, 앱과 CAN 큐 처리 비용을 빼야 한다. [ESP32-C6 TRM SPI2 클럭](https://documentation.espressif.com/esp32-c6_technical_reference_manual_en.pdf#page=348) · [ESP-IDF SPI Master](https://docs.espressif.com/projects/esp-idf/en/release-v6.1/esp32c6/api-reference/peripherals/spi_master.html) · [ST AN4286](https://www.st.com/resource/en/application_note/an4286-how-to-use-spi-protocol-in-bootloader-on-stm32-mcus-stmicroelectronics.pdf)

## 정상 앱 트랜잭션

NSS가 한 번 내려가는 동안 양방향 각각 520바이트를 교환한다. 헤더는 `HXS1` 4바이트, 16비트 LE 길이, 같은 길이의 비트 반전값이다. 데이터는 최대 512바이트짜리 CANView COBS 패킷 한 개와 0 패딩이다. 길이 0은 빈 블록이다. STM은 96 MHz APB2와 양방향 SPI DMA로 다음 전송을 준비한다. CAN 커널은 기존 16 MHz HSE를 사용한다. 현재 요청의 답은 뒤이은 빈 SPI 교환에서 수신한다. C6는 같은 슬롯의 NSS High 재선택 간격을 1 ms 이상 둔다. 기존 CANView CRC와 요청 번호·상관번호·게이트웨이 세대가 일치한 답만 적용한다. 프레임·모드·버전 조회와 포트별 송신 인터록은 상위 프로토콜을 따른다. [블록 코덱](../firmware/components/hexcan_slot/include/hexcan_spi_mailbox.h) · [CAN 명령·슬롯 감지](stm32-can-spi.md) · [SPI ROM OTA](stm32-spi-ota.md)

실물에서는 A/B 단독과 두 장 동시 상태에서 BOOT0·NRST·NSS, ROM 8 MHz 바이트 간격, 운용 20 MHz SCK와 MISO 셋업·홀드, DMA 블록 무결성, CAN 한 슬롯 업데이트 중 다른 슬롯의 유지 및 부하 손실을 확인한다. 24 MHz는 요구 상한으로 관리한다.

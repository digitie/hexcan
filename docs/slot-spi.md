# Controller–Add-on 슬롯 SPI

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

Base GPIO8(SCL)·GPIO15(SDA)는 100 kHz I²C로 U111(TCA9538PWR, 7비트 주소 `0x70`)에 연결된다. 두 핀의 외부 풀업은 각 4.7 kΩ이다. U111의 RESET은 C6와 공통 ESP_EN이다. GPIO3·14는 슬롯별 IRQ 입력이며 R155·R156의 10 kΩ 외부 풀업을 쓴다. U111의 INT는 미연결이다.

두 NSS를 High로 두고 U111 출력 래치에 `0x0C`를 먼저 기록한다. 반전과 방향을 0으로 설정한 뒤 레지스터와 포트 값을 확인한다. P0/P1은 0일 때 NRST를 유지한다. P2/P3은 0일 때 PMOS가 BOOT0를 High로 올린다. 정상 시작은 선택 슬롯의 NRST만 해제한다. ROM 진입은 대상 NRST를 유지한 상태에서 BOOT0를 바꾼다. 포트 쓰기는 직렬화하며, 쓰기 전후에 읽어 상대 슬롯 값을 보존한다. I²C 전송이 실패하거나 읽기값이 다르면 두 슬롯 서비스를 차단하고 안전 상태를 다시 요청한다. `UNCONFIRMED`는 물리 리셋 상태를 확인할 수 없다는 뜻이다. C6 CPU만 재시작하면 U111 출력이 유지될 수 있으므로 첫 I²C 명령 이전의 송신 차단 시점은 실물 확인이 필요하다. [TI TCA9538 레지스터](https://www.ti.com/lit/ds/symlink/tca9538.pdf#page=20) · [ESP32-C6 스트랩 조건](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32c6/schematic-checklist.html)

Controller의 OTA 보드 ID는 `hexcan-base-c6-h4-spi-irq`다. GPIO3·14를 리셋 출력으로 쓰던 펌웨어는 이 PCB의 공장 이미지, OTA 파티션 및 롤백 후보에서 제외한다.

Add-on의 HS1_STB·HS2_STB는 PA0·PA1, FT_STB_CTL은 PB10, FT_ERR_N은 PB7이다. J105의 GPIO16·17은 서비스 UART0으로 계속 쓸 수 있다. J104 네이티브 USB는 별도 콘솔 설정에서 사용한다. Add-on J202의 SWD·BOOT0와 TP202/TP203 USART3는 직접 서비스 접점이다.

KiCad 10.0.6에서 `F:/dev/hexcan`의 최신 회로를 다시 XML netlist로 내보내 U111, U104, J102·J103·J201, U201의 해당 연결을 대조했다. 대조한 Base·Add-on PCB SHA-256은 각각 `63ad6bca49ddc8eef33c8d28fe92e13f050c24ddb368387faadc780da630a3c0`, `3c5a2f1f5ac44845101e418fb0293955a0b32797f8666156337cc19b548a9ec0`다.

## 클럭

| 동작 | 요청 | 현재 ESP32-C6의 실제 SCK |
| --- | --- | --- |
| STM 내장 ROM 설치 | 8 MHz | 8 MHz, PLL 80 MHz ÷ 10, AN4286 바이트 간 최소 15 µs |
| 앱 운용 | 24 MHz | 20 MHz, PLL 80 MHz ÷ 4. 24 MHz 이하에서 가능한 가장 높은 지원 설정 |

ESP32-C6 SPI2는 PLL 80 MHz, XTAL 40 MHz, RC_FAST를 선택하고 정수로 분주한다. PLL ÷ 3은 약 26.67 MHz여서 24 MHz를 넘는다. 초기화 시 ESP-IDF가 계산한 실제 값을 대조한다. 20 MHz에서 원시 링크는 방향당 2.5 MB/s이며, 슬롯 교대, NSS 간격, 빈 응답 조회, 앱과 CAN 큐 처리 비용을 빼야 한다. [ESP32-C6 TRM SPI2 클럭](https://documentation.espressif.com/esp32-c6_technical_reference_manual_en.pdf#page=348) · [ESP-IDF SPI Master](https://docs.espressif.com/projects/esp-idf/en/release-v6.1/esp32c6/api-reference/peripherals/spi_master.html) · [ST AN4286](https://www.st.com/resource/en/application_note/an4286-how-to-use-spi-protocol-in-bootloader-on-stm32-mcus-stmicroelectronics.pdf)

## 정상 앱 트랜잭션

NSS가 한 번 내려가는 동안 양방향 각각 520바이트를 교환한다. 헤더는 `HXS1` 4바이트, 16비트 LE 길이, 같은 길이의 비트 반전값이다. 데이터는 최대 512바이트짜리 CANView COBS 패킷 한 개와 0 패딩이다. 길이 0은 빈 블록이다. STM은 96 MHz APB2와 양방향 SPI DMA로 다음 전송을 준비한다. CAN 커널은 기존 16 MHz HSE를 사용한다. 현재 요청의 답은 뒤이은 빈 SPI 교환에서 수신한다. C6는 같은 슬롯의 NSS High 재선택 간격을 1 ms 이상 둔다. 기존 CANView CRC와 요청 번호·상관번호·게이트웨이 세대가 일치한 답만 적용한다. 프레임·모드·버전 조회와 포트별 송신 인터록은 상위 프로토콜을 따른다. [블록 코덱](../firmware/components/hexcan_slot/include/hexcan_spi_mailbox.h) · [CAN 명령·슬롯 감지](stm32-can-spi.md) · [SPI ROM OTA](stm32-spi-ota.md)

STM은 완성된 응답을 SPI DMA에 장착한 뒤 PC4를 Low로 내린다. NSS가 올라가거나 전송이 오류로 끝나면 IRQ를 해제한다. C6는 활성 슬롯의 하강 에지만 등록한다. GPIO ISR은 슬롯 작업자를 깨우기만 하며, 연속 알림이 들어와도 다른 작업에 실행 시간을 양보한다. 작업자는 응답 대기 중 핀의 현재 레벨도 확인하고, IRQ가 오지 않으면 3 ms 뒤부터 폴링한다. 기존 응답 제한, 슬롯별 1 ms NSS 간격, CRC 및 요청 번호 검증을 함께 적용한다. IRQ는 이미 만들어진 SPI 응답의 준비 표시다. 신규 CAN 프레임 수신 자체는 기존 주기적 요청에서 처리한다. 구형 Add-on, IRQ 단선, STM 시스템 ROM도 폴링 경로를 사용한다.

실물에서는 A/B 단독과 두 장 동시 상태에서 BOOT0·NRST·IRQ·NSS, ROM 8 MHz 바이트 간격, 운용 20 MHz SCK와 MISO 셋업·홀드, DMA 블록 무결성, CAN 한 슬롯 업데이트 중 다른 슬롯의 유지 및 부하 손실을 확인한다. 24 MHz는 요구 상한으로 관리한다.

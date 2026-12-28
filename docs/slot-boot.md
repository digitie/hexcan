# 슬롯 리셋과 GPIO 확장 IC 부팅 검토

Base의 U111(NXP PCA9538ABSHP)이 두 STM32의 NRST 해제와 BOOT0 요청을 담당한다. A/B 인터럽트는 각각 C6의 GPIO3·GPIO14에 직결한다. **전원 인가와 Base EN 리셋에서는 두 슬롯 모두 리셋 상태로 시작한다. C6만 재시작하면 U111의 출력이 유지될 수 있다.** CPU 단독 리셋에서 소프트웨어가 다시 동작하기 전까지의 CAN 송신 차단 시간은 보장되지 않는다. [Base 회로도](../hardware/HexCAN/Gateway_Base/Base_RF.kicad_sch) · [송신 인터록 검토 S24](checklist-review.md)

| U111 | Base 연결 | POR 또는 EN 리셋 시 |
| --- | --- | --- |
| 15 A0, 16 A1, 6 VSS, 17 EP, 14 VDD | GND, GND, GND, GND, 3V3_SYS. C148 100 nF | 7비트 주소 0x70 |
| 1 RESET | C6 CHIP_PU와 같은 ESP_EN. SW101 또는 J105.5로 Low 가능 | 포트가 입력으로 돌아감 |
| 2 P0, 3 P1 | RST_A_RELEASE, RST_B_RELEASE → U105 → 각 슬롯 11번 | R119·R120 각 47 kΩ 풀다운이 U105를 통해 NRST를 Low로 유지 |
| 4 P2, 5 P3 | A_BOOT_REQ_N, B_BOOT_REQ_N → Q110·Q111 → 각 슬롯 13번 | R117·R150 각 10 kΩ 풀업으로 PMOS OFF. Add-on R202가 BOOT0를 Low로 유지 |
| 12 SCL, 13 SDA | C6 GPIO8, GPIO15. R153·R154 각 4.7 kΩ을 같은 3V3_SYS에 연결 | 버스 유휴 High. U111의 SCL은 입력 |
| 7 P4 | SENSOR_SEL → U112.1·5 | R157이 Low로 유지해 J105 선택. High에서 [센서 I²C](base-sensors.md) 선택 |
| 8–10 P5–P7, 11 INT | 미사용 | 초기화 후 P5–P7은 Low 출력 |

각 Add-on의 PC4(U201.16)는 J201.14로 나간다. Base J102.14는 GPIO3, J103.14는 GPIO14에 연결된다. R155·R156 각 10 kΩ 풀업으로 빈 슬롯과 리셋 중인 슬롯은 비활성 High다. STM32는 데이터 준비 상태에서 오픈드레인 Low를 유지한다. C6는 인터럽트를 활성화한 직후에도 핀을 읽어 이미 Low인 슬롯을 처리하고, FIFO 처리 후 다시 확인한다. U111의 초기화·복구 중에는 IRQ를 슬롯 리셋 해제나 CAN 송신 승인으로 사용하지 않는다. [슬롯 핀맵](slot-spi.md)

## 전원 인가와 재시작

1. EN 상승 시 GPIO8·GPIO15를 해제한 상태로 스트랩 유지 시간 3 ms를 보장한다. C6의 ROM 다운로드는 GPIO9 Low와 GPIO8 High가 필요하다. 기본 eFuse에서 JTAG는 USB Serial/JTAG를 사용한다. JTAG 선택 eFuse를 사용하는 제품에서는 GPIO15 Low 고장이 JTAG 경로까지 바꿀 수 있다. [Espressif 데이터시트 §3, 표 3-2·3-3·3-7](https://documentation.espressif.com/esp32-c6_datasheet_en.pdf) · [Espressif EN·전원 설계 지침](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32c6/schematic-checklist.html)
2. 두 NSS를 High로 유지하고, I²C를 오픈드레인 100 kHz로 초기화한다. Standard-mode 상승시간 한도 1 µs에 대해 4.7 kΩ의 계산상 허용 버스 용량은 약 251 pF다(30–70% 상승시간 = 0.8473 RC). SCL과 SDA는 Base 내부에만 있다. 실제 부하에서 상승시간과 Low 레벨을 측정한다. [TI I²C 풀업 계산 SLVA689](https://www.ti.com/lit/an/slva689/slva689.pdf)
3. U111 출력 래치(0x01)에 **0x0C**를 먼저 쓰고 읽어 확인한다. 반전 레지스터(0x02)를 0으로 초기화하고, 방향 레지스터(0x03)에 0x00을 써서 출력으로 바꾼다. 두 레지스터와 실제 포트(0x00)의 P0–P3을 읽어 확인한다. POR 직후의 출력 래치 0xFF를 그대로 출력으로 바꾸면 두 NRST가 먼저 풀린다. CPU 단독 재시작에서도 첫 쓰기가 두 리셋을 요청하도록 순서를 통일했다. [NXP PCA9538A](https://www.nxp.com/docs/en/data-sheet/PCA9538A.pdf) · [BSP 초기화 함수](../firmware/bsp/hexcan_base/slot_boot.c)
4. 정상 부팅은 BOOT0 Low와 STM32 리셋 최소 펄스 폭을 확보한 후 대상 슬롯의 P0 또는 P1만 High로 변경한다. ROM 부팅은 NRST Low에서 해당 P2 또는 P3만 Low로 바꿔 BOOT0가 안정된 후 NRST를 해제한다. 포트 전체를 쓸 때는 두 슬롯을 한 소유자가 직렬화해 상대 슬롯 및 P4 비트를 보존한다. P4 실핀 오류는 센서 전환에서 검사하며 슬롯 리셋을 막지 않는다. U111 포트 읽기는 J201의 NRST·BOOT0 전압을 직접 측정하지 않는다. [STM32 서비스 절차](stm32-programming.md)

## 고장 시 동작과 실물 합격 조건

기본형의 JP201–JP203은 래치 D 입력에 있으므로 점퍼를 열어도 이미 High인 Q가 즉시 Low로 바뀌지 않는다. U211·U212의 CT는 리셋 해제 지연을 정한다. 정상 전압에서의 하트비트 상실을 감시하지 않는다. A·B 송수신형은 두 장 모두 U208·U209·U210을 실장한다. 초기 전원·프로그래밍 검사 후 전원을 끄고 각 보드의 세 점퍼를 브리지한다. 재기동 시 여섯 포트의 RO 상태와 채널별 명시적 송신 승인을 확인한다. [송수신형 조립 및 시험](../hardware/fabrication/README.md)

송신 가능한 차량용 보드는 마지막 유효 슬롯 통신 이후의 최대 허용 차단 시간과 정상 통신의 최대 공백을 정해야 한다. 독립 감시 회로를 적용할 때는 링크와 STM32 실행이 모두 진행될 때만 감시기를 갱신하고, 타임아웃이 세 채널의 비동기 CLR을 강제하며, 복구 뒤 명시적 재승인 전까지 OE가 Low인지 확인한다. PCB에서 CLR은 PB12, 각 OE는 PB13·PB11·PB15와 직접 연결되어 있어 MCU 핀이 출력으로 잘못 설정된 경우의 전기적 경합도 설계 대상이다.

| 조건 | 기대 동작과 확인 방법 |
| --- | --- |
| 완전 방전 후 전원 인가, SW101 또는 J105.5 리셋 | 3V3_SYS, EN, J201.11·13을 동시 관측한다. 유효 전압 구간에서 승인 전까지 양쪽 NRST Low, BOOT0 Low를 확인한다. ROM 서비스 스트랩을 제거하고 시험한다. |
| CPU 소프트 리셋·WDT, 이전 슬롯이 앱 또는 ROM에서 실행 중 | EN이 유지되면 U111 출력은 이전 값일 수 있다. 첫 I²C 쓰기부터 두 NRST의 Low 도달까지 시간을 기록한다. 응답을 얻지 못하면 상태를 미확인으로 두고 SPI 서비스와 송신 승인을 중지한다. 이전에 허용된 송신의 독립 차단은 별도 S24 시험 대상이다. |
| NACK, 읽기값 불일치, 전송 중 리셋 | 쓰기의 적용 여부를 추정하지 않는다. 시간 제한을 두고 실패를 상위에 반환한다. 보드 상태를 모르면 SW101 또는 J105.5로 공통 EN 리셋 후 처음부터 확인한다. |
| SDA Low 또는 SCL Low 고착 | SCL High가 가능한 단순 SDA 고착은 최대 9클럭과 SDA 해제 후 STOP으로 복구할 수 있다. 직전 쓰기의 대상·위상이 불명확하면 추가 클럭이 쓰기를 완성할 수 있으므로 공통 EN 리셋을 우선한다. SCL이 Low이거나 SDA가 해제되지 않으면 버스 사용을 중지한다. 핀 단락은 리셋 후에도 남을 수 있다. [NXP UM10204 §3.1.16](https://www.nxp.com/docs/en/user-guide/UM10204.pdf) · [TI stuck-bus 앱노트 SCPA069](https://www.ti.com/lit/an/scpa069/scpa069.pdf) |
| 짧은 전압 강하·느린 램프·급속 재인가 | C6 브라운아웃과 U111 POR 임계값은 다르다. 3V3_SYS가 U111의 하강 POR 임계값 아래까지 떨어지지 않으면 포트 기본값을 가정할 수 없다. 전원 강하 깊이·지속시간을 바꾸며 EN과 두 NRST를 기록하고, 불명확한 상태에서는 외부 EN 리셋으로 복구한다. [NXP PCA9538A](https://www.nxp.com/docs/en/data-sheet/PCA9538A.pdf) |
| 한 장만 장착·두 IRQ 동시 Low·서비스 디버거 연결 | 전원을 끈 뒤 A만, B만, 양쪽 장착 순으로 검사한다. 각 IRQ의 독립 인식과 빈 슬롯의 High를 확인한다. J202 BOOT0 수동 스트랩은 소프트웨어보다 우선한다. 외부 디버거 독립 급전으로 꺼진 보드에 전류가 유입되는 조건은 별도 시험 대상이다. |

## Base 펌웨어와 검증 범위

Base 전용 ESP-IDF 앱이 GPIO18·22의 NSS를 비활성으로 두고, 3 ms를 더 기다린 뒤 GPIO8·15로 U111을 초기화한다. 부팅 검증 이미지에서는 정상 읽기 확인 후에도 두 슬롯의 리셋 요청을 유지한다. ESP-IDF v6.1.1의 기본 I²C 드라이버에는 오류 시 버스 복구 클럭을 발생시키는 경로가 있다. U111 부팅 접근은 오픈드레인 GPIO를 사용해 SCL High를 최대 1,000회(각 1 µs 지연) 확인한다. C6만 재시작해 GPIO 출력이 남았을 경우를 위해 SDA·SCL 입력을 먼저 활성화해 읽는다. 어느 한 선이라도 Low이면 I²C 출력 래치와 핀 모드를 그대로 유지하고, 전송 도중 실패하면 SCL을 그 상태로 둔 채 종료한다. Controller 운용 앱(`base-c6`)도 같은 부팅 및 I²C 코드를 사용한다. 정상 동작에서 선택 슬롯만 리셋 해제하며, 이후 I²C 읽기·쓰기 실패 시 현재 부팅 세션에서 슬롯 서비스를 차단하고 I²C 클록을 더 내지 않는다. 복구 절차는 Base EN 공통 리셋이다. CPU만 재시작되면 소프트웨어 오류 상태가 지워지며, SDA와 SCL이 모두 High일 때 안전 래치 초기화를 다시 시도한다. CPU가 선점되는 시간을 포함한 실시간 차단 상한은 측정 대상이다. [Base 펌웨어 빌드·플래시](../firmware/README.md) · [GPIO 전송 구현](../firmware/hexcan-base/platform/esp32c6/boot_i2c.c) · [Espressif v6.1.1 드라이버 소스](https://github.com/espressif/esp-idf/blob/v6.1.1/components/esp_driver_i2c/i2c_master.c)

ESP32-C6·4 MB용 이미지를 빌드했다. 호스트 시험은 출력 래치와 방향의 65,536개 조합, 레지스터·핀 읽기 불일치, 각 ACK에서의 NACK, 각 클럭에서의 SCL 고착, 반복 START 직전의 SDA 고착을 검증했다. GPIO 어댑터 시험에서도 초기 SDA·SCL 네 조합 중 유휴 High/High에서만 I²C 출력을 설정함을 확인했다. [초기 GPIO 시험](../firmware/tests/slot_boot/test_base_startup.c) [레지스터 시험](../firmware/tests/slot_boot/test_slot_boot.c) · [I²C 파형 모델 시험](../firmware/tests/slot_boot/test_boot_i2c.c)

실물에서는 두 슬롯의 J201.11(NRST)·13(BOOT0)과 U208.5(HS1), U209.5(HS2), U210.5(FT)의 송신 허용 신호를 관측한다. EN 리셋은 J105.5를 트리거로 쓴다. EN이 변하지 않는 CPU·워치독 리셋은 시험 지그의 리셋 표식 또는 마지막 정상 하트비트를 기준으로 기록하고, **첫 U111 쓰기까지의 시간**과 **각 송신 허용 신호가 Low가 되기까지의 시간**을 따로 남긴다. 이전 송신 허용 상태에서의 차단 시험에는 해당 초기 상태를 만드는 별도의 벤치 구성이 필요하다. 크랭킹 시험에서는 같은 파형에 3V3_SYS와 EN을 함께 기록한다. 실물 파형과 차단 시간은 미측정이다. U111의 동작 온도 정격은 −40~85 °C다. [NXP PCA9538A](https://www.nxp.com/docs/en/data-sheet/PCA9538A.pdf)

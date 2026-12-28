# 공통 Add-on의 STM32 플래시와 디버그

슬롯 A와 B의 U201은 모두 STM32G473CEU6(UFQFPN48)이다. 각 Add-on 앞면에서 STM32 내장 ROM의 USART3로 플래시를 쓰거나 ST-LINK의 2선 SWD로 디버그할 수 있다. 두 방법 모두 대상 슬롯의 전원과 GND가 필요하다.

Controller는 슬롯별 BOOT0·NRST로 ROM에 진입시킨 뒤 SPI1으로 플래싱할 수 있도록 배선했다. C6 플래셔 구현과 실물 검증은 남아 있다. [SPI 핀맵과 속도 조건](slot-spi.md)

## 서비스 헤더와 UART 패드

| Add-on 앞면 | 신호 | 연결 대상 |
| --- | --- | --- |
| TP202 · 실크 TX | PC10 · U201.39 · USART3_TX | 3.3 V USB–UART 어댑터의 RX |
| TP203 · 실크 RX | PC11 · U201.40 · USART3_RX | 어댑터의 TX |
| J202.1 | GND | 어댑터 또는 프로브의 GND |
| J202.2 | 3V3_SYS | SWD 프로브의 타깃 전압 감지(VTref), BOOT0 스트랩의 3.3 V |
| J202.3 | PA13 · U201.36 · SWDIO | 프로브의 SWDIO |
| J202.4 | PA14 · U201.37 · SWCLK | 프로브의 SWCLK |
| J202.5 | PG10/NRST · U201.7 | 프로브의 NRST |
| J202.6 | PB8/BOOT0 · U201.46 | ROM 진입 시 J202.2에 임시 연결 |

J202는 2.54 mm 피치의 2×3 수직 수헤더다. PCB 편집기 앞면에서 보이는 배열은 아래와 같다. 실크의 꺾인 선이 1번 모서리를 표시한다. ST-LINK는 신호별 점퍼선이나 이 배열에 맞춘 어댑터로 연결한다. TP203(RX)과 TP202(TX)는 J202 위쪽의 지름 1 mm 원형 패드이며 중심 간격은 2.54 mm다.

| J202 앞면 | 왼쪽 열 | 오른쪽 열 |
| --- | --- | --- |
| 위 | 6 · BOOT0 | 5 · NRST |
| 가운데 | 4 · SWCLK | 3 · SWDIO |
| 아래 | 2 · VTref | 1 · GND |

Base의 J105도 같은 2×3 수헤더다. 앞면에서 위쪽은 왼쪽부터 6(ESP_BOOT_N)·5(ESP_EN), 가운데는 4(UART0 RX)·3(UART0 TX), 아래쪽은 2(3.3 V)·1(GND)다. USB–UART 어댑터의 TX를 J105.4, RX를 J105.3, GND를 J105.1에 연결한다. 두 헤더는 외형이 같고 핀 기능이 다르다. [서비스 헤더의 기구 치수](mechanical/RT6080-fit.md)

## C6에서 슬롯의 BOOT0 제어

| 슬롯 | BOOT0 요청 · Low 활성 | NRST 해제 · High 활성 |
| --- | --- | --- |
| A | U111 P2 → Q110 → J102.13 | U111 P0 → U105 → J102.11 |
| B | U111 P3 → Q111 → J103.13 | U111 P1 → U105 → J103.11 |

두 Add-on에서 J201.13은 PB8/BOOT0(U201.46)와 J202.6으로 이어진다. 14번은 슬롯 전용 IRQ이고 15–18번은 NC다. U111이 POR 또는 EN 리셋으로 입력 상태가 되면 R117·R150이 PMOS를 끄고 R202가 BOOT0를 Low로 유지한다. CPU 단독 재시작 시에는 U111의 래치를 먼저 확인된 기본 상태로 되돌린다. [리셋 종류별 상태와 초기화 순서](slot-boot.md)

벤치에서 대상 슬롯의 NRST를 Low로 잡고 BOOT0 요청을 Low로 내린다. BOOT0가 High로 안정된 뒤 NRST를 해제하고 부트 샘플링이 끝날 때까지 요청을 유지한다. 해당 슬롯 SPI1의 ROM 동기 응답을 확인한 뒤 요청을 High로 놓는다. 앱으로 돌아갈 때는 BOOT0가 Low인 상태에서 슬롯을 다시 리셋한다. PB8은 펌웨어에서 입력으로 유지한다. 수동 J202.2–6 스트랩도 사용할 수 있고, 정상 앱 부팅 시에는 제거한다. 예전 J101 CAN 배선이 있는 Base와 새 Add-on을 혼용하면 13번의 용도가 맞지 않는다. [Base 구동 회로](../hardware/HexCAN/Gateway_Base/Base_Harness.kicad_sch)

## USART3로 플래시 쓰기

1. 벤치에서 대상 Add-on의 외부 CAN을 분리하고 TX 허용 점퍼 JP201·JP202·JP203을 개방한다. Base가 대상 슬롯에 전원을 계속 공급하고 슬롯 리셋을 해제하도록 한다. J202.1–2 사이에서 3.3 V를 확인한다.
2. 3.3 V 로직 USB–UART의 GND·RX·TX 세 선을 위 표대로 연결한다. 어댑터의 전원선은 비워 둔다. ROM이 여러 통신 포트를 감시하므로 작업 중에는 Base는 해당 슬롯의 SPI NSS를 High로 유지하고 SCK를 유휴 상태에 둔다.
3. J202.6과 J202.2를 연결한 상태에서 해당 Add-on의 SW201을 눌렀다 놓는다. 물리 BOOT0로 시스템 메모리에 진입하는 옵션은 `BOOT_LOCK=0`, `nBOOT1=1`, `nSWBOOT0=1`이다. 이미 설정한 칩은 SWD로 옵션 바이트를 읽어 확인한다.
4. STM32CubeProgrammer에서 UART, **115200 baud, 8E1, 흐름 제어 없음**으로 접속한다. ROM 동기 바이트 `0x7F`에 대한 응답은 `0x79`(ACK)이다. 장치 ID를 확인하고 해당 STM32용 이미지를 기록한 뒤 Verify를 수행한다. 바이너리 형식은 펌웨어의 링크 시작 주소를 지정한다.
5. J202.2–6 스트랩을 제거하고 SW201을 다시 눌렀다 놓아 앱으로 부팅한다. R202(47 kΩ)가 BOOT0를 평상시 Low로 유지한다.

Controller에서 플래싱할 때는 J201.7~10의 SPI1을 Mode 0, 하드웨어 NSS, 최대 8 MHz로 사용한다. 서비스용 USART3는 TP202·TP203에 있다. [ST AN2606 표 118](https://www.st.com/resource/en/application_note/cd00167594-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf) · [ST AN4286 SPI 프로토콜](https://www.st.com/resource/en/application_note/an4286-spi-protocol-used-in-the-stm32-bootloader-stmicroelectronics.pdf)

## SWD와 JTAG

ST-LINK를 **SWD 모드**로 설정하고 J202.1–5를 연결한다. BOOT0 스트랩은 제거한다. 실행 중인 앱 때문에 접속이 어려우면 낮은 SWCLK로 시작해 *Connect under reset*을 사용한다. 이때 PG10/NRST의 옵션 바이트가 외부 리셋 입력을 허용해야 하며 Base도 슬롯 리셋을 해제해야 한다. J202.6은 BOOT0이므로 프로브의 SWO는 연결하지 않는다.

전체 JTAG와 SWO 트레이스는 현재 핀 배치에서 사용할 수 없다. JTDI(PA15)는 미연결이고, JTDO/TRACESWO(PB3)는 FT 수신 버퍼 U204.6 출력과 직결된다. NJTRST(PB4)는 FT 송신 버퍼 U210.3(A 입력)으로 간다. U210.2는 GND다. 펌웨어는 PB3/PB4를 FDCAN3 AF11로 사용하고 PB3의 트레이스 출력을 비활성 상태로 유지한다. [STM32G473 데이터시트 DS12712](https://www.st.com/resource/en/datasheet/stm32g473cb.pdf)

## ROM 진입 시 CAN 제어와 검증 범위

ROM은 인터페이스를 탐색하는 동안 SPI2 MISO인 PB14를 출력 High로 구동한다. 이 핀에 연결돼 있던 HS2 송신 허용 래치 U213.9의 **상태 읽기**를 PB11(U201.24)로 옮겼다. 래치에서 송신 게이트 U209.5로 가는 경로는 유지된다. 펌웨어에서 PB11은 입력으로 사용한다. ROM은 PA6(SPI1 MISO, 보드의 FT 대기 제어)과 PC6(I²C4 SCL, 송신 허용 래치 클럭)도 설정하므로 차량 CAN을 분리한 상태에서 플래시한다.

KiCad에서 UART·SWD·리셋·BOOT0의 동박 경로를 추적했고, Gerber 및 드릴을 IPC-D-356과 대조했다. U201.40(USART3 RX)과 U201.2(FT 모듈 식별)는 패드 내 관통 비아(외경 0.42 mm, 드릴 0.20 mm)를 사용한다. J202 재배선으로 J202.2, R251.1, C203.2, C210.2, U203.1, C226.2에서도 새 비아 드릴과 SMD 랜드가 겹친다. 이 위치들을 포함해 조립 전에 비아 충전·동도금 캡 공정을 확인해야 한다. 실보드에서 A/B 각각의 옵션 바이트, UART 장치 ID·쓰기·검증·앱 재부팅, ST-LINK의 리셋 중 접속과 중단점 동작은 미검증이다. [최초 UART 배선 기록](../hardware/verification/Addon-programming.json) · [현재 헤더와 동박 검증](../hardware/verification/service-headers.json) · [DRC](../hardware/verification/Addon-drc.json) · [ERC](../hardware/verification/Addon-erc.txt)

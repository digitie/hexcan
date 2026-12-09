# HexCAN STM32G473 Add-on 벤치 펌웨어

동일한 Add-on A/B에 쓰는 STM32G473CEU6 독립 실행 이미지다. 기본 빌드는 HS1에서 Classic CAN을 수신해 Controller UART1의 요청에 응답한다. 내부 루프백 빌드는 100 ms마다 고정된 4바이트 시험 프레임을 FDCAN1 TX FIFO에 넣고 RX FIFO에서 회수한다. 두 빌드 모두 PA12는 아날로그 입력이고 TX 허용 래치를 클럭하지 않는다. [통신 계약과 회로](../../docs/stm32-can-uart.md)

## 빌드

테스트한 조합은 Arm GNU Toolchain 14.2.1, Newlib, CMake, Ninja, STM32CubeG4 v1.6.1이다. Cube HAL·CMSIS는 외부 체크아웃에서 빌드한다. 다음 셸 명령은 HexCAN 저장소 루트에서 실행한다.

```sh
sdk="$HOME/dev/STM32CubeG4-1.6.1"
git clone --depth 1 --branch v1.6.1 https://github.com/STMicroelectronics/STM32CubeG4.git "$sdk"
git -C "$sdk" submodule update --init --depth 1 Drivers/CMSIS/Device/ST/STM32G4xx Drivers/STM32G4xx_HAL_Driver
src=firmware/stm32-addon
out="$HOME/dev/hexcan-addon-build"
cmake -S "$src" -B "$out/monitor" -G Ninja -DSTM32_CUBE_G4="$sdk"
cmake --build "$out/monitor"
cmake -S "$src" -B "$out/loopback" -G Ninja -DSTM32_CUBE_G4="$sdk" -DHEXCAN_INTERNAL_LOOPBACK=ON
cmake --build "$out/loopback"
cmake -S "$src/tests" -B "$out/native" -G Ninja
cmake --build "$out/native"
ctest --test-dir "$out/native" --output-on-failure
```

각 타깃은 `addon.elf`와 `addon.bin`을 생성한다. 현재 링커 스크립트는 벤치 전용으로 0x08000000부터 128 KiB, SRAM1의 첫 16 KiB만 사용한다. 출고 부트매니저나 서명된 OTA 레이아웃은 별도다. 실물 최초 설치 대상은 독립 벤치 Add-on이며, 송신 점퍼 JP201·JP202·JP203을 개방하고 외부 CAN을 분리한 상태에서 J202의 SWD로 ELF를 기록·검증한다. 정상 부팅 시 BOOT0 스트랩은 개방한다. [J202 및 슬롯 리셋 배선](../../docs/stm32-uart-ota-design.md)

C6는 ESP-IDF v6.1.1에서 `firmware/base-c6`를 빌드한다. `idf.py menuconfig`의 **HexCAN Controller Add-on → Runtime UART1 slot**에서 A 또는 B를 선택한다. 기본값은 서비스 전용이다. 예전 서비스 이미지를 갱신하려면 기존 서명 패키지 절차와 릴리스 하한을 적용한다. [Controller 빌드 및 설치](../../docs/c6-radio-update.md)

## 실행 구조

- `app/main.c`의 단일 루프가 CAN FIFO·UART 수신기를 폴링하고 UART TX FIFO 여유만큼 응답한다. 한 번에 CAN 요소 하나, USART RX 최대 16바이트, TX 최대 1바이트를 처리한다. SysTick ISR은 HAL 틱만 증가시킨다.
- `interface/addon_io.h`와 `platform/stm32g473/board.c`가 핀, 타이머, 클럭, FIFO 접근을 분리한다. Y201 HSE 16 MHz, FDCAN DIV1, prescaler 2, TSEG1 13, TSEG2 2, SJW 1로 500 kbit/s·샘플 지점 87.5%를 설정한다. TIM2는 1 MHz로 동작한다.
- `components/hexcan_slot`은 양쪽에서 같은 CANView UART 인코더·파서를 사용한다. 32개 수신 큐에서 응답당 최대 12개, 첫 프레임 대비 65,535 µs 이내를 묶는다. 소프트웨어 큐·하드웨어 FIFO 손실 합계는 배치당 255에서 포화하므로 하한이다.
- C6에서는 하나의 UART1 태스크(우선순위 4, 스택 6,144바이트)가 송수신과 현재 요청을 소유한다. 최소 10 ms 폴링, 응답 대기 50 ms, 1초간 유효 응답이 없으면 연결 소실로 표시한다. 선택한 슬롯·모드·프레임 수·손실과 초당 최대 한 개의 raw 샘플을 서비스 로그로 전달한다. 유효 배치 전체는 동기 콜백에서만 유효하며, DBC 해석 및 무선 TPMS로의 자동 전달은 후속 단계다.
- PC 시험은 실제 코덱으로 양쪽 바이트 스트림을 왕복시켜 CRC 손상·재동기화, 요청 상관관계, 잘못된 메시지 방향, 큐 포화, 빈 배치, 긴 시간 간격의 배치 분할, 확장 ID와 RTR 데이터 처리를 확인한다. STM32·C6 실물 통신은 별도 검증 대상이다.

## 실물 인수

2026-12-10에 두 STM32 이미지의 최종 ELF 링크와 호스트 왕복 시험을 확인했다. GNU size의 text/data/bss는 monitor가 8,960/20/3,912바이트, loopback이 9,224/20/3,912바이트였다. ELF 심볼 검사에서 실제 TX FIFO 제출 함수 `HAL_FDCAN_AddMessageToTxFifoQ`는 loopback에만 포함됐다. C6 서명 빌드도 슬롯 A·B 및 서비스 전용 설정에서 각각 통과했다. A/B 앱은 각 `0x111000`바이트로 슬롯 여유가 60 KiB였고, 서비스 전용은 `0x101000`바이트였다. 아래 절차는 실물에서 수행할 시험이다.

1. 외부 CAN을 분리한 채 선택 슬롯에 루프백 앱을 설치한다. C6 UART에서 `online`, `loopback`, CAN ID 0x321, DLC 4, 첫 바이트 0x48과 증가하는 프레임 수를 확인한다. 반대쪽 NRST는 Low, PA12는 비구동, HS1_STB는 High, PB13은 Low여야 한다.
2. 수동 모니터 앱으로 교체한다. HS1_STB가 Low이고 PB13·TX_COMMIT은 Low인지 측정한다. **J203.2/.3과 J201.13/.14는 같은 HS1 선로다.** 차량과 도너는 독립 채널에 연결한다. 분리된 시험 버스에 양 끝 종단·기준 송신기·ACK 담당 노드를 준비하고, 분석기 기록과 C6의 ID·길이·데이터·순서를 대조한다.
3. 별도 시험에서 기준 송신기만 남기고 ACK 슬롯을 스코프로 관측한다. 모니터의 접속·리셋·탈거 시 dominant ACK가 생기지 않아야 한다. CTS를 막고 RX 큐를 포화시킨 뒤 복구했을 때 손실과 새 응답을 확인한다. 잘못된 baud, 단선, 재부팅 뒤에는 새 POLL만 수용해야 한다. 슬롯을 바꿔 같은 절차를 반복한다.
4. 전원·UART·CAN 오류 중 외부 송신 부재를 확인한 뒤 수신률·손실·처리 지연을 부하별로 기록한다. 내부 루프백 통과만으로 외부 핀·트랜시버·비트레이트를 검증할 수 없다.

원자료는 [ST STM32G473 데이터시트](https://www.st.com/resource/en/datasheet/stm32g473ce.pdf), [TCAN1044A-Q1 데이터시트](https://www.ti.com/lit/ds/symlink/tcan1044a-q1.pdf), [빌드에 사용한 STM32CubeG4](https://github.com/STMicroelectronics/STM32CubeG4/tree/1e6984e6cdeb9e5c01f5badbfd18e5cf4345d02f)에서 확인할 수 있다. CANView 코덱의 라이선스는 기존 [COPYING](../third_party/canview/LICENSE)에 따른다.

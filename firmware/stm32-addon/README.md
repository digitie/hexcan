# HexCAN STM32G473 Add-on 벤치 펌웨어

슬롯 A/B 공통 STM32G473CEU6 이미지다. 일반 빌드는 J203의 HS1·HS2·FT 세 버스를 RO로 시작한다. C6가 요청한 RW 채널만 점퍼·감독·피드백 확인을 거쳐 활성화한다. 내부 루프백 빌드에서는 같은 명령이 논리 모드와 FDCAN FIFO를 구동하며 세 PHY는 대기, TX 핀은 분리 상태를 유지한다. [회로 및 통신 계약](../../docs/stm32-can-spi.md)

## 빌드

테스트한 조합은 Arm GNU Toolchain 14.2.1, Newlib, CMake, Ninja, STM32CubeG4 v1.6.1이다. Cube HAL·CMSIS는 외부 체크아웃에서 빌드한다. 다음 셸 명령은 HexCAN 저장소 루트에서 실행한다.

```sh
sdk="$HOME/dev/STM32CubeG4-1.6.1"
git clone --depth 1 --branch v1.6.1 https://github.com/STMicroelectronics/STM32CubeG4.git "$sdk"
git -C "$sdk" submodule update --init --depth 1 Drivers/CMSIS/Device/ST/STM32G4xx Drivers/STM32G4xx_HAL_Driver
src=firmware/stm32-addon
out="$HOME/dev/hexcan-addon-build"
cmake -S "$src" -B "$out/physical" -G Ninja -DSTM32_CUBE_G4="$sdk"
cmake --build "$out/physical"
cmake -S "$src" -B "$out/loopback" -G Ninja -DSTM32_CUBE_G4="$sdk" -DHEXCAN_INTERNAL_LOOPBACK=ON
cmake --build "$out/loopback"
cmake -S "$src/tests" -B "$out/native" -G Ninja
cmake --build "$out/native"
ctest --test-dir "$out/native" --output-on-failure
```

각 타깃은 `addon.elf`와 `addon.bin`을 생성한다. 일반 앱은 0x08000000에 링크하고 SRAM1의 첫 16 KiB를 사용한다. ROM 업데이트용 빌드는 같은 시작 주소를 사용하며 이미지 안에 릴리스 식별자를 넣는다. 실물 최초 설치 대상은 독립 벤치 Add-on이며, 송신 점퍼 JP201·JP202·JP203을 개방하고 외부 CAN을 분리한 상태에서 J202의 SWD로 ELF를 기록·검증한다. 정상 부팅 시 BOOT0 스트랩은 개방한다. [J202 및 슬롯 리셋 배선](../../docs/stm32-spi-ota.md)

## 슬롯 SPI 신호와 메일박스

정상 앱은 SPI1 하드웨어 NSS, mode 0, MSB-first, 8비트 전이중을 사용한다. PA4=NSS, PA5=SCK, PA6=MISO, PA7=MOSI는 모두 AF5다. HS1·HS2의 STB는 각각 PA0·PA1, FT의 STB·EN·ERR_N은 PB10·PA8·PB7이다. HSE 16 MHz에서 PLL로 SYSCLK와 APB1·2를 96 MHz로 설정한다. FDCAN은 HSE 16 MHz를 직접 사용하고 TIM2는 1 µs 단위로 동작한다. STM 측 목표 SCK는 24 MHz이고 Controller의 실제 분주 속도는 20 MHz다. [STM32G473 SPI 전기 특성](https://www.st.com/resource/en/datasheet/stm32g473ce.pdf) · [RM0440 SPI와 RCC](https://www.st.com/resource/en/reference_manual/dm00355726-stm32g4-series-advanced-arm-based-32-bit-mcus-stmicroelectronics.pdf)

한 번의 NSS low 구간에서 양방향으로 520바이트를 교환한다. 블록에는 `HXS1`, LE16 길이와 보수, NUL 종결 CANView COBS 패킷 하나, 나머지 0 패딩이 들어간다. 길이 0은 빈 메일박스다. Controller가 N번째 전송으로 요청한 뒤 최소 1 ms 후 빈 블록을 보내 응답을 읽는다. 응답은 기존 CANView 시퀀스로 대조한다. DMA1 채널 1은 RX, 채널 2는 TX를 담당한다. EXTI4는 NSS 상승에서 DMA를 멈추고, 메인 루프가 길이·오버런·전송 오류를 확인한 뒤 패킷을 전달한다. 완전한 바이트 단위에서 길이가 다른 블록, 감지된 5 ms 이상 NSS 고정, 잘못된 헤더는 제어 임대를 해제한다. 5 ms 판정은 메인 루프가 NSS low를 처음 관측한 시점부터 계산한다. DMA 잔량은 바이트 단위이고 EXTI는 에지 개수를 저장하지 않으므로 1~7개의 여분 SCK 펄스나 인터럽트 처리보다 빠른 NSS 잡음은 파형 측정으로 판정한다. 캡처·워치독은 호스트 클록이 없어도 진행한다.

실물에서는 두 슬롯의 NSS가 서로 겹치지 않는지, 비선택 MISO가 해제되는지, 20 MHz에서 최초 비트와 최종 바이트가 유효한지 로직 분석기·오실로스코프로 확인한다. STM 24 MHz 검증에는 해당 속도를 출력하는 외부 마스터가 필요하다. 각 속도에서 연속 520바이트, 519/521바이트, 중간 NSS 상승, 고정 NSS, FT·HS 동시 부하 및 재승인 전 TX 금지를 검사한다.

## 6채널 게이트웨이

기본 Add-on 빌드에 양쪽 HS의 CAN FD, 세 물리 채널의 비트 타이밍, 로컬 전달과 캡처가 포함된다. Base가 새 세대의 프로필을 보내기 전에는 Classic RO로 기동하고 CAN ID만 기록한다. 게이트웨이 기본 프로필에서도 SPI 모니터링은 OFF다. DUAL에서 같은 슬롯 전달은 STM이 처리하고 슬롯 간 프레임은 C6로 전달한다. [포트 설정·자동 감지·캡처](../../docs/controller-capabilities.md) · [슬롯 CANView 프로토콜](../components/hexcan_gateway/README.md)

## 두 슬롯 C6 빌드

ESP-IDF v6.1.1 PowerShell에서 아래 명령을 실행한다. 시험용 새 빌드 디렉터리를 사용한다. DUAL은 SPI2 버스의 개별 CS로 A/B를 선택한다. 서비스 콘솔과 유선 OTA 연결은 Controller 프로필 설정을 따른다. 서명 릴리스는 아래 defaults 뒤에 해당 키 프로필을 추가한다. [Controller 서명 및 최초 설치](../../docs/c6-radio-update.md)

```powershell
Set-Location firmware/base-c6
$out = "$env:LOCALAPPDATA/hexcan-build/base-dual"
idf.py -B $out -D "SDKCONFIG=$out/sdkconfig" -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.dual" build
```

## 로컬 콘솔

레거시 단발 송신을 시험할 때는 `GW STOP`으로 활성 게이트웨이를 내린다. 한 줄에 명령 하나를 입력한다. MODE의 세 인자는 항상 **HS1 HS2 FT 순서**이며, 한 슬롯의 원하는 전체 상태를 지정한다. 아래 예는 A의 HS2만 RW로 사용한 뒤 다시 RO로 되돌린다. 같은 형식으로 슬롯 B를 선택할 수 있다.

```text
CAN SLOTS
CAN STATUS A
CAN STATUS B
CAN MODE A RO RW RO
CAN TX A HS2 STD 321 48584C42
CAN MODE A RO RO RO
```

기본 BOM 그대로면 RW 요청은 REFUSED, 후속 TX는 NOT_ARMED가 된다. 일반 빌드에서 물리 RW 시험을 할 때는 차량에서 분리한 벤치에서 전원을 끄고 그 채널의 송신 점퍼만 연결한다. 재부팅 뒤 모드 응답이 OK이고 해당 채널이 RW인지 확인한다. RW에서는 컨트롤러가 정상 프레임에 ACK를 낼 수 있다. TX 형식은 STD/EXT와 16진수 ID·데이터를 사용하고 빈 데이터는 `-`로 표시한다. 기본 STM 송신 규칙은 각 버스에 표준 0x321, DLC 4, 간격 100 ms다. 다른 검증된 ID는 [규칙 파일](app/bench_tx_rules.inc)과 같은 형식으로 작성하고 CMake의 `-DHEXCAN_TX_RULES_FILE=/absolute/path/rules.inc`를 빌드 시 지정한다. 이 변경에는 STM 재빌드가 필요하다.

- OK와 모드 출력은 STM의 응답이다. HW_QUEUED는 프레임을 FDCAN에 제출했다는 뜻이며 실제 전달은 독립 노드에서 확인한다.
- REFUSED는 STM의 점퍼·모드·송신 정책 등 허가 조건이 맞지 않을 때, STM_BUSY는 송신 주기 제한 등에 걸릴 때 반환한다. NOT_ARMED는 C6가 해당 채널의 RW 승인을 보유하지 않은 경우다.
- TIMEOUT_UNKNOWN 및 IO_UNKNOWN에서는 이미 제출됐을 수 있다. 새 TX를 보내기 전에 수신 측 기록을 확인한다. 모드 조회와 결과 수집은 차량 CAN에 프레임을 생성하지 않는다.

## 실물 인수 순서

SPI 배선의 Controller와 Add-on에 각각 대응하는 펌웨어를 설치한다. SPI 보드에는 레이아웃 3 앱을 사용한다.

1. JP201·202·203 개방 및 외부 CAN 분리 상태에서 A/B에 루프백 이미지를 설치한다. 각 슬롯의 두 HS를 RO 500000, FT를 RO 125000의 CLASSIC으로 지정한다. `GW FILTER ALL ALL`, `GW APPLY`, `GW MON ALL`을 실행해 HS1·HS2·FT 순으로 순환하는 내부 0x321·322·323 프레임을 확인한다. 단발 TX 시험은 물리 조건을 확인한 후 별도로 RW를 요청한다. 이 이미지에서 실제 OE는 모두 Low, 물리 TX 핀은 비구동이어야 한다.
2. 일반 이미지로 교체하고 슬롯별 세 채널이 모두 RO로 시작하는지 확인한다. HS 버스는 500 kbit/s, FT는 FT 대응 트랜시버와 125 kbit/s 시험망을 사용한다. 기준 송신기·ACK 담당 노드·분석기로 프레임을 대조한 뒤 ACK 담당 노드를 제거하고 HexCAN이 자체 ACK나 dominant 비트를 내보내지 않는지 관측한다. J203 2/3, 4/5, 6/7은 서로 독립된 채널이다. 기본 조립에서는 R228–R233이 미실장이므로 J201의 Legacy CAN 핀에서는 수신하지 않는다. [조립 BOM](../../docs/BOM.md)
3. 기본 점퍼 OPEN으로 RW를 요청해 거절과 전체 RO를 확인한다. 전원을 차단하고 한 채널만 점퍼를 연결한다. RW 승인 후 0x321 DLC 4 한 건을 보내 독립 분석기에 정확히 한 번 나타나는지, 다른 채널로 전달되지 않는지 확인한다. 슬롯 및 버스를 바꿔 여섯 조합을 시험한다.
4. MISO 단선·NSS 고정·짧거나 초과한 전송·버스오프·전원 복귀·OTA 진입을 시험한다. 모드 재설정 뒤 오래된 TX가 나타나지 않아야 한다. 수신 공백과 누락 계수는 세 채널 동시 부하에서 측정한다. TJA1055의 INH·전원 유지·주차 소비전류도 실측한다.

## 검증 범위

워치독과 슬롯 감지는 저장소 루트에서 `python3 -B firmware/stm32-addon/tests/test_watchdog.py`와 `python3 -B firmware/base-c6/tests/test_inventory.py`로 재현한다. 두 번째 시험은 Controller 서비스 처리 코드와 STM wire 코덱을 연결해 네 가지 Controller 프로필의 슬롯 수, 위치, 소실·복귀, 손상·요청 불일치 응답 거절을 확인한다. 전기적 리셋과 CAN 오류 프레임은 [독립 분석기 시험](../../docs/watchdog-recovery.md)에서 확인한다.

저장소 루트에서 `python3 -B firmware/stm32-addon/tests/test_board_gates.py`를 실행하면 호스트 C 컴파일러로 실제 보드 드라이버를 검사한다. 일반·루프백 프로필에서 각각 점퍼, 전압 감독, 모드 요청 조합 144개와 송신 대기 시간 초과·복구를 시험한다.

네이티브 CTest는 실제 코덱·STM 런타임으로 세 버스 수신, 점퍼 개방 거절, 혼합 마스크와 전체 RW, 채널별 1회 TX, ID·주기 제한, 단방향 링크 고장 후 300 ms RO 복귀를 검사한다. 별도 테스트로 중복 명령, CRC·길이 오류, 큐 포화, 콘솔 명령 형식을 확인한다. 호스트 시험은 GPIO·CAN 주변장치를 대역으로 사용한다. 실물 6채널 배선·ACK·종단·전원과 차량에서의 동작은 미검증이다.

원자료는 [STM32CubeG4 v1.6.1](https://github.com/STMicroelectronics/STM32CubeG4/tree/1e6984e6cdeb9e5c01f5badbfd18e5cf4345d02f), [TCAN1044A-Q1 데이터시트](https://www.ti.com/lit/ds/symlink/tcan1044a-q1.pdf), [TJA1055 데이터시트](https://www.nxp.com/docs/en/data-sheet/TJA1055.pdf)에 있다. CANView 코덱의 기존 [라이선스](../third_party/canview/LICENSE)를 따른다.

## ST ROM에 설치하는 앱

HexCAN Controller에서 설치할 `addon.bin`은 STM32G473CE 일반 플래시의 `0x08000000`에서 실행한다. 릴리스 번호는 `1`부터 `2147483647`까지 지정한다. 기본값 `0`은 기존 벤치 이미지를 생성한다. 아래 예는 `STM32CubeG4` 경로를 `sdk`에 둔 상태에서 릴리스 8을 빌드한다.

```sh
cmake -S firmware/stm32-addon -B "$out/rom-release-8" -G Ninja \
  -DSTM32_CUBE_G4="$sdk" -DHEXCAN_STM_RELEASE=8
cmake --build "$out/rom-release-8"
```

벡터 테이블 뒤 `0x08000200`에는 32바이트 읽기 전용 식별자가 있다. 패키저는 원본 바이너리에서 릴리스를 읽고, 실제 앱도 같은 플래시 위치에서 정보를 읽어 Controller에 답한다. 다중 바이트 값의 순서는 little-endian이다.

| 앱 내 오프셋 | 길이 | 값 |
| --- | --- | --- |
| `0x200` | 8 | ASCII `HXG4APP3` |
| `0x208`, `0x20c` | 각 4 | 보드 `0x473`, 레이아웃 `3` |
| `0x210`, `0x214` | 각 4 | 릴리스, 릴리스의 32비트 보수 |
| `0x218`, `0x21c` | 각 4 | 벡터 주소 `0x08000000`, 식별자 길이 `32` |

정상 앱은 SPI1의 HXS1 메일박스에서 CANView/COBS `0xf4`의 버전 2 조회에 동일 시퀀스 `0xf5`로 응답한다. 이 응답에는 STM32 UID96 레지스터의 12바이트, 보드, 레이아웃, 실행 중인 릴리스가 들어간다. 세 CAN 채널의 RO 초기화, 하드웨어 RNG 초기화와 SysTick·TIM2가 함께 전진한 정상 워치독 갱신 40회(최소 1초)를 거친 뒤 응답한다. 이 검사는 CAN 트래픽을 요구하지 않는다. 응답이 없으면 Controller는 설치 후 정상 동작 확인을 완료할 수 없다. 이미지 인증, 설치·전원 복구, ROM readback 및 인수시험은 [STM32 SPI OTA 설계](../../docs/stm32-spi-ota.md)를 따른다.

## 슬롯 내부 프레임 전달과 비트율 감지

Controller가 활성 프로필을 적용하면 STM이 같은 슬롯의 세 포트 사이에서 직접 프레임을 전달한다. 원시 기록과 슬롯 간 전달은 Controller가 수집한다. HS1·HS2에서 Classic, FD, FD+BRS 프레임을 처리하고, FT는 Classic으로 동작한다. 물리 포트, 양방향 페어, RW 허용과 수동 송신 명령은 [Controller 게이트웨이 안내](../../docs/controller-capabilities.md)를 따른다.

| 항목 | 구현 값 |
| --- | --- |
| HS nominal | 125, 250, 500 kbit/s 및 1 Mbit/s |
| HS FD data | 1, 2, 4 Mbit/s. HSE 16 MHz 기준 비트당 16, 8, 4 tq와 송신 지연 보상을 사용한다. |
| FT nominal | 50, 100, 125 kbit/s |
| 감지 기준 | listen-only 후보별 180 ms. 1∼2개의 정상 프레임을 본 후보는 최대 3.2초 관측한다. 프로토콜 오류가 없는 구간에서 정상 프레임 3개를 요구하며 BRS 속도는 해당 후보의 BRS 프레임 3개를 별도로 요구한다. |
| 감지 결과 | `SCANNING`은 후보 검사 중, `AMBIGUOUS`는 복수 후보가 근거를 충족한 상태다. Classic/FD-no-BRS만 관측하면 nominal과 관측 형식을 보고하고 data 값은 0이다. 수동 설정의 `LOCKED`는 지정한 타이밍을 뜻한다. 자동 HS에서 BRS 근거가 없는 경우 RW를 요청하려면 알려진 형식·속도를 수동 지정한다. |
| 큐 | 원본 모니터 FIFO는 슬롯당 12프레임, 같은 슬롯 전달 대기는 목적 포트당 3프레임·30 ms 한도다. FD payload는 64바이트까지 유지한다. `tx_count`는 FDCAN에 제출한 횟수다. 마감·하드웨어 취소·즉시 거절·프로필 전환으로 소실된 송신과 원시 수집 소실을 각각 `tx_lost`, `rx_lost`로 보고한다. |

프레임의 유효 출처는 물리 FDCAN 수신이다. 내부 루프백 수신은 `ECHO`로 기록하며 전달·속도 추정에서 제외한다. 서로 다른 포트를 외부에서 같은 실버스에 다시 연결하면 다른 포트로 들어온 프레임에서 첫 송신자를 식별할 수 없으므로 양방향 페어 인수시험은 분리된 두 실버스에서 한다. RO 물리 포트는 정상 동작 중 ACK를 내지 않으므로 송신기 외에 기존 ACK 참여 노드가 있는 버스에서 수신 시험을 한다.

활성 세대의 새로운 v2 요청만 300 ms 송신 임대를 갱신한다. 관측·서비스 오류, 버스오프·error-passive, 프로토콜 오류 또는 게이트 이탈로 송신 상태를 잃으면 새 명령으로 재승인한다. STOP은 모든 TX를 끊고 FDCAN 세 개의 RX/TX FIFO를 비운다. 직전 자동 락이 있고 STOP 직후 1.5초 안에 동일 타이밍의 새 유효 프레임 3개를 RO로 확인하면 새 세대에서 RW 신청이 가능하다. 자동 BRS 포트는 새 BRS 프레임 3개가 필요하다. 2.5초 이상 근거가 끊기거나 타이밍이 달라지면 재탐색한다.

네이티브 테스트는 `ctest --test-dir "$out/native" -R stm32_passive --output-on-failure`로 실행한다. 시험에는 실제 CANView COBS 코덱, STM 메인 루프, 설정 세대·재전송·임대 만료·자동 재확인과 64바이트 프레임 전달이 포함된다. 물리 FDCAN 타이밍·ACK, 4 Mbit/s BRS의 파형·배선 여유, 동시 버스 부하에서 처리량·손실·지연은 독립 분석기 인수시험으로 확인한다.

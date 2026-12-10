# HexCAN STM32G473 Add-on 벤치 펌웨어

슬롯 A/B 공통 STM32G473CEU6 이미지다. 일반 빌드는 J203의 HS1·HS2·FT 세 버스를 RO로 시작한다. C6가 요청한 RW 채널만 점퍼·감독·피드백 확인을 거쳐 활성화한다. 내부 루프백 빌드에서는 같은 명령이 논리 모드와 FDCAN FIFO를 구동하며 세 PHY는 대기, TX 핀은 분리 상태를 유지한다. [회로 및 통신 계약](../../docs/stm32-can-uart.md)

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

각 타깃은 `addon.elf`와 `addon.bin`을 생성한다. 일반 앱은 0x08000000에 링크하고 SRAM1의 첫 16 KiB를 사용한다. ROM 업데이트용 빌드는 같은 시작 주소를 사용하며 이미지 안에 릴리스 식별자를 넣는다. 실물 최초 설치 대상은 독립 벤치 Add-on이며, 송신 점퍼 JP201·JP202·JP203을 개방하고 외부 CAN을 분리한 상태에서 J202의 SWD로 ELF를 기록·검증한다. 정상 부팅 시 BOOT0 스트랩은 개방한다. [J202 및 슬롯 리셋 배선](../../docs/stm32-uart-ota-design.md)

## 두 슬롯 C6 빌드

ESP-IDF v6.1.1 PowerShell에서 아래 명령을 실행한다. 시험용 새 빌드 디렉터리를 사용한다. DUAL은 UART1=A, UART0=B로 연결하고 콘솔과 유선 OTA를 J104 USB로 보낸다. 기존 서비스 전용이나 단일 슬롯 프로필은 J105를 계속 사용할 수 있다. 서명 릴리스는 아래 defaults 뒤에 해당 키 프로필을 추가한다. [Controller 서명 및 최초 설치](../../docs/c6-radio-update.md)

```powershell
Set-Location firmware/base-c6
$out = "$env:LOCALAPPDATA/hexcan-build/base-dual"
idf.py -B $out -D "SDKCONFIG=$out/sdkconfig" -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.dual" build
```

## 로컬 콘솔

한 줄에 명령 하나를 입력한다. MODE의 세 인자는 항상 **HS1 HS2 FT 순서**이며, 한 슬롯의 원하는 전체 상태를 지정한다. 아래 예는 A의 HS2만 RW로 사용한 뒤 다시 RO로 되돌린다. 같은 형식으로 슬롯 B를 선택할 수 있다.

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

기존 HS1 전용 펌웨어에서 전환할 때는 Controller C6를 먼저 업데이트한다. 구형 C6는 HS2·FT 프레임이 포함된 UART 응답 묶음을 해석하지 못한다.

1. JP201·202·203 개방 및 외부 CAN 분리 상태에서 A/B에 루프백 이미지를 설치한다. RO에서 100 ms마다 HS1·HS2·FT 순으로 순환하는 내부 0x321·322·323 프레임을 확인한다. 두 슬롯 각각 한 채널씩 RW를 요청해 단발 TX의 수신을 확인한다. 이 이미지에서 실제 OE는 모두 Low, 물리 TX 핀은 비구동이어야 한다.
2. 일반 이미지로 교체하고 슬롯별 세 채널이 모두 RO로 시작하는지 확인한다. HS 버스는 500 kbit/s, FT는 FT 대응 트랜시버와 125 kbit/s 시험망을 사용한다. 기준 송신기·ACK 담당 노드·분석기로 프레임을 대조한 뒤 ACK 담당 노드를 제거하고 HexCAN이 자체 ACK나 dominant 비트를 내보내지 않는지 관측한다. J203 2/3, 4/5, 6/7은 서로 독립된 채널이다. 기본 조립에서는 R228–R233이 미실장이므로 J201의 Legacy CAN 핀에서는 수신하지 않는다. [조립 BOM](../../docs/BOM.md)
3. 기본 점퍼 OPEN으로 RW를 요청해 거절과 전체 RO를 확인한다. 전원을 차단하고 한 채널만 점퍼를 연결한다. RW 승인 후 0x321 DLC 4 한 건을 보내 독립 분석기에 정확히 한 번 나타나는지, 다른 채널로 전달되지 않는지 확인한다. 슬롯 및 버스를 바꿔 여섯 조합을 시험한다.
4. 응답선 단선·CTS 차단·버스오프·전원 복귀·OTA 진입을 시험한다. 모드 재설정 뒤 오래된 TX가 나타나지 않아야 한다. 수신 공백과 누락 계수는 세 채널 동시 부하에서 측정한다. TJA1055의 INH·전원 유지·주차 소비전류도 실측한다.

## 검증 범위

워치독과 슬롯 감지는 저장소 루트에서 `python3 -B firmware/stm32-addon/tests/test_watchdog.py`와 `python3 -B firmware/base-c6/tests/test_inventory.py`로 재현한다. 두 번째 시험은 실제 UART 처리 코드와 STM wire 코덱을 연결해 네 가지 Controller 프로필의 슬롯 수, 위치, 소실·복귀, 손상·요청 불일치 응답 거절을 확인한다. 전기적 리셋과 CAN 오류 프레임은 [독립 분석기 시험](../../docs/watchdog-recovery.md)에서 확인한다.

저장소 루트에서 `python3 -B firmware/stm32-addon/tests/test_board_gates.py`를 실행하면 호스트 C 컴파일러로 실제 보드 드라이버를 검사한다. 일반·루프백 프로필에서 각각 점퍼, 전압 감독, 모드 요청 조합 144개와 송신 대기 시간 초과·복구를 시험한다.

네이티브 CTest는 실제 코덱·STM 런타임으로 세 버스 수신, 점퍼 개방 거절, 혼합 마스크와 전체 RW, 채널별 1회 TX, ID·주기 제한, 단방향 링크 고장 후 300 ms RO 복귀를 검사한다. 별도 테스트로 중복 명령, CRC·길이 오류, 큐 포화, 콘솔 명령 형식을 확인한다. 호스트 시험은 GPIO·CAN 주변장치를 대역으로 사용한다. 실물 6채널 배선·ACK·종단·전원과 차량에서의 동작은 미검증이다.

원자료는 [STM32CubeG4 v1.6.1](https://github.com/STMicroelectronics/STM32CubeG4/tree/1e6984e6cdeb9e5c01f5badbfd18e5cf4345d02f), [TCAN1044A-Q1 데이터시트](https://www.ti.com/lit/ds/symlink/tcan1044a-q1.pdf), [TJA1055 데이터시트](https://www.nxp.com/docs/en/data-sheet/TJA1055.pdf)에 있다. CANView 코덱의 기존 [라이선스](../third_party/canview/LICENSE)를 따른다.

## ST ROM에 설치하는 앱

HexCAN Controller에서 설치할 `addon.bin`은 STM32G473CE 일반 플래시의 `0x08000000`에서 실행한다. 릴리스 번호는 `1`부터 `2147483647`까지 지정한다. 기본값 `0`은 기존 벤치 이미지를 생성한다. 아래 예는 `STM32CubeG4` 경로를 `sdk`에 둔 상태에서 릴리스 6을 빌드한다.

```sh
cmake -S firmware/stm32-addon -B "$out/rom-release-6" -G Ninja \
  -DSTM32_CUBE_G4="$sdk" -DHEXCAN_STM_RELEASE=6
cmake --build "$out/rom-release-6"
```

벡터 테이블 뒤 `0x08000200`에는 32바이트 읽기 전용 식별자가 있다. 패키저는 원본 바이너리에서 릴리스를 읽고, 실제 앱도 같은 플래시 위치에서 정보를 읽어 Controller에 답한다. 다중 바이트 값의 순서는 little-endian이다.

| 앱 내 오프셋 | 길이 | 값 |
| --- | --- | --- |
| `0x200` | 8 | ASCII `HXG4APP2` |
| `0x208`, `0x20c` | 각 4 | 보드 `0x473`, 레이아웃 `2` |
| `0x210`, `0x214` | 각 4 | 릴리스, 릴리스의 32비트 보수 |
| `0x218`, `0x21c` | 각 4 | 벡터 주소 `0x08000000`, 식별자 길이 `32` |

정상 앱은 USART2에서 CANView/COBS `0xf4`의 버전 2 조회에 동일 시퀀스 `0xf5`로 응답한다. 이 응답에는 STM32 UID96 레지스터의 12바이트, 보드, 레이아웃, 실행 중인 릴리스가 들어간다. 세 CAN 채널의 RO 초기화, 하드웨어 RNG 초기화와 SysTick·TIM2가 함께 전진한 정상 워치독 갱신 40회(최소 1초)를 거친 뒤 응답한다. 이 검사는 CAN 트래픽을 요구하지 않는다. 응답이 없으면 Controller는 설치 후 정상 동작 확인을 완료할 수 없다. 이미지 인증, 설치·전원 복구, ROM readback 및 인수시험은 [STM32 UART OTA 설계](../../docs/stm32-uart-ota-design.md)를 따른다.

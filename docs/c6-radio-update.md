# HexCAN Controller · Display · Debug 업데이트

| 제품 | 하드웨어 | 평상시 역할 | 현장 서비스 |
| --- | --- | --- | --- |
| **HexCAN Controller** | Base PCB의 ESP32-C6-MINI-1U-H4, 4 MiB | 대시보드 내부. C6 서비스 이미지는 무선 수신과 J105에 응답한다. | 기본 서비스 설정은 두 Add-on을 리셋 상태에 유지한다. [슬롯 런타임](stm32-can-spi.md)을 선택한 빌드는 해당 슬롯과 통신한다. 활성 슬롯의 STM32는 서명된 Add-on 패키지로 갱신한다. |
| **HexCAN Display** | Waveshare ESP32-C6-Touch-AMOLED-1.8, 16 MiB | TPMS 화면, Controller 텔레메트리 수신 | 서명 프로필로 기동하면 표시 중에도 Debug의 OTA 요청을 수신한다. 화면 터치나 부팅 시 USB 명령이 필요하지 않다. |
| **HexCAN Debug** | Seeed Studio XIAO ESP32C6 또는 M5Stack NanoC6, 4 MiB | Controller와 Display의 진단 로그를 USB-C로 출력하고 선택한 한 대에 패키지를 전달 | XIAO BSP는 무선 시작 전 GPIO14와 GPIO3을 Low로 설정해 세라믹 안테나를 선택한다. NanoC6는 온보드 고정 안테나를 사용하고 이 GPIO 설정을 생략한다. [Seeed 보드 핀맵](https://wiki.seeedstudio.com/xiao_esp32c6_getting_started/) · [M5Stack NanoC6](https://docs.m5stack.com/en/core/NanoC6) |

DUAL에서 두 Add-on은 슬롯 SPI로 통신한다. J105 UART0 또는 J104 USB Serial/JTAG를 C6 콘솔로 선택할 수 있다. [듀얼 슬롯 빌드](../firmware/stm32-addon/README.md)

### 서비스 경로

```mermaid
flowchart LR
  PC["PC · 로그 / 서명 패키지"] <-->|USB-C| DBG["HexCAN Debug"]
  DBG <-->|"ESP-NOW · OTA / 로그"| C["HexCAN Controller"]
  DBG <-->|"ESP-NOW · OTA / 로그"| D["HexCAN Display"]
  C -->|"차량 데이터용 링크"| D
  PC -->|"선택 · 3.3 V UART / J105"| C
  C -.->|"STM 내장 ROM · 슬롯 SPI1"| STM["STM32 Add-on A 또는 B"]
```

공장 설치 때 각 장치의 station MAC을 지정해 페어링 정보를 유선으로 기록한다. HCP2에서 Debug만 두 대상의 유지보수 송신자가 된다. 기존 HCP1 두 보드 벤치에서는 등록한 Display 또는 개발 보드를 전용 중계기로 쓸 수 있다. HCP2로 전환하면 예전 HCP1 피어와의 암호 키도 바뀌므로 한 설치의 세 장을 같은 provisioning 실행 결과로 맞춘다. ESP-NOW 2.0의 피어·채널 한계, CANView와의 호환성 및 Wi-Fi 병용안은 [3노드 무선 설계](c6-radio-topology.md)에 있다.

### 최초 설치

ESP-IDF v6.1.1 PowerShell에서 Controller는 `firmware/base-c6`, Display는 `firmware/tpms-viewer`, Debug는 `firmware/debug-c6` 프로젝트를 빌드한다. Debug는 네이티브 USB Serial/JTAG를 사용한다. 같은 USB로 최초 이미지를 설치한다. Controller는 조립 전 지그에서 J104 USB 또는 J105 서비스 패드로 최초 이미지를 기록하고 페어링을 마친다. J105.1은 GND, .3은 Controller TX, .4는 Controller RX이며 .5(EN)·.6(ESP BOOT_N)은 C6 초기 유선 설치용이다. 설치 후 J105의 실행 중 OTA는 3.3 V TX/RX와 공통 GND만 쓴다.

다음은 Controller의 서명 빌드 예다. `init`은 새 보드 키의 최초 생성 때만 실행한다. 같은 보드의 다음 릴리스에는 같은 키와 더 큰 sequence를 사용한다. `display`는 기존 `viewer`, `controller`는 기존 `base` 키 디렉터리를 참조한다.

```powershell
$fw = (Resolve-Path firmware).Path
$keys = "$env:USERPROFILE/.hexcan/production-keys"
python "$fw/tools/c6_ota.py" --keys $keys --board controller init
python "$fw/tools/c6_ota.py" --keys $keys --board controller profile 1
Set-Location "$fw/base-c6"
$out = "$env:LOCALAPPDATA/hexcan-build/controller-1"
idf.py -B $out -D "SDKCONFIG=$out/sdkconfig" -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;$keys/base/release-1.defaults" build
```

출고용 Display는 보드 인자 `display`, 키 하위 경로 `viewer`를 사용한다. XIAO는 두 값이 모두 `debug`다. XIAO에서는 `CONFIG_HEXCAN_DEBUG_FIXED_ANTENNA_TEST_FIXTURE`의 기본값(꺼짐)을 유지한다. 이 옵션은 고정 안테나의 대체 시험 보드에서 GPIO3·14 제어를 건너뛰는 용도다. 공장 초기 설치에는 해당 보드 빌드의 부트로더, 파티션표, factory 앱과 초기 otadata를 함께 사용한다. IRQ PCB에서 부팅·롤백 가능한 모든 Controller 앱에는 PCA9538A 핀맵을 사용한다. 첫 부팅 시 빈 paircfg의 Controller는 유선으로 서비스할 수 있다.

순정 XIAO의 최초 설치 예시다. 위의 `$fw`, `$keys`를 사용하고 `$debugPort`에는 XIAO USB-C를 연결해 확인한 COM 포트를 지정한다. 마지막 플래시 단계는 해당 포트의 보드에 초기 이미지를 기록한다.

```powershell
python "$fw/tools/c6_ota.py" --keys $keys --board debug init
python "$fw/tools/c6_ota.py" --keys $keys --board debug profile 1
Set-Location "$fw/debug-c6"
$debugOut = "$env:LOCALAPPDATA/hexcan-build/xiao-debug-1"
idf.py -B $debugOut -D "SDKCONFIG=$debugOut/sdkconfig" -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;$keys/debug/release-1.defaults" build
idf.py -B $debugOut -p $debugPort flash
```

NanoC6는 `--board debug-nanoc6`로 키와 서명 프로필을 만든다. 위 명령의 빌드 디렉터리를 NanoC6용으로 지정하고 `SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.nanoc6;$keys/debug-nanoc6/release-1.defaults`를 사용한다. 앱 식별자는 `hexcan-debug-m5stack-nanoc6`이고, HCP2의 Debug MAC에는 NanoC6의 실제 STA MAC을 넣는다.

```powershell
# 각 값은 실제 장치의 station MAC. 출력 디렉터리는 저장소 밖의 새 비공개 경로.
python "$fw/tools/commission_pair.py" $privatePairDir --controller-mac $controllerMac --display-mac $displayMac --debug-mac $debugMac
$pt = "$env:IDF_PATH/components/partition_table/parttool.py"
python $pt --port $controllerPort --partition-name paircfg write_partition --input "$privatePairDir/controller.bin"
python $pt --port $displayPort --partition-name paircfg write_partition --input "$privatePairDir/display.bin"
python $pt --port $debugPort --partition-name paircfg write_partition --input "$privatePairDir/debug.bin"
```

Controller·Debug의 4 MiB 표는 factory, ota_0, ota_1에 각각 `0x120000`바이트를 배정한다. Display는 각 4 MiB인 16 MiB 표를 유지한다. 두 레이아웃 모두 OTA에서 paircfg·NVS·factory를 보존한다. 서명된 앱에는 보드 식별자와 레이아웃도 들어간다. Controller는 `hexcan-base-c6-h4-spi-irq`, Display는 `ws-c6-tpms-viewer-v2`, Debug는 XIAO와 NanoC6에 해당하는 별도 식별자를 사용한다. C6 단일 이미지에는 기존 CVOTA 단일 ESP 계약을 사용한다. [Controller 파티션](../firmware/base-c6/partitions.csv) · [Display 파티션](../firmware/tpms-viewer/partitions.csv)

### 로그 보기와 대상 선택

Debug에 연결된 포트를 115200으로 열면 `HXLOG Controller ...`와 `HXLOG Display ...`가 들어온다. 소스별 sequence·uptime, release heartbeat, 앱에서 선택한 텍스트 로그를 제공한다. Display는 TPMS UI 상태를, Controller는 현재 서비스 시작·OTA 상태를 기록한다. USB 부팅 ROM의 전체 출력, 서명키, AP 접속 암호는 무선 로그에 포함되지 않는다. 로그는 최대 길이가 있는 best-effort 메시지다. Debug를 분리한 동안의 로그는 재생되지 않는다.

```powershell
python -m serial.tools.miniterm $debugPort 115200
```

OTA 전에는 같은 포트를 잡고 있는 miniterm을 종료한다. 다음 예에서 `$newBuild`는 더 큰 release sequence로 서명한 Controller 앱의 빌드 디렉터리다. 명령은 이미 켜진 Controller와 Display에서 동작한다. Debug가 OTA를 진행하는 동안 업로더도 수신 로그를 출력한다.

```powershell
python "$fw/tools/c6_ota.py" --keys $keys --board controller package "$newBuild/hexcan_base.bin" "$newBuild/controller.cvota"
python "$fw/tools/c6_ota_serial.py" --port $debugPort --target controller "$newBuild/controller.cvota"
python "$fw/tools/c6_ota_serial.py" --port $debugPort --target display "$displayBuild/display.cvota"
# 동일한 Controller 패키지, J105로 직접 연결한 경우
python "$fw/tools/c6_ota_serial.py" --port $controllerPort --wired --live "$newBuild/controller.cvota"
```

HCP1 호환 벤치는 릴레이에서 부팅 창 `OTATX`, 수신기에서 `OTARX` 또는 상시 수신 펌웨어를 쓴다. HCP1 중계기 USB에 연결하면 `--usb-reset`이 이 부팅 창을 열 수 있다. HCP2의 상시 Debug에서는 `--target`을 사용한다. 설치 중에는 공개된 배터리 전압·점화·주차 조건이 아직 검증되지 않았으므로 Controller용 서비스 이미지는 전원 유지가 가능한 벤치에서 시험한다. 대시보드에 장착한 뒤 전원이 끊겼거나 라디오가 절전 중인 Controller는 깨어 있고 링크가 형성된 시점부터 갱신할 수 있다.

### 전송·설치·복구

1. Debug가 선택한 피어에 `HXU1 OFFER`를 보낸다. 수신기가 만든 새 64비트 challenge와 송신 세션 ID를 묶어, 필요한 오프셋과 길이를 `READ`로 요청한다. 한 번에 최대 192바이트를 주고받는다. 32바이트 헤더를 더한 224바이트는 기존 240바이트 링크 한도 안에 들어간다. 펌웨어 전체는 CANView BULK 객체 한도인 64 KiB보다 커서, 별도 유지보수 프로토콜로 전달한다. 신뢰 기준은 CVOTA002를 재사용한다.
2. 릴레이는 USB 파일에서 요청 범위만 읽어 전달한다. 같은 요청은 캐시한 조각을 재전송한다. 수신기는 세션·challenge·오프셋·길이가 일치할 때만 검증기를 전진시킨다. 응답이 없으면 약 250 ms마다 요청하며 한 조각에서 15초간 진전이 없으면 중단한다. 전원 차단 뒤에는 처음부터 새 세션으로 시작한다.
3. HTTP·ESP-NOW·유선 입력이 같은 설치 함수에 합류한다. 동시 쓰기와 trial 상태의 덮어쓰기를 차단한다. 서명된 manifest, 보드·레이아웃, release 하한·ABI를 먼저 확인한 후 비활성 앱 슬롯에만 쓴다. 본문 SHA-256, 네이티브 RSA 서명, 플래시 재판독 및 이미지 메타데이터가 모두 맞아야 부팅 슬롯을 선택한다. [공통 설치기](../firmware/components/hexcan_ota/upload.c)
4. `STAGED`는 슬롯 선택 완료다. 새 앱의 로컬 초기화와 롤백 확인이 끝나면 대상 로그의 `trial confirmed release N`으로 확인한다. 실패·watchdog·미확정 리셋은 기존 IDF 롤백 경로를 따른다. `UNKNOWN` 또는 PC 시간초과는 마지막 결과의 유실일 수 있다. 대상의 실제 릴리스·trial 상태를 확인한 뒤에만 다시 시도한다. [기존 서명·롤백 계약](c6-ota.md)
5. 실행 중인 Controller에서 슬롯과 UID를 지정해 STM32 앱을 갱신한다. 서비스 콘솔은 C6 빌드의 J105 UART0 또는 J104 USB 설정을 따른다. [출고 준비·서명·설치·복구 절차](stm32-spi-ota.md)

### 2026-12-10 벤치 검증

사용한 실물은 16 MiB Waveshare 두 장이다. COM4에서 Debug 고정 안테나 시험 프로필을 실행하고, COM3에서 Controller의 USB 콘솔 대역과 Waveshare Display를 번갈아 사용했다. 시험 전에 두 보드의 플래시 전체를 각각 백업하고 원본과 대조했다. 시험용 키와 페어링 이미지는 저장소 밖에서 관리한다.

| 시험 | 관측 |
| --- | --- |
| Controller 로그 | COM4가 등록된 Controller의 릴리스 1 heartbeat를 수신했다. |
| 대상이 다른 패키지 | Controller가 서명된 mock 이미지를 거절하고 Debug에 `FAILED`를 반환했다. |
| 전송 중단 | 70,036바이트를 전달한 뒤 Debug를 리셋했다. Controller가 타임아웃으로 거절했고 재부팅 후 factory 릴리스 1로 돌아왔다. |
| Controller 정상 업데이트 | 1,118,208바이트의 제안부터 staging까지 493.020초(약 2.21 KiB/s). Debug가 `STAGED`를 받았다. Controller에서 `ota_0` 릴리스 2의 trial 확정과 추가 리셋 후 같은 릴리스를 확인했고, otadata를 읽어 `VALID`를 확인했다. |
| Display 로그·정상 업데이트 | CO5300 화면과 CST820 터치 초기화 후 COM4가 Display의 heartbeat를 수신했다. 1,708,032바이트의 제안부터 staging까지 1,068.863초(약 1.56 KiB/s). Debug가 `STAGED`를 받았고 Display에서 `ota_0` 릴리스 2의 trial 확정, 재부팅 후 릴리스 유지, otadata의 `VALID`를 확인했다. |
| Debug 없는 Controller–Display | 같은 HCP2 설치 정보로 구성한 두 보드에서 CANView 세션이 열렸다. 각 보드를 따로 리셋해 관측한 online 시간은 Controller 4.743초, Display 5.264초였다. 이 시험에서는 도너 데이터를 주입하지 않았다. |
| 원복 | 각 보드에 원래의 16,777,216바이트 전체를 기록했다. 앱 실행 전 두 포트 모두 `esptool verify-flash` 전체 이미지 대조에 통과했다. 재부팅 후 COM3는 기존 mock(`ota_1`, 릴리스 3), COM4는 기존 viewer(`ota_0`, 릴리스 2)로 확인했다. |

두 속도에는 PC에서 Debug로 파일 조각을 공급하는 시간, ESP-NOW 요청·응답 및 대상 검증 시간이 포함된다. 순수 무선 링크 속도나 차량 안에서 보장되는 처리량으로 사용할 수 없다.

ESP-IDF v6.1.1로 실제 XIAO 설정(USB Serial/JTAG, 내장 안테나)의 서명 앱을 빌드했다. 크기는 `0x101000`바이트이며 `0x120000`바이트 슬롯에 `0x1f000`바이트가 남는다. XIAO·Controller·Display 최종 프로필의 이미지 서명과 패키지 생성을 확인했다. 실기 전송용 이미지와, 이후 부팅 상태 오류·유선 복구 처리를 보완한 최종 빌드는 별도로 검증했다.

XIAO 실물의 안테나·수신거리, 세 대 동시 사용 시 양쪽 로그와 TPMS 갱신 지연, Base PCB의 J105 UART 및 슬롯 리셋, 실제 차량 전원 차단은 실물 인수 시험에 남아 있다. [측정 조건](c6-radio-topology.md#실물-인수-조건)

### 2026-12-12 NanoC6 3노드 벤치

COM8은 M5Stack NanoC6 서명 릴리스 1이었다. COM3의 Waveshare에서 Controller 역할로 페어링한 mock 앱을 띄우고 진단 로그와 상시 OTA 수신을 활성화했다. COM4는 실제 Waveshare Display를 사용했다. 세 장을 같은 HCP2 설정으로 공급하고 ESP-NOW 채널 1에서 시험했다.

| 시험 | 관측 |
| --- | --- |
| 동시 로그 | COM8 USB에서 `HXLOG Controller`와 `HXLOG Display`의 heartbeat를 받았다. OTA가 진행되는 동안에도 두 피어의 로그를 받았다. |
| 수신자 확인 | Controller 벤치용 서명 패키지를 Display에 제안했을 때 Display가 거부했다. |
| Controller 벤치 OTA | 릴리스 3 → 4. 1,118,208바이트, staging까지 498.278초. COM8로 `trial confirmed release 4`를 받고 USB 재부팅 뒤에도 `ota_0` 릴리스 4를 확인했다. |
| Display OTA | 릴리스 1 → 2. 1,708,032바이트, staging까지 753.775초. COM8로 `trial confirmed release 2`를 받고 USB 재부팅 뒤에도 `ota_0` 릴리스 2를 확인했다. |
| 세 보드 재부팅 | NanoC6는 `hexcan-debug-m5stack-nanoc6` factory 릴리스 1에서 부팅했다. COM8 USB에서 Controller 릴리스 4와 Display 릴리스 2의 heartbeat를 다시 받았다. |
| 시험 후 원복 | COM3·COM4의 원본 16 MiB를 복원하고 두 장 모두 전체 플래시 해시를 대조했다. NanoC6에는 Debug 릴리스 1을 남겼다. 이후 세 노드 로그를 쓰려면 상대 두 장치도 같은 HCP2 설정으로 공급해야 한다. |

소요 시간에는 PC에서 COM8 USB로 파일을 공급하는 구간, ESP-NOW 교환과 수신기의 검증이 포함된다. 이 시험에서 Controller 역할은 Waveshare로 대체했다. Base PCB·STM32 Add-on 업데이트는 별도 실물 시험 항목이다.

## ESP-NOW로 여는 일시적 Wi-Fi 전송

HCP2로 등록된 Debug의 USB에서 `WIFIOTA controller` 또는 `WIFIOTA display`를 한 번에 하나씩 보낸다. 대상의 일반 펌웨어가 동작하고 부팅 확정과 서명 키 설정이 완료되어야 한다. 통신 불능 보드 복구에는 기존 유선 경로가 필요하다.

1. Debug가 암호화된 ESP-NOW HXU1 OFFER에 특수 오프셋 0x41504F54와 길이 20을 넣는다. 대상의 새 challenge에 대응하는 DATA_REPLY로 임시 암호를 보낸다. 열기 성공 응답 뒤 Debug USB에만 접속 정보가 나온다. USB 기록과 백업은 비공개로 관리한다.
2. PC를 해당 대상의 WPA2 AP에 연결해 http://192.168.4.1/ 에서 대상 C6용 서명 파일을 선택한다. HTTP에는 TLS가 없다. 신뢰하는 벤치에서만 사용한다. 자동화 시 POST /update에 Content-Type application/octet-stream, X-HexCAN-Update CVOTA002 및 정확한 Content-Length로 파일 자체를 전송한다. Debug의 읽기 전용 웹 서버와는 독립적이다.
3. 같은 무선 채널을 공유하므로 로그 지연과 손실이 가능하다. 대상은 120초 후 새 업로드를 막는다. 진행 중 요청에는 최대 180초의 추가 시간을 준 뒤 AP 종료를 시도한다. OTA 중 다른 설치를 시작하지 않는다. STM32 패키지는 기존 전용 경로를 사용한다.
4. C6는 기존 CVOTA002 검증·버전 검사·시험 부팅 절차를 사용한다. HTTP 성공만으로 설치 완료를 판정하지 않는다. 재부팅 후 INFO의 release, slot, confirmed=1과 Debug의 양쪽 heartbeat를 대조한다. 잘못된 파일을 일찍 거부하면 요청 본문 전송 중 TCP가 종료될 수 있다. 재시도 전에 기존 버전과 부트 슬롯을 확인한다.

### 세 보드 벤치 결과

ESP-IDF 6.1.1에서 Base 주차 구성, mock, 범용 Display, NanoC6를 빌드했다. 임시 HCP2 등록으로 COM8 NanoC6의 USB에서 차례로 열기를 요청하고 PC가 각 대상 AP로 접속했다.

| 대상 | 설치 전 | 서명 패키지 | 설치 후 |
| --- | --- | --- | --- |
| COM3 Controller 역할 mock | factory 4 | 1,183,744 B | ota_0 5 |
| COM4 Display | factory 2 | 1,642,496 B | ota_0 3 |

각 GET과 POST는 200이었다. 설치마다 station.py inspect --fixture로 세 보드 confirmed=1, err=0 및 새 버전과 일치하는 두 heartbeat를 확인했다. COM8은 factory 1을 유지했다. 별도 잘못된 헤더 시험에서 PC는 TCP reset을 관찰했다. 이 결과만으로 거부 원인은 판정하지 않는다.

실제 Base의 SPI·CAN 부하 중 전송, 만료 경계에서 업로드가 겹치는 상황, 전원 강제 차단과 롤백은 이 시험에 포함되지 않았다. 만료 처리의 마지막 원자적 상태 전환 변경은 수신 후 설치된 이미지에 포함되며, 위 전송을 시작한 버전에서는 해당 변경 전 코드를 사용했다.

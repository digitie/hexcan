# HexCAN 펌웨어

[MirrorIMS 좌우 판별 모듈과 호스트 시험](mirror-ims/README.md)

[주차 대기 후속 구현 순서와 인수 시험](../docs/parking-roadmap.md)

[STM32G474 Add-on 빌드·설치](stm32-addon/README.md)와 [CAN·슬롯 SPI 설계](../docs/stm32-can-spi.md)는 Controller에 연결하는 6채널 RO/RW와 내부 루프백 타깃을 설명한다.

두 슬롯의 Add-on 개수와 위치는 Controller에서 `CAN SLOTS`로 조회한다. 각 C6와 STM32의 정지 감지, 재부팅 후 CAN 상태, 벤치 시험 절차는 [워치독과 CAN 복구](../docs/watchdog-recovery.md)에 있다.

[HexCAN Controller · Display · Debug의 ESP-NOW OTA, 로그 및 J105 서비스](../docs/c6-radio-update.md)에서 세 제품의 빌드·페어링·업데이트 방법을 확인할 수 있다.

HexCAN Debug의 빌드 진입점은 `firmware/debug-c6`다. ESP-IDF v6.1.1에서 XIAO ESP32C6는 기본 설정을, M5Stack NanoC6는 `sdkconfig.defaults.nanoc6`를 추가해 빌드한다. 최초 이미지는 보드의 USB Serial/JTAG로 설치한다. [Debug 보드별 서명 빌드](../docs/c6-radio-update.md#최초-설치)

[Controller 6채널 게이트웨이·모니터 설정](../docs/controller-capabilities.md)과 [슬롯별 STM32 서명 업데이트](../docs/stm32-spi-ota.md)에서 포트별 라우팅·속도·캡처, 출고 준비, 유선·무선 설치 절차를 확인할 수 있다.

Add-on의 직접 서비스 접점은 TP202·TP203(ROM USART3)과 J202(SWD)다. [서비스 핀맵과 플래시 절차](../docs/stm32-programming.md)

## HexCAN Base 부팅 검증 펌웨어

`hexcan-base`는 Base U104(ESP32-C6-MINI-1U-H4, 플래시 4 MB)용이다. 전원을 켜면 C6가 두 SPI 슬롯을 선택 해제하고 U111에 두 STM32의 리셋을 요청한다. USB Serial/JTAG 콘솔에서 `U111 verified`는 출력 래치·반전·방향 레지스터와 U111 포트까지 확인했다는 뜻이다. 이 이미지는 측정을 위해 두 슬롯을 리셋 상태로 유지한다. `U111 state unknown`이면 J201.11의 실제 전압은 알 수 없으며, Base EN을 리셋해 재검사한다. [진입점](hexcan-base/app/startup.c) · [측정 핀과 고장별 판정](../docs/slot-boot.md)

ESP-IDF v6.1.1 PowerShell에서 다음과 같이 빌드한다. 쓰기 대상은 HexCAN Base의 USB Serial/JTAG 포트다. 아래 Waveshare 보드와 핀맵이 다르다.

```powershell
Set-Location F:/dev/hexcan/firmware/hexcan-base
idf.py build
# 연결된 HexCAN Base의 실제 포트 번호로 PORT를 바꾼다.
idf.py -p PORT flash monitor
```

호스트의 C 컴파일러와 CMake로 레지스터 모델 및 I²C 파형 시험을 실행할 수 있다. 저장소 루트에서 실행한다.

```sh
cmake -S firmware/tests/slot_boot -B /tmp/hexcan-slot-boot-tests
cmake --build /tmp/hexcan-slot-boot-tests
ctest --test-dir /tmp/hexcan-slot-boot-tests --output-on-failure
```

## Waveshare 개발 환경

뷰어 앞·뒤 차축의 냉간 권장압 설정과 수신 로그에서 도너 진단 형식을 구분하는 방법은 [2W200 표시 설계](../docs/2w200-pdf-design.md)를 참조한다.

도너를 연결할 때는 [2W200 전체 CAN 기록과 바퀴 회전 대조](../docs/2w200-wheel-capture.md)의 PCAN·SocketCAN 명령을 사용한다.

현재 [COM3 수신기·COM4 페어링](espnow-mock/README.md), [서명된 C6 OTA](../docs/c6-ota.md), [2W200 신호 경로](../docs/2w200-gateway.md), [캐스퍼 EV 표시 제안](../docs/casper-ev-display-proposal.md), [통합 검증](../docs/casper-bench-results.md)을 참조한다. COM3은 기동 시 실제 도너 캡처 대기 상태이며 USB에서 `MOCK`를 선택하면 모의 데이터를 송신한다.

두 보드 모두 Waveshare ESP32-C6-Touch-AMOLED-1.8이며 ESP-IDF v6.1.1의 `esp32c6` 타깃을 사용한다. Windows PC에 Espressif Installation Manager로 SDK를 설치하고 VS Code에 Espressif ESP-IDF 확장 v2.3.0을 설치했다.

| 역할 | 포트 | USB 장치 식별자 | Windows 작업 폴더 |
| --- | --- | --- | --- |
| CAN UI 개발 | COM4 | `D4:05:92:B6:B4:F0` | `F:\dev\hexcan\firmware\tpms-viewer` |
| ESP-NOW 모의 송신기 개발 | COM3 | `D4:05:92:B7:54:7C` | `F:\dev\hexcan\firmware\espnow-mock` |

USB를 다시 연결해 포트가 바뀌면 장치 관리자에서 USB 장치 식별자를 대조하고 프로젝트의 `.vscode/settings.json`에 있는 `idf.port`를 갱신한다.

두 포트에서 `esptool flash-id`로 ESP32-C6 리비전 v0.2, USB Serial/JTAG, 16 MB 플래시를 확인했다. 두 예제 모두 ESP-IDF v6.1.1로 빌드했다. COM4에는 TPMS 뷰어를 설치하고 디스플레이와 터치 초기화를 확인했다. COM3 송신과 COM4 수신·화면 모델 갱신, 송신 중단과 복구를 두 실물 보드에서 확인했다. 화면 육안 확인과 손가락 터치는 미검증이다.

- COM4의 기본 앱은 [TPMS 뷰어](tpms-viewer/README.md)다. 화면 동작, CANView 참조 문서, 압력 품질 규칙과 수신 인터페이스를 해당 문서에 정리했다.
- COM3의 [ESP-NOW 모의 송신기](espnow-mock/README.md)는 채널 1에서 COM4에 네 바퀴 데이터를 보낸다.
- [CANView ESP-NOW·OTA 프로토콜](../docs/canview-protocols.md)에 원본 버전, ESP-NOW v1.3과 CVOTA002의 코드 위치, 검증 결과, C6 앱에 연결할 항목을 정리했다.

### 빌드와 플래시

바탕 화면의 `IDF_v6.1.1_Powershell` 바로가기를 실행하고 대상 폴더를 연다. 기존 PowerShell에서는 `. C:/Espressif/tools/Microsoft.v6.1.1.PowerShell_profile.ps1`로 환경을 활성화한다. 두 프로젝트 모두 `sdkconfig.defaults`에서 ESP32-C6와 USB Serial/JTAG 콘솔을 지정한다.

```powershell
Set-Location F:/dev/hexcan/firmware/tpms-viewer
idf.py build

Set-Location F:/dev/hexcan/firmware/espnow-mock
idf.py build
```

기존 보드 펌웨어를 교체할 때는 해당 프로젝트 폴더에서 아래 명령을 실행한다. 모니터는 `Ctrl+]`로 닫는다.

```powershell
# CAN UI 폴더
idf.py -p COM4 flash monitor

# ESP-NOW 폴더
idf.py -p COM3 flash monitor
```

## HexCAN 소스 구성

프로젝트 소스를 추가할 때는 아래 구조를 사용한다.

| 경로 | 용도 |
| --- | --- |
| `app/` | 애플리케이션 진입점과 실행 흐름 |
| `module/` | 하드웨어 독립 로직 |
| `interface/` | 하드웨어 서비스 인터페이스 |
| `bsp/` | 보드별 핀 매핑과 장치 연결 |
| `platform/<target>/` | MCU별 코드와 SDK 설정 |
| `middleware/` | 외부 미들웨어 |
| `docs/`, `tools/`, `tests/` | 펌웨어 문서, 빌드·디버깅 도구, 테스트 |

[메모리·큐 진단, ESP-NOW 구독 및 HIL 시험 절차](../docs/diagnostics-hil.md)

[NanoC6 웹 진단과 DBC 기반 Display 사용법](../docs/debug-signals.md)

## 3대 등록과 출고 전 검사

ESP-IDF Python 환경에서 USB Serial/JTAG 세 포트를 역할에 맞춰 지정한다. 아래 예시의 COM3는 Controller 역할을 맡은 시험용 mock이다. 실제 Base는 inspect에서 --fixture를 뺀다.

```powershell
python tools/station.py prepare --controller COM3 --display COM4 --debug COM8 --directory F:/private/new-set
python tools/station.py inspect --controller COM3 --display COM4 --debug COM8 --fixture
```

prepare는 새 비공개 폴더에 HCP2 이미지 세 개와 MAC·SHA-256 목록 station.json을 만든다. 자동으로 보드에 기록하지 않는다. 기존 등록 보드는 inspect만 실행한다. 신규 등록은 각 보드의 파티션 표에서 paircfg 위치와 크기를 확인하고 기존 등록 절차로 같은 세트의 해당 역할 이미지를 기록한다. prepare를 다시 실행하면 다른 키가 생긴다.

inspect는 세 USB를 동시에 열고 INFO로 모델, 역할, 레이아웃, 로컬 MAC과 세 노드, 부팅 확정, 서명 검증 설정 유무, 버전, 오류와 스택 여유를 확인한다. Debug에서 최대 18초 동안 두 대상의 버전이 일치하는 heartbeat를 기다린다. 서명 키 지문과 납품 버전은 별도로 대조한다. CAN 송신이나 설정 변경은 하지 않는다.

[표시 프로필과 VIEW](../docs/debug-signals.md) · [WIFIOTA와 설치 확인](../docs/c6-radio-update.md)

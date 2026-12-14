# HexCAN Debug 웹 진단과 Display 신호 화면

[진단·구독·HIL](diagnostics-hil.md)의 HCP2 등록과 [Controller 포트 설정](controller-capabilities.md)을 먼저 확인한다. NanoC6와 Display는 독립적으로 구독한다. Controller의 SPI 필터 기본값은 OFF다. 아래 0x5A0 데이터는 합성 벤치 예제이며 특정 차량의 CAN 정의와 무관하다.

## 5. NanoC6에서 로그 보기

기존 Debug 빌드에 sdkconfig.defaults.nanoc6를 사용한다. CONFIG_HEXCAN_DEBUG_M5STACK_NANOC6가 켜진 이미지에서만 웹 진단이 동작한다. 서명·등록·복구 방식은 기존 절차를 따른다.

1. Debug USB에서 HXLIVE DEBUG를 확인하고 `WEB ON`을 보낸다. HXWEB에 표시되는 20자리 일회 접속 암호로 HexCAN-Debug Wi-Fi에 한 대를 연결한다. 암호가 포함된 콘솔 출력을 공유하지 않는다.
2. 브라우저에서 `http://192.168.4.1/`을 연다. Debug 메모리, 두 피어의 상태와 최근 로그, 최신 CAN 메타데이터를 1초마다 확인한다. 11초가 넘은 행에는 Stale을 표시한다. 스트림을 보려면 USB에서 `CAN SUB 01 STD 5a0 7ff`를 별도로 보낸다.
3. `WEB OFF`로 닫는다. 열고 600초가 지나면 자동으로 접속을 끊는다. 다시 열면 암호가 바뀐다. CAN 구독은 별도로 `CAN OFF`로 해제한다.

ESP-NOW는 STA, 웹은 동일 채널 1의 SoftAP를 쓴다. 웹 태스크가 AP와 서버 수명 및 종료 재시도를 소유한다. 로그·샘플 콜백은 RAM의 최신 행을 교체한다. HTTP 태스크는 행별 복사 후 잠금 밖에서 응답한다. USB에는 전체 로그가 계속 출력된다. WebSocket /live는 Host와 Origin을 검사하고 완결된 단일 텍스트 문자 ?에만 응답한다. 웹에서 CAN 송신, 설정, OTA, 기상 명령은 받지 않는다. WPA2 로컬 AP 환경으로 HTTP 자체에는 TLS가 없다. 신뢰하는 벤치에서만 사용한다. 펌웨어 업데이트 서비스 모드와 진단 웹 모드는 별개다.

## 6. DBC에서 프로필 생성

동일 이름의 .dbc 파일과 .json 선택표를 준비한다. [예제 정의](../firmware/tpms-viewer/profile/bench.dbc)와 [선택표](../firmware/tpms-viewer/profile/bench.json)는 빌드 및 회귀 시험이 함께 사용한다. 저장소 루트에서 다음 명령으로 생성 결과를 미리 검토할 수 있다.

```sh
python firmware/tools/dbc_profile.py firmware/tpms-viewer/profile/bench.dbc firmware/tpms-viewer/profile/bench.json signal_profile.h
```

| 선택표 필드 | 의미 |
| --- | --- |
| message | DBC BO_의 10진수 ID. 확장 ID는 bit 31을 설정한다. |
| signal | SG_ 이름과 정확히 일치해야 한다. |
| port | A.HS1, A.HS2, A.FT, B.HS1, B.HS2, B.FT 중 하나 |
| timeout_ms | Display가 수신한 시각 기준 1~60000 ms |
| label | 카드 이름. 영문·숫자로 시작하는 최대 12자 |

1~8개 고정 위치 정수 신호를 선택한다. 1~32 bit Intel 및 Motorola, 부호 확장, 배율과 오프셋, 물리 범위, 단위(제한된 ASCII 8자)를 지원한다. FD 길이는 표준 길이만 허용한다. 선택한 메시지의 중첩 멀티플렉싱, SIG_VALTYPE_ 및 SG_MUL_VAL_ 확장 선언, 중복 메시지와 프레임 밖 비트는 거부한다. 모든 DBC 문법을 검증하지 않는다. [0|0]은 0만 유효하므로 사용 전에 범위를 확인한다. 체크섬, 카운터, 제조사별 결측 코드는 해석하지 않는다.

무선 구독 한 건으로 여러 ID를 받기 위해 공통 비트만 마스크로 남긴다. 포트별 후보가 많으면 불필요한 프레임도 대역폭을 쓰므로 Controller에서 필터를 좁힌다. 디코더는 정확한 포트·표준/확장·ID를 재확인하고 RTR과 에코를 무시한다. 길이 불일치와 범위 초과는 즉시 Invalid다. 세대가 달라지면 첫 샘플에서 이전 값을 초기화한다. 수신 갱신이 끊기면 만료 시점에 Stale로 바뀐다.

## 7. Waveshare Display

ESP-IDF 6.1.1에서 firmware/tpms-viewer의 기존 서명 빌드 옵션에 다음 CMake 선택을 추가한다. 프로필 경로는 확장자를 뺀 절대경로다. 프로젝트와 서명 대상 이름, 파티션 배치는 유지한다.

```sh
idf.py -D HEXCAN_SIGNAL_VIEWER=ON build
idf.py -D HEXCAN_SIGNAL_VIEWER=ON -D HEXCAN_PROFILE=/absolute/path/profile build
idf.py -D HEXCAN_SIGNAL_VIEWER=OFF build
```

첫 빌드에서 경로를 생략하면 bench가 선택된다. CMake가 경로와 선택을 캐시하므로 다른 프로필로 바꿀 때는 명시한다. 기본 OFF는 기존 검증용 화면이다. ON은 HCP2 Display 등록이 필요하다. 미등록·레거시 바인딩은 서비스 기동 실패로 처리하므로 설치 전에 등록을 확인한다.

Controller 독립 벤치에서 기존 설정을 기록하고 다음 순서로 예제 필터를 적용한다. GW APPLY는 편집 중인 전체 구성을 읽기 전용으로 적용하므로 전달 중인 장치에서 실행하지 않는다.

```text
GW FILTER A.HS1 OFF
GW FILTER A.HS1 ADD STD 5a0 7ff DATA RX
GW APPLY
GW STATUS
```

표준 ID 0x5A0에 길이 8, 데이터 `A0 0F FF 83 41 96 00 00`을 공급하면 400 V, −12.5 A, 25 C, 75 %가 표시돼야 한다. 마지막 수신에서 2초 후 숫자가 숨겨진다. 6번째 바이트를 C9로 바꾸면 Charge만 Invalid다. Sources는 포트와 S(표준) 또는 X(확장) 및 16진수 ID를 보여준다. 5~8개 신호는 Next page로 이동한다. USB 구독 명령은 자동 조건을 덮어쓴다. 재시작하면 빌드 프로필을 다시 구독한다.

콘솔은 샘플을 한 번만 소비하며 디코딩 후 스냅샷을 잠금 안에서 복사한다. LVGL 타이머는 200 ms마다 일관된 한 세대를 읽는다. UI에는 Waiting, Live, Invalid, Stale 네 상태가 있다. 무선 손실·지연 또는 스케일 오류를 고려해 이 화면은 진단에만 쓴다.

## 검증 범위

- GCC·Clang 호스트 시험은 DBC 오류, 탭 구분, Motorola 음수, 32비트 FD 경계, 소수점 상한, ID와 포트, 만료 및 세대 초기화를 검증한다. Node.js로 웹 렌더링·시간 초과·연결 종료를 시험하고 C 모의 HTTP 요청으로 Origin·프레임 검사를 확인한다.
- 빌드로 Controller, NanoC6 Debug, 범용 Display와 기존 Display의 링크를 확인한다. 서명 키와 바이너리는 저장소에 추가하지 않는다.
- 실물 검증은 남아 있다. 동일 채널에서 AP 재접속·자동 만료·OTA 동시 로그, 무선 손실과 큐 포화, 장시간 힙·스택 여유, AMOLED 카드 잘림과 터치, 실제 버스 입력과 계측기 대조를 확인한다.

## 12~14. 설정 관리와 PC 기록

```sh
python firmware/tools/gateway_config.py export --port COMx before.json
python firmware/tools/gateway_config.py import --port COMx before.json
python firmware/tools/gateway_capture.py --port COMx --output bench.jsonl
python firmware/tools/replay.py bench.jsonl --summary
python firmware/tools/replay.py bench.jsonl --speed 1
```

Controller USB의 GW PROFILE EXPORT는 편집 중인 V3 구성을 출력한다. 가져오기는 BEGIN(크기, CRC32), DATA(순차 오프셋, 최대 32 B), FINISH로 진행한다. 조각 사이 5초 제한, 전체 CRC 및 버전별 구조, 필터와 별칭을 검증한 후 초안을 교체한다. V1·V2에서 생략한 필드는 기존 호환 기본값으로 채운다. PC가 다시 내보내 원래 필드를 대조한다. CRC는 우발적 손상을 검출한다. 출처가 확인된 파일만 사용한다. 적용 전 바뀐 별칭의 SEND는 거부한다. 자동 저장과 송신 허가는 없다. GW STATUS에서 확인 후 GW APPLY로 읽기 전용 적용하고 필요할 때 GW SAVE로 저장한다.

모니터는 기존 수집 필터를 따르며 JSONL 파일을 1초마다 flush한다. Ctrl+C로 종료한다. replay.py는 동일 세션과 세대의 JSONL을 한 줄씩 읽어 원래 간격 또는 배속으로 표준 출력에 재생한다. 포트별 방향·ID 통계, 순번 누락 및 마지막 손실 상태는 표준 오류로 출력한다. CAN 송신 인터페이스를 열지 않는다.

웹에는 포트 6개의 최근 라우팅 마스크, 적용 모드·상태·필터와 Debug가 실제로 수신한 최근 ID 8개 및 FPS 추이가 추가된다. 포트 상태는 순환 로그를 사용하며 30초가 지나면 오래된 정보로 표시한다. 상태 번호 0~4는 OFFLINE, SCANNING, LOCKED, FAULT, AMBIGUOUS다. 그래프는 최근 32회 표본을 사용한다. 전체 관측 ID는 Controller USB의 GW IDS로 조회한다. 웹에 보인 ID만으로 버스에 다른 ID가 없다고 판단하지 않는다.

실물 NanoC6에서 Wi-Fi 접속 후 HTTP 200 및 13행 WebSocket 스냅샷을 확인했다. 동시에 두 ESP-NOW 구독도 유지됐다. 실제 Controller 포트 정보는 Base 장착 후 검증한다.

## 추가 DBC와 표시 설정

기본 파일 외에 dbc_profile.py의 `--extra body.dbc chassis.dbc` 또는 CMake의 `-D "HEXCAN_EXTRA_DBC=F:/dbc/body.dbc;F:/dbc/chassis.dbc"`로 추가한다. 여러 파일은 한 ID 공간을 공유한다. 같은 BO_ 번호가 있으면 먼저 분리한다. 다른 포트라는 이유로 같은 번호의 정의를 덮어쓰지 않는다.

* 한 메시지 안에서 부호 없는 Intel 1~16비트 선택자 M과 mN 분기만 지원한다. 선택자의 원시값이 N일 때만 해당 분기의 수신 시각과 값을 갱신한다. 다른 분기가 오면 이전 값은 만료 시간까지만 남는다.
* VAL_은 원시 정수 코드 기준으로 최대 32개를 표시한다. 이름은 영문·숫자·공백 및 _./- 조합 1~10자로 제한한다. 지원 밖의 정의는 빌드 전에 정리한다.
* 범용 Display USB에서 `VIEW 312 F`는 선택 파일의 3, 1, 2번만 순서대로 표시하고 단위가 C인 온도를 화씨로 환산한다. 네 신호 예제에서는 `VIEW 1234 C`로 돌아간다. 중복, 빈 목록, 없는 번호는 기존 설정을 유지하고 HXVIEW INVALID를 출력한다. 재시작하면 전체 기본 순서로 돌아간다. 표시 설정은 구독이나 SPI 필터에 영향을 주지 않는다.
* COM4에서 위 두 유효 명령과 `VIEW 11 F` 거부를 확인했다. 화면의 렌더링과 터치 판정은 별도로 실물 확인이 필요하다.

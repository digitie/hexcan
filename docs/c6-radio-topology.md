# HexCAN 3노드 무선 연결

HexCAN Controller와 HexCAN Display는 TPMS 텔레메트리를 교환한다. HexCAN Debug는 두 장치의 진단 로그를 USB로 전달하고 작업자가 선택한 한 장치에 서명된 업데이트를 중계한다. 세 장치는 같은 2.4 GHz 채널 1에서 동작한다. Debug가 꺼져 있어도 Controller–Display 연결에는 Debug의 승인이 필요하지 않다.

| 연결 | 양방향으로 허용한 패킷 | 로그 방향 |
| --- | --- | --- |
| HexCAN Controller ↔ HexCAN Display | CANView 텔레메트리, 세션 관리 | 이 연결에서 사용하지 않음 |
| HexCAN Debug ↔ HexCAN Controller | HXU1 업데이트. Debug가 제안·데이터·닫기를 보내고 Controller가 읽기·결과를 보낸다. | Controller → Debug |
| HexCAN Debug ↔ HexCAN Display | 같은 HXU1 절차. Debug에서 대상 하나를 선택한다. | Display → Debug |

HexCAN Debug는 **Seeed Studio XIAO ESP32C6**와 **M5Stack NanoC6**를 지원한다. 두 보드는 4 MiB 플래시와 USB-C를 사용한다. XIAO BSP는 GPIO3과 GPIO14를 Low로 두어 내장 세라믹 안테나를 선택한다. NanoC6의 고정 안테나 빌드는 이 GPIO 설정을 생략한다. [보드별 빌드와 페어링](c6-radio-update.md#최초-설치) · [Seeed XIAO ESP32C6](https://wiki.seeedstudio.com/xiao_esp32c6_getting_started/) · [M5Stack NanoC6](https://docs.m5stack.com/en/core/NanoC6)

## USB 페어링

ESP-IDF Python 환경에서 세 보드의 **Wi-Fi STA MAC**을 확인한다. 다음 PowerShell 예시는 실제 보드별 MAC을 각 변수에 넣은 뒤 저장소 루트에서 실행한다. 출력 디렉터리는 새 경로이며 저장소 밖에 있어야 한다.

```powershell
python -B firmware/tools/commission_pair.py "$env:LOCALAPPDATA/HexCAN/install-A" --controller-mac $ControllerStaMac --display-mac $DisplayStaMac --debug-mac $DebugStaMac
```

생성된 `controller.bin`, `display.bin`, `debug.bin`은 각각 **자기 보드**의 `paircfg` NVS 파티션에 유선으로 공급한다. 세 이미지 모두 0x6000바이트다. 플래시 오프셋은 대상 펌웨어의 파티션표를 따른다. 이미 설치된 2보드 벤치에는 기존 HCP1 이미지와 `--sender-mac`, `--viewer-mac` 형식을 계속 사용할 수 있다. HCP1은 기존 한 쌍의 텔레메트리와 HXU1을 유지하며 무선 로그를 발행하지 않는다. HCP1 두 장에 HCP2 한 장만 더하면 키와 역할이 맞지 않으므로 HCP2 전환 시 세 장을 한 번의 생성 결과로 공급한다. [생성기](../firmware/tools/commission_pair.py) · [NVS 판독](../firmware/components/hexcan_pair/binding.c)

HCP2의 `pair/binding`은 137바이트다. 첫 27바이트는 ASCII `HCP2`, 로컬 역할 1바이트(Controller=1, Display=2, Debug=3), 로컬 MAC 6바이트, 설치별 무작위 PMK 16바이트다. 뒤따르는 55바이트 레코드 두 개가 각각 상대 역할 1바이트, 상대 MAC 6바이트, LMK 16바이트, 애플리케이션 HMAC 키 32바이트를 보유한다. 장치가 자신의 실제 STA MAC과 로컬 레코드를 대조하고, 역할 중복·상대 MAC 중복·멀티캐스트 주소를 거절한다. Controller와 Display 양쪽에 같은 링크용 LMK와 HMAC 키를 공급하고, 나머지 두 링크에도 각각 독립 키를 공급한다. 한 설치의 하드웨어 PMK만 세 장치가 공유한다. 디렉터리에 저장한 NVS 이미지는 키 자료이며 설치별로 접근을 제한한다. 생성기는 장치명·MAC·출력 파일 해시만 표시한다.

## 패킷 처리와 로그 판독

무선 드라이버에는 피어 두 개를 암호화 유니캐스트로 등록한다. ESP-NOW CCMP를 사용하며 HXA1 호환을 위해 송신자 MAC과 전체 프레임의 HMAC-SHA256 앞 16바이트를 별도 증명 프레임으로 전달한다. 피어별로 최근 데이터와 증명을 매칭하며 최대 유효 시간은 400 ms다. ESP-NOW 콜백은 버퍼를 복사해 큐에 넣는다. 수신 태스크가 피어 인증·역할·메시지 방향을 확인한 뒤 CANView, HXU1, 진단 로그 큐로 나눈다. 업데이트 대상이 바뀌면 이전 피어의 대기 중 응답을 버린다. 압력 데이터와 진단 로그를 같은 응용 큐에서 꺼내지 않는다. [라디오 어댑터](../firmware/components/hexcan_pair/pair_radio.c) · [HXU1 방향 검사](../firmware/components/hexcan_pair/policy.h)

HXL1의 24바이트 헤더는 magic 4바이트, 송신 카운터 4바이트, 부팅 후 시간(ms) 8바이트, 이벤트 값 4바이트, 이벤트 종류 2바이트, 텍스트 길이 2바이트이며 정수는 little-endian이다. 이벤트 값은 이벤트 생산자가 정의한다. UTF-8 텍스트는 최대 96바이트다. Debug는 검증한 송신 피어로 장치명을 결정하므로 로그 문자열 안의 장치명에 의존하지 않는다. 두 장치의 uptime은 각자 부팅에서 시작한다. USB 수신 시각을 같이 보존하면 재부팅과 상대 시각 차이를 해석할 수 있다. 로그는 최선형 전송이며 중복이나 손실이 가능하다. 원격 로그의 존재만으로 trial 확정·업데이트 성공을 판정하지 않는다.

로그 발행 호출은 별도 앱 태스크에서 수행한다. 텍스트는 장치당 초당 최대 8건이고 송신 잠금이 이미 사용 중이면 건너뛴다. 구조화된 이벤트는 텍스트 빈도 제한과 별도로 송신을 시도한다. Debug 링크의 MAC 전송 실패 뒤에는 로그 송신을 5초간 쉬어 Debug가 분리된 상태의 채널 점유를 줄인다. OTA 읽기·응답에는 이 로그 제한을 적용하지 않는다. USB 서비스 암호, `paircfg`, 키 자료, 전역 SDK 출력 전체를 로그 소스로 연결하지 않는다. [공개 API](../firmware/components/hexcan_pair/include/pair_radio.h)

## ESP-NOW v2와 Wi-Fi 병행 후보

ESP32-C6에서 한 장치에 등록할 수 있는 피어는 최대 20개이며 암호화 피어 수는 기본 7개, 설정상 최대 17개다. HexCAN은 각 보드에 암호화 피어 두 개를 등록하므로 기본 설정으로 세 보드를 연결할 수 있다. [ESP-IDF v6.1.1 피어 등록](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32c6/api-reference/network/esp_now.html#add-paired-device)

| 경로 | 현재 상태와 검증 절차 |
| --- | --- |
| 현재 서비스 | 기존 CANView 프레임 한도 240바이트, HXU1은 32바이트 헤더와 최대 192바이트 데이터, HXA1 증명은 20바이트다. 기동 로그는 로컬 드라이버의 ESP-NOW 버전과 애플리케이션 한도를 따로 표시한다. |
| ESP-NOW v2 대형 프레임 | ESP-IDF v6.1.1 문서상의 v2 한도는 1470바이트이며 v1 한도는 250바이트다. v1 수신기는 250바이트 초과 v2 프레임을 잘라내거나 버릴 수 있다. 대형 프레임 전환 전 두 종단의 기능 협상, 재전송 비용, 수신 버퍼와 큐 용량을 함께 설계한다. 로컬 버전 출력만으로 상대의 기능을 판정할 수 없다. |
| Wi-Fi 병행 | 후속 후보는 ESP-NOW로 진단·서비스를 제어하고, 큰 본문은 동일 채널에 연 SoftAP/IP 링크로 전달한 뒤 같은 서명 검증기에 넣는 방식이다. 현재 AP 복구는 독립 서비스 모드다. C6의 AP와 STA는 같은 홈 채널을 공유하므로 외부 AP 로밍·스캔 중에는 고정 채널 텔레메트리에 영향이 생길 수 있다. |

기본 ESP-NOW PHY 비트레이트 1 Mbps, v2 최대 프레임 크기, Wi-Fi TCP 예시 수치는 이 장비의 OTA 처리량이 아니다. 송신 완료 콜백은 MAC 계층 결과이며 HXU1이 오프셋별 요청·응답과 최종 결과를 따로 확인한다. [Espressif ESP-NOW 규격 및 한도](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-reference/network/esp_now.html) · [C6 Wi-Fi 홈 채널](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c6/api-guides/wifi-driver/overview.html#home-channel)

PC와 XIAO를 USB로 연결할 수 있는 현재 구성에서는 XIAO가 두 피어를 계속 수신하면서 대상 하나에 파일을 중계한다. Wi-Fi 병행을 추가할 때는 해결할 병목에 따라 다음 두 구성을 따로 시험한다.

| 병행 후보 | 연결 및 운용 조건 | 검증할 효과 |
| --- | --- | --- |
| PC 무선 접속 | XIAO가 채널 1에서 인증된 SoftAP를 열고 PC가 접속한다. XIAO와 두 대상 사이는 기존 ESP-NOW를 사용한다. 유선 연결 없이 로그를 보고 파일을 공급할 수 있다. | 대상까지의 OTA 구간은 여전히 HXU1이다. PC 연결 중 두 대상의 로그 누락률·TPMS 지연을 측정한다. |
| 대상까지 IP 전송 | Debug가 인증된 ESP-NOW 요청으로 선택한 대상의 임시 서비스 링크를 연다. 같은 채널의 Wi-Fi로 서명 패키지를 스트리밍하고 대상은 기존 설치 검증기를 사용한다. 시간 초과·연결 해제·재부팅 시 임시 서비스를 닫는다. | 큰 이미지 전송 시간을 줄일 수 있는지, 전송 중 반대쪽 보드의 로그와 TPMS 갱신이 허용 범위인지 측정한다. |

두 후보 모두 후속 설계다. 대시보드 안의 Controller가 채널을 찾아다니거나 버튼 입력을 기다리지 않도록, 채널과 피어를 설치 전에 등록하고 서비스 개시 권한은 등록된 Debug에 둔다.

## 실물 인수 조건

1. 세 보드 기동 시 각 역할·MAC·ESP-NOW 버전과 서명된 릴리스를 기록한다. Debug를 분리한 상태와 연결한 상태에서 Display의 압력 갱신, 누락·오래된 데이터 표시를 대조한다.
2. Debug USB에서 Controller와 Display 로그를 동시에 수집한다. 한 종단만 재부팅했을 때 송신 역할·uptime·릴리스를 확인한다. 초당 8건을 넘는 로그는 텍스트 수신 누락과 텔레메트리 지연을 각각 기록한다.
3. 같은 서명 패키지 크기, 채널, USB 속도에서 대상별로 업데이트한다. 대상 선택, 잘못된 보드 패키지 거절, 전송 중단, trial 확인과 재부팅 후 릴리스를 기록한다. 고정 오프셋 요청 재시도 수, **실제 완료 바이트/경과 시간**, USB 읽기 대기와 무선 대기를 분리해 남긴다.
4. v2 또는 AP 병행 시험은 같은 위치·안테나에서 기존 서비스와 반복 비교한다. 설치 시간 외에도 업데이트 중 TPMS 최대 수신 간격, 두 로그의 누락, Debug 해제 후 복구 시간을 확인한다. XIAO와 세 번째 실물이 없는 시험 결과에는 실제 사용한 대체 보드와 연결 수를 명시한다.

호스트 회귀 시험은 HCP1/HCP2 바이트 형식, 링크별 키 분리, 잘못된 MAC, HXU1 역할별 허용 방향을 확인한다. 네이티브 C 컴파일러가 있는 환경에서 모든 항목을 실행할 수 있다. [시험](../firmware/tests/test_peer_topology.py)

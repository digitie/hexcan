# HexCAN 진단과 벤치 회귀 시험

## 1. 리셋 이후 첫 장애

Controller·Display가 HCP2로 등록되고 서명 OTA 서비스가 동작하면 Debug USB의 HXLOG에서 약 5초마다 메모리 상태를 읽는다. Debug 자체는 HEALTH로 조회한다. 무선 로그는 전달을 보장하지 않는다.

- mem은 내부 힙의 현재 여유/최대 연속 공간/최저 여유(B), stk는 감시 태스크의 최소 스택 여유(B), gap은 최대 feed 간격(ms), rst는 ESP 재시작 사유다. 16개까지 등록하고 feed 시 약 1초 간격으로 표본을 얻는다.
- err는 최초 1개를 재부팅까지 유지한다. 0 정상, 1 feed 5초 초과, 2 스택 512 B 미만, 3 최대 연속 공간 4096 B 미만, 4 등록 공간 부족이다. 리셋 직전 정지한 태스크는 다음 feed가 없어 표본이 남지 않을 수 있다.
- Controller의 GW STATUS에서 슬롯별 HEALTH를 확인한다. STM32는 초기 스택 아래 여유 RAM에 패턴을 기록한다. stack_free는 남은 패턴 길이의 추정치이며 gap_ms는 서비스 간 최대 간격이다. first는 1 스택 512 B 미만, 2 모드 불일치, 3 제어 임대 만료, 4 잠금 후 버스 오류다. 속도 후보 탐색 중 오류는 잠금 판단에만 사용한다.

## 2. 큐와 유실

별도 읽기 요청 0xfc와 응답 0xfd로 세대가 일치하는 슬롯을 조회한다. 활성 슬롯에서 송신 대기와 ID 조회가 없을 때 약 10초마다 전송한다. 만료·구버전·세대 불일치는 UNAVAILABLE이다. 진단 요청은 송신 임대를 연장하지 않는다.

QUEUE의 rx, tx는 현재/최대 개수다. 슬롯 RX 12칸은 포트가 공유하며 TX는 포트별 3칸이다. full은 RX 용량 부족, evicted는 경로 전달 우선으로 밀려난 캡처, expired는 RX 만료, tx_full과 tx_expired는 TX 부족과 만료, bus_lost는 하부 수신 유실이다. TXQ는 C6 송신 대기열이다. 재부팅 후 누적값과 시험 전후 증가분을 구분한다. Debug의 gw와 stm 로그는 포트·규칙·대기열을 순환하므로 동시에 취득한 스냅샷으로 해석하지 않는다.

## 3. 원본 CAN 구독

Controller에서 기존 GW FILTER 정책을 먼저 적용한다. 초기 OFF에서는 무선 원본도 없다. 같은 슬롯 바이패스, 교차 전달용 복사본, 에코와 ID 목록은 무선 구독으로 허용 범위를 넓힐 수 없다. Display와 Debug USB에서 각각 한 조건을 지정한다.

```text
CAN SUB 01 STD 590 7f0
CAN SUB 3f ANY 0 0
CAN OFF
```

앞에서부터 포트 비트맵(A.HS1부터 B.FT까지 비트 0~5), ANY/STD/EXT, ID, 마스크다. 숫자는 16진수다. LOCAL_OK는 현지 요청 접수다. HXCAN의 순서는 세대, 순번, Controller 누적 폐기, 원본 시간(µs), 포트 번호, 플래그(hex), ID(hex), 길이, 바이트열 또는 -, 수신측 누적 폐기다.

HXC1은 HCP2 피어와 HXA1 인증을 사용한다. 32 B 제어 패킷은 종류, 필터, 64비트 요청값과 응답값을 담는다. SUB → CHALLENGE → CONFIRM의 응답 제한은 500 ms, 갱신 2초, 임대 5초다. 동일 조건 갱신은 첫 새 데이터가 올 때 전환한다. OFF는 로컬에서 즉시 차단한다. 상대가 OFF를 받지 못해도 임대가 만료된다. 데이터는 48 B 헤더와 최대 64 B이며 다중 바이트 값은 little endian이다. 송신 큐는 피어별 6개, 수신은 8개다. 약 25 ms 이상 간격으로 피어별 하나씩 처리하고 각 측 대기 200 ms를 넘으면 버린다. OTA·기상 트래픽 직후 500 ms는 스트림을 억제한다. 고속 버스 전체를 무손실 기록하는 용도로 쓰지 않는다.

## 4. 자동화

```sh
python3 firmware/tools/hil.py host --out /tmp/hexcan-host
python firmware/tools/hil.py hardware --out bench-results --controller COMx --debug COMy
```

호스트는 CMake 3.22 이상, C 컴파일러와 Python 3으로 두 CTest 묶음을 빌드한다. CI는 GCC·Clang으로 실행하고 JSON과 JUnit XML을 보관한다. CFLAGS의 UBSan은 CMake 빌드에 적용한다. 별도 컴파일하는 Python 시험은 각 스크립트 옵션을 사용한다.

실물은 pyserial, 두 Add-on, 서명·등록된 세 C6, 안정된 전원과 독립 벤치가 필요하다. COMx와 COMy는 실제 포트명으로 바꾼다. 기동·탐색·첫 진단 수집 후 실행한다. GW STATUS와 HEALTH만 보내며 설정이나 송신 권한을 바꾸지 않는다. 약 11초 이상 간격으로 일치하는 두 세대와 6포트 RO, TX 없음, 손실 변화 없음, 세 장치의 정상 메모리 로그를 요구한다. SCANNING도 허용하므로 물리 수신 성공을 증명하지 않는다. 포트 열기 시 USB 어댑터의 리셋 동작에 유의한다. 실제 CAN 전달, 전류, 전원 차단, OTA 동시 부하, 무선 거리와 지연은 별도 계측한다.

호스트 성공 시에도 hardware는 not_run이다. 장비 누락과 불완전 응답은 실물 모드에서 실패로 종료한다. 이번 검증은 호스트 회귀 및 C6 세 이미지·STM32 주차/실버스/루프백 빌드까지 수행했다. 실물 HIL은 미실시다.

[NanoC6 웹 진단과 DBC 기반 Display 사용법](debug-signals.md)

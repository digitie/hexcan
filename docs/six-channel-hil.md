# HexCAN Controller 6채널 입고 시험

목표는 Base와 Add-on 두 장을 조립한 뒤 각 포트에서 받은 데이터가 STM32, SPI, C6, USB를 지나 PC까지 정확하게 도착하는지 확인하는 것이다. 자동 판정에서 실물과 모의 실행은 같은 USB 명령 순서와 검사 함수를 사용한다.

## 1. 장비 없이 점검

저장소 루트에서 Python 3으로 실행한다. 결과는 새 파일에만 기록한다.

```sh
python3 firmware/tools/six_hil.py simulate --out classic-sim.json --rounds 600
python3 firmware/tools/six_hil.py simulate --fd --out mixed-sim.json --rounds 600
python3 firmware/tools/test_six_hil.py
```

six_sim.py는 가상 시간을 사용해 USB 명령 응답과 모니터 출력을 만든다. JSON의 hardware는 not_run이다. 실제 펌웨어의 CAN 필터·전달·큐 시험은 별도로 `python3 firmware/tools/hil.py host --out /tmp/hx-host`에서 실행한다.

## 2. 독립 벤치 준비

* 차량과 분리된 전용 벤치에서 시험한다. 기존 동작과 저장하지 않은 편집 설정을 중단해도 되는 장비만 사용한다. 다른 콘솔과 송신 프로그램을 닫고 외부 트래픽을 멈춘 뒤 두 Add-on을 함께 콜드 부팅한다. 현재 main의 Controller와 STM32를 사용한다. 각 슬롯의 기존 장애와 누적 손실이 0이어야 한다.
* Linux 호스트에 Controller USB 콘솔과 서로 연결되지 않은 SocketCAN 송신 채널 여섯 개를 준비한다. 포트 순서는 아래 표와 같다. 각 선로에 **송신기와 별도로 정상 모드에서 ACK하는 노드**를 하나씩 연결한다. RO Controller나 listen-only 분석기는 ACK하지 않는다. ACK 노드의 주기 송신은 끈다. FT 포트에는 FT 물리 계층에 맞는 장비를 사용한다. 각 선로의 배선·종단·전원은 보드 및 장비 사양에 맞춘다.
* Linux의 채널 이름과 속도를 사전 설정한 뒤 `ip -details -statistics link show`로 각 인터페이스의 UP 상태와 오류를 확인한다. 도구가 OS 인터페이스 설정을 바꾸지 않는다. HS FD 시험 시 송신기와 ACK 노드 모두 FD 및 BRS를 지원해야 한다. USB 콘솔은 115200으로 연다.

| 예시 인터페이스 | 실제 커넥터의 포트 | Classic | --fd 혼합 | 표준 ID |
| --- | --- | --- | --- | --- |
| can0 | A.HS1 | 500 kbit/s | 500 kbit/s · 2 Mbit/s | 620 |
| can1 | A.HS2 | 500 kbit/s | 500 kbit/s · 2 Mbit/s | 621 |
| can2 | A.FT | 125 kbit/s | Classic 유지 | 622 |
| can3 | B.HS1 | 500 kbit/s | 500 kbit/s · 2 Mbit/s | 623 |
| can4 | B.HS2 | 500 kbit/s | 500 kbit/s · 2 Mbit/s | 624 |
| can5 | B.FT | 125 kbit/s | Classic 유지 | 625 |

## 3. 실물 실행

```sh
python3 -m venv /tmp/hx-venv
. /tmp/hx-venv/bin/activate
python -m pip install 'python-can>=4.3,<5' pyserial
python firmware/tools/six_hil.py hardware --isolated-bench --controller /dev/ttyACM0 --channels can0 can1 can2 can3 can4 can5 --out classic.json
python firmware/tools/six_hil.py hardware --isolated-bench --controller /dev/ttyACM0 --channels can0 can1 can2 can3 can4 can5 --fd --out mixed.json
```

1. STOP으로 기존 동작을 중단하고 모니터를 끈다. 기본값에서 여섯 포트를 고정 속도 RO, 경로 없음, SPI 전체 수신으로 적용한다. ARM과 SAVE는 사용하지 않는다.
2. 12초 뒤 두 슬롯의 상태와 6개 포트의 LOCKED/RO, 속도, 필터, 장애·손실을 확인한다. HEALTH가 갱신 중이면 최대 세 번 재조회한다. 실패하면 외부 시험 프레임을 보내지 않는다.
3. MON ALL 이후 매 회 여섯 채널에 한 개씩 전송하고 약 100 ms 동안 출력을 읽는다. 기본 60회, 범위 6~600회다. ID는 표준과 확장 0x18FF0000~5를 교대로 쓴다. 데이터는 실행별 난수 4바이트, 포트 번호, 형식, 16비트 순번(LE) 및 채움 바이트다. HS 혼합 시험은 Classic 8 B, FD 12 B, FD+BRS 64 B를 순환한다.
4. 마지막 1.3초를 추가 수집하고 모니터를 끈다. 11초 뒤 상태를 다시 확인한다. 각 포트의 RX 증가량, 모니터 개수, ID·형식·내용·순서가 모두 일치하고 전체 USB 순번이 연속이어야 한다. 세션, 세대, 부팅 ID, C6 시각 범위와 포트별 HXLOSS도 검사한다.
5. 종료 시 STOP, MON OFF, DEFAULTS, APPLY로 기본 RO 및 SPI OFF로 복귀한다. 원래 편집 상태는 사라지고 NVS 저장본은 유지된다. USB 단절이나 강제 종료로 cleanup이 없으면 외부 송신을 중단하고 연결 복구 후 위 네 명령에 GW 접두사를 붙여 순서대로 실행한다.

## 4. 판정과 한계

종료 코드 0, passed=true, hardware=passed, cleanup=defaults_ro 및 여섯 counts를 확인한다. 실패 시 JSON의 error와 before, capture, after 중 수집된 부분을 보관한다. 포트 불일치는 채널 순서, RX 부족은 타이밍·ACK·오류 카운터, USB 순번 누락은 큐와 콘솔 부하 순으로 확인한다. 실물 최초 실행 시 별도 분석기로 버스별 파형과 무송신도 대조한다.

이번 시뮬레이션은 Classic 3,600개와 혼합 3,600개를 통과했다. 회귀 시험은 잘못된 상태·세대·카운터, 세션 혼입, 순번 오류, 포트 교환, 데이터·플래그 변조, 첫·끝 누락, USB 분할과 송신기 중단을 다룬다. 실제 Base와 두 Add-on에서의 결과는 아직 없다. 고정 속도 수신 검사이므로 자동 감지, 포화 처리량, 물리 TX와 바이패스, 전원 전환은 따로 검증한다.

# 95800-2W200 도너 CAN 현장 기록

이 도구는 2W200 접속점의 전용 Classic CAN 채널 한 개에서 어댑터가 전달한 **전체 ID**를 기록한다. 현장 작업자는 같은 PC에서 바퀴와 방향을 표시하고 실제 회전수를 입력한다. 분석기는 원본을 다시 읽어 0x1F1·0x386·0x387의 DLC별 수신 간격과 표시 구간 중 네 바퀴 필드의 변화를 출력한다. USB CAN 어댑터만으로 현장 기록이 가능하다. COM3는 시험용이다. [수집기](../firmware/tools/wheel_capture.py) · [분석기](../firmware/tools/wheel_report.py) · [후보 신호의 근거](2w200-dm-evidence.md)

## 연결과 시작

1. 도너 차량의 연식·시장, 장착된 수신기 라벨 또는 ECU 식별 자료, **수신기 하네스의 측정점**, 어댑터·채널을 기록한다. `--specimen`에 이 기록이나 사진의 식별자를 넣는다. OBD 측정은 별도 파일로 남긴다. 기존 버스의 종단은 유지한다. 독립 벤치에서 송신 노드와 수동 로거만 있으면 ACK가 없어 재시도가 생길 수 있으므로 ACK를 담당한 노드 유무도 기록한다.
2. 이 PC의 전용 Python은 `$env:LOCALAPPDATA/HexCAN/wheel-capture/Scripts/python.exe`이다. 새 PC에서는 Python 3.10 이상 가상환경에 `python -m pip install python-can==4.6.1 uptime`을 실행한다. Windows PCAN-USB에는 PEAK 드라이버와 PCAN-Basic이 필요하다. 다른 프로그램에서 해당 채널을 닫는다. Linux는 실제 CAN 장치와 JSON 출력을 지원하는 iproute2를 사용한다. [PCAN 백엔드](https://python-can.readthedocs.io/en/v4.6.1/interfaces/pcan.html)
3. **도너 접속점에서 독립 확인한 bitrate**를 설정한다. 아래 500000은 명령 예시다. 수집기는 새 파일을 만들며 기존 파일이 있으면 중단한다. 아래 명령은 저장소 루트에서 실행한다.

Windows PCAN 예시

```powershell
$py = "$env:LOCALAPPDATA/HexCAN/wheel-capture/Scripts/python.exe"
& $py -B firmware/tools/wheel_capture.py dm-run01.jsonl --interface pcan --channel PCAN_USBBUS1 --bitrate 500000 --specimen "DM lab-01 / label-photo-01 / 2W200 harness / ignition on"
```

Linux SocketCAN 예시. 도구를 실행하기 전에 **전용 어댑터**를 listen-only로 준비한다.

```sh
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 500000 listen-only on
sudo ip link set can0 up
ip -details -statistics link show can0
python firmware/tools/wheel_capture.py dm-run01.jsonl --interface socketcan --channel can0 --bitrate 500000 --specimen "DM lab-01 / label-photo-01 / 2W200 harness"
```

PCAN은 사용 가능 상태와 지원 bitrate를 검사한다. 채널 초기화 전에 listen-only 프리셋 성공과 값을 확인하고, 초기화 후 실제 listen-only 및 전체 필터 개방 상태를 읽는다. SocketCAN은 이미 UP인 Classic CAN 장치에서 bitrate, listen-only, 컨트롤러 정상 상태와 loopback 비활성을 확인한다. 수집기는 CAN 전송 API를 호출하지 않는다. 실행 중 다른 프로그램이 인터페이스 설정을 바꾸지 않게 한다. [공유 어댑터 코드](../firmware/tools/donor_bridge.py) · [PEAK listen-only 계약](https://www.peak-system.com/documentation/API/PCAN-Basic.Net/html/3e5e1a2d-b990-4cc6-9908-001585cd3871.htm)

## 실제 회전 표시

표시할 바퀴가 정지한 상태에서 첫 줄을 입력하고 Enter를 누른다. 시작 표본을 얻도록 잠깐 정지한 뒤, 휠의 기준 마크나 독립 회전계로 **실제 회전수**를 센다. 바퀴가 멈춘 후 종점 표본을 확보하고 둘째 줄을 입력한다. 정방향은 차량 전진 때 바퀴가 도는 방향이다.

```text
begin FL forward
end 3
begin FL reverse
end 2.5
```

FL·FR·RL·RR의 두 방향을 각각 반복한다. 다른 바퀴가 같이 돌면 이를 독립 관측해 작업 기록에 남긴다. 한 번에 한 바퀴만 도는 조건을 확보하기 어려우면 그 구간으로 바퀴 순서를 단정할 수 없다. `quit` 또는 Ctrl+C로 종료한다. 종료 시 열린 구간은 원본의 `unfinished_turn`에 남고 비교 대상에서 빠진다. 기동·정차·입력 소실 때도 전체 로그는 계속 기록한다.

## 원본과 판독

```powershell
& $py -B firmware/tools/wheel_report.py dm-run01.jsonl > dm-run01-report.json
$r = Get-Content -Raw dm-run01-report.json | ConvertFrom-Json
$r.targets.'0x386'
$r.turns[0] | ConvertTo-Json -Depth 10
```

| 결과 | 읽는 방법 |
| --- | --- |
| 원본 JSONL | `session`에 장치·측정점·시계 출처, `frame`에 ID·길이·payload·Rx/IDE/FD/RTR/error와 시각, `turn`에 바퀴·방향·회전수 및 시작·끝, `end`에 기록 건수를 보존한다. `dlc`는 python-can이 전달한 길이다. 백엔드가 Classic 원시 DLC 9~15를 보고하면 DLC를 보존하고 8바이트 payload를 기록하며 후보 신호 해석에서 제외한다. 드라이버가 정규화한 길이로는 물리 DLC 코드를 복원할 수 없다. |
| `inventory`, `targets` | inventory는 미지 ID와 플래그 조합까지 모두 센다. targets는 표준 Classic RX 데이터만 집계한다. 각 ID에서 같은 DLC가 연속된 구간의 수신 간격을 ms로 표시한다. p95는 nearest rank이며 표본 1건 이하는 간격 없음이다. 동일 시각은 0 간격으로 집계하고, 시각 역행은 별도 계수하고 해당 간격을 제외한다. |
| `turns[].reference`, `host_coverage` | 같은 PC의 단조 시계에서 Enter 시점과 `recv` 직후 프레임 시점을 비교해 시작 포함·끝 제외로 배정한다. 주기는 어댑터 또는 커널이 보고한 `bus_ns`로 계산한다. 실물 로그의 `host_minus_bus_ms`는 PC epoch와 백엔드 시각 차의 범위다. 시계 오차·USB/OS 대기열·작업자가 마크를 입력하는 지연이 크면 구간 경계를 다시 확인한다. |
| `candidate_speed_kmh_min_max` | 0x1F1/DLC 8은 DM VBOX 후보, 0x386/DLC 8은 Classic DBC 후보로 각 구간의 FL·FR·RL·RR 최솟값과 최댓값을 출력한다. 선택한 휠의 변화와 나머지 세 휠을 함께 대조한다. |
| `candidate_pulse_by_dlc` | 0x387은 6·8바이트 표본을 분리해 첫 네 바이트의 첫값·끝값·관측 증감을 각 바퀴 후보별로 보여준다. 6바이트에서만 byte 4의 2비트 방향 코드별 횟수를 표시한다. 정·역방향 마크와 비교해 코드 의미를 검증한다. 동일 코드가 양쪽에서 관측되면 방향을 식별할 수 없다. |

회전당 값은 기본적으로 비워 둔다. 별도로 입증한 **허용 간격**과 **바퀴당 최대 raw 변화율**이 있으면 `--max-gap-ms`와 `--max-raw-per-second`를 함께 준다. 분석기는 모듈로 256의 인접 최단차를 더하고 독립 회전수로 나눈다. 시작·끝 여백이나 중간 간격이 한도를 넘는 경우, 최대 변화량이 간격당 128 이상인 경우, 8비트 카운터 범위의 절반인 raw 차이 128, 변화율 위반, DLC 혼합, 시각 이상, 미종료 파일은 배율 판단에서 제외한다. 실물 시계 오차·대기열이 허용 간격보다 크면 역시 제외한다. `pulse_ratio_exclusions`와 각 바퀴의 `ambiguous_128`·`rate_violations`로 사유를 확인한다. 출력 수치는 **표시한 1회전당 각 후보 바이트의 변화량**이다. 체크섬, 도너 승인 배율 또는 실제 위치 학습 성공을 의미하지 않는다.

원본과 보고서의 SHA-256을 함께 보관한다. 중단 파일에 온전한 줄만 남았으면 `end: null`로 부분 분석한다. 깨진 줄 또는 건수 불일치는 오류로 처리한다. 어댑터가 전달하지 못한 프레임은 원본에 나타나지 않는다. SocketCAN 전후의 `ip -details -statistics link show can0`와 PCAN 드라이버의 수신 오류·초과 상태를 별도 보관한다. 파일의 0건만으로 도너 버스에 그 ID가 없다고 확정할 수 없다.

## COM3와 호스트 시험

저장된 COM3 로그는 표준 Python만으로 다시 분석할 수 있다. 아래 한도는 이 합성 입력용이다.

```sh
python firmware/tools/wheel_report.py firmware/espnow-mock/tests/wheel-capture-com3.jsonl --max-gap-ms 25 --max-raw-per-second 600
```

COM3 release 3에서 네 바퀴 × 두 방향의 모의 회전을 실행했다. 실제 USB 응답은 0x386/DLC 8과 0x387/DLC 6 각각 24건이다. 여덟 구간 모두 가상 수신 간격은 20 ms였고, 회전당 raw 변화는 표시 바퀴에서 정방향 +10·역방향 −10, 다른 세 바퀴에서 0이었다. payload는 보드 응답에서 기록했다. 시각과 회전 표시는 호스트의 시나리오 값이다. COM3가 출력하지 않는 0x1F1은 0건으로 보고됐다. 0x1F1의 실제 입력 처리 경로는 별도 호스트 표본에서 네 바퀴 값을 대조했다. [COM3 원본](../firmware/espnow-mock/tests/wheel-capture-com3.jsonl) · [호스트 시험](../firmware/tests/test_wheel_capture.py)

실기 재현은 COM3 시리얼 모니터를 닫고 ESP-IDF Python으로 `python -B firmware/espnow-mock/tests/wheel_capture_hil.py new-com3.jsonl`을 실행한다. PCAN·SocketCAN 기동 검사와 전체 프레임 보존 회귀 시험은 수집용 환경에서 `python -B firmware/tests/test_wheel_capture.py`로 실행한다. 2W200 실물, 물리 CAN 어댑터의 listen-only 전기 동작, 실제 회전과의 동기는 후속 현물 검증 항목이다.

수집한 파일에서 `donor_evidence`의 TPMS 방송·진단 응답·추가 입력 후보를 판독하는 방법은 [2W200 설계 및 로그 판독](2w200-pdf-design.md)에 있다.

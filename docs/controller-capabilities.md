# HexCAN Controller 6채널 CAN 게이트웨이

물리 포트는 `A.HS1`, `A.HS2`, `A.FT`, `B.HS1`, `B.HS2`, `B.FT`다. Add-on 두 장에서 세 포트씩 제공한다. 각 포트의 모드, 속도, 프레임 형식, 별칭과 전달 대상을 따로 설정한다. 서로 다른 외부 버스에서 같은 CAN ID가 들어와도 기록에는 물리 출처가 남는다.

| 기능 | 동작 |
| --- | --- |
| 독립 RO/RW | 기본 RO에서 FDCAN bus monitoring과 물리 TX 차단을 사용한다. RW는 설정에 저장할 수 있으며, 실제 활성화는 로컬 `GW ARM`과 포트의 물리 송신 인터록을 요구한다. |
| 단방향·양방향 전달 | 단방향의 목적 포트 또는 양방향의 양쪽 포트를 RW로 지정한다. 같은 슬롯은 STM에서 전달하고, 슬롯 간은 C6가 제한 큐로 중계한다. 포트별 프레임 캡처를 병행할 수 있다. |
| HS CAN FD | HS 4포트가 Classic, FD(최대 64바이트), FD+BRS를 지원한다. FT 2포트는 저속 fault-tolerant Classic 포트다. [TCAN1044A-Q1](https://www.ti.com/lit/ds/symlink/tcan1044a-q1.pdf) · [TJA1055](https://www.nxp.com/docs/en/data-sheet/TJA1055.pdf) |
| 속도·FD 자동 감지 | 포트별 RO에서 후보 타이밍을 전환하고 유효 프레임으로 잠금을 결정한다. Classic, FDF, BRS 관측을 구분한다. 공칭 속도가 잠겨도 BRS 트래픽을 얻기 전에는 BRS 데이터 속도가 미확정일 수 있다. 무트래픽은 SCANNING, 여러 후보가 성립하면 AMBIGUOUS로 표시한다. 둘 다 수동 속도를 설정할 수 있다. [STM32G4 FDCAN bus monitoring](https://www.st.com/resource/en/reference_manual/rm0440-stm32g4-series-advanced-armbased-32bit-mcus-stmicroelectronics.pdf#page=1962) |
| 포트 매핑 | 임의 두 포트의 30개 방향쌍 중 필요한 방향을 지정한다. 포트 별칭은 콘솔에서 물리 이름처럼 사용할 수 있다. 여러 출력으로 분기할 수 있으며, 세 포트 이상 순환하는 구성은 거절한다. 외부 연결도 의도한 포트마다 독립 CAN 세그먼트여야 한다. |

## 콘솔 설정

DUAL에서도 J105 UART0을 쓸 수 있다. J104 USB 콘솔은 별도 빌드 설정으로 선택한다. Base와 양쪽 Add-on을 게이트웨이 프로토콜이 포함된 빌드로 올린다. 기존 Base 빌드 디렉터리를 재사용할 때는 `CONFIG_COMPILER_OPTIMIZATION_SIZE=y`를 적용해야 새 서명 이미지가 기존 OTA 파티션에 들어간다. 기존 `CAN SLOTS`와 `STM INFO`를 장착과 릴리스 확인에 사용한다.

| 명령 | 동작 |
| --- | --- |
| `GW PORT <port> <RO\|RW> <nominal\|AUTO> <data\|AUTO\|-> <CLASSIC\|FD\|BRS\|AUTO>` | 편집 중 프로필의 포트를 바꾼다. 숫자 단위는 bit/s다. CLASSIC·FD는 data에 `-`를 사용한다. |
| `GW NAME <port> <alias\|->` | 최대 12자의 영문·숫자·밑줄·하이픈 별칭을 지정하거나 제거한다. |
| `GW DONOR <port\|OFF>` | TPMS Display에 사용하는 물리 수신 포트 하나를 편집한다. 별칭을 입력하면 해당 물리 포트를 저장한다. 기본은 OFF다. |
| `GW LINK <source> <destination> <UNI\|BI\|OFF>` | 두 포트 간 전달 방향을 설정한다. 목적 포트를 먼저 RW로 설정한다. 해당 포트를 다시 RO로 편집할 때는 먼저 그 포트로 향하는 경로를 제거한다. 입력이 허용하는 최대 프레임 형식을 출력에서도 지원해야 한다. HS→FT는 양쪽을 CLASSIC으로 설정한다. |
| `GW APPLY` / `GW ARM` | APPLY는 편집 중인 타이밍을 RO로 적용한다. ARM은 해당 설정의 RW와 전달 경로를 요청한다. 필요한 포트가 없거나 적용에 실패하면 송신 권한을 해제한다. |
| `GW STOP` / `GW STOP <A\|B>` | 전체 또는 슬롯의 게이트웨이를 중지한다. 교차 슬롯 전달 관계가 있으면 두 슬롯을 중지한다. |
| `GW SAVE` / `GW LOAD` / `GW DEFAULTS` | 편집 중인 프로필을 NVS에 저장하거나, 저장본 또는 기본값을 편집 상태로 가져온다. 부팅 시 저장본이나 기본 프로필을 RO로 적용한다. 기본 프로필은 HS의 공칭 속도·형식과 FT의 공칭 속도를 자동 감지하고, SPI 모니터링은 전 포트 OFF다. |
| `GW STATUS` | 포트별 편집 설정과 실제 모드·타이밍·필터·감지 상태, 관측한 Classic(0x01)·FD(0x02)·BRS(0x04), 수신·송신·손실과 TPMS 수신 `wanted`·`applied`를 조회한다. |
| `GW IDS <port> [cursor]` | STM32가 관측한 CAN ID를 포트별로 최대 24개 조회한다. 첫 페이지는 커서를 생략한다. |
| `GW MON ALL` / `GW MON <port> [port ...]` / `GW MON OFF` | 전체 또는 선택한 포트의 호스트 캡처 출력을 시작하거나 중지한다. |
| `GW SEND <port> <STD\|EXT> <CLASSIC\|FD\|BRS\|RTR> <hex-id> <hex-data\|->` | 로컬 콘솔에서 프레임 한 건을 요청한다. RTR이면 마지막 인수는 요청 길이 0~8이다. `QUEUED`는 Base 큐 접수이며, 원격 ECU 수신 성공은 독립 분석기로 확인한다. |

HS 공칭 후보는 125k·250k·500k·1M, BRS 데이터 후보는 1M·2M·4M이다. FT 공칭 후보는 50k·100k·125k다. 수동 속도도 동일한 후보를 사용한다. AUTO 형식으로 설정하면 Classic/FD 프레임을 함께 관찰할 수 있다. BRS 속도가 확정되기 전 HS AUTO 형식은 RO를 유지한다. Classic 전용 버스는 CLASSIC, BRS를 쓰지 않는 FD 버스는 FD를 선택하고 공칭 속도를 AUTO로 둘 수 있다. 두 포트가 속도가 다른 독립 버스라도 양쪽 링크의 형식과 타이밍이 유효하면 프레임을 전달할 수 있다. 수신한 ESI는 캡처와 전달 프레임에 보존한다. 실제 송신 ESI에는 출력 FDCAN의 error-passive 상태도 반영된다. [STM32G4 RM0440 Tx buffer ESI](https://www.st.com/resource/en/reference_manual/dm00355726.pdf#page=1971)

아래 예는 A.HS1↔A.HS2를 양방향으로 연결하고 B.HS1의 Classic 트래픽을 B.FT에 복제한다. 두 FT 포트도 각각 독립적으로 사용할 수 있다.

```text
GW NAME A.HS1 upstream
GW NAME A.HS2 downstream
GW PORT upstream RW 500000 2000000 BRS
GW PORT downstream RW 500000 2000000 BRS
GW PORT B.HS1 RO AUTO - CLASSIC
GW PORT B.FT RW 125000 - CLASSIC
GW LINK upstream downstream BI
GW LINK B.HS1 B.FT UNI
GW APPLY
GW STATUS
GW SAVE
GW ARM
```

각 출력 포트는 물리 점퍼·래치 상태와 감지 결과가 유효해야 RW가 된다. 자동 속도로 송신할 포트는 APPLY 후 STATUS를 통해 감지 상태를 확인하고 트래픽이 이어질 때 ARM한다. 두 슬롯의 적용 응답은 순서대로 확인하며, 일부 슬롯이 거절하면 이미 적용된 슬롯도 중지한다. 워치독, 슬롯 재기동·SPI 단절, 게이트웨이 중단 후에는 실제 RW와 전달 권한을 새로 확인한다. STM에서 송신 오류나 래치 불일치를 검출하면 해당 슬롯을 RO로 돌린다. 독립된 반대 슬롯은 유지되며 교차 슬롯 경로로 묶인 경우 함께 중지한다. `GW ARM`으로 명시적으로 다시 허가한다. OTA로 슬롯을 점유하려면 해당 슬롯의 송신 권한을 해제한다.

## TPMS 수신 포트

Controller의 HCP2 페어링에 HexCAN Display를 등록하고, Controller C6와 도너 측 Add-on에 이번 변경이 포함된 펌웨어를 함께 올린다. 예시는 도너를 A.HS2에 연결한 경우다. 실제 접속점의 비트율을 알면 `AUTO` 대신 해당 값을 입력한다.

```text
GW PORT A.HS2 RO AUTO - CLASSIC
GW FILTER A.HS2 OFF
GW FILTER A.HS2 ADD STD 593 7FF CLASSIC RX
GW FILTER A.HS2 ADD STD 7DE 7FF CLASSIC RX
GW DONOR A.HS2
GW APPLY
GW STATUS
GW SAVE
```

`GW APPLY`는 전체 포트를 RO로 적용한다. `GW STATUS`의 `wanted`는 편집한 포트이고 `applied`는 적용 당시 할당한 포트다. 수신 가능 여부는 해당 슬롯의 `active`와 포트의 `LOCKED`로 확인한다. 도너 슬롯이 빠져 있으면 적용 결과가 `OFF`일 수 있으며, 연결 후 `GW APPLY`를 다시 실행한다. `GW DONOR OFF`와 `GW APPLY`로 수신 출처를 해제한다. v1 프로필의 도너 선택은 OFF다. v2는 기존 도너 포트를 복원하고 SPI 필터는 OFF로 시작한다. 이 새 저장 형식은 이전 Controller 펌웨어에서 자동 복원할 수 없다. 이전 버전으로 돌아갈 계획이면 갱신 전 `GW STATUS`로 설정을 기록한다. [TPMS 수신 처리](2w200-pdf-design.md#controller의-수동-수신)

## 원본 기록과 처리량

```powershell
python -B firmware/tools/gateway_capture.py --port COM7 --activate-ro --seconds 60 --output capture.jsonl
python -B firmware/tools/gateway_capture.py --port COM7 --channel A.HS1 --format candump --output hs1.log
```

`COM7`은 예시다. 전체 원본을 기록하려면 먼저 콘솔에서 `GW FILTER ALL ALL`과 `GW APPLY`로 전체 구독을 적용한다. `--activate-ro`는 편집 프로필을 RO로 적용하고 운영 중인 전달을 해제한다. 필터 설정은 편집 프로필을 따른다. 활성 게이트웨이와 함께 기록하려면 이 옵션을 생략한다. JSON Lines는 물리 포트·세션·순번·프로필 세대·C6 수신 시각·STM 시각·표준/확장 ID·RTR·FD/BRS/ESI·전체 데이터와 손실을 담는다. 두 슬롯의 STM 시간은 각각 부팅 기준이다. 슬롯 간 비교에는 공통 C6 수신 시간과 별도 지연 측정치를 사용한다. candump 형식의 시간은 Controller 부팅 후 경과 시간이다. SPI/STM/호스트 처리량 한계를 넘는 경우 큐 손실 또는 호스트 순번 누락을 확인한다. 속도 탐지 중 잠금 전 수신한 프레임도 모니터의 누락 통계에 들어간다. 새 Add-on은 STM 모니터 큐에서 100 ms 이상 기다린 프레임을 모든 CAN ID에서 폐기하고 포트의 `rx_lost`를 올린다. CAN 포트 간 동일 슬롯 전달은 이 모니터 큐를 통하지 않는다.

정상 슬롯 SPI의 실제 20 MHz는 방향당 원시 2.5 MB/s다. 하나의 SPI2를 두 소켓이 교대로 사용하고, 고정 크기 블록과 상태 조회가 처리량에 반영된다. 같은 슬롯의 직접 전달은 슬롯 SPI 왕복을 사용하지 않는다. [슬롯 SPI 설계](slot-spi.md) 슬롯을 넘는 전달과 호스트 캡처는 제한 큐를 쓰며, 실물 부하 시험에서 보장 가능한 지연·손실 범위를 정한다.

## 포트별 CAN ID 목록

```text
GW IDS B.HS2
GW IDS B.HS2 154
```

두 번째 명령의 `154` 자리에는 앞 페이지에 나온 `next`를 입력한다. `next=2112`는 마지막이다. 각 줄은 포트, `STD` 또는 `EXT`, 16진 CAN ID와 `rx`·`tx` 관측 여부를 담는다. `boot`가 바뀌면 STM이 재시작한 것이므로 첫 페이지부터 다시 읽는다. 조회 중 `revision`이 바뀌면 이미 읽은 페이지에 새 ID나 방향이 추가됐을 수 있다. 같은 `boot`·`revision`으로 읽은 페이지들을 사용하면 한 시점의 목록을 얻는다. 구형 Add-on, 응답 지연, 슬롯 점유 상태에서는 `UNAVAILABLE`을 반환한다.

STM32는 정상 수신한 ID를 SPI 모니터 큐에 넣기 전에 기록한다. 일반 게이트웨이 활성 여부와 `GW MON`, SPI 선별 규칙에 의존하지 않는다. 송신 ID는 FDCAN 전송 완료가 관측된 경우에만 기록하며, 격리된 내부 루프백은 제외한다. 부팅 후 누적 목록을 포트마다 STM32 RAM에 유지한다. 표준 11비트 ID 2,048개를 모두 담고, 확장 ID는 처음 관측한 64개를 유지한다. 추가 확장 ID가 들어오면 `overflow=1`을 표시한다. CAN 컨트롤러가 디코딩하지 못했거나, FIFO 포화·재설정으로 펌웨어가 읽지 못한 프레임은 목록에 남지 않을 수 있다.

C6는 요청이 있을 때만 슬롯 SPI로 페이지를 읽는다. 조회는 CAN 프레임을 발생시키거나 송신 권한을 갱신하지 않는다. [슬롯 조회 계약](stm32-can-spi.md#포트별-can-id-조회)

## SPI로 내보낼 CAN 프레임 필터

STM32는 물리 포트가 지원하고 현재 타이밍으로 읽을 수 있는 표준·확장 CAN 프레임을 ID 필터 없이 수신해 포트별 ID 목록과 속도·형식 감지에 반영한다. 유효한 프레임의 같은 슬롯 전달은 STM32가 직접 처리한다. SPI 모니터 큐에는 **포트의 구독 규칙에 맞는 프레임 또는 활성 교차 슬롯 경로에 필요한 프레임**을 넣는다. 두 조건에 모두 맞아도 한 번만 넣는다. 동일 STM32의 전달에는 SPI 필터나 모니터 큐 용량이 영향을 주지 않는다. 활성 바이패스는 출력 포트가 지원하는 모든 유효 ID를 처리한다. 최초 기동은 RO이고 경로 설정과 `GW ARM`이 송신을 활성화한다. 기존 물리 TX 인터록과 형식·타이밍 검사는 모든 CAN 송신에 적용한다.

| 명령 | 동작 |
| --- | --- |
| `GW FILTER <port\|ALL> ALL` | 지정 포트 또는 여섯 포트의 규칙을 비우고 모든 유효 프레임을 구독한다. |
| `GW FILTER <port\|ALL> OFF` | 규칙을 비우고 구독을 해제한다. 기본 설정이다. 교차 슬롯 전달에 필요한 프레임은 SPI를 통과한다. |
| `GW FILTER <port> ADD <STD\|EXT> <hex-id> <hex-mask> [ANY\|CLASSIC\|FD\|BRS\|DATA\|RTR] [ANY\|RX\|ECHO]` | 포트를 선택 모드로 전환하고 최대 네 규칙 중 하나를 추가한다. 하나라도 맞으면 구독에 포함한다. 형식과 출처의 기본값은 ANY다. CLASSIC은 Classic 데이터 프레임, FD는 BRS 사용 여부와 관계없이 FD 프레임이다. DATA는 RTR 플래그가 없는 데이터 프레임이다. |

마스크의 1은 해당 비트를 비교하고 0은 무시한다. 표준 ID의 `7FF`는 정확히 한 ID, `7F0`은 마지막 16진수 한 자리를 무시한다. 예를 들어 `590 7F0`은 `0x590`부터 `0x59F`까지 선택한다. 표준과 확장 ID는 숫자가 같아도 별도로 지정한다.

다음은 TPMS의 두 ID를 빌려 공통 필터를 검증하는 예제다.

```text
GW FILTER ALL OFF
GW FILTER A.HS2 ADD STD 593 7FF CLASSIC RX
GW FILTER A.HS2 ADD STD 7DE 7FF CLASSIC RX
GW APPLY
GW MON A.HS2
GW IDS A.HS2
GW STATUS
```

A.HS2에서 `0x123`을 함께 재생하면 `GW IDS`에는 세 ID가 모두 나온다. 호스트 캡처에는 선택한 두 ID만 나온다. 필터에 빠진 `0x123`에 같은 슬롯 내 활성 경로가 있으면 STM32가 그 포트로 직접 전달한다. 교차 슬롯 활성 경로가 있으면 전달용으로 SPI에 올리되 호스트 캡처에는 구독 조건을 다시 적용한다. `GW DONOR`는 TPMS 입력 포트를 고르는 설정이다. 선택 모드에서 Display까지 확인하려면 위의 두 규칙을 해당 포트에 추가한다.

필터는 편집 중인 프로필에 저장되며 `GW APPLY` 또는 `GW ARM` 시 설정 세대와 함께 적용된다. `GW SAVE`로 저장한다. 첫 부팅, `GW DEFAULTS`, 필터 항목이 없던 v1·v2 저장본에는 모두 OFF를 사용한다. 필터가 저장된 v3 프로필은 기존 설정을 복원한다. 새 v3 저장본을 읽으려면 이번 Controller 펌웨어가 필요하다. 적용 시 이전 세대의 대기 프레임을 비운다. 구형 Add-on에도 모든 포트가 ALL이면 기존 명령 길이로 동작한다. 그 슬롯에 명시한 필터를 적용할 수 없으면 `NOT_APPLIED`를 출력하고 현재 적용을 중단한다. ALL로 다시 지정해 적용하면 기존 원본 수신 모드로 돌아간다. 부팅 직후부터 SPI에 CAN 원본을 싣지 않으려면 Controller와 Add-on 양쪽에 이번 정책이 반영된 펌웨어가 필요하다. 구형 Add-on은 초기 SNAPSHOT에 Classic 원본을 실을 수 있다.

`GW MON`은 호스트 캡처 포트를 고르며, `GW MON ALL`은 여섯 포트의 구독 결과를 출력한다. 포트의 전체 원본이 필요하면 먼저 `GW FILTER <port> ALL`을 프로필에 적용한다. 적용 없이 모니터 설정만 바꿀 때는 활성 게이트웨이 권한에 손대지 않는다. `GW STATUS`의 `filtered`는 해당 적용 세대에서 SPI 큐에 넣지 않은 수이며, 큐 포화나 만료를 집계하는 `rx_lost`와 구분한다.

현재 SPI는 NSS당 한 방향에 520바이트를 교환한다. 필터는 큐에 넣는 프레임과 ESP32 처리량을 줄인다. 같은 빈도로 폴링하면 선로 전송 바이트 수는 유지된다. 실물 검증에서는 양쪽 Add-on의 혼합 Classic/FD 트래픽 아래에서 큐 손실, 교차 슬롯 지연, SPI 교환 횟수와 선로 바이트 수를 비교한다. [슬롯 SPI 트랜잭션](slot-spi.md#정상-앱-트랜잭션)

### 교차 슬롯 전달 우선순위

STM32는 포트 세 개가 공유하는 12개 저장 공간을 유지하고 1바이트 인덱스 12개로 전달용과 캡처 전용 순서를 관리한다. POLL은 교차 슬롯 전달용부터 응답당 최대 세 프레임을 꺼낸다. 각 그룹 안에서는 들어온 순서를 지킨다. 두 그룹을 합친 출력에서는 STM 시각이 앞뒤로 바뀔 수 있다. 원래 수신 순서를 분석할 때는 슬롯별 STM 시각을 사용한다.

큐가 가득 차면 만료된 항목부터 회수한다. 새 전달용 프레임이 들어오면 가장 오래된 캡처 전용 항목을 밀어내고 해당 원본 포트의 `rx_lost`를 올린다. 12개가 모두 전달용이면 새로 들어온 프레임을 버린다. 전달이 계속 밀리면 캡처 전용 프레임은 만료되거나 밀려날 수 있다. 기존 100ms 만료, 같은 STM32의 직접 전달, ID 수집 및 SPI 응답 형식은 그대로 적용한다.

### NanoC6 Debug 진단

페어링된 HexCAN Debug의 USB `HXLOG`에서 Controller의 `gw` 로그를 확인한다. 기존 Debug 텍스트 수신기를 사용한다. Controller는 `GW MON`과 독립적으로 최소 250ms 간격을 두고 슬롯별 요약, 세 포트 상태, 세 포트 규칙을 순회한다. 비활성 슬롯과 규칙이 없는 포트의 규칙 차례는 건너뛴다. 한 바퀴는 최소 3.5초이며 포트별 규칙은 한 바퀴에 하나씩 돌아가며 표시한다. 다른 무선 로그와 경합하면 일부 줄이 누락될 수 있다.

```text
gw: B g=8 q=3/8 pk=8 full=7 exp=5 rej=2
gw: B.HS1 MATCH/2 rx=230 tx=80 rl=1 tl=0 f=90
gw: B.HS1 g=8 rule=1 id=00000123/000007ff flags=00/01 src=0
```

- `g`는 설정 세대다. `q`는 전송 중인 요청을 제외한 C6 목적 슬롯 TX 대기 수와 용량이다. `pk`는 최대 대기 수, `full`은 큐 포화 거절, `exp`는 전송 시작 전 만료, `rej`는 STM 송신 요청의 비정상·거절 응답이다. 이 누적치는 C6 재부팅 시 초기화된다. 로컬 `GW STATUS`의 `HXGW TXQ`에서도 대기열을 조회한다. 전체 `dropped`에는 권한 거절과 중단 시 폐기 등도 포함된다.
- 포트 이름 뒤에 적용 중인 필터 모드와 규칙 수가 나온다. `rx/tx`는 STM 수신·송신 접수 누계, `rl/tl`은 STM 수신·송신 손실, `f`는 적용 세대의 필터 제외 수다. `rl`은 캡처 축출·만료 등 여러 원인을 합산하므로 실제 교차 전달 손실을 확정하려면 양쪽 버스 캡처를 대조한다.
- `id`와 `flags`는 각각 16진수 값/마스크다. flags의 비트 0~3은 IDE, RTR, FD, BRS다. `src` 0/1/2는 각각 ANY/RX/ECHO다.

### CAN 필터 호스트 시뮬레이션

공용 필터 시험은 표준 ID 2,048개를 `0x590/0x7F0` 규칙과 대조한다. 표준·확장 ID 구분, Classic·FD·BRS·RTR, 64바이트 FD, RX·ECHO, 네 규칙의 OR 결합, 잘못된 규칙도 검사한다.

STM32 시험은 슬롯 A와 B를 각각 실행해 슬롯마다 48라운드 동안 세 포트에 총 144프레임을 넣는다. HS1에는 표준·확장 Classic, 64바이트 BRS, RTR을 번갈아 넣고 전부 같은 슬롯 HS2로 전달한다. HS2는 RX와 ECHO를 섞는다. FT의 확장 Classic은 상대 슬롯 HS1로 가는 별도 경로에 태운다. `MATCH`에서는 HS1의 표준 Classic 데이터만 구독하고 HS2는 OFF, FT는 ALL로 둔다. 모의 시간 1ms 또는 16ms마다 큐를 끝까지 비운다. 같은 모의 시각에 응답당 최대 세 프레임을 최대 네 응답으로 읽고 빈 응답을 확인한다. 개별 SPI 교환 시간은 모델 범위 밖이다.

| 큐 비우기 간격 | 필터 | SPI 응답 프레임 | 필터 제외 | 큐 포화 손실 | 같은 슬롯 전달 |
| --- | --- | ---: | ---: | ---: | ---: |
| 1ms | ALL | 144 | 0 | 0 | 48 |
| 1ms | MATCH | 60 | 84 | 0 | 48 |
| 1ms | OFF | 48 | 96 | 0 | 48 |
| 16ms | ALL | 36 | 0 | 108 | 48 |
| 16ms | MATCH | 36 | 84 | 24 | 48 |
| 16ms | OFF | 36 | 96 | 12 | 48 |

표는 슬롯 하나당 결과이며 A와 B에서 동일했다. 1ms 모의 조건의 OFF에서 SPI로 넘어간 48건은 모두 교차 슬롯 전달용이었다. 16ms 조건에서 교차 슬롯 전달용 FT 프레임 손실은 우선순위 적용 전 ALL 36건, MATCH 21건, OFF 12건에서 적용 후 모두 12건으로 줄거나 유지됐다. 나머지 손실은 캡처 전용이다. 모든 경우에 18개 고유 RX ID를 목록에서 읽었다. SPI 응답의 그룹별 순서, 출처, 데이터와 타임스탬프도 대조했다.

C6 시험은 실제 SPI 수신 콜백에 프레임을 넣고 USB 캡처 큐와 교차 슬롯 송신 요청을 기록한다. 구독 OFF와 규칙 불일치 시 교차 슬롯 전달을 유지하고, 구독 일치가 전달과 겹치면 캡처 큐에 한 번 넣는다. ECHO 재전달 차단, `GW MON` 선택, USB 캡처 큐 포화, 이전 세대·잘못된 슬롯·유효하지 않은 프레임도 확인한다.

저장소 루트에서 GCC 또는 GNU 옵션을 지원하는 Clang, CMake 및 Python 3로 실행한다. 아래 명령은 공용 필터 시험 한 개와 STM32·C6 시험 세 개를 실행한다. STM32 모델은 CAN 수신과 송신 지점을 대체하고 POLL 명령 처리기를 직접 호출한다. RX 목록은 실제 목록 코드로 확인한다. 실제 SPI 전송 시간과 목적 CAN 버스의 송신 완료는 실물 인수에서 측정한다.

```sh
cmake -S firmware/tests/canview -B /tmp/hexcan-can-filter-common
cmake --build /tmp/hexcan-can-filter-common
ctest --test-dir /tmp/hexcan-can-filter-common -R can-filter-match-matrix --output-on-failure
cmake -S firmware/stm32-addon/tests -B /tmp/hexcan-can-filter-stm
cmake --build /tmp/hexcan-can-filter-stm
ctest --test-dir /tmp/hexcan-can-filter-stm -R can_filter -V
```

### 6채널 동시 부하와 장애 주입

두 STM32 게이트웨이 인스턴스에 1초 동안 Classic 프레임당 125비트를 가정해 트래픽을 넣는다. 각 슬롯은 HS1·HS2 500 kbit/s, FT 125 kbit/s로 설정한다. HS1은 같은 슬롯 HS2로, FT는 반대편 HS2로 전달한다. 부하율은 HS2의 자체 수신과 같은 슬롯 전달, 반대편 전달을 1:2:1로 합친 목표치다. FT 입력률은 이 목표치와 같고 HS1 입력률은 절반이다. 필터는 ALL이다.

| 목표 부하 | 큐 비우기 간격 | 슬롯별 RX | SPI로 꺼낸 수 | 같은 슬롯 접수 | 교차 접수/시도 | 최대 모의 대기 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 25% | 2ms | 1,000 | 1,000 | 500 | 250/250 | 0ms |
| 25% | 16ms | 1,000 | 752 | 500 | 250/250 | 12ms |
| 50% | 2ms | 2,000 | 2,000 | 1,000 | 500/500 | 0ms |
| 50% | 16ms | 2,000 | 756 | 1,000 | 500/500 | 14ms |
| 90% | 2ms | 3,600 | 3,600 | 1,800 | 900/900 | 1ms |
| 90% | 16ms | 3,600 | 756 | 1,800 | 752/900 | 15ms |

동일 모의 시각에 큐를 끝까지 읽고 상대 STM의 TX 명령으로 제출한다. 0ms는 같은 모의 틱에 제출했다는 뜻이다. C6 스케줄링, SPI 교환 비용, CAN 중재·비트 스터핑·ACK는 제외하며 모의 TX는 즉시 접수한다. 실제 처리량과 지연은 실물에서 측정한다.

장애 시험은 12건 중 캡처 1건만 축출되는 경우, 32비트 시계 래핑과 100ms 만료, RX 오류, TX 허용 신호 소실, 300ms 임대 만료, 전원 소실 후 이전 세대 거절과 RO 복귀를 검사한다. 기존 SPI·IRQ·워치독 모델과 버스오프·TX 게이트 검사를 함께 실행한다.

```sh
ctest --test-dir /tmp/hexcan-can-filter-stm -R stm32_six_channel_load -V
ctest --test-dir /tmp/hexcan-can-filter-stm --output-on-failure
```

## 소프트웨어 검증

- SPI 필터 회귀시험은 ID·마스크 및 프레임 종류, ID 목록 독립성, 구형 응답의 명시 필터 거절, 설정 세대 전환, 교차 슬롯 프레임 중복 제거를 확인했다. SPI 큐를 채운 상태에서도 동일 슬롯의 비구독 프레임을 직접 전달했다. Controller DUAL 서명과 STM32 일반·루프백 빌드가 통과했다.
- Controller OFF/A/B/DUAL 서명 빌드, STM32 물리·내부 루프백 ARM 빌드를 확인했다. DUAL 서명 이미지가 기존 0x120000 앱 파티션에 들어간다.
- 호스트에서 30개 방향과 15개 왕복 구성의 정책을 검사했다. C6 SPI 슬롯 모델은 18개 슬롯 간 방향과 64바이트 FD 전달, 응답 유실, 오래된 송신 폐기와 양쪽 슬롯의 상태를 검증했다.
- STM 모델은 같은 슬롯 전달, 자동 감지의 무트래픽·후보 충돌·새 근거 확인, 직접 FD 송신, 케이블 단절을 모의한 송신 권한 만료를 검증했다. Python 캡처 시험은 FD·RTR·손실·세션 경계를 확인했다. 실물 파형과 부하 수치는 아래 인수 시험에 남아 있다.

## 실물 인수

- 독립 분석기와 두 Add-on으로 여섯 포트의 독립 RO·RW를 검증한다. RO에서 TXD·ACK·오류 프레임, RW에서 목적 버스의 실제 수신을 확인한다. 기본 점퍼가 개방된 포트는 RW를 거절해야 한다.
- 30개 방향쌍과 15개 양방향 조합을 대조한다. 같은 ID·데이터를 두 물리 버스에서 동시에 송신해 서로 다른 원본을 보존하는지 확인한다. 포화, ACK 없음, 단선, 버스오프와 한 슬롯 재부팅에서 오래된 송신이 복구 후 재생되지 않는지도 확인한다.
- HS 네 포트에서 Classic/FD/BRS, 0~64바이트 길이, 자동 후보별 잠금·무트래픽·희소 프레임을 검증한다. 서로 다른 비트율의 포트 네 개를 동시에 구동하고 독립 캡처와 데이터·타임스탬프·유실을 대조한다.
- C6만 재시작하거나 활성 슬롯이 빠졌을 때 저장 프로필의 타이밍 복원과 명시적 재허가 조건을 확인한다. 교차 슬롯과 동일 슬롯의 지연·손실을 따로 기록한다.

[메모리·큐 진단, ESP-NOW 구독 및 HIL 시험 절차](diagnostics-hil.md)

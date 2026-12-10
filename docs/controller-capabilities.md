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
| `GW SAVE` / `GW LOAD` / `GW DEFAULTS` | 편집 중인 프로필을 NVS에 저장하거나, 저장본 또는 기본값을 편집 상태로 가져온다. 저장된 타이밍은 부팅 시 RO로 복원한다. 기본 프로필은 HS의 공칭 속도·형식과 FT의 공칭 속도를 자동 감지한다. |
| `GW STATUS` | 포트별 편집 설정과 실제 모드·타이밍·감지 상태, 관측한 Classic(0x01)·FD(0x02)·BRS(0x04), 수신·송신·손실과 TPMS 수신 `wanted`·`applied`를 조회한다. |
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
GW DONOR A.HS2
GW APPLY
GW STATUS
GW SAVE
```

`GW APPLY`는 전체 포트를 RO로 적용한다. `GW STATUS`의 `wanted`는 편집한 포트이고 `applied`는 적용 당시 할당한 포트다. 수신 가능 여부는 해당 슬롯의 `active`와 포트의 `LOCKED`로 확인한다. 도너 슬롯이 빠져 있으면 적용 결과가 `OFF`일 수 있으며, 연결 후 `GW APPLY`를 다시 실행한다. `GW DONOR OFF`와 `GW APPLY`로 수신 출처를 해제한다. 이전 프로필을 읽으면 도너 선택은 OFF이며, 다시 저장할 때 도너 필드를 포함한다. 이 새 저장 형식은 이전 Controller 펌웨어에서 자동 복원할 수 없다. 이전 버전으로 돌아갈 계획이면 갱신 전 `GW STATUS`로 설정을 기록한다. [TPMS 수신 처리](2w200-pdf-design.md#controller의-수동-수신)

## 원본 기록과 처리량

```powershell
python -B firmware/tools/gateway_capture.py --port COM7 --activate-ro --seconds 60 --output capture.jsonl
python -B firmware/tools/gateway_capture.py --port COM7 --channel A.HS1 --format candump --output hs1.log
```

`COM7`은 예시다. `--activate-ro`는 캡처를 시작하기 전에 편집 프로필을 RO로 적용하고 운영 중인 전달을 해제한다. 활성 게이트웨이와 함께 기록하려면 이 옵션을 생략한다. JSON Lines는 물리 포트·세션·순번·프로필 세대·C6 수신 시각·STM 시각·표준/확장 ID·RTR·FD/BRS/ESI·전체 데이터와 손실을 담는다. 두 슬롯의 STM 시간은 각각 부팅 기준이다. 슬롯 간 비교에는 공통 C6 수신 시간과 별도 지연 측정치를 사용한다. candump 형식의 시간은 Controller 부팅 후 경과 시간이다. SPI/STM/호스트 처리량 한계를 넘는 경우 큐 손실 또는 호스트 순번 누락을 확인한다. 속도 탐지 중 잠금 전 수신한 프레임도 모니터의 누락 통계에 들어간다. 새 Add-on은 STM 모니터 큐에서 100 ms 이상 기다린 프레임을 모든 CAN ID에서 폐기하고 포트의 `rx_lost`를 올린다. CAN 포트 간 동일 슬롯 전달은 이 모니터 큐를 통하지 않는다.

정상 슬롯 SPI의 실제 20 MHz는 방향당 원시 2.5 MB/s다. 하나의 SPI2를 두 소켓이 교대로 사용하고, 고정 크기 블록과 상태 조회가 처리량에 반영된다. 같은 슬롯의 직접 전달은 슬롯 SPI 왕복을 사용하지 않는다. [슬롯 SPI 설계](slot-spi.md) 슬롯을 넘는 전달과 호스트 캡처는 제한 큐를 쓰며, 실물 부하 시험에서 보장 가능한 지연·손실 범위를 정한다.

## 포트별 CAN ID 목록

```text
GW IDS B.HS2
GW IDS B.HS2 154
```

두 번째 명령의 `154` 자리에는 앞 페이지에 나온 `next`를 입력한다. `next=2112`는 마지막이다. 각 줄은 포트, `STD` 또는 `EXT`, 16진 CAN ID와 `rx`·`tx` 관측 여부를 담는다. `boot`가 바뀌면 STM이 재시작한 것이므로 첫 페이지부터 다시 읽는다. 조회 중 `revision`이 바뀌면 이미 읽은 페이지에 새 ID나 방향이 추가됐을 수 있다. 같은 `boot`·`revision`으로 읽은 페이지들을 사용하면 한 시점의 목록을 얻는다. 구형 Add-on, 응답 지연, 슬롯 점유 상태에서는 `UNAVAILABLE`을 반환한다.

STM32는 정상 수신한 ID를 SPI 모니터 큐에 넣기 전에 기록한다. 일반 게이트웨이 활성 여부와 `GW MON`, 앞으로 추가할 SPI 선별 규칙에 의존하지 않는다. 송신 ID는 FDCAN 전송 완료가 관측된 경우에만 기록하며, 격리된 내부 루프백은 제외한다. 부팅 후 누적 목록을 포트마다 STM32 RAM에 유지한다. 표준 11비트 ID 2,048개를 모두 담고, 확장 ID는 처음 관측한 64개를 유지한다. 추가 확장 ID가 들어오면 `overflow=1`을 표시한다. CAN 컨트롤러가 디코딩하지 못했거나, FIFO 포화·재설정으로 펌웨어가 읽지 못한 프레임은 목록에 남지 않을 수 있다.

C6는 요청이 있을 때만 슬롯 SPI로 페이지를 읽는다. 조회는 CAN 프레임을 발생시키거나 송신 권한을 갱신하지 않는다. [슬롯 조회 계약](stm32-can-spi.md#포트별-can-id-조회)

## SPI로 내보낼 CAN 프레임 선별 설계

현재 FDCAN은 CAN ID별 수신 필터를 설정하지 않는다. Add-on은 타이밍이 잠긴 포트에서 유효한 프레임을 모니터 큐에 넣고, C6가 받은 뒤 GW MON의 포트와 TPMS 예제의 ID를 검사한다. 모니터 응답은 최대 3프레임이다. [FDCAN 설정](../firmware/stm32-addon/platform/stm32g473/board.c) · [STM 수신 큐](../firmware/stm32-addon/app/gateway.c) · [C6 캡처](../firmware/base-c6/main/gateway_console.c)

1. **필터 위치.** STM32에서 속도·형식 감지와 기존 게이트웨이 전달 대상을 평가한 뒤, SPI 모니터 큐에 넣기 직전에 선별한다. 공통 비교 로직은 MCU 독립 게이트웨이 코드에 두고 C6는 소비자 설정을 합친다. 우선 FDCAN 수신 동작, RO/RW, 동일 슬롯 전달과 TX 인터록을 유지한다.
2. **구독 규칙.** 포트별로 전체 · 선택 · 없음 상태를 둔다. 선택 규칙은 표준/확장 ID를 구분하고 ID·마스크와 필요 시 Classic/FD, 데이터/RTR, 수신/송신 에코를 지정한다. 이미 설정한 교차 슬롯 경로에 해당하는 프레임은 캡처 상태와 무관하게 SPI로 올린다. 진단 수집이나 다른 앱의 구독과 겹칠 때도 원본 프레임은 한 번만 올린다. 전체 기록 모드는 필요한 포트의 구독을 전체로 전환한다.
3. **적용과 관측.** C6가 한 세대의 규칙을 보내고 STM32의 수락을 확인한 뒤 활성화한다. 전환 시 이전 규칙으로 큐에 들어간 프레임을 새 규칙의 결과로 처리하지 않는다. 미지원 Add-on 또는 적용 거절은 표시하고 기존 캡처 동작을 유지한다. 의도적으로 제외한 프레임 수를 큐 포화·만료로 잃은 프레임 수와 따로 집계한다.
4. **SPI 부하 검증.** 현재 NSS 한 번당 양방향 520바이트를 교환한다. 필터는 고정 크기 블록의 유효 데이터 밀도, 큐 압력, C6 처리량에 영향을 준다. 같은 횟수로 폴링하면 선로에서 클록하는 바이트 수는 유지된다. SPI 점유율을 낮추는 다음 단계는 제어·상태 응답 기한을 확보한 뒤 데이터 폴링을 조절하거나 가변 길이 전송을 검토하는 것이다. [슬롯 SPI 트랜잭션](slot-spi.md#정상-앱-트랜잭션)

검증은 양쪽 Add-on에 혼합 Classic/FD 트래픽을 재생해 진행한다. 다른 포트의 동일 ID, 표준/확장 ID 충돌, 전체 기록 중 교차 슬롯 전달, 구독 전환과 큐 포화를 시험한다. 필터 전후의 SPI 트랜잭션 수·선로 바이트 수·큐 손실·교차 슬롯 지연을 각각 비교한다. TPMS의 A.HS2 표준 Classic `0x593`·`0x7DE`를 공통 필터의 예제 구독으로 사용한다.

## 소프트웨어 검증

- Controller OFF/A/B/DUAL 서명 빌드, STM32 물리·내부 루프백 ARM 빌드를 확인했다. DUAL 서명 이미지가 기존 0x120000 앱 파티션에 들어간다.
- 호스트에서 30개 방향과 15개 왕복 구성의 정책을 검사했다. C6 SPI 슬롯 모델은 18개 슬롯 간 방향과 64바이트 FD 전달, 응답 유실, 오래된 송신 폐기와 양쪽 슬롯의 상태를 검증했다.
- STM 모델은 같은 슬롯 전달, 자동 감지의 무트래픽·후보 충돌·새 근거 확인, 직접 FD 송신, 케이블 단절을 모의한 송신 권한 만료를 검증했다. Python 캡처 시험은 FD·RTR·손실·세션 경계를 확인했다. 실물 파형과 부하 수치는 아래 인수 시험에 남아 있다.

## 실물 인수

- 독립 분석기와 두 Add-on으로 여섯 포트의 독립 RO·RW를 검증한다. RO에서 TXD·ACK·오류 프레임, RW에서 목적 버스의 실제 수신을 확인한다. 기본 점퍼가 개방된 포트는 RW를 거절해야 한다.
- 30개 방향쌍과 15개 양방향 조합을 대조한다. 같은 ID·데이터를 두 물리 버스에서 동시에 송신해 서로 다른 원본을 보존하는지 확인한다. 포화, ACK 없음, 단선, 버스오프와 한 슬롯 재부팅에서 오래된 송신이 복구 후 재생되지 않는지도 확인한다.
- HS 네 포트에서 Classic/FD/BRS, 0~64바이트 길이, 자동 후보별 잠금·무트래픽·희소 프레임을 검증한다. 서로 다른 비트율의 포트 네 개를 동시에 구동하고 독립 캡처와 데이터·타임스탬프·유실을 대조한다.
- C6만 재시작하거나 활성 슬롯이 빠졌을 때 저장 프로필의 타이밍 복원과 명시적 재허가 조건을 확인한다. 교차 슬롯과 동일 슬롯의 지연·손실을 따로 기록한다.

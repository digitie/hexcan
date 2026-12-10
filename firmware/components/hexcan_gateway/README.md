# 여섯 CAN 포트의 슬롯 UART 확장

Controller와 STM32는 물리 포트를 A.HS1=0, A.HS2=1, A.FT=2, B.HS1=3, B.HS2=4, B.FT=5로 식별한다. 사용자 이름이나 모니터 표시 설정은 이 번호를 바꾸지 않는다. 기존 읽기 전용 POLL·SNAPSHOT으로 통신 가능 여부와 이번 요청의 상관 번호를 먼저 얻는다. 확장 프로토콜을 사용하는 양단에만 아래의 추가 요청이 필요하다. [공개 헤더](include/hexcan_gateway.h)

## 허용하는 설정과 프레임

| 포트 | nominal bit/s | 형식과 data bit/s |
| --- | --- | --- |
| HS1, HS2 | 125,000 / 250,000 / 500,000 / 1,000,000 또는 자동 | Classic, FD, FD+BRS, 자동. BRS data는 1 / 2 / 4 Mbit/s 또는 자동. |
| FT | 50,000 / 100,000 / 125,000 또는 자동 | Classic. data 필드는 0. |

전원 인가 기본값은 여섯 포트 RO, 빈 경로표, HS 500 kbit/s·FT 125 kbit/s Classic이다. nominal=0은 수동 청취 중 속도 탐색을 요청한다. data=0은 BRS/자동 형식에서 수동 청취로 data 속도를 찾는 뜻이다. Classic과 비-BRS FD에서 data=0은 별도 data 속도를 사용하지 않는다는 뜻이다. 상태의 희망 설정, 실제 RW 허가, 감지 근거는 구분해 표시한다. 이 컴포넌트는 타이밍 설정의 형식과 조합을 검사한다. 실제 버스 타이밍과 TX 허가는 BSP가 판정한다.

경로표는 각 원본 포트의 목적지 비트 마스크 여섯 개다. 목적지는 RW를 요청한 포트여야 하며 원본이 제공할 수 있는 모든 프레임 형식을 수용해야 한다. 예를 들어 Classic HS → FT가 가능하고 FD 가능 HS → FT는 거절한다. 한 포트가 모니터와 입력·출력을 함께 담당할 수 있다. 자신으로 향하는 경로와 3개 이상의 포트가 서로 왕복 가능한 설정은 거절한다. 두 포트 왕복에 단방향 모니터 분기를 추가할 수 있다. 실제 배선에서 서로 같은 버스에 연결한 두 포트는 구성 그래프만으로 검출할 수 없다.

원본 RAW만 경로표의 입력으로 사용한다. 같은 슬롯의 목적지는 STM이 직접 처리한다. Controller는 상대 슬롯의 각 목적지에만 TX 요청을 발행하고, 그 STM이 원래 source·목적지 및 적용 세대를 다시 확인한다. TX echo는 모니터에 표시할 수 있다. echo를 RAW로 표시하거나 동일 슬롯 경로를 호스트에서 다시 전달하면 중복 중계가 생긴다. RX에 유지하는 표준/확장 ID, RTR, FDF, BRS, ESI를 각각 플래그로 구분한다. Classic RTR은 요청 길이만 전송한다. FD 데이터 길이는 0~8, 12, 16, 20, 24, 32, 48, 64바이트다. 직접 송신에서는 ESI 설정을 거부한다. `QUEUED`는 하드웨어 TX 큐 수락이고 실제 버스 ACK는 별도 관측 항목이다.

## CANView UART 프레임

기존 CANView UART의 COBS·CRC-32와 0 구분자를 쓰며 확장 요청 타입은 0xF6, 응답은 0xF7이다. 두 메시지 모두 envelope sequence에 현재 STM snapshot sequence, correlation_id에 해당 host poll token을 넣는다. 나머지 envelope 메타데이터는 0이다. 아래 정수는 little-endian이다. 세대는 적용한 설정의 식별자이며 한 번의 요청을 식별하는 poll/snapshot 번호와 별개다.

| 페이로드 | 배치 순서 |
| --- | --- |
| 요청 | 버전 1·op·슬롯·목적지 각 u8, 세대 u32. APPLY는 66바이트 설정, TX/SEND는 프레임 1개를 덧붙인다. |
| 포트 설정 | 포트 번호 순으로 nominal u32, data u32, mode u8, format u8, 목적지 마스크 u8를 6회 반복한다. |
| 응답 | 버전 1·op·슬롯·결과 각 u8, 실제 세대 u32, 프레임 수 u8. 로컬 HS1·HS2·FT의 상태가 이어지며 마지막에 프레임 0~3개가 들어간다. |
| 포트 상태 | 실제 nominal·data bit/s, rx_count·tx_count·rx_lost·tx_lost 각 u32. mode·format·state·observed 각 u8. observed 비트 0/1/2는 Classic/FD/BRS 관측이다. |
| 프레임 | 원본 STM의 시간 µs(u64), CAN ID(u32), 전역 원본 포트·flags·바이트 길이·origin 각 u8. RTR을 제외하면 실제 길이만큼 데이터가 이어진다. 현재 STM BSP는 FDCAN 수신 FIFO를 읽을 때 TIM2로 시간을 붙인다. A·B의 타임스탬프는 독립된 시계다. |

POLL(1)은 상태와 원본 표본을 읽는다. APPLY(2)는 0이 아닌 세대의 전체 설정을 해당 STM에 적용한다. TX(3)는 다른 슬롯의 RAW를 지정한 목적지로 전달한다. STOP(4)은 권한을 해제한다. SEND(5)는 같은 로컬 포트 번호를 원본과 목적지에 지정하는 명시적 송신이다. TX/SEND에서는 동일한 활성 세대, 물리 점퍼·실제 RW와 각 작업의 송신 정책이 필요하다. 결과값은 OK=0, REFUSED=1, QUEUED=2, BUSY=3, FAILED=4다. 활성 구성이 없는 상태는 세대 0으로 표시한다.

포트 상태는 OFFLINE=0, SCANNING=1, LOCKED=2, FAULT=3, AMBIGUOUS=4다. 자동 탐지에서 두 후보 이상을 구분할 수 없으면 AMBIGUOUS로 표시하고 송신 권한은 부여하지 않는다.

응답 캐시는 같은 티켓과 동일한 요청 바이트를 재수신하면 이전 결과를 반복한다. 같은 티켓의 다른 요청이나 이전 티켓은 실행하지 않는다. 스냅샷이 이미 오래됐거나 권한이 만료되면 호출부는 게이트웨이 실행을 중단한다. 세대 0의 조회나 캐시 재전송이 RW 임대를 연장하지 않도록 한다. 결과를 받는 쪽은 상관 번호와 op 외에도 기대한 슬롯과 실제 세대를 검사해야 한다. STM의 캡처·TX 큐 손실과 Controller의 UART·모니터 큐 손실은 서로 다른 위치에서 계수한다. 3개의 64바이트 프레임과 세 포트 상태를 실은 응답 페이로드는 333바이트다. 지속 가능한 처리량은 슬롯 UART 속도와 폴링 주기에 의존한다.

## 호스트 검증

```sh
cmake -S firmware/components/hexcan_gateway/tests -B "$GW_TEST" -DCMAKE_C_FLAGS="-fsanitize=address,undefined"
cmake --build "$GW_TEST"
ctest --test-dir "$GW_TEST" --output-on-failure
```

시험은 30개 방향쌍·15개 왕복쌍, 순환 그래프, FD DLC와 BRS/FT 제한, 최대 크기 응답, 오류·손실 카운터, 중복·충돌·지연 요청의 실행 횟수를 검사한다. [시험 소스](tests/test_gateway.c)

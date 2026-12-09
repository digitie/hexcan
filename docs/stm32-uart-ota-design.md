# HexCAN Controller의 Add-on STM32 UART OTA

대시보드 안의 **HexCAN Controller**(Base PCB의 ESP32-C6와 슬롯 A/B)가 버튼 조작 없이 펌웨어를 받아 지정한 Add-on 한 장을 갱신하는 설계다. Controller의 ESP32-C6는 ESP-NOW 또는 J105 UART에서 서명 패키지를 받고, 슬롯 A 또는 B의 STM32G473CEU6에 전송한다. 초기 출고 시 설치한 상주 부트매니저가 정상 앱보다 먼저 실행되어 갱신 요청을 받는다. **현재 구현된 C6 자체 OTA와 별도로 STM32 부트매니저·플래셔·실물 시험은 개발 전이다. 현 회로에서 차량 CAN을 연결한 원격 갱신은 승인 전이다.**

## 어느 장치를 갱신하는가

| 구간 | 역할과 식별 |
| --- | --- |
| 서비스 PC → J105 → Controller | J105.1 GND, .3 Controller TX(GPIO16), .4 Controller RX(GPIO17)에서 3.3 V UART를 사용한다. .2는 3V3_SYS, .5 EN과 .6 ESP_BOOT_N은 C6 서비스용이다. 이미 실행 중인 Controller는 데이터선으로 요청을 받는다. |
| HexCAN Debug 또는 승인된 중계기 → ESP-NOW → Controller | 사전 등록한 피어와 암호화된 유니캐스트로 같은 패키지를 보낸다. Controller는 유지보수 입력을 수신한다. HexCAN Display가 승인된 무선 중계기를 겸할 때도 패키지의 발행자 서명과 설치 대상 검사는 Controller와 STM에서 각각 수행한다. |
| Controller → 구독자 | 장치 정보에는 Controller 식별자·보드/레이아웃, 역할, 현재/목표 버전과 release sequence, 각 슬롯의 존재·STM ID·현재 앱/복구 상태, 작업 결과와 미확인 값을 구분한다. 광고의 제품 역할은 HexCAN Controller, HexCAN Display, HexCAN Debug로 구분한다. Controller는 차량 CAN과 슬롯을 소유하고, Display는 사용자에게 상태를 표시하며, Debug는 서비스·시험을 담당한다. 제품 역할과 CANView 패키지의 서명 role/target은 별개 필드다. 구독자는 진행 상태를 읽을 수 있다. 설치 개시는 별도로 승인한 유지보수 피어/유선 세션만 가능하다. |
| Controller → 슬롯 A 또는 B | 물리 슬롯을 지정하고 해당 배선에서 발견한 U201의 칩 식별·보드/레이아웃과 서명 대상을 대조한다. 같은 Add-on 두 장은 동일 이미지와 ROM 기종 ID를 쓸 수 있어 ROM ID만으로 A/B를 구분할 수 없다. 교환 감지는 provision된 장치 식별 정보와 슬롯 관측으로 한다. |

무선·J105는 동일한 사전 검증·상태 저장 경로로 합류한다. 한 작업은 한 슬롯과 하나의 패키지 해시에 결합한다. 중복 또는 재연결 요청은 기존 결과와 진행 위치를 반환하며 유선과 무선이 동시에 서로 다른 작업을 시작할 수 없다. 새 요청, 재시도와 공장 복구에 동일한 원격 임의주소 쓰기 기능을 제공하지 않는다.

## 원회로에서 사용할 핀

| 기능 | 슬롯 A | 슬롯 B | Add-on 양쪽 공통 |
| --- | --- | --- | --- |
| Controller RX ← STM TX | GPIO7 / J102.7 | GPIO21 / J103.7 | J201.7 → U201.10 PA2, USART2_TX |
| Controller TX → STM RX | GPIO6 / J102.8 | GPIO20 / J103.8 | J201.8 → U201.11 PA3, USART2_RX |
| Controller CTS / RTS | GPIO19 / GPIO18 | GPIO23 / GPIO22 | J201.9 / .10 → PA1 / PA0. ROM 통신은 RTS/CTS 미사용 |
| Controller가 제어하는 리셋 | GPIO3 → U105 → J102.11 | GPIO14 → U105 → J103.11 | J201.11, J202.5, SW201 경로 → MCU_NRST(U201.7). Controller 리셋 시 외부 풀다운이 슬롯을 리셋에 유지 |
| 현장 서비스 | 각 Add-on 앞면 | 각 Add-on 앞면 | TP202 = PC10/U201.39 **USART3_TX**, TP203 = PC11/U201.40 **USART3_RX**. J202.3/.4 = SWDIO/SWCLK, .6 = PB8/BOOT0. 평상시 R202가 BOOT0를 Low로 유지 |

SW201은 해당 슬롯 리셋이다. Controller에는 STM BOOT0를 올리는 전용선이 없다. 최초 공장 설치·부트매니저 손상 시에는 차량 CAN 분리 상태에서 J202 SWD, 또는 옵션 바이트가 허용하는 J202.2–.6 BOOT0 스트랩과 SW201/USART3를 사용한다. USART3 어댑터 사용 시 Controller의 해당 USART2 송신은 멈춘다. 원격 경로는 **정상 동작하는 부트매니저 + Controller 제어 NRST + USART2**가 모두 필요하다.

위 표는 2026-12-10 주 작업트리의 생성 netlist에서 J105/U104/U105, J102·103/J201, U201·U211·U213·U214를 직접 대조한 결과다. 같은 날 `hardware/verification/Addon-programming.json`에는 서비스 UART 동박·패드와 PB14에서 PB11로 옮긴 HS2_TX_OE 상태 입력이 기록돼 있다. OTA 작업트리에 이전 하드웨어 자료가 남을 수 있으므로 제작품은 SHA-256과 실물 리비전을 먼저 대조한다. Base PCB netlist `26d2333fa4f2c0f9c60bb26767398421e1477b9ac0198f7da5db44bc172962e1`, Add-on netlist `55b2f65308a36601fdc7be5c64539b252295668ed7510b6a32a6aa37682d7bfb`.

ESP32-C6의 HP UART는 2개다. 기준안은 UART0을 J105에 고정하고 UART1을 현재 갱신할 A/B 핀으로 한 번에 하나만 매핑한다. CTS/RTS·DMA·드라이버·TX 큐의 소유권을 기존 슬롯 통신에서 인계받고, 비선택 슬롯 TX는 유휴 상태로 둔다. J105로 바이너리를 받을 때는 해당 포트의 콘솔 로그와 다른 stdin 소비자를 정지하거나 독립 로그 경로로 보낸다. 같은 J105에서 원본 패키지를 계속 받아야 하는 동안 UART0을 다른 핀에 재할당하지 않는다. 슬롯 병렬 통신이 필요한 운용 모드라면 유지보수 창 또는 별도 입력 하드웨어를 설계한다. [Espressif ESP32-C6 UART 자원](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32c6/schematic-checklist.html)

## 부팅, 플래시 정책과 전원 복구

1. **출고 설치.** 부트매니저, 신뢰 공개키와 보드/레이아웃 ID, 정상 앱, 초기 확인 레코드를 유선으로 설치한다. 고정 실행 주소의 부트매니저 페이지에는 공장 WRP를 적용하고 읽어서 확인한다. 앱 갱신 영역과 상태 레코드 두 사본은 별도 flash erase page에 둔다. 칩별 Flash 크기, DBANK/BFB2, 리셋 및 부트 옵션, 실제 페이지 크기와 WRP 경계를 읽고 기대 레이아웃에 일치하는 제품만 받는다. 공장 WRP의 적용·복구는 물리 서비스 작업이다.
2. **Controller 사전 검사.** CVOTA 서명과 role/target, board, layout, epoch, 버전/sequence, 길이 및 전체 digest를 확인한다. CANView의 `comm_stm`은 communicator 역할의 STM 이미지이며 슬롯 번호를 내장하지 않는다. 기존 C6 controller 단일 이미지 업로더의 검증을 통과시키기 위해 STM을 controller로 표시하지 않는다. 대상별 독립 패키지/프로필과 슬롯별 상태를 사용한다. 동일 작업에서 ESP와 STM을 함께 갱신할 경우 호환성, 전환 순서, 실패 시 재개는 별도 검증 대상이다. [CANView manifest 계약](../firmware/third_party/canview/shared/ota/src/manifest.h)
3. **수신 완료 후 리셋.** Controller는 전원이 끊겨도 다시 읽을 수 있는 전체 서명 패키지와 작업 식별자를 먼저 보존한다. Controller 4 MiB 제안 파티션은 factory 및 ota_0/1 각각 `0x120000`, 기존 마지막 할당 끝 `0x378000`이다. 남은 `0x88000`(544 KiB)은 미할당 영역이다. staging 길이·CVOTA/TLV 오버헤드·저널·정렬이 모두 맞는지 확인하고 부트 레이아웃 변경은 별도로 이행한다. 두 패키지나 이전 앱 백업이 자동으로 들어간다고 가정하지 않는다. 검증·공간 확보·전원 조건 실패 시 소거 전에 멈춘다.
4. **리셋 우선 진입.** Controller는 선택 슬롯에 외부 NRST 펄스를 인가하고 해제한다. 부트매니저는 CAN 초기화보다 먼저 USART2에 제한된 요청 창을 연다. 일반 데이터나 부팅 로그를 갱신 명령으로 해석하지 않는다. 새 challenge, 실제 장치/슬롯, 패키지 해시 및 승인된 요청을 결합한다. 제한 시간 내 승인 요청이 없으면 확인된 앱을 부팅한다. 확인된 앱이 없으면 송신을 차단한 복구 대기 상태에서 승인된 재접속을 받는다.
5. **시스템 ROM으로 인계.** 관리자 응답을 전송 완료한 뒤 USART·DMA·SysTick·인터럽트 및 클럭 상태를 ROM 인계 조건으로 정리한다. G4 듀얼뱅크 소프트웨어 진입은 AN2606의 시스템 메모리 0번지 remap까지 적용하고 해당 칩의 ROM 벡터로 인계한다. 시스템 ROM 시작 주소는 `0x1FFF0000`이고 `0x1FFF6800`은 별도 securable-memory 출구다. Controller는 USART2를 프로토콜의 8E1·흐름제어 없음으로 전환하고 동기화·기종 확인을 한다. USART3 등 다른 부트 인터페이스가 먼저 선택되거나 시간 초과하면 케이블/핀 상태를 점검하고 외부 NRST부터 복구한다. [ST AN2606, 듀얼뱅크 소프트웨어 진입 및 STM32G47xxx/48xxx 절](https://www.st.com/resource/en/application_note/cd00167594-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf) · [ST AN3155](https://www.st.com/resource/en/application_note/an3155-usart-protocol-used-in-the-stm32-bootloader-stmicroelectronics.pdf)
6. **허용된 일반 앱 영역에만 기록.** ROM은 CANView 권한·서명·주소 범위를 검사하지 않는다. Controller/BSP가 확인한 슬롯 레이아웃으로 지울 페이지와 쓸 주소를 계산한다. 외부 요청에는 원시 ROM 명령, 전체/뱅크 일괄 소거, WRP 변경, 옵션 바이트·신뢰키·매니저·저널 기록, 임의 주소 실행을 노출하지 않는다. ROM ACK만으로 완료 처리하지 않는다. 캡처 중단·리셋·쓰기 실패 시 해당 페이지의 부분 기록을 가정하고 재검증/재소거한다. 다운로드한 주소에서 곧바로 실행하는 대신 외부 NRST로 부트매니저에 복귀한다.
7. **STM 재검증 및 선택.** CANView의 STM 이미지는 MCUboot 형식의 512바이트 헤더, 실행 payload, 보호 메타데이터와 서명 TLV를 갖는다. STM이 신뢰키로 서명·메타데이터·전체 digest·실제 길이를 다시 검증한다. 정상 링크 계약의 벡터는 실행 슬롯 시작 `+0x200`이며 초기 MSP와 Thumb 진입점이 해당 칩의 유효 RAM/실행 payload에 있는지도 확인한다. TLV와 padding까지 포함한 파일을 raw 벡터 테이블로 취급하지 않는다. [CANView STM native 검증기](../firmware/third_party/canview/shared/ota/src/native_stm.c)
8. **trial·확인·복구.** 실제 Add-on 슬롯 A/B와 STM 내부 실행/후보 flash 영역을 구별한다. 기준안은 앱의 고정 링크 주소를 유지한다. 이전 정상 이미지를 보존하고 원자적으로 선택 또는 복구할 공간·알고리즘이 입증될 때만 자동 rollback을 제공한다. 단일 실행 영역만 있으면 쓰기 중 전원 차단 뒤 고정 매니저가 Controller staging에서 같은 승인 이미지를 재설치한다. 이 구성의 보장은 재설치 가능한 복구이며 이전 앱의 즉시 재실행은 보장하지 않는다. 두 내부 슬롯을 직접 실행하려면 각 실행 주소에 맞는 서명 이미지 또는 매니저를 보존하는 검증된 재배치/복사 방식이 필요하다. [ST RM0440 Flash 조직과 WRP](https://www.st.com/resource/en/reference_manual/dm00355726-stm32g4-series-advanced-armbased-32bit-mcus-stmicroelectronics.pdf)

최소 허용 sequence와 확정 digest는 **실제 STM마다** 관리한다. STM 매니저는 서로 다른 페이지의 두 저널 사본에서 generation·무결성·마지막 commit을 확인하고 설치 중, trial, 확인 의도, 확정 상태를 재구성한다. 전원 차단 뒤에는 실제 Flash 서명·digest와 대조하여 완료한 단계부터 다시 시작한다. 설치 중에도 기존 확정 상태를 보존하고, 자체 검사와 Controller 통신이 성공한 trial만 확정한다. 최종 확정과 floor 갱신 사이의 중단은 저장된 확인 의도에 따라 처리한다. 두 사본 손상·기록 불명은 원격 잠금이며 공장 초기 상태로 간주하지 않는다. 같은 sequence의 다른 digest는 거절한다. 같은 sequence·같은 digest도 실제 설치 결과가 맞아야 이미 설치됨으로 판정한다. 손상이 입증된 동일 이미지 복구도 재검증·trial을 거친다. Controller의 전송 성공 또는 캐시만으로 STM floor를 올리지 않는다. [CANView floor 상태 계약](../firmware/third_party/canview/shared/ota/src/floor.h)

## CAN 차단과 제품 승인 조건

JP201/202/203은 HS1/HS2/FT의 허용 요청을 U213/U214 D 입력으로 전달한다. 점퍼 개방 직전 이미 래치된 Q는 별도로 해제해야 한다. 실제 NRST는 U211의 MR 입력과 연결되고 전압 감독기 U211/U212의 출력 `TX_READY_NCLR`가 U213/U214를 비동기 clear한다. Controller/STM 코드가 정상이라고 판단한 것만으로 CAN 드라이버의 출력상태를 알 수 없다. ROM은 다중 인터페이스 탐색 중 PA6(FT 대기 제어), PC6(래치 클럭), PA11/PA12(USB/HS1 관련 핀) 등을 재설정한다. 기존 PB14 충돌은 최신 보드에서 HS2_TX_OE 상태 입력을 PB11로 옮겨 해소했다. 이 변경만으로 전체 ROM 구간에서 세 CAN의 무송신이 입증되지는 않는다.

현 PCB의 초기 시험은 차량 배선 분리, JP201/202/203 개방, 실제 외부 NRST 및 세 Q 저하 확인 후 독립 CAN 분석기에서 수행한다. JP가 실사용 상태에서도 리셋, ROM 탐색·기록, 전원 저하·복귀 전 구간에 dominant 펄스·오류 프레임·추가 ACK·예기치 않은 wake가 없고 승인된 앱만 송신을 복구함을 측정해야 차량 연결 제품 OTA를 승인할 수 있다. 조건을 만족하지 못하면 원회로에서는 서비스 벤치 갱신을 유지한다.

차기 보드에서 버튼 없는 현장 복구까지 지원하려면 슬롯별 독립 HW TX inhibit(HS1/HS2/FT 전체, Controller/STM reset·미전원 기본 차단)와 BOOT0 제어(기본 Low, 스트랩 충돌 방지, NRST 해제 때 안정된 레벨)를 검토한다. TX inhibit은 ROM이 사용하는 STM 핀과 독립적으로 유지하고 검증된 앱이 살아난 뒤에만 해제한다. BOOT0 제어는 손상·미설치 매니저의 ROM 재진입 수단이며 이미지 서명·출고 보호·저널 검증은 계속 필요하다. WRP/보안 옵션 변경이 필요한 경우는 물리 서비스 절차를 따른다.

## 인수 시험

| 단위 | 통과 증거 |
| --- | --- |
| 공장/슬롯 식별 | 실물 A/B 각자의 UID, revision, 옵션 바이트와 WRP/readback 기록. 평상 부팅, 물리 SWD 및 USART3 복구를 각각 재현. BOOT0 스트랩 없이 승인된 USART2 요청에서만 ROM이 선택되고 타 슬롯 reset 횟수는 증가하지 않음 |
| 입력별 수신 | ESP-NOW와 J105 각각 정상 이미지·중복 요청·잘못된 역할/슬롯/키·중단 재접속 수행. 서명 실패나 저장공간 부족 때 STM 소거 0건. 응답·진행·최종 실행 버전이 같은 장치와 패키지를 지시 |
| CAN/핀 | POR, 외부 NRST, ROM 자동 감지, 모든 소거·쓰기 단계, trial/rollback 구간을 로직 분석기와 독립 버스 분석기로 기록. 세 OE/Q·PHY TXD·CAN 오류·wake를 양쪽 슬롯에서 확인. 프로브를 뺀 상태도 재시험 |
| 쓰기 경계 | 첫/마지막 허용 페이지, 잘못된 크기·다른 DBANK·타 슬롯 이미지·손상 TLV에 대한 거절을 확인. 갱신 전후 부트매니저/키/옵션 바이트·인접 페이지 보존 확인. STM에서 해시/서명 불일치 앱은 부팅 0회 |
| 전원·재시도 | Controller 수신/STM erase/write/readback/trial/확인 의도/저널 commit 단계별 전원 차단. 재부팅마다 서명된 정상 앱 또는 매니저의 재설치 대기로 귀결. 두 journal 손상, 더 낮은 sequence, 동일 sequence 충돌과 복구, 반복 실패에 대한 상한 및 상태 보고 확인 |
| 종단 간 | A만 갱신할 때 B의 버전·실제 서비스 유지 조건과 CAN 상태 기록, B도 역순으로 수행. 업데이트 모드 종료 후 J105/슬롯 UART와 런타임 구독 정보 복원. 마지막에는 검증된 확정 버전·digest를 STM에서 읽어 사용자 측 결과와 대조 |

현재 근거는 회로 연결, 생성 netlist, 공개 ROM 사양, CANView 형식·정책 코드까지다. STM 실행 이미지의 최종 linker map, 출고 보호값, 원격 ROM 인계, 실제 전원 차단 후 복구, 차량 CAN 무송신은 실물 인수 전까지 미검증으로 관리한다.

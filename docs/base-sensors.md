# Base 관성·지자기 센서와 슬롯 리셋 분리

[회로도 원본](../hardware/HexCAN/Gateway_Base/Base_Sensors.kicad_sch) · [전체 회로도 PDF](schematics/HexCAN/Gateway_Base_Schematic.pdf) · [BOM](BOM.md) · [슬롯 부팅 절차](slot-boot.md)

## 연결과 선택

| 구간 | 연결 | 동작 |
| --- | --- | --- |
| STM32 제어 | C6 GPIO8·15 ↔ U111 PCA9538A (0x70) | P0·P1은 NRST 해제, P2·P3은 BOOT0 요청. 센서 데이터선과 분리 |
| 서비스 모드 | U111 P4 Low → U112 NC1·NC2 | GPIO16 TX → J105.3, GPIO17 RX ← J105.4 |
| 센서 모드 | U111 P4 High → U112 NO1·NO2 | GPIO16 SCL, GPIO17 SDA ↔ R159·R160 ↔ U113 ASM330LHHXTR (0x6A) |
| 센서 허브 | U113.3 MSCL·U113.2 MSDA ↔ U114.1 SCL·U114.4 SDA | LIS2MDLTR (0x1E)는 U113 보조 버스에서 읽음 |

[U112 TS5A23157](https://www.ti.com/lit/ds/symlink/ts5a23157.pdf)의 두 선택 입력을 함께 구동한다. POR 및 EN 리셋 시 R157 10 kΩ이 기본 UART를 선택한다. J105와 센서 I²C는 동시에 쓸 수 없다. J105.5 EN과 J105.6 부트 스트랩은 전환하지 않는다. CPU만 재시작하면 P4가 유지될 수 있으므로 ROM UART 서비스 시 SW101 또는 EN 리셋으로 시작한다.

[U113](https://www.st.com/resource/en/datasheet/asm330lhhx.pdf)의 SA0은 Low, CS는 High다. [센서 허브 모드](https://www.st.com/resource/en/application_note/an5777-asm330lhhx-highaccuracy-automotive-6axis-imu-for-car-electronic-control-units-stmicroelectronics.pdf)에서 [U114](https://www.st.com/resource/en/datasheet/lis2mdl.pdf)의 CS도 High로 둔다. C160은 U114.5 C1과 GND 사이 220 nF다. 호스트와 허브에 각각 R161·162, R163·164로 4.7 kΩ 풀업을 둔다. 별도 인터럽트 없이 FIFO를 폴링할 계획이다.

## 펌웨어 계약

1. [슬롯 BSP](../firmware/bsp/hexcan_base/slot_boot.h)의 slot_boot_hold_both로 0x0C를 선기록한다. 두 슬롯의 안전 상태는 P0–P3 실핀으로 판정한다. P4의 불일치는 센서 전환에서 별도로 검출한다.
2. UART 송신과 로그를 중단하고 GPIO16·17을 하이 임피던스로 둔다. slot_boot_select_sensors(bus, true) 성공 후 두 선을 오픈드레인으로 설정한다. 100 kHz부터 검증한다. GPIO8·15의 U111 제어 버스는 그대로 유지한다.
3. U111 읽기·수정·쓰기는 한 소유자가 직렬화한다. 센서 전송, 타임아웃 대기, 복구 중에는 이 잠금을 점유하지 않는다. 센서 초기화 실패를 슬롯 제어의 선행 조건으로 사용하지 않는다.
4. 센서 통신 실패 시 제한 시간 내 중지하고 GPIO16·17을 해제한다. false로 전환해 P4 Low가 확인된 뒤에만 UART를 재개한다. 전환 실패 시 두 핀은 고임피던스를 유지한다. P4는 전원을 차단하지 않는다. 주차 전 두 센서를 파워다운한다.

현재 구현 범위는 전환 API와 리셋 보존 테스트다. 실제 C6 핀 전환, 센서 드라이버·허브 초기화·주차 정책과 타임아웃 처리는 후속 펌웨어 작업이다.

## 고장과 검증

- IMU 또는 자력계가 SDA/SCL을 Low로 고정해도 U111의 두 통신선과 직접 연결되지 않는다. 센서 전원은 3V3_SYS에서 [R158 100 Ω, 250 mW](https://jlcpcb.com/partdetail/1206W4F1000T5E/C17901)를 거친다. 3.36 V 공칭에서 V_SENS 단락 시 저항 경로만 33.6 mA, 113 mW다. R159·160은 각각 330 Ω이다. 오동작으로 High를 강제한 경우 각 선의 단락 전류는 공칭 약 10.2 mA까지 가능하다. 전체 전원과 접지는 공통이므로 전원 강하나 과열까지 차단하는 구조는 아니다.
- 정상 부하 1 mA당 R158에서 0.1 V가 낮아진다. 센서 양쪽의 풀업 전류, 전원 허용차, 기동·송신 부하와 온도를 포함해 V_SENS가 두 IC의 허용 범위에 있고 C6 입력 High/Low 마진을 만족해야 한다. V_SENS가 꺼진 동안 내부 풀업과 UART 역급전을 점검한다.
- 벤치에서 각 버스의 SDA·SCL Low 고정, 센서 미실장, V_SENS 단락을 따로 주입한다. 전류 제한 전원으로 시작해 3V3_SYS, EN, U111 ACK, J201.11·13을 동시 측정한다. 의도하지 않은 리셋·BOOT0 변화 없이 양쪽 NRST를 각각 유지·해제하고, 100 kHz 상승시간 1 µs 이하 및 타임아웃 후 제어 복귀를 확인한다. 저전압·고온·RF 송신을 겹쳐 반복한다.
- [RT-6080 공칭 검사](../hardware/verification/RT6080-sensors.json)에서 새 부품 19개의 추정 외형을 2 mm 가공 본체, 두 Add-on 기판, 리셋 공구와 비교했다. R158을 레일에서 0.65 mm 더 안쪽으로 이동했다. 케이스 최소 간격은 R158의 0.85 mm, U113·114는 각각 4.55 mm다. 실물 납 높이, 공차와 진동은 별도 확인한다. 하면 실장 축과 회전을 보정하고 케이스 체결 전후, 하네스 전류 및 전원 변환 부하별로 지자기 오차를 측정한다. LIS2MDL의 동작 상한 85 °C를 장착 위치와 대조한다.

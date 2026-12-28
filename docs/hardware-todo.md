# HexCAN 하드웨어 변경 검토 TODO

2026-12-28 기준. Base 한 장과 공통 Add-on 두 장, RT-6080 가공 레일, 4층 PCB 기준이다. [제작 승인](preflight-rt6080.md)은 보류 상태다.

## 1. Base U111 패키지 소형화

- [x] TCA9538PWR에서 [NXP PCA9538ABSHP](https://jlcpcb.com/partdetail/C128391)로 교체했다. 본체는 4.4 × 5에서 3 × 3 mm로 줄었고 풋프린트 코트야드 경계는 약 5.59 × 7.79에서 4.35 × 4.35 mm로 줄었다. 조회 재고 399개는 주문 시 다시 확인한다.
- [x] [핀표와 레지스터](https://www.nxp.com/docs/en/data-sheet/PCA9538A.pdf)를 대조해 RESET을 3번에서 1번으로 옮기고 17번 노출 패드를 GND에 연결했다. [기존 16핀의 기능별 넷과 두 슬롯의 체결 위치](../hardware/verification/compact-spi.json)를 대조했다. 주소 0x70, 입력 초기 상태, P0–P3의 순서와 출력 래치 0x0C 선기록을 유지한다. 기존 U111.6 패드 내 비아 겹침이 사라졌다.
- [ ] [슬롯 부팅 시험](slot-boot.md)으로 전원 인가·EN 리셋 시 양쪽 NRST와 BOOT0가 Low인지 확인한다. C6 단독 재시작, 순간 저전압, 누설전류와 외부 바이어스, 주차 전류, 노출 패드 페이스트를 확인한다.

## 2. 공통 Add-on 길이 연장과 SPI 배선

- [x] [J201 유지안](addon-spi-first.md)에서 54.20 mm로 연장하고 J202·MCU를 옮겨 배선을 완료했다. 52.20 mm 시점의 결과는 아래 이력을 참조한다.
- [x] 1차로 전면을 2 mm 연장해 52.20 × 23.00 mm로 변경했다. J201, J202, J203, 지지 홀과 MCU 위치는 유지한다. [기구 검토](mechanical/RT6080-fit.md)에서 두 슬롯의 연장부와 리셋 접근을 확인했다.
- [x] [SPI 구간별 검사](preflight-rt6080.md)에서 전원면 비아 연결 그룹을 유지하면서 Base B MOSI, 공통 Add-on MOSI와 SCK의 최장 GND 공백을 줄였다. 연장된 전면은 여유 공간으로 남는다. SPI 개선은 기존 외곽 안의 재배선과 국부 접지 변경에서 나온다.
- [ ] 양쪽 슬롯에서 [24 MHz 실측](slot-spi.md)을 수행한다. 최장 공백이 남은 Base B NSS와 Add-on NSS, SCK 링잉과 타이밍을 우선 확인한다. 실제 하네스 납땜, C125·C126 높이, 기판 처짐과 레일 삽입도 확인한다.

## 3. Base에 ASM330LHHX와 LIS2MDL 추가

- [x] [센서 허브와 버스 분리](base-sensors.md)를 Base 회로도·PCB·BOM에 반영했다. U111 제어선은 그대로 두고 U112로 J105 UART와 센서 버스를 전환한다. U113·U114는 하면에 실장한다.
- [x] [공칭 간격](../hardware/verification/RT6080-sensors.json), 슬롯 상태 보존 테스트, 양 보드 ERC·DRC·회로도 대조, Gerber와 IPC-D-356 대조를 마쳤다.
- [ ] C6 센서 드라이버와 FIFO 폴링, UART 전환, 주차 모드 및 고장 타임아웃 구현. 단락과 기동 전압, 슬롯 리셋, 대기전류, 실장 방향과 자계 오차를 [실물 시험 기준](base-sensors.md#고장과-검증)에 따라 확인한다. 발주 전 ASM330LHHXTR 수급도 다시 확인한다.

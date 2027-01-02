# MirrorIMS · LIN 사이드미러 제어기

현대차 12 V 계통에서 IMS가 없는 **미러 한쪽의 좌우·상하 조절 모터**를 제어하기 위한 분리 벤치용 설계다. 40 × 30 mm, 4층 양면 PCB를 좌우에 한 장씩 쓴다. 차종과 모터 품번이 정해지기 전까지 3선식 공통선 구조를 전제한다. 폴딩과 열선은 기존 계통에 둔다.

[KiCad 프로젝트](../../hardware/MirrorIMS/MirrorIMS.kicad_pro) · [회로도 PDF](MirrorIMS.pdf) · [양면 배치도](placement.pdf) · [부품표](../../hardware/MirrorIMS/BOM.md)

~~~mermaid
flowchart LR
    IG["J101.1 · IG 12 V<br/>외부 퓨즈"] --> P["U101 · 입력 보호<br/>역극성 · 과전압 · TVS"]
    P -->|VM| D["U401 · DRV8234<br/>전류 제한 · H 브리지"]
    P --> B["U102 · 3.3 V 벅<br/>U202 · 저전압 감시"]
    B --> MCU["U201 · STM32G071KB"]
    LIN["J101.3 · LIN"] <--> L["U301 · TLIN2029A-Q1<br/>응답 노드"]
    L <--> MCU
    H["J402 · X/Y 홈 접점<br/>68 kΩ ∥ (24 kΩ + NO)"] -->|ADC| MCU
    MCU -->|생존 신호 · 축 선택 · 구동 요청| G["U501–504 · 감시 및 허가<br/>축 전환과 모터 구동 분리"]
    D -->|고장| G
    G -->|WAKE · PWM · DIR| D
    D -->|리플 · 전류 · 진단| MCU
    G -->|SET 또는 RESET| K["K401 · 래칭 릴레이"]
    K -->|보조 접점| MCU
    D -->|OUT2| K
    K -->|J401.2 또는 3| M["상하 Y / 좌우 X<br/>두 축 중 하나"]
    D -->|OUT1 · J401.1 공통선| M
~~~

**M_COM은 극성이 바뀌는 모터 단자다.** 차체 GND와 분리한다. J401의 세 단자에 순정 모터 출력을 병렬로 물리지 않는다. 이 구성은 전용 LIN 지휘 노드가 차량 상태와 운전자 조작을 제공하는 조건이다. 순정 LIN 메시지와 커넥터 배정은 미확정이다.

## TwoCAN과 좌우 미러 연결

[인쇄용 배선도](wiring.pdf) · [좌우 판별과 부팅 조건](control.md) · [좌측 실장표](../../hardware/MirrorIMS/LH-assembly.csv) · [우측 실장표](../../hardware/MirrorIMS/RH-assembly.csv)

![LIN과 별도 퓨즈 전원 분기](wiring.png)

## 전원 복귀부터 후진 하향까지

1. IG를 켜면 저장된 운전자별 목표는 유지하고 현재 위치는 폐기한다. IG를 끌 때마다 전원이 사라져 다음 시동 때도 기준점을 다시 찾아야 한다. 홈 대기 중 모터를 구동하지 않는다.
2. 정차와 새로운 이동 허가를 확인한 뒤 한 축씩 기준 접점을 저속으로 찾는다. 접점 해제와 재접근을 확인한 후에만 원점을 인정한다. 양축이 유효해야 IMS와 후진 하향을 허용한다.
3. 운전자별 기본 각도와 후진 각도를 별도로 저장한다. 유효한 후진·미러 선택 조건에서 하향하고 해제 시 이전 위치로 복귀한다. 주행 전환이나 수동 중지, 통신 만료 시 이동을 중단한다.
4. 전압 저하, 감시 만료, 드라이버 고장 시 구동 허가를 지운다. 전원이 돌아와도 방향·PWM 두 입력은 새로운 허가 에지 전까지 Low다. 이 동작은 드라이버 외부 입력 모드와 정상 논리 전압 범위를 전제로 한다.

[제어·LIN 업데이트 사양](control.md) · [홈 접점 결선 및 ADC 범위](home-sense.md) · [스위치·하네스·전원 및 고장 시험](vehicle-electrical.md)

## 확인 범위

[ERC](../../hardware/verification/MirrorIMS/ERC.txt)와 [DRC](../../hardware/verification/MirrorIMS/DRC.json)는 KiCad 10 프로젝트 기준이다. [제조 동박 대조](../../hardware/verification/MirrorIMS/cam.txt)에서 패드와 비아 538개가 일치했고 단락·단선·동박 누락·드릴 누락은 각 0건이었다. 저장소 루트에서 아래 시험을 다시 실행할 수 있다.

~~~sh
python hardware/verification/MirrorIMS/check_pins.py
python hardware/verification/MirrorIMS/drive_logic.py
python hardware/verification/MirrorIMS/home_sense.py
~~~

- 주요 48개 네트의 159개 핀을 회로도에서 대조한다. 첫 스크립트는 PATH의 kicad-cli를 사용하며 실행 파일 경로도 인자로 받는다.
- 이상 논리 모델에서 1,024개 입력 조합과 리셋·고장·감시 만료·ARM 해제·코일 선택 후 복구 5개 시퀀스를 확인한다. 허가 에지와 비동기 클리어가 겹치는 경우, 기동 과도 상태와 실제 지연은 오실로스코프로 확인한다.
- 4개 홈 입력 상태에 대해 총 8,192개 DC 조합을 대조한다. 실제 접점 고착, 미선택축 단락이나 릴레이 용착은 이 시험으로 판별되지 않는다.

**차량 장착 보류** · 공통선 때문에 미선택축이 차체와 단락되면 다른 축을 움직일 때 해당 모터에도 전류가 흐를 수 있다. 보조 접점이 정상이어도 모터 접점 용착은 남을 수 있다. 실물 단자·전류·기구 정지 거리와 고장 주입 결과가 확보되기 전까지 무인 홈과 실차 연결을 허용하지 않는다. 좌우 ID 입력 판별 모듈을 제외한 모터 제어와 LIN 부트로더는 구현 전이다.

# MirrorIMS

[KiCad 10 프로젝트](MirrorIMS.kicad_pro) · [회로도](MirrorIMS.kicad_sch) · [PCB](MirrorIMS.kicad_pcb) · [BOM](BOM.md) · [회로도 PDF](../../docs/MirrorIMS/MirrorIMS.pdf) · [양면 배치도](../../docs/MirrorIMS/placement.pdf)

**독립 벤치 시제품 설계**다. 현대차 비 IMS 미러의 3선식 2축 브러시 모터 한 쌍을 한 장으로 제어한다. 좌우 한 세트에는 두 장이 필요하다. 차종·트림·미러 품번의 적합성은 미확정이다. 퓨즈를 거친 IG 9~16 V와 전류 제한 전원으로 시험하며, 순정 모터 출력과 병렬로 연결하지 않는다. HexCAN 및 TwoCAN 발주 자료와 분리한다.

[설계 개요](../../docs/MirrorIMS/README.md)에서 신호 흐름을, [제어·LIN 부트로더 사양](../../docs/MirrorIMS/control.md)에서 복구 순서를 확인한다. [차량 전기 조건과 고장 주입 시험](../../docs/MirrorIMS/vehicle-electrical.md), [홈 감시 전압창](../../docs/MirrorIMS/home-sense.md)의 실측이 남아 있다. [좌우 판별 모듈](../../firmware/mirror-ims/) 외의 애플리케이션과 LIN 부트로더는 설계 사양 단계다.

## 좌우 조립 구분

[TwoCAN 연결도](../../docs/MirrorIMS/wiring.pdf) · [왼쪽 실장표](LH-assembly.csv) · [오른쪽 실장표](RH-assembly.csv)

두 보드 모두 같은 PCB를 사용한다. 좌측은 뒷면 L의 R205만, 우측은 R의 R206만 1 kΩ으로 실장한다. KiCad 기본 실장 상태는 좌측이다. 오른쪽은 R205를 빼고 R206에 실장한다. 커넥터 패드 네 그룹을 제외한 조립표는 좌하단 드릴 원점, mm, KiCad 회전각 기준이다. 업체별 부품 매칭과 회전 확인 전에는 그대로 발주하지 않는다.

## 장착과 배선

| 구분 | 사양 |
| --- | --- |
| 외형 | 40 × 30 mm, 두께 1.6 mm, 4층 양면 실장. 앞면 43개, 뒷면 63개 참조 중 배선 패드 4군과 미실장 ID 한 자리를 제외한 실장 부품 101개 |
| 층 구성 | F.Cu 전원·모터 중심, In1.Cu GND 전용, In2.Cu 3.3 V와 일부 배선, B.Cu MCU·인터록·센서 중심. 바깥면도 GND 채움 |
| 모터 | M_COM 0.34 mm, M_SEL 0.38 mm, M_X·M_Y 0.65 mm. 네 경로 모두 F.Cu, 층 전환 없음. 공칭 전류 제한 약 1 A |
| 전원 | J101에서 보호단까지 0.78~0.86 mm, 공통 소스 0.74 mm, VM 주간선 0.86 mm. 분기와 드라이버 패드 진입부 0.32 mm. 실물 전압강하·발열 검증 필요 |
| 접속 | 앞면 J101·J401·J402는 2 mm 간격 납땜 패드. 뒷면 J201은 1.27 mm 간격 SWD 포고 패드. 1번은 사각 패드이며 포트별 케이블 고정과 오삽 방지가 필요 |
| 기구 | K401의 높이와 C103의 8 × 10.5 mm 공칭 풋프린트, 튀어나오는 배선, 뒷면 부품과 고정 구조의 공차를 함께 확인한다. 케이스·방수·진동 검증 전 |

J101은 1번 IG, 2번 GND, 3번 LIN이다. J401은 1번 M_COM, 2번 Y, 3번 X다. J402는 1번 GND, 2번 X, 3번 Y다. **M_COM은 접지가 아니다.** J402는 미러 쪽 끝단에 축마다 68 kΩ EOL과 24 kΩ·NO 접점 직렬 가지를 병렬로 단다. 접점 설치·저항 진단을 검증할 때까지 원점 복귀와 자동 구동은 금지한다.

## 검사 결과

KiCad CLI 10.0.6으로 구리면을 다시 채워 검사했다. 이 결과가 동작 또는 차량 적합성을 보장하지 않는다.

| 검사 | 결과 | 근거 |
| --- | --- | --- |
| 회로도 ERC | 오류 0, 경고 0 | [ERC.txt](../verification/MirrorIMS/ERC.txt) |
| PCB DRC | 위반 0, 미연결 0, 회로도 불일치 0 | [DRC.json](../verification/MirrorIMS/DRC.json) |
| 회로 연결 | 핵심 네트 48개, 핀 159개 대조 통과 | [check_pins.py](../verification/MirrorIMS/check_pins.py) |
| 인터록 논리 | 정상상태 1,024개 조합과 차단·복구 5개 시퀀스 통과 | [drive_logic.py](../verification/MirrorIMS/drive_logic.py) |
| 센서 전압창 | 네 상태별 2,048개 조합에서 계산상 구간 분리 | [home_sense.py](../verification/MirrorIMS/home_sense.py) |

프로젝트 디렉터리에서 KiCad 표준 라이브러리를 설치한 환경으로 재검사한다.

~~~sh
kicad-cli sch erc --severity-all -o ../verification/MirrorIMS/ERC.txt MirrorIMS.kicad_sch
kicad-cli pcb drc --refill-zones --schematic-parity --severity-all --format json -o ../verification/MirrorIMS/DRC.json MirrorIMS.kicad_pcb
python ../verification/MirrorIMS/check_pins.py
python ../verification/MirrorIMS/drive_logic.py
python ../verification/MirrorIMS/home_sense.py
~~~

## 제조 및 실물 시험 보류 항목

- 최소 배선 폭은 0.11 mm다. 지름 0.20 mm 관통 비아 드릴 197개 중 82개가 앞면 또는 뒷면 부품 패드와 겹친다. [겹침 좌표](../verification/MirrorIMS/via-in-pad.csv)는 PCB 왼쪽 위에서 오른쪽·아래 방향으로 잰 mm 값이며, 같은 비아의 양면 중복을 제거했다. 제조사에 비아 충전·평탄화·구리 캡 처리와 양면 조립을 확인하거나 겹치는 비아를 재배치한 후 제작한다.
- D101에 GND 비아 다섯 개를 추가했다. D102.2 오른쪽에도 두 개를 추가했으며 이 중 하나는 반대편 C201.2와 겹친다. 기존 U201 VSS·EP와의 공유 귀환이 남는다. 과도전압 시험에서 MCU 접지 전위와 NRST, ADC 오판정, 예기치 않은 모터 제어를 확인한다.
- U503·U504는 NRST, FAULT_N, WAKE 중 하나라도 Low가 되면 두 모터 제어 출력을 함께 내린다. WD_OK가 만료되면 U502를 통해 WAKE가 내려간다. 복구 후에는 PB3 재허가 상승 에지가 필요하다. 실제 저전압 펄스 폭, 차단 지연, 슈미트 입력 여유, 기동 중 오동작과 복구 검증은 남아 있다.
- 릴레이 보조극만으로 모터극 용착을 판별할 수 없다. 비선택 축은 공통선을 공유하므로 차체 단락·배터리 역급전으로 예기치 않게 움직일 수 있다. 두 축 전류를 따로 측정하며 부하가 남은 상태에서는 전환하지 않는다. 실차 장착과 양산은 보류한다.

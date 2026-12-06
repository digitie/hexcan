# 싼타페 DM 95800-2W200 도너 CAN 조사

2026-12-07 기준, 조사한 공개 자료에서는 **95800-2W200 장착을 확인할 수 있는 싼타페 DM 한 대에서, 수신기가 연결된 버스의 원본 CAN 프레임을 시각과 함께 기록한 로그**를 확보하지 못했다. 국내 DM High Line 사양에 이 품번이 적용되는 근거와 DM 세대의 휠 속도 디코더는 찾았다. 두 자료의 차량을 동일시할 근거는 없다.

## 요청 항목별 판정

| 2W200 쪽에서 알고 싶은 값 | 확인한 단서 | 도너 판정 |
| --- | --- | --- |
| 0x387 수신 여부와 DLC | 2015 C-CAN 참조 DBC는 6바이트, 공개 캐스퍼 EV 실측은 8바이트다. DM 정비 자료는 ABS 휠 펄스를 언급한다. | ID·길이 모두 미확인. 8바이트 원본 절단 금지 |
| 휠 펄스 배율 | 참조 DBC는 raw × 0.5 pulse count다. DM 정비서의 ESC 휠 센서 규격에는 톤휠 52치가 기재돼 있다. | 회전당 CAN raw 증가량과 CAN raw당 물리 펄스 수 모두 미확인. 기계 치수만으로 배율을 정할 수 없음 |
| 휠별 방향 | 참조 DBC는 네 개의 2비트 필드를 둔다. 공개 캐스퍼 로그의 해당 위치(byte 4)는 관측 구간 내내 0이다. | DM의 필드 위치와 정지·전진·후진·무효 코드 미확인 |
| 체크섬 | 참조 DBC에는 0x387 byte 5 필드가 있다. 공개 캐스퍼에서 관찰된 합산식은 8바이트 표본의 byte 6을 사용한다. | DM의 체크섬 위치·계산식·카운터 포함 여부 미확인 |
| 0x386 수신 여부와 주기 | 공개 캐스퍼에서 평균 약 20 ms. DM용 VBOX 파일은 다른 ID인 0x1F1에서 휠 속도를 읽는다. | 2W200 접속점에서 0x386의 존재·수신 간격·요구 주기 모두 미확인. 20 ms나 10 ms를 도너 설정으로 채택할 근거 없음 |

캐스퍼 로그와 DBC의 출처·건수·프레임 예는 [기존 휠 입력 대조](2w200-wheel-input.md)에 있다. DM High Line은 자동 위치 학습 때 ABS 휠 펄스와 센서 RF의 위상을 대조한다. 2015 Santa Fe Sport 정비 자료의 C1625는 자동 위치 학습 중 연속 2.5초간 펄스를 받지 못하고 학습에 실패할 때의 진단 조건이다. 이 시간으로 정상 송신 주기를 계산할 수 없다. [DM 센서 동작](https://www.hsfmanual.com/tpms_sensor_description_and_operation-430.html) · [휠 센서 규격](https://vidgerdir.is/wp-content/uploads/2024/02/Third-Generation-DM-2013%E2%80%932018-Hyundai-Santa-Fe-Service-Manual-V2.pdf#page=278) · [C1625 조건](https://lemon-manuals.org.ua/Hyundai/2015/Santa%20Fe%20Sport%20Base%2C%20AWD/Repair%20and%20Diagnosis%20%28Single%20Page%29/Suspension/Wheels%20%26%20Tire%20System/Tire%20Pressure%20Monitoring%20System%20%28TPMS%29%20Diagnosis/DTC%20C1625%3A%20CAN%20Time-Out%20ABS%2FESC%20%28ESP%29/DTC%20Information/DTC%20Detecting%20Condition/)

## 대조한 자료

2016년식 싼타페 더 프라임의 탈거품 기록에도 판매자가 도너 차량과 품번 95800-2W200을 함께 명시하고 부품 사진을 제공한다. 이 차의 CAN 기록은 첨부돼 있지 않다. [도너 차량과 탈거품 기록](https://korean.parts/p/global/products/20260917670400330365)

| 출처 | 확인한 내용과 한계 |
| --- | --- |
| 국내형 DM 부품 카탈로그 | 2016년형 국내 DM의 95800K 행에 95800-2W200과 High Line 옵션 9574A1이 나온다. 해당 사양의 적용 부품을 확인할 수 있다. 카탈로그에는 시계열 프레임이 없다. [부품표](https://partsouq.com/catalogs/hyundai/diagram/vin/kmhsw81udgu639528/c3p2f/electric-s1859j/relay-module-d1861z/plain/) |
| Racelogic 세대별 원본 REF | Santa Fe Sport **DM 2013–2018**의 OBD-II 6/14번, 500 kbit/s 프로필에서 FL·FR·RL·RR은 **0x1F1**, DLC 8, 시작 비트 16·28·40·52, 각 12비트 Intel unsigned, raw × 0.1 km/h다. 같은 업체의 **TM 2019–** 프로필에서 FL은 0x386, bit 0, 14비트, raw × 0.03125 km/h다. REF는 로거의 디코딩 설정이다. DM의 다른 버스에 0x386이 있는지, 2W200이 0x1F1을 쓰는지는 알 수 없다. 대조한 DM REF는 1,368바이트, SHA-256 `c84fbe0f6d981b8a121cdd67034b056547c54b07ee8377c989915298391f5790`. [차종·접속점](https://www.racelogic.co.uk/_downloads/vbox/Vehicles/Other/Docs/Hyundai-Santa%20Fe%20Sport%20%28DM%29%202013-2018.pdf#page=3) · [DM REF](https://www.racelogic.co.uk/_downloads/vbox/Vehicle_CAN_Files/New/Hyundai-Santa%20Fe%20Sport%20%28DM%29%202013-2018.REF) · [TM REF](https://www.racelogic.co.uk/_downloads/vbox/Vehicle_CAN_Files/New/Hyundai-Santa%20Fe%20%28TM%29%202019-.REF) |
| 구형 openpilot 포크 | ASCC의 `HYUNDAI SANTA FE 2017` 식별표에는 497(0x1F1)/8이 있고 902·903은 기재돼 있지 않다. 같은 코드의 공통 CarState는 `WHL_SPD11`에 50 Hz를 설정한다. 식별표와 파서 기대값에는 버스 원본, 수신 시각, 수신기 품번이 없다. [2017 식별표](https://github.com/Lotx-001/ASCC/blob/ea98999b1ca8ae5b9db79823ae42fa1c330146f6/selfdrive/car/hyundai/values.py#L74-L82) · [공통 파서](https://github.com/Lotx-001/ASCC/blob/ea98999b1ca8ae5b9db79823ae42fa1c330146f6/selfdrive/car/hyundai/carstate.py#L298-L302) |
| 공개 주행·진단 자료 | commaCarSegments의 고정 인덱스에는 싼타페 관련 6개 분류가 있으나 DM으로 식별되는 분류는 찾지 못했다. 2018년식 싼타페를 실측한 국내 연구도 있으나 논문에서 같은 2W200의 장착 근거와 해당 원본 로그를 확보할 수 없었다. OBDb의 2013·2014년식 `7DE` 진단 응답 예제는 압력·온도 디코더용이며 휠 ID의 시각별 방송은 담고 있지 않다. [comma 인덱스](https://huggingface.co/datasets/commaai/commaCarSegments/blob/edb6480d0e0b5775fde7150c01bcdd5b78d0ad32/database.json) · [실측 연구 Fig. 8·Table 2](https://doi.org/10.3390/s20185197) · [2013 진단 표본](https://github.com/OBDb/Hyundai-Santa-Fe/blob/e245d97282d121ae352e1c148db7d8144bbe81e8/tests/test_cases/2013/commands/7D6.7DE.2106.yaml) · [2014 진단 표본](https://github.com/OBDb/Hyundai-Santa-Fe/blob/e245d97282d121ae352e1c148db7d8144bbe81e8/tests/test_cases/2014/commands/7D6.7DE.2106.yaml) |

## 어떤 원본이면 변환을 채택할 수 있는가

현장에서 사용할 프로그램과 바퀴별 회전 표시 방법은 [도너 전체 CAN 기록과 대조](2w200-wheel-capture.md)에 있다.

1. 같은 DM의 연식·시장·사양, 장착된 95800-2W200 라벨 또는 정비기 ECU 식별 결과를 기록 파일과 연결한다. 2W200 접속점에서 수신 전용으로 전체 ID를 저장한다. OBD에서도 기록하면 채널을 구분한다. 시각 단위와 출처, 표준/확장 ID, DLC, payload, 누락·오류 통계, 원본 파일 해시를 남긴다. 첫 캡처의 ID 필터를 0x386·0x387로 좁히면 실제 다른 ID를 놓칠 수 있다.
2. 정차와 각 바퀴의 정·역방향 회전 구간에 독립적인 회전수·방향 기준을 동기 기록한다. 네 바퀴의 채널 순서를 식별하고 여러 완전 회전에서 래핑을 풀어 회전당 raw 증가량을 구한다. 정지 직후·방향 전환 시점·IGN 재인가를 포함해 방향 필드와 카운터 초기값을 확인한다.
3. 체크섬 후보를 도출한 로그와 다른 구간 또는 재시동 후 별도 로그로 바이트 단위 검산한다. 입력 후보가 변하지 않아 여러 식을 구별할 수 없으면 미확인으로 남긴다. 0x386이 관측되면 같은 채널에서 연속 프레임 간격의 중앙값·상위 95%·최댓값과 누락을 상태별로 산출한다. 반복 주기와 수신기의 허용 지연은 각각 기록한다.
4. 검증된 실물 프레임을 COM3의 정답 벡터로 삼아 원본 복사 또는 변환 결과를 대조한다. 그 뒤 독립 도너에서 기등록 압력·온도 갱신과 신규 위치 학습을 별도로 판정한다. 차종별 로거 프로필만으로 새로운 도너 송신 규칙을 활성화하지 않는다.

## COM3 검증 결과

변환에 쓸 도너 정답 벡터가 없어 기존 mock release 3에서 `tests/wheel_matrix.py`를 재실행했다. 각 조건에 같은 6프레임을 넣어 NONE 0건, PULSE 3건, SPEED 3건, BOTH 6건의 USB 출력을 확인했다. 공개 캐스퍼의 8바이트 0x387 거절, 0x386 전체 바이트 보존, 중복·역순 시각, 모드 변경 및 리셋 시험도 통과했다. 이 결과는 COM3의 필터와 원본 복사 경로를 검증한 것이며, 실물 도너 변환과 2W200 동작 검증은 보류 상태다. [시험 코드](../firmware/espnow-mock/tests/wheel_matrix.py)

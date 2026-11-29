# HexCAN 설계 인수인계

## 다음 작업

Add-on 배선을 먼저 완료한다. A와 B 슬롯은 공통 Add-on PCB를 사용하므로 `hardware/Gateway_Addon/Gateway_Addon.kicad_pro`에서 작업한다. Base 배선은 별도 지시가 있을 때 진행한다.

1. Add-on의 현재 DRC와 ERC를 실행해 남은 미연결의 넷과 핀을 확인한다. 아래 수치는 이전 작업에 포함된 검사 결과다.
2. 미연결 전원·제어 신호를 포함해 Add-on의 남은 배선을 완료한다. 이미 연결을 확인한 HS1·HS2·FT의 H/L 경로를 배선 변경 후 다시 확인한다.
3. Add-on의 미연결, DRC 위반, 회로도 불일치, ERC 오류가 모두 0건인지 확인하고 검증 결과를 갱신한다. 케이스 실물 체결 확인은 별도로 남아 있다.

## Add-on FT 핀 확정

STM32G473CEU6의 48핀 UFQFPN에서 FT는 FDCAN3의 AF11을 사용한다.

| 신호 | MCU·송신 버퍼 쪽 | 상대 핀 |
| --- | --- | --- |
| `FT_RXD` | 41번 PB3 · FDCAN3_RX | U204 6번 출력 |
| `FT_TX_MCU` | 42번 PB4 · FDCAN3_TX | U210 2번 입력 |
| `FT_TX_PHY` | U210 4번 출력 | U203 2번 TXD |

기존 PB10(22번)과 PB11(24번)은 회로도에서 미사용으로 표시했다. DS12712 Rev 5 표 13의 PB10/PB11 FDCAN3 표기는 제조사가 확인한 문서 오류다. 디버그에는 PA13/PA14의 SWD를 사용하고 PB3/PB4는 FT 신호에 할당한다. [ST 데이터시트 표 12·13](https://www.st.com/resource/en/datasheet/stm32g473cb.pdf) · [ST 정정 답변](https://community.st.com/stm32-mcus-products-25/stm32g473-fdcan-pinout-contradiction-163472)

현재 배치에서 새 패드는 U204·U210 쪽인 U201의 왼쪽 가장자리에 있다. 패드 중심 간 평면 거리는 RX 13.31 → 6.39 mm, TX 10.03 → 3.91 mm로 줄었다. U201은 앞면, U204·U210은 뒷면이므로 실제 배선에는 층 전환이 필요하다. 부품 재배치 여부는 팬아웃과 비아 위치를 검증한 뒤 결정한다.

KiCad 10.0.6에서 변경 후 ERC 전기 오류는 0건이고 PCB 미연결은 101건이다. FT 송수신을 연결한 시험 배선은 BOOT0, TX_COMMIT, HS2 관련 기존 동박과 간격 위반 또는 교차를 일으켜 채택하지 않았다. U204·U210과 FT TX 풀다운 R242의 위치를 함께 검토해 층 전환 공간을 확보한다.

## 확정한 설계

| 항목 | 설계 기준 |
| --- | --- |
| 케이스 | Fischer AKG 41 16 50 |
| Base PCB 본체 | 48.00 × 32.90 mm |
| 공통 Add-on PCB | 40.45 × 14.80 mm 직사각형, A/B 슬롯 공용 |
| 후면 패널 | 안쪽에 깊이 0.80 mm의 PCB 수용 포켓. CAN 플러그는 기존 후면 창을 통해 직접 체결 |
| 후면 CAN 포트 중심 간격 | 15.80 mm |
| 전면 PWR–SMA 가로 간격 | 15.65 mm |

Add-on의 CAN 보호소자 세 개는 후면 커넥터 바로 위에 배치했다. 트랜시버 CAN 핀은 후면을 향하고, 바이패스 커패시터는 각 전원 핀 가까이 배치했다. 이 배치에 맞춰 L3 전원면을 조정했다. 이전 세션에서는 두 슬롯의 공칭 조립 모델에서 간섭 0건을 보고했다. 실물 체결은 확인하지 않았다.

## 마지막으로 확인된 배선 상태

| 보드 | DRC 위반 | 미연결 | 회로도 불일치 | 남은 작업 |
| --- | ---: | ---: | ---: | --- |
| Add-on | 0 | 101 | 0 | 일부 전원·제어 신호를 포함한 미연결 해소 |
| Base | 0 | 80 | 0 | 하네스–DF40 CAN 신호 8개를 포함한 미연결 해소 |

Add-on은 후면 커넥터에서 각 트랜시버까지 HS1·HS2·FT의 H/L 6개 경로에서 동박 연결을 확인했다. 현재 상태는 제작 동결 전이다.

## 작업 파일

아래 경로는 HexCAN 로컬 작업 사본 기준이다.

| 경로 | 내용 |
| --- | --- |
| `hardware/Gateway_Addon/Gateway_Addon.kicad_pro` | 공통 Add-on KiCad 프로젝트 |
| `hardware/Gateway_Base/Gateway_Base.kicad_pro` | Base KiCad 프로젝트 |
| `hardware/verification/Addon-drc.json`, `Base-drc.json` | 보드별 마지막 DRC 결과 |
| `hardware/verification/path-check.json` | CAN 신호 경로 연결 검사 |
| `hardware/verification/mechanical-check.json` | 기구 검사 산출물 |
| `docs/Gateway_Design.docx` | 기존 설계서 |
| `docs/mechanical/` | PCB 외형과 패널 가공 참고 자료 |

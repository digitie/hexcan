# HexCAN

HexCAN 게이트웨이의 KiCad 원본, 설계 문서, 펌웨어를 관리하는 저장소입니다.

| 경로 | 내용 |
| --- | --- |
| [hardware/](hardware/) | Base·Addon 회로도 및 PCB, 공용 KiCad 라이브러리, 검증 산출물 |
| [docs/](docs/) | 설계서, 회로도 PDF, PCB 배치·배선·외형 자료 |
| [firmware/](firmware/README.md) | ESP32-C6 TPMS 디스플레이, 도너 수신 벤치와 OTA |

[2W200 게이트웨이 설계](docs/2w200-gateway.md)와 [캐스퍼 EV 표시 신호 제안서](docs/casper-ev-display-proposal.md)에 차량·도너 CAN 분리, 압력·온도 수집과 EV 신호 후보를 정리했다.

## 하드웨어

RT‑6080 조립에는 Base 한 장과 동일한 3채널 Add-on 두 장을 사용합니다. PCB는 KiCad 10에서 열며, 각 프로젝트는 공용 `hardware/Library/`를 상대 경로로 참조합니다.

- [Gateway Base](hardware/Gateway_Base/Gateway_Base.kicad_pro) · [양면 배선도](hardware/verification/RT6080-base-routing.png) · [배선 검증 결과](docs/routing-review.md)
- [공통 Add-on · 슬롯당 CAN 3채널, J203 포트 1개](hardware/Gateway_Addon/Gateway_Addon.kicad_pro)
- [이전 A/B 통합 설계](hardware/Gateway_Addon_AB/Gateway_Addon_AB.kicad_pro)

공통 Add-on 두 장의 배치, 배선, 기구 검증 결과는 [설계 인수인계](docs/design-handoff.md)에서 확인할 수 있습니다. Base와 Add-on에 사용한 KiCad 풋프린트 원본과 라이선스는 [라이브러리 출처](hardware/Library/HexCAN_KiCad9.md)에 있습니다.

`hardware/verification/`에는 ZIP에 포함된 ERC·DRC 보고서, 넷리스트, 기타 검사 결과를 보관합니다.

## 설계 문서

- [하드웨어 설계 및 제조 검토 기준](docs/hardware-design-guide.md) · [보드별 검토 기록](docs/checklist-review.md)
- [Gateway 설계서](docs/Gateway_Design.docx)
- [Base·Addon 회로도 PDF](docs/schematics/)
- [PCB 배치](docs/PCB_Placement.pdf) 및 [배선](docs/PCB_Routing.pdf)
- [별도로 제공된 PCB 외형 PDF](docs/mechanical/PCB_Outline.pdf) 및 [원본 ZIP의 외형 PDF·DXF](docs/mechanical/archive/)

원본 KiCad ZIP은 로컬에 보관합니다.

## 라이선스

- [저장소 라이선스](LICENSE)
- [Espressif KiCad 라이브러리 라이선스](hardware/Library/Espressif-LICENSE.md)

# HexCAN

Gateway Rev Z의 KiCad 원본, 설계 문서, 펌웨어를 관리하는 저장소입니다.

| 경로 | 내용 |
| --- | --- |
| [hardware/rev-z/](hardware/rev-z/) | Base·Addon 회로도 및 PCB, 공용 KiCad 라이브러리, 검증 산출물 |
| [docs/rev-z/](docs/rev-z/) | 설계서, 회로도 PDF, PCB 배치·배선·외형 자료 |
| [firmware/](firmware/) | 펌웨어 소스 배치 안내. 제공된 자료에는 펌웨어 소스가 없습니다. |

## 하드웨어

KiCad 9에서 각 보드의 프로젝트 파일을 엽니다. 두 프로젝트는 같은 상위 폴더에 있는 `Library/`를 상대 경로로 참조합니다.

- [Gateway Base](hardware/rev-z/Gateway_Base/Gateway_Base.kicad_pro)
- [Gateway Addon](hardware/rev-z/Gateway_Addon/Gateway_Addon.kicad_pro)

`hardware/rev-z/verification/`에는 ZIP에 포함된 ERC·DRC 보고서, 넷리스트, 기타 검사 결과를 보관합니다.

## 설계 문서

- [Gateway 설계서](docs/rev-z/Gateway_Design_RevZ.docx)
- [Base·Addon 회로도 PDF](docs/rev-z/schematics/)
- [PCB 배치](docs/rev-z/PCB_Placement_RevZ.pdf) 및 [배선](docs/rev-z/PCB_Routing_RevZ.pdf)
- [별도로 제공된 PCB 외형 PDF](docs/rev-z/mechanical/PCB_Outline_RevZ.pdf) 및 [원본 ZIP의 외형 PDF·DXF](docs/rev-z/mechanical/archive/)

원본 `Gateway_KiCad_RevZ.zip`은 로컬에 보관합니다.

## 라이선스

- [저장소 라이선스](LICENSE)
- [Espressif KiCad 라이브러리 라이선스](hardware/rev-z/Library/Espressif-LICENSE.md)

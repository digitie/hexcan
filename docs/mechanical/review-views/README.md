# HexCAN 보드·RT6080 조립 사진첩

현재 설계는 Base 한 장에 같은 Add-on을 A·B 슬롯에 한 장씩 장착한다. 아래 이미지는 KiCad PCB와 RT6080 조립 STEP에서 렌더링했다. 각 링크를 열면 원본 크기로 확대할 수 있다.

![Base, Add-on, 조립체 및 RT6080 케이스를 여섯 시점으로 본 미리보기](overview.jpg)

## 각 보드

| 보드 | 부품면 | 뒷면 | 사선 | 풋프린트 확대 도면 |
| --- | --- | --- | --- | --- |
| Base | [부품면 PNG](base-top.png) | [뒷면 PNG](base-bottom.png) | [사선 PNG](base-oblique.png) | [앞면 SVG](base-f-fab.svg) · [뒷면 SVG](base-b-fab.svg) |
| 공통 Add-on | [부품면 PNG](addon-top.png) | [뒷면 PNG](addon-bottom.png) | [사선 PNG](addon-oblique.png) | [앞면 SVG](addon-f-fab.svg) · [뒷면 SVG](addon-b-fab.svg) |

Base J105는 ESP32-C6 UART용, Add-on J202는 STM32 SWD용 2.54 mm 헤더다. 뒷면 보기는 기판을 뒤집어 해당 면을 보는 방향이다. 3D 몸체가 생략된 부품은 양면 풋프린트 도면에서 위치와 외곽을 확인할 수 있다. KiCad 단독 보드 뷰에서 생략된 Base J102·J103 소켓과 Add-on J201 플러그는 아래 확대도에 풋프린트와 공칭 높이로 모델링했다. 리셋 스위치 위치는 풋프린트 도면에서 확인할 수 있다.

## 보드 하면과 커넥터

[조립체 하면과 전원·CAN 포트](underside-ports.png) · [공통 Add-on 하면의 J201·J203](addon-under-connectors.png) · [J201–J102 분리 확대](mezzanine-exploded.png) · [J201–J102 체결 확대](mezzanine-seated.png)

A 슬롯은 Base J102, B 슬롯은 J103에 공통 Add-on의 J201을 체결한다. 두 기판이 마주 보는 면 사이의 공칭 간격은 1.50 mm다. DF40 플러그·소켓의 단순화 모델은 장착 위치와 방향을 보여준다. [플러그 치수](https://www.hirose.com/en/product/p/CL0684-4010-9-51) · [소켓 치수](https://www.hirose.com/en/product/p/CL0684-4005-9-51)

| J203 외부 포트 | 트랜시버 |
| --- | --- |
| 1 GND | 공통 접지 |
| 2 HS1_H · 3 HS1_L | U202 |
| 4 HS2_H · 5 HS2_L | U215 |
| 6 FT_H · 7 FT_L | U203 |

외부 CAN은 J203에만 연결한다. J201.13은 슬롯별 STM32 BOOT0이며 J201.14는 슬롯 IRQ, J201.15–18은 NC다. [회로도](../../../hardware/HexCAN/Gateway_Addon/Addon_CAN_Ingress.kicad_sch) · [슬롯 제어](../../stm32-programming.md)

## 조립체와 케이스

| 시점 | 확인할 곳 |
| --- | --- |
| [조립체 위에서 보기](assembly-top.png) | A·B 슬롯과 세 서비스 헤더의 위치. 왼쪽이 전원 패널 쪽이다. |
| [조립체를 CAN 포트 쪽에서 보기](assembly-rear.png) | 각 Add-on 뒷면의 J203과 Base 후단 절개 위치 |
| [분해 사시도](assembly-exploded.png) | Base와 공통 Add-on 두 장의 대응 위치. Add-on 두 장을 실제 장착 위치에서 수직으로 12 mm 올려 표시했다. |
| [케이스 전면 사선](case-front.png) | 전원 커넥터 개구와 SMA 검토용 원형 개구. SMA 벌크헤드 품번은 미확정이다. |
| [케이스 후면 사선](case-rear.png) | 두 CAN 포트와 각각의 패널 개구 |
| [케이스 내부 절개](case-cutaway.png) | 압출 본체와 패널 윗부분을 바닥에서 13.2 mm 높이로 잘라 보드와 레일을 드러낸 모습 |
| [서비스 헤더 위치 횡단면](case-header-section.png) | CAN 포트 쪽에서 바라본 단면. 왼쪽이 A 슬롯이다. J202 핀 끝에서 천장까지 공칭 6.85 mm가 남는다. |

헤더 최대 외형에서 공칭 측면 레일까지 A 슬롯 **7.197 mm**, B 슬롯 **5.897 mm**가 남는다. 횡단면에는 공칭 헤더를 표시했다. Base 전원 커넥터 J106은 조립 뷰에서 설계 외형으로 표시했고, 케이블·체결 나사는 생략했다. 실물 조립 공차와 케이블 굽힘은 별도 확인 항목이다. [치수 및 기구 검토](../RT6080-fit.md) · [조립 STEP](../RT6080-assembly.step) · [서비스 헤더 검증 수치](../../../hardware/verification/service-headers.json)

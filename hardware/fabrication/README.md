# HexCAN 및 TwoCAN 시제품 발주 자료

[수량·재고·공정 검토](../../docs/pilot-build.md) · Base U102 수량과 TwoCAN L102 외부 조달을 확인한다.

> **제작 승인 보류** · [4층 SPI 배선, 비아 충전 지시 및 RT-6080 레일 가공 사양](../../docs/preflight-rt6080.md)

한 세트는 Base 한 장과 동일한 Add-on 두 장이다. PCB 주문은 보드별로 분리한다. 조립 발주 시 같은 행의 BOM과 CPL을 함께 사용한다.

| 보드 | PCB | BOM · CPL | 세트당 기판 | 기판당 실장 |
| --- | --- | --- | ---: | ---: |
| Base | [Gerber·드릴](Base/Base-PCB.zip) | [BOM](Base/BOM.csv) · [CPL](Base/CPL.csv) | 1장 | 167개 |
| Add-on A·B 공통 송수신형 | [Gerber·드릴](Addon/Addon-PCB.zip) | [BOM](Addon/BOM.csv) · [CPL](Addon/CPL.csv) | 2장 | 106개 |
| TwoCAN 지휘 노드 | [Gerber·드릴](TwoCAN/TwoCAN-PCB.zip) | [BOM](TwoCAN/BOM.csv) · [CPL](TwoCAN/CPL.csv) | 독립 2장 | 109개 |

J101은 [Base 하단 4홀](../verification/J101-bottom.png)로 기본 DNP다. 직결 사양에서는 J106을 실장하지 않고 아래에서 1 B+, 2 GND, 3 IG1, 4 GND를 배선한다. 두 입력은 같은 넷이다.

HexCAN 한 세트의 CPL 실장 수는 379개다. 수작업 납 브리지 6곳은 별도다.

## PCB 및 조립 업체 전달 사항

- **TwoCAN** uses 4 layers and 1.6 mm finished thickness. Quote separately with both sides tented. None of the 210 plated Ø0.20 mm via drills intersects an SMD land. Do not open vias under U104. Confirm the nominal 0.10 mm minimum drill-edge to land clearance, mask registration, stencil and U201 corner lands in DFM. Keep all exposed pads soldered. See the [Gerber detail](../../docs/TwoCAN/thermal-vias.png). Use the new CPL with this ZIP.

- [VIPPO tool list](../verification/vippo.csv) covers 574 Base, 267 Add-on and 210 TwoCAN holes per board. Confirm filled, planarized and copper-capped holes for the 37 Base land overlaps (29 vias and 8 component drills), including the U104 SPI pads. Include Add-on U215 pad 9 at CAM (17.25, 0.20) mm and both Base C111 pad 2 vias at CAM (13.08, 6.78) and (12.655, 4.685) mm. Require written CAM confirmation. Use the [machined 2 mm rail enclosure](../../docs/mechanical/RT6080-body-2mm.step).

- Base: 4-layer, 1.6 mm FR-4, stackup **JLC04161H-7628**. Add-on: 4-layer, **1.0 mm** finished thickness. Confirm the 1.0 mm production stackup with the fabricator before ordering. For Base and Add-on use **Copper Paste Filled & Capped** including vias in solder lands. Base drill sizes are 0.20/0.25/0.30 mm and Add-on drill sizes are 0.20/0.30 mm for these vias. Base U102 exposed pad 9 has eight Ø0.20 mm plated thermal holes (2 × 4). In the PTH drill file these are at x = 27.35/28.65 mm and y = 1.30/2.60/3.90/5.20 mm (all eight combinations, fabrication origin). They are numbered component pads in KiCad. Include all eight in the filled-and-capped process. The four at board coordinates x = 107.35/108.65 mm, y = 96.10/97.40 mm overlap the solder paste. Verify them against the drill and paste plots in fab CAM. Inspect the new U111 HVQFN pin 1 orientation and grounded exposed pad 17. The old U111 pad 6 via overlap is gone. Add-on U201 pad 49 contains eight vias. Confirm a flat solderable finish, stencil apertures and exposed-pad paste coverage in assembly DFM. Select the filled-and-capped option for **Base and Add-on**. [JLCPCB process capabilities](https://jlcpcb.com/capabilities/pcb-capabilities)
- Base USB D+/D−: **90 Ω differential** on the uniform F.Cu section, 0.261 mm trace / 0.180 mm edge gap referenced to L2 GND. Nominal L1–L2 prepreg is 0.2104 mm, outer copper 0.035 mm, inner copper 0.0152 mm and a 1.065 mm core. Confirm the production cross section and tolerance with the fabricator. Record coupon/TDR results if ordered. Reconfirm the differential target on the four-layer stack. Fanout, vias and connector transitions require separate assessment. [JLCPCB stackup](https://jlcpcb.com/features/4-layer-pcb) · [계산 근거](../../docs/routing-review.md)
- Assemble **two identical bidirectional Add-ons** per Base using the same BOM and CPL. Fit U208, U209 and U210 (C5217868) on each. Leave the solder jumpers open at reflow for initial power and programming checks. The bench technician closes and tests all six links after these checks, before final stacking.

## 실장 방향 검수

Gerber·드릴과 CPL은 동일한 KiCad 보조 원점 기준이다. CPL의 좌표는 양면 모두 상면에서 본 X/Y(mm), 회전은 반시계 방향이다. 음수 좌표도 유효하다. 하면 조립도는 보드를 뒤집어 보는 방향으로 미러했다. 핀 1 좌표표는 CPL과 같은 상면 좌표계를 쓴다. 업체 미리보기에서 실제 핀 1·다이오드 극성·커넥터 개구 방향을 조립도와 대조한다. 부품 라이브러리의 회전 기준이 다르면 해당 부품의 회전을 조정한다. [JLCPCB CPL 규격](https://jlcpcb.com/help/article/pick-place-file-for-pcb-assembly)

| 보드 | 조립도 | PCB 패드 1 좌표 |
| --- | --- | --- |
| Base | [상면](Base/top-assembly.pdf) · [하면](Base/bottom-assembly.pdf) | [좌표표](Base/pad1-reference.csv) |
| Add-on | [상면](Addon/top-assembly.pdf) · [하면](Addon/bottom-assembly.pdf) | [좌표표](Addon/pad1-reference.csv) |

## 양방향 벤치 조립 및 인수 시험

1. 외부 CAN을 분리하고 점퍼가 열린 상태에서 초기 전원 검사를 한다. Base에는 `base-c6` DUAL, 두 Add-on에는 `stm32-addon` 물리 보드용 이미지를 준비한다.
2. 전원을 분리하고 두 Add-on 각각에서 **JP201(HS1, 상면), JP202(HS2, 상면), JP203(FT, 하면)** 양 패드를 납으로 연결한다. 페이스트 개구가 없어 리플로우만으로는 연결되지 않는다. 최종 체결 전에 여섯 곳 모두 양 패드 간 연속성과 인접 동박 단락 여부를 검사한다.
3. 차량과 분리된 벤치에서 동일 종류의 포트끼리 연결하고 채널에 맞는 종단과 비트율을 설정한다. 전원을 다시 인가해 여섯 포트가 모두 RO이고 송신 OE가 Low인지 확인한다. 점퍼는 래치의 D 입력을 연결하며 송신 승인에는 펌웨어의 채널별 RW 설정과 `GW ARM`이 필요하다.
4. 대응 포트 쌍을 RW로 승인하고 독립 CAN 분석기로 A→B와 B→A를 각각 시험한다. 방향별로 다른 식별자·데이터를 보내 상대 슬롯에서 같은 프레임을 수신하는지 확인한다. HS1·HS2에서는 CAN FD, FT에서는 Classic CAN으로 시험한다. 나머지 포트는 RO로 유지하고, 다음 쌍으로 넘어가기 전에 승인을 해제한다. 정상 전압에서 통신 상실 시 송신이 차단되는 시간은 별도의 실측 항목이다. [부팅 및 고장 시험](../../docs/slot-boot.md)

재생성에는 KiCad 10의 Python과 CLI를 사용한다. 저장소 루트에서 KiCad Python으로 `hardware/fabrication/export.py Base`, `hardware/fabrication/export.py Addon`, `hardware/fabrication/export.py TwoCAN`을 각각 실행한다. CLI가 PATH에 없으면 `--cli`로 위치를 지정한다.

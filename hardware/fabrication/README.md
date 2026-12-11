# HexCAN 초도 시제품 발주 자료

한 세트는 Base 한 장과 동일한 Add-on 두 장이다. PCB 주문은 보드별로 분리한다. 조립 발주 시 같은 행의 BOM과 CPL을 함께 사용한다.

| 보드 또는 실장 옵션 | PCB | BOM · CPL | 실장 수량 |
| --- | --- | --- | ---: |
| Base | [Gerber·드릴](Base/Base-PCB.zip) | [BOM](Base/BOM.csv) · [CPL](Base/CPL.csv) | 139 |
| Add-on 기본형 | [Gerber·드릴](Addon/Addon-PCB.zip) | [BOM](Addon/BOM.csv) · [CPL](Addon/CPL.csv) | 105 |
| Add-on 수신 전용 벤치형 | 위와 동일 | [BOM](Addon/rx-only/BOM.csv) · [CPL](Addon/rx-only/CPL.csv) | 102 |

## PCB 및 조립 업체 전달 사항

- Both boards: 4-layer, 1.6 mm FR-4, stackup **JLC04161H-7628**. Use **epoxy-filled, copper-capped plated vias** including vias in solder lands. Base drill sizes are 0.20/0.25/0.30 mm and Add-on drill sizes are 0.20/0.30 mm for these vias. Base U111 pad 6 and Add-on U201 exposed pad 49 are inspection points. U201 pad 49 contains three vias. Confirm a flat solderable finish, stencil apertures and exposed-pad paste coverage in assembly DFM. Select the filled-and-capped option on **both** 4-layer quotes. [JLCPCB process capabilities](https://jlcpcb.com/capabilities/pcb-capabilities)
- Base USB D+/D−: **90 Ω differential** on the uniform F.Cu section, 0.261 mm trace / 0.180 mm edge gap referenced to L2 GND. Nominal L1–L2 prepreg is 0.2104 mm, outer copper 0.035 mm, inner copper 0.0152 mm and core 1.065 mm. Confirm the production cross section and tolerance with the fabricator. Record coupon/TDR results if ordered. The 90.09 Ω calculation applies to this section. Fanout, vias and connector transitions require separate assessment. [JLCPCB stackup](https://jlcpcb.com/features/4-layer-pcb) · [계산 근거](../../docs/routing-review.md)
- For the **RX-only** assembly, leave U208, U209 and U210 unpopulated on each Add-on. Keep JP201–JP203 open. The supplied common paste Gerbers depict the fully populated board. Confirm stencil treatment for the three DNP footprints if ordering the RX-only assembly.

## 실장 방향 검수

Gerber·드릴과 CPL은 동일한 KiCad 보조 원점 기준이다. CPL의 좌표는 양면 모두 상면에서 본 X/Y(mm), 회전은 반시계 방향이다. 음수 좌표도 유효하다. 하면 조립도는 보드를 뒤집어 보는 방향으로 미러했다. 핀 1 좌표표는 CPL과 같은 상면 좌표계를 쓴다. 업체 미리보기에서 실제 핀 1·다이오드 극성·커넥터 개구 방향을 조립도와 대조한다. 부품 라이브러리의 회전 기준이 다르면 해당 부품의 회전을 조정한다. [JLCPCB CPL 규격](https://jlcpcb.com/help/article/pick-place-file-for-pcb-assembly)

| 보드 | 조립도 | PCB 패드 1 좌표 |
| --- | --- | --- |
| Base | [상면](Base/top-assembly.pdf) · [하면](Base/bottom-assembly.pdf) | [좌표표](Base/pad1-reference.csv) |
| Add-on | [상면](Addon/top-assembly.pdf) · [하면](Addon/bottom-assembly.pdf) | [좌표표](Addon/pad1-reference.csv) |

수신 전용형은 MCU TX와 세 트랜시버의 TXD 사이에 있는 버퍼를 미실장한다. R204·R206·R210은 각 TXD를 recessive로 풀업한다. 이 구성에서는 로컬 CAN ACK도 제공하지 않으므로 통신 시험에는 ACK를 보내는 다른 노드가 필요하다. 기본형의 JP201–JP203은 래치의 D 입력을 제어한다. 이미 활성화된 송신을 즉시 끄는 스위치로 쓰지 않는다. 어느 옵션도 정상 전압에서 동작하는 독립 하트비트 감시기의 차단 시간 검증을 대신하지 않는다. [부팅 및 고장 시험](../../docs/slot-boot.md)

재생성에는 KiCad 10의 Python과 CLI를 사용한다. 저장소 루트에서 KiCad Python으로 `hardware/fabrication/export.py Base`와 `hardware/fabrication/export.py Addon`을 각각 실행한다. CLI가 PATH에 없으면 `--cli`로 위치를 지정한다.

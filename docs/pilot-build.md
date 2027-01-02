# G474 시제품 검토 · 2027-01-02

**HexCAN 1세트와 TwoCAN 2장**이 목표다. 세 기판 모두 4층 양면 실장이다. [제조 자료](../hardware/fabrication/)는 분리 발주용으로 생성했다. 재고 예약과 업체 CAM 승인이 남아 있다.

## 설계 변경과 확인

- Add-on과 TwoCAN U201을 [STM32G474CEU6](https://www.st.com/resource/en/datasheet/stm32g474ce.pdf)로 변경했다. UFQFPN48과 핀 할당을 유지했다. 이후 TwoCAN은 패드 내 비아를 제거하면서 재배선했다. 이전 넷리스트와 공통 핀을 비교했을 때 연결 변경은 TwoCAN U103·U105에 한정된다. VBAT 100 nF C236은 핀에서 각각 0.92 / 1.01 mm 거리다.
- Base U106 입력에 C164 4.7 µF를 1.78 mm 거리에 추가했다. U107.10과 C125의 패드 중심 거리는 12.04 → 3.96 mm, Add-on U203.14와 C214는 10.9 → 1.06 mm로 줄였다. C151은 25 V로 변경했고 C141·C149·R146·R246의 조달 코드를 갱신했다.
- [TwoCAN Rev D 저전압 감시](TwoCAN/power.md)는 STM32·송신 타이머와 ESP_EN을 독립 제어한다. 감시부는 약 33.4 µA로 추산했다. 상승 최악값과 절전 출력 하한 사이 정적 여유가 약 10 mV여서 9/12/16 V에서 저온·경부하 재시작과 600 mA 부하 변동 시험이 필요하다. 의도한 저전압 시 송신 차단과 새 승인 전 TX_OE Low도 확인한다.
- HexCAN Add-on과 C6의 OTA 보드 식별자를 0x474로 통일했다. 이전 0x473 이미지를 거부하므로 C6와 Add-on을 함께 갱신한다. ROM GET ID 0x469만으로는 두 품종을 구별할 수 없다. STM32CubeG4 v1.6.1로 실보드·릴리스·루프백·주차 빌드를 확인했다. ESP-IDF v6.1.1에서 Base C6 DUAL 빌드도 통과했다. STM32 호스트 시험 30건과 OTA 시험 5건, C6 ROM 및 이미지 검사 호스트 시험을 통과했다. 차량과의 통신 및 실물 플래싱은 미검증이다.

| 보드 | 기판당 실장 | ERC 오류·경고 / DRC 위반 / 미연결 / 불일치 | 제조 동박과 대조한 패드·비아 | 랜드 교차 / 검사 홀 |
|---|---:|---|---:|---:|
| [Base](../hardware/verification/Base-drc.json) | 167 | 0 / 0 / 0 / 0 | 1,147 | 37 / 574 |
| [Add-on](../hardware/verification/Addon-drc.json) | 106 | 0 / 0 / 0 / 0 | 657 | 159 / 267 |
| [TwoCAN 지휘 노드](TwoCAN/checks.md) | 109 | 0 / 0 / 0 / 0 | 640 | 0 / 210 |

[제조 ZIP과 PCB 해시](../hardware/verification/fabrication-package.json) · Gerber와 IPC-D-356 대조에서 단선·단락·동박 누락·드릴 누락 각 0건. 압축을 푼 파일과 BOM·CPL 묶음 검사도 각 오류·경고 0건이다. [Base SPI](../hardware/verification/Base-spi-ground.json)와 두 MCU 보드의 SPI는 해당 신호 비아 자체의 절연부를 제외한 배선 중심선 기준면 공백이 0이다. 기판 실측, 접촉 신뢰성, 부품 방향과 업체 생산성 판정은 별도다.

## JLCPCB 조립과 비용

[TwoCAN 2장 최신 재산정](TwoCAN/cost.md)은 부품·조립비 284.26–305.27 USD다. 아래 비교표는 패드 내 비아 제거 전의 추정이다. TwoCAN은 [새 제조 파일](../hardware/fabrication/TwoCAN/)로 양면 텐팅 조건을 다시 견적받는다. 공정 변경에 따른 절감액은 반영하지 않았다.

[Economic PCBA](https://jlcpcb.com/capabilities/pcb-assembly-capabilities)는 지정 사양의 단면 실장 소량 서비스다. [가격표](https://jlcpcb.com/help/article/pcb-assembly-price)에서 준비비 $8.18, 스텐실 $1.53, 확장 부품 피더당 $3.07이다. 지금의 세 기판은 양면 실장이므로 Standard를 적용한다. 최소 2개 제약으로 Base 한 장이 남는다. 소형 기판은 70 × 70 mm 이상 패널, 작업 레일과 기준 마크를 업체와 확인한다.

| 수량 | 실장 점수 | 부품비 추산 | 부품 + 조립비 추산(USD) |
|---|---:|---:|---:|
| 수요 기준 Base 1 + Add-on 2 + TwoCAN 2 | 597 | 309.79 | 818.40–902.85 |
| Standard 각 2장 | 764 | 370.76 | 880.28–964.73 |
| └ Base 2장 | 334 | 159.50 | 359.21–393.99 |
| └ Add-on 2장 | 212 | 95.87 | 236.78–265.44 |
| └ TwoCAN 2장 | 218 | 115.39 | 284.28–305.29 |

- [각 2장 조달표](../hardware/verification/pilot-parts.csv)는 공개 재고와 구간 단가를 조회한 시점의 추정이다. 주문별 실장 수량에 손실분을 더한 값과 최소 실장 구매량 중 큰 값을 썼다. 양면 준비 $51.12, 스텐실 $16.42, 주문당 $0.95, 패드당 $0.0016, 피더당 $1.53, X선 검사 대상 기판당 8/7/5개를 가정했다. 피더를 코드별 또는 면별로 계산하고 지그 $0–16.42를 반영한 범위다. 기판 제작·비아 충전·운송·세금·외부 조달 가산금·케이스·하네스는 별도다.
- **분리 조립을 권장한다.** [공통 부품 합산 구매](https://jlcpcb.com/help/article/how-to-build-your-own-parts-library-in-jlcpcb)는 손실분을 그대로 두고 수량 구간만 합칠 때 수요 기준 $3.92, 각 2장 기준 $3.14 절감이다. 후자는 C417134·C5217868·C7469913 세 코드에서만 차이가 난다. 별도 조립 작업의 피더 비용은 유지된다.
- **혼합 패널**은 같은 1.6 mm 적층을 확정한 Base 한 장과 TwoCAN 한 장을 가공 탭으로 붙여 조립하고 떼는 방식이다. 2패널이면 각각 두 장이다. 1.0 mm Add-on은 분리한다. 다른 설계 추가비 $51.12가 준비비 절감을 상쇄한다. 공통 14종 중 같은 면에서 겹치는 조합은 9개다. 스텐실 한 벌과 피더 중복만 줄이면 $30.19–37.84 절감 가능성이 있으나 추가 면적·가공·검사·수율 비용은 미포함이다.

## 발주 전 확인

1. [G474](https://jlcpcb.com/partdetail/C1235412) 4개와 [TPS3842](https://jlcpcb.com/partdetail/C43131314) 4개는 조회 당시 각각 490개와 14개였다. [Base U102 LMR36520ADDAR](https://jlcpcb.com/partdetail/C2879422)는 1개로 각 2장 기준 한 개 부족하다. C1858393·C89632도 사전구매 표시가 0이어서 실제 배정 가능 여부를 확인한다.
2. TwoCAN L102 [Würth 74438335022](https://www.we-online.com/components/products/datasheet/74438335022.pdf)는 정확한 코드가 없어 조립 BOM에서 LCSC 칸을 비워 두었다. [DigiKey](https://www.digikey.com/en/products/detail/w%C3%BCrth-elektronik/74438335022/4386830) 기준 개당 $1.20를 가정했다. [Global Sourcing](https://jlcpcb.com/features/global-sourcing-parts) 견적과 매칭 확인이 필요하다.
3. **Base와 Add-on**의 패드 내 비아에는 충전·평탄화·동도금 캡이 필요하다. [JLCPCB의 신규 2·4층 에폭시 공정 중단 공지](https://jlcpcb.com/news/poxy-filled-capped-service-suspension-2026)에 따라 이 두 기판의 4층 신규 주문은 **Copper Paste Filled & Capped**를 지정한다. 동등한 공정은 업체 확인 후 가능하다. 일반 텐팅이나 잉크 막음으로 대체하지 않는다. [좌표 목록](../hardware/verification/vippo.csv)에서 Base U102.9의 부품 도금홀 8개까지 양면 캡 처리에 포함됐는지 서면으로 확인한다.
4. [PCBA 공정 기준](https://jlcpcb.com/capabilities/pcb-assembly-capabilities)과 대조해 J102·J103의 0.20 mm 및 J201의 0.23 mm 랜드 폭을 특별 확인한다. Base USB 90 Ω 단면과 [케이스 레일·적층 조건](preflight-rt6080.md)을 확정한다.

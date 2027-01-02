# TwoCAN 2장 비용 재산정

2027-01-02 · [보드 및 조립 자료](../../hardware/fabrication/TwoCAN/) · [품목별 수량과 단가](../../hardware/verification/TwoCAN/cost-x2.csv)

TwoCAN 지휘 노드 2장에 대한 **부품 및 양면 Standard PCBA 소계는 $284.26–305.27**이다. 한 장당 $142.13–152.64다. 제조사 주문서가 확정되기 전의 예산이며 배송비, 세금, PCB 제작비, 외부 조달 수수료, 하네스와 두 MirrorIMS 기판은 별도다.

| 항목 | 산정 근거 | USD |
|---|---|---:|
| 부품 | 54종, 218개 실장, 손실분과 최소 수량 적용 시 구매 673개 | 115.37 |
| 양면 준비 및 스텐실 | 51.12 + 16.42 | 67.54 |
| 피더 | 코드 54종 또는 면별 57회 × 1.53 | 82.62–87.21 |
| 실장 | 866 접합점 × 0.0016 | 1.39 |
| X선 | 기존 가정 유지, 5개/장 × 2장 × 1.64 | 16.40 |
| 포장 및 배치 확인 | 0.50 + 면적 가산 약 0.001 + 0.45 | 0.95 |
| 지그 | 필요 시 2개 × 8.21 | 0–16.42 |
| **합계** | 반올림 전 합산 | **284.26–305.27** |

[공식 조립 요금표](https://jlcpcb.com/help/article/pcb-assembly-price)를 적용했다. 피더의 중복 산정, X선 검사 대상, 지그 및 패널 조건에 따라 바뀐다. 기존 $284.28–305.29도 PCB 가공비를 제외한 금액이다. 이번 차이는 부품 단가 갱신분이다.

- JLCPCB 공개 부품 페이지 53개에서 단가 구간과 최소 수량을 대조했다. [U101 LMR36510ADDAR](https://jlcpcb.com/partdetail/C1858393)는 조회 당시 재고 28개, 사전 구매 가능 0개라 주문 매칭이 필요하다. [U103·U105](https://jlcpcb.com/partdetail/C43131314)는 4개 필요하며 사전 구매 가능 수량은 12개였다. 재고는 미예약이다.
- L102는 [Würth 74438335022](https://www.we-online.com/components/products/datasheet/74438335022.pdf) 2개에 기존 외부 조달 가정 $1.20/개를 유지했다. CSV의 L102는 부품 위치이며 LCSC 코드가 아니다.
- 48 × 32.9 mm, 1.6 mm 4층. 패드와 겹치는 드릴 39개를 모두 제거해 충전·평탄화·동도금 캡을 제외하고 양면 텐팅으로 견적을 요청할 수 있다. 다만 **210개가 모두 홀 0.20 / 외경 0.40 mm**다. [공식 견적 안내](https://cart.jlcpcb.com/quote?orderType=1)에서 소구경 비아 가산 가능성이 있으므로 제조사 CAM에 확인한다. [4층 홍보가](https://jlcpcb.com/features/4-layer-pcb)는 기본 옵션의 5장 가격이어서 이 보드의 양면 실장용 패널 견적에 적용하지 않았다. 같은 수량·패널·표면처리에서 기존 충전안과 현 텐팅안의 실제 PCB 가공비 차액이 절감액이다.

## 유통사별 재고와 단가

2027-01-02 조회 · [54종 비교표와 품목별 원문 링크](../../hardware/verification/TwoCAN/sourcing-x2.csv)

두 장의 실장 BOM에서 U202와 U215는 풋프린트가 다르지만 같은 품번이므로 합산했다. JLCPCB와 LCSC는 같은 제조사 품번 53종의 공개 페이지에서 수량별 USD 단가를 확인했다. JLCPCB의 손실분과 최소 수량을 반영한 구매 수량을 기준으로 LCSC는 최소 주문량과 판매 단위에 맞춰 올림했다.

| 비교 범위 | JLCPCB | LCSC |
|---|---:|---:|
| 양쪽 표시 재고가 충분한 51종 | $104.19 | $117.35 |
| 53종 표시가 합계 | $112.97 | $126.18 |
| 구매 수량 이상 표시된 품목 | 53종 | 51종 |
| 주문 전 확인할 품목 | U101 사전 구매 0개 | [U104](https://www.lcsc.com/product-detail/C20627095.html)와 [R102](https://www.lcsc.com/product-detail/C852664.html) 즉시 출고 0개 |

LCSC의 53종 합계에는 품절 2종의 표시가가 포함된다. 표에서 제외한 L102는 JLCPCB 코드가 없어 [DigiKey](https://www.digikey.com/en/products/detail/w%C3%BCrth-elektronik/74438335022/4386830)와 [Mouser](https://www.mouser.com/en/ProductDetail/Wurth-Elektronik/74438335022)의 개당 $1.20을 적용했다. JLCPCB 기준 부품 예산은 $112.97 + $2.40 = **$115.37**이다.

### 외부 조달 후보

미국 DigiKey 12종과 Mouser 6종의 공개 검색 결과에 기록된 단가와 재고를 비교했다. 검색 결과는 시차가 있어 주문 시 재확인이 필요하다. CSV의 빈칸은 미조회 또는 미등록, 재확인 표시는 재고 정보가 서로 달랐던 경우다.

| 위치 | 수량 | JLCPCB 단가 | 외부 단가 | 2장 단가 차액 합계 |
|---|---:|---:|---:|---:|
| U103·U105 | 4 | [$4.0165](https://jlcpcb.com/partdetail/C43131314) | [Mouser $1.99](https://www.mouser.com/en/ProductDetail/Texas-Instruments/TPS3842A011DRLRQ1) | $8.11 |
| U101 | 2 | [$4.6603](https://jlcpcb.com/partdetail/C1858393) | [DigiKey $2.78](https://www.digikey.com/en/products/detail/texas-instruments/LMR36510ADDAR/11636562) | $3.76 |
| Y202 | 2 | [$2.6373](https://jlcpcb.com/partdetail/C2450098) | [DigiKey $1.09](https://www.digikey.com/en/products/detail/ecs-inc/ECS-327-6-12RR-TR/9953229) | $3.09 |

세 품목의 외부 단가를 그대로 적용하면 부품비는 **$100.41**이다. [JLCPCB Global Sourcing](https://jlcpcb.com/features/global-sourcing-parts)의 실제 견적은 공급사 지역, 주문 수량, 취급·재포장·건조 비용 등에 따라 달라진다. L102만 외부 조달하는 경우보다 추가 비용이 $14.96 미만이면 절감 효과가 있다. 먼저 L102와 U101의 조달 가능 여부를 확인한다.

[U201 STM32G474CEU6](https://jlcpcb.com/partdetail/C1235412)는 JLCPCB 490개, 개당 $19.6188이다. [DigiKey $9.38](https://www.digikey.com/en/products/detail/stmicroelectronics/STM32G474CEU6/10326774)와 [Mouser $9.90](https://www.mouser.com/en/ProductDetail/STMicroelectronics/STM32G474CEU6)은 모두 재고 0개로 표시돼 절감액에서 제외했다.

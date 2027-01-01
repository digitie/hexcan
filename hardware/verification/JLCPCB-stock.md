# HexCAN JLCPCB 조립 재고 이력

현재 G474 기준은 [시제품 검토](../../docs/pilot-build.md)와 [통합 조달표](pilot-parts.csv)를 참조한다.

2026-12-09 13:10 KST 조회. Base 1장과 동일한 Add-on 2장의 기본 실장 부품은 333개, 중복을 합친 JLCPCB 코드는 100종이다. 두 회로도에서 BOM을 다시 내보내 참조번호와 코드를 대조했다. 필요량은 순수 실장 수량이며 생산 손실분과 작업별 최소 수량은 제외했다.

## GPIO 확장 IC

2026-12-28 U111 교체품은 [NXP PCA9538ABSHP · C128391](https://jlcpcb.com/partdetail/C128391)이다. 해외 재고와 사전구매 가능 수량은 각각 399개였다. 세트당 1개이며 예약 수량은 없다. 아래는 교체 전 기록이다.

2026-12-11 기준 Base U111은 TI TCA9538PWR, TSSOP-16, JLCPCB C2652286(Extended)이며 한 세트에 한 개가 필요하다. JLCPCB 상세 데이터의 해외 재고는 1,973개, 사전구매 가능 수량은 1,956개다. 조립 창고 배정 수량은 주문 시 확인한다. 현재 세트의 실장 수량은 349개다. [JLCPCB 부품 상세](https://jlcpcb.com/partdetail/TCA9538PWR/C2652286) · [현재 BOM](../../docs/BOM.md)

## 발주 전 확인할 품목

2026-12-10 KST에 서비스 헤더 **LXWCONN 254PZ-2x3P-SMT-H2.5-PA6.0 (C54930135)**의 JLCPCB 실장 재고 250개, 사전구매 가능 수량 249개를 확인했다. Base J105 한 개와 두 Add-on의 J202 각 한 개로 한 세트에 3개가 필요하다. 12월 9일의 333개 집계에 이 세 개를 추가한 당시 실장 수량은 336개다. [JLCPCB 부품 상세](https://jlcpcb.com/partdetail/LXWCONN-254PZ_2x3P_SMT_H2_5_PA60/C54930135)

- **Add-on R253**의 조달 코드를 330 Ω 설계값에 맞춰 YAGEO RC0201FR-07330RL(**C274872**, 0201, ±1%, 50 mW)로 수정했다. 두 장에 2개가 필요하다. [JLCPCB 부품 상세](https://jlcpcb.com/partdetail/YAGEO-RC0201FR07330RL/C274872)

- **Base Q105·Q106**의 지정 MOSFET은 재고 23개로, 실장 수량만 계산하면 11세트분이다. **Base U103**은 19개이며 세트당 1개가 필요하다. [MOSFET](https://jlcpcb.com/partdetail/C7012549) · [아날로그 스위치](https://jlcpcb.com/partdetail/C2673130)

## CAN 트랜시버 디커플링 커패시터 선정

2026-12-09 17:11 KST에 JLCPCB 공식 부품 페이지에서 R253과 아래 세 코드를 재조회했다. C211·C232는 5V_CAN, C212·C233은 3V3_SYS와 GND 사이에 있다. 세 부품 모두 100 nF ±10%, X7R, 0201(0.6 × 0.3 mm)이다.

| 구분 | 제조사 품번 | 정격 | 재고 | 사전구매 가능 | JLCPCB |
| --- | --- | ---: | ---: | ---: | --- |
| 이전 지정 | Murata Electronics GRM033Z71A104KE14D | 10 V | 5,448 | 0 | [C161494](https://jlcpcb.com/partdetail/C161494) |
| 현재 지정 | CCTC TCC0201X7R104K100ZT | 10 V | 586,218 | 573,157 | [C7393837](https://jlcpcb.com/partdetail/C7393837) |
| 대체 후보 | Murata Electronics GRM033Z71C104KE14D | 16 V | 195,971 | 174,359 | [C668346](https://jlcpcb.com/partdetail/C668346) |

C211·C212·C232·C233을 기존 17개 위치와 동일한 CCTC C7393837로 통일했다. 공통 Add-on 1장에 21개, A/B 두 장에 42개를 실장한다. Murata C668346은 같은 풋프린트의 16 V 대체 후보다. 5 V 바이어스에서의 실효 용량은 미검증이다.

## 전체 품목

각 행은 JLCPCB 공식 상세 페이지에서 해당 코드와 제조사 품번을 일치시킨 조회값이다. 재고 열은 `overseasStockCount`, 사전구매 가능 열은 `canPresaleNumber`다. 수량은 예약·확정 전 시점의 값이다. Add-on 참조번호는 한 장 기준이며 세트 수량에는 두 장이 반영되어 있다.

| JLCPCB 코드 | 제조사 품번 | Base 참조번호 | Add-on 참조번호 | 세트 필요 | 재고 | 사전구매 가능 |
| --- | --- | --- | --- | ---: | ---: | ---: |
| [C274872](https://jlcpcb.com/partdetail/C274872) | RC0201FR-07330RL | — | R253 | 2 | 1,164,991 | 1,123,231 |
| [C7012549](https://jlcpcb.com/partdetail/C7012549) | SQSA12CENW-T1_GE3 | Q105, Q106 | — | 2 | 23 | 23 |
| [C2673130](https://jlcpcb.com/partdetail/C2673130) | TS5A3166QDCKRQ1 | U103 | — | 1 | 19 | 17 |
| [C1509297](https://jlcpcb.com/partdetail/C1509297) | TPS389001DSER | U110 | U211, U212 | 5 | 168 | 131 |
| [C2450098](https://jlcpcb.com/partdetail/C2450098) | ECS-.327-6-12RR-TR | Y101 | Y202 | 3 | 168 | 166 |
| [C2076052](https://jlcpcb.com/partdetail/C2076052) | CRGP2512F120R | — | R260, R261, R262, R263 | 8 | 959 | 838 |
| [C2921541](https://jlcpcb.com/partdetail/C2921541) | CAS-220TB1 | — | SW202 | 2 | 251 | 83 |
| [C5889706](https://jlcpcb.com/partdetail/C5889706) | RP0402BRE0710KL | R115, R131, R140, R144, R146 | — | 5 | 743 | 392 |
| [C852622](https://jlcpcb.com/partdetail/C852622) | RT0402BRD071K91L | R148 | — | 1 | 202 | 76 |
| [C417134](https://jlcpcb.com/partdetail/C417134) | GCJ32ER71C226KE01L | C108, C109, C129, C143 | — | 4 | 1,438 | 1,408 |
| [C7469913](https://jlcpcb.com/partdetail/C7469913) | ESD2CAN24DCKRQ1 | — | D201, D202, D203 | 6 | 3,326 | 3,245 |
| [C342588](https://jlcpcb.com/partdetail/C342588) | C2012C0G2A472JT000N | — | C214 | 2 | 1,549 | 1,484 |
| [C1342773](https://jlcpcb.com/partdetail/C1342773) | STM32G473CEU6 | — | U201 | 2 | 1,574 | 1,407 |
| [C385893](https://jlcpcb.com/partdetail/C385893) | EMK107B7105KAHT | C114 | — | 1 | 798 | 720 |
| [C852492](https://jlcpcb.com/partdetail/C852492) | RT0402BRD0711K3L | — | R255 | 2 | 1,697 | 1,676 |
| [C861325](https://jlcpcb.com/partdetail/C861325) | RT0603BRD0732KL | — | R246 | 2 | 1,954 | 1,815 |
| [C376994](https://jlcpcb.com/partdetail/C376994) | TCC0805X7R474K500FT | C105 | — | 1 | 1,048 | 1,048 |
| [C143978](https://jlcpcb.com/partdetail/C143978) | AF0201FR-0710KL | — | R201, R240, R241, R242, R248, R204, R205, R206, R207, R210, R216, R218, R223, R225, R226, R227 | 32 | 35,240 | 35,065 |
| [C185313](https://jlcpcb.com/partdetail/C185313) | RC0603FR-076R8L | — | R264, R265 | 4 | 4,407 | 4,382 |
| [C2998207](https://jlcpcb.com/partdetail/C2998207) | TJA1055T/3/1J | — | U203 | 2 | 2,472 | 2,471 |
| [C920280](https://jlcpcb.com/partdetail/C920280) | XAL5030-222MEC | L101 | — | 1 | 1,242 | 1,219 |
| [C5217868](https://jlcpcb.com/partdetail/C5217868) | TXU0101DCKR | — | U208, U209, U210 | 6 | 10,108 | 9,914 |
| [C2906419](https://jlcpcb.com/partdetail/C2906419) | 0402 ±1% 430K | R124 | — | 1 | 1,700 | 1,700 |
| [C703140](https://jlcpcb.com/partdetail/C703140) | DFE252012F-R47M=P2 | L103 | — | 1 | 1,714 | 1,691 |
| [C853281](https://jlcpcb.com/partdetail/C853281) | RT0402BRE0744K2L | R145 | — | 1 | 1,729 | 1,627 |
| [C318578](https://jlcpcb.com/partdetail/C318578) | CL05B223KA5NNNC | — | C227, C229 | 4 | 7,384 | 7,072 |
| [C221821](https://jlcpcb.com/partdetail/C221821) | KXT321LHS | SW101 | SW201 | 3 | 5,778 | 5,735 |
| [C424638](https://jlcpcb.com/partdetail/C424638) | DF40C-20DS-0.4V(51) | J102, J103 | — | 2 | 3,955 | 3,858 |
| [C2479072](https://jlcpcb.com/partdetail/C2479072) | RMCF0201FT100K | — | R217, R224 | 4 | 8,027 | 7,643 |
| [C224045](https://jlcpcb.com/partdetail/C224045) | SMCJ24A | D103 | — | 1 | 2,204 | 2,188 |
| [C20627095](https://jlcpcb.com/partdetail/C20627095) | ESP32-C6-MINI-1U-H4 | U104 | — | 1 | 2,233 | 1,331 |
| [C113851](https://jlcpcb.com/partdetail/C113851) | CC0805KRX7R0BB332 | C126 | — | 1 | 2,250 | 2,183 |
| [C82042](https://jlcpcb.com/partdetail/C82042) | MMBT3906TT1G | — | Q201, Q203 | 4 | 9,511 | 9,441 |
| [C2867022](https://jlcpcb.com/partdetail/C2867022) | SN74LVC2G17QDCKRQ1 | — | U204 | 2 | 4,838 | 4,804 |
| [C276264](https://jlcpcb.com/partdetail/C276264) | RC0402FR-0724K3L | R135 | — | 1 | 2,462 | 1,303 |
| [C22397842](https://jlcpcb.com/partdetail/C22397842) | TPS552872QWRYQRQ1 | U101 | — | 1 | 2,614 | 2,605 |
| [C162430](https://jlcpcb.com/partdetail/C162430) | GRM21BZ71C106KE15L | C120, C141 | — | 2 | 5,237 | 3,696 |
| [C2942587](https://jlcpcb.com/partdetail/C2942587) | MMBT5551Q | Q103, Q104, Q108 | — | 3 | 7,914 | 7,820 |
| [C242260](https://jlcpcb.com/partdetail/C242260) | MMBT3904TT1G | — | Q202, Q204 | 4 | 10,629 | 9,537 |
| [C454966](https://jlcpcb.com/partdetail/C454966) | BZX384-C3V3,115 | D118 | — | 1 | 2,955 | 2,890 |
| [C3215600](https://jlcpcb.com/partdetail/C3215600) | LM74800QDRRRQ1 | U107 | — | 1 | 3,142 | 2,900 |
| [C5189844](https://jlcpcb.com/partdetail/C5189844) | CS2012X7R475K160NRE | C122, C123 | — | 2 | 6,631 | 6,620 |
| [C474214](https://jlcpcb.com/partdetail/C474214) | 201007F3301T4E | R133 | — | 1 | 3,369 | 3,263 |
| [C327042](https://jlcpcb.com/partdetail/C327042) | RT0805DRD07100KL | R113, R114 | — | 2 | 6,843 | 6,783 |
| [C519543](https://jlcpcb.com/partdetail/C519543) | CC0603JRX7R8BB273 | C135 | — | 1 | 3,765 | 3,723 |
| [C17265920](https://jlcpcb.com/partdetail/C17265920) | 5040500391 | J106 | — | 1 | 3,886 | 3,804 |
| [C138792](https://jlcpcb.com/partdetail/C138792) | SK3200B-LTP | D101, D102 | — | 2 | 8,110 | 8,081 |
| [C2904221](https://jlcpcb.com/partdetail/C2904221) | HoJLR1206-1W-33mR-1% | R136 | — | 1 | 4,182 | 4,178 |
| [C2678534](https://jlcpcb.com/partdetail/C2678534) | TPS61040DRVR | U106 | — | 1 | 4,584 | 4,581 |
| [C325383](https://jlcpcb.com/partdetail/C325383) | RMC0402221%N | R121, R122 | — | 2 | 9,570 | 9,527 |
| [C176101](https://jlcpcb.com/partdetail/C176101) | QR0402F1K00Q10Z | R132 | — | 1 | 4,931 | 4,825 |
| [C151350](https://jlcpcb.com/partdetail/C151350) | BAV21WS-7-F | D104, D105, D106, D113, D114, D116, D120 | — | 7 | 36,694 | 36,464 |
| [C22622](https://jlcpcb.com/partdetail/C22622) | BZT52C30S | D117 | — | 1 | 6,901 | 6,035 |
| [C85870](https://jlcpcb.com/partdetail/C85870) | GJM0335C1E100JB01D | — | C234, C235 | 4 | 27,800 | 27,761 |
| [C2919014](https://jlcpcb.com/partdetail/C2919014) | SN74HCS74BQAR | — | U213, U214 | 4 | 28,834 | 28,779 |
| [C3193215](https://jlcpcb.com/partdetail/C3193215) | TPS628503QDRLRQ1 | U102 | — | 1 | 8,568 | 8,559 |
| [C703141](https://jlcpcb.com/partdetail/C703141) | DFE252012F-100M=P2 | L102 | — | 1 | 9,755 | 9,668 |
| [C149917](https://jlcpcb.com/partdetail/C149917) | TR0402F15K0Q1050Z | R102 | — | 1 | 9,966 | 9,945 |
| [C424637](https://jlcpcb.com/partdetail/C424637) | DF40C-20DP-0.4V(51) | — | J201 | 2 | 20,162 | 19,773 |
| [C7293338](https://jlcpcb.com/partdetail/C7293338) | RNCF0201BTE10K0 | — | R247 | 2 | 20,636 | 14,164 |
| [C160406](https://jlcpcb.com/partdetail/C160406) | SM07B-SRSS-TB(LF)(SN) | — | J203 | 2 | 20,905 | 20,854 |
| [C5455510](https://jlcpcb.com/partdetail/C5455510) | AT0402BRD071K8L | R149 | — | 1 | 10,883 | 10,816 |
| [C3234119](https://jlcpcb.com/partdetail/C3234119) | TCAN1044AVDRBRQ1 | — | U202, U215 | 4 | 45,670 | 45,355 |
| [C137989](https://jlcpcb.com/partdetail/C137989) | RC0402FR-073K74L | R142 | — | 1 | 12,876 | 12,853 |
| [C33546018](https://jlcpcb.com/partdetail/C33546018) | HGC1210R7106M500NSVK | C103 | — | 1 | 12,942 | 12,362 |
| [C2965577](https://jlcpcb.com/partdetail/C2965577) | XL7EL89CKI-111YLC-16M | — | Y201 | 2 | 29,224 | 29,143 |
| [C853144](https://jlcpcb.com/partdetail/C853144) | RT0402BRE07232KL | R130 | — | 1 | 14,634 | 14,606 |
| [C389010](https://jlcpcb.com/partdetail/C389010) | GRM188Z71C475KE21D | — | C209, C210 | 4 | 60,145 | 49,160 |
| [C278596](https://jlcpcb.com/partdetail/C278596) | ERJ2RKF4322X | R137 | — | 1 | 15,347 | 15,086 |
| [C385906](https://jlcpcb.com/partdetail/C385906) | EMK316BB7226ML-T | C110 | — | 1 | 15,395 | 14,545 |
| [C852715](https://jlcpcb.com/partdetail/C852715) | RT0402BRD0730K9L | R139, R143 | — | 2 | 34,194 | 33,715 |
| [C325377](https://jlcpcb.com/partdetail/C325377) | RMC 0402 0R N | R141 | — | 1 | 17,201 | 15,374 |
| [C7393837](https://jlcpcb.com/partdetail/C7393837) | TCC0201X7R104K100ZT | — | C201, C204, C206, C207, C208, C211, C212, C215, C216, C220, C221, C222, C223, C224, C225, C226, C228, C230, C231, C232, C233 | 42 | 586,218 | 573,157 |
| [C138139](https://jlcpcb.com/partdetail/C138139) | RC0201FR-0747KL | — | R202, R243, R244, R245, R249, R250, R251, R252, R214, R221 | 20 | 348,152 | 324,886 |
| [C277478](https://jlcpcb.com/partdetail/C277478) | CC0201JRNPO9BN120 | — | C202, C203 | 4 | 72,290 | 64,052 |
| [C161117](https://jlcpcb.com/partdetail/C161117) | GCJ188R72A104KA01D | C101, C125, C133 | — | 3 | 55,274 | 44,166 |
| [C110490](https://jlcpcb.com/partdetail/C110490) | BSS84W-7-F | Q101, Q109 | — | 2 | 38,307 | 38,194 |
| [C380336](https://jlcpcb.com/partdetail/C380336) | TCC0805X5R226K100FT | C111, C116, C139 | — | 3 | 78,615 | 53,938 |
| [C7508112](https://jlcpcb.com/partdetail/C7508112) | BZX384-C12-QX | D119 | — | 1 | 26,736 | 26,730 |
| [C7849](https://jlcpcb.com/partdetail/C7849) | SN74LVC2G07DCKR | U105 | — | 1 | 34,502 | 34,347 |
| [C89632](https://jlcpcb.com/partdetail/C89632) | CL31B106KBHNNNE | C104, C131, C132, C144, C145 | — | 5 | 248,354 | 248,390 |
| [C466234](https://jlcpcb.com/partdetail/C466234) | TCC0402X7R104K250AT | C106, C107, C121, C124, C130, C134, C137, C140, C142, C113, C115, C117, C118, C119 | — | 14 | 830,184 | 775,236 |
| [C124205](https://jlcpcb.com/partdetail/C124205) | BAT54WS-7-F | D115 | — | 1 | 65,307 | 63,626 |
| [C47325373](https://jlcpcb.com/partdetail/C47325373) | TCC0402X7R105K100AT | — | C205 | 2 | 210,583 | 196,244 |
| [C705630](https://jlcpcb.com/partdetail/C705630) | RT0402BRD0720KL | — | R254 | 2 | 342,258 | 316,340 |
| [C174364](https://jlcpcb.com/partdetail/C174364) | AC0402FR-074K7L | R101, R107 | — | 2 | 355,198 | 307,864 |
| [C1572](https://jlcpcb.com/partdetail/C1572) | 0402CG560J500NT | C136 | — | 1 | 321,770 | 307,770 |
| [C32949](https://jlcpcb.com/partdetail/C32949) | CL05C100JB5NNNC | C146, C147 | — | 2 | 1,394,719 | 1,064,562 |
| [C138135](https://jlcpcb.com/partdetail/C138135) | RC0201FR-074K7L | — | R219, R220 | 4 | 2,864,903 | 2,748,531 |
| [C60490](https://jlcpcb.com/partdetail/C60490) | RC0402FR-0710KL | R109, R112, R116, R117, R118, R127, R147 | — | 7 | 5,901,503 | 3,312,940 |
| [C125923](https://jlcpcb.com/partdetail/C125923) | AC0603FR-07100RL | — | R213 | 2 | 1,984,793 | 1,952,272 |
| [C106228](https://jlcpcb.com/partdetail/C106228) | RC0201JR-070RL | — | R203 | 2 | 2,149,615 | 2,067,235 |
| [C93942](https://jlcpcb.com/partdetail/C93942) | RC0402FR-0720KL | R138 | — | 1 | 1,085,554 | 962,928 |
| [C93943](https://jlcpcb.com/partdetail/C93943) | RC0402FR-0747KL | R104, R108, R119, R120 | — | 4 | 4,797,657 | 4,696,375 |
| [C60133](https://jlcpcb.com/partdetail/C60133) | CC0402KRX7R9BB103 | C102, C112, C138 | — | 3 | 5,297,137 | 5,128,093 |
| [C98220](https://jlcpcb.com/partdetail/C98220) | RC0603FR-0710KL | — | R215, R222 | 4 | 9,218,100 | 7,179,233 |
| [C99782](https://jlcpcb.com/partdetail/C99782) | RC0603FR-074K7L | — | R211, R212 | 4 | 9,377,729 | 8,908,694 |
| [C60491](https://jlcpcb.com/partdetail/C60491) | RC0402FR-07100KL | R103, R106, R128, R134, R125 | — | 5 | 12,878,975 | 12,323,514 |
| [C82868](https://jlcpcb.com/partdetail/C82868) | RC0402FR-0722KL | R126 | — | 1 | 3,997,880 | 3,957,296 |
| [C105875](https://jlcpcb.com/partdetail/C105875) | RC0402FR-07330RL | R129 | — | 1 | 4,561,174 | 4,504,632 |

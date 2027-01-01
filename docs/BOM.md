# HexCAN BOM

KiCad 10.0.6에서 Base·Add-on의 루트 회로도와 하위 시트를 읽어 추출했다. 수량은 각 PCB 1장 기준이다.
동일한 값·풋프린트·LCSC 코드·실장 메모를 가진 항목은 한 줄로 묶었다.
값·품번과 LCSC 코드는 회로도 표기를 사용했다. J105와 J202에는 제조사와 MPN도 기록했다. 구매 전 LCSC 코드가 실제 품번, 패키지, 정격과 일치하는지 확인해야 한다.

| 보드 | 실장 부품 | DNP | PCB 패드 | 회로도 BOM 제외 |
| --- | ---: | ---: | ---: | ---: |
| Base | 167 | 1 | 13 | 0 |
| 이전 A/B 통합 Add-on | 206 | 12 | 4 | 6 |
| 공통 Add-on 1장 | 106 | 0 | 3 | 3 |

Base 1장과 동일한 Add-on 2장의 실장 부품은 총 379개다(167 + 106 × 2). 아래 Add-on 표는 PCB 한 장 기준이다. 한 세트 구매 수량은 두 배이며, 두 장에서 같은 참조번호를 쓴다. 두 외부 포트 모두 J203이다. [공통 Add-on 넷리스트](../hardware/verification/Addon-netlist.xml)

Base와 Add-on의 `HexCAN_KiCad9`는 표에 적힌 원본 KiCad 풋프린트를 프로젝트 상대 경로로 제공한다. [풋프린트 출처](../hardware/HexCAN/Library/HexCAN_KiCad9.md)

외부 CAN은 각 Add-on의 J203에 연결한다. Base의 Q110·Q111은 슬롯별 BOOT0를 구동하고 R150은 B 슬롯 제어 입력을 풀업한다. Base R151·R152는 각 슬롯의 SCK 직렬저항(22 Ω), Add-on R256은 SPI1 NSS 풀업(10 kΩ)이다.

## Base

원본 [Gateway_Base 회로도](../hardware/HexCAN/Gateway_Base/Gateway_Base.kicad_sch)

### 실장 부품

| 참조번호 | 수량 | 값·품번 | KiCad 풋프린트 | LCSC | 실장 메모 |
| --- | ---: | --- | --- | --- | --- |
| C101, C125, C133 | 3 | 100n / 100V | Capacitor_SMD:C_0603_1608Metric | C161117 | — |
| C102, C112 | 2 | 10n | Capacitor_SMD:C_0402_1005Metric | C60133 | — |
| C103 | 1 | 10u / 50V | Capacitor_SMD:C_1210_3225Metric | C33546018 | — |
| C104, C131, C132, C144, C145 | 5 | 10u / 50V X7R | Capacitor_SMD:C_1206_3216Metric | C89632 | — |
| C105 | 1 | 470n / 50V | Capacitor_SMD:C_0805_2012Metric | C376994 | — |
| C106, C107, C121, C124, C130, C134, C137, C140, C148, C152, C153, C154, C155, C157, C158 | 15 | 100n / 25V | Capacitor_SMD:C_0402_1005Metric | C466234 | — |
| C108, C109, C111, C129, C139, C143, C150 | 7 | 22u / 16V X7R | Capacitor_SMD:C_1210_3225Metric | C417134 | — |
| C110 | 1 | 22u / 16V | Capacitor_SMD:C_1206_3216Metric | C385906 | — |
| C113, C115, C117, C118, C119, C162, C163 | 7 | 100n | Capacitor_SMD:C_0402_1005Metric | C466234 | — |
| C114 | 1 | 1n | Capacitor_SMD:C_0603_1608Metric | C44369 | — |
| C116, C161 | 2 | 22u / 10V | Capacitor_SMD:C_0805_2012Metric | C380336 | — |
| C120 | 1 | 10u / 16V | Capacitor_SMD:C_0805_2012Metric | C162430 | Effective C >4.7uF at rail voltage and temperature. |
| C122, C123, C164 | 3 | 4.7u / 16V X7R | Capacitor_SMD:C_0805_2012Metric | C5189844 | — |
| C126 | 1 | 3.3n / 100V X7R | Capacitor_SMD:C_0805_2012Metric | C113851 | — |
| C135 | 1 | 27n / 25V | Capacitor_SMD:C_0603_1608Metric | C519543 | — |
| C136 | 1 | 56p / C0G | Capacitor_SMD:C_0402_1005Metric | C1572 | — |
| C138 | 1 | 10n / 25V | Capacitor_SMD:C_0402_1005Metric | C60133 | — |
| C141, C149 | 2 | 4.7u / 100V X7R | Capacitor_SMD:C_1210_3225Metric | C381466 | — |
| C142 | 1 | 220n / 100V X7R | Capacitor_SMD:C_0805_2012Metric | C2167405 | — |
| C146, C147 | 2 | 10pF C0G | Capacitor_SMD:C_0402_1005Metric | C32949 | — |
| C151 | 1 | 1u / 25V X7R | Capacitor_SMD:C_0603_1608Metric | C29936 | — |
| C156, C159 | 2 | 10u / 16V | Capacitor_SMD:C_0805_2012Metric | C162430 | — |
| C160 | 1 | 220n / 16V | Capacitor_SMD:C_0402_1005Metric | C16772 | — |
| D101, D102 | 2 | SK3200B-LTP | Diode_SMD:D_SMB | C138792 | — |
| D103 | 1 | SMCJ24A | Diode_SMD:D_SMC | C224045 | — |
| D104, D105, D106, D113, D114, D116, D120 | 7 | BAV21WS-7-F | Diode_SMD:D_SOD-323 | C151350 | — |
| D115 | 1 | BAT54WS-7-F | Diode_SMD:D_SOD-323 | C124205 | — |
| D117 | 1 | BZT52C30S | Diode_SMD:D_SOD-323 | C22622 | — |
| D118 | 1 | BZX384-C3V3,115 | Diode_SMD:D_SOD-323 | C454966 | — |
| D119 | 1 | BZX384-C12 | Diode_SMD:D_SOD-323 | C7508112 | — |
| J102, J103 | 2 | DF40C-20DS-0.4V(51) | Gateway:DF40C-20DS-0.4V | C424638 | — |
| J105 | 1 | 254PZ-2x3P-SMT-H2.5-PA6.0 | Gateway:LXWCONN_254PZ-2x3P-SMT-H2.5-PA6.0 | C54930135 | ESP32-C6 UART0 · 2.54 mm 수헤더 |
| J106 | 1 | Molex 504050-0391 | Connector_Molex:Molex_Pico-Lock_504050-0391_1x03-1MP_P1.50mm_Horizontal | C17265920 | Right-angle SMT, mate forward |
| L101 | 1 | XAL5030-222MEC / 2.2uH | Inductor_SMD:L_Coilcraft_XAL5030-XXX | C920280 | — |
| L102 | 1 | DFE252012F-100M=P2 / 10uH | Gateway:Murata_DFE252012F | C703141 | — |
| L103 | 1 | SWPA6045S6R8MT / 6.8uH | Inductor_SMD:L_Sunlord_SWPA6045S | C57254 | — |
| Q101, Q109, Q110, Q111 | 4 | BSS84W-7-F | Package_TO_SOT_SMD:SOT-323_SC-70 | C110490 | — |
| Q103, Q104, Q108 | 3 | MMBT5551Q | Package_TO_SOT_SMD:SOT-23 | C2942587 | — |
| Q105, Q106 | 2 | SQSA12CENW-T1-GE3 | Package_SO:Vishay_PowerPAK_1212-8_Single | C7012549 | — |
| R101, R107, R153, R154, R161, R162, R163, R164 | 8 | 4.7k | Resistor_SMD:R_0402_1005Metric | C174364 | — |
| R102 | 1 | 15.0k / 1% | Resistor_SMD:R_0402_1005Metric | C149917 | — |
| R103, R106, R128, R134 | 4 | 100k | Resistor_SMD:R_0402_1005Metric | C60491 | — |
| R104, R108, R119, R120 | 4 | 47k | Resistor_SMD:R_0402_1005Metric | C93943 | — |
| R109, R112, R116, R117, R118, R127, R147, R150, R155, R156, R157 | 11 | 10k | Resistor_SMD:R_0402_1005Metric | C60490 | — |
| R113, R114 | 2 | 100k / 0.5% | Resistor_SMD:R_0805_2012Metric | C327042 | — |
| R115 | 1 | 10k / 0.5% | Resistor_SMD:R_0402_1005Metric | C5889706 | — |
| R121, R122, R151, R152 | 4 | 22R | Resistor_SMD:R_0402_1005Metric | C325383 | — |
| R124 | 1 | 430k / 1% | Resistor_SMD:R_0402_1005Metric | C2906419 | — |
| R125, R145 | 2 | 100k / 1% | Resistor_SMD:R_0402_1005Metric | C60491 | — |
| R126 | 1 | 22k | Resistor_SMD:R_0402_1005Metric | C82868 | — |
| R129, R159, R160 | 3 | 330R | Resistor_SMD:R_0402_1005Metric | C105875 | — |
| R158 | 1 | 100R / 0.25W | Resistor_SMD:R_1206_3216Metric | C17901 | — |
| R130 | 1 | 232k / 0.1% | Resistor_SMD:R_0402_1005Metric | C853144 | — |
| R131, R140, R144 | 3 | 10.0k / 0.1% | Resistor_SMD:R_0402_1005Metric | C5889706 | — |
| R132 | 1 | 1.00k | Resistor_SMD:R_0402_1005Metric | C176101 | — |
| R133 | 1 | 3.30k / 0.75W | Resistor_SMD:R_2010_5025Metric | C474214 | Discharge the disconnected ignition line. |
| R135 | 1 | 24.3k / 1% | Resistor_SMD:R_0402_1005Metric | C276264 | — |
| R136 | 1 | 33m / 1% / 1W | Resistor_SMD:R_1206_3216Metric | C2904221 | Sense connections at resistor inner pad edges. |
| R137 | 1 | 43.2k / 1% | Resistor_SMD:R_0402_1005Metric | C278596 | — |
| R138 | 1 | 20.0k / 1% | Resistor_SMD:R_0402_1005Metric | C93942 | — |
| R139, R143 | 2 | 30.9k / 0.1% | Resistor_SMD:R_0402_1005Metric | C852715 | — |
| R141 | 1 | 0R / loop injection | Resistor_SMD:R_0402_1005Metric | C325377 | Replace with injection resistor for loop response measurement. |
| R142 | 1 | 3.74k / 1% | Resistor_SMD:R_0402_1005Metric | C137989 | — |
| R146 | 1 | 43.2k / 0.1% | Resistor_SMD:R_0402_1005Metric | C852786 | — |
| R148 | 1 | 1.91k / 0.1% | Resistor_SMD:R_0402_1005Metric | C852622 | — |
| R149 | 1 | 1.80k / 0.1% | Resistor_SMD:R_0402_1005Metric | C5455510 | — |
| SW101 | 1 | KXT 321 LHS | Button_Switch_SMD:SW_SPST_CK_KXT3 | C221821 | Top access with enclosure open |
| U101 | 1 | TPS552872QWRYQRQ1 | Gateway:TI_RYQ0021B | C22397842 | Kelvin ISP/ISN at R136. CDC and EXTVCC float. |
| U102 | 1 | LMR36520ADDAR | Package_SO:SOIC-8-1EP_3.9x4.9mm_P1.27mm_EP2.95x4.9mm_Mask2.71x3.4mm_ThermalVias | C2879422 | 400 kHz auto-mode. Solder exposed pad to GND. VIN and EN on the retained protected-input branch. |
| U103 | 1 | TS5A3166QDCKRQ1 | Package_TO_SOT_SMD:SOT-353_SC-70-5 | C2673130 | — |
| U104 | 1 | ESP32-C6-MINI-1U-H4 | Espressif:ESP32-C6-MINI-1U | C20627095 | — |
| U105 | 1 | SN74LVC2G07DCKR | Package_TO_SOT_SMD:SOT-363_SC-70-6 | C7849 | — |
| U106 | 1 | TPS61040DRVR | Gateway:TI_DRV0006A_GND_EP | C2678534 | — |
| U107 | 1 | LM74800QDRRRQ1 | Gateway:TI_DRR0012E | C3215600 | Pad 13 is floating; keep isolated copper with no thermal vias. |
| U110 | 1 | TPS389001DSER | Package_SON:WSON-6_1.5x1.5mm_P0.5mm | C1509297 | — |
| U111 | 1 | PCA9538ABSHP | Package_DFN_QFN:HVQFN-16-1EP_3x3mm_P0.5mm_EP1.5x1.5mm | C128391 | [JLCPCB 부품](https://jlcpcb.com/partdetail/PCA9538ABSHP/C128391) |
| U112 | 1 | TS5A23157DGSR | Package_SO:TSSOP-10_3x3mm_P0.5mm | C11133 | — |
| U113 | 1 | ASM330LHHXTR | Package_LGA:LGA-14_3x2.5mm_P0.5mm_LayoutBorder3x4y | C5267398 | — |
| U114 | 1 | LIS2MDLTR | Package_LGA:LGA-12_2x2mm_P0.5mm | C919695 | — |
| U115 | 1 | TPS3808G33DBVR | Package_TO_SOT_SMD:SOT-23-6 | C43698 | — |
| Y101 | 1 | 32.768kHz / 6pF | Crystal:Crystal_SMD_2012-2Pin_2.0x1.2mm | C2450098 | — |

### PCB 패드와 선택형 배선

기본 조립은 J106을 사용한다. 아래 14개 중 J101은 DNP로 별도 집계한다. 선택 시 J106을 비우고 Base 아랫면에서 1 B+, 2 GND, 3 IG1, 4 GND 순으로 연결한다. [하단 실크](../hardware/verification/J101-bottom.png)

| 참조번호 | 수량 | 값·품번 | KiCad 풋프린트 | LCSC | 실장 메모 |
| --- | ---: | --- | --- | --- | --- |
| J101 | 1 | Power / bottom wire pads 4p | Gateway:Wire_Pigtail_2x02_P2.5 | — | DNP · 하단 직결용 패드, 구매·실장 제외 |
| J104 | 1 | USB Serial/JTAG pads | Gateway:Service_1x03_P1.27 | — | — |
| TP101, TP108 | 2 | 5V_CAN | TestPoint:TestPoint_Pad_D1.0mm | — | — |
| TP102, TP112 | 2 | 3V3_SYS | TestPoint:TestPoint_Pad_D1.0mm | — | — |
| TP103 | 1 | GND | TestPoint:TestPoint_Pad_D1.0mm | — | — |
| TP104 | 1 | VIN_OR | TestPoint:TestPoint_Pad_D1.0mm | — | — |
| TP105 | 1 | IGN_REQ | TestPoint:TestPoint_Pad_D1.0mm | — | — |
| TP106 | 1 | FT_BAT_AON | TestPoint:TestPoint_Pad_D1.0mm | — | — |
| TP107 | 1 | VIN_PROT | TestPoint:TestPoint_Pad_D1.0mm | — | — |
| TP109 | 1 | BB_SENSE | TestPoint:TestPoint_Pad_D1.0mm | — | — |
| TP110 | 1 | PG_3V3 | TestPoint:TestPoint_Pad_D1.0mm | — | — |
| TP111 | 1 | MAIN_5V_OK | TestPoint:TestPoint_Pad_D1.0mm | — | — |

## Add-on

원본 [Gateway_Addon 회로도](../hardware/HexCAN/Gateway_Addon/Gateway_Addon.kicad_sch)

### 실장 부품

| 참조번호 | 수량 | 값·품번 | KiCad 풋프린트 | LCSC | 실장 메모 |
| --- | ---: | --- | --- | --- | --- |
| C201, C204, C206, C207, C208, C236 | 6 | 100n | Capacitor_SMD:C_0201_0603Metric | C7393837 | — |
| C202, C203 | 2 | 12p / C0G | Capacitor_SMD:C_0201_0603Metric | C277478 | — |
| C205 | 1 | 1u | Capacitor_SMD:C_0402_1005Metric | C47325373 | — |
| C209, C210 | 2 | 4.7u / 16V X7R | Capacitor_SMD:C_0603_1608Metric | C389010 | — |
| C211, C212, C232, C233 | 4 | 100n X7R | Capacitor_SMD:C_0201_0603Metric | C7393837 | Both slots / fit |
| C214 | 1 | 4.7n / 100V | Capacitor_SMD:C_0805_2012Metric | C342588 | Both slots / fit |
| C215, C216 | 2 | 100n | Capacitor_SMD:C_0201_0603Metric | C7393837 | Both slots / fit |
| C220, C221, C222, C223, C224, C225, C226, C228, C230, C231 | 10 | 100n X7R | Capacitor_SMD:C_0201_0603Metric | C7393837 | — |
| C227, C229 | 2 | 22n / 25V X7R | Capacitor_SMD:C_0402_1005Metric | C318578 | — |
| C234, C235 | 2 | 10pF C0G | Capacitor_SMD:C_0201_0603Metric | C85870 | — |
| D201, D202, D203 | 3 | ESD2CAN24DCKRQ1 | Package_TO_SOT_SMD:SOT-323_SC-70 | C7469913 | Both slots / direct three-channel CAN |
| J201 | 1 | DF40C-20DP-0.4V(51) | Gateway:DF40C-20DP-0.4V | C424637 | — |
| J202 | 1 | 254PZ-2x3P-SMT-H2.5-PA6.0 | Gateway:LXWCONN_254PZ-2x3P-SMT-H2.5-PA6.0 | C54930135 | STM32 SWD·BOOT0 · 2.54 mm 수헤더 |
| J203 | 1 | SM07B-SRSS-TB(LF)(SN) | Connector_JST:JST_SH_SM07B-SRSS-TB_1x07-1MP_P1.00mm_Horizontal | C160406 | — |
| Q201, Q203 | 2 | MMBT3906TT1G | Package_TO_SOT_SMD:SOT-416 | C82042 | Both slots / fit |
| Q202, Q204 | 2 | MMBT3904TT1G | Package_TO_SOT_SMD:SOT-416 | C242260 | Both slots / fit |
| R201, R240, R241, R242, R248, R256 | 6 | 10k | Resistor_SMD:R_0201_0603Metric | C143978 | — |
| R202, R243, R244, R245, R249, R250, R251, R252 | 8 | 47k | Resistor_SMD:R_0201_0603Metric | C138139 | — |
| R203 | 1 | 0R | Resistor_SMD:R_0201_0603Metric | C106228 | — |
| R204, R205, R206, R207, R210, R216, R218, R223, R225, R226, R227 | 11 | 10k | Resistor_SMD:R_0201_0603Metric | C143978 | Both slots / fit |
| R211, R212 | 2 | 4.7k / 1% | Resistor_SMD:R_0603_1608Metric | C99782 | Both slots / verify FT bus bias |
| R213 | 1 | 100R | Resistor_SMD:R_0603_1608Metric | C125923 | Both slots / fit |
| R214, R221 | 2 | 47k | Resistor_SMD:R_0201_0603Metric | C138139 | Both slots / fit |
| R215, R222 | 2 | 10k | Resistor_SMD:R_0603_1608Metric | C98220 | Both slots / fit |
| R217, R224 | 2 | 100k | Resistor_SMD:R_0201_0603Metric | C2479072 | Both slots / fit |
| R219, R220 | 2 | 4.7k | Resistor_SMD:R_0201_0603Metric | C138135 | Both slots / fit |
| R246 | 1 | 32.0k / 0.1% | Resistor_SMD:R_0603_1608Metric | C304066 | — |
| R247 | 1 | 10.0k / 0.1% | Resistor_SMD:R_0201_0603Metric | C7293338 | — |
| R253 | 1 | 330R | Resistor_SMD:R_0201_0603Metric | C274872 | — |
| R254 | 1 | 20.0k / 0.1% | Resistor_SMD:R_0402_1005Metric | C705630 | — |
| R255 | 1 | 11.3k / 0.1% | Resistor_SMD:R_0402_1005Metric | C852492 | — |
| R260, R261, R262, R263 | 4 | 120R / 1% / 2W | Resistor_SMD:R_2512_6332Metric | C2076052 | Both slots / fit |
| R264, R265 | 2 | 6.8R / 1% / 0.1W | Resistor_SMD:R_0603_1608Metric | C185313 | Both slots / fit |
| SW201 | 1 | KXT 321 LHS | Button_Switch_SMD:SW_SPST_CK_KXT3 | C221821 | Top access with enclosure open |
| SW202 | 1 | CAS-220TB1 | Gateway:Nidec_CAS-220TB1 | C2921541 | Both slots / fit |
| U201 | 1 | STM32G474CEU6 | Package_DFN_QFN:QFN-48-1EP_7x7mm_P0.5mm_EP5.6x5.6mm | C1235412 | — |
| U202 | 1 | TCAN1044AVDRBRQ1 | HexCAN_KiCad9:VSON-8-1EP_3x3mm_P0.65mm_EP1.65x2.4mm | C3234119 | Both slots / fit |
| U203 | 1 | TJA1055T/3/1J | Package_SO:SOIC-14_3.9x8.7mm_P1.27mm | C2998207 | Both slots / fit |
| U204 | 1 | SN74LVC2G17QDCKRQ1 | Package_TO_SOT_SMD:SOT-363_SC-70-6 | C2867022 | Both slots / fit |
| U208, U209, U210 | 3 | TXU0101DCKR | Package_TO_SOT_SMD:SOT-363_SC-70-6 | C5217868 | Common interlock; each PHY TXD has its own pull-up |
| U211, U212 | 2 | TPS389001DSER | Package_SON:WSON-6_1.5x1.5mm_P0.5mm | C1509297 | Open-drain reset is wired to the latch CLR only |
| U213, U214 | 2 | SN74HCS74BQAR | Gateway:TI_BQA0014A | C2919014 | — |
| U215 | 1 | TCAN1044AVDRBRQ1 | Gateway:VSON-8-1EP_3x3_U215_Pin1Silk | C3234119 | Both slots / fit |
| Y201 | 1 | 16MHz / 8pF | Crystal:Crystal_SMD_2016-4Pin_2.0x1.6mm | C2965577 | XL7EL89CKI-111YLC-16M |
| Y202 | 1 | 32.768kHz / 6pF | Crystal:Crystal_SMD_2012-2Pin_2.0x1.2mm | C2450098 | — |

### PCB 패드

| 참조번호 | 수량 | 값·품번 | KiCad 풋프린트 | LCSC | 실장 메모 |
| --- | ---: | --- | --- | --- | --- |
| TP201 | 1 | TX_READY_NCLR | TestPoint:TestPoint_Pad_D1.0mm | — | — |
| TP202 | 1 | BOOT_UART3_TX | TestPoint:TestPoint_Pad_D1.0mm | — | — |
| TP203 | 1 | BOOT_UART3_RX | TestPoint:TestPoint_Pad_D1.0mm | — | — |

### 회로도 BOM 제외

| 참조번호 | 수량 | 값·품번 | KiCad 풋프린트 | LCSC | 실장 메모 |
| --- | ---: | --- | --- | --- | --- |
| JP201, JP202, JP203 | 3 | TX ARM - OPEN | Gateway:SolderJumper_1mm_Open | — | A·B 각 1장. 초기 검사 후 전원을 분리하고 세 곳 모두 수작업 납 브리지. [조립 절차](../hardware/fabrication/README.md) |

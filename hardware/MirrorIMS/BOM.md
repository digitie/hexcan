# MirrorIMS 시험 회로 부품표

한쪽 미러용 PCB 1장 기준이다. 좌우 각각 101개를 실장한다. [LH](LH-assembly.csv)는 R206, [RH](RH-assembly.csv)는 R205가 미실장이다. J101·J401·J402 배선 패드와 J201 SWD 접촉 패드는 PCB 동박으로 구현한다. 외부 퓨즈와 하네스, 두 홈 접점과 기구물, 홈 검출용 외부 저항 4개 및 모터는 별도 준비한다. 수동소자의 실제 구매 품번과 허용 전압, 실효 용량, 온도 및 실장 높이는 구매 전에 확인한다.

| 참조 | 수량 | 값 또는 품번 | 풋프린트 |
| --- | ---: | --- | --- |
| C101 | 1 | 100n 100V | `Capacitor_SMD:C_0603_1608Metric` |
| C102 | 1 | 220n 25V | `Capacitor_SMD:C_0603_1608Metric` |
| C103 | 1 | 220u 35V low ESR | `Capacitor_SMD:CP_Elec_8x10.5` |
| C104 | 1 | 4.7u 50V X7R | `Capacitor_SMD:C_1206_3216Metric` |
| C105 | 1 | 220n 100V X7R | `Capacitor_SMD:C_0805_2012Metric` |
| C106 | 1 | 1u 25V | `Capacitor_SMD:C_0603_1608Metric` |
| C107 | 1 | 100n 25V | `Capacitor_SMD:C_0402_1005Metric` |
| C108, C109, C110 | 3 | 22u 10V X7R | `Capacitor_SMD:C_1206_3216Metric` |
| C201, C203, C204, C501, C503, C504, C505 | 7 | 100n 16V | `Capacitor_SMD:C_0402_1005Metric` |
| C202 | 1 | 4.7u 10V | `Capacitor_SMD:C_0603_1608Metric` |
| C205 | 1 | 33n 16V | `Capacitor_SMD:C_0402_1005Metric` |
| C206, C403, C404, C405 | 4 | 10n | `Capacitor_SMD:C_0402_1005Metric` |
| C301 | 1 | 220p C0G 100V | `Capacitor_SMD:C_0603_1608Metric` |
| C302, C401 | 2 | 100n 50V | `Capacitor_SMD:C_0603_1608Metric` |
| C402 | 1 | 10u 50V X7R | `Capacitor_SMD:C_1210_3225Metric` |
| C406 | 1 | 1n | `Capacitor_SMD:C_0402_1005Metric` |
| C502 | 1 | 470n 16V X7R | `Capacitor_SMD:C_0603_1608Metric` |
| D101 | 1 | SMCJ33CA | `Diode_SMD:D_SMC` |
| D102 | 1 | SMBJ18A | `Diode_SMD:D_SMB` |
| D301, D403, D404 | 3 | PESD1LIN | `Diode_SMD:D_SOD-323` |
| D401, D402, D405, D406 | 4 | BAS16WS | `Diode_SMD:D_SOD-323` |
| D501, D502 | 2 | BAT54WS | `Diode_SMD:D_SOD-323` |
| J101, J401, J402 | 동박 | Wire 3 | `MirrorIMS:Wire3_P2.00` |
| J201 | 동박 | SWD pogo | `MirrorIMS:SWD5_P1.27` |
| K401 | 1 | G6SK-2F DC3 | `Relay_SMD:Relay_DPDT_Omron_G6SK-2F` |
| L101 | 1 | SRN6045TA-220M | `Inductor_SMD:L_Bourns_SRN6045TA` |
| Q101, Q102 | 2 | SQSA12CENW-T1-GE3 | `Package_SO:Vishay_PowerPAK_1212-8_Single` |
| Q401, Q402 | 2 | AO3400A | `Package_TO_SOT_SMD:SOT-23` |
| R101 | 1 | 51k1 0.1% | `Resistor_SMD:R_0603_1608Metric` |
| R102, R104 | 2 | 10k 0.1% | `Resistor_SMD:R_0402_1005Metric` |
| R103 | 1 | 137k 0.1% | `Resistor_SMD:R_0603_1608Metric` |
| R105 | 1 | 100k 0.1% | `Resistor_SMD:R_0402_1005Metric` |
| R106 | 1 | 43k2 0.1% | `Resistor_SMD:R_0402_1005Metric` |
| R201, R301, R404, R405 | 4 | 10k | `Resistor_SMD:R_0402_1005Metric` |
| R202, R414, R415 | 3 | 100k | `Resistor_SMD:R_0402_1005Metric` |
| R203 | 1 | 100k 1% | `Resistor_SMD:R_0603_1608Metric` |
| R204, R422, R423 | 3 | 10k 1% | `Resistor_SMD:R_0402_1005Metric` |
| R302, R416, R417 | 3 | 4k7 | `Resistor_SMD:R_0402_1005Metric` |
| R303, R409, R410, R502, R503, R504, R505, R506, R507, R508 | 10 | 47k | `Resistor_SMD:R_0402_1005Metric` |
| R401 | 1 | 2k21 1% | `Resistor_SMD:R_0402_1005Metric` |
| R402 | 1 | 1k 1% | `Resistor_SMD:R_0402_1005Metric` |
| R403 | 1 | 9k1 1% | `Resistor_SMD:R_0402_1005Metric` |
| R406, R407 | 2 | 2k2 | `Resistor_SMD:R_0402_1005Metric` |
| R205(LH) 또는 R206(RH) | 1 | 1k | `Resistor_SMD:R_0402_1005Metric` |
| R408, R412, R413 | 3 | 1k | `Resistor_SMD:R_0402_1005Metric` |
| R411 | 1 | 22k | `Resistor_SMD:R_0402_1005Metric` |
| R418, R419 | 2 | 4k7 1% | `Resistor_SMD:R_0805_2012Metric` |
| R420, R421 | 2 | 22k 1% | `Resistor_SMD:R_0402_1005Metric` |
| R501 | 1 | 220k | `Resistor_SMD:R_0402_1005Metric` |
| U101 | 1 | LM74502QDDFRQ1 | `Package_TO_SOT_SMD:Texas_DDF0008A_SOT-8_1.6x2.9mm_P0.65mm` |
| U102 | 1 | LMR36510ADDAR | `Package_SO:TI_SO-PowerPAD-8` |
| U201 | 1 | STM32G071KBU6 | `Package_DFN_QFN:UFQFPN-32-1EP_5x5mm_P0.5mm_EP3.5x3.5mm` |
| U202 | 1 | TPS3840DL30DBVRQ1 | `Package_TO_SOT_SMD:SOT-23-5` |
| U301 | 1 | TLIN2029ADRQ1 | `Package_SO:SOIC-8_3.9x4.9mm_P1.27mm` |
| U401 | 1 | DRV8234RTER | `Package_DFN_QFN:WQFN-16-1EP_3x3mm_P0.5mm_EP1.68x1.68mm` |
| U501 | 1 | SN74LVC1G123DCUR | `Package_SO:VSSOP-8_2.3x2mm_P0.5mm` |
| U502 | 1 | 74HC238PW,118 | `Package_SO:TSSOP-16_4.4x5mm_P0.65mm` |
| U503 | 1 | SN74LVC1G74DCUR | `Package_SO:VSSOP-8_2.3x2mm_P0.5mm` |
| U504 | 1 | SN74HCS08QPWRQ1 | `Package_SO:TSSOP-14_4.4x5mm_P0.65mm` |

## J402 외부 하네스

X축과 Y축 끝단에 각각 68 kΩ ±1% 저항 한 개와 24 kΩ ±1% 저항 한 개가 필요하다. 기준점에서 닫히는 미소부하용 NO 접점과 24 kΩ을 직렬로 잇고, 그 가지와 68 kΩ을 병렬로 연결한다. [ADC 입력 판정 기준](../../docs/MirrorIMS/home-sense.md)을 따른다.

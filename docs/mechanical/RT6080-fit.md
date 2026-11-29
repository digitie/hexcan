# HexCAN RT‑6080 기구 설계

## 기준 형상

Case4U RT‑6080의 외형은 80 × 60 × 30 mm다. 압출 본체 길이는 77 mm이고 전후면 패널 두께는 각각 1.5 mm다. 제조사 도면 4쪽의 PCB 참고 외곽은 77 × 55 mm다. 본체 STEP과 패널 도면을 조립 치수의 기준으로 사용했다. [Case4U RT‑6080 상품](https://case4u.co.kr/product/detail.html?product_no=133) · [제조사 PDF·STEP](https://www.case4u.co.kr/exec/front/Board/download/?no=1059&realname=2021%2F03%2F18%2F25b3a512d14529879baef390ad52a10e.zip&filename=RT_6080.zip)

| 항목 | 치수 또는 위치 |
| --- | --- |
| Base 외곽 | 최대 76.30 × 54.70 mm · 4,030.375 mm² |
| 공통 Add-on 외곽 | 최대 68.50 × 19.00 mm · 장당 1,256.055 mm² |
| Base 두께와 높이 | 1.60 mm · 높이 7.85–9.45 mm |
| Add-on 두께와 높이 | 1.00 mm · 높이 10.95–11.95 mm |
| A/B 슬롯 중심 간격 | 27.50 mm |
| 두 Add-on 외곽 사이 최소 간격 | 8.50 mm |
| Base–Add-on 기판면 간격 | 1.50 mm · 절연 스페이서 사용 |

높이는 케이스 외측 바닥에서 위로 잰다. Base는 제조사 STEP에서 확인한 하부 두 번째 레일에 삽입한다. Base 좌표계에서 전후면 패널 내면은 각각 X52.80 mm, X129.80 mm다. Base 앞·뒤 외곽은 각 내면에서 0.35 mm 떨어져 있다. Add-on 후단과 패널 내면 사이는 0.25 mm다.

## 조립과 고정

- A 슬롯은 Base J102를 기준으로 삼았다. B 슬롯은 J103을 KiCad Y축에서 −11.70 mm 이동했다. 두 슬롯 모두 공통 Add-on의 J201과 체결한다.
- Base H101·H102와 H103·H104는 각각 Add-on H201·H202에 대응한다. 앞쪽 지지점을 연장부로 이동했다. 기판 구멍은 1.60 mm이고 스페이서 높이는 1.50 mm다.
- Base C103·C110 위를 피하도록 공통 Add-on에 계단형 절개를 냈다. A 슬롯에서 두 부품의 공칭 외곽과 PCB 사이 평면 간격은 각각 0.65 mm, 0.72 mm다. Base 후면의 두 절개는 각 J203 몸체와 공칭 0.85 mm 떨어져 있다.
- J106은 Base 뒷면에서 전면으로 체결한다. D101·D102·C104·C116을 전원 입력 쪽으로 재배치했다. J202 서비스 패드는 Add-on 전방 연장부 앞면에 둔다.

## 전후면 패널

DXF는 mm 단위다. 원점은 패널 하단의 공통 U=0 모서리다. 두 파일 모두 U는 Base의 KiCad Y 증가 방향을 가리킨다. 반대쪽에서 패널을 바라보면 좌우가 반대로 보이므로 STEP에서 방향을 대조한다.

| 패널 | 개구 | 중심 U, 높이 | 크기 |
| --- | --- | --- | --- |
| 전면 | PWR | 41.10, 6.60 mm | 10.20 × 4.60 mm |
| 전면 | SMA 검토용 | 16.00, 20.00 mm | Ø6.50 mm |
| 후면 | CAN A | 43.75, 9.60 mm | 11.60 × 5.20 mm |
| 후면 | CAN B | 16.25, 9.60 mm | 11.60 × 5.20 mm |

PWR·CAN 개구 코너 반경은 0.50 mm다. DXF `CUT` 레이어가 커넥터 개구이며, `REFERENCE_NO_CUT`은 기존 패널과 체결 위치를 나타낸다. `SMA_TRIAL` 개구는 벌크헤드 품번과 와셔·너트 치수가 확정되면 조정한다. PWR과 CAN의 플러그 공칭 외곽을 CAD에서 대조했다. 플러그 잠금 해제 공간과 하네스 굴곡, 지지점 공차, 진동 조건은 실물 확인이 남아 있다. [Molex 플러그 도면](https://www.molex.com/content/dam/molex/molex-dot-com/products/automated/en-us/salesdrawingpdf/504/504051/5040510401_sd.pdf) · [JST SH 시리즈](https://www.jst-mfg.com/product/index.php?lang=2&series=231)

조립 STEP은 케이스·패널·PCB 외곽·지지 스페이서와 주요 커넥터의 공칭 외곽을 포함한다. PCB와 케이스·패널, 헤더와 Base 절개, 플러그 공칭 체결 공간을 포함한 29개 조합에서 체적 간섭 0건을 확인했다. Base 레일의 공칭 높이 여유는 위아래 각 0.05 mm다. 실물에서 완성 기판 두께와 B 슬롯 C232–Base D114 사이의 높이 여유를 확인한다. [조립 STEP](RT6080-assembly.step) · [전면 DXF](RT6080-front-panel.dxf) · [후면 DXF](RT6080-rear-panel.dxf) · [KiCad·CAD 기구 검사](../../hardware/verification/mechanical-check.json)

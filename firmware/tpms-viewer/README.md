# TPMS 뷰어

Waveshare ESP32-C6-Touch-AMOLED-1.8의 세로 화면(368 × 448)에 네 바퀴의 압력과 온도를 표시한다. 앞바퀴는 위쪽, 차량 좌측은 왼쪽이다. 모의 송신은 `ESP-NOW mock`, 도너 진단 응답은 `Donor diagnostic / candidate`로 표시한다. 도너 0x593 방송 후보는 네 raw 바이트를 16진수로 표시하고 온도는 비운다. [수신 프로필과 경계값](../../docs/2w200-gateway.md)

## 사용

전원을 켜면 `Waiting for data`와 네 개의 `--`가 표시된다. `Show demo`를 누르면 FL 34.5, FR 35.2, RL 27.6 psi와 RR 유실을 확인할 수 있다. RL의 주황색 숫자와 `Warning`은 데모의 경고 비트를 표시한다. `Exit demo`를 누르면 최신 수신 스냅샷으로 돌아간다.

![LVGL 호스트에서 렌더링한 TPMS 데모 화면](demo.png)

## CANView에서 가져온 설계 기준

참조 기준은 CANView 체크아웃 `10716b1`이다. 아래 경로는 CANView 저장소 기준이다.

| 근거 | 이 뷰어에 반영한 결정 |
| --- | --- |
| `docs/architecture/firmware-foundation.md`, `firmware/README.md` | app은 시작 순서를 맡고, BSP가 SDK와 디스플레이 잠금을 소유한다. 압력 판정 모듈은 표준 C만 사용한다. |
| `ui/lvgl/canview_ui.h`, `ui/lvgl/canview_ui.c`, `ui/lvgl/README.md` | FL·FR·RL·RR 순서, 0.1 psi 정수, 전체 품질과 바퀴별 유실·경고 마스크를 사용한다. 유효한 0도 소수점 한 자리로 표시한다. |
| `docs/architecture/features.md` §4, `docs/vehicle/signal-catalog.md` §2.2, `dbc/README.md` | TPMS11(0x593, DLC 6)은 후보 신호다. 실차 단위, invalid 값, 바퀴별 위치를 확인한 뒤 수신 계층에서 정규화해야 한다. |
| `docs/architecture/protocols/esp-now.md`의 signal class 표 | 수신기가 마지막 수신 시각으로 TPMS 품질을 판정한다. CANView 기준은 2초 stale, 10초 unavailable이다. |

## 데이터 경로와 소유권

`app/viewer.c → interface/display.h → bsp/display.c → ui/tpms_screen.c` 순서로 화면을 생성한다. BSP는 Waveshare 디스플레이와 터치를 초기화하고 잠금 안에서 위젯을 한 번 생성한다. 화면은 표시를 갱신할 때 기존 레이블을 재사용한다.

`module/tpms.h`의 `tpms_snapshot_t`가 수신기와 화면 사이의 계약이다. 바퀴 순서대로 비트 0~3을 사용한다. 패킷 파싱·타임스탬프 판정은 수신 측 책임이다. 수신 작업자는 완성된 스냅샷을 UI 문맥으로 전달하고 LVGL 잠금 안에서 `tpms_screen_update()`를 호출한다. 함수는 값을 복사한다. 데모를 보는 동안에도 새 스냅샷을 보관한다.

| 입력 | 화면 |
| --- | --- |
| VERIFIED, 유실 비트 해제, 값 0~999 | 0.0~99.9 psi |
| 위 조건에서 경고 비트 설정 | 압력과 `Warning`을 주황색으로 표시 |
| 수신 경고 없이 설정된 차축 권장압의 80% 이하 | 압력과 `Low`를 주황색으로 표시하고 해제점에 도달할 때까지 유지한다. 차축별 기본값은 꺼짐. [냉간 권장압 설정과 판정](../../docs/2w200-pdf-design.md) |
| 해당 바퀴 유실 또는 999 초과 | 해당 칸에 `--`와 `No reading` 표시 |
| 도너 CANDIDATE | 0x593은 raw, DM 진단 후보는 압력·온도와 candidate 출처를 함께 표시 |
| ESTIMATED, STALE, UNAVAILABLE | 네 압력과 온도를 숨기고 상단에 품질 상태 표시 |

## 빌드와 보드 확인

ESP-IDF v6.1.1 PowerShell에서 이 디렉터리를 열고 `idf.py build`를 실행한다. 타깃은 esp32c6, 플래시는 16 MB다. 초기 유선 설치와 OTA 버전 빌드는 [C6 OTA 안내](../../docs/c6-ota.md)를 따른다. COM4의 paircfg도 준비해야 실물 링크가 열린다.

보드 인수 시험은 부팅 시 네 칸이 모두 수신 대기인지 확인한 뒤 데모 버튼을 두 번 눌러 위 표와 대조한다. 특히 오른쪽 뒤 유실과 왼쪽 뒤 경고가 서로 바뀌지 않는지, 화면 모서리에서 레이블이 잘리지 않는지 확인한다.

2026-12-04에 ESP-IDF v6.1.1로 빌드하고 COM4에 설치했다. 실물 부팅 로그에서 `Viewer ready on V2 (CO5300 + CST820), touch ready`와 백라이트 켜짐을 확인했다. 호스트 LVGL에서는 대기·데모 전환, 데모 중 도착한 스냅샷 복원, 경계값과 유실 표시를 확인했다. 실물 손가락 터치 시험은 남아 있다. 무선 시험은 [두 보드 벤치 기록](../espnow-mock/README.md)에서 관리한다.

설치 전 COM4 전체 플래시를 읽고 원본과 대조했다. 백업은 `F:\dev\esp-samples\backups\COM4-d40592b6b4f0-20261204-083432.bin`이며 크기는 16,777,216바이트, SHA-256은 `d8413df6432611b912c0b6562a845f0d59bab6c5fa3e4ff098e282a96848bfe9`이다.

압력 판정 회귀 테스트는 C11 컴파일러로 독립 실행할 수 있다. 프로젝트 폴더의 Visual Studio Developer PowerShell에서 다음을 실행한다.

```powershell
cl /nologo /std:c11 /W4 /WX /Imodule tests/tpms_test.c module/tpms.c /Fo"$env:TEMP/" /Fe:"$env:TEMP/tpms_test.exe"
& "$env:TEMP/tpms_test.exe"
```

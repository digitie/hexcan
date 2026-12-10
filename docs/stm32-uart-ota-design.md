# Controller에서 STM32 내장 ROM으로 Add-on 업데이트

HexCAN Debug(XIAO ESP32-C6)가 서명된 Add-on 패키지를 ESP-NOW로 보내거나 PC가 Controller의 서비스 포트로 보낸다. Controller가 패키지를 검증·보관하고, 선택한 물리 슬롯의 BOOT0와 NRST로 STM32G473CE의 내장 ROM에 진입한다. 플래시 시작 주소 0x08000000에 동작하는 일반 앱 한 개를 설치한다. 서명 확인, 복구 파일 보관, 버전 이력은 C6가 담당한다.

**현재 BOOT0 제어선은 배선 작업 중이다.** HIL 전에는 보드별 기본 핀 구성이 실제 ROM 설치를 차단한다. 배선을 완료하면 슬롯별 제어 GPIO 또는 구동 소자, 활성 레벨, 고임피던스·미전원 시 기본 Low, C6 리셋 시점, 옵션 바이트 및 독립 NRST를 제작 리비전과 대조한다. 기존 생성 netlist의 Add-on J202.6은 PB8/BOOT0 서비스 패드다. 새 제어망의 Base 핀 번호는 아직 확정 근거가 없다.

## 포트와 유지보수 흐름

| 기능 | A | B |
| --- | --- | --- |
| Base RX / TX ↔ STM USART2 PA2 / PA3 | GPIO7 / GPIO6, J102.7/.8 | GPIO21 / GPIO20, J103.7/.8 |
| Base CTS / RTS, 정상 앱 | GPIO19 / GPIO18 | GPIO23 / GPIO22 |
| Base가 제어하는 NRST | GPIO3 / J102.11 | GPIO14 / J103.11 |
| PC가 접속하는 Base 콘솔 | 단일 슬롯 설정은 J105 3.3 V UART | DUAL은 J104 USB Serial/JTAG |
| Add-on 직접 서비스 | J202 SWD·NRST·BOOT0 및 TP202/TP203 USART3 | 동일 |

1. PC는 릴리스 파일에 설치할 슬롯 A/B와 96비트 UID를 붙인다. UID는 STM의 주소 증가 방향 12바이트를 24자리 hex로 적는다. 연결된 정상 릴리스 앱의 `STM INFO A` 또는 지그의 UID 측정값을 쓴다. 동일 모델의 A/B는 칩 기종 ID만으로 구분할 수 없다.
2. Controller는 C6 자체 OTA와 공유하는 잠금을 얻고 등록된 암호화 피어 또는 로컬 서비스 세션에서 패키지를 받는다. 제품·레이아웃·릴리스, 외부 매니페스트 서명, native 서명, 전체 해시와 앱 내 고정 식별자를 확인한다. STM에서 실행할 영역은 MCUboot 서명 컨테이너의 본문이다. 헤더·TLV를 제외한 본문 시작이 벡터 테이블이다.
3. C6는 선택된 슬롯만 유지보수 상태로 전환한다. 송신 권한이 해제된 슬롯에서 BOOT0·NRST를 사용하고 UART를 정상 앱의 1 Mbaud 8N1 RTS/CTS에서 ROM의 115200 baud 8E1·흐름 제어 없음으로 전환한다. 실제 기종, UID, 플래시 크기·구성, 지원 ROM 명령을 소거 전에 확인한다. ROM은 두 제품 서명의 검증 주체가 아니므로 소거·기록 범위와 검증을 C6가 통제한다. [ST AN2606 §53](https://www.st.com/resource/en/application_note/an2606-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf#page=284) · [ST AN3155](https://www.st.com/resource/en/application_note/an3155-usart-protocol-used-in-the-stm32-bootloader-stmicroelectronics.pdf)
4. 페이지 0부터 앱 영역을 소거하고, 초기 MSP·Reset 벡터 8바이트를 비워 둔 채 나머지 본문을 기록·재읽기한다. 마지막에 벡터를 기록하고 ROM에서 전체 본문 SHA-256을 대조한다. BOOT0를 정상 부팅 레벨로 복귀시키고 NRST를 해제한 뒤 UART를 정상 설정으로 되돌린다. 새로 기동한 앱에서 같은 UID·제품·레이아웃·릴리스를 확인한 뒤 C6에 확정 버전과 서명 파일 해시를 저장하고 호스트에 `APPLIED`를 반환한다. ROM ACK나 파일 업로드 완료만으로 성공을 판정하지 않는다.
5. 정전으로 앱이 부분 기록되면 C6와 BOOT0·NRST·USART2 경로로 내장 ROM에 다시 진입해 복구한다. 실제 장치에 맞는 복구 파일과 정상 C6가 필요하다. C6 세션·서명키 또는 버전 저장소 자체가 손실된 경우에는 출고 지그에서 복구 이력을 재확인한다. 모든 채널은 재부팅 후 RO로 시작한다.

## 저장 형식과 재시도

| 위치 | 계약 |
| --- | --- |
| 전송 | `HXSTM001`, 슬롯 문자, 예약 3바이트, UID 12바이트 뒤에 서명된 `CVOTA002` 파일. 역할 communicator, 단일 `comm_stm`, board `hexcan-addon-stm32g473ce`, layout `g473-512k-rom-v1`, 버전 `1.0.0+N`. 배포자가 고른 슬롯·UID는 피어 또는 물리 서비스 세션과 실제 ROM 조회로 묶는다. |
| STM 앱 | 0x08000000에서 실행한다. offset 0x200의 읽기 전용 `HXG4APP2`에 board, layout, 릴리스 및 보수값, 실행 주소, 식별 구조 크기가 있다. 서명 검증 시 이 값과 패키지 버전을 비교한다. |
| C6 `stmstage` | 4 MiB Base 플래시의 0x378000~0x3F9FFF. 128 KiB 뱅크가 슬롯별 두 개씩 있고 마지막 8 KiB는 미사용이다. 뱅크별 4 KiB 메타데이터 + 4 KiB prefix + 최대 120 KiB signed native 파일을 저장한다. 정렬 패딩 0을 확인하고, 플래시 재읽기 및 두 서명 검증 뒤에 generation·UID·길이·해시·CRC 레코드를 마지막으로 쓴다. |
| C6 기기 이력 | 내부 NVS가 STM UID별 마지막 확인 릴리스와 signed native SHA-256을 보관한다. 다른 슬롯으로 옮긴 같은 UID에도 같은 하한을 적용한다. 낮은 릴리스와 같은 번호의 다른 signed 파일은 거절한다. 독립적으로 재서명했으면 새 릴리스 번호를 쓴다. |
| 복구 | `STM RESUME A <UID>`는 마지막으로 온전하게 저장한 해당 슬롯·UID 파일을 다시 검증한다. `STM RESTORE A <UID>`는 해당 슬롯에 보존된 파일이 그 UID의 마지막 확정 릴리스·해시와 일치할 때만 재설치한다. 첫 설치에서는 복구할 이전 확정 파일이 없으므로 RESUME 또는 원본 재전송을 사용한다. |

쓰기·검증·앱 응답에 실패하면 C6는 선택 슬롯의 NRST를 보류할 수 있다. 이 상태는 C6 RAM에 있다. 이미 벡터까지 기록된 높은 버전에서 이전 확정본으로 복구하려면, 같은 UID에서 해당 후보의 전체 SHA-256을 검증한 뒤 정상 INFO에 실패했다는 현재 세션의 근거와 ROM에서 다시 읽은 실제 후보 해시가 일치해야 한다. C6 재부팅으로 근거가 사라졌다면 먼저 최신 후보로 RESUME를 수행한다. 새 앱이 정상 응답하면 새 버전을 확정하고, 다시 실패하면 그 근거로 RESTORE할 수 있다. 소거된 벡터와 온전한 최신 앱을 구분해 정상 동작 중인 더 높은 버전의 하향 설치를 거절한다.

C6의 기존 factory·ota_0·ota_1·paircfg 주소는 유지한다. 구형 Base 파티션 테이블에는 `stmstage`가 없으므로 최초 유선 준비 시 테이블을 대조한다. C6 앱만 OTA하는 절차로 파티션 테이블을 교체할 수 없다. C6 자체 OTA의 `STAGED`는 C6 시험 부팅 전의 결과다. STM 작업은 C6 재부팅을 요구하지 않는다. [Base 파티션](../firmware/base-c6/partitions.csv) · [저장·복구 구현](../firmware/components/hexcan_ota/stm_stage.c)

## 빌드와 운영

저장소 루트에서 외부 STM32CubeG4 v1.6.1, MCUboot v2.4.0(imgtool), 기존 C6 릴리스 서명 환경을 사용한다. 키 디렉터리와 출력은 저장소 밖에 둔다. `init`은 최초 한 번 실행한다. STM에 별도 신뢰키·부트 프로그램을 설치할 필요가 없다. [STM 앱 빌드](../firmware/stm32-addon/README.md) · [서명 도구](../firmware/tools/stm_ota.py)

```sh
python -B firmware/tools/stm_ota.py --keys "$STM_KEYS" init
python -B firmware/tools/stm_ota.py --keys "$STM_KEYS" profile "$STM_PUBLIC"
cmake -S firmware/stm32-addon -B "$STM_BUILD" -G Ninja \
  -DSTM32_CUBE_G4="$CUBE_G4" -DHEXCAN_STM_RELEASE="$RELEASE"
cmake --build "$STM_BUILD"
python -B firmware/tools/stm_ota.py --keys "$STM_KEYS" package --mcuboot "$MCUBOOT" \
  --release "$RELEASE" "$STM_BUILD/addon.bin" "$RELEASE_DIR"
```

Base의 `firmware/base-c6`에서 새 sdkconfig로 빌드한다. 아래 DUAL 예는 C6용 서명 설정과 STM용 공개키 두 개를 적용한다. 활성화할 BOOT0 핀과 해당 보드의 승인 설정은 회로 리비전 확정 후 적용한다.

```powershell
idf.py -B $out -D "SDKCONFIG=$out/sdkconfig" -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.dual;$c6ReleaseDefaults;$stmPublic/stm.defaults" build
```

보드별 핀·옵션 및 CAN 격리 인수 이후 PC에서 사용할 명령은 다음과 같다. 진행 도중 연결이 끊기면 버전 조회와 재시도로 실제 결과를 확인한다.

```sh
python -B firmware/tools/c6_ota_serial.py "$RELEASE_DIR/addon.cvota" \
  --port "$CONTROLLER_PORT" --wired --live --slot A --uid "$STM_UID"
python -B firmware/tools/c6_ota_serial.py "$RELEASE_DIR/addon.cvota" \
  --port "$DEBUG_PORT" --target controller --slot A --uid "$STM_UID"
```

## 소프트웨어 검증 기록

- ESP-IDF v6.1.1의 OFF·A·B·DUAL Controller 빌드와 RSA 서명을 확인했다. DUAL 이미지 크기는 1,118,208바이트, 앱 파티션 여유는 61,440바이트다. BOOT0 GPIO는 이 빌드에서 미할당이다.
- STM32G473용 릴리스 5·6의 raw 앱은 각각 12,896바이트다. ELF 벡터는 0x08000000, 릴리스 식별자는 0x08000200이었다. 릴리스 5의 raw SHA-256은 `62db044d418e8bc4acd5c36af150d67da6cb6381d093fcfb0e669f08b70ba7a8`, 6은 `c6d81572cbdaa70b43bc6fa05e26a76b8ff203d7329ba812c596b45249f125cb`다.
- 같은 두 실제 서명 파일을 호스트의 C6 staging 코드에 넣고 콜백으로 전달된 본문 전체를 ARM raw 바이너리와 대조했다. 릴리스 5 확정 → 6의 설치 중단 → 5 복구 → 6 재개 → 5 재배포 거절을 확인했다. 플래시와 설치 콜백은 호스트에서 모의했다.
- 내장 ROM 프로토콜 모델에서 Get ID, UID·옵션 조회, 페이지 소거, 벡터 마지막 기록, readback, 새 INFO 응답과 단절·오대상 거절을 시험했다. 외부 서명과 내부 서명이 모두 유효해도 제품이나 본문의 릴리스가 다르면 검증기가 거절한다. [ROM 상태기계 시험](../firmware/base-c6/tests/test_stm_rom.c) · [키·패키지 검증](../firmware/components/hexcan_stm_image/README.md)

## 실물 인수

- 제작 리비전에서 A/B의 독립 BOOT0·NRST 진입/해제, 전원 OFF, 리셋 중 BOOT0 기본값, 다른 슬롯 정상 동작을 측정한다. G473 ROM은 SPI1·I²C·USB 핀도 초기화한다. PA6·PA8은 FT STB/EN, PC6은 송신 래치 클럭, PA12는 HS1 TX 경로와 겹치므로 ROM 진입 전부터 앱 복귀까지 실제 TX OE/Q·TXD·CANH/L·wake를 함께 기록한다. [ST AN2606 표 118](https://www.st.com/resource/en/application_note/an2606-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf#page=284)
- A/B 각각 빈 STM, 정상 앱, 손상 앱, 잘못된 UID·키·레이아웃, 보호된 칩, UART 단선·타임아웃, 읽기 검증 실패를 시험한다. 거절된 대상에서 페이지 소거가 없었는지 확인한다.
- C6 수신, STM 소거·기록·재읽기, 앱 재시작과 C6 확정 저장 단계에서 독립적으로 전원을 차단한다. RESUME 및 마지막 확정본 RESTORE, 슬롯을 교환한 경우의 UID·floor, 업데이트 중 반대편 슬롯의 프레임 손실을 측정한다.
- 격리된 CAN 벤치에서 여섯 채널의 RO 복귀와 추가 dominant·ACK·오류 프레임·불필요한 wake를 대조한다. 데이터시트와 호스트 시험만으로 실차 무송신이나 업데이트 중 무손실을 확정하지 않는다.

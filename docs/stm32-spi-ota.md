# Controller에서 STM32 내장 SPI ROM으로 Add-on 업데이트

HexCAN Debug(XIAO ESP32-C6)가 서명된 Add-on 패키지를 ESP-NOW로 보내거나 PC가 Controller의 서비스 포트로 보낸다. Controller가 패키지를 검증·보관하고, 선택한 물리 슬롯의 BOOT0와 NRST로 STM32G473CE의 내장 ROM에 진입한다. 플래시 시작 주소 0x08000000에 동작하는 일반 앱 한 개를 설치한다. 서명 확인, 복구 파일 보관, 버전 이력은 C6가 담당한다.

## 부트 핀과 유지보수

Base의 PCA9538A P0/P1로 A/B NRST를, P2/P3으로 A/B BOOT0 요청을 제어한다. Base PMOS가 BOOT0 요청을 반전한다. 선택한 STM의 NRST가 Low인 동안 BOOT0 요청을 Low로 구동하고, NSS를 High에 유지한 채 해당 NRST를 해제한다. ROM 설치가 끝나면 대상 NRST를 다시 Low로 두고 BOOT0 요청을 High로 복원한 뒤 NRST를 해제한다. ROM 통신은 애플리케이션 IRQ 대신 기존 8 MHz SPI 절차를 사용한다. [핀맵과 클럭](slot-spi.md)

1. PC는 릴리스 파일에 설치할 슬롯 A/B와 96비트 UID를 붙인다. UID는 STM의 주소 증가 방향 12바이트를 24자리 hex로 적는다. 연결된 정상 릴리스 앱의 `STM INFO A` 또는 지그의 UID 측정값을 쓴다. 동일 모델의 A/B는 칩 기종 ID만으로 구분할 수 없다.
2. Controller는 C6 자체 OTA와 공유하는 잠금을 얻고 등록된 암호화 피어 또는 로컬 서비스 세션에서 패키지를 받는다. 제품·레이아웃·릴리스, 외부 매니페스트 서명, native 서명, 전체 해시와 앱 내 고정 식별자를 확인한다. STM에서 실행할 영역은 MCUboot 서명 컨테이너의 본문이다. 헤더·TLV를 제외한 본문 시작이 벡터 테이블이다.
3. C6는 선택된 슬롯만 유지보수 상태로 전환한다. 송신 권한이 해제된 슬롯에서 BOOT0·NRST를 사용하고 SPI1을 앱 블록에서 STM ROM의 8 MHz Mode 0으로 전환한다. AN4286의 바이트 간 대기, ACK 조회·에코, 단일 명령 NSS 경계를 지킨다. 실제 기종, UID, 플래시 크기·구성, 지원 ROM 명령을 소거 전에 확인한다. 공유 SPI2는 ROM 명령마다 해제하고 정상 슬롯에 최소 6 ms의 실행 기회를 준다. ROM 무응답으로 공유 버스 점유가 길어지면 반대편 슬롯도 응답 만료로 RO에 복귀할 수 있다. ROM은 두 제품 서명의 검증 주체가 아니므로 소거·기록 범위와 검증을 C6가 통제한다. [ST AN2606 §53](https://www.st.com/resource/en/application_note/an2606-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf#page=284) · [ST AN4286](https://www.st.com/resource/en/application_note/an4286-how-to-use-spi-protocol-in-bootloader-on-stm32-mcus-stmicroelectronics.pdf)
4. 페이지 0부터 앱 영역을 소거하고, 초기 MSP·Reset 벡터 8바이트를 비워 둔 채 나머지 본문을 기록·재읽기한다. 마지막에 벡터를 기록하고 ROM에서 전체 본문 SHA-256을 대조한다. BOOT0 요청을 해제하고 정상 SPI 설정을 복구한 뒤 NRST를 해제한다. 새로 기동한 앱에서 같은 UID·제품·레이아웃·릴리스를 확인한 뒤 C6에 확정 버전과 서명 파일 해시를 저장하고 호스트에 `APPLIED`를 반환한다. ROM ACK나 파일 업로드 완료만으로 성공을 판정하지 않는다.
5. 정전으로 앱이 부분 기록되면 C6와 BOOT0·NRST·SPI1 경로로 내장 ROM에 다시 진입해 복구한다. 실제 장치에 맞는 복구 파일과 정상 C6가 필요하다. C6 세션·서명키 또는 버전 저장소 자체가 손실된 경우에는 출고 지그에서 복구 이력을 재확인한다. 모든 채널은 재부팅 후 RO로 시작한다.

## 저장 형식과 재시도

| 위치 | 계약 |
| --- | --- |
| 전송 | `HXSTM001`, 슬롯 문자, 예약 3바이트, UID 12바이트 뒤에 서명된 `CVOTA002` 파일. 역할 communicator, 단일 `comm_stm`, board `hexcan-addon-stm32g473ce`, layout `g473-512k-spi-v1`, 버전 `1.0.0+N`. 배포자가 고른 슬롯·UID는 피어 또는 물리 서비스 세션과 실제 ROM 조회로 묶는다. |
| STM 앱 | 0x08000000에서 실행한다. offset 0x200의 읽기 전용 `HXG4APP3`에 board, layout, 릴리스 및 보수값, 실행 주소, 식별 구조 크기가 있다. 서명 검증 시 이 값과 패키지 버전을 비교한다. |
| C6 `stmstage` | 4 MiB Base 플래시의 0x378000~0x3F9FFF. 128 KiB 뱅크가 슬롯별 두 개씩 있고 마지막 8 KiB는 미사용이다. 뱅크별 4 KiB 메타데이터 + 4 KiB prefix + 최대 120 KiB signed native 파일을 저장한다. 정렬 패딩 0을 확인하고, 플래시 재읽기 및 두 서명 검증 뒤에 generation·UID·길이·해시·CRC 레코드를 마지막으로 쓴다. |
| C6 기기 이력 | 내부 NVS가 STM UID별 마지막 확인 릴리스와 signed native SHA-256을 보관한다. 다른 슬롯으로 옮긴 같은 UID에도 같은 하한을 적용한다. 낮은 릴리스와 같은 번호의 다른 signed 파일은 거절한다. 독립적으로 재서명했으면 새 릴리스 번호를 쓴다. |
| 복구 | `STM RESUME A <UID>`는 마지막으로 온전하게 저장한 해당 슬롯·UID 파일을 다시 검증한다. `STM RESTORE A <UID>`는 해당 슬롯에 보존된 파일이 그 UID의 마지막 확정 릴리스·해시와 일치할 때만 재설치한다. 첫 설치에서는 복구할 이전 확정 파일이 없으므로 RESUME 또는 원본 재전송을 사용한다. |

쓰기·검증·앱 응답에 실패하면 C6는 선택 슬롯을 격리한다. `HELD`는 소프트웨어 격리 상태이며, `physical hold unconfirmed`가 함께 나오면 NRST·BOOT0 읽기 검증에 실패한 것이다. 이때는 Base EN으로 공통 리셋한 뒤 상태를 확인한다. 격리 상태는 C6 RAM에 있다. 이미 벡터까지 기록된 높은 버전에서 이전 확정본으로 복구하려면, 같은 UID에서 해당 후보의 전체 SHA-256을 검증한 뒤 정상 INFO에 실패했다는 현재 세션의 근거와 ROM에서 다시 읽은 실제 후보 해시가 일치해야 한다. C6 재부팅으로 근거가 사라졌다면 먼저 최신 후보로 RESUME를 수행한다. 새 앱이 정상 응답하면 새 버전을 확정하고, 다시 실패하면 그 근거로 RESTORE할 수 있다. 소거된 벡터와 온전한 최신 앱을 구분해 정상 동작 중인 더 높은 버전의 하향 설치를 거절한다.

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

Base의 `firmware/base-c6`에서 새 sdkconfig로 빌드한다. 아래 DUAL 예는 C6용 서명 설정과 STM용 공개키 두 개를 적용한다. 새 PCB용 Controller 보드 식별자는 `hexcan-base-c6-h4-spi-irq`다. 이전 UART 보드의 OTA 이미지 및 STM 패키지는 식별자·레이아웃 검사에서 거절한다.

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

## 소프트웨어 검증

SPI ROM 호스트 모델에서 Get ID·UID, 옵션 바이트 검사, 페이지 단위 소거, 벡터 마지막 쓰기, 본문 재읽기, 정상 앱 확인과 취소·전원 중단 복구를 검사했다. 실제 ARM SPI 앱 릴리스 8은 21,992바이트이며 C6와 같은 파서로 서명 및 본문 SHA-256 `133b19b41dc500ab9787cc0a4204c1cfe652ba97245244a521821f4a9f0be08c`를 확인했다. [SPI ROM 시험](../firmware/base-c6/tests/test_stm_rom.c) · [패키지 검증](../firmware/components/hexcan_stm_image/README.md)

## 실물 인수

- 제작 리비전에서 A/B의 SPI Mode 0 8 MHz 부트와 20 MHz 정상 동작, 독립 BOOT0·NRST 진입/해제, 전원 OFF, 리셋 중 BOOT0 기본값, 다른 슬롯 정상 동작을 측정한다. G473 ROM은 SPI1·I²C·USB 핀도 초기화한다. PA8은 FT_EN_CTL, PC6은 송신 래치 클럭, PA12는 HS1 TX 경로와 겹치므로 ROM 진입 전부터 앱 복귀까지 실제 TX OE/Q·TXD·CANH/L·wake를 함께 기록한다. [ST AN2606 표 118](https://www.st.com/resource/en/application_note/an2606-stm32-microcontroller-system-memory-boot-mode-stmicroelectronics.pdf#page=284)
- A/B 각각 빈 STM, 정상 앱, 손상 앱, 잘못된 UID·키·레이아웃, 보호된 칩, SPI 단선·타임아웃, 읽기 검증 실패를 시험한다. 거절된 대상에서 페이지 소거가 없었는지 확인한다.
- C6 수신, STM 소거·기록·재읽기, 앱 재시작과 C6 확정 저장 단계에서 독립적으로 전원을 차단한다. RESUME 및 마지막 확정본 RESTORE, 슬롯을 교환한 경우의 UID·floor, 업데이트 중 반대편 슬롯의 프레임 손실을 측정한다.
- 격리된 CAN 벤치에서 여섯 채널의 RO 복귀와 추가 dominant·ACK·오류 프레임·불필요한 wake를 대조한다. 데이터시트와 호스트 시험만으로 실차 무송신이나 업데이트 중 무손실을 확정하지 않는다.

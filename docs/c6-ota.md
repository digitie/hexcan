# Waveshare C6 두 보드의 서명 업데이트와 복구

HexCAN Controller·Display의 버튼 없는 ESP-NOW 업데이트와 Seeed XIAO 기반 HexCAN Debug는 [제품별 무선 업데이트 절차](c6-radio-update.md)를 따른다. 아래는 기존 AP/HTTP 설치 및 서명 검증 기준이다.

COM4 뷰어와 COM3 TPMS 송신기는 각각 자신의 Wi-Fi AP에서 CVOTA002 파일을 받는다. 서비스 모드에서는 TPMS 앱과 ESP-NOW를 시작하지 않는다. 정상 부팅에서는 업데이트 HTTP 서버를 열지 않는다. 개발 중 보드를 복구하는 마지막 수단은 두 보드의 USB Serial/JTAG와 최초 백업이다. [CANView wire 계약](canview-protocols.md) · [ESP-IDF v6.1.1 OTA](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32c6/api-reference/system/ota.html)

## 신뢰 기준과 플래시 배치

| 값 | COM4 | COM3 |
| --- | --- | --- |
| CVOTA board revision | `ws-c6-tpms-viewer-v2` | `ws-c6-tpms-mock-v2` |
| 패키지 role / target | Controller 2 / Controller ESP 3 | Controller 2 / Controller ESP 3 |
| 무선 역할 | 읽기 전용 Controller | 모의 Communicator |
| 레이아웃, 보안 epoch, key ID | `c6-16m-ab4m-v1`, 1, 1 | 동일한 레이아웃·번호, 별도 RSA 및 P-256 키 |

CVOTA의 Communicator는 ESP·STM ABI 조합을 요구한다. 이 제품의 두 업데이트 대상은 각각 C6 한 개라서 단일 ESP Controller 이미지 계약을 사용한다. 앱의 서명된 custom descriptor와 manifest 양쪽에 역할, 보드, 레이아웃, epoch, release sequence와 ABI를 넣는다. [C6 메타데이터](../firmware/components/hexcan_ota/metadata.c)

| 영역 | 오프셋 | 크기 | 용도 |
| --- | --- | --- | --- |
| nvs / phy_init | 0x9000 / 0xf000 | 24 KiB / 4 KiB | OTA 버전 하한·SDK 데이터 / RF 초기화 |
| factory | 0x10000 | 4 MiB | USB 최초 설치와 첫 시험 부팅의 복구 대상 |
| ota_0 / ota_1 | 0x410000 / 0x810000 | 각 4 MiB | 교대 업데이트 |
| otadata | 0xc10000 | 8 KiB | IDF 이중 부팅 선택 레코드 |
| paircfg | 0xf90000 | 24 KiB | 유선으로 공급한 ESP-NOW peer 설정 |

이 배치는 16 MiB 장치를 전제로 한다. 기존 개발 보드의 3 MiB factory 표에서 처음 전환할 때는 USB로 bootloader·파티션표·초기 factory 앱과 초기 otadata를 함께 설치한다. 서명된 OTA는 비활성 일반 앱 슬롯 하나만 쓴다. 복원용 factory, 부트로더, 파티션표, paircfg와 NVS는 업로드 대상으로 지정할 수 없다. [COM4 파티션표](../firmware/tpms-viewer/partitions.csv) · [COM3 파티션표](../firmware/espnow-mock/partitions.csv)

## 패키지 검증과 실패 처리

1. 서명 프로필에서 정상 부팅 직후 USB에 3초간 서비스 선택 창이 열린다. 이때 `OTA`와 Enter를 보내면 보드가 장치별 SSID와 이번 부팅에만 유효한 128비트 임의 WPA2 암호를 USB에 표시한다. 부팅 중 다른 서비스가 ADC/RF를 사용하기 전에 하드웨어 엔트로피를 수집한다. AP에는 한 대만 접속하며 서비스는 10분 뒤 자동 재부팅한다. USB 콘솔을 공유한 로그에는 이 암호를 저장하지 않는다.
2. 브라우저로 `http://192.168.4.1/`에 접속해 표시된 board ID를 확인하고 `.cvota` 파일을 선택한다. HTTP 요청은 `POST /update`, `Content-Type: application/octet-stream`, `X-HexCAN-Update: CVOTA002`를 사용한다. HTTP 태스크 하나가 한 번에 한 파일을 받는다. 외부 주소, 오프셋, 슬롯 이름 또는 키를 업로드에서 지정할 수 없다.
3. 최대 약 16 KiB의 prefix를 조립한다. CANView C의 정규 CBOR, manifest P-256/SHA-256 서명, 역할·보드·레이아웃·키·epoch·ABI·설정 호환성과 길이 검사가 먼저 통과해야 `esp_ota_begin`을 호출한다. 쓰기 대상은 IDF가 반환한 비활성 OTA 슬롯으로 제한한다. 패키지 순번은 현재 실행 중인 signed sequence와 NVS에 보존한 하한 모두보다 커야 한다. 동일 버전 재설치도 거절한다.
4. 2 KiB씩 순차 수신하며 CANView body API가 순서·길이·0 패딩·SHA-256을 검증한다. 네트워크 오류, 시간초과, 본문 변조 시 열린 쓰기 핸들을 중단한다. 끝에서 IDF가 RSA Secure Boot V2 이미지 서명을 검사하고, Flash에 기록된 전체 이미지의 digest·서명·SDK 버전·`CVIMG001`을 인증된 manifest와 다시 대조한다. 모두 일치한 뒤에만 `esp_ota_set_boot_partition`을 호출한다. [업로드 구현](../firmware/components/hexcan_ota/upload.c)
5. 새 앱은 `PENDING_VERIFY`로 한 번 부팅한다. 뷰어는 로컬 디스플레이와 수신 라디오 초기화, 송신기는 로컬 라디오·peer 초기화 성공을 보고한다. 상대 보드가 보낸 데이터의 도착은 조건에 넣지 않는다. 초기화 실패, 30초 진단 제한 초과, 확정 전 리셋은 이전 슬롯으로 복귀한다. 로컬 초기화가 성공하면 2초간 시험 상태를 유지하고 NVS 하한을 확인한 뒤 `esp_ota_mark_app_valid_cancel_rollback`으로 확정한다. trial에서 하한이 없거나 현재 릴리스보다 높으면 롤백한다. 확정 후 NVS 하한을 올린다. 이 사이에 전원이 끊기면 다음 기동 시 확정 이미지의 순번으로 NVS를 보정한다. 설치기는 실행 중인 서명 이미지 순번과 NVS 하한 중 큰 값을 적용한다. [부팅·복구 구현](../firmware/components/hexcan_ota/service.c)
6. 기존 factory와 두 앱 모두 정상 부팅이 불가능하면 USB로 보관 중인 factory 빌드 또는 16 MiB 백업을 복원한다. 시험 보드의 무선 서명 검증은 `CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT`를 사용한다. RSA-3072 이미지 서명은 현재 앱의 신뢰 키에 대조하며 eFuse를 변경하지 않는다. 물리적인 USB 재기록까지 방어해야 하는 제품은 Secure Boot와 키 보관·회전·폐기 정책을 별도로 확정해야 한다. [ESP32-C6 Secure Boot V2](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32c6/security/secure-boot-v2.html)

## 서명 빌드와 작업대 재현

ESP-IDF v6.1.1 PowerShell에서 실행한다. 아래는 COM4 예다. COM3에는 `viewer`를 `mock`, `tpms-viewer`를 `espnow-mock`, `hexcan_tpms.bin`을 `hexcan_tpms_mock.bin`으로 바꾼다. 운영자만 접근 가능한 소스 트리 밖의 폴더에 작업대 키를 저장하고 접근권한과 백업을 관리한다. 키 교체에는 보존한 원래 키 또는 USB로 새 신뢰 기준을 배포하는 절차가 필요하다. 저장소에 비밀키를 넣지 않는다.

```powershell
# 저장소 루트에서 시작
$fw = (Resolve-Path firmware).Path
$keys = "$env:USERPROFILE/.hexcan/bench-ota-v1"
$role = "viewer"
python "$fw/tools/c6_ota.py" --keys $keys --board $role init  # 보드별 최초 1회
Set-Location "$fw/tpms-viewer"
foreach ($seq in 1, 2) {
    python "$fw/tools/c6_ota.py" --keys $keys --board $role profile $seq
    $out = "$env:LOCALAPPDATA/hexcan-ota/$role-$seq"
    $defaults = "$keys/$role/release-$seq.defaults"
    idf.py -B $out -D "SDKCONFIG=$out/sdkconfig" -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;$defaults" build
}
$factory = "$env:LOCALAPPDATA/hexcan-ota/$role-1"
$next = "$env:LOCALAPPDATA/hexcan-ota/$role-2"
python "$fw/tools/c6_ota.py" --keys $keys --board $role package "$next/hexcan_tpms.bin" "$next/viewer-2.cvota"
idf.py -B $factory -p COM4 flash
```

첫 USB 부팅에서 peer 설정을 공급한 뒤 로컬 초기화가 한 번 성공해야 NVS 하한이 생성된다. 서명 프로필 없는 일반 `idf.py build`는 UI·무선 개발용이며 OTA 서비스가 비활성이다. `init`은 이미 있는 역할별 키 디렉터리 덮어쓰기를 거부하고, `package`는 결과 파일을 새 이름으로만 생성한다. [키·프로필·패키지 도구](../firmware/tools/c6_ota.py)

## 실물 시험과 합격 기준

WSL 대신 Windows 호스트에서 ESP-IDF Python과 연결되지 않은 Wi-Fi 어댑터를 사용한다. Ethernet이 온라인인 상태에서 전용 Wi-Fi 인터페이스로 장치 AP에 연결할 수 있다. WLAN HIL은 COM 포트의 USB 일련번호와 HTTP의 board ID를 대조한다. Windows가 주변 무선망 검색을 제한하면 WLAN 위치 접근권한과 Wi-Fi 활성 상태를 확인한다. Windows 서비스 계정에서 개인 프로필에 대해 표시되는 netsh 오류 0x57은 전용 시험 PC에서 `--profile-scope all`로 재시도할 수 있다. 이 옵션은 임의 SSID에 대한 이번 시험용 프로필을 모든 사용자 범위로 만들고 종료 때 삭제한다. HTTP 소켓은 선택한 Wi-Fi 인터페이스의 192.168.4.x 주소에 바인딩한다. 수동으로는 USB 콘솔의 AP에 연결해 같은 페이지에서 업데이트할 수 있다.

```powershell
# 1차 실행은 trial 도중 리셋을 주어 이전 슬롯으로 돌아오는지 확인한다.
python "$fw/tests/canview/c6_ota_hil.py" --board viewer --port COM4 --wlan Wi-Fi --sequence 2 --rollback "$next/viewer-2.cvota"
# 같은 파일로 다시 시도하여 이번에는 trial 확정과 재부팅 후 지속성을 확인한다.
python "$fw/tests/canview/c6_ota_hil.py" --board viewer --port COM4 --wlan Wi-Fi --sequence 2 "$next/viewer-2.cvota"
```

두 실행 모두 짧은 요청과 마지막 바이트가 바뀐 이미지를 먼저 거부해야 한다. 다른 보드의 정상 패키지를 `--reject <file>`로 지정하면 잘못된 수신자도 검사한다. 설치 전송 중단은 별도의 `--interrupt-write` 실행으로 재현한다. 서명된 prefix와 이미지 일부를 보낸 뒤 USB로 보드를 리셋해 기존 슬롯과 순번을 확인한다. 실제 전원 레일 제거 시험은 USB 리셋과 별도로 수행한다. 중간 이미지 전송 중에는 기존 슬롯 유지, trial 확정 전에는 이전 앱 복귀, 확정 후에는 새 앱 지속, 페어링 데이터 보존을 확인한다. [Windows HIL 시험](../firmware/tests/canview/c6_ota_hil.py)

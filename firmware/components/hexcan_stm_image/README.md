# Controller의 STM32 ROM 업데이트 이미지 검증

Controller는 ESP-IDF PSA Crypto와 CANView 파서로 두 개의 독립된 ECDSA P-256 서명을 검증한다. 공개키는 Controller의 `stm.defaults`에만 들어간다. STM32 시스템 ROM에 기록할 데이터는 MCUboot 컨테이너 안의 raw 앱 본문이다. 빌드·실제 슬롯 선택·배포 절차는 [STM 업데이트 문서](../../../docs/stm32-uart-ota-design.md)에 있다.

| API | 검증 범위 |
| --- | --- |
| `hexcan_stm_image_open` | CVOTA002 헤더·CBOR·서명으로 구성된 prefix(최대 512바이트)를 받는다. 단일 `comm_stm` 항목의 제품·레이아웃·ABI·버전을 확인하고 native 파일 길이, 릴리스, 파일 전체의 SHA-256을 반환한다. |
| `hexcan_stm_image_verify` | MCUboot 헤더부터 서명 TLV 끝까지 정확한 파일 길이(최대 122,880바이트)를 받는다. 별도 키로 native 서명을 검증하고 보호 메타데이터, 벡터, 본문에 내장한 제품·레이아웃·릴리스를 검사한다. |
| `hexcan_stm_image_matches` | 위 두 성공 결과에서 릴리스·길이·파일 전체 해시가 일치하는지 검사한다. |
| `hexcan_stm_image_body_digest` | 검증할 때의 동일한 불변 파일과 성공 결과를 받아 raw 본문 SHA-256을 계산한다. 프로그램할 바이트는 native 오프셋 512부터 `body_size`개이며 STM 대상 주소는 0x08000000이다. |

CVOTA 오프셋 65,536 전까지의 정렬 패딩은 0이다. MCUboot 헤더 512바이트, protected TLV, 서명 TLV는 Controller의 검증 자료다. ROM에 실제 기록한 바이트와 다시 읽은 바이트의 SHA-256 비교에는 raw 본문 해시를 사용한다. `addon.cvota`와 `addon.native.bin`을 STM 시작 주소에 직접 쓰면 앱 벡터가 잘못된 위치에 놓인다.

## raw 앱 식별자

레이아웃 이름은 `g473-512k-rom-v1`이다. STM32G473 벡터의 초기 MSP는 0x20004000이고 Thumb 리셋 주소는 0x08000220부터 본문 마지막의 완전한 하프워드까지 허용한다. raw 본문 오프셋 0x200에 다음 32바이트 구조가 있다.

| 오프셋 | 형식 | 값 |
| --- | --- | --- |
| 0 | ASCII 8바이트 | `HXG4APP2` |
| 8, 12 | 각각 little-endian u32 | 보드 0x473, 레이아웃 2 |
| 16, 20 | 각각 little-endian u32 | 릴리스 N(1~2,147,483,647), N의 비트 반전 |
| 24, 28 | 각각 little-endian u32 | 실행 기준 주소 0x08000000, 구조 크기 32 |

패키저는 빌드한 앱의 이 값들을 확인한 뒤 매니페스트와 native 양쪽에 `1.0.0+N`을 서명한다. UID와 슬롯은 배포 시 선택한다. 게시한 릴리스 번호는 같은 본문과 서명 파일을 가리키도록 관리한다.

`stm_ota.py init`은 기존 디렉터리를 덮어쓰지 않고 새 디렉터리에 두 PEM 개인키를 생성한다. 개인키 파일은 암호화되지 않으므로, 서명 담당자만 읽을 수 있는 외부 위치를 사용한다. POSIX에서는 디렉터리 0700·파일 0600으로 생성한다. Windows에서는 상위 폴더에 설정한 NTFS ACL을 확인한다.

## 호스트 재검증

Linux에서 OpenSSL 3 개발 파일, CMake, C 컴파일러와 MCUboot v2.4.0의 깨끗한 체크아웃을 사용한다. 저장소 루트에서 전용 Python 환경으로 다음 명령을 실행한다. `STM_PUBLIC`은 패키지를 서명한 키에서 추출한 Controller의 공개 프로필 디렉터리다.

```sh
python -m pip install -r "$MCUBOOT_ROOT/scripts/requirements.txt"
cmake -S firmware/tests/stm_image -B "$CHECK_BUILD" -DCMAKE_C_FLAGS="-fsanitize=address,undefined"
cmake --build "$CHECK_BUILD"
MCUBOOT_ROOT="$MCUBOOT_ROOT" STM_IMAGE_CHECK="$CHECK_BUILD/stm_image_check" \
  python -B firmware/tests/test_stm_ota.py -v
"$CHECK_BUILD/stm_image_check" "$RELEASE_DIR/addon.cvota" "$STM_PUBLIC/stm.defaults"
```

C 검사는 Controller와 같은 파서에 호스트 OpenSSL을 연결한다. Python 통합 시험은 임시 키로 다른 제품 및 외부 버전과 내장 릴리스가 다른 본문에도 유효한 서명을 두 개씩 발급해 제품 검사와 본문 검사가 각각 이를 거부하는지 확인한다. 실제 ROM 기록·다시 읽기·재부팅 후 장치 식별 검사는 실물 인수 시험에 속한다.

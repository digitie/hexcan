# MirrorIMS 좌우 판별

STM32G071KBU6, STM32CubeG0의 CMSIS Device와 Arm CMSIS Core 헤더를 사용한다. 모터 제어 앱과 LIN 부트로더가 공통으로 호출할 독립 모듈이다. 아직 플래시할 수 있는 앱은 없다.

1. 송신과 구동을 금지한 상태에서 GPIO 초기화 직후 인터럽트가 GPIOA 설정을 바꾸기 전에 `mirror_id_read(delay_ms)`를 실행한다. 실제 1 ms 이상 기다리는 함수를 전달한다. PA11·PA12 리맵 또는 지연 함수 누락 시 무효를 반환한다.
2. 8회의 풀다운·풀업 쌍을 모두 확인하며 최소 16 ms가 필요하다. 유효한 값만 현재 세션에 보관한다. 무효이면 LIN 응답, 구동, 홈, 쓰기 작업을 금지한다.
3. 초기 등록에서 좌우 및 UID를 대조한다. 재기동과 절전 복귀마다 읽는다. 이전 방향과 다르면 자동으로 주소를 변경하지 않고 허가를 폐기한다. [실장표와 통합 조건](../../docs/MirrorIMS/control.md)을 따른다.

아래 명령은 저장소 루트에서 실행한다. DEVICE와 CORE는 각각 stm32g071xx.h 및 core_cm0plus.h가 있는 include 디렉터리다.

~~~sh
arm-none-eabi-gcc -mcpu=cortex-m0plus -mthumb -std=c11 -Os -Wall -Wextra -Werror -I"$DEVICE" -I"$CORE" -c firmware/mirror-ims/mirror_id.c -o /tmp/mirror_id.o
gcc -std=c11 -O2 -Wall -Wextra -Werror -isystem "$DEVICE" -isystem "$CORE" firmware/tests/mirror_id/test.c -o /tmp/test_mirror_id
/tmp/test_mirror_id
~~~

호스트 시험은 GPIO 레지스터를 모의한다. 실물의 풀업 편차, 전원 변동, 입력 정착 시간 및 두 노드 중복 등록은 별도 벤치 시험 대상이다.

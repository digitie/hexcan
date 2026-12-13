cmake_minimum_required(VERSION 3.20)
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
project(hexcan_addon C ASM)
option(HEXCAN_INTERNAL_LOOPBACK "Isolated FDCAN self-test with transceiver in standby" OFF)
option(HEXCAN_PARK_POWER "Park with the always-on Base and two physical Add-ons" OFF)
set(STM32_CUBE_G4 "" CACHE PATH "STM32CubeG4 v1.6.1 checkout with HAL and device submodules")
set(HEXCAN_TX_RULES_FILE "${CMAKE_CURRENT_SOURCE_DIR}/app/bench_tx_rules.inc"
    CACHE FILEPATH "Local per-channel TX allowlist compiled into the STM firmware")
set(dev "${STM32_CUBE_G4}/Drivers/CMSIS/Device/ST/STM32G4xx")
set(hal "${STM32_CUBE_G4}/Drivers/STM32G4xx_HAL_Driver")
set(wire "../third_party/canview/shared")
set(slot "../components/hexcan_slot")
set(board platform/stm32g473)
set(gateway ../components/hexcan_gateway)
add_executable(addon.elf app/main.c app/runtime.c app/gateway.c module/detect.c
    ${gateway}/gateway.c ${gateway}/wire.c ${gateway}/id_wire.c ${gateway}/id_inventory.c ${board}/board.c ${board}/slot_spi.c ${slot}/slot.c
    ${wire}/protocol/src/canview_wire.c
    ${dev}/Source/Templates/gcc/startup_stm32g473xx.s ${dev}/Source/Templates/system_stm32g4xx.c
    ${hal}/Src/stm32g4xx_hal.c ${hal}/Src/stm32g4xx_hal_rcc.c ${hal}/Src/stm32g4xx_hal_rcc_ex.c
    ${hal}/Src/stm32g4xx_hal_gpio.c ${hal}/Src/stm32g4xx_hal_fdcan.c ${hal}/Src/stm32g4xx_hal_cortex.c
    ${hal}/Src/stm32g4xx_hal_pwr.c ${hal}/Src/stm32g4xx_hal_pwr_ex.c)
target_include_directories(addon.elf PRIVATE interface module ${gateway}/include ${board} ${slot}/include
    ${wire}/protocol/include ${wire}/interface ${dev}/Include ${hal}/Inc
    "${STM32_CUBE_G4}/Drivers/CMSIS/Include")
target_compile_definitions(addon.elf PRIVATE STM32G473xx USE_HAL_DRIVER HSE_VALUE=16000000U
    HEXCAN_GATEWAY=1 HEXCAN_STACK_MARK=1 HEXCAN_TX_RULES_FILE="${HEXCAN_TX_RULES_FILE}" HEXCAN_INTERNAL_LOOPBACK=$<BOOL:${HEXCAN_INTERNAL_LOOPBACK}>)
if(HEXCAN_PARK_POWER)
    if(HEXCAN_INTERNAL_LOOPBACK)
        message(FATAL_ERROR "Park power requires physical CAN transceivers")
    endif()
    target_compile_definitions(addon.elf PRIVATE HEXCAN_PARK_POWER=1)
endif()
target_compile_options(addon.elf PRIVATE -mcpu=cortex-m4 -mthumb -mfloat-abi=soft -Os
    -Wall -Wextra -Werror=implicit-function-declaration -ffunction-sections -fdata-sections)
set(script "${CMAKE_CURRENT_SOURCE_DIR}/${board}/bench.ld")
set(HEXCAN_STM_RELEASE "0" CACHE STRING "Release for a ROM-programmable app, 0 builds the original bench image")
if(NOT HEXCAN_STM_RELEASE MATCHES "^(0|[1-9][0-9]*)$" OR HEXCAN_STM_RELEASE GREATER 2147483647)
    message(FATAL_ERROR "HEXCAN_STM_RELEASE must be a decimal integer in 0..2147483647")
endif()
if(NOT HEXCAN_STM_RELEASE STREQUAL "0")
    target_sources(addon.elf PRIVATE app/identity.c)
    target_compile_definitions(addon.elf PRIVATE HEXCAN_STM_RELEASE=${HEXCAN_STM_RELEASE}U)
    target_link_options(addon.elf PRIVATE -Wl,--defsym=hexcan_release_image=1)
endif()
set_property(TARGET addon.elf PROPERTY LINK_DEPENDS "${script}")
target_link_options(addon.elf PRIVATE -mcpu=cortex-m4 -mthumb -mfloat-abi=soft --specs=nosys.specs
    -T${script} -Wl,--gc-sections)
add_custom_command(TARGET addon.elf POST_BUILD COMMAND arm-none-eabi-size $<TARGET_FILE:addon.elf>
    COMMAND arm-none-eabi-objcopy -O binary $<TARGET_FILE:addon.elf> addon.bin)

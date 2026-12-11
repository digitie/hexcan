cmake_minimum_required(VERSION 3.16)
project(hexcan_slot_boot_tests C)
enable_testing()

set(bsp_dir "${CMAKE_CURRENT_LIST_DIR}/../../bsp/hexcan_base")
set(bus_dir "${CMAKE_CURRENT_LIST_DIR}/../../hexcan-base/platform/esp32c6")
add_library(slot_boot STATIC "${bsp_dir}/slot_boot.c")
target_include_directories(slot_boot PUBLIC "${bsp_dir}")

add_executable(test_slot_boot test_slot_boot.c)
target_link_libraries(test_slot_boot PRIVATE slot_boot)
add_test(NAME expander_registers COMMAND test_slot_boot)

add_executable(test_boot_i2c test_boot_i2c.c "${bus_dir}/boot_i2c.c")
target_include_directories(test_boot_i2c PRIVATE "${bus_dir}")
target_link_libraries(test_boot_i2c PRIVATE slot_boot)
add_test(NAME expander_i2c_waveform COMMAND test_boot_i2c)

add_executable(test_base_startup test_base_startup.c "${bus_dir}/base_startup.c")
target_include_directories(test_base_startup PRIVATE idf_stubs "${bus_dir}"
    "${bsp_dir}" "../../hexcan-base/interface")
add_test(NAME retained_boot_pins COMMAND test_base_startup)

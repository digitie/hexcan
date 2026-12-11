cmake_minimum_required(VERSION 3.22)
project(hexcan_stm_image_test C)
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
set(component "../../components/hexcan_stm_image")
set(cv "../../third_party/canview/shared")
add_executable(stm_image_check check.c crypto_host.c ${component}/image.c
    ${cv}/ota/src/native_stm.c ${cv}/ota/src/native_metadata.c
    ${cv}/ota/src/envelope.c ${cv}/ota/src/manifest.c ${cv}/ota/src/cbor_document.c ${cv}/ota/src/cbor_head.c)
target_include_directories(stm_image_check PRIVATE ${component} ${component}/include ${cv}/interface ${cv}/ota/src)
target_link_libraries(stm_image_check PRIVATE OpenSSL::Crypto)

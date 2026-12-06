set(root "${CMAKE_CURRENT_LIST_DIR}/../../third_party/canview")
set(sources
    "${root}/shared/ota/src/body.c"
    "${root}/shared/ota/src/cbor_document.c"
    "${root}/shared/ota/src/cbor_head.c"
    "${root}/shared/ota/src/envelope.c"
    "${root}/shared/ota/src/floor.c"
    "${root}/shared/ota/src/manifest.c"
    "${root}/shared/ota/src/native_metadata.c"
    "${root}/shared/ota/src/native_stm.c"
    "${root}/shared/ota/src/stage.c"
)
set(headers
    "${root}/shared/ota/src"
    "${root}/shared/interface"
)
if(ESP_PLATFORM)
    idf_component_register(SRCS ${sources} INCLUDE_DIRS ${headers})
else()
    add_library(canview_ota STATIC ${sources})
    target_include_directories(canview_ota PUBLIC ${headers})
endif()

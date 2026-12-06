set(root "${CMAKE_CURRENT_LIST_DIR}/../../third_party/canview")
set(sources
    "${root}/shared/protocol/src/canview_wire.c"
    "${root}/shared/protocol/src/canview_espnow_contract.c"
    "${root}/shared/protocol/src/canview_espnow.c"
)
set(headers
    "${root}/shared/protocol/include"
    "${root}/protocol"
    "${root}/shared/interface"
)
if(ESP_PLATFORM)
    idf_component_register(SRCS ${sources} INCLUDE_DIRS ${headers})
else()
    add_library(canview_espnow STATIC ${sources})
    target_include_directories(canview_espnow PUBLIC ${headers})
endif()

idf_build_get_property(lan925x_name LAN925X_COMPONENT)
if(LAN925X_NO_DRIVER)
    idf_component_register(SRCS "main.cpp")
    return()
endif()
idf_component_register(SRCS "main.cpp" PRIV_REQUIRES "${lan925x_name}" esp_driver_spi esp_driver_gpio esp_timer esp_hw_support)
if(LAN925X_BOARD)
    configure_file("${LAN925X_BOARD}" "${CMAKE_CURRENT_BINARY_DIR}/BoardConfig.h" COPYONLY)
    target_include_directories(${COMPONENT_LIB} BEFORE PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LAN925X_BOARD_DECLARED=1)
    if(LAN925X_EXERCISER)
        target_include_directories(${COMPONENT_LIB} PRIVATE "../../common")
        target_compile_definitions(${COMPONENT_LIB} PRIVATE LAN925X_EXERCISER=1
            LAN925X_CAMPAIGN=$<BOOL:${LAN925X_CAMPAIGN}>
            LAN925X_OPTION_CAMPAIGN=$<BOOL:${LAN925X_OPTION_CAMPAIGN}>
            LAN925X_CLI_MAINTENANCE=$<BOOL:${LAN925X_CLI_MAINTENANCE}>
            LAN925X_BENCH_FRAME=$<BOOL:${LAN925X_BENCH_FRAME}>)
    endif()
endif()

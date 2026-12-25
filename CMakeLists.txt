cmake_minimum_required(VERSION 3.16)

include("${CMAKE_CURRENT_LIST_DIR}/cmake/LAN925xSources.cmake")

# Declare individual LAN925X_ENABLE_<NAME> options here, before collecting them.
option(LAN925X_ENABLE_ALL "Enable every optional LAN925x library feature" OFF)
set(lan925x_features "")
# Include ordinary variables too. A parent's setting can suppress creation
# of the cache entry for an option under CMP0077.
get_cmake_property(lan925x_options VARIABLES)
list(FILTER lan925x_options INCLUDE REGEX "^LAN925X_ENABLE_[A-Za-z0-9_]+$")
list(REMOVE_ITEM lan925x_options LAN925X_ENABLE_ALL)
list(REMOVE_DUPLICATES lan925x_options)
foreach(lan925x_key IN LISTS lan925x_options)
    if(LAN925X_ENABLE_ALL OR ${lan925x_key})
        # Shadow the choice so turning ALL off restores it on reconfiguration.
        set(${lan925x_key} ON)
        list(APPEND lan925x_features "${lan925x_key}=1")
    endif()
endforeach()

if(COMMAND idf_component_register)
    idf_component_register(SRCS ${LAN925X_SOURCES} INCLUDE_DIRS "${LAN925X_INCLUDE_DIR}")
    target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC ${lan925x_features})
    return()
endif()

project(LAN925x LANGUAGES CXX)
add_library(LAN925x STATIC ${LAN925X_SOURCES} ${LAN925X_PUBLIC_HEADERS} ${LAN925X_PRIVATE_HEADERS})
add_library(LAN925x::LAN925x ALIAS LAN925x)
target_include_directories(LAN925x PUBLIC "$<BUILD_INTERFACE:${LAN925X_INCLUDE_DIR}>")
target_compile_features(LAN925x PUBLIC cxx_std_17)
target_compile_definitions(LAN925x PUBLIC ${lan925x_features})
set_target_properties(LAN925x PROPERTIES CXX_EXTENSIONS OFF)

option(LAN925X_BUILD_TESTS "Build host tests" OFF)
option(LAN925X_BUILD_EXAMPLES "Build host examples" OFF)

if(LAN925X_BUILD_TESTS)
    enable_testing()
    add_executable(lan925x_tests tests/test_foundation.cpp)
    target_link_libraries(lan925x_tests PRIVATE LAN925x::LAN925x)
    add_test(NAME profiles_and_ram COMMAND lan925x_tests)

    # Compile each public header as the first and only include, even in unity builds.
    add_library(lan925x_headers OBJECT)
    set_target_properties(lan925x_headers PROPERTIES UNITY_BUILD OFF)
    target_link_libraries(lan925x_headers PRIVATE LAN925x::LAN925x)
    file(GLOB headers CONFIGURE_DEPENDS RELATIVE "${LAN925X_INCLUDE_DIR}"
         "${LAN925X_INCLUDE_DIR}/LAN925x/*.h")
    foreach(header IN LISTS headers)
        set(unit "${CMAKE_CURRENT_BINARY_DIR}/headers/${header}.cpp")
        file(GENERATE OUTPUT "${unit}" CONTENT "#include <${header}>\n")
        target_sources(lan925x_headers PRIVATE "${unit}")
    endforeach()

    add_executable(lan925x_handoff_tests tests/test_handoff.cpp)
    target_link_libraries(lan925x_handoff_tests PRIVATE LAN925x::LAN925x)
    add_test(NAME measurement_handoff COMMAND lan925x_handoff_tests)

    add_executable(lan925x_register_tests tests/test_registers.cpp)
    target_link_libraries(lan925x_register_tests PRIVATE LAN925x::LAN925x)
    add_test(NAME register_catalog COMMAND lan925x_register_tests)

    add_executable(lan925x_probe_tests tests/test_host_probe.cpp)
    target_link_libraries(lan925x_probe_tests PRIVATE LAN925x::LAN925x)
    add_test(NAME spi_host_probe COMMAND lan925x_probe_tests)
    add_executable(lan925x_startup_tests tests/test_startup_recipe.cpp)
    target_link_libraries(lan925x_startup_tests PRIVATE LAN925x::LAN925x)
    add_test(NAME startup_recipe COMMAND lan925x_startup_tests)
    add_executable(lan925x_idf_port_tests tests/test_idf_port.cpp)
    target_include_directories(lan925x_idf_port_tests PRIVATE examples/esp_idf_bringup/main)
    target_link_libraries(lan925x_idf_port_tests PRIVATE LAN925x::LAN925x)
    add_test(NAME idf_port COMMAND lan925x_idf_port_tests)
    add_executable(lan925x_frame_tests tests/test_system_access.cpp)
    target_include_directories(lan925x_frame_tests PRIVATE src)
    target_link_libraries(lan925x_frame_tests PRIVATE LAN925x::LAN925x)
    add_test(NAME system_frames COMMAND lan925x_frame_tests)
    add_executable(lan925x_chip_tests tests/test_chip_model.cpp)
    target_link_libraries(lan925x_chip_tests PRIVATE LAN925x::LAN925x)
    add_test(NAME chip_model COMMAND lan925x_chip_tests)
    add_executable(lan925x_probe_compat tests/test_probe_compat.cpp)
    target_link_libraries(lan925x_probe_compat PRIVATE LAN925x::LAN925x)
    add_test(NAME probe_compatibility COMMAND lan925x_probe_compat)
    add_executable(lan925x_fifo_plan_tests tests/test_fifo_plan.cpp)
    target_link_libraries(lan925x_fifo_plan_tests PRIVATE LAN925x::LAN925x)
    add_test(NAME fifo_burst_sizes COMMAND lan925x_fifo_plan_tests)
    set_tests_properties(profiles_and_ram measurement_handoff register_catalog spi_host_probe
                         startup_recipe idf_port system_frames chip_model probe_compatibility fifo_burst_sizes
                         PROPERTIES TIMEOUT 15)
endif()

if(LAN925X_BUILD_EXAMPLES)
    add_executable(lan925x_budget examples/host/budget.cpp)
    target_link_libraries(lan925x_budget PRIVATE LAN925x::LAN925x)
endif()

cmake_minimum_required(VERSION 3.16)

set(lan925x_sources src/Capabilities.cpp src/RamBudget.cpp)

if(COMMAND idf_component_register)
    idf_component_register(SRCS ${lan925x_sources} INCLUDE_DIRS include)
    target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
else()
    project(LAN925x LANGUAGES CXX)
    add_library(LAN925x STATIC ${lan925x_sources})
    add_library(LAN925x::LAN925x ALIAS LAN925x)
    target_include_directories(LAN925x PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
    target_compile_features(LAN925x PUBLIC cxx_std_17)

    option(LAN925X_BUILD_TESTS "Build host tests" OFF)
    option(LAN925X_BUILD_EXAMPLES "Build host examples" OFF)

    if(LAN925X_BUILD_TESTS)
        enable_testing()
        add_executable(lan925x_tests tests/test_foundation.cpp)
        target_link_libraries(lan925x_tests PRIVATE LAN925x::LAN925x)
        add_test(NAME profiles_and_ram COMMAND lan925x_tests)
    endif()
    if(LAN925X_BUILD_EXAMPLES)
        add_executable(lan925x_budget examples/host/budget.cpp)
        target_link_libraries(lan925x_budget PRIVATE LAN925x::LAN925x)
    endif()
endif()

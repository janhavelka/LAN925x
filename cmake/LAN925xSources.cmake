# For a firmware target that compiles a pinned source snapshot directly.
# This file declares paths only. It registers no project, target or SDK.
set(LAN925X_INCLUDE_DIR "${CMAKE_CURRENT_LIST_DIR}/../include")
set(LAN925X_PUBLIC_HEADERS
    "${LAN925X_INCLUDE_DIR}/LAN925x/Capabilities.h"
    "${LAN925X_INCLUDE_DIR}/LAN925x/Controller.h"
    "${LAN925X_INCLUDE_DIR}/LAN925x/FifoPlan.h"
    "${LAN925X_INCLUDE_DIR}/LAN925x/HostProbe.h"
    "${LAN925X_INCLUDE_DIR}/LAN925x/LAN925x.h"
    "${LAN925X_INCLUDE_DIR}/LAN925x/OperationResult.h"
    "${LAN925X_INCLUDE_DIR}/LAN925x/RamBudget.h"
    "${LAN925X_INCLUDE_DIR}/LAN925x/Registers.h"
    "${LAN925X_INCLUDE_DIR}/LAN925x/StartupRecipe.h"
    "${LAN925X_INCLUDE_DIR}/LAN925x/Version.h")
set(LAN925X_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/../src/AlDl.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/Capabilities.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/CompatibilityStartup.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/Controller.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/CoreAccess.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/FieldAccess.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/HostIrq.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/HostProbe.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/ImageWindow.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/IrqClockTest.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/Mappings.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/PramEngine.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/RamBudget.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/Reset.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/StartupRecipe.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/SystemAccess.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/UpperFifoWindow.cpp")
set(LAN925X_PRIVATE_HEADERS
    "${CMAKE_CURRENT_LIST_DIR}/../src/ControllerSession.h"
    "${CMAKE_CURRENT_LIST_DIR}/../src/FieldAccess.h"
    "${CMAKE_CURRENT_LIST_DIR}/../src/PramEngine.h"
    "${CMAKE_CURRENT_LIST_DIR}/../src/SystemAccess.h"
    "${CMAKE_CURRENT_LIST_DIR}/../src/SystemTiming.h")

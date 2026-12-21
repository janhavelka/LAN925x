# For a firmware target that compiles a pinned source snapshot directly.
# This file declares paths only. It registers no project, target or SDK.
set(LAN925X_INCLUDE_DIR "${CMAKE_CURRENT_LIST_DIR}/../include")
set(LAN925X_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/../src/Capabilities.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/HostProbe.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../src/RamBudget.cpp")

cmake_minimum_required(VERSION 3.22)
set(LAN925X_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE PATH "Library source or unpacked component")
get_filename_component(EXTRA_COMPONENT_DIRS "${LAN925X_ROOT}" ABSOLUTE)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Component names follow the directory name, including for a renamed snapshot.
# Pass it through IDF's separate dependency discovery step.
get_filename_component(component_name "${EXTRA_COMPONENT_DIRS}" NAME)
idf_build_set_property(LAN925X_COMPONENT "${component_name}")
idf_build_set_property(MINIMAL_BUILD ON)
project(lan925x_measurement)

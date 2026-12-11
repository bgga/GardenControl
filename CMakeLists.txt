# ESP-IDF project (firmware). Host build/tests/simulator: see host/CMakeLists.txt.
cmake_minimum_required(VERSION 3.16)
file(READ "${CMAKE_CURRENT_LIST_DIR}/VERSION" GC_VERSION)
string(STRIP "${GC_VERSION}" GC_VERSION)
set(PROJECT_VER "${GC_VERSION}")
# Re-run CMake when VERSION changes (incremental builds kept the old version string otherwise).
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/VERSION")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(gardencontrol)

# ESP-IDF project (firmware). Host build/tests/simulator: see host/CMakeLists.txt.
cmake_minimum_required(VERSION 3.16)
file(READ "${CMAKE_CURRENT_LIST_DIR}/VERSION" GC_VERSION)
string(STRIP "${GC_VERSION}" GC_VERSION)
set(PROJECT_VER "${GC_VERSION}")
# Re-run CMake when VERSION changes (incremental builds kept the old version string otherwise).
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/VERSION")
# Board validation state from the HIL reports (ADR-037): the report version that covers this build, or empty.
file(GLOB GC_HIL_REPORTS "${CMAKE_CURRENT_LIST_DIR}/docs/hil-reports/*.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${GC_HIL_REPORTS}
             "${CMAKE_CURRENT_LIST_DIR}/scripts/hil_status.py" "${CMAKE_CURRENT_LIST_DIR}/scripts/ci/check_hil_report.py")
execute_process(COMMAND python3 "${CMAKE_CURRENT_LIST_DIR}/scripts/hil_status.py" "${GC_VERSION}"
                OUTPUT_VARIABLE GC_HIL_REPORT OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE GC_HIL_RC)
if(NOT GC_HIL_RC EQUAL 0)
    message(FATAL_ERROR "scripts/hil_status.py failed (${GC_HIL_RC})")
endif()
message(STATUS "GardenControl ${GC_VERSION}: HIL report '${GC_HIL_REPORT}'")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(COMPILE_DEFINITIONS "GC_HIL_REPORT=\"${GC_HIL_REPORT}\"" APPEND)
project(gardencontrol)

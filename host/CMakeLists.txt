# Host build: portable core, unit tests and simulator. Independent of ESP-IDF.
#   cmake -S host -B build-host -G Ninja && cmake --build build-host && ctest --test-dir build-host
cmake_minimum_required(VERSION 3.16)
project(gardencontrol_host CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GC_SANITIZE "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(GC_TSAN "Build with ThreadSanitizer" OFF)

# Same constraints as the firmware: no exceptions, no RTTI in the core.
set(GC_COMMON_FLAGS -Wall -Wextra -Wshadow -Wno-missing-field-initializers -fno-exceptions -fno-rtti)
if(GC_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()
if(GC_TSAN)
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
endif()

find_package(Threads REQUIRED)

execute_process(COMMAND git describe --always --dirty --tags
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/..
                OUTPUT_VARIABLE GC_GIT_REV OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT GC_GIT_REV)
    set(GC_GIT_REV "unknown")
endif()
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/../VERSION GC_VERSION)
string(STRIP "${GC_VERSION}" GC_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION")

add_library(cjson STATIC ../third_party/cjson/cJSON.c)
target_include_directories(cjson PUBLIC ../third_party/cjson)
set_target_properties(cjson PROPERTIES C_STANDARD 99)

add_subdirectory(../components/gc_core gc_core)
target_compile_options(gc_core PRIVATE ${GC_COMMON_FLAGS} -Werror)
target_compile_options(gc_fake PRIVATE ${GC_COMMON_FLAGS} -Werror)
target_link_libraries(gc_core PUBLIC Threads::Threads)

enable_testing()
add_subdirectory(../tests tests)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../simulator/CMakeLists.txt)
    add_subdirectory(../simulator simulator)
endif()

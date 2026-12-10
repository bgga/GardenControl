add_executable(gc_simulator main.cpp http_server.cpp mqtt_client.cpp)
target_link_libraries(gc_simulator PRIVATE gc_core gc_fake)
target_compile_options(gc_simulator PRIVATE -Wall -Wextra -Wshadow -fno-exceptions -fno-rtti)
target_compile_definitions(gc_simulator PRIVATE
    GC_VERSION="${GC_VERSION}"
    GC_WEB_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../web")

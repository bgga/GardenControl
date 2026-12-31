# gc_core: portable GardenControl core. Builds as an ESP-IDF component or as a host static library.
set(GC_CORE_SRCS
    src/common.cpp
    src/tz.cpp
    src/crypto.cpp
    src/json.cpp
    src/sensor_profiles.cpp
    src/sensor_config.cpp
    src/config.cpp
    src/config_boot.cpp
    src/safe_outputs.cpp
    src/events.cpp
    src/scheduler.cpp
    src/inputs.cpp
    src/commands.cpp
    src/power_state.cpp
    src/usage.cpp
    src/controller.cpp
    src/engine.cpp
    src/status_json.cpp
    src/storage.cpp
    src/auth.cpp
    src/api.cpp
    src/mqtt_bridge.cpp
    src/history_store.cpp
    src/modbus.cpp
    src/modbus_async.cpp
    src/rs485.cpp
    src/sensors.cpp
    src/sensor_monitor.cpp
    src/flow.cpp
    src/signals.cpp
    src/ota.cpp
    src/display_canvas.cpp
    src/display_font.cpp
    src/display_screens.cpp
    src/display.cpp
)

# Allow incremental bring-up: skip modules not yet present.
set(_gc_srcs "")
foreach(f ${GC_CORE_SRCS})
    if(EXISTS ${CMAKE_CURRENT_LIST_DIR}/${f})
        list(APPEND _gc_srcs ${f})
    endif()
endforeach()
set(GC_CORE_SRCS ${_gc_srcs})

if(ESP_PLATFORM)
    idf_component_register(SRCS ${GC_CORE_SRCS}
                           INCLUDE_DIRS include
                           REQUIRES json)
    target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror=return-type)
else()
    add_library(gc_core STATIC ${GC_CORE_SRCS})
    target_include_directories(gc_core PUBLIC include)
    target_link_libraries(gc_core PUBLIC cjson)
    target_compile_features(gc_core PUBLIC cxx_std_17)

    # Host-only fakes (tests, simulator). Never part of the firmware.
    add_library(gc_fake STATIC host/fake_hal.cpp host/fake_modbus.cpp)
    target_include_directories(gc_fake PUBLIC host)
    target_link_libraries(gc_fake PUBLIC gc_core)
endif()

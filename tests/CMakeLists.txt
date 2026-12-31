add_executable(gc_tests
    test_main.cpp
    test_tz_crypto.cpp
    test_config.cpp
    test_safe_outputs.cpp
    test_controller.cpp
    test_scheduler.cpp
    test_schedule_rules.cpp
    test_adjust.cpp
    test_engine.cpp
    test_storage.cpp
    test_api.cpp
    test_mqtt.cpp
    test_history.cpp
    test_modbus.cpp
    test_modbus_async.cpp
    test_rs485.cpp
    test_sensors.cpp
    test_sensors_v1.cpp
    test_sensors_linear.cpp
    test_flow.cpp
    test_rain_interrupt.cpp
    test_audit_regressions.cpp
    test_audit_c.cpp
    test_arm_button.cpp
    test_signals.cpp
    test_ota.cpp
    test_wifi.cpp
    test_bench.cpp
    test_power_loss.cpp
    test_service_test.cpp
    test_cycle_soak.cpp
    test_usage.cpp
    test_display.cpp
)
target_link_libraries(gc_tests PRIVATE gc_core gc_fake)
target_compile_definitions(gc_tests PRIVATE GC_EXAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../docs/examples")
target_compile_options(gc_tests PRIVATE -Wall -Wextra -fno-exceptions -fno-rtti)
add_test(NAME gc_tests COMMAND gc_tests)

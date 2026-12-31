set(srcs drivers.cpp board.cpp eth.cpp oled.cpp)
if(CONFIG_GC_COMMISSIONING)
    list(APPEND srcs commissioning.cpp)
else()
    list(APPEND srcs controller_app.cpp net.cpp modbus_rtu.cpp rs485_port.cpp signals_task.cpp display_task.cpp wifi.cpp)
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS include
                       REQUIRES gc_core esp_driver_i2c esp_driver_gpio esp_driver_spi esp_driver_uart esp_driver_rmt esp_driver_ledc
                                esp_driver_pcnt
                                esp_timer nvs_flash
                                bootloader_support esp_hw_support esp_system esp_eth esp_netif esp_event
                                console app_update spi_flash esp_partition lwip esp_http_server mqtt esp_wifi esp_psram)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror=return-type)

if(NOT CONFIG_GC_COMMISSIONING)
    # Web UI is gzip-compressed at build time (deterministic) and embedded in the application image.
    idf_build_get_property(python PYTHON)
    set(web_dir "${CMAKE_CURRENT_LIST_DIR}/../../web")
    set(gz_script "${CMAKE_CURRENT_LIST_DIR}/../../scripts/gzip_asset.py")
    set(gz_files "")
    foreach(f index.html app.js i18n.js app.css)
        set(out "${CMAKE_CURRENT_BINARY_DIR}/${f}.gz")
        add_custom_command(OUTPUT "${out}"
                           COMMAND ${python} "${gz_script}" "${web_dir}/${f}" "${out}"
                           DEPENDS "${web_dir}/${f}" "${gz_script}"
                           VERBATIM)
        list(APPEND gz_files "${out}")
    endforeach()
    add_custom_target(gc_web_assets DEPENDS ${gz_files})
    add_dependencies(${COMPONENT_LIB} gc_web_assets)
    foreach(gz ${gz_files})
        target_add_binary_data(${COMPONENT_LIB} "${gz}" BINARY DEPENDS gc_web_assets)
    endforeach()
endif()

set(srcs drivers.cpp board.cpp eth.cpp)
if(CONFIG_GC_COMMISSIONING)
    list(APPEND srcs commissioning.cpp)
else()
    list(APPEND srcs controller_app.cpp net_stub.cpp)
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS include
                       REQUIRES gc_core esp_driver_i2c esp_driver_gpio esp_driver_spi esp_timer nvs_flash
                                bootloader_support esp_hw_support esp_system esp_eth esp_netif esp_event
                                console app_update spi_flash lwip)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror=return-type)

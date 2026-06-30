add_library(target_network)
target_sources(target_network PRIVATE
    dhcp_server.c
    mqtt_client.cpp
    wifi_driver.cpp
    mqtt_transport.cpp
)
target_include_directories(target_network PUBLIC
    ${PROJECT_SOURCE_DIR}
)
target_link_libraries(target_network PUBLIC
    app_core
    target_utils
    target_config
    pico_stdlib
    pico_lwip_mqtt
    pico_cyw43_arch_lwip_sys_freertos
)

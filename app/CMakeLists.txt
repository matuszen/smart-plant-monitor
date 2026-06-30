add_library(app_core)
target_sources(app_core PRIVATE
    controllers/irrigation_controller.cpp
    controllers/sensor_controller.cpp
    controllers/connection_controller.cpp
    context.cpp
    hooks.cpp
)
target_include_directories(app_core PUBLIC
    ${PROJECT_SOURCE_DIR}
)
target_link_libraries(app_core PUBLIC
    target_sensors
    target_utils
    target_config
    target_network
    target_web
    pico_stdlib
    FreeRTOS-Kernel
)

add_executable(smart_plant_monitor
    tasks/button_task.cpp
    tasks/task_entry.cpp
    tasks/led_task.cpp
    tasks/network_task.cpp
    tasks/sensor_task.cpp
    tasks/wifi_task.cpp
    main.cpp
)
target_include_directories(smart_plant_monitor PRIVATE
    ${PROJECT_SOURCE_DIR}
)
target_link_libraries(smart_plant_monitor PRIVATE
    app_core
    target_network
    target_web
    target_utils
    target_config
    pico_stdlib
    pico_cyw43_arch_lwip_sys_freertos
    pico_lwip_mdns
    hardware_adc
    hardware_i2c
    hardware_gpio
    hardware_pwm
    FreeRTOS-Kernel-Heap4
)

pico_enable_stdio_usb(smart_plant_monitor 1)
pico_enable_stdio_uart(smart_plant_monitor 0)

pico_add_extra_outputs(smart_plant_monitor)

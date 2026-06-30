add_library(target_utils)
target_sources(target_utils PRIVATE
    flash_manager.cpp
    common.cpp
)
target_include_directories(target_utils PUBLIC
    ${PROJECT_SOURCE_DIR}
)
target_link_libraries(target_utils PUBLIC
    target_config
    pico_stdlib
    pico_multicore
    pico_cyw43_arch_lwip_sys_freertos
    hardware_flash
    hardware_sync
    FreeRTOS-Kernel
)

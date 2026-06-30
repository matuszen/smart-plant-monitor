add_library(target_sensors)
target_sources(target_sensors PRIVATE
    environmental_sensor.cpp
    light_sensor.cpp
    soil_moisture_sensor.cpp
    water_level_sensor.cpp
)
target_include_directories(target_sensors PUBLIC
    ${PROJECT_SOURCE_DIR}
)
target_link_libraries(target_sensors PUBLIC
    target_utils
    pico_stdlib
    hardware_adc
    hardware_i2c
    hardware_gpio
)

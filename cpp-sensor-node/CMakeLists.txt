cmake_minimum_required(VERSION 3.14)
project(cpp_sensor_node CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Show compiler warnings: they often point at real bugs.
add_compile_options(-Wall -Wextra -Wpedantic)

# Find dependencies.
# Paho MQTT C++ ships a CMake package config (PahoMqttCppConfig.cmake),
# which also pulls in the Paho C library, OpenSSL and Threads for us.
find_package(PahoMqttCpp REQUIRED)
find_package(Threads REQUIRED)

# Hardware abstraction layer + Sensor, without any networking.
# Shared by the program and the unit tests (like a small .jar both use).
add_library(sensor_core STATIC
    src/Sensor.cpp
    src/hal/SimulatedSensorDriver.cpp
)
target_include_directories(sensor_core PUBLIC src)

# The sensor node program
add_executable(sensor_node
    src/main.cpp
    src/Network.cpp
)
target_link_libraries(sensor_node PRIVATE sensor_core PahoMqttCpp::paho-mqttpp3 Threads::Threads)

# Unit tests (run with: ctest --test-dir build --output-on-failure)
enable_testing()
add_executable(hal_tests tests/test_hal.cpp)
target_link_libraries(hal_tests PRIVATE sensor_core)
add_test(NAME hal_tests COMMAND hal_tests)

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

# Hardware abstraction layer, Sensor and the power-saving sampler, without
# any networking. Shared by the program, the tests and the benchmark
# (like a small .jar they all use).
add_library(sensor_core STATIC
    src/Sensor.cpp
    src/hal/SimulatedSensorDriver.cpp
    src/power/AdaptiveSampler.cpp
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

# Fixed vs adaptive sampling on one simulated hour (run: ./build/power_benchmark)
add_executable(power_benchmark tools/power_benchmark.cpp)
target_link_libraries(power_benchmark PRIVATE sensor_core)

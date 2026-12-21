cmake_minimum_required(VERSION 3.14)
project(cpp_sensor_node CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find dependencies.
# Paho MQTT C++ ships a CMake package config (PahoMqttCppConfig.cmake),
# which also pulls in the Paho C library, OpenSSL and Threads for us.
find_package(PahoMqttCpp REQUIRED)
find_package(Threads REQUIRED)

# Add source files
add_executable(sensor_node
    src/main.cpp
    src/Sensor.cpp
    src/Network.cpp
)

# Link libraries
target_link_libraries(sensor_node PRIVATE PahoMqttCpp::paho-mqttpp3 Threads::Threads)

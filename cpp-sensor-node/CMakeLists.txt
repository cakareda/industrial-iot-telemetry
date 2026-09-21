cmake_minimum_required(VERSION 3.14)
project(cpp_sensor_node CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find dependencies
find_package(CURL REQUIRED)
find_package(Threads REQUIRED)

# Add source files
add_executable(sensor_node
    src/main.cpp
    src/Sensor.cpp
    src/Network.cpp
)

# Link libraries
target_link_libraries(sensor_node PRIVATE CURL::libcurl Threads::Threads)

cmake_minimum_required(VERSION 3.12)
project(MaxxTraderFIX8Client)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Set FIX8 paths
set(FIX8_INCLUDE_DIRS "/usr/local/include")
set(FIX8_LIBRARIES "/usr/local/lib/libfix8.so")

# Include directories
include_directories(
    ${FIX8_INCLUDE_DIRS}
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/generated
)

# Add executable
add_executable(SimpleTestFIX8Client SimpleTestFIX8Client.cpp
    generated/FIX42_types.cpp
    generated/FIX42_classes.cpp
    generated/FIX42_traits.cpp)

# Link libraries
target_link_libraries(SimpleTestFIX8Client
    ${FIX8_LIBRARIES}
    pthread
    dl
    rt
    PocoFoundation
    PocoUtil
    PocoXML
    PocoNet
)
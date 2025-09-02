cmake_minimum_required(VERSION 3.15)
project(wirecat VERSION 1.0 LANGUAGES CXX)

# Use C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Create the executable named 'wirecat'
add_executable(wirecat main.cpp)

# Include directories (adjust if cxxopts.hpp is in a subfolder)
target_include_directories(wirecat PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# Link pthread (needed for std::thread)
find_package(Threads REQUIRED)
target_link_libraries(wirecat PRIVATE Threads::Threads)

# Installation rules
install(TARGETS wirecat
        RUNTIME DESTINATION bin)

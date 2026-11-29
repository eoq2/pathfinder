cmake_minimum_required(VERSION 3.25)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

project(Tickpath VERSION 0.1.5)

add_library(${PROJECT_NAME} SHARED
    src/sim/Sim.cpp
    src/sim/Search.cpp
    src/sim/Macro.cpp
    src/mod/LevelReader.cpp
    src/mod/main.cpp
)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Set the GEODE_SDK environment variable to your Geode SDK folder")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(${PROJECT_NAME})

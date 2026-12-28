cmake_minimum_required(VERSION 3.22)
project(dual_mcu_mc_server_a C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Point STM32CUBEN6_DIR to your STM32CubeN6 package (or import this into STM32CubeIDE).
if(NOT DEFINED STM32CUBEN6_DIR)
    message(STATUS "Set -DSTM32CUBEN6_DIR=<path> and a Cortex-M55 toolchain file to build.")
endif()

add_library(common_ipc STATIC
    ../common/parallel_bus.c
)
target_include_directories(common_ipc PUBLIC ../common)

add_executable(mcu_a.elf
    main_a.c
)
target_include_directories(mcu_a.elf PRIVATE
    ../common
    ../third_party/bareiron/include
)
target_link_libraries(mcu_a.elf PRIVATE common_ipc)

cmake_minimum_required(VERSION 3.22)
project(dual_mcu_mc_server_b C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT DEFINED STM32CUBEN6_DIR)
    message(STATUS "Set -DSTM32CUBEN6_DIR=<path> and a Cortex-M55 toolchain file to build.")
endif()

add_library(common_ipc STATIC
    ../common/parallel_bus.c
)
target_include_directories(common_ipc PUBLIC ../common)

add_executable(mcu_b.elf
    main_b.c
)
target_include_directories(mcu_b.elf PRIVATE
    ../common
    ../third_party/bareiron/include
)
target_link_libraries(mcu_b.elf PRIVATE common_ipc)

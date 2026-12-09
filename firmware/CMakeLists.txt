cmake_minimum_required(VERSION 3.28)

# Default to the sibling pico-sdk clone unless PICO_SDK_PATH is already provided.
if(NOT DEFINED PICO_SDK_PATH AND NOT DEFINED ENV{PICO_SDK_PATH})
  get_filename_component(PICO_SDK_PATH "${CMAKE_CURRENT_LIST_DIR}/../../pico-sdk" ABSOLUTE)
endif()

if(NOT DEFINED PICO_BOARD)
  set(PICO_BOARD pico CACHE STRING "Raspberry Pi Pico board type")
endif()

include("${PICO_SDK_PATH}/pico_sdk_init.cmake")

project(pico-mmio-firmware VERSION 0.1.0 LANGUAGES C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

pico_sdk_init()

# Import our header-only pico::mmio and pico::rp2040 libraries (no host tests/examples).
set(PICO_MMIO_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(PICO_MMIO_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/.." "${CMAKE_CURRENT_BINARY_DIR}/pico-mmio")

add_subdirectory(uart_demo)

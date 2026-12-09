cmake_minimum_required(VERSION 3.28)
project(pico-mmio VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(PICO_MMIO_IS_TOP_LEVEL ${PROJECT_IS_TOP_LEVEL})
option(PICO_MMIO_BUILD_EXAMPLES "Build example applications" ${PICO_MMIO_IS_TOP_LEVEL})
option(PICO_MMIO_BUILD_TESTS "Build unit and compile-fail tests" ${PICO_MMIO_IS_TOP_LEVEL})

if(PICO_MMIO_IS_TOP_LEVEL)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/output")
  set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.bin")
  set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.bin")
endif()

# --- Header-only libraries ---

# pico::mmio
add_library(pico-mmio-core INTERFACE)
target_include_directories(pico-mmio-core INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libs/mmio/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(pico-mmio-core INTERFACE cxx_std_23)
add_library(pico::mmio ALIAS pico-mmio-core)

# pico::util (chip-agnostic embedded utilities)
add_library(pico-mmio-util INTERFACE)
target_include_directories(pico-mmio-util INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libs/util/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(pico-mmio-util INTERFACE cxx_std_23)
add_library(pico::util ALIAS pico-mmio-util)

# pico::drivers (chip-agnostic device drivers & HAL concepts)
add_library(pico-mmio-drivers INTERFACE)
target_include_directories(pico-mmio-drivers INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libs/drivers/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(pico-mmio-drivers INTERFACE cxx_std_23)
add_library(pico::drivers ALIAS pico-mmio-drivers)

# pico::rp2040
add_library(pico-mmio-rp2040 INTERFACE)
target_include_directories(pico-mmio-rp2040 INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libs/rp2040/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(pico-mmio-rp2040 INTERFACE cxx_std_23)
target_link_libraries(pico-mmio-rp2040 INTERFACE pico::mmio pico::drivers)
add_library(pico::rp2040 ALIAS pico-mmio-rp2040)

# Umbrella target: pico::all
add_library(pico-mmio-all INTERFACE)
target_link_libraries(pico-mmio-all INTERFACE pico::mmio pico::util pico::drivers pico::rp2040)
add_library(pico::all ALIAS pico-mmio-all)

# --- Examples ---
if(PICO_MMIO_BUILD_EXAMPLES)
  add_subdirectory(libs/mmio/examples)
  add_subdirectory(libs/rp2040/examples)
endif()

# --- Tests ---
if(PICO_MMIO_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

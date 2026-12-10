cmake_minimum_required(VERSION 3.28)
project(consulate VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CONSULATE_IS_TOP_LEVEL ${PROJECT_IS_TOP_LEVEL})
option(CONSULATE_BUILD_TESTS "Build unit and compile-fail tests" ${CONSULATE_IS_TOP_LEVEL})

if(CONSULATE_IS_TOP_LEVEL)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/output")
  set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.bin")
  set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.bin")
endif()

# --- Header-only libraries ---

# consulate::mmio
add_library(consulate-mmio INTERFACE)
target_include_directories(consulate-mmio INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libs/mmio/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(consulate-mmio INTERFACE cxx_std_23)
add_library(consulate::mmio ALIAS consulate-mmio)

# consulate::util (chip-agnostic embedded utilities)
add_library(consulate-util INTERFACE)
target_include_directories(consulate-util INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libs/util/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(consulate-util INTERFACE cxx_std_23)
add_library(consulate::util ALIAS consulate-util)

# consulate::drivers (chip-agnostic device drivers & HAL concepts)
add_library(consulate-drivers INTERFACE)
target_include_directories(consulate-drivers INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libs/drivers/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(consulate-drivers INTERFACE cxx_std_23)
add_library(consulate::drivers ALIAS consulate-drivers)

# consulate::rp2040
add_library(consulate-rp2040 INTERFACE)
target_include_directories(consulate-rp2040 INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libs/rp2040/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(consulate-rp2040 INTERFACE cxx_std_23)
target_link_libraries(consulate-rp2040 INTERFACE consulate::mmio consulate::drivers)
add_library(consulate::rp2040 ALIAS consulate-rp2040)

# Umbrella target: consulate::all
add_library(consulate-all INTERFACE)
target_link_libraries(consulate-all INTERFACE consulate::mmio consulate::util consulate::drivers consulate::rp2040)
add_library(consulate::all ALIAS consulate-all)

# --- Tests ---
if(CONSULATE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

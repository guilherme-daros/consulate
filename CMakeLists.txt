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
  set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.bin")
  set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.bin")
endif()

include(FetchContent)

set(SML_DIR "" CACHE PATH "Optional path to a local boost-ext/sml checkout")
if(SML_DIR)
  set(SML_SOURCE_DIR "${SML_DIR}")
else()
  FetchContent_Declare(
    sml
    URL https://github.com/boost-ext/sml/archive/refs/tags/v1.2.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  FetchContent_MakeAvailable(sml)
  set(SML_SOURCE_DIR "${sml_SOURCE_DIR}")
endif()

add_library(boost-sml INTERFACE)
target_include_directories(boost-sml SYSTEM INTERFACE "${SML_SOURCE_DIR}/include")
add_library(boost::sml ALIAS boost-sml)

# --- Header-only libraries ---

# mmio, core and drivers know no chip (tests/scripts/test_library_boundaries.py checks); rp2040 builds on them.

# consulate::mmio
add_library(consulate-mmio INTERFACE)
target_include_directories(consulate-mmio INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libs/mmio/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(consulate-mmio INTERFACE cxx_std_23)
add_library(consulate::mmio ALIAS consulate-mmio)

# consulate::core (chip-agnostic embedded core primitives: io, sync, async)
add_library(consulate-core INTERFACE)
target_include_directories(consulate-core INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/libs/core/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(consulate-core INTERFACE cxx_std_23)
add_library(consulate::core ALIAS consulate-core)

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
# core is a dependency: the async GPIO/USB glue builds on consulate::async (EventFlags, ByteStream), and this library
# provides the CPU port it needs (consulate/port/Cpu.hpp).
target_link_libraries(consulate-rp2040 INTERFACE consulate::mmio consulate::core consulate::drivers boost::sml)
add_library(consulate::rp2040 ALIAS consulate-rp2040)

# Umbrella target: consulate::all
add_library(consulate-all INTERFACE)
target_link_libraries(consulate-all INTERFACE consulate::mmio consulate::core consulate::drivers consulate::rp2040)
add_library(consulate::all ALIAS consulate-all)

# --- Tests ---
if(CONSULATE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

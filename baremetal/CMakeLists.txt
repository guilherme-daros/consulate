cmake_minimum_required(VERSION 3.28)

# 100% standalone bare-metal RP2040 firmware build (ZERO pico-sdk dependency).
# Configure with:
#   cmake -G Ninja -S baremetal -B build/baremetal \
#     -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/rp2040.cmake -DCMAKE_BUILD_TYPE=Release

project(pico-mmio-baremetal VERSION 0.1.0 LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
include(FetchContent)

get_filename_component(PLAYGROUND_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(BOOT_DIR "${PLAYGROUND_ROOT}/libs/rp2040/boot")
set(RUNTIME_DIR "${PLAYGROUND_ROOT}/libs/rp2040/runtime")
set(USB_DIR "${PLAYGROUND_ROOT}/libs/rp2040/usb")
set(SCRIPTS_DIR "${PLAYGROUND_ROOT}/scripts")
set(UF2_OUTPUT_DIR "${PLAYGROUND_ROOT}/output")

# Upstream TinyUSB (hardware-agnostic core + CDC class only — ZERO pico-sdk).
# Override with -DTINYUSB_DIR=/path/to/tinyusb for offline builds.
set(TINYUSB_DIR "" CACHE PATH "Optional path to a local upstream TinyUSB checkout")
if(TINYUSB_DIR)
  set(TINYUSB_SOURCE_DIR "${TINYUSB_DIR}")
else()
  FetchContent_Declare(
    tinyusb
    URL https://github.com/hathach/tinyusb/archive/refs/tags/0.18.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  FetchContent_MakeAvailable(tinyusb)
  set(TINYUSB_SOURCE_DIR "${tinyusb_SOURCE_DIR}")
endif()

# Import header-only pico::mmio, pico::util, pico::drivers, pico::rp2040 (no host examples/tests).
set(PICO_MMIO_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(PICO_MMIO_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${PLAYGROUND_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/pico-mmio")

# --- 1. Stage-2 Bootloader (256 bytes at 0x10000000 with RP2040 CRC32) ---
add_executable(boot2_w25q080 "${BOOT_DIR}/boot2_w25q080.S")
target_link_options(boot2_w25q080 PRIVATE
  "-T${BOOT_DIR}/boot2.ld"
  "-Wl,--build-id=none"
)
set_target_properties(boot2_w25q080 PROPERTIES
  SUFFIX ".elf"
  LINK_DEPENDS "${BOOT_DIR}/boot2.ld"
)

set(BOOT2_BIN "${CMAKE_CURRENT_BINARY_DIR}/boot2_w25q080.bin")
set(BOOT2_PADDED_S "${CMAKE_CURRENT_BINARY_DIR}/boot2_w25q080_padded.S")

add_custom_command(
  OUTPUT "${BOOT2_BIN}"
  DEPENDS boot2_w25q080
  COMMAND "${CMAKE_OBJCOPY}" -Obinary "$<TARGET_FILE:boot2_w25q080>" "${BOOT2_BIN}"
  VERBATIM
)

add_custom_command(
  OUTPUT "${BOOT2_PADDED_S}"
  DEPENDS "${BOOT2_BIN}" "${SCRIPTS_DIR}/pad_boot2.py"
  COMMAND "${Python3_EXECUTABLE}" "${SCRIPTS_DIR}/pad_boot2.py" "${BOOT2_BIN}" "${BOOT2_PADDED_S}"
  VERBATIM
)

# --- 2. Freestanding C++23 RP2040 Runtime (boot2 + vector table + Startup.cpp + stubs) ---
add_library(rp2040_baremetal_runtime OBJECT
  "${BOOT2_PADDED_S}"
  "${BOOT_DIR}/Startup.cpp"
  "${RUNTIME_DIR}/Freestanding.cpp"
)
target_link_libraries(rp2040_baremetal_runtime PRIVATE pico::rp2040)
target_compile_options(rp2040_baremetal_runtime PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
)
# Prevent GCC from optimizing our freestanding memcpy/memset loops into recursive calls.
set_source_files_properties("${RUNTIME_DIR}/Freestanding.cpp" PROPERTIES
  COMPILE_OPTIONS "-fno-tree-loop-distribute-patterns"
)

# --- 2b. Standalone Upstream TinyUSB + Pure C++23 RP2040 DCD + UsbSerial (CDC-ACM) ---
# Compiles ONLY TinyUSB's hardware-agnostic core + CDC class, paired with our own
# C++23 RP2040 DCD (TinyUsbDcd.cpp) built on rp2040::hal::UsbDeviceController.
add_library(rp2040_usb_cdc STATIC
  "${TINYUSB_SOURCE_DIR}/src/tusb.c"
  "${TINYUSB_SOURCE_DIR}/src/common/tusb_fifo.c"
  "${TINYUSB_SOURCE_DIR}/src/device/usbd.c"
  "${TINYUSB_SOURCE_DIR}/src/device/usbd_control.c"
  "${TINYUSB_SOURCE_DIR}/src/class/cdc/cdc_device.c"
  "${USB_DIR}/TinyUsbDcd.cpp"
  "${USB_DIR}/UsbCdcDescriptors.cpp"
)
target_include_directories(rp2040_usb_cdc PUBLIC "${USB_DIR}/include")
target_include_directories(rp2040_usb_cdc SYSTEM PUBLIC "${TINYUSB_SOURCE_DIR}/src")
target_link_libraries(rp2040_usb_cdc PUBLIC pico::rp2040)
target_compile_options(rp2040_usb_cdc PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
)

# Helper to define a standalone bare-metal RP2040 executable + .uf2 + .dis + size report.
function(add_baremetal_demo TARGET_NAME SOURCE_FILE)
  add_executable(${TARGET_NAME}
    "${SOURCE_FILE}"
    $<TARGET_OBJECTS:rp2040_baremetal_runtime>
  )
  target_link_libraries(${TARGET_NAME} PRIVATE pico::rp2040 pico::util ${ARGN} gcc)
  target_compile_options(${TARGET_NAME} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
  )
  target_link_options(${TARGET_NAME} PRIVATE
    "-T${BOOT_DIR}/rp2040.ld"
    "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}.map"
    "-Wl,--print-memory-usage"
  )
  set_target_properties(${TARGET_NAME} PROPERTIES
    SUFFIX ".elf"
    LINK_DEPENDS "${BOOT_DIR}/rp2040.ld"
  )

  set(UF2_FILE "${UF2_OUTPUT_DIR}/${TARGET_NAME}.uf2")
  set(DIS_FILE "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}.dis")

  add_custom_command(
    TARGET ${TARGET_NAME} POST_BUILD
    COMMAND "${Python3_EXECUTABLE}" "${SCRIPTS_DIR}/elf2uf2.py" "$<TARGET_FILE:${TARGET_NAME}>" "${UF2_FILE}"
    COMMAND "${CMAKE_OBJDUMP}" -h -d "$<TARGET_FILE:${TARGET_NAME}>" > "${DIS_FILE}"
    COMMAND "${CMAKE_SIZE}" "$<TARGET_FILE:${TARGET_NAME}>"
    BYPRODUCTS "${UF2_FILE}" "${DIS_FILE}"
    VERBATIM
  )
endfunction()

# --- 3. Standalone Bare-Metal Demos (zero pico-sdk, zero malloc!) ---
add_baremetal_demo(BlinkDemoBareMetal "${PLAYGROUND_ROOT}/firmware/demo/blink/Main.cpp")
add_baremetal_demo(PwmDemoBareMetal "${PLAYGROUND_ROOT}/firmware/demo/pwm/Main.cpp")
add_baremetal_demo(AsyncBlinkBareMetal "${CMAKE_CURRENT_LIST_DIR}/AsyncBlinkMain.cpp")
add_baremetal_demo(UsbSerialBareMetal "${CMAKE_CURRENT_LIST_DIR}/UsbSerialMain.cpp" rp2040_usb_cdc)
add_baremetal_demo(UartDemoBareMetal "${CMAKE_CURRENT_LIST_DIR}/UartDemoMain.cpp" rp2040_usb_cdc)
add_baremetal_demo(IrqDemoBareMetal "${CMAKE_CURRENT_LIST_DIR}/IrqDemoMain.cpp" rp2040_usb_cdc)
add_baremetal_demo(AdcDemoBareMetal "${CMAKE_CURRENT_LIST_DIR}/AdcDemoMain.cpp" rp2040_usb_cdc)

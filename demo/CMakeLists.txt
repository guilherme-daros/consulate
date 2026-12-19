cmake_minimum_required(VERSION 3.28)

# Unified RP2040 firmware demos supporting two backends:
#   -DDEMO_BACKEND=baremetal : 100% standalone C++23 (-nostdlib, zero pico-sdk, upstream TinyUSB)
#   -DDEMO_BACKEND=pico-sdk  : Official pico-sdk runtime & USB stdio (side-by-side comparison)

set(DEMO_BACKEND "baremetal" CACHE STRING "RP2040 firmware backend: baremetal or pico-sdk")
set_property(CACHE DEMO_BACKEND PROPERTY STRINGS baremetal pico-sdk)

get_filename_component(CONSULATE_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

if(DEMO_BACKEND STREQUAL "pico-sdk")
  if(NOT DEFINED PICO_SDK_PATH AND NOT DEFINED ENV{PICO_SDK_PATH})
    get_filename_component(PICO_SDK_PATH "${CONSULATE_ROOT}/../pico-sdk" ABSOLUTE)
  endif()
  if(NOT DEFINED PICO_BOARD)
    set(PICO_BOARD pico CACHE STRING "Raspberry Pi Pico board type")
  endif()
  include("${PICO_SDK_PATH}/pico_sdk_init.cmake")
elseif(NOT DEMO_BACKEND STREQUAL "baremetal")
  message(FATAL_ERROR "Unsupported DEMO_BACKEND='${DEMO_BACKEND}'. Expected 'baremetal' or 'pico-sdk'.")
endif()

project(consulate-demos VERSION 0.1.0 LANGUAGES C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Import header-only consulate::mmio, consulate::core, consulate::drivers, consulate::rp2040 (no host tests).
set(CONSULATE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${CONSULATE_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/consulate")

if(DEMO_BACKEND STREQUAL "baremetal")
  include("${CONSULATE_ROOT}/cmake/backend_baremetal.cmake")
else()
  include("${CONSULATE_ROOT}/cmake/backend_picosdk.cmake")
endif()

# --- Unified RP2040 Demos ---
# Shared Main.cpp demos have identical logic across both backends;
# USB console demos select BareMetalMain.cpp or PicoSdkMain.cpp automatically.
add_rp2040_demo(Blink          SOURCES   blink/Main.cpp)
add_rp2040_demo(Pwm            SOURCES   pwm/Main.cpp)
add_rp2040_demo(AsyncBlink     SOURCES   async_blink/Main.cpp)
add_rp2040_demo(UsbSerial      BAREMETAL usb_serial/BareMetalMain.cpp PICOSDK usb_serial/PicoSdkMain.cpp USB_STDIO)
add_rp2040_demo(Uart           BAREMETAL uart/BareMetalMain.cpp       PICOSDK uart/PicoSdkMain.cpp       USB_STDIO)
add_rp2040_demo(Irq            BAREMETAL irq/BareMetalMain.cpp        PICOSDK irq/PicoSdkMain.cpp        USB_STDIO)
add_rp2040_demo(Adc            BAREMETAL adc/BareMetalMain.cpp        PICOSDK adc/PicoSdkMain.cpp        USB_STDIO)
add_rp2040_demo(Watchdog       BAREMETAL watchdog/BareMetalMain.cpp   PICOSDK watchdog/PicoSdkMain.cpp   USB_STDIO)
add_rp2040_demo(Rtc            BAREMETAL rtc/BareMetalMain.cpp        PICOSDK rtc/PicoSdkMain.cpp        USB_STDIO)
add_rp2040_demo(Multicore      BAREMETAL multicore/BareMetalMain.cpp  PICOSDK multicore/PicoSdkMain.cpp  USB_STDIO PICO_LIBS pico_multicore)
add_rp2040_demo(I2cBusScan     BAREMETAL i2c_bus_scan/BareMetalMain.cpp PICOSDK i2c_bus_scan/PicoSdkMain.cpp USB_STDIO)

# The bootloader owns the first 48 KB (0xC000); the slot table starts right after it.
add_rp2040_demo(UartBootloader SOURCES   uart_bootloader/Main.cpp     USB_LIB rp2040_usb_cdc_bootloader BAREMETAL_ONLY FAULT_REPORT IMAGE_LIMIT 0xC000)
if(TARGET UartBootloaderDemoBareMetal AND CONSULATE_BOOT_REQUIRE_SIGNED AND NOT CONSULATE_BOOT_PUBLIC_KEY)
  message(FATAL_ERROR "CONSULATE_BOOT_REQUIRE_SIGNED needs CONSULATE_BOOT_PUBLIC_KEY: with no key it would check nothing")
endif()
if(TARGET UartBootloaderDemoBareMetal AND CONSULATE_BOOT_PUBLIC_KEY)
  consulate_boot_public_key_header("${CONSULATE_BOOT_PUBLIC_KEY}" "${CMAKE_CURRENT_BINARY_DIR}/uart_bootloader")
  target_include_directories(UartBootloaderDemoBareMetal PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/uart_bootloader")
  target_compile_definitions(UartBootloaderDemoBareMetal PRIVATE CONSULATE_BOOT_SIGNING=1
                             CONSULATE_BOOT_REQUIRE_SIGNED=$<BOOL:${CONSULATE_BOOT_REQUIRE_SIGNED}>)
endif()
add_rp2040_demo(AsyncConsole   SOURCES   async_console/Main.cpp       USB_STDIO BAREMETAL_ONLY)
add_rp2040_demo(AsyncMulticore SOURCES   async_multicore/Main.cpp     USB_STDIO BAREMETAL_ONLY)
add_rp2040_demo(Shell          SOURCES   shell/Main.cpp               USB_STDIO BAREMETAL_ONLY FAULT_REPORT)
add_rp2040_demo(Sensors        SOURCES   sensors/Main.cpp             USB_STDIO BAREMETAL_ONLY)
add_rp2040_demo(UsbHid         SOURCES   usb_hid/Main.cpp             USB_LIB rp2040_usb_cdc_hid BAREMETAL_ONLY)
add_rp2040_demo(UsbMscMidi     SOURCES   usb_msc_midi/Main.cpp        USB_LIB rp2040_usb_cdc_msc_midi BAREMETAL_ONLY)
add_rp2040_demo(UsbHostHid     SOURCES   usb_host_hid/Main.cpp        USB_LIB rp2040_usb_host_hid BAREMETAL_ONLY)

# --- UART-Bootloaded App Slot Binaries (slot A linked at 0x10010000 -> output/*App.bin) ---
if(DEMO_BACKEND STREQUAL "baremetal")
  add_rp2040_bootloaded_app(Blink      SOURCES blink/Main.cpp)
  add_rp2040_bootloaded_app(Pwm        SOURCES pwm/Main.cpp)
  add_rp2040_bootloaded_app(AsyncBlink SOURCES async_blink/Main.cpp)
  add_rp2040_bootloaded_app(UsbSerial  SOURCES usb_serial/BareMetalMain.cpp USB_STDIO)
  add_rp2040_bootloaded_app(Uart       SOURCES uart/BareMetalMain.cpp       USB_STDIO)
  add_rp2040_bootloaded_app(Irq        SOURCES irq/BareMetalMain.cpp        USB_STDIO)
  add_rp2040_bootloaded_app(Adc        SOURCES adc/BareMetalMain.cpp        USB_STDIO)
  add_rp2040_bootloaded_app(Watchdog   SOURCES watchdog/BareMetalMain.cpp   USB_STDIO)
  add_rp2040_bootloaded_app(Rtc        SOURCES rtc/BareMetalMain.cpp        USB_STDIO)
  add_rp2040_bootloaded_app(Multicore  SOURCES multicore/BareMetalMain.cpp  USB_STDIO)
  add_rp2040_bootloaded_app(I2cBusScan SOURCES i2c_bus_scan/BareMetalMain.cpp USB_STDIO)
  add_rp2040_bootloaded_app(AsyncConsole SOURCES async_console/Main.cpp     USB_STDIO)
  add_rp2040_bootloaded_app(AsyncMulticore SOURCES async_multicore/Main.cpp USB_STDIO)
  add_rp2040_bootloaded_app(Shell      SOURCES shell/Main.cpp               USB_STDIO FAULT_REPORT)
  add_rp2040_bootloaded_app(Sensors    SOURCES sensors/Main.cpp             USB_STDIO)
  add_rp2040_bootloaded_app(UsbHid     SOURCES usb_hid/Main.cpp             USB_LIB rp2040_usb_cdc_hid)
  add_rp2040_bootloaded_app(UsbMscMidi SOURCES usb_msc_midi/Main.cpp        USB_LIB rp2040_usb_cdc_msc_midi)
  add_rp2040_bootloaded_app(UsbHostHid SOURCES usb_host_hid/Main.cpp        USB_LIB rp2040_usb_host_hid)
  # Installs signed .rpimg files sent over USB (scripts/flash); needs the key the bootloader trusts.
  if(CONSULATE_BOOT_PUBLIC_KEY)
    consulate_boot_public_key_header("${CONSULATE_BOOT_PUBLIC_KEY}" "${CMAKE_CURRENT_BINARY_DIR}/ota")
    add_rp2040_bootloaded_app(Ota      SOURCES ota/Main.cpp                 USB_STDIO)
    target_include_directories(OtaAppObjects PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/ota")
  endif()
endif()

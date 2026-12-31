# Standalone bare-metal RP2040 backend (zero pico-sdk, zero newlib, -nostdlib).
# Included by demo/CMakeLists.txt when DEMO_BACKEND=baremetal.

find_package(Python3 REQUIRED COMPONENTS Interpreter)
include(FetchContent)

set(BOOT_DIR "${CONSULATE_ROOT}/libs/rp2040/boot")
set(RUNTIME_DIR "${CONSULATE_ROOT}/libs/rp2040/runtime")
set(USB_DIR "${CONSULATE_ROOT}/libs/rp2040/usb")
set(SCRIPTS_DIR "${CONSULATE_ROOT}/scripts")

# Image signing (docs/slot-table.md, "Signed images"). The bootloader checks signed images against CONSULATE_BOOT_PUBLIC_KEY;
# every application's .rpimg is signed with CONSULATE_SIGNING_KEY. The defaults are the development key pair, which is
# INSECURE on purpose (its private half is in the repository): make your own with scripts/rpimg keygen for anything
# real. Set a variable to the empty string to leave signing out (the bootloader without a key, the images unsigned).
set(CONSULATE_SIGNING_KEY "${CONSULATE_ROOT}/scripts/keys/dev.key" CACHE FILEPATH
    "Ed25519 private key (see scripts/rpimg keygen) that signs the application .rpimg files; empty: unsigned")
set(CONSULATE_APP_VERSION "0" CACHE STRING
    "Version of the application .rpimg files, a whole number: a board refuses updates below the highest it has confirmed")
if(NOT CONSULATE_APP_VERSION MATCHES "^(0|[1-9][0-9]*)$" OR CONSULATE_APP_VERSION GREATER 4294967295)
  message(FATAL_ERROR "CONSULATE_APP_VERSION='${CONSULATE_APP_VERSION}' is not a whole number from 0 to 4294967295")
endif()
set(CONSULATE_BOOT_PUBLIC_KEY "${CONSULATE_ROOT}/libs/rp2040/boot/keys/dev.pub" CACHE FILEPATH
    "Ed25519 public key built into the bootloader; empty: the bootloader does not check signatures")
option(CONSULATE_BOOT_REQUIRE_SIGNED "The bootloader refuses to install anything that is not signed with its key" OFF)

# Writes <dir>/BootPublicKey.hpp (kBootPublicKey, 32 bytes) from a key file: `#` comments and one line of 64 hex digits.
function(consulate_boot_public_key_header KEY_FILE OUT_DIR)
  file(STRINGS "${KEY_FILE}" KEY_LINES REGEX "^[0-9a-fA-F]+[\r]?$")
  list(LENGTH KEY_LINES KEY_LINE_COUNT)
  if(NOT KEY_LINE_COUNT EQUAL 1)
    message(FATAL_ERROR "${KEY_FILE}: expected one line of 64 hex digits")
  endif()
  list(GET KEY_LINES 0 KEY_HEX)
  string(REGEX REPLACE "[\r]" "" KEY_HEX "${KEY_HEX}")
  string(LENGTH "${KEY_HEX}" KEY_HEX_LENGTH)
  if(NOT KEY_HEX_LENGTH EQUAL 64)
    message(FATAL_ERROR "${KEY_FILE}: expected one line of 64 hex digits")
  endif()
  string(REGEX REPLACE "(..)" "0x\\1, " KEY_BYTES "${KEY_HEX}")
  file(WRITE "${OUT_DIR}/BootPublicKey.hpp.tmp"
       "// Generated from ${KEY_FILE}; do not edit.\n#include <array>\n#include <cstdint>\n"
       "inline constexpr auto kBootPublicKey = std::array<std::uint8_t, 32>{${KEY_BYTES}};\n")
  configure_file("${OUT_DIR}/BootPublicKey.hpp.tmp" "${OUT_DIR}/BootPublicKey.hpp" COPYONLY)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${KEY_FILE}")
endfunction()
set(UF2_OUTPUT_DIR "${CONSULATE_ROOT}/output")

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
  DEPENDS "${BOOT2_BIN}" "${SCRIPTS_DIR}/internal/pad_boot2"
  COMMAND "${Python3_EXECUTABLE}" "${SCRIPTS_DIR}/internal/pad_boot2" "${BOOT2_BIN}" "${BOOT2_PADDED_S}"
  VERBATIM
)

# --- 2. Freestanding C++23 RP2040 Runtime (boot2 + vector table + Startup.cpp + stubs) ---
add_library(rp2040_baremetal_runtime OBJECT
  "${BOOT2_PADDED_S}"
  "${BOOT_DIR}/Startup.cpp"
  "${RUNTIME_DIR}/Freestanding.cpp"
)
target_link_libraries(rp2040_baremetal_runtime PRIVATE consulate::rp2040)
target_compile_options(rp2040_baremetal_runtime PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
)
# Prevent GCC from optimizing our freestanding memcpy/memset loops into recursive calls.
set_source_files_properties("${RUNTIME_DIR}/Freestanding.cpp" PROPERTIES
  COMPILE_OPTIONS "-fno-tree-loop-distribute-patterns"
)

# --- 2b. App-Slot Runtime (Startup.cpp + Freestanding.cpp, no boot2 — loaded at 0x10010000) ---
add_library(rp2040_app_runtime OBJECT
  "${BOOT_DIR}/Startup.cpp"
  "${RUNTIME_DIR}/Freestanding.cpp"
)
target_link_libraries(rp2040_app_runtime PRIVATE consulate::rp2040)
target_compile_options(rp2040_app_runtime PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
)
set_source_files_properties("${RUNTIME_DIR}/Freestanding.cpp" PROPERTIES
  COMPILE_OPTIONS "-fno-tree-loop-distribute-patterns"
)

# --- 2c. Opt-in HardFault handler: records the CPU state in SRAM and reboots (see FaultReport.hpp) ---
add_library(rp2040_fault_handler OBJECT "${BOOT_DIR}/FaultHandler.cpp")
target_link_libraries(rp2040_fault_handler PRIVATE consulate::rp2040)
target_compile_options(rp2040_fault_handler PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
)

# --- 3. Modular Standalone Upstream TinyUSB + Pure C++23 RP2040 DCD Libraries ---
# Builds a standalone TinyUSB device static library with selectable USB classes
# (CDC, HID, MSC, MIDI, VENDOR) and descriptor source(s).
function(add_rp2040_usb_device_library LIB_NAME)
  cmake_parse_arguments(USB "CDC;HID;MSC;MIDI;VENDOR" "" "SOURCES;DEFINITIONS" ${ARGN})

  set(USB_SRCS
    "${TINYUSB_SOURCE_DIR}/src/tusb.c"
    "${TINYUSB_SOURCE_DIR}/src/common/tusb_fifo.c"
    "${TINYUSB_SOURCE_DIR}/src/device/usbd.c"
    "${TINYUSB_SOURCE_DIR}/src/device/usbd_control.c"
    "${USB_DIR}/TinyUsbDcd.cpp"
  )

  set(USB_DEFS
    "CFG_TUD_CDC=$<BOOL:${USB_CDC}>"
    "CFG_TUD_HID=$<BOOL:${USB_HID}>"
    "CFG_TUD_MSC=$<BOOL:${USB_MSC}>"
    "CFG_TUD_MIDI=$<BOOL:${USB_MIDI}>"
    "CFG_TUD_VENDOR=$<BOOL:${USB_VENDOR}>"
  )

  if(USB_CDC)
    list(APPEND USB_SRCS
      "${TINYUSB_SOURCE_DIR}/src/class/cdc/cdc_device.c"
      "${USB_DIR}/AsyncUsbSerial.cpp"
    )
  endif()
  if(USB_HID)
    list(APPEND USB_SRCS
      "${TINYUSB_SOURCE_DIR}/src/class/hid/hid_device.c"
      "${USB_DIR}/UsbHid.cpp"
    )
  endif()
  if(USB_MSC)
    list(APPEND USB_SRCS
      "${TINYUSB_SOURCE_DIR}/src/class/msc/msc_device.c"
      "${USB_DIR}/UsbMsc.cpp"
    )
  endif()
  if(USB_MIDI)
    list(APPEND USB_SRCS
      "${TINYUSB_SOURCE_DIR}/src/class/midi/midi_device.c"
    )
  endif()
  if(USB_VENDOR)
    list(APPEND USB_SRCS
      "${TINYUSB_SOURCE_DIR}/src/class/vendor/vendor_device.c"
    )
  endif()

  list(APPEND USB_SRCS ${USB_SOURCES})

  add_library(${LIB_NAME} STATIC ${USB_SRCS})
  target_include_directories(${LIB_NAME} PUBLIC "${USB_DIR}/include")
  target_include_directories(${LIB_NAME} SYSTEM PUBLIC "${TINYUSB_SOURCE_DIR}/src")
  target_link_libraries(${LIB_NAME} PUBLIC consulate::rp2040)
  target_compile_definitions(${LIB_NAME} PUBLIC ${USB_DEFS})
  if(USB_DEFINITIONS)
    target_compile_definitions(${LIB_NAME} PRIVATE ${USB_DEFINITIONS})
  endif()
  target_compile_options(${LIB_NAME} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
  )
endfunction()

# Legacy single-class CDC-ACM library (used by all USB_STDIO demos & apps, except the bootloader's own variant below).
add_rp2040_usb_device_library(rp2040_usb_cdc
  CDC
  SOURCES "${USB_DIR}/UsbCdcDescriptors.cpp"
)

# The same CDC-ACM descriptors with the bootloader's own USB product ID and name (cafe:1011), so a host can tell the
# UART bootloader from an application. Only UartBootloader links it.
add_rp2040_usb_device_library(rp2040_usb_cdc_bootloader
  CDC
  SOURCES "${USB_DIR}/UsbCdcDescriptors.cpp"
  DEFINITIONS CONSULATE_USB_BOOTLOADER=1
)

# Composite CDC-ACM + HID (Keyboard, Mouse, Consumer Control).
add_rp2040_usb_device_library(rp2040_usb_cdc_hid
  CDC HID
  SOURCES "${USB_DIR}/UsbCdcHidDescriptors.cpp"
)

# Composite CDC-ACM + Mass Storage (FAT12 RAM disk) + USB-MIDI 1.0.
add_rp2040_usb_device_library(rp2040_usb_cdc_msc_midi
  CDC MSC MIDI
  SOURCES "${USB_DIR}/UsbCdcMscMidiDescriptors.cpp"
)

# Standalone USB Host + Hub + HID Host library backed by our pure C++23 RP2040 HCD.
add_library(rp2040_usb_host_hid STATIC
  "${TINYUSB_SOURCE_DIR}/src/tusb.c"
  "${TINYUSB_SOURCE_DIR}/src/common/tusb_fifo.c"
  "${TINYUSB_SOURCE_DIR}/src/host/usbh.c"
  "${TINYUSB_SOURCE_DIR}/src/host/hub.c"
  "${TINYUSB_SOURCE_DIR}/src/class/hid/hid_host.c"
  "${USB_DIR}/TinyUsbHcd.cpp"
  "${USB_DIR}/UsbHost.cpp"
)
target_include_directories(rp2040_usb_host_hid PUBLIC "${USB_DIR}/include")
target_include_directories(rp2040_usb_host_hid SYSTEM PUBLIC "${TINYUSB_SOURCE_DIR}/src")
target_link_libraries(rp2040_usb_host_hid PUBLIC consulate::rp2040)
target_compile_definitions(rp2040_usb_host_hid PUBLIC
  "CFG_TUSB_RHPORT0_MODE=(OPT_MODE_HOST|OPT_MODE_FULL_SPEED)"
  "CFG_TUD_CDC=0"
)
target_compile_options(rp2040_usb_host_hid PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
)

# --- 3b. CYW43439 wireless chip of the Pico W: upstream cyw43-driver on our own gSPI bus ---
# The driver and the firmware in it have a licence of their own: free to use with Raspberry Pi's chips (LICENSE.RP in the
# driver), otherwise non-commercial. So they are fetched for the board that needs them and never copied into this
# repository. The version is the one that pico-sdk 2.3.1 uses.
# Override with -DCYW43_DIR=/path/to/cyw43-driver for offline builds.
set(CYW43_DIR "" CACHE PATH "Optional path to a local upstream cyw43-driver checkout")
set(BOARD_LED_LIBS "")  # what a program that uses board::current::OnboardLed links (BOARD_LED below)
if(CONSULATE_BOARD STREQUAL "pico_w")
  if(CYW43_DIR)
    set(CYW43_SOURCE_DIR "${CYW43_DIR}")
  else()
    FetchContent_Declare(
      cyw43_driver
      URL https://github.com/georgerobotics/cyw43-driver/archive/refs/tags/v1.1.1.tar.gz
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(cyw43_driver)
    set(CYW43_SOURCE_DIR "${cyw43_driver_SOURCE_DIR}")
  endif()

  # rp2040_cyw43 is Wi-Fi alone. rp2040_cyw43_bt has Bluetooth too, whose chip firmware takes some 14 KB
  # more flash. A program links one of them.
  foreach(CYW43_LIB rp2040_cyw43 rp2040_cyw43_bt)
    add_library(${CYW43_LIB} STATIC
      "${CYW43_SOURCE_DIR}/src/cyw43_ctrl.c"
      "${CYW43_SOURCE_DIR}/src/cyw43_ll.c"
      "${CONSULATE_ROOT}/libs/cyw43/Cyw43.cpp"
      "${CONSULATE_ROOT}/libs/rp2040/cyw43/Cyw43Port.cpp"
    )
    target_include_directories(${CYW43_LIB} PRIVATE "${CONSULATE_ROOT}/libs/cyw43/config")
    target_include_directories(${CYW43_LIB} SYSTEM PRIVATE
      "${CYW43_SOURCE_DIR}/src" "${CYW43_SOURCE_DIR}" "${CYW43_SOURCE_DIR}/firmware")
    target_link_libraries(${CYW43_LIB} PUBLIC consulate::rp2040)
    target_link_options(${CYW43_LIB} INTERFACE "-Wl,--wrap=cyw43_cb_process_async_event")  # Cyw43.cpp sees them first
    target_compile_definitions(${CYW43_LIB} PRIVATE NDEBUG)  # there is no assert() to link
    target_compile_options(${CYW43_LIB} PRIVATE
      $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
    )
  endforeach()
  target_compile_definitions(rp2040_cyw43_bt PRIVATE CYW43_ENABLE_BLUETOOTH=1)
  set(BOARD_LED_LIBS rp2040_cyw43)

  # TCP/IP (NETWORK below), over whichever of the two the program links: upstream lwIP, BSD
  # licence. Override with -DLWIP_DIR=/path/to/lwip for offline builds.
  include("${CONSULATE_ROOT}/cmake/lwip.cmake")
  consulate_add_lwip(rp2040_net "${CONSULATE_ROOT}/libs/rp2040/net/NetPort.cpp")
  target_link_libraries(rp2040_net PUBLIC consulate::rp2040 PRIVATE gcc)

  # Encrypted connections (TLS below): upstream mbedTLS, Apache licence. Override with -DMBEDTLS_DIR=/path/to/mbedtls.
  include("${CONSULATE_ROOT}/cmake/mbedtls.cmake")
  consulate_add_tls(rp2040_tls rp2040_net "${CONSULATE_ROOT}/libs/rp2040/net/TlsPort.cpp")

  # Connections and GATT over Bluetooth (BLE below): upstream BTstack. Override with -DBTSTACK_DIR=/path/to/btstack.
  include("${CONSULATE_ROOT}/cmake/btstack.cmake")
  consulate_add_btstack(rp2040_ble)
  target_link_libraries(rp2040_ble PUBLIC consulate::rp2040 PRIVATE gcc)
endif()

# Appends to OUT what a program with these of the options NETWORK, BLUETOOTH, BLE and TLS links: the protocols, and one of
# the two libraries of the wireless chip. TLS needs NETWORK.
function(consulate_wireless_libs OUT NETWORK BLUETOOTH BLE TLS)
  set(LIBS ${${OUT}})
  if(TLS)
    list(APPEND LIBS rp2040_tls)
  endif()
  if(NETWORK)
    list(APPEND LIBS rp2040_net)
  endif()
  if(BLE)
    list(APPEND LIBS rp2040_ble)
  endif()
  if(BLUETOOTH OR BLE)
    list(APPEND LIBS rp2040_cyw43_bt)
  elseif(NETWORK)
    list(APPEND LIBS rp2040_cyw43)
  endif()
  set(${OUT} ${LIBS} PARENT_SCOPE)
endfunction()

# --- 2d. Binary info for picotool: the name and version of TARGET (see rp2040/BinaryInfo.hpp) ---
function(consulate_program_info TARGET NAME)
  target_sources(${TARGET} PRIVATE "${BOOT_DIR}/ProgramInfo.cpp")
  target_compile_definitions(${TARGET} PRIVATE
    CONSULATE_PROGRAM_NAME="${NAME}"
    CONSULATE_PROGRAM_VERSION="${PROJECT_VERSION}"
  )
endfunction()

# Defines <BaseName>DemoBareMetal -> output/<BaseName>DemoBareMetal.uf2.
function(add_rp2040_demo BASE_NAME)
  cmake_parse_arguments(DEMO "USB_STDIO;BAREMETAL_ONLY;FAULT_REPORT;BOARD_LED;NETWORK;BLUETOOTH;BLE;TLS" "BAREMETAL;PICOSDK;IMAGE_LIMIT;USB_LIB" "SOURCES;PICO_LIBS" ${ARGN})
  if(DEMO_TLS AND NOT DEMO_NETWORK)
    message(FATAL_ERROR "add_rp2040_demo(${BASE_NAME}): TLS needs NETWORK")
  endif()
  if((DEMO_BLUETOOTH OR DEMO_BLE) AND DEMO_BOARD_LED)
    message(FATAL_ERROR "add_rp2040_demo(${BASE_NAME}): BLUETOOTH and BLE have their own wireless library: no BOARD_LED")
  endif()
  if(DEMO_USB_STDIO AND DEMO_USB_LIB)
    message(FATAL_ERROR "add_rp2040_demo(${BASE_NAME}): USB_STDIO and USB_LIB are mutually exclusive")
  endif()

  set(TARGET_NAME "${BASE_NAME}DemoBareMetal")
  set(DEMO_SRCS ${DEMO_SOURCES})
  if(DEMO_BAREMETAL)
    list(APPEND DEMO_SRCS "${DEMO_BAREMETAL}")
  endif()

  set(FAULT_OBJS "")
  if(DEMO_FAULT_REPORT)
    set(FAULT_OBJS $<TARGET_OBJECTS:rp2040_fault_handler>)
  endif()

  add_executable(${TARGET_NAME}
    ${DEMO_SRCS}
    $<TARGET_OBJECTS:rp2040_baremetal_runtime>
    ${FAULT_OBJS}
  )

  set(EXTRA_LIBS "")
  if(DEMO_USB_STDIO)
    list(APPEND EXTRA_LIBS rp2040_usb_cdc)
  elseif(DEMO_USB_LIB)
    list(APPEND EXTRA_LIBS ${DEMO_USB_LIB})
  endif()
  if(DEMO_BOARD_LED)
    list(APPEND EXTRA_LIBS ${BOARD_LED_LIBS})
  endif()
  consulate_wireless_libs(EXTRA_LIBS "${DEMO_NETWORK}" "${DEMO_BLUETOOTH}" "${DEMO_BLE}" "${DEMO_TLS}")

  consulate_program_info(${TARGET_NAME} ${TARGET_NAME})
  target_link_libraries(${TARGET_NAME} PRIVATE consulate::rp2040 consulate::core ${EXTRA_LIBS} gcc)
  target_compile_options(${TARGET_NAME} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
  )
  set(LIMIT_OPTIONS "")
  if(DEMO_IMAGE_LIMIT)
    set(LIMIT_OPTIONS "-Wl,--defsym=__image_limit=${DEMO_IMAGE_LIMIT}")
  endif()
  target_link_options(${TARGET_NAME} PRIVATE
    "-T${BOOT_DIR}/rp2040.ld"
    ${LIMIT_OPTIONS}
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
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${UF2_OUTPUT_DIR}"
    COMMAND "${Python3_EXECUTABLE}" "${SCRIPTS_DIR}/internal/elf2uf2" "$<TARGET_FILE:${TARGET_NAME}>" "${UF2_FILE}"
    COMMAND "${CMAKE_OBJDUMP}" -h -d "$<TARGET_FILE:${TARGET_NAME}>" > "${DIS_FILE}"
    COMMAND "${CMAKE_SIZE}" "$<TARGET_FILE:${TARGET_NAME}>"
    BYPRODUCTS "${UF2_FILE}" "${DIS_FILE}"
    VERBATIM
  )
endfunction()

# Defines, for one application, from one set of object files:
#   <BaseName>App   -> <build>/bin/<BaseName>App.bin   linked for slot A (0x10010000)
#   <BaseName>AppB  -> <build>/bin/<BaseName>AppB.bin  linked for slot B (0x10108000)
#   output/<BaseName>App.rpimg  the relocatable image (scripts/rpimg build): slot A's build plus the list of address
#                               words that differ in slot B's build, so one file installs into either slot.
# Only the .rpimg goes to output/. The two .bin files stay in the build directory; they still work on their own, and
# scripts/flash picks the slot from the image's reset vector.
function(add_rp2040_bootloaded_app BASE_NAME)
  cmake_parse_arguments(APP "USB_STDIO;FAULT_REPORT;BOARD_LED;NETWORK;BLUETOOTH;BLE;TLS" "USB_LIB" "SOURCES" ${ARGN})
  if(APP_TLS AND NOT APP_NETWORK)
    message(FATAL_ERROR "add_rp2040_bootloaded_app(${BASE_NAME}): TLS needs NETWORK")
  endif()
  if((APP_BLUETOOTH OR APP_BLE) AND APP_BOARD_LED)
    message(FATAL_ERROR "add_rp2040_bootloaded_app(${BASE_NAME}): BLUETOOTH and BLE have their own wireless library: no BOARD_LED")
  endif()
  if(APP_USB_STDIO AND APP_USB_LIB)
    message(FATAL_ERROR "add_rp2040_bootloaded_app(${BASE_NAME}): USB_STDIO and USB_LIB are mutually exclusive")
  endif()

  set(EXTRA_LIBS "")
  if(APP_USB_STDIO)
    list(APPEND EXTRA_LIBS rp2040_usb_cdc)
  elseif(APP_USB_LIB)
    list(APPEND EXTRA_LIBS ${APP_USB_LIB})
  endif()
  if(APP_BOARD_LED)
    list(APPEND EXTRA_LIBS ${BOARD_LED_LIBS})
  endif()
  consulate_wireless_libs(EXTRA_LIBS "${APP_NETWORK}" "${APP_BLUETOOTH}" "${APP_BLE}" "${APP_TLS}")

  set(OBJ_TARGET "${BASE_NAME}AppObjects")
  add_library(${OBJ_TARGET} OBJECT ${APP_SOURCES})
  consulate_program_info(${OBJ_TARGET} ${BASE_NAME}App)
  target_link_libraries(${OBJ_TARGET} PRIVATE consulate::rp2040 consulate::core ${EXTRA_LIBS})
  target_compile_options(${OBJ_TARGET} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
  )

  set(FAULT_OBJS "")
  if(APP_FAULT_REPORT)
    set(FAULT_OBJS $<TARGET_OBJECTS:rp2040_fault_handler>)
  endif()

  foreach(SLOT A B)
    if(SLOT STREQUAL "B")
      set(TARGET_NAME "${BASE_NAME}AppB")
      set(SLOT_LINK_OPTIONS "-Wl,--defsym=__slot_origin=0x10108000" "-Wl,--defsym=__slot_length=992K")
    else()
      set(TARGET_NAME "${BASE_NAME}App")
      set(SLOT_LINK_OPTIONS "")
    endif()

    add_executable(${TARGET_NAME}
      $<TARGET_OBJECTS:${OBJ_TARGET}>
      $<TARGET_OBJECTS:rp2040_app_runtime>
      ${FAULT_OBJS}
    )
    target_link_libraries(${TARGET_NAME} PRIVATE consulate::rp2040 consulate::core ${EXTRA_LIBS} gcc)
    target_link_options(${TARGET_NAME} PRIVATE
      "-T${BOOT_DIR}/rp2040_app.ld"
      ${SLOT_LINK_OPTIONS}
      "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}.map"
      "-Wl,--print-memory-usage"
    )
    set_target_properties(${TARGET_NAME} PROPERTIES
      SUFFIX ".elf"
      LINK_DEPENDS "${BOOT_DIR}/rp2040_app.ld"
      LINKER_LANGUAGE CXX
    )

    set(BIN_FILE "${CMAKE_BINARY_DIR}/bin/${TARGET_NAME}.bin")
    add_custom_command(
      TARGET ${TARGET_NAME} POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/bin"
      COMMAND "${CMAKE_OBJCOPY}" -Obinary "$<TARGET_FILE:${TARGET_NAME}>" "${BIN_FILE}"
      COMMAND "${CMAKE_SIZE}" "$<TARGET_FILE:${TARGET_NAME}>"
      BYPRODUCTS "${BIN_FILE}"
      VERBATIM
    )
  endforeach()

  # The relocatable image: needs both builds, and stops the build if they differ by more than the slot distance.
  set(RPIMG_FILE "${UF2_OUTPUT_DIR}/${BASE_NAME}App.rpimg")
  set(SIGN_ARGS --version "${CONSULATE_APP_VERSION}")
  set(SIGN_DEPS "")
  if(CONSULATE_SIGNING_KEY)
    list(APPEND SIGN_ARGS --key "${CONSULATE_SIGNING_KEY}")
    set(SIGN_DEPS "${CONSULATE_SIGNING_KEY}" "${SCRIPTS_DIR}/internal/ed25519.py")
  endif()
  add_custom_command(
    OUTPUT "${RPIMG_FILE}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${UF2_OUTPUT_DIR}"
    COMMAND "${Python3_EXECUTABLE}" "${SCRIPTS_DIR}/rpimg" build
            "$<TARGET_FILE:${BASE_NAME}App>" "$<TARGET_FILE:${BASE_NAME}AppB>" -o "${RPIMG_FILE}" ${SIGN_ARGS}
    DEPENDS ${BASE_NAME}App ${BASE_NAME}AppB "${SCRIPTS_DIR}/rpimg" "${SCRIPTS_DIR}/internal/rpimg.py"
            ${SIGN_DEPS}
    COMMENT "Relocatable image ${BASE_NAME}App.rpimg"
    VERBATIM
  )
  add_custom_target(${BASE_NAME}AppImage ALL DEPENDS "${RPIMG_FILE}")
endfunction()

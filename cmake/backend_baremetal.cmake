# Standalone bare-metal RP2040 backend (zero pico-sdk, zero newlib, -nostdlib).
# Included by demo/CMakeLists.txt when DEMO_BACKEND=baremetal.

find_package(Python3 REQUIRED COMPONENTS Interpreter)
include(FetchContent)

set(BOOT_DIR "${CONSULATE_ROOT}/libs/rp2040/boot")
set(RUNTIME_DIR "${CONSULATE_ROOT}/libs/rp2040/runtime")
set(USB_DIR "${CONSULATE_ROOT}/libs/rp2040/usb")
set(SCRIPTS_DIR "${CONSULATE_ROOT}/scripts")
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

# --- 3. Standalone Upstream TinyUSB + Pure C++23 RP2040 DCD + UsbSerial (CDC-ACM) ---
add_library(rp2040_usb_cdc STATIC
  "${TINYUSB_SOURCE_DIR}/src/tusb.c"
  "${TINYUSB_SOURCE_DIR}/src/common/tusb_fifo.c"
  "${TINYUSB_SOURCE_DIR}/src/device/usbd.c"
  "${TINYUSB_SOURCE_DIR}/src/device/usbd_control.c"
  "${TINYUSB_SOURCE_DIR}/src/class/cdc/cdc_device.c"
  "${USB_DIR}/TinyUsbDcd.cpp"
  "${USB_DIR}/AsyncUsbSerial.cpp"
  "${USB_DIR}/UsbCdcDescriptors.cpp"
)
target_include_directories(rp2040_usb_cdc PUBLIC "${USB_DIR}/include")
target_include_directories(rp2040_usb_cdc SYSTEM PUBLIC "${TINYUSB_SOURCE_DIR}/src")
target_link_libraries(rp2040_usb_cdc PUBLIC consulate::rp2040)
target_compile_options(rp2040_usb_cdc PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
)

# Defines <BaseName>DemoBareMetal -> output/<BaseName>DemoBareMetal.uf2.
function(add_rp2040_demo BASE_NAME)
  cmake_parse_arguments(DEMO "USB_STDIO;BAREMETAL_ONLY;FAULT_REPORT" "BAREMETAL;PICOSDK;IMAGE_LIMIT" "SOURCES;PICO_LIBS" ${ARGN})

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
  endif()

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
#   <BaseName>App   -> output/<BaseName>App.bin   linked for slot A (0x10010000)
#   <BaseName>AppB  -> output/<BaseName>AppB.bin  linked for slot B (0x10108000)
#   output/<BaseName>App.rpimg  the relocatable image (scripts/internal/mkimage): slot A's build plus the list of address
#                               words that differ in slot B's build, so one file installs into either slot.
# The two .bin files still work on their own; flash-uart picks the slot from the image's reset vector.
function(add_rp2040_bootloaded_app BASE_NAME)
  cmake_parse_arguments(APP "USB_STDIO;FAULT_REPORT" "" "SOURCES" ${ARGN})

  set(OBJ_TARGET "${BASE_NAME}AppObjects")
  add_library(${OBJ_TARGET} OBJECT ${APP_SOURCES})
  target_link_libraries(${OBJ_TARGET} PRIVATE consulate::rp2040 consulate::core)
  if(APP_USB_STDIO)
    target_link_libraries(${OBJ_TARGET} PRIVATE rp2040_usb_cdc)
  endif()
  target_compile_options(${OBJ_TARGET} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>
  )

  set(FAULT_OBJS "")
  if(APP_FAULT_REPORT)
    set(FAULT_OBJS $<TARGET_OBJECTS:rp2040_fault_handler>)
  endif()

  set(EXTRA_LIBS "")
  if(APP_USB_STDIO)
    list(APPEND EXTRA_LIBS rp2040_usb_cdc)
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

    set(BIN_FILE "${UF2_OUTPUT_DIR}/${TARGET_NAME}.bin")
    add_custom_command(
      TARGET ${TARGET_NAME} POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${UF2_OUTPUT_DIR}"
      COMMAND "${CMAKE_OBJCOPY}" -Obinary "$<TARGET_FILE:${TARGET_NAME}>" "${BIN_FILE}"
      COMMAND "${CMAKE_SIZE}" "$<TARGET_FILE:${TARGET_NAME}>"
      BYPRODUCTS "${BIN_FILE}"
      VERBATIM
    )
  endforeach()

  # The relocatable image: needs both builds, and stops the build if they differ by more than the slot distance.
  set(RPIMG_FILE "${UF2_OUTPUT_DIR}/${BASE_NAME}App.rpimg")
  add_custom_command(
    OUTPUT "${RPIMG_FILE}"
    COMMAND "${Python3_EXECUTABLE}" "${SCRIPTS_DIR}/internal/mkimage"
            "$<TARGET_FILE:${BASE_NAME}App>" "$<TARGET_FILE:${BASE_NAME}AppB>" -o "${RPIMG_FILE}"
    DEPENDS ${BASE_NAME}App ${BASE_NAME}AppB "${SCRIPTS_DIR}/internal/mkimage" "${SCRIPTS_DIR}/internal/rpimg.py"
    COMMENT "Relocatable image ${BASE_NAME}App.rpimg"
    VERBATIM
  )
  add_custom_target(${BASE_NAME}AppImage ALL DEPENDS "${RPIMG_FILE}")
endfunction()

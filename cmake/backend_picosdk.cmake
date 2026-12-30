# Official pico-sdk RP2040 backend (Option A comparison targets).
# Included by demo/CMakeLists.txt when DEMO_BACKEND=pico-sdk.

pico_sdk_init()

set(UF2_OUTPUT_DIR "${CONSULATE_ROOT}/output")

# Defines <BaseName>DemoPicoSdk -> output/<BaseName>DemoPicoSdk.uf2.
function(add_rp2040_demo BASE_NAME)
  cmake_parse_arguments(DEMO "USB_STDIO;BAREMETAL_ONLY;FAULT_REPORT;BOARD_LED" "BAREMETAL;PICOSDK;IMAGE_LIMIT;USB_LIB" "SOURCES;PICO_LIBS" ${ARGN})
  if(DEMO_BAREMETAL_ONLY)
    return()
  endif()

  set(TARGET_NAME "${BASE_NAME}DemoPicoSdk")
  set(DEMO_SRCS ${DEMO_SOURCES})
  if(DEMO_PICOSDK)
    list(APPEND DEMO_SRCS "${DEMO_PICOSDK}")
  endif()

  add_executable(${TARGET_NAME} ${DEMO_SRCS})
  pico_set_program_version(${TARGET_NAME} "${PROJECT_VERSION}")

  if(DEMO_USB_STDIO)
    target_link_libraries(${TARGET_NAME} PRIVATE consulate::rp2040 consulate::core pico_stdlib)
    pico_enable_stdio_usb(${TARGET_NAME} 1)
    pico_enable_stdio_uart(${TARGET_NAME} 0)
  else()
    target_link_libraries(${TARGET_NAME} PRIVATE consulate::rp2040 consulate::core pico_runtime)
  endif()

  if(DEMO_PICO_LIBS)
    target_link_libraries(${TARGET_NAME} PRIVATE ${DEMO_PICO_LIBS})
  endif()

  target_compile_options(${TARGET_NAME} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>
  )

  # Emit .uf2, .bin, .hex, .dis alongside the ELF, then copy .uf2 to playground/output/.
  pico_add_extra_outputs(${TARGET_NAME})
  add_custom_command(
    TARGET ${TARGET_NAME} POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${UF2_OUTPUT_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
      "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}.uf2"
      "${UF2_OUTPUT_DIR}/${TARGET_NAME}.uf2"
    VERBATIM
  )
endfunction()

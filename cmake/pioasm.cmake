# Assembles .pio files into C++ headers with scripts/pioasm (no pico-sdk and no host compiler needed).
#
#   consulate_pio_header(<target> <file.pio>)
#
# <target> can then #include "<name>.pio.hpp" (programs in namespace pio_programs).

find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(CONSULATE_PIOASM "${CMAKE_CURRENT_LIST_DIR}/../scripts/pioasm")

function(consulate_pio_header TARGET PIO_FILE)
  get_filename_component(PIO_PATH "${PIO_FILE}" ABSOLUTE)
  get_filename_component(PIO_NAME "${PIO_FILE}" NAME)
  set(OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/pio")
  set(HEADER "${OUT_DIR}/${PIO_NAME}.hpp")
  string(MAKE_C_IDENTIFIER "pio_header_${PIO_NAME}" GEN_TARGET)

  # One generator per .pio file, however many targets include it.
  if(NOT TARGET ${GEN_TARGET})
    add_custom_command(
      OUTPUT "${HEADER}"
      COMMAND "${Python3_EXECUTABLE}" "${CONSULATE_PIOASM}" "${PIO_PATH}" -o "${HEADER}"
      DEPENDS "${PIO_PATH}" "${CONSULATE_PIOASM}" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../scripts/internal/pioasm.py"
      COMMENT "Assembling ${PIO_NAME}"
      VERBATIM
    )
    add_custom_target(${GEN_TARGET} DEPENDS "${HEADER}")
  endif()
  add_dependencies(${TARGET} ${GEN_TARGET})
  target_include_directories(${TARGET} PRIVATE "${OUT_DIR}")
endfunction()

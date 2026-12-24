execute_process(
  COMMAND "${COMPILER}"
    -std=c++23
    -fsyntax-only
    "-D${DEFINE}"
    "-I${INCLUDE_MMIO}"
    "-I${INCLUDE_RP2040}"
    "-I${INCLUDE_CORE}"
    "-I${INCLUDE_DRIVERS}"
    "${SOURCE}"
  RESULT_VARIABLE rc
  OUTPUT_VARIABLE out
  ERROR_VARIABLE err
)

set(combined "${out}\n${err}")

if(rc EQUAL 0)
  message(FATAL_ERROR "Expected compilation to fail for -D${DEFINE}, but it succeeded.")
endif()

if(NOT combined MATCHES "${EXPECTED_REGEX}")
  message(FATAL_ERROR
    "Compilation failed for -D${DEFINE}, but output did not match /${EXPECTED_REGEX}/.\n"
    "Compiler output:\n${combined}"
  )
endif()

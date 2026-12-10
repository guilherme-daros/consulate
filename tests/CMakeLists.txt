include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
  FIND_PACKAGE_ARGS NAMES GTest
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

add_executable(consulate-mmio-tests mmio/TestMmio.cpp)
target_link_libraries(consulate-mmio-tests PRIVATE consulate::mmio gtest_main)
target_compile_options(consulate-mmio-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-mmio-tests)

add_executable(consulate-util-tests
  util/TestRingBuffer.cpp
  util/TestAsync.cpp
)
target_link_libraries(consulate-util-tests PRIVATE consulate::util gtest_main)
target_compile_options(consulate-util-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-util-tests)

add_executable(consulate-drivers-tests drivers/TestLed.cpp)
target_link_libraries(consulate-drivers-tests PRIVATE consulate::drivers gtest_main)
target_compile_options(consulate-drivers-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-drivers-tests)

add_executable(consulate-rp2040-tests
  rp2040/TestUart.cpp
  rp2040/TestGpio.cpp
  rp2040/TestTimer.cpp
  rp2040/TestPwm.cpp
  rp2040/TestAdc.cpp
  rp2040/TestNvic.cpp
  rp2040/TestResets.cpp
  rp2040/TestClocks.cpp
  rp2040/TestSvdAndPeripherals.cpp
  rp2040/TestUsbDevice.cpp
  rp2040/TestUartBootloader.cpp
  rp2040/TestWatchdogAndRtc.cpp
)
target_include_directories(consulate-rp2040-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(consulate-rp2040-tests PRIVATE consulate::rp2040 gtest_main)
target_compile_options(consulate-rp2040-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-rp2040-tests)

# --- Compile-fail tests verifying requires constraints and static_asserts ---
function(add_compile_fail_test NAME DEFINE EXPECTED_REGEX)
  add_test(
    NAME "compile_fail.${NAME}"
    COMMAND ${CMAKE_COMMAND}
      "-DCOMPILER=${CMAKE_CXX_COMPILER}"
      "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/mmio/TestCompileFail.cpp"
      "-DINCLUDE_MMIO=${CMAKE_SOURCE_DIR}/libs/mmio/include"
      "-DINCLUDE_RP2040=${CMAKE_SOURCE_DIR}/libs/rp2040/include"
      "-DDEFINE=${DEFINE}"
      "-DEXPECTED_REGEX=${EXPECTED_REGEX}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ExpectCompileFail.cmake"
  )
endfunction()

add_compile_fail_test(WriteRo           TEST_FAIL_WRITE_RO           "constraints not satisfied|constraint")
add_compile_fail_test(ReadW1c           TEST_FAIL_READ_W1C           "constraints not satisfied|constraint")
add_compile_fail_test(ModifyW1c         TEST_FAIL_MODIFY_W1C         "constraints not satisfied|constraint")
add_compile_fail_test(ModifyFifo        TEST_FAIL_MODIFY_FIFO        "constraints not satisfied|constraint")
add_compile_fail_test(CrossRegister     TEST_FAIL_CROSS_REGISTER     "Attempted to modify a field belonging to a different register")
add_compile_fail_test(OverlappingFields TEST_FAIL_OVERLAPPING_FIELDS "Duplicate or overlapping bitfields in modify")
add_compile_fail_test(SetMultiBit       TEST_FAIL_SET_MULTIBIT       "set\\(\\) only accepts 1-bit FlagFields")

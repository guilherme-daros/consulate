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
target_include_directories(consulate-mmio-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(consulate-mmio-tests PRIVATE consulate::mmio gtest_main)
target_compile_options(consulate-mmio-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-mmio-tests)

add_executable(consulate-core-tests
  core/TestRingBuffer.cpp
  core/TestAsync.cpp
  core/TestTimerQueue.cpp
  core/TestChannel.cpp
  core/TestByteStream.cpp
  core/TestFormat.cpp
  core/TestDefaultSink.cpp
  core/TestCommands.cpp
  core/TestTokenizer.cpp
  core/TestEnv.cpp
  core/TestHistory.cpp
  core/TestLineEditor.cpp
  core/TestShell.cpp
  core/TestShellSection.cpp
  core/TestMemoryDump.cpp
  core/TestShellSectionOther.cpp
  core/TestPeriodic.cpp
  core/TestEdgeDetector.cpp
)
# core gets its CPU port from the chip library; on its own it uses the host one.
target_include_directories(consulate-core-tests PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/support/host_port")
target_link_libraries(consulate-core-tests PRIVATE consulate::core gtest_main)
target_compile_options(consulate-core-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-core-tests)

add_executable(consulate-drivers-tests
  drivers/TestLed.cpp
  drivers/TestSensorsAndDisplays.cpp
)
target_link_libraries(consulate-drivers-tests PRIVATE consulate::drivers gtest_main)
target_compile_options(consulate-drivers-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-drivers-tests)

add_executable(consulate-rp2040-tests
  rp2040/TestUart.cpp
  rp2040/TestGpio.cpp
  rp2040/TestGpioEvents.cpp
  rp2040/TestFifoDoorbell.cpp
  rp2040/TestCoreLockout.cpp
  rp2040/TestCoreRunner.cpp
  rp2040/TestTimer.cpp
  rp2040/TestPwm.cpp
  rp2040/TestAdc.cpp
  rp2040/TestDmaAdc.cpp
  rp2040/TestPio.cpp
  rp2040/TestI2s.cpp
  rp2040/TestGspi.cpp
  rp2040/TestPinWait.cpp
  rp2040/TestPicoW.cpp
  rp2040/TestNvic.cpp
  rp2040/TestResets.cpp
  rp2040/TestClocks.cpp
  rp2040/TestClockOutput.cpp
  rp2040/TestXipCache.cpp
  rp2040/TestFlashDma.cpp
  rp2040/TestDividerInterp.cpp
  rp2040/TestSvdAndPeripherals.cpp
  rp2040/TestUsbDevice.cpp
  rp2040/TestUsbHost.cpp
  rp2040/TestBinaryInfo.cpp
  rp2040/TestPinClaims.cpp
  rp2040/TestPinPlan.cpp
  rp2040/TestUsbClasses.cpp
  rp2040/TestUartBootloader.cpp
  rp2040/TestOtaUpdate.cpp
  rp2040/TestOtaFetcher.cpp
  rp2040/TestOtaReceiver.cpp
  rp2040/TestSavedNetwork.cpp
  rp2040/TestSavedRecord.cpp
  rp2040/TestSigning.cpp
  rp2040/TestSlotTable.cpp
  rp2040/TestWatchdogAndRtc.cpp
  rp2040/TestSystem.cpp
  rp2040/TestFaultReport.cpp
  rp2040/TestMulticore.cpp
  rp2040/TestBusSlave.cpp
)
target_include_directories(consulate-rp2040-tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(consulate-rp2040-tests PRIVATE consulate::rp2040 gtest_main)
target_compile_options(consulate-rp2040-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-rp2040-tests)

# The parts of the radio libraries that need no stack underneath.
add_executable(consulate-radio-tests
  wifi/TestWifiScan.cpp
  wifi/TestWifiStation.cpp
  wifi/TestRsn.cpp
  ble/TestBleAdvertiser.cpp
  cyw43/TestBtBus.cpp
  cyw43/TestCyw43.cpp
)
target_link_libraries(consulate-radio-tests PRIVATE consulate::cyw43 gtest_main)
target_compile_options(consulate-radio-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-radio-tests)

# The real lwIP with the firmware's configuration, over a radio that the test plays.
enable_language(C)
include("${PROJECT_SOURCE_DIR}/cmake/lwip.cmake")
consulate_add_lwip(consulate-net-host)
add_executable(consulate-net-tests net/TestNet.cpp net/TestHttpGet.cpp)
target_link_libraries(consulate-net-tests PRIVATE consulate-net-host consulate::rp2040 gtest_main)
target_compile_options(consulate-net-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-net-tests)
add_executable(consulate-net-access-point-tests net/TestAccessPoint.cpp)
target_link_libraries(consulate-net-access-point-tests PRIVATE consulate-net-host gtest_main)
target_compile_options(consulate-net-access-point-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-net-access-point-tests)

# The real mbedTLS with the firmware's configuration. The server of the tests has one of its own, hidden in a shared
# library, because mbedTLS has global variables.
include("${PROJECT_SOURCE_DIR}/cmake/mbedtls.cmake")
consulate_add_tls(consulate-tls-host consulate-net-host)
get_target_property(TLS_INCLUDES consulate-tls-host INCLUDE_DIRECTORIES)
get_target_property(TLS_DEFINITIONS consulate-tls-host COMPILE_DEFINITIONS)
add_library(consulate-tls-test-server SHARED net/TlsTestServer.cpp)
consulate_add_mbedtls(consulate-tls-test-server)
target_compile_definitions(consulate-tls-test-server PRIVATE CONSULATE_TLS_TEST_SERVER=1)
set_target_properties(consulate-tls-test-server PROPERTIES C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden)
add_executable(consulate-tls-tests net/TestTls.cpp)
target_include_directories(consulate-tls-tests SYSTEM PRIVATE ${TLS_INCLUDES})
target_compile_definitions(consulate-tls-tests PRIVATE ${TLS_DEFINITIONS})
target_link_libraries(consulate-tls-tests PRIVATE consulate-tls-host consulate-tls-test-server gtest_main)
target_link_options(consulate-tls-tests PRIVATE "-Wl,--wrap=mbedtls_calloc")
target_compile_options(consulate-tls-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-tls-tests)

# The real BTstack with the firmware's configuration, on a controller that the test plays.
include("${PROJECT_SOURCE_DIR}/cmake/btstack.cmake")
consulate_add_btstack(consulate-ble-host)
add_executable(consulate-ble-tests ble/TestPeripheral.cpp)
target_link_libraries(consulate-ble-tests PRIVATE consulate-ble-host gtest_main)
target_compile_options(consulate-ble-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-ble-tests)
# Programs of their own, as BTstack is set up once.
add_executable(consulate-ble-pairing-tests ble/TestPairing.cpp)
target_link_libraries(consulate-ble-pairing-tests PRIVATE consulate-ble-host gtest_main)
target_compile_options(consulate-ble-pairing-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-ble-pairing-tests)
add_executable(consulate-ble-bonds-tests ble/TestBonds.cpp)
target_link_libraries(consulate-ble-bonds-tests PRIVATE consulate-ble-host gtest_main)
target_compile_options(consulate-ble-bonds-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-ble-bonds-tests)
add_executable(consulate-ble-central-tests ble/TestCentral.cpp)
target_link_libraries(consulate-ble-central-tests PRIVATE consulate-ble-host gtest_main)
target_compile_options(consulate-ble-central-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
gtest_discover_tests(consulate-ble-central-tests)

# --- Compile-fail tests verifying requires constraints and static_asserts ---
function(add_compile_fail_test NAME SOURCE DEFINE EXPECTED_REGEX)
  # A test of a chip-independent library sees that library only.
  if(SOURCE MATCHES "^(mmio|core|drivers)/")
    set(LIBS ${CMAKE_MATCH_1})
  else()
    set(LIBS mmio core drivers wifi net ble cyw43 rp2040)
  endif()
  list(TRANSFORM LIBS REPLACE "(.+)" "-I${PROJECT_SOURCE_DIR}/libs/\\1/include" OUTPUT_VARIABLE INCLUDES)
  list(JOIN INCLUDES "|" INCLUDES)
  add_test(
    NAME "compile_fail.${NAME}"
    COMMAND ${CMAKE_COMMAND}
      "-DCOMPILER=${CMAKE_CXX_COMPILER}"
      "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE}"
      "-DINCLUDES=${INCLUDES}"
      "-DDEFINE=${DEFINE}"
      "-DEXPECTED_REGEX=${EXPECTED_REGEX}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ExpectCompileFail.cmake"
  )
endfunction()

add_compile_fail_test(WriteRo           mmio/TestCompileFail.cpp TEST_FAIL_WRITE_RO           "constraints not satisfied|constraint")
add_compile_fail_test(ReadW1c           mmio/TestCompileFail.cpp TEST_FAIL_READ_W1C           "constraints not satisfied|constraint")
add_compile_fail_test(ModifyW1c         mmio/TestCompileFail.cpp TEST_FAIL_MODIFY_W1C         "constraints not satisfied|constraint")
add_compile_fail_test(ModifyFifo        mmio/TestCompileFail.cpp TEST_FAIL_MODIFY_FIFO        "constraints not satisfied|constraint")
add_compile_fail_test(CrossRegister     mmio/TestCompileFail.cpp TEST_FAIL_CROSS_REGISTER     "Attempted to modify a field belonging to a different register")
add_compile_fail_test(OverlappingFields mmio/TestCompileFail.cpp TEST_FAIL_OVERLAPPING_FIELDS "Duplicate or overlapping bitfields in modify")
add_compile_fail_test(SetMultiBit       mmio/TestCompileFail.cpp TEST_FAIL_SET_MULTIBIT       "set\\(\\) only accepts 1-bit FlagFields")
add_compile_fail_test(WideEnum          mmio/TestCompileFail.cpp TEST_FAIL_WIDE_ENUM          "EnumT is wider than the register")
add_compile_fail_test(WideStorage       mmio/TestCompileFail.cpp TEST_FAIL_WIDE_STORAGE       "wider than the bus")
add_compile_fail_test(IncompleteOps     mmio/TestCompileFail.cpp TEST_FAIL_INCOMPLETE_OPS     "AtomicOps does not provide")

add_compile_fail_test(Rp2040WideStorage rp2040/TestAtomicOpsCompileFail.cpp TEST_FAIL_RP2040_WIDE_STORAGE "wider than the bus")
add_compile_fail_test(SharedPin rp2040/TestPinPlanCompileFail.cpp TEST_FAIL_PIN_SHARED "PinConflictCheck<1u?>")
add_compile_fail_test(PinOutOfRange rp2040/TestPinPlanCompileFail.cpp TEST_FAIL_PIN_OUT_OF_RANGE "pin_number_above_gpio29")
add_compile_fail_test(PwmInputOnChannelA rp2040/TestPinFunctionCompileFail.cpp TEST_FAIL_PWM_INPUT_CHANNEL_A "only measure on channel B")
add_compile_fail_test(ClockOutputPin rp2040/TestPinFunctionCompileFail.cpp TEST_FAIL_CLOCK_OUTPUT_PIN "clock outputs are GPIO 21, 23, 24 and 25")

add_compile_fail_test(FormatUnclosedBrace    core/TestFormatCompileFail.cpp TEST_FAIL_FMT_UNCLOSED_BRACE      "format_error_unclosed_brace")
add_compile_fail_test(FormatStrayBrace       core/TestFormatCompileFail.cpp TEST_FAIL_FMT_STRAY_BRACE         "format_error_stray_closing_brace")
add_compile_fail_test(FormatTooFewArgs       core/TestFormatCompileFail.cpp TEST_FAIL_FMT_TOO_FEW_ARGS        "format_error_too_few_arguments")
add_compile_fail_test(FormatTooManyArgs      core/TestFormatCompileFail.cpp TEST_FAIL_FMT_TOO_MANY_ARGS       "format_error_too_many_arguments")
add_compile_fail_test(FormatIndexOutOfRange  core/TestFormatCompileFail.cpp TEST_FAIL_FMT_INDEX_OUT_OF_RANGE  "format_error_argument_index_out_of_range")
add_compile_fail_test(FormatMixedIndexing    core/TestFormatCompileFail.cpp TEST_FAIL_FMT_MIXED_INDEXING      "format_error_mixed_indexing")
add_compile_fail_test(FormatBadIntSpec       core/TestFormatCompileFail.cpp TEST_FAIL_FMT_BAD_INT_SPEC        "format_error_invalid_type_specifier")
add_compile_fail_test(FormatBadStrSpec       core/TestFormatCompileFail.cpp TEST_FAIL_FMT_BAD_STR_SPEC        "format_error_invalid_type_specifier")
add_compile_fail_test(FormatIntPrecision     core/TestFormatCompileFail.cpp TEST_FAIL_FMT_INT_PRECISION       "format_error_precision_not_allowed")
add_compile_fail_test(FormatStrZeroPad       core/TestFormatCompileFail.cpp TEST_FAIL_FMT_STR_ZERO_PAD        "format_error_zero_pad_not_allowed")
add_compile_fail_test(FormatRuntimeString    core/TestFormatCompileFail.cpp TEST_FAIL_FMT_RUNTIME_STRING      "not a constant expression|consteval")
add_compile_fail_test(FormatCustomReject     core/TestFormatCompileFail.cpp TEST_FAIL_FMT_CUSTOM_REJECT       "format_error_custom_formatter_rejected_spec")
add_compile_fail_test(FormatNoDefaultSink    core/TestFormatCompileFail.cpp TEST_FAIL_FMT_NO_DEFAULT_SINK     "No default sink configured")
add_compile_fail_test(FormatBadDefaultSink   core/TestFormatCompileFail.cpp TEST_FAIL_FMT_BAD_DEFAULT_SINK    "DefaultSink target must provide static")

add_compile_fail_test(CommandsNoDefaultSource      core/TestCommandsCompileFail.cpp TEST_FAIL_CMD_NO_DEFAULT_SOURCE      "No default source configured")
add_compile_fail_test(CommandsBadDefaultSource     core/TestCommandsCompileFail.cpp TEST_FAIL_CMD_BAD_DEFAULT_SOURCE     "DefaultSource target must provide a static read_byte")
add_compile_fail_test(CommandsHandlerNotInvocable  core/TestCommandsCompileFail.cpp TEST_FAIL_CMD_HANDLER_NOT_INVOCABLE  "constraints not satisfied|constraint|no matching|deduction")

add_compile_fail_test(ShellNoDefaultSource        core/TestShellCompileFail.cpp TEST_FAIL_SHELL_NO_DEFAULT_SOURCE       "No default source configured")
add_compile_fail_test(ShellBadDefaultSource       core/TestShellCompileFail.cpp TEST_FAIL_SHELL_BAD_DEFAULT_SOURCE      "DefaultSource target must provide a static read_byte")
add_compile_fail_test(ShellHandlerNotInvocable    core/TestShellCompileFail.cpp TEST_FAIL_SHELL_HANDLER_NOT_INVOCABLE   "constraints not satisfied|constraint|no matching|deduction")
add_compile_fail_test(ShellHandlerWrongSignature  core/TestShellCompileFail.cpp TEST_FAIL_SHELL_HANDLER_WRONG_SIGNATURE "constraints not satisfied|constraint|no matching|deduction")
add_compile_fail_test(ShellHandlerBadReturn       core/TestShellCompileFail.cpp TEST_FAIL_SHELL_HANDLER_BAD_RETURN      "must return void or something convertible to int")
add_compile_fail_test(ShellNotARegistry           core/TestShellCompileFail.cpp TEST_FAIL_SHELL_NOT_A_REGISTRY          "constraints not satisfied|constraint|no matching|deduction")
add_compile_fail_test(ShellTemporaryRegistry      core/TestShellCompileFail.cpp TEST_FAIL_SHELL_TEMPORARY_REGISTRY      "deleted")
add_compile_fail_test(ShellTemporaryRegistryMixed core/TestShellCompileFail.cpp TEST_FAIL_SHELL_TEMPORARY_REGISTRY_MIXED "deleted")
add_compile_fail_test(ShellTemporaryRegistryMake  core/TestShellCompileFail.cpp TEST_FAIL_SHELL_TEMPORARY_REGISTRY_MAKE "deleted")
add_compile_fail_test(ShellBoolHandler            core/TestShellCompileFail.cpp TEST_FAIL_SHELL_BOOL_HANDLER            "not bool")
add_compile_fail_test(ShellConfigNoArgs           core/TestShellCompileFail.cpp TEST_FAIL_SHELL_CONFIG_NO_ARGS          "max_args must allow")
add_compile_fail_test(ShellConfigSmallScratch     core/TestShellCompileFail.cpp TEST_FAIL_SHELL_CONFIG_SMALL_SCRATCH    "scratch_bytes must be at least line_bytes")

# ---- Host scripts: the .rpimg format / inspector, and flash / slot against the real bootloader and OTA engines over a pty ----
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME scripts.rpimg COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_rpimg.py")
  add_test(NAME scripts.signing COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_signing.py")
  add_test(NAME scripts.pioasm COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_pioasm.py")
  add_test(NAME scripts.svd2mmio COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_svd2mmio.py")
  add_test(NAME scripts.ram_sections COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_ram_sections.py")
  add_test(NAME scripts.bad_value_trap COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_bad_value_trap.py")
  add_test(NAME scripts.binary_info COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_binary_info.py" InAnImage)
  # By itself: a skipped test in the same run would hide a failure.
  add_test(NAME scripts.binary_info_reader COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_binary_info.py" Reader)
  add_test(NAME scripts.compile_bench COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_compile_bench.py" ZeroCost)
  add_test(NAME scripts.compile_bench_generator COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_compile_bench.py" Generator)
  # These need the ARM compiler: show them as skipped, not passed, without one.
  set_tests_properties(scripts.bad_value_trap scripts.binary_info scripts.compile_bench PROPERTIES SKIP_REGULAR_EXPRESSION "skipped=")
  add_test(NAME scripts.library_boundaries COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_library_boundaries.py")
  set_tests_properties(scripts.library_boundaries PROPERTIES ENVIRONMENT
                       "CXX=${CMAKE_CXX_COMPILER};SML_INCLUDE_DIR=${SML_SOURCE_DIR}/include")
  add_test(NAME scripts.ui COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_ui.py")
  add_test(NAME scripts.bootproto COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_bootproto.py")
  add_test(NAME scripts.attach_serial COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_attach_serial.py")
  add_test(NAME scripts.flash_uf2 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_flash_uf2.py")
  add_test(NAME scripts.flash_swd COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_flash_swd.py")
  add_test(NAME scripts.debug COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_debug.py")
  add_test(NAME scripts.hwtest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_hwtest.py")
  add_test(NAME scripts.radiotest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_radiotest.py")
  add_test(NAME scripts.monitor COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_monitor.py")
  add_test(NAME scripts.build COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_build.py")
  add_test(NAME scripts.spare_flash COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_spare_flash.py")
  add_test(NAME scripts.sml2uml COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_sml2uml.py")
  if(UNIX)
    add_executable(bootloader-sim tools/bootloader_sim.cpp)
    target_link_libraries(bootloader-sim PRIVATE consulate::rp2040)
    target_compile_options(bootloader-sim PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME scripts.flash_bootloader_e2e COMMAND "${Python3_EXECUTABLE}"
             "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_flash_bootloader_e2e.py")
    set_tests_properties(scripts.flash_bootloader_e2e PROPERTIES ENVIRONMENT "BOOTLOADER_SIM=$<TARGET_FILE:bootloader-sim>")
    add_executable(ota-sim tools/ota_sim.cpp)
    target_link_libraries(ota-sim PRIVATE consulate::rp2040 consulate::net)
    target_compile_options(ota-sim PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME scripts.flash_ota_e2e COMMAND "${Python3_EXECUTABLE}"
             "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_flash_ota_e2e.py")
    add_test(NAME scripts.fetch_ota_e2e COMMAND "${Python3_EXECUTABLE}"
             "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_fetch_ota_e2e.py")
    set_tests_properties(scripts.flash_ota_e2e scripts.fetch_ota_e2e PROPERTIES
                         ENVIRONMENT "OTA_SIM=$<TARGET_FILE:ota-sim>")
  endif()
endif()

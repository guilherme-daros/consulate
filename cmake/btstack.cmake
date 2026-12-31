# Upstream BTstack with our configuration (libs/ble/config/) and ble::Peripheral on top, for the firmware and for
# the host tests. The commit is the one that pico-sdk 2.3.1 uses. BTstack has a licence of its own: non-commercial, and
# Raspberry Pi grants use with the Pico W (see libs/rp2040/README.md). So it is fetched and never copied into here.
set(BTSTACK_DIR "" CACHE PATH "Optional path to a local upstream BTstack checkout")

# consulate_add_btstack(<library> [<source>...])
function(consulate_add_btstack TARGET)
  if(BTSTACK_DIR)
    set(BTSTACK_SOURCE_DIR "${BTSTACK_DIR}")
  else()
    include(FetchContent)
    FetchContent_Declare(
      btstack
      URL https://github.com/bluekitchen/btstack/archive/eb0bb8b5ea6d234ccb940313b47f7a5c3b4e20ec.tar.gz
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE
      SOURCE_SUBDIR none
    )
    FetchContent_MakeAvailable(btstack)
    set(BTSTACK_SOURCE_DIR "${btstack_SOURCE_DIR}")
  endif()

  set(BLE_DIR "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../libs/ble")
  set(SOURCES
    ad_parser ble/gatt_client btstack_crypto btstack_linked_list btstack_memory btstack_memory_pool btstack_run_loop
    btstack_run_loop_base btstack_tlv btstack_util hci hci_cmd hci_dump hci_event hci_event_builder l2cap
    l2cap_signaling ble/att_db ble/att_db_util ble/att_dispatch ble/att_server ble/le_device_db_memory ble/sm)
  list(TRANSFORM SOURCES PREPEND "${BTSTACK_SOURCE_DIR}/src/")
  list(TRANSFORM SOURCES APPEND ".c")
  add_library(${TARGET} STATIC ${SOURCES} "${BTSTACK_SOURCE_DIR}/3rd-party/rijndael/rijndael.c"
              "${BTSTACK_SOURCE_DIR}/3rd-party/micro-ecc/uECC.c" "${BLE_DIR}/Stack.cpp"
              "${BLE_DIR}/Peripheral.cpp" "${BLE_DIR}/Central.cpp" ${ARGN})
  target_include_directories(${TARGET} PRIVATE "${BLE_DIR}" "${BLE_DIR}/config")
  target_link_libraries(${TARGET} PUBLIC consulate::ble)
  target_include_directories(${TARGET} SYSTEM PRIVATE
    "${BTSTACK_SOURCE_DIR}/src" "${BTSTACK_SOURCE_DIR}/3rd-party/rijndael"
    "${BTSTACK_SOURCE_DIR}/3rd-party/micro-ecc")
  target_compile_options(${TARGET} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>)
endfunction()

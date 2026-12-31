# Upstream lwIP with our configuration (libs/net/config/) and net::Net on top, for the firmware and for the host
# tests. The program provides sys_now() and consulate_lwip_rand(). The version is the one that pico-sdk 2.3.1 uses.
set(LWIP_DIR "" CACHE PATH "Optional path to a local upstream lwIP checkout")

# consulate_add_lwip(<library> [<source>...])
function(consulate_add_lwip TARGET)
  if(LWIP_DIR)
    set(LWIP_SOURCE_DIR "${LWIP_DIR}")
  else()
    include(FetchContent)
    FetchContent_Declare(
      lwip
      URL https://github.com/lwip-tcpip/lwip/archive/refs/tags/STABLE-2_2_1_RELEASE.tar.gz
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE
      SOURCE_SUBDIR none  # its own CMakeLists.txt is for its examples
    )
    FetchContent_MakeAvailable(lwip)
    set(LWIP_SOURCE_DIR "${lwip_SOURCE_DIR}")
  endif()

  set(NET_DIR "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../libs/net")
  set(CORE def dns inet_chksum init ip mem memp netif pbuf raw stats sys tcp tcp_in tcp_out timeouts udp
           ipv4/acd ipv4/dhcp ipv4/etharp ipv4/icmp ipv4/ip4 ipv4/ip4_addr ipv4/ip4_frag)
  list(TRANSFORM CORE PREPEND "${LWIP_SOURCE_DIR}/src/core/")
  list(TRANSFORM CORE APPEND ".c")
  add_library(${TARGET} STATIC ${CORE} "${LWIP_SOURCE_DIR}/src/netif/ethernet.c" "${NET_DIR}/Net.cpp" "${NET_DIR}/Sockets.cpp" ${ARGN})
  target_include_directories(${TARGET} PRIVATE "${NET_DIR}/config")
  target_link_libraries(${TARGET} PUBLIC consulate::net)
  target_include_directories(${TARGET} SYSTEM PRIVATE "${LWIP_SOURCE_DIR}/src/include")
  target_compile_options(${TARGET} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror>)
endfunction()

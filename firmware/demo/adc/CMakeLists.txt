add_executable(AdcDemo Main.cpp)

target_link_libraries(AdcDemo PRIVATE
  pico::rp2040
  pico_stdlib
  hardware_resets
)

target_compile_options(AdcDemo PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>)

pico_enable_stdio_usb(AdcDemo 1)
pico_enable_stdio_uart(AdcDemo 0)

pico_add_extra_outputs(AdcDemo)

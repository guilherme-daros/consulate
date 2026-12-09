add_executable(UartDemo Main.cpp)

target_link_libraries(UartDemo PRIVATE
  pico::rp2040
  pico_stdlib
  hardware_clocks
  hardware_resets
  hardware_timer
)

target_compile_options(UartDemo PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>)

# Route stdio (printf / getchar) over USB CDC so only a USB cable is needed.
pico_enable_stdio_usb(UartDemo 1)
pico_enable_stdio_uart(UartDemo 0)

# Emit .uf2, .bin, .hex, .dis alongside UartDemo.elf
pico_add_extra_outputs(UartDemo)

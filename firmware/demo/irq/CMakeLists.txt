add_executable(IrqDemo Main.cpp)

target_link_libraries(IrqDemo PRIVATE
  pico::rp2040
  pico::util
  pico_stdlib
)

target_compile_options(IrqDemo PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>)

pico_enable_stdio_usb(IrqDemo 1)
pico_enable_stdio_uart(IrqDemo 0)

pico_add_extra_outputs(IrqDemo)

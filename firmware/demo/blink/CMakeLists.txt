add_executable(BlinkDemo Main.cpp)

# Only pico_runtime is linked (for crt0, boot2, and clock init) — zero pico_stdlib/stdio/gpio/timer calls.
target_link_libraries(BlinkDemo PRIVATE
  pico::rp2040
  pico_runtime
)

target_compile_options(BlinkDemo PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>)

# Emit .uf2, .bin, .hex, .dis alongside BlinkDemo.elf
pico_add_extra_outputs(BlinkDemo)

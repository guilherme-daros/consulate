add_executable(PwmDemo Main.cpp)

# Zero pico_stdlib/stdio/hardware_pwm — links only pico_runtime for crt0/boot2/clocks.
target_link_libraries(PwmDemo PRIVATE
  pico::rp2040
  pico_runtime
)

target_compile_options(PwmDemo PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>)

pico_add_extra_outputs(PwmDemo)

# pico-sdk's pico_add_uf2_output() writes .uf2 files into each target's ARCHIVE_OUTPUT_DIRECTORY.
# Setting it here (for executable demo targets only) places all demo .uf2 images in playground/output/
# while keeping .elf/.bin/.hex/.dis/.map inside build/pico/demo/.
get_filename_component(PICO_UF2_OUTPUT_DIR "${CMAKE_SOURCE_DIR}/../output" ABSOLUTE)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PICO_UF2_OUTPUT_DIR}")

add_subdirectory(adc)
add_subdirectory(blink)
add_subdirectory(irq)
add_subdirectory(pwm)
add_subdirectory(uart)

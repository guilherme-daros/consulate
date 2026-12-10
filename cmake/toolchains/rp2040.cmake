# Standalone ARM Cortex-M0+ (RP2040) cross-compilation toolchain file (zero pico-sdk).

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

find_program(ARM_GCC arm-none-eabi-gcc REQUIRED)
find_program(ARM_GXX arm-none-eabi-g++ REQUIRED)
find_program(ARM_OBJCOPY arm-none-eabi-objcopy REQUIRED)
find_program(ARM_OBJDUMP arm-none-eabi-objdump REQUIRED)
find_program(ARM_SIZE arm-none-eabi-size REQUIRED)

set(CMAKE_C_COMPILER "${ARM_GCC}")
set(CMAKE_CXX_COMPILER "${ARM_GXX}")
set(CMAKE_ASM_COMPILER "${ARM_GCC}")
set(CMAKE_OBJCOPY "${ARM_OBJCOPY}" CACHE FILEPATH "arm-none-eabi-objcopy")
set(CMAKE_OBJDUMP "${ARM_OBJDUMP}" CACHE FILEPATH "arm-none-eabi-objdump")
set(CMAKE_SIZE "${ARM_SIZE}" CACHE FILEPATH "arm-none-eabi-size")

set(RP2040_COMMON_FLAGS "-mcpu=cortex-m0plus -mthumb -ffunction-sections -fdata-sections")

set(CMAKE_C_FLAGS_INIT "${RP2040_COMMON_FLAGS}")
set(CMAKE_CXX_FLAGS_INIT "${RP2040_COMMON_FLAGS} -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit")
set(CMAKE_ASM_FLAGS_INIT "${RP2040_COMMON_FLAGS}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-mcpu=cortex-m0plus -mthumb -nostdlib -Wl,--gc-sections")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

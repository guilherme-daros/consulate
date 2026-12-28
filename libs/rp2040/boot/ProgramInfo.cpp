#include "rp2040/BinaryInfo.hpp"

// The binary info every bare-metal image has. The build compiles this for each program with its name and version. There
// is no build date, so that the same sources give the same image.

extern "C" const char __flash_image_end[];

namespace info = rp2040::binary_info;

[[gnu::used, gnu::section(".binary_info.keep.program")]]
constexpr auto kProgramInfo =
    info::entries<info::Name<CONSULATE_PROGRAM_NAME>, info::Version<CONSULATE_PROGRAM_VERSION>,
                  info::BinaryEnd<__flash_image_end>>;

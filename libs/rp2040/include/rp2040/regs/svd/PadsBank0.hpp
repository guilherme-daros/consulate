#ifndef CONSULATE_RP2040_REGS_SVD_PADSBANK0_HPP
#define CONSULATE_RP2040_REGS_SVD_PADSBANK0_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: PADS_BANK0

namespace rp2040::regs::svd {

enum class PadsBank0Gpio0Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio1Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio2Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio3Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio4Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio5Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio6Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio7Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio8Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio9Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio10Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio11Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio12Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio13Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio14Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio15Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio16Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio17Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio18Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio19Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio20Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio21Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio22Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio23Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio24Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio25Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio26Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio27Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio28Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0Gpio29Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0SwclkDrive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsBank0SwdDrive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct PadsBank0 {
  struct VoltageSelect : mmio::Register<VoltageSelect, mmio::access::RW, AtomicOps> {
    using VoltageSelectField = mmio::FlagField<VoltageSelect, 0>;
  };
  struct Gpio0 : mmio::Register<Gpio0, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio0, 0>;
    using Schmitt = mmio::FlagField<Gpio0, 1>;
    using Pde = mmio::FlagField<Gpio0, 2>;
    using Pue = mmio::FlagField<Gpio0, 3>;
    using Drive = mmio::EnumField<Gpio0, 4, 2, PadsBank0Gpio0Drive>;
    using Ie = mmio::FlagField<Gpio0, 6>;
    using Od = mmio::FlagField<Gpio0, 7>;
  };
  struct Gpio1 : mmio::Register<Gpio1, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio1, 0>;
    using Schmitt = mmio::FlagField<Gpio1, 1>;
    using Pde = mmio::FlagField<Gpio1, 2>;
    using Pue = mmio::FlagField<Gpio1, 3>;
    using Drive = mmio::EnumField<Gpio1, 4, 2, PadsBank0Gpio1Drive>;
    using Ie = mmio::FlagField<Gpio1, 6>;
    using Od = mmio::FlagField<Gpio1, 7>;
  };
  struct Gpio2 : mmio::Register<Gpio2, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio2, 0>;
    using Schmitt = mmio::FlagField<Gpio2, 1>;
    using Pde = mmio::FlagField<Gpio2, 2>;
    using Pue = mmio::FlagField<Gpio2, 3>;
    using Drive = mmio::EnumField<Gpio2, 4, 2, PadsBank0Gpio2Drive>;
    using Ie = mmio::FlagField<Gpio2, 6>;
    using Od = mmio::FlagField<Gpio2, 7>;
  };
  struct Gpio3 : mmio::Register<Gpio3, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio3, 0>;
    using Schmitt = mmio::FlagField<Gpio3, 1>;
    using Pde = mmio::FlagField<Gpio3, 2>;
    using Pue = mmio::FlagField<Gpio3, 3>;
    using Drive = mmio::EnumField<Gpio3, 4, 2, PadsBank0Gpio3Drive>;
    using Ie = mmio::FlagField<Gpio3, 6>;
    using Od = mmio::FlagField<Gpio3, 7>;
  };
  struct Gpio4 : mmio::Register<Gpio4, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio4, 0>;
    using Schmitt = mmio::FlagField<Gpio4, 1>;
    using Pde = mmio::FlagField<Gpio4, 2>;
    using Pue = mmio::FlagField<Gpio4, 3>;
    using Drive = mmio::EnumField<Gpio4, 4, 2, PadsBank0Gpio4Drive>;
    using Ie = mmio::FlagField<Gpio4, 6>;
    using Od = mmio::FlagField<Gpio4, 7>;
  };
  struct Gpio5 : mmio::Register<Gpio5, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio5, 0>;
    using Schmitt = mmio::FlagField<Gpio5, 1>;
    using Pde = mmio::FlagField<Gpio5, 2>;
    using Pue = mmio::FlagField<Gpio5, 3>;
    using Drive = mmio::EnumField<Gpio5, 4, 2, PadsBank0Gpio5Drive>;
    using Ie = mmio::FlagField<Gpio5, 6>;
    using Od = mmio::FlagField<Gpio5, 7>;
  };
  struct Gpio6 : mmio::Register<Gpio6, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio6, 0>;
    using Schmitt = mmio::FlagField<Gpio6, 1>;
    using Pde = mmio::FlagField<Gpio6, 2>;
    using Pue = mmio::FlagField<Gpio6, 3>;
    using Drive = mmio::EnumField<Gpio6, 4, 2, PadsBank0Gpio6Drive>;
    using Ie = mmio::FlagField<Gpio6, 6>;
    using Od = mmio::FlagField<Gpio6, 7>;
  };
  struct Gpio7 : mmio::Register<Gpio7, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio7, 0>;
    using Schmitt = mmio::FlagField<Gpio7, 1>;
    using Pde = mmio::FlagField<Gpio7, 2>;
    using Pue = mmio::FlagField<Gpio7, 3>;
    using Drive = mmio::EnumField<Gpio7, 4, 2, PadsBank0Gpio7Drive>;
    using Ie = mmio::FlagField<Gpio7, 6>;
    using Od = mmio::FlagField<Gpio7, 7>;
  };
  struct Gpio8 : mmio::Register<Gpio8, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio8, 0>;
    using Schmitt = mmio::FlagField<Gpio8, 1>;
    using Pde = mmio::FlagField<Gpio8, 2>;
    using Pue = mmio::FlagField<Gpio8, 3>;
    using Drive = mmio::EnumField<Gpio8, 4, 2, PadsBank0Gpio8Drive>;
    using Ie = mmio::FlagField<Gpio8, 6>;
    using Od = mmio::FlagField<Gpio8, 7>;
  };
  struct Gpio9 : mmio::Register<Gpio9, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio9, 0>;
    using Schmitt = mmio::FlagField<Gpio9, 1>;
    using Pde = mmio::FlagField<Gpio9, 2>;
    using Pue = mmio::FlagField<Gpio9, 3>;
    using Drive = mmio::EnumField<Gpio9, 4, 2, PadsBank0Gpio9Drive>;
    using Ie = mmio::FlagField<Gpio9, 6>;
    using Od = mmio::FlagField<Gpio9, 7>;
  };
  struct Gpio10 : mmio::Register<Gpio10, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio10, 0>;
    using Schmitt = mmio::FlagField<Gpio10, 1>;
    using Pde = mmio::FlagField<Gpio10, 2>;
    using Pue = mmio::FlagField<Gpio10, 3>;
    using Drive = mmio::EnumField<Gpio10, 4, 2, PadsBank0Gpio10Drive>;
    using Ie = mmio::FlagField<Gpio10, 6>;
    using Od = mmio::FlagField<Gpio10, 7>;
  };
  struct Gpio11 : mmio::Register<Gpio11, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio11, 0>;
    using Schmitt = mmio::FlagField<Gpio11, 1>;
    using Pde = mmio::FlagField<Gpio11, 2>;
    using Pue = mmio::FlagField<Gpio11, 3>;
    using Drive = mmio::EnumField<Gpio11, 4, 2, PadsBank0Gpio11Drive>;
    using Ie = mmio::FlagField<Gpio11, 6>;
    using Od = mmio::FlagField<Gpio11, 7>;
  };
  struct Gpio12 : mmio::Register<Gpio12, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio12, 0>;
    using Schmitt = mmio::FlagField<Gpio12, 1>;
    using Pde = mmio::FlagField<Gpio12, 2>;
    using Pue = mmio::FlagField<Gpio12, 3>;
    using Drive = mmio::EnumField<Gpio12, 4, 2, PadsBank0Gpio12Drive>;
    using Ie = mmio::FlagField<Gpio12, 6>;
    using Od = mmio::FlagField<Gpio12, 7>;
  };
  struct Gpio13 : mmio::Register<Gpio13, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio13, 0>;
    using Schmitt = mmio::FlagField<Gpio13, 1>;
    using Pde = mmio::FlagField<Gpio13, 2>;
    using Pue = mmio::FlagField<Gpio13, 3>;
    using Drive = mmio::EnumField<Gpio13, 4, 2, PadsBank0Gpio13Drive>;
    using Ie = mmio::FlagField<Gpio13, 6>;
    using Od = mmio::FlagField<Gpio13, 7>;
  };
  struct Gpio14 : mmio::Register<Gpio14, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio14, 0>;
    using Schmitt = mmio::FlagField<Gpio14, 1>;
    using Pde = mmio::FlagField<Gpio14, 2>;
    using Pue = mmio::FlagField<Gpio14, 3>;
    using Drive = mmio::EnumField<Gpio14, 4, 2, PadsBank0Gpio14Drive>;
    using Ie = mmio::FlagField<Gpio14, 6>;
    using Od = mmio::FlagField<Gpio14, 7>;
  };
  struct Gpio15 : mmio::Register<Gpio15, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio15, 0>;
    using Schmitt = mmio::FlagField<Gpio15, 1>;
    using Pde = mmio::FlagField<Gpio15, 2>;
    using Pue = mmio::FlagField<Gpio15, 3>;
    using Drive = mmio::EnumField<Gpio15, 4, 2, PadsBank0Gpio15Drive>;
    using Ie = mmio::FlagField<Gpio15, 6>;
    using Od = mmio::FlagField<Gpio15, 7>;
  };
  struct Gpio16 : mmio::Register<Gpio16, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio16, 0>;
    using Schmitt = mmio::FlagField<Gpio16, 1>;
    using Pde = mmio::FlagField<Gpio16, 2>;
    using Pue = mmio::FlagField<Gpio16, 3>;
    using Drive = mmio::EnumField<Gpio16, 4, 2, PadsBank0Gpio16Drive>;
    using Ie = mmio::FlagField<Gpio16, 6>;
    using Od = mmio::FlagField<Gpio16, 7>;
  };
  struct Gpio17 : mmio::Register<Gpio17, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio17, 0>;
    using Schmitt = mmio::FlagField<Gpio17, 1>;
    using Pde = mmio::FlagField<Gpio17, 2>;
    using Pue = mmio::FlagField<Gpio17, 3>;
    using Drive = mmio::EnumField<Gpio17, 4, 2, PadsBank0Gpio17Drive>;
    using Ie = mmio::FlagField<Gpio17, 6>;
    using Od = mmio::FlagField<Gpio17, 7>;
  };
  struct Gpio18 : mmio::Register<Gpio18, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio18, 0>;
    using Schmitt = mmio::FlagField<Gpio18, 1>;
    using Pde = mmio::FlagField<Gpio18, 2>;
    using Pue = mmio::FlagField<Gpio18, 3>;
    using Drive = mmio::EnumField<Gpio18, 4, 2, PadsBank0Gpio18Drive>;
    using Ie = mmio::FlagField<Gpio18, 6>;
    using Od = mmio::FlagField<Gpio18, 7>;
  };
  struct Gpio19 : mmio::Register<Gpio19, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio19, 0>;
    using Schmitt = mmio::FlagField<Gpio19, 1>;
    using Pde = mmio::FlagField<Gpio19, 2>;
    using Pue = mmio::FlagField<Gpio19, 3>;
    using Drive = mmio::EnumField<Gpio19, 4, 2, PadsBank0Gpio19Drive>;
    using Ie = mmio::FlagField<Gpio19, 6>;
    using Od = mmio::FlagField<Gpio19, 7>;
  };
  struct Gpio20 : mmio::Register<Gpio20, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio20, 0>;
    using Schmitt = mmio::FlagField<Gpio20, 1>;
    using Pde = mmio::FlagField<Gpio20, 2>;
    using Pue = mmio::FlagField<Gpio20, 3>;
    using Drive = mmio::EnumField<Gpio20, 4, 2, PadsBank0Gpio20Drive>;
    using Ie = mmio::FlagField<Gpio20, 6>;
    using Od = mmio::FlagField<Gpio20, 7>;
  };
  struct Gpio21 : mmio::Register<Gpio21, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio21, 0>;
    using Schmitt = mmio::FlagField<Gpio21, 1>;
    using Pde = mmio::FlagField<Gpio21, 2>;
    using Pue = mmio::FlagField<Gpio21, 3>;
    using Drive = mmio::EnumField<Gpio21, 4, 2, PadsBank0Gpio21Drive>;
    using Ie = mmio::FlagField<Gpio21, 6>;
    using Od = mmio::FlagField<Gpio21, 7>;
  };
  struct Gpio22 : mmio::Register<Gpio22, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio22, 0>;
    using Schmitt = mmio::FlagField<Gpio22, 1>;
    using Pde = mmio::FlagField<Gpio22, 2>;
    using Pue = mmio::FlagField<Gpio22, 3>;
    using Drive = mmio::EnumField<Gpio22, 4, 2, PadsBank0Gpio22Drive>;
    using Ie = mmio::FlagField<Gpio22, 6>;
    using Od = mmio::FlagField<Gpio22, 7>;
  };
  struct Gpio23 : mmio::Register<Gpio23, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio23, 0>;
    using Schmitt = mmio::FlagField<Gpio23, 1>;
    using Pde = mmio::FlagField<Gpio23, 2>;
    using Pue = mmio::FlagField<Gpio23, 3>;
    using Drive = mmio::EnumField<Gpio23, 4, 2, PadsBank0Gpio23Drive>;
    using Ie = mmio::FlagField<Gpio23, 6>;
    using Od = mmio::FlagField<Gpio23, 7>;
  };
  struct Gpio24 : mmio::Register<Gpio24, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio24, 0>;
    using Schmitt = mmio::FlagField<Gpio24, 1>;
    using Pde = mmio::FlagField<Gpio24, 2>;
    using Pue = mmio::FlagField<Gpio24, 3>;
    using Drive = mmio::EnumField<Gpio24, 4, 2, PadsBank0Gpio24Drive>;
    using Ie = mmio::FlagField<Gpio24, 6>;
    using Od = mmio::FlagField<Gpio24, 7>;
  };
  struct Gpio25 : mmio::Register<Gpio25, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio25, 0>;
    using Schmitt = mmio::FlagField<Gpio25, 1>;
    using Pde = mmio::FlagField<Gpio25, 2>;
    using Pue = mmio::FlagField<Gpio25, 3>;
    using Drive = mmio::EnumField<Gpio25, 4, 2, PadsBank0Gpio25Drive>;
    using Ie = mmio::FlagField<Gpio25, 6>;
    using Od = mmio::FlagField<Gpio25, 7>;
  };
  struct Gpio26 : mmio::Register<Gpio26, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio26, 0>;
    using Schmitt = mmio::FlagField<Gpio26, 1>;
    using Pde = mmio::FlagField<Gpio26, 2>;
    using Pue = mmio::FlagField<Gpio26, 3>;
    using Drive = mmio::EnumField<Gpio26, 4, 2, PadsBank0Gpio26Drive>;
    using Ie = mmio::FlagField<Gpio26, 6>;
    using Od = mmio::FlagField<Gpio26, 7>;
  };
  struct Gpio27 : mmio::Register<Gpio27, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio27, 0>;
    using Schmitt = mmio::FlagField<Gpio27, 1>;
    using Pde = mmio::FlagField<Gpio27, 2>;
    using Pue = mmio::FlagField<Gpio27, 3>;
    using Drive = mmio::EnumField<Gpio27, 4, 2, PadsBank0Gpio27Drive>;
    using Ie = mmio::FlagField<Gpio27, 6>;
    using Od = mmio::FlagField<Gpio27, 7>;
  };
  struct Gpio28 : mmio::Register<Gpio28, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio28, 0>;
    using Schmitt = mmio::FlagField<Gpio28, 1>;
    using Pde = mmio::FlagField<Gpio28, 2>;
    using Pue = mmio::FlagField<Gpio28, 3>;
    using Drive = mmio::EnumField<Gpio28, 4, 2, PadsBank0Gpio28Drive>;
    using Ie = mmio::FlagField<Gpio28, 6>;
    using Od = mmio::FlagField<Gpio28, 7>;
  };
  struct Gpio29 : mmio::Register<Gpio29, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Gpio29, 0>;
    using Schmitt = mmio::FlagField<Gpio29, 1>;
    using Pde = mmio::FlagField<Gpio29, 2>;
    using Pue = mmio::FlagField<Gpio29, 3>;
    using Drive = mmio::EnumField<Gpio29, 4, 2, PadsBank0Gpio29Drive>;
    using Ie = mmio::FlagField<Gpio29, 6>;
    using Od = mmio::FlagField<Gpio29, 7>;
  };
  struct Swclk : mmio::Register<Swclk, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Swclk, 0>;
    using Schmitt = mmio::FlagField<Swclk, 1>;
    using Pde = mmio::FlagField<Swclk, 2>;
    using Pue = mmio::FlagField<Swclk, 3>;
    using Drive = mmio::EnumField<Swclk, 4, 2, PadsBank0SwclkDrive>;
    using Ie = mmio::FlagField<Swclk, 6>;
    using Od = mmio::FlagField<Swclk, 7>;
  };
  struct Swd : mmio::Register<Swd, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<Swd, 0>;
    using Schmitt = mmio::FlagField<Swd, 1>;
    using Pde = mmio::FlagField<Swd, 2>;
    using Pue = mmio::FlagField<Swd, 3>;
    using Drive = mmio::EnumField<Swd, 4, 2, PadsBank0SwdDrive>;
    using Ie = mmio::FlagField<Swd, 6>;
    using Od = mmio::FlagField<Swd, 7>;
  };

  VoltageSelect voltage_select;  // 0x0000
  Gpio0 gpio0;  // 0x0004
  Gpio1 gpio1;  // 0x0008
  Gpio2 gpio2;  // 0x000c
  Gpio3 gpio3;  // 0x0010
  Gpio4 gpio4;  // 0x0014
  Gpio5 gpio5;  // 0x0018
  Gpio6 gpio6;  // 0x001c
  Gpio7 gpio7;  // 0x0020
  Gpio8 gpio8;  // 0x0024
  Gpio9 gpio9;  // 0x0028
  Gpio10 gpio10;  // 0x002c
  Gpio11 gpio11;  // 0x0030
  Gpio12 gpio12;  // 0x0034
  Gpio13 gpio13;  // 0x0038
  Gpio14 gpio14;  // 0x003c
  Gpio15 gpio15;  // 0x0040
  Gpio16 gpio16;  // 0x0044
  Gpio17 gpio17;  // 0x0048
  Gpio18 gpio18;  // 0x004c
  Gpio19 gpio19;  // 0x0050
  Gpio20 gpio20;  // 0x0054
  Gpio21 gpio21;  // 0x0058
  Gpio22 gpio22;  // 0x005c
  Gpio23 gpio23;  // 0x0060
  Gpio24 gpio24;  // 0x0064
  Gpio25 gpio25;  // 0x0068
  Gpio26 gpio26;  // 0x006c
  Gpio27 gpio27;  // 0x0070
  Gpio28 gpio28;  // 0x0074
  Gpio29 gpio29;  // 0x0078
  Swclk swclk;  // 0x007c
  Swd swd;  // 0x0080
};

inline constexpr std::uintptr_t kPadsBank0Base = 0x4001c000u;
inline PadsBank0<mmio::Rp2040AtomicOps>& padsbank0() noexcept {
  return addr::mmio_at<PadsBank0<mmio::Rp2040AtomicOps>, kPadsBank0Base>();
}

using HwPadsBank0 = PadsBank0<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwPadsBank0>);
static_assert(sizeof(HwPadsBank0) == 0x0084);
static_assert(offsetof(HwPadsBank0, voltage_select) == 0x0000);
static_assert(offsetof(HwPadsBank0, gpio0) == 0x0004);
static_assert(offsetof(HwPadsBank0, gpio1) == 0x0008);
static_assert(offsetof(HwPadsBank0, gpio2) == 0x000c);
static_assert(offsetof(HwPadsBank0, gpio3) == 0x0010);
static_assert(offsetof(HwPadsBank0, gpio4) == 0x0014);
static_assert(offsetof(HwPadsBank0, gpio5) == 0x0018);
static_assert(offsetof(HwPadsBank0, gpio6) == 0x001c);
static_assert(offsetof(HwPadsBank0, gpio7) == 0x0020);
static_assert(offsetof(HwPadsBank0, gpio8) == 0x0024);
static_assert(offsetof(HwPadsBank0, gpio9) == 0x0028);
static_assert(offsetof(HwPadsBank0, gpio10) == 0x002c);
static_assert(offsetof(HwPadsBank0, gpio11) == 0x0030);
static_assert(offsetof(HwPadsBank0, gpio12) == 0x0034);
static_assert(offsetof(HwPadsBank0, gpio13) == 0x0038);
static_assert(offsetof(HwPadsBank0, gpio14) == 0x003c);
static_assert(offsetof(HwPadsBank0, gpio15) == 0x0040);
static_assert(offsetof(HwPadsBank0, gpio16) == 0x0044);
static_assert(offsetof(HwPadsBank0, gpio17) == 0x0048);
static_assert(offsetof(HwPadsBank0, gpio18) == 0x004c);
static_assert(offsetof(HwPadsBank0, gpio19) == 0x0050);
static_assert(offsetof(HwPadsBank0, gpio20) == 0x0054);
static_assert(offsetof(HwPadsBank0, gpio21) == 0x0058);
static_assert(offsetof(HwPadsBank0, gpio22) == 0x005c);
static_assert(offsetof(HwPadsBank0, gpio23) == 0x0060);
static_assert(offsetof(HwPadsBank0, gpio24) == 0x0064);
static_assert(offsetof(HwPadsBank0, gpio25) == 0x0068);
static_assert(offsetof(HwPadsBank0, gpio26) == 0x006c);
static_assert(offsetof(HwPadsBank0, gpio27) == 0x0070);
static_assert(offsetof(HwPadsBank0, gpio28) == 0x0074);
static_assert(offsetof(HwPadsBank0, gpio29) == 0x0078);
static_assert(offsetof(HwPadsBank0, swclk) == 0x007c);
static_assert(offsetof(HwPadsBank0, swd) == 0x0080);

}  // namespace rp2040::regs::svd

#endif

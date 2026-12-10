#ifndef CONSULATE_RP2040_REGS_SVD_PADSQSPI_HPP
#define CONSULATE_RP2040_REGS_SVD_PADSQSPI_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: PADS_QSPI

namespace rp2040::regs::svd {

enum class PadsQspiGpioQspiSclkDrive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsQspiGpioQspiSd0Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsQspiGpioQspiSd1Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsQspiGpioQspiSd2Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsQspiGpioQspiSd3Drive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

enum class PadsQspiGpioQspiSsDrive : std::uint32_t {
  V2ma = 0x0u,
  V4ma = 0x1u,
  V8ma = 0x2u,
  V12ma = 0x3u,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct PadsQspi {
  struct VoltageSelect : mmio::Register<VoltageSelect, mmio::access::RW, AtomicOps> {
    using VoltageSelectField = mmio::FlagField<VoltageSelect, 0>;
  };
  struct GpioQspiSclk : mmio::Register<GpioQspiSclk, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<GpioQspiSclk, 0>;
    using Schmitt = mmio::FlagField<GpioQspiSclk, 1>;
    using Pde = mmio::FlagField<GpioQspiSclk, 2>;
    using Pue = mmio::FlagField<GpioQspiSclk, 3>;
    using Drive = mmio::EnumField<GpioQspiSclk, 4, 2, PadsQspiGpioQspiSclkDrive>;
    using Ie = mmio::FlagField<GpioQspiSclk, 6>;
    using Od = mmio::FlagField<GpioQspiSclk, 7>;
  };
  struct GpioQspiSd0 : mmio::Register<GpioQspiSd0, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<GpioQspiSd0, 0>;
    using Schmitt = mmio::FlagField<GpioQspiSd0, 1>;
    using Pde = mmio::FlagField<GpioQspiSd0, 2>;
    using Pue = mmio::FlagField<GpioQspiSd0, 3>;
    using Drive = mmio::EnumField<GpioQspiSd0, 4, 2, PadsQspiGpioQspiSd0Drive>;
    using Ie = mmio::FlagField<GpioQspiSd0, 6>;
    using Od = mmio::FlagField<GpioQspiSd0, 7>;
  };
  struct GpioQspiSd1 : mmio::Register<GpioQspiSd1, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<GpioQspiSd1, 0>;
    using Schmitt = mmio::FlagField<GpioQspiSd1, 1>;
    using Pde = mmio::FlagField<GpioQspiSd1, 2>;
    using Pue = mmio::FlagField<GpioQspiSd1, 3>;
    using Drive = mmio::EnumField<GpioQspiSd1, 4, 2, PadsQspiGpioQspiSd1Drive>;
    using Ie = mmio::FlagField<GpioQspiSd1, 6>;
    using Od = mmio::FlagField<GpioQspiSd1, 7>;
  };
  struct GpioQspiSd2 : mmio::Register<GpioQspiSd2, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<GpioQspiSd2, 0>;
    using Schmitt = mmio::FlagField<GpioQspiSd2, 1>;
    using Pde = mmio::FlagField<GpioQspiSd2, 2>;
    using Pue = mmio::FlagField<GpioQspiSd2, 3>;
    using Drive = mmio::EnumField<GpioQspiSd2, 4, 2, PadsQspiGpioQspiSd2Drive>;
    using Ie = mmio::FlagField<GpioQspiSd2, 6>;
    using Od = mmio::FlagField<GpioQspiSd2, 7>;
  };
  struct GpioQspiSd3 : mmio::Register<GpioQspiSd3, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<GpioQspiSd3, 0>;
    using Schmitt = mmio::FlagField<GpioQspiSd3, 1>;
    using Pde = mmio::FlagField<GpioQspiSd3, 2>;
    using Pue = mmio::FlagField<GpioQspiSd3, 3>;
    using Drive = mmio::EnumField<GpioQspiSd3, 4, 2, PadsQspiGpioQspiSd3Drive>;
    using Ie = mmio::FlagField<GpioQspiSd3, 6>;
    using Od = mmio::FlagField<GpioQspiSd3, 7>;
  };
  struct GpioQspiSs : mmio::Register<GpioQspiSs, mmio::access::RW, AtomicOps> {
    using Slewfast = mmio::FlagField<GpioQspiSs, 0>;
    using Schmitt = mmio::FlagField<GpioQspiSs, 1>;
    using Pde = mmio::FlagField<GpioQspiSs, 2>;
    using Pue = mmio::FlagField<GpioQspiSs, 3>;
    using Drive = mmio::EnumField<GpioQspiSs, 4, 2, PadsQspiGpioQspiSsDrive>;
    using Ie = mmio::FlagField<GpioQspiSs, 6>;
    using Od = mmio::FlagField<GpioQspiSs, 7>;
  };

  VoltageSelect voltage_select;  // 0x0000
  GpioQspiSclk gpio_qspi_sclk;  // 0x0004
  GpioQspiSd0 gpio_qspi_sd0;  // 0x0008
  GpioQspiSd1 gpio_qspi_sd1;  // 0x000c
  GpioQspiSd2 gpio_qspi_sd2;  // 0x0010
  GpioQspiSd3 gpio_qspi_sd3;  // 0x0014
  GpioQspiSs gpio_qspi_ss;  // 0x0018
};

inline constexpr std::uintptr_t kPadsQspiBase = 0x40020000u;
inline PadsQspi<mmio::Rp2040AtomicOps>& padsqspi() noexcept {
  return addr::mmio_at<PadsQspi<mmio::Rp2040AtomicOps>, kPadsQspiBase>();
}

using HwPadsQspi = PadsQspi<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwPadsQspi>);
static_assert(sizeof(HwPadsQspi) == 0x001c);
static_assert(offsetof(HwPadsQspi, voltage_select) == 0x0000);
static_assert(offsetof(HwPadsQspi, gpio_qspi_sclk) == 0x0004);
static_assert(offsetof(HwPadsQspi, gpio_qspi_sd0) == 0x0008);
static_assert(offsetof(HwPadsQspi, gpio_qspi_sd1) == 0x000c);
static_assert(offsetof(HwPadsQspi, gpio_qspi_sd2) == 0x0010);
static_assert(offsetof(HwPadsQspi, gpio_qspi_sd3) == 0x0014);
static_assert(offsetof(HwPadsQspi, gpio_qspi_ss) == 0x0018);

}  // namespace rp2040::regs::svd

#endif

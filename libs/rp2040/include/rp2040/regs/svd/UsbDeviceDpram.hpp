#ifndef CONSULATE_RP2040_REGS_SVD_USBDEVICEDPRAM_HPP
#define CONSULATE_RP2040_REGS_SVD_USBDEVICEDPRAM_HPP

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AddressMap.hpp"

// Auto-generated from RP2040.svd by scripts/internal/svd2mmio — DO NOT EDIT BY HAND.
// Peripheral: USB_DEVICE_DPRAM (DPRAM layout for USB device.)

namespace rp2040::regs::svd {

enum class UsbDeviceDpramEp1InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp1OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp2InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp2OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp3InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp3OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp4InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp4OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp5InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp5OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp6InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp6OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp7InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp7OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp8InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp8OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp9InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp9OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp10InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp10OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp11InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp11OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp12InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp12OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp13InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp13OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp14InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp14OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp15InControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp15OutControlEndpointType : std::uint32_t {
  Control = 0x0u,
  Isochronous = 0x1u,
  Bulk = 0x2u,
  Interrupt = 0x3u,
};

enum class UsbDeviceDpramEp0InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp0OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp1InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp1OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp2InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp2OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp3InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp3OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp4InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp4OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp5InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp5OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp6InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp6OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp7InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp7OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp8InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp8OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp9InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp9OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp10InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp10OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp11InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp11OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp12InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp12OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp13InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp13OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp14InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp14OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp15InBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

enum class UsbDeviceDpramEp15OutBufferControlDoubleBufferIsoOffset : std::uint32_t {
  V128 = 0x0u,
  V256 = 0x1u,
  V512 = 0x2u,
  V1024 = 0x3u,
};

template <typename AtomicOps = mmio::Rp2040AtomicOps>
struct UsbDeviceDpram {
  struct SetupPacketLow : mmio::Register<SetupPacketLow, mmio::access::Fifo, AtomicOps> {
    using Bmrequesttype = mmio::Field<SetupPacketLow, 0, 8>;
    using Brequest = mmio::Field<SetupPacketLow, 8, 8>;
    using Wvalue = mmio::Field<SetupPacketLow, 16, 16>;
  };
  struct SetupPacketHigh : mmio::Register<SetupPacketHigh, mmio::access::Fifo, AtomicOps> {
    using Windex = mmio::Field<SetupPacketHigh, 0, 16>;
    using Wlength = mmio::Field<SetupPacketHigh, 16, 16>;
  };
  struct Ep1InControl : mmio::Register<Ep1InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep1InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep1InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep1InControl, 17>;
    using EndpointType = mmio::EnumField<Ep1InControl, 26, 2, UsbDeviceDpramEp1InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep1InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep1InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep1InControl, 30>;
    using Enable = mmio::FlagField<Ep1InControl, 31>;
  };
  struct Ep1OutControl : mmio::Register<Ep1OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep1OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep1OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep1OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep1OutControl, 26, 2, UsbDeviceDpramEp1OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep1OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep1OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep1OutControl, 30>;
    using Enable = mmio::FlagField<Ep1OutControl, 31>;
  };
  struct Ep2InControl : mmio::Register<Ep2InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep2InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep2InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep2InControl, 17>;
    using EndpointType = mmio::EnumField<Ep2InControl, 26, 2, UsbDeviceDpramEp2InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep2InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep2InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep2InControl, 30>;
    using Enable = mmio::FlagField<Ep2InControl, 31>;
  };
  struct Ep2OutControl : mmio::Register<Ep2OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep2OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep2OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep2OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep2OutControl, 26, 2, UsbDeviceDpramEp2OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep2OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep2OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep2OutControl, 30>;
    using Enable = mmio::FlagField<Ep2OutControl, 31>;
  };
  struct Ep3InControl : mmio::Register<Ep3InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep3InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep3InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep3InControl, 17>;
    using EndpointType = mmio::EnumField<Ep3InControl, 26, 2, UsbDeviceDpramEp3InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep3InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep3InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep3InControl, 30>;
    using Enable = mmio::FlagField<Ep3InControl, 31>;
  };
  struct Ep3OutControl : mmio::Register<Ep3OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep3OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep3OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep3OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep3OutControl, 26, 2, UsbDeviceDpramEp3OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep3OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep3OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep3OutControl, 30>;
    using Enable = mmio::FlagField<Ep3OutControl, 31>;
  };
  struct Ep4InControl : mmio::Register<Ep4InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep4InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep4InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep4InControl, 17>;
    using EndpointType = mmio::EnumField<Ep4InControl, 26, 2, UsbDeviceDpramEp4InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep4InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep4InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep4InControl, 30>;
    using Enable = mmio::FlagField<Ep4InControl, 31>;
  };
  struct Ep4OutControl : mmio::Register<Ep4OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep4OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep4OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep4OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep4OutControl, 26, 2, UsbDeviceDpramEp4OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep4OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep4OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep4OutControl, 30>;
    using Enable = mmio::FlagField<Ep4OutControl, 31>;
  };
  struct Ep5InControl : mmio::Register<Ep5InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep5InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep5InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep5InControl, 17>;
    using EndpointType = mmio::EnumField<Ep5InControl, 26, 2, UsbDeviceDpramEp5InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep5InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep5InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep5InControl, 30>;
    using Enable = mmio::FlagField<Ep5InControl, 31>;
  };
  struct Ep5OutControl : mmio::Register<Ep5OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep5OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep5OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep5OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep5OutControl, 26, 2, UsbDeviceDpramEp5OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep5OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep5OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep5OutControl, 30>;
    using Enable = mmio::FlagField<Ep5OutControl, 31>;
  };
  struct Ep6InControl : mmio::Register<Ep6InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep6InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep6InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep6InControl, 17>;
    using EndpointType = mmio::EnumField<Ep6InControl, 26, 2, UsbDeviceDpramEp6InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep6InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep6InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep6InControl, 30>;
    using Enable = mmio::FlagField<Ep6InControl, 31>;
  };
  struct Ep6OutControl : mmio::Register<Ep6OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep6OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep6OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep6OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep6OutControl, 26, 2, UsbDeviceDpramEp6OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep6OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep6OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep6OutControl, 30>;
    using Enable = mmio::FlagField<Ep6OutControl, 31>;
  };
  struct Ep7InControl : mmio::Register<Ep7InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep7InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep7InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep7InControl, 17>;
    using EndpointType = mmio::EnumField<Ep7InControl, 26, 2, UsbDeviceDpramEp7InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep7InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep7InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep7InControl, 30>;
    using Enable = mmio::FlagField<Ep7InControl, 31>;
  };
  struct Ep7OutControl : mmio::Register<Ep7OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep7OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep7OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep7OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep7OutControl, 26, 2, UsbDeviceDpramEp7OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep7OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep7OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep7OutControl, 30>;
    using Enable = mmio::FlagField<Ep7OutControl, 31>;
  };
  struct Ep8InControl : mmio::Register<Ep8InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep8InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep8InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep8InControl, 17>;
    using EndpointType = mmio::EnumField<Ep8InControl, 26, 2, UsbDeviceDpramEp8InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep8InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep8InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep8InControl, 30>;
    using Enable = mmio::FlagField<Ep8InControl, 31>;
  };
  struct Ep8OutControl : mmio::Register<Ep8OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep8OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep8OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep8OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep8OutControl, 26, 2, UsbDeviceDpramEp8OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep8OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep8OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep8OutControl, 30>;
    using Enable = mmio::FlagField<Ep8OutControl, 31>;
  };
  struct Ep9InControl : mmio::Register<Ep9InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep9InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep9InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep9InControl, 17>;
    using EndpointType = mmio::EnumField<Ep9InControl, 26, 2, UsbDeviceDpramEp9InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep9InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep9InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep9InControl, 30>;
    using Enable = mmio::FlagField<Ep9InControl, 31>;
  };
  struct Ep9OutControl : mmio::Register<Ep9OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep9OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep9OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep9OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep9OutControl, 26, 2, UsbDeviceDpramEp9OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep9OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep9OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep9OutControl, 30>;
    using Enable = mmio::FlagField<Ep9OutControl, 31>;
  };
  struct Ep10InControl : mmio::Register<Ep10InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep10InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep10InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep10InControl, 17>;
    using EndpointType = mmio::EnumField<Ep10InControl, 26, 2, UsbDeviceDpramEp10InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep10InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep10InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep10InControl, 30>;
    using Enable = mmio::FlagField<Ep10InControl, 31>;
  };
  struct Ep10OutControl : mmio::Register<Ep10OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep10OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep10OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep10OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep10OutControl, 26, 2, UsbDeviceDpramEp10OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep10OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep10OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep10OutControl, 30>;
    using Enable = mmio::FlagField<Ep10OutControl, 31>;
  };
  struct Ep11InControl : mmio::Register<Ep11InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep11InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep11InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep11InControl, 17>;
    using EndpointType = mmio::EnumField<Ep11InControl, 26, 2, UsbDeviceDpramEp11InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep11InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep11InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep11InControl, 30>;
    using Enable = mmio::FlagField<Ep11InControl, 31>;
  };
  struct Ep11OutControl : mmio::Register<Ep11OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep11OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep11OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep11OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep11OutControl, 26, 2, UsbDeviceDpramEp11OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep11OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep11OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep11OutControl, 30>;
    using Enable = mmio::FlagField<Ep11OutControl, 31>;
  };
  struct Ep12InControl : mmio::Register<Ep12InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep12InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep12InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep12InControl, 17>;
    using EndpointType = mmio::EnumField<Ep12InControl, 26, 2, UsbDeviceDpramEp12InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep12InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep12InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep12InControl, 30>;
    using Enable = mmio::FlagField<Ep12InControl, 31>;
  };
  struct Ep12OutControl : mmio::Register<Ep12OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep12OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep12OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep12OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep12OutControl, 26, 2, UsbDeviceDpramEp12OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep12OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep12OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep12OutControl, 30>;
    using Enable = mmio::FlagField<Ep12OutControl, 31>;
  };
  struct Ep13InControl : mmio::Register<Ep13InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep13InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep13InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep13InControl, 17>;
    using EndpointType = mmio::EnumField<Ep13InControl, 26, 2, UsbDeviceDpramEp13InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep13InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep13InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep13InControl, 30>;
    using Enable = mmio::FlagField<Ep13InControl, 31>;
  };
  struct Ep13OutControl : mmio::Register<Ep13OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep13OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep13OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep13OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep13OutControl, 26, 2, UsbDeviceDpramEp13OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep13OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep13OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep13OutControl, 30>;
    using Enable = mmio::FlagField<Ep13OutControl, 31>;
  };
  struct Ep14InControl : mmio::Register<Ep14InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep14InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep14InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep14InControl, 17>;
    using EndpointType = mmio::EnumField<Ep14InControl, 26, 2, UsbDeviceDpramEp14InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep14InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep14InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep14InControl, 30>;
    using Enable = mmio::FlagField<Ep14InControl, 31>;
  };
  struct Ep14OutControl : mmio::Register<Ep14OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep14OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep14OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep14OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep14OutControl, 26, 2, UsbDeviceDpramEp14OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep14OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep14OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep14OutControl, 30>;
    using Enable = mmio::FlagField<Ep14OutControl, 31>;
  };
  struct Ep15InControl : mmio::Register<Ep15InControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep15InControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep15InControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep15InControl, 17>;
    using EndpointType = mmio::EnumField<Ep15InControl, 26, 2, UsbDeviceDpramEp15InControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep15InControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep15InControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep15InControl, 30>;
    using Enable = mmio::FlagField<Ep15InControl, 31>;
  };
  struct Ep15OutControl : mmio::Register<Ep15OutControl, mmio::access::Fifo, AtomicOps> {
    using BufferAddress = mmio::Field<Ep15OutControl, 0, 16>;
    using InterruptOnNak = mmio::FlagField<Ep15OutControl, 16>;
    using InterruptOnStall = mmio::FlagField<Ep15OutControl, 17>;
    using EndpointType = mmio::EnumField<Ep15OutControl, 26, 2, UsbDeviceDpramEp15OutControlEndpointType>;
    using InterruptPerDoubleBuff = mmio::FlagField<Ep15OutControl, 28>;
    using InterruptPerBuff = mmio::FlagField<Ep15OutControl, 29>;
    using DoubleBuffered = mmio::FlagField<Ep15OutControl, 30>;
    using Enable = mmio::FlagField<Ep15OutControl, 31>;
  };
  struct Ep0InBufferControl : mmio::Register<Ep0InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep0InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep0InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep0InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep0InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep0InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep0InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep0InBufferControl, 15>;
    using Length1 = mmio::Field<Ep0InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep0InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep0InBufferControl, 27, 2, UsbDeviceDpramEp0InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep0InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep0InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep0InBufferControl, 31>;
  };
  struct Ep0OutBufferControl : mmio::Register<Ep0OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep0OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep0OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep0OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep0OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep0OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep0OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep0OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep0OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep0OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep0OutBufferControl, 27, 2, UsbDeviceDpramEp0OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep0OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep0OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep0OutBufferControl, 31>;
  };
  struct Ep1InBufferControl : mmio::Register<Ep1InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep1InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep1InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep1InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep1InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep1InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep1InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep1InBufferControl, 15>;
    using Length1 = mmio::Field<Ep1InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep1InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep1InBufferControl, 27, 2, UsbDeviceDpramEp1InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep1InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep1InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep1InBufferControl, 31>;
  };
  struct Ep1OutBufferControl : mmio::Register<Ep1OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep1OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep1OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep1OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep1OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep1OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep1OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep1OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep1OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep1OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep1OutBufferControl, 27, 2, UsbDeviceDpramEp1OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep1OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep1OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep1OutBufferControl, 31>;
  };
  struct Ep2InBufferControl : mmio::Register<Ep2InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep2InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep2InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep2InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep2InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep2InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep2InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep2InBufferControl, 15>;
    using Length1 = mmio::Field<Ep2InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep2InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep2InBufferControl, 27, 2, UsbDeviceDpramEp2InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep2InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep2InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep2InBufferControl, 31>;
  };
  struct Ep2OutBufferControl : mmio::Register<Ep2OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep2OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep2OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep2OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep2OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep2OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep2OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep2OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep2OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep2OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep2OutBufferControl, 27, 2, UsbDeviceDpramEp2OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep2OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep2OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep2OutBufferControl, 31>;
  };
  struct Ep3InBufferControl : mmio::Register<Ep3InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep3InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep3InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep3InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep3InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep3InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep3InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep3InBufferControl, 15>;
    using Length1 = mmio::Field<Ep3InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep3InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep3InBufferControl, 27, 2, UsbDeviceDpramEp3InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep3InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep3InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep3InBufferControl, 31>;
  };
  struct Ep3OutBufferControl : mmio::Register<Ep3OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep3OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep3OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep3OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep3OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep3OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep3OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep3OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep3OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep3OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep3OutBufferControl, 27, 2, UsbDeviceDpramEp3OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep3OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep3OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep3OutBufferControl, 31>;
  };
  struct Ep4InBufferControl : mmio::Register<Ep4InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep4InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep4InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep4InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep4InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep4InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep4InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep4InBufferControl, 15>;
    using Length1 = mmio::Field<Ep4InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep4InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep4InBufferControl, 27, 2, UsbDeviceDpramEp4InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep4InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep4InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep4InBufferControl, 31>;
  };
  struct Ep4OutBufferControl : mmio::Register<Ep4OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep4OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep4OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep4OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep4OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep4OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep4OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep4OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep4OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep4OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep4OutBufferControl, 27, 2, UsbDeviceDpramEp4OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep4OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep4OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep4OutBufferControl, 31>;
  };
  struct Ep5InBufferControl : mmio::Register<Ep5InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep5InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep5InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep5InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep5InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep5InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep5InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep5InBufferControl, 15>;
    using Length1 = mmio::Field<Ep5InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep5InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep5InBufferControl, 27, 2, UsbDeviceDpramEp5InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep5InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep5InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep5InBufferControl, 31>;
  };
  struct Ep5OutBufferControl : mmio::Register<Ep5OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep5OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep5OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep5OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep5OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep5OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep5OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep5OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep5OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep5OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep5OutBufferControl, 27, 2, UsbDeviceDpramEp5OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep5OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep5OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep5OutBufferControl, 31>;
  };
  struct Ep6InBufferControl : mmio::Register<Ep6InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep6InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep6InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep6InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep6InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep6InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep6InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep6InBufferControl, 15>;
    using Length1 = mmio::Field<Ep6InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep6InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep6InBufferControl, 27, 2, UsbDeviceDpramEp6InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep6InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep6InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep6InBufferControl, 31>;
  };
  struct Ep6OutBufferControl : mmio::Register<Ep6OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep6OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep6OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep6OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep6OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep6OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep6OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep6OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep6OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep6OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep6OutBufferControl, 27, 2, UsbDeviceDpramEp6OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep6OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep6OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep6OutBufferControl, 31>;
  };
  struct Ep7InBufferControl : mmio::Register<Ep7InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep7InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep7InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep7InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep7InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep7InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep7InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep7InBufferControl, 15>;
    using Length1 = mmio::Field<Ep7InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep7InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep7InBufferControl, 27, 2, UsbDeviceDpramEp7InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep7InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep7InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep7InBufferControl, 31>;
  };
  struct Ep7OutBufferControl : mmio::Register<Ep7OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep7OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep7OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep7OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep7OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep7OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep7OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep7OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep7OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep7OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep7OutBufferControl, 27, 2, UsbDeviceDpramEp7OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep7OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep7OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep7OutBufferControl, 31>;
  };
  struct Ep8InBufferControl : mmio::Register<Ep8InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep8InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep8InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep8InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep8InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep8InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep8InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep8InBufferControl, 15>;
    using Length1 = mmio::Field<Ep8InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep8InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep8InBufferControl, 27, 2, UsbDeviceDpramEp8InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep8InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep8InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep8InBufferControl, 31>;
  };
  struct Ep8OutBufferControl : mmio::Register<Ep8OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep8OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep8OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep8OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep8OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep8OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep8OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep8OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep8OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep8OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep8OutBufferControl, 27, 2, UsbDeviceDpramEp8OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep8OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep8OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep8OutBufferControl, 31>;
  };
  struct Ep9InBufferControl : mmio::Register<Ep9InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep9InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep9InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep9InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep9InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep9InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep9InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep9InBufferControl, 15>;
    using Length1 = mmio::Field<Ep9InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep9InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep9InBufferControl, 27, 2, UsbDeviceDpramEp9InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep9InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep9InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep9InBufferControl, 31>;
  };
  struct Ep9OutBufferControl : mmio::Register<Ep9OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep9OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep9OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep9OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep9OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep9OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep9OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep9OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep9OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep9OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep9OutBufferControl, 27, 2, UsbDeviceDpramEp9OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep9OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep9OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep9OutBufferControl, 31>;
  };
  struct Ep10InBufferControl : mmio::Register<Ep10InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep10InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep10InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep10InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep10InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep10InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep10InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep10InBufferControl, 15>;
    using Length1 = mmio::Field<Ep10InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep10InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep10InBufferControl, 27, 2, UsbDeviceDpramEp10InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep10InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep10InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep10InBufferControl, 31>;
  };
  struct Ep10OutBufferControl : mmio::Register<Ep10OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep10OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep10OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep10OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep10OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep10OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep10OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep10OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep10OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep10OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep10OutBufferControl, 27, 2, UsbDeviceDpramEp10OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep10OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep10OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep10OutBufferControl, 31>;
  };
  struct Ep11InBufferControl : mmio::Register<Ep11InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep11InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep11InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep11InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep11InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep11InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep11InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep11InBufferControl, 15>;
    using Length1 = mmio::Field<Ep11InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep11InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep11InBufferControl, 27, 2, UsbDeviceDpramEp11InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep11InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep11InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep11InBufferControl, 31>;
  };
  struct Ep11OutBufferControl : mmio::Register<Ep11OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep11OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep11OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep11OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep11OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep11OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep11OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep11OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep11OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep11OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep11OutBufferControl, 27, 2, UsbDeviceDpramEp11OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep11OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep11OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep11OutBufferControl, 31>;
  };
  struct Ep12InBufferControl : mmio::Register<Ep12InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep12InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep12InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep12InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep12InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep12InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep12InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep12InBufferControl, 15>;
    using Length1 = mmio::Field<Ep12InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep12InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep12InBufferControl, 27, 2, UsbDeviceDpramEp12InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep12InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep12InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep12InBufferControl, 31>;
  };
  struct Ep12OutBufferControl : mmio::Register<Ep12OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep12OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep12OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep12OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep12OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep12OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep12OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep12OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep12OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep12OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep12OutBufferControl, 27, 2, UsbDeviceDpramEp12OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep12OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep12OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep12OutBufferControl, 31>;
  };
  struct Ep13InBufferControl : mmio::Register<Ep13InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep13InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep13InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep13InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep13InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep13InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep13InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep13InBufferControl, 15>;
    using Length1 = mmio::Field<Ep13InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep13InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep13InBufferControl, 27, 2, UsbDeviceDpramEp13InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep13InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep13InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep13InBufferControl, 31>;
  };
  struct Ep13OutBufferControl : mmio::Register<Ep13OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep13OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep13OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep13OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep13OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep13OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep13OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep13OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep13OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep13OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep13OutBufferControl, 27, 2, UsbDeviceDpramEp13OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep13OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep13OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep13OutBufferControl, 31>;
  };
  struct Ep14InBufferControl : mmio::Register<Ep14InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep14InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep14InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep14InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep14InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep14InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep14InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep14InBufferControl, 15>;
    using Length1 = mmio::Field<Ep14InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep14InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep14InBufferControl, 27, 2, UsbDeviceDpramEp14InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep14InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep14InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep14InBufferControl, 31>;
  };
  struct Ep14OutBufferControl : mmio::Register<Ep14OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep14OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep14OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep14OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep14OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep14OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep14OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep14OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep14OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep14OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep14OutBufferControl, 27, 2, UsbDeviceDpramEp14OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep14OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep14OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep14OutBufferControl, 31>;
  };
  struct Ep15InBufferControl : mmio::Register<Ep15InBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep15InBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep15InBufferControl, 10>;
    using Stall = mmio::FlagField<Ep15InBufferControl, 11>;
    using Reset = mmio::FlagField<Ep15InBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep15InBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep15InBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep15InBufferControl, 15>;
    using Length1 = mmio::Field<Ep15InBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep15InBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep15InBufferControl, 27, 2, UsbDeviceDpramEp15InBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep15InBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep15InBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep15InBufferControl, 31>;
  };
  struct Ep15OutBufferControl : mmio::Register<Ep15OutBufferControl, mmio::access::Fifo, AtomicOps> {
    using Length0 = mmio::Field<Ep15OutBufferControl, 0, 10>;
    using Available0 = mmio::FlagField<Ep15OutBufferControl, 10>;
    using Stall = mmio::FlagField<Ep15OutBufferControl, 11>;
    using Reset = mmio::FlagField<Ep15OutBufferControl, 12>;
    using Pid0 = mmio::FlagField<Ep15OutBufferControl, 13>;
    using Last0 = mmio::FlagField<Ep15OutBufferControl, 14>;
    using Full0 = mmio::FlagField<Ep15OutBufferControl, 15>;
    using Length1 = mmio::Field<Ep15OutBufferControl, 16, 10>;
    using Available1 = mmio::FlagField<Ep15OutBufferControl, 26>;
    using DoubleBufferIsoOffset = mmio::EnumField<Ep15OutBufferControl, 27, 2, UsbDeviceDpramEp15OutBufferControlDoubleBufferIsoOffset>;
    using Pid1 = mmio::FlagField<Ep15OutBufferControl, 29>;
    using Last1 = mmio::FlagField<Ep15OutBufferControl, 30>;
    using Full1 = mmio::FlagField<Ep15OutBufferControl, 31>;
  };

  SetupPacketLow setup_packet_low;  // 0x0000
  SetupPacketHigh setup_packet_high;  // 0x0004
  Ep1InControl ep1_in_control;  // 0x0008
  Ep1OutControl ep1_out_control;  // 0x000c
  Ep2InControl ep2_in_control;  // 0x0010
  Ep2OutControl ep2_out_control;  // 0x0014
  Ep3InControl ep3_in_control;  // 0x0018
  Ep3OutControl ep3_out_control;  // 0x001c
  Ep4InControl ep4_in_control;  // 0x0020
  Ep4OutControl ep4_out_control;  // 0x0024
  Ep5InControl ep5_in_control;  // 0x0028
  Ep5OutControl ep5_out_control;  // 0x002c
  Ep6InControl ep6_in_control;  // 0x0030
  Ep6OutControl ep6_out_control;  // 0x0034
  Ep7InControl ep7_in_control;  // 0x0038
  Ep7OutControl ep7_out_control;  // 0x003c
  Ep8InControl ep8_in_control;  // 0x0040
  Ep8OutControl ep8_out_control;  // 0x0044
  Ep9InControl ep9_in_control;  // 0x0048
  Ep9OutControl ep9_out_control;  // 0x004c
  Ep10InControl ep10_in_control;  // 0x0050
  Ep10OutControl ep10_out_control;  // 0x0054
  Ep11InControl ep11_in_control;  // 0x0058
  Ep11OutControl ep11_out_control;  // 0x005c
  Ep12InControl ep12_in_control;  // 0x0060
  Ep12OutControl ep12_out_control;  // 0x0064
  Ep13InControl ep13_in_control;  // 0x0068
  Ep13OutControl ep13_out_control;  // 0x006c
  Ep14InControl ep14_in_control;  // 0x0070
  Ep14OutControl ep14_out_control;  // 0x0074
  Ep15InControl ep15_in_control;  // 0x0078
  Ep15OutControl ep15_out_control;  // 0x007c
  Ep0InBufferControl ep0_in_buffer_control;  // 0x0080
  Ep0OutBufferControl ep0_out_buffer_control;  // 0x0084
  Ep1InBufferControl ep1_in_buffer_control;  // 0x0088
  Ep1OutBufferControl ep1_out_buffer_control;  // 0x008c
  Ep2InBufferControl ep2_in_buffer_control;  // 0x0090
  Ep2OutBufferControl ep2_out_buffer_control;  // 0x0094
  Ep3InBufferControl ep3_in_buffer_control;  // 0x0098
  Ep3OutBufferControl ep3_out_buffer_control;  // 0x009c
  Ep4InBufferControl ep4_in_buffer_control;  // 0x00a0
  Ep4OutBufferControl ep4_out_buffer_control;  // 0x00a4
  Ep5InBufferControl ep5_in_buffer_control;  // 0x00a8
  Ep5OutBufferControl ep5_out_buffer_control;  // 0x00ac
  Ep6InBufferControl ep6_in_buffer_control;  // 0x00b0
  Ep6OutBufferControl ep6_out_buffer_control;  // 0x00b4
  Ep7InBufferControl ep7_in_buffer_control;  // 0x00b8
  Ep7OutBufferControl ep7_out_buffer_control;  // 0x00bc
  Ep8InBufferControl ep8_in_buffer_control;  // 0x00c0
  Ep8OutBufferControl ep8_out_buffer_control;  // 0x00c4
  Ep9InBufferControl ep9_in_buffer_control;  // 0x00c8
  Ep9OutBufferControl ep9_out_buffer_control;  // 0x00cc
  Ep10InBufferControl ep10_in_buffer_control;  // 0x00d0
  Ep10OutBufferControl ep10_out_buffer_control;  // 0x00d4
  Ep11InBufferControl ep11_in_buffer_control;  // 0x00d8
  Ep11OutBufferControl ep11_out_buffer_control;  // 0x00dc
  Ep12InBufferControl ep12_in_buffer_control;  // 0x00e0
  Ep12OutBufferControl ep12_out_buffer_control;  // 0x00e4
  Ep13InBufferControl ep13_in_buffer_control;  // 0x00e8
  Ep13OutBufferControl ep13_out_buffer_control;  // 0x00ec
  Ep14InBufferControl ep14_in_buffer_control;  // 0x00f0
  Ep14OutBufferControl ep14_out_buffer_control;  // 0x00f4
  Ep15InBufferControl ep15_in_buffer_control;  // 0x00f8
  Ep15OutBufferControl ep15_out_buffer_control;  // 0x00fc
};

inline constexpr std::uintptr_t kUsbDeviceDpramBase = 0x50100000u;
inline UsbDeviceDpram<mmio::Rp2040AtomicOps>& usbdevicedpram() noexcept {
  return addr::mmio_at<UsbDeviceDpram<mmio::Rp2040AtomicOps>, kUsbDeviceDpramBase>();
}

using HwUsbDeviceDpram = UsbDeviceDpram<mmio::Rp2040AtomicOps>;
static_assert(std::is_standard_layout_v<HwUsbDeviceDpram>);
static_assert(sizeof(HwUsbDeviceDpram) == 0x0100);
static_assert(offsetof(HwUsbDeviceDpram, setup_packet_low) == 0x0000);
static_assert(offsetof(HwUsbDeviceDpram, setup_packet_high) == 0x0004);
static_assert(offsetof(HwUsbDeviceDpram, ep1_in_control) == 0x0008);
static_assert(offsetof(HwUsbDeviceDpram, ep1_out_control) == 0x000c);
static_assert(offsetof(HwUsbDeviceDpram, ep2_in_control) == 0x0010);
static_assert(offsetof(HwUsbDeviceDpram, ep2_out_control) == 0x0014);
static_assert(offsetof(HwUsbDeviceDpram, ep3_in_control) == 0x0018);
static_assert(offsetof(HwUsbDeviceDpram, ep3_out_control) == 0x001c);
static_assert(offsetof(HwUsbDeviceDpram, ep4_in_control) == 0x0020);
static_assert(offsetof(HwUsbDeviceDpram, ep4_out_control) == 0x0024);
static_assert(offsetof(HwUsbDeviceDpram, ep5_in_control) == 0x0028);
static_assert(offsetof(HwUsbDeviceDpram, ep5_out_control) == 0x002c);
static_assert(offsetof(HwUsbDeviceDpram, ep6_in_control) == 0x0030);
static_assert(offsetof(HwUsbDeviceDpram, ep6_out_control) == 0x0034);
static_assert(offsetof(HwUsbDeviceDpram, ep7_in_control) == 0x0038);
static_assert(offsetof(HwUsbDeviceDpram, ep7_out_control) == 0x003c);
static_assert(offsetof(HwUsbDeviceDpram, ep8_in_control) == 0x0040);
static_assert(offsetof(HwUsbDeviceDpram, ep8_out_control) == 0x0044);
static_assert(offsetof(HwUsbDeviceDpram, ep9_in_control) == 0x0048);
static_assert(offsetof(HwUsbDeviceDpram, ep9_out_control) == 0x004c);
static_assert(offsetof(HwUsbDeviceDpram, ep10_in_control) == 0x0050);
static_assert(offsetof(HwUsbDeviceDpram, ep10_out_control) == 0x0054);
static_assert(offsetof(HwUsbDeviceDpram, ep11_in_control) == 0x0058);
static_assert(offsetof(HwUsbDeviceDpram, ep11_out_control) == 0x005c);
static_assert(offsetof(HwUsbDeviceDpram, ep12_in_control) == 0x0060);
static_assert(offsetof(HwUsbDeviceDpram, ep12_out_control) == 0x0064);
static_assert(offsetof(HwUsbDeviceDpram, ep13_in_control) == 0x0068);
static_assert(offsetof(HwUsbDeviceDpram, ep13_out_control) == 0x006c);
static_assert(offsetof(HwUsbDeviceDpram, ep14_in_control) == 0x0070);
static_assert(offsetof(HwUsbDeviceDpram, ep14_out_control) == 0x0074);
static_assert(offsetof(HwUsbDeviceDpram, ep15_in_control) == 0x0078);
static_assert(offsetof(HwUsbDeviceDpram, ep15_out_control) == 0x007c);
static_assert(offsetof(HwUsbDeviceDpram, ep0_in_buffer_control) == 0x0080);
static_assert(offsetof(HwUsbDeviceDpram, ep0_out_buffer_control) == 0x0084);
static_assert(offsetof(HwUsbDeviceDpram, ep1_in_buffer_control) == 0x0088);
static_assert(offsetof(HwUsbDeviceDpram, ep1_out_buffer_control) == 0x008c);
static_assert(offsetof(HwUsbDeviceDpram, ep2_in_buffer_control) == 0x0090);
static_assert(offsetof(HwUsbDeviceDpram, ep2_out_buffer_control) == 0x0094);
static_assert(offsetof(HwUsbDeviceDpram, ep3_in_buffer_control) == 0x0098);
static_assert(offsetof(HwUsbDeviceDpram, ep3_out_buffer_control) == 0x009c);
static_assert(offsetof(HwUsbDeviceDpram, ep4_in_buffer_control) == 0x00a0);
static_assert(offsetof(HwUsbDeviceDpram, ep4_out_buffer_control) == 0x00a4);
static_assert(offsetof(HwUsbDeviceDpram, ep5_in_buffer_control) == 0x00a8);
static_assert(offsetof(HwUsbDeviceDpram, ep5_out_buffer_control) == 0x00ac);
static_assert(offsetof(HwUsbDeviceDpram, ep6_in_buffer_control) == 0x00b0);
static_assert(offsetof(HwUsbDeviceDpram, ep6_out_buffer_control) == 0x00b4);
static_assert(offsetof(HwUsbDeviceDpram, ep7_in_buffer_control) == 0x00b8);
static_assert(offsetof(HwUsbDeviceDpram, ep7_out_buffer_control) == 0x00bc);
static_assert(offsetof(HwUsbDeviceDpram, ep8_in_buffer_control) == 0x00c0);
static_assert(offsetof(HwUsbDeviceDpram, ep8_out_buffer_control) == 0x00c4);
static_assert(offsetof(HwUsbDeviceDpram, ep9_in_buffer_control) == 0x00c8);
static_assert(offsetof(HwUsbDeviceDpram, ep9_out_buffer_control) == 0x00cc);
static_assert(offsetof(HwUsbDeviceDpram, ep10_in_buffer_control) == 0x00d0);
static_assert(offsetof(HwUsbDeviceDpram, ep10_out_buffer_control) == 0x00d4);
static_assert(offsetof(HwUsbDeviceDpram, ep11_in_buffer_control) == 0x00d8);
static_assert(offsetof(HwUsbDeviceDpram, ep11_out_buffer_control) == 0x00dc);
static_assert(offsetof(HwUsbDeviceDpram, ep12_in_buffer_control) == 0x00e0);
static_assert(offsetof(HwUsbDeviceDpram, ep12_out_buffer_control) == 0x00e4);
static_assert(offsetof(HwUsbDeviceDpram, ep13_in_buffer_control) == 0x00e8);
static_assert(offsetof(HwUsbDeviceDpram, ep13_out_buffer_control) == 0x00ec);
static_assert(offsetof(HwUsbDeviceDpram, ep14_in_buffer_control) == 0x00f0);
static_assert(offsetof(HwUsbDeviceDpram, ep14_out_buffer_control) == 0x00f4);
static_assert(offsetof(HwUsbDeviceDpram, ep15_in_buffer_control) == 0x00f8);
static_assert(offsetof(HwUsbDeviceDpram, ep15_out_buffer_control) == 0x00fc);

}  // namespace rp2040::regs::svd

#endif

#ifndef CONSULATE_RP2040_USB_USB_MSC_HPP
#define CONSULATE_RP2040_USB_USB_MSC_HPP

#include <cstddef>
#include <cstdint>
#include <span>

#include "rp2040/usb/MscRamDisk.hpp"

extern "C" {
#include "tusb.h"
}

// Idiomatic C++23 RAII binder connecting an MscRamDisk<BlockCount, BlockSize> instance
// to TinyUSB's Mass Storage Class (MSC) Bulk-Only Transport callbacks.
// Non-initializing class facet: composes cleanly alongside UsbSerial and UsbMidi.

namespace rp2040::usb {

namespace detail {

struct MscDeviceOps {
  void* ctx = nullptr;
  std::uint32_t (*block_count)(const void* ctx) noexcept = nullptr;
  std::uint16_t (*block_size)(const void* ctx) noexcept = nullptr;
  bool (*is_ready)(const void* ctx) noexcept = nullptr;
  bool (*is_writable)(const void* ctx) noexcept = nullptr;
  void (*set_ready)(void* ctx, bool ready) noexcept = nullptr;
  std::int32_t (*read10)(const void* ctx, std::uint32_t lba, std::uint32_t offset, std::uint8_t* dst,
                         std::uint32_t size) noexcept = nullptr;
  std::int32_t (*write10)(void* ctx, std::uint32_t lba, std::uint32_t offset, const std::uint8_t* src,
                          std::uint32_t size) noexcept = nullptr;
};

void register_msc_device(const MscDeviceOps& ops) noexcept;
void unregister_msc_device(const void* ctx) noexcept;

}  // namespace detail

class UsbMsc {
 public:
  UsbMsc() noexcept = default;

  template <std::size_t BlockCount, std::size_t BlockSize>
  explicit UsbMsc(MscRamDisk<BlockCount, BlockSize>& disk) noexcept {
    bind_ram_disk(disk);
  }

  ~UsbMsc() noexcept { unbind(); }

  UsbMsc(const UsbMsc&) = delete;
  UsbMsc& operator=(const UsbMsc&) = delete;

  UsbMsc(UsbMsc&& other) noexcept : bound_ctx_(other.bound_ctx_) { other.bound_ctx_ = nullptr; }

  UsbMsc& operator=(UsbMsc&& other) noexcept {
    if (this != &other) {
      unbind();
      bound_ctx_ = other.bound_ctx_;
      other.bound_ctx_ = nullptr;
    }
    return *this;
  }

  template <std::size_t BlockCount, std::size_t BlockSize>
  void bind_ram_disk(MscRamDisk<BlockCount, BlockSize>& disk) noexcept {
    using Disk = MscRamDisk<BlockCount, BlockSize>;
    unbind();

    const auto ops = detail::MscDeviceOps{
        .ctx = &disk,
        .block_count = [](const void*) noexcept -> std::uint32_t {
          return Disk::block_count();
        },
        .block_size = [](const void*) noexcept -> std::uint16_t {
          return Disk::block_size();
        },
        .is_ready = [](const void* ctx) noexcept -> bool {
          return static_cast<const Disk*>(ctx)->is_ready();
        },
        .is_writable = [](const void* ctx) noexcept -> bool {
          return !static_cast<const Disk*>(ctx)->is_read_only();
        },
        .set_ready =
            [](void* ctx, bool ready) noexcept {
              static_cast<Disk*>(ctx)->set_ready(ready);
            },
        .read10 = [](const void* ctx, std::uint32_t lba, std::uint32_t offset, std::uint8_t* dst,
                     std::uint32_t size) noexcept -> std::int32_t {
          return static_cast<const Disk*>(ctx)->read10(lba, offset, std::span<std::uint8_t>{dst, size});
        },
        .write10 = [](void* ctx, std::uint32_t lba, std::uint32_t offset, const std::uint8_t* src,
                      std::uint32_t size) noexcept -> std::int32_t {
          return static_cast<Disk*>(ctx)->write10(lba, offset, std::span<const std::uint8_t>{src, size});
        },
    };
    detail::register_msc_device(ops);
    bound_ctx_ = &disk;
  }

  void unbind() noexcept {
    if (bound_ctx_ != nullptr) {
      detail::unregister_msc_device(bound_ctx_);
      bound_ctx_ = nullptr;
    }
  }

  [[nodiscard]] bool is_bound() const noexcept { return bound_ctx_ != nullptr; }

 private:
  const void* bound_ctx_ = nullptr;
};

}  // namespace rp2040::usb

#endif

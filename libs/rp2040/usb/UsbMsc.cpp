#include "rp2040/usb/UsbMsc.hpp"

#include <cstddef>
#include <cstdint>

extern "C" {
#include "tusb.h"
}

namespace {

rp2040::usb::detail::MscDeviceOps g_msc_ops{};

void copy_padded(std::uint8_t* dst, std::size_t len, const char* src) noexcept {
  auto i = std::size_t{0u};
  while (i < len && src[i] != '\0') {
    dst[i] = static_cast<std::uint8_t>(src[i]);
    ++i;
  }
  while (i < len) {
    dst[i] = static_cast<std::uint8_t>(' ');
    ++i;
  }
}

}  // namespace

namespace rp2040::usb::detail {

void register_msc_device(const MscDeviceOps& ops) noexcept { g_msc_ops = ops; }

void unregister_msc_device(const void* ctx) noexcept {
  if (g_msc_ops.ctx == ctx) {
    g_msc_ops = {};
  }
}

}  // namespace rp2040::usb::detail

extern "C" {

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8], uint8_t product_id[16], uint8_t product_rev[4]) {
  (void)lun;
  copy_padded(vendor_id, 8u, "Consulat");
  copy_padded(product_id, 16u, "RP2040 RAM Disk");
  copy_padded(product_rev, 4u, "1.0");
}

bool tud_msc_test_unit_ready_cb(uint8_t lun) {
  if (g_msc_ops.ctx == nullptr || g_msc_ops.is_ready == nullptr || !g_msc_ops.is_ready(g_msc_ops.ctx)) {
    tud_msc_set_sense(lun, SCSI_SENSE_NOT_READY, 0x3au, 0x00u);
    return false;
  }
  return true;
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t* block_count, uint16_t* block_size) {
  (void)lun;
  if (g_msc_ops.ctx == nullptr || g_msc_ops.block_count == nullptr || g_msc_ops.block_size == nullptr ||
      (g_msc_ops.is_ready != nullptr && !g_msc_ops.is_ready(g_msc_ops.ctx))) {
    *block_count = 0u;
    *block_size = 0u;
    return;
  }
  *block_count = g_msc_ops.block_count(g_msc_ops.ctx);
  *block_size = g_msc_ops.block_size(g_msc_ops.ctx);
}

bool tud_msc_is_writable_cb(uint8_t lun) {
  (void)lun;
  if (g_msc_ops.ctx == nullptr || g_msc_ops.is_writable == nullptr) {
    return false;
  }
  return g_msc_ops.is_writable(g_msc_ops.ctx);
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power_condition, bool start, bool load_eject) {
  (void)lun;
  (void)power_condition;
  if (load_eject && g_msc_ops.ctx != nullptr && g_msc_ops.set_ready != nullptr) {
    g_msc_ops.set_ready(g_msc_ops.ctx, start);
  }
  return true;
}

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset, void* buffer, uint32_t bufsize) {
  (void)lun;
  if (g_msc_ops.ctx == nullptr || g_msc_ops.read10 == nullptr || buffer == nullptr) {
    return -1;
  }
  return g_msc_ops.read10(g_msc_ops.ctx, lba, offset, static_cast<std::uint8_t*>(buffer), bufsize);
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t bufsize) {
  (void)lun;
  if (g_msc_ops.ctx == nullptr || g_msc_ops.write10 == nullptr || buffer == nullptr) {
    return -1;
  }
  // Write protection is not checked here: TinyUSB asks tud_msc_is_writable_cb() before the data stage and answers
  // DATA PROTECT itself. A negative return from read10/write10 always becomes "medium not present" in TinyUSB 0.18
  // (even for a block past the end of the disk), whatever sense is set here.
  return g_msc_ops.write10(g_msc_ops.ctx, lba, offset, buffer, bufsize);
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16], void* buffer, uint16_t bufsize) {
  (void)buffer;
  (void)bufsize;
  switch (scsi_cmd[0]) {
    case SCSI_CMD_PREVENT_ALLOW_MEDIUM_REMOVAL:
    case SCSI_CMD_START_STOP_UNIT:
      return 0;
    default:
      tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20u, 0x00u);
      return -1;
  }
}

}  // extern "C"

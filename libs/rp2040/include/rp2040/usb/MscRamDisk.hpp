#ifndef CONSULATE_RP2040_USB_MSC_RAM_DISK_HPP
#define CONSULATE_RP2040_USB_MSC_RAM_DISK_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

// Pure C++23 zero-heap FAT12 RAM disk engine backing USB Mass Storage Class (MSC)
// SCSI READ10/WRITE10 transfers. Zero TinyUSB dependency (100% host-testable).

namespace rp2040::usb {

inline constexpr std::string_view kDefaultRamDiskReadme =
    "Consulate RP2040 Bare-Metal USB Mass Storage RAM Disk\r\n"
    "Zero pico-sdk | Zero malloc | Zero printf\r\n"
    "FAT12 volume hosted directly in RP2040 SRAM.\r\n";

template <std::size_t BlockCount = 64u, std::size_t BlockSize = 512u>
class MscRamDisk {
 public:
  static_assert(BlockSize == 512u, "FAT12 MscRamDisk requires 512-byte sectors");
  static_assert(BlockCount >= 16u && BlockCount <= 4084u, "FAT12 MscRamDisk requires 16..4084 sectors");

  static constexpr std::size_t kBlockCount = BlockCount;
  static constexpr std::size_t kBlockSize = BlockSize;
  static constexpr std::size_t kTotalBytes = BlockCount * BlockSize;

  static constexpr std::uint16_t kReservedSectors = 1u;
  static constexpr std::uint8_t kNumFats = 1u;
  static constexpr std::uint16_t kRootEntryCount = 16u;
  static constexpr std::uint16_t kRootDirSectors = 1u;
  static constexpr std::uint16_t kFatSectors =
      static_cast<std::uint16_t>(((((BlockCount + 2u) * 3u + 1u) / 2u) + BlockSize - 1u) / BlockSize);
  static constexpr std::size_t kFatStartSector = kReservedSectors;
  static constexpr std::size_t kRootDirStartSector =
      kReservedSectors + static_cast<std::size_t>(kNumFats) * kFatSectors;
  static constexpr std::size_t kDataStartSector = kRootDirStartSector + kRootDirSectors;
  static constexpr std::size_t kDataClusterCount = BlockCount - kDataStartSector;

  static_assert(kDataClusterCount >= 2u, "MscRamDisk must have at least 2 data clusters");

  constexpr MscRamDisk() noexcept = default;

  // Formats the inline SRAM image as an OS-mountable FAT12 filesystem with a volume label
  // and optional pre-populated root directory file (default: README  TXT).
  void format_fat12(std::string_view volume_label = "CONSULATE", std::string_view readme_name_8_3 = "README  TXT",
                    std::string_view readme_contents = kDefaultRamDiskReadme) noexcept {
    storage_.fill(0u);

    auto* boot = sector_ptr(0u);
    // Jump instruction + OEM name.
    boot[0] = 0xebu;
    boot[1] = 0x3cu;
    boot[2] = 0x90u;
    write_padded_ascii(boot + 3u, 8u, "MSWIN4.1");

    // BIOS Parameter Block (BPB).
    write_le16(boot + 11u, static_cast<std::uint16_t>(BlockSize));   // BPB_BytsPerSec
    boot[13] = 1u;                                                   // BPB_SecPerClus
    write_le16(boot + 14u, kReservedSectors);                        // BPB_RsvdSecCnt
    boot[16] = kNumFats;                                             // BPB_NumFATs
    write_le16(boot + 17u, kRootEntryCount);                         // BPB_RootEntCnt
    write_le16(boot + 19u, static_cast<std::uint16_t>(BlockCount));  // BPB_TotSec16
    boot[21] = 0xf8u;                                                // BPB_Media (fixed disk)
    write_le16(boot + 22u, kFatSectors);                             // BPB_FATSz16
    write_le16(boot + 24u, 1u);                                      // BPB_SecPerTrk
    write_le16(boot + 26u, 1u);                                      // BPB_NumHeads
    write_le32(boot + 28u, 0u);                                      // BPB_HiddSec
    write_le32(boot + 32u, 0u);                                      // BPB_TotSec32

    // Extended Boot Record (FAT12).
    boot[36] = 0x80u;                     // BS_DrvNum
    boot[37] = 0x00u;                     // BS_Reserved1
    boot[38] = 0x29u;                     // BS_BootSig
    write_le32(boot + 39u, 0x20400001u);  // BS_VolID
    const auto boot_label = volume_label.empty() ? std::string_view{"NO NAME"} : volume_label;
    write_padded_ascii(boot + 43u, 11u, boot_label);
    write_padded_ascii(boot + 54u, 8u, "FAT12");
    boot[510] = 0x55u;
    boot[511] = 0xaau;

    // FAT12 table: cluster 0 = media descriptor (0xFF8), cluster 1 = end-of-chain (0xFFF).
    auto* fat = sector_ptr(kFatStartSector);
    write_fat12_entry(fat, 0u, 0x0ff8u);
    write_fat12_entry(fat, 1u, 0x0fffu);

    // Valid FAT date 2026-01-01: ((2026 - 1980) << 9) | (1 << 5) | 1 = 0x5C21.
    constexpr auto kDefaultFatDate = std::uint16_t{0x5c21u};

    // Root directory: omit the 0x08 volume-label entry when volume_label is empty (fatgen103).
    auto* root = sector_ptr(kRootDirStartSector);
    auto next_entry_offset = std::size_t{0u};
    if (!volume_label.empty()) {
      auto* vol_entry = root + next_entry_offset;
      write_padded_ascii(vol_entry, 11u, volume_label);
      vol_entry[11] = 0x08u;                         // ATTR_VOLUME_ID
      write_le16(vol_entry + 24u, kDefaultFatDate);  // DIR_WrtDate
      next_entry_offset += 32u;
    }

    // Optional README file entry (attribute 0x20 archive).
    if (!readme_name_8_3.empty()) {
      const auto max_file_bytes = kDataClusterCount * BlockSize;
      const auto file_size = (readme_contents.size() <= max_file_bytes) ? readme_contents.size() : max_file_bytes;
      const auto clusters_needed = (file_size + BlockSize - 1u) / BlockSize;

      auto* entry = root + next_entry_offset;
      write_padded_ascii(entry, 11u, readme_name_8_3);
      entry[11] = 0x20u;                         // ATTR_ARCHIVE
      write_le16(entry + 16u, kDefaultFatDate);  // DIR_CrtDate
      write_le16(entry + 18u, kDefaultFatDate);  // DIR_LstAccDate
      write_le16(entry + 24u, kDefaultFatDate);  // DIR_WrtDate
      const auto first_cluster = (clusters_needed > 0u) ? std::uint16_t{2u} : std::uint16_t{0u};
      write_le16(entry + 26u, first_cluster);
      write_le32(entry + 28u, static_cast<std::uint32_t>(file_size));

      // Chain contiguous clusters starting at cluster 2 (terminating with 0xFFF).
      for (auto i = std::size_t{0u}; i < clusters_needed; ++i) {
        const auto cluster = static_cast<std::uint16_t>(2u + i);
        const auto next_val =
            (i + 1u < clusters_needed) ? static_cast<std::uint16_t>(cluster + 1u) : std::uint16_t{0x0fffu};
        write_fat12_entry(fat, cluster, next_val);
      }

      // Copy README payload into data clusters starting at kDataStartSector.
      auto* data = sector_ptr(kDataStartSector);
      for (auto i = std::size_t{0u}; i < file_size; ++i) {
        data[i] = static_cast<std::uint8_t>(readme_contents[i]);
      }
    }
  }

  // Services TinyUSB SCSI READ10: reads dst.size() bytes at (lba * BlockSize + offset).
  // Returns bytes read, or -1 if not ready or out of range (overflow-safe in uint64_t).
  [[nodiscard]] std::int32_t read10(std::uint32_t lba, std::uint32_t offset,
                                    std::span<std::uint8_t> dst) const noexcept {
    if (ejected_) {
      return -1;
    }
    const auto byte_offset =
        static_cast<std::uint64_t>(lba) * static_cast<std::uint64_t>(BlockSize) + static_cast<std::uint64_t>(offset);
    const auto length = static_cast<std::uint64_t>(dst.size());
    if (length > kTotalBytes || byte_offset > kTotalBytes - length) {
      return -1;
    }
    const auto start = static_cast<std::size_t>(byte_offset);
    for (auto i = std::size_t{0u}; i < dst.size(); ++i) {
      dst[i] = storage_[start + i];
    }
    ++read_count_;
    return static_cast<std::int32_t>(dst.size());
  }

  // Services TinyUSB SCSI WRITE10: writes src.size() bytes at (lba * BlockSize + offset).
  // Returns bytes written, or -1 if not ready, read-only, or out of range (overflow-safe in uint64_t).
  [[nodiscard]] std::int32_t write10(std::uint32_t lba, std::uint32_t offset,
                                     std::span<const std::uint8_t> src) noexcept {
    if (ejected_ || read_only_) {
      return -1;
    }
    const auto byte_offset =
        static_cast<std::uint64_t>(lba) * static_cast<std::uint64_t>(BlockSize) + static_cast<std::uint64_t>(offset);
    const auto length = static_cast<std::uint64_t>(src.size());
    if (length > kTotalBytes || byte_offset > kTotalBytes - length) {
      return -1;
    }
    const auto start = static_cast<std::size_t>(byte_offset);
    for (auto i = std::size_t{0u}; i < src.size(); ++i) {
      storage_[start + i] = src[i];
    }
    ++write_count_;
    return static_cast<std::int32_t>(src.size());
  }

  void set_read_only(bool read_only) noexcept { read_only_ = read_only; }
  [[nodiscard]] bool is_read_only() const noexcept { return read_only_; }

  void set_ready(bool ready) noexcept { ejected_ = !ready; }
  [[nodiscard]] bool is_ready() const noexcept { return !ejected_; }

  [[nodiscard]] static constexpr std::uint32_t block_count() noexcept { return static_cast<std::uint32_t>(BlockCount); }
  [[nodiscard]] static constexpr std::uint16_t block_size() noexcept { return static_cast<std::uint16_t>(BlockSize); }

  [[nodiscard]] std::uint32_t read_count() const noexcept { return read_count_; }
  [[nodiscard]] std::uint32_t write_count() const noexcept { return write_count_; }

  [[nodiscard]] std::span<const std::uint8_t, kTotalBytes> raw_storage() const noexcept { return storage_; }

 private:
  [[nodiscard]] std::uint8_t* sector_ptr(std::size_t sector) noexcept { return storage_.data() + sector * BlockSize; }

  static void write_le16(std::uint8_t* dst, std::uint16_t value) noexcept {
    dst[0] = static_cast<std::uint8_t>(value & 0xffu);
    dst[1] = static_cast<std::uint8_t>((value >> 8u) & 0xffu);
  }

  static void write_le32(std::uint8_t* dst, std::uint32_t value) noexcept {
    dst[0] = static_cast<std::uint8_t>(value & 0xffu);
    dst[1] = static_cast<std::uint8_t>((value >> 8u) & 0xffu);
    dst[2] = static_cast<std::uint8_t>((value >> 16u) & 0xffu);
    dst[3] = static_cast<std::uint8_t>((value >> 24u) & 0xffu);
  }

  static void write_padded_ascii(std::uint8_t* dst, std::size_t width, std::string_view text) noexcept {
    for (auto i = std::size_t{0u}; i < width; ++i) {
      dst[i] = (i < text.size()) ? static_cast<std::uint8_t>(text[i]) : static_cast<std::uint8_t>(' ');
    }
  }

  static void write_fat12_entry(std::uint8_t* fat, std::uint16_t cluster, std::uint16_t value) noexcept {
    const auto offset = static_cast<std::size_t>(cluster) + (static_cast<std::size_t>(cluster) / 2u);
    const auto val12 = static_cast<std::uint16_t>(value & 0x0fffu);
    if ((cluster & 1u) == 0u) {
      fat[offset] = static_cast<std::uint8_t>(val12 & 0xffu);
      fat[offset + 1u] = static_cast<std::uint8_t>((fat[offset + 1u] & 0xf0u) | ((val12 >> 8u) & 0x0fu));
    } else {
      fat[offset] = static_cast<std::uint8_t>((fat[offset] & 0x0fu) | ((val12 & 0x0fu) << 4u));
      fat[offset + 1u] = static_cast<std::uint8_t>((val12 >> 4u) & 0xffu);
    }
  }

  std::array<std::uint8_t, kTotalBytes> storage_{};
  bool read_only_ = false;
  bool ejected_ = false;  // All-zero default keeps static MscRamDisk instances in .bss (zero Flash cost).
  mutable std::uint32_t read_count_ = 0u;
  std::uint32_t write_count_ = 0u;
};

}  // namespace rp2040::usb

#endif

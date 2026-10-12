#pragma once
//
// Sparse, page-based, byte-addressable memory.
//
// Address space is 32 bits. Storage is allocated lazily in 4 KiB pages so a
// program that touches a handful of pages costs a handful of pages. All
// multi-byte accesses are little-endian, matching the RV32 memory model.
//
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>

namespace rvtune {

enum class MemFault {
  None = 0,
  ReadFault,   // read of an unmapped page
  WriteFault,  // write to an unmapped/read-only region
  Misaligned,  // address not naturally aligned for the access width
};

// Thrown by Memory on a faulting access. The CPU turns this into a Trap.
struct MemTrap {
  MemFault fault;
  uint32_t addr;
};

class Memory {
 public:
  static constexpr uint32_t kPageSize = 4096;
  static constexpr uint32_t kPageMask = kPageSize - 1;
  static constexpr uint32_t kPageShift = 12;

  Memory() = default;
  Memory(const Memory&) = delete;
  Memory& operator=(const Memory&) = delete;

  uint8_t read8(uint32_t addr) const;
  uint16_t read16(uint32_t addr) const;
  uint32_t read32(uint32_t addr) const;

  // Unaligned-safe variant used by the loader for bulk image copies.
  void write_block(uint32_t addr, const uint8_t* data, size_t n);
  void zero_block(uint32_t addr, size_t n);

  void write8(uint32_t addr, uint8_t v);
  void write16(uint32_t addr, uint16_t v);
  void write32(uint32_t addr, uint32_t v);

  bool is_mapped(uint32_t addr) const;

  size_t page_count() const {
    return pages_.size();
  }
  size_t bytes_allocated() const {
    return pages_.size() * kPageSize;
  }

  void clear();

 private:
  uint8_t* find_page(uint32_t addr) const;
  uint8_t* page_or_fault(uint32_t addr, bool create) const;

  mutable std::unordered_map<uint32_t, std::unique_ptr<uint8_t[]>> pages_;
};

}  // namespace rvtune

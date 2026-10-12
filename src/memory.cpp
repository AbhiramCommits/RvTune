#include "rvtune/memory.h"

#include <cstring>

namespace rvtune {

namespace {
[[noreturn]] void fault(MemFault f, uint32_t addr) { throw MemTrap{f, addr}; }
}  // namespace

uint8_t* Memory::find_page(uint32_t addr) const {
  auto it = pages_.find(addr >> kPageShift);
  return it == pages_.end() ? nullptr : it->second.get();
}

uint8_t* Memory::page_or_fault(uint32_t addr, bool create) const {
  uint32_t index = addr >> kPageShift;
  auto it = pages_.find(index);
  if (it != pages_.end()) {
    return it->second.get();
  }
  if (!create) {
    fault(MemFault::ReadFault, addr);
  }
  auto page = std::make_unique<uint8_t[]>(kPageSize);
  std::memset(page.get(), 0, kPageSize);
  uint8_t* raw = page.get();
  pages_.emplace(index, std::move(page));
  return raw;
}

uint8_t Memory::read8(uint32_t addr) const {
  const uint8_t* p = page_or_fault(addr, false);
  return p[addr & kPageMask];
}

uint16_t Memory::read16(uint32_t addr) const {
  if (addr & 1u) fault(MemFault::Misaligned, addr);
  const uint8_t* p = page_or_fault(addr, false);
  uint32_t off = addr & kPageMask;
  uint16_t lo = p[off];
  uint16_t hi = p[off + 1];
  return static_cast<uint16_t>(lo | (hi << 8));
}

uint32_t Memory::read32(uint32_t addr) const {
  if (addr & 3u) fault(MemFault::Misaligned, addr);
  const uint8_t* p = page_or_fault(addr, false);
  uint32_t off = addr & kPageMask;
  return static_cast<uint32_t>(p[off]) | (static_cast<uint32_t>(p[off + 1]) << 8) |
         (static_cast<uint32_t>(p[off + 2]) << 16) |
         (static_cast<uint32_t>(p[off + 3]) << 24);
}

void Memory::write8(uint32_t addr, uint8_t v) {
  uint8_t* p = page_or_fault(addr, true);
  p[addr & kPageMask] = v;
}

void Memory::write16(uint32_t addr, uint16_t v) {
  if (addr & 1u) fault(MemFault::Misaligned, addr);
  uint8_t* p = page_or_fault(addr, true);
  uint32_t off = addr & kPageMask;
  p[off] = static_cast<uint8_t>(v & 0xff);
  p[off + 1] = static_cast<uint8_t>((v >> 8) & 0xff);
}

void Memory::write32(uint32_t addr, uint32_t v) {
  if (addr & 3u) fault(MemFault::Misaligned, addr);
  uint8_t* p = page_or_fault(addr, true);
  uint32_t off = addr & kPageMask;
  p[off] = static_cast<uint8_t>(v & 0xff);
  p[off + 1] = static_cast<uint8_t>((v >> 8) & 0xff);
  p[off + 2] = static_cast<uint8_t>((v >> 16) & 0xff);
  p[off + 3] = static_cast<uint8_t>((v >> 24) & 0xff);
}

void Memory::write_block(uint32_t addr, const uint8_t* data, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    write8(addr + static_cast<uint32_t>(i), data[i]);
  }
}

void Memory::zero_block(uint32_t addr, size_t n) {
  // Materialize pages so .bss is genuinely mapped, then zero them.
  for (size_t i = 0; i < n; ++i) {
    write8(addr + static_cast<uint32_t>(i), 0);
  }
}

bool Memory::is_mapped(uint32_t addr) const { return find_page(addr) != nullptr; }

void Memory::clear() { pages_.clear(); }

}  // namespace rvtune

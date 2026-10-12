#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>

#include "rvtune/cpu.h"
#include "rvtune/decode.h"
#include "rvtune/elf_loader.h"
#include "rvtune/memory.h"

using namespace rvtune;

TEST_CASE("memory: sparse pages are allocated on demand", "[memory]") {
  Memory mem;
  REQUIRE(mem.page_count() == 0);
  mem.write8(0x1000, 0xab);
  REQUIRE(mem.page_count() == 1);
  // Adjacent address in the same page does not allocate a new page.
  mem.write8(0x1001, 0xcd);
  REQUIRE(mem.page_count() == 1);
  // A different page does.
  mem.write8(0x2000, 0x11);
  REQUIRE(mem.page_count() == 2);
  REQUIRE(mem.bytes_allocated() == 2 * Memory::kPageSize);
}

TEST_CASE("memory: little-endian round-trips", "[memory]") {
  Memory mem;
  mem.write32(0x4000, 0x12345678u);
  REQUIRE(mem.read8(0x4000) == 0x78);
  REQUIRE(mem.read8(0x4001) == 0x56);
  REQUIRE(mem.read8(0x4002) == 0x34);
  REQUIRE(mem.read8(0x4003) == 0x12);
  REQUIRE(mem.read32(0x4000) == 0x12345678u);
  REQUIRE(mem.read16(0x4000) == 0x5678u);
}

TEST_CASE("memory: misaligned access raises a fault", "[memory]") {
  Memory mem;
  mem.write8(0x5000, 1);
  try {
    (void)mem.read32(0x5001);
    FAIL("expected a misaligned fault");
  } catch (const MemTrap& t) {
    REQUIRE(t.fault == MemFault::Misaligned);
    REQUIRE(t.addr == 0x5001);
  }
}

TEST_CASE("memory: unmapped read raises a fault", "[memory]") {
  Memory mem;
  try {
    (void)mem.read32(0xdead0000u);
    FAIL("expected a read fault");
  } catch (const MemTrap& t) {
    REQUIRE(t.fault == MemFault::ReadFault);
    REQUIRE(t.addr == 0xdead0000u);
  }
}

TEST_CASE("cpu: reset zeroes registers and hardwires x0", "[cpu]") {
  Memory mem;
  CpuState st;
  st.reset(0x80000000u);
  REQUIRE(st.pc == 0x80000000u);
  REQUIRE(st.regs[0] == 0);
  for (int i = 0; i < 32; ++i) REQUIRE(st.regs[i] == 0);
}

TEST_CASE("decode: scaffold marks unknown words illegal", "[decode]") {
  DecodedInsn d = decode(0x00000000u);
  REQUIRE(d.op == Op::ILLEGAL);
  REQUIRE(std::string(op_mnemonic(d.op)) == "illegal");
}

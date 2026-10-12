#pragma once
//
// Shared test helpers: instruction encoders and a tiny in-memory machine.
//
#include <cstdint>
#include <string>
#include <vector>

#include "rvtune/cpu.h"
#include "rvtune/elf_loader.h"
#include "rvtune/memory.h"

namespace rvt {

inline uint32_t enc_r(uint32_t f7, uint32_t rs2, uint32_t rs1, uint32_t f3, uint32_t rd,
                      uint32_t op) {
  return ((f7 & 0x7f) << 25) | ((rs2 & 0x1f) << 20) | ((rs1 & 0x1f) << 15) | ((f3 & 7) << 12) |
         ((rd & 0x1f) << 7) | (op & 0x7f);
}
inline uint32_t enc_i(int32_t imm, uint32_t rs1, uint32_t f3, uint32_t rd, uint32_t op) {
  return ((static_cast<uint32_t>(imm) & 0xfff) << 20) | ((rs1 & 0x1f) << 15) | ((f3 & 7) << 12) |
         ((rd & 0x1f) << 7) | (op & 0x7f);
}
inline uint32_t enc_s(int32_t imm, uint32_t rs2, uint32_t rs1, uint32_t f3, uint32_t op) {
  uint32_t i = static_cast<uint32_t>(imm) & 0xfff;
  return (((i >> 5) & 0x7f) << 25) | ((rs2 & 0x1f) << 20) | ((rs1 & 0x1f) << 15) |
         ((f3 & 7) << 12) | ((i & 0x1f) << 7) | (op & 0x7f);
}
inline uint32_t enc_b(int32_t imm, uint32_t rs2, uint32_t rs1, uint32_t f3, uint32_t op) {
  uint32_t i = static_cast<uint32_t>(imm) & 0x1fff;
  uint32_t b12 = (i >> 12) & 1, b11 = (i >> 11) & 1;
  uint32_t b10_5 = (i >> 5) & 0x3f, b4_1 = (i >> 1) & 0xf;
  return (b12 << 31) | (b10_5 << 25) | ((rs2 & 0x1f) << 20) | ((rs1 & 0x1f) << 15) |
         ((f3 & 7) << 12) | (b4_1 << 8) | (b11 << 7) | (op & 0x7f);
}
inline uint32_t enc_u(int32_t imm, uint32_t rd, uint32_t op) {
  return ((static_cast<uint32_t>(imm) & 0xfffff) << 12) | ((rd & 0x1f) << 7) | (op & 0x7f);
}
inline uint32_t enc_j(int32_t imm, uint32_t rd, uint32_t op) {
  uint32_t i = static_cast<uint32_t>(imm) & 0x1fffff;
  uint32_t b20 = (i >> 20) & 1, b10_1 = (i >> 1) & 0x3ff;
  uint32_t b11 = (i >> 11) & 1, b19_12 = (i >> 12) & 0xff;
  return (b20 << 31) | (b19_12 << 12) | (b11 << 20) | (b10_1 << 21) | ((rd & 0x1f) << 7) |
         (op & 0x7f);
}

// Common encodings.
inline uint32_t r_addi(uint32_t rd, uint32_t rs1, int32_t imm) {
  return enc_i(imm, rs1, 0, rd, 0x13);
}
inline uint32_t r_lw(uint32_t rd, uint32_t rs1, int32_t imm) {
  return enc_i(imm, rs1, 2, rd, 0x03);
}
inline uint32_t r_sw(uint32_t rs2, uint32_t rs1, int32_t imm) {
  return enc_s(imm, rs2, rs1, 2, 0x23);
}
inline uint32_t r_ecall() {
  return 0x00000073u;
}
inline uint32_t r_ebreak() {
  return 0x00100073u;
}

// A one-instruction-per-step machine over a fresh Memory.
struct Machine {
  rvtune::Memory mem;
  rvtune::Cpu cpu;

  explicit Machine(uint32_t entry = 0x1000) : cpu(mem, entry) {}

  void place(uint32_t addr, uint32_t word) {
    mem.write32(addr, word);
  }
  void place_all(uint32_t addr, const std::vector<uint32_t>& words) {
    for (size_t i = 0; i < words.size(); ++i)
      mem.write32(addr + 4 * static_cast<uint32_t>(i), words[i]);
  }
  void set_reg(int i, uint32_t v) {
    cpu.state().regs[i] = v;
  }
  uint32_t reg(int i) const {
    return i == 0 ? 0u : cpu.state().regs[i];
  }

  void step_n(uint64_t n) {
    for (uint64_t i = 0; i < n && !cpu.halted(); ++i) cpu.step();
  }
  void run(uint64_t max = 1000000) {
    for (uint64_t i = 0; i < max && !cpu.halted(); ++i) cpu.step();
  }
};

// Load a bundled program fixture.  Returns false if the file is missing.
inline bool load_fixture(const std::string& name, rvtune::Memory& mem, rvtune::ElfLoader& elf) {
  std::string path = std::string(RVTUNE_SOURCE_DIR) + "/programs/build/" + name + ".elf";
  std::string err;
  return elf.load_file(path, mem, err);
}

// Run a fixture to completion and return the 32-bit word stored at `symbol`.
inline uint32_t run_fixture_result(const std::string& name, bool& ok) {
  rvtune::Memory mem;
  rvtune::ElfLoader elf;
  if (!load_fixture(name, mem, elf)) {
    ok = false;
    return 0;
  }
  rvtune::Cpu cpu(mem, elf.entry());
  for (const auto& s : elf.symbols())
    if (s.name == "tohost") cpu.set_tohost(s.addr);
  for (uint64_t i = 0; i < 200000000ull && !cpu.halted(); ++i) cpu.step();
  uint32_t addr = 0;
  bool found = false;
  for (const auto& s : elf.symbols()) {
    if (s.name == "result") {
      addr = s.addr;
      found = true;
      break;
    }
  }
  ok = found && cpu.state().trap == rvtune::Trap::Exit;
  return found ? mem.read32(addr) : 0;
}

}  // namespace rvt

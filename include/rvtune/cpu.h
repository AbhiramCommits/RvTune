#pragma once
//
// Architectural CPU state and the execution engine shell.
//
// Step 1 defines the state container. The functional RV32IM interpreter that
// populates it lives in cpu.cpp and is grown in later steps.
//
#include <cstdint>
#include <string>
#include <vector>

#include "rvtune/decode.h"
#include "rvtune/memory.h"

namespace rvtune {

enum class Trap : uint32_t {
  None = 0,
  IllegalInstruction,
  InstructionAddressMisaligned,
  InstructionAccessFault,
  LoadAddressMisaligned,
  LoadAccessFault,
  StoreAddressMisaligned,
  StoreAccessFault,
  EnvironmentCall,
  Breakpoint,
  MaxInstructions,
  Exit,
};

const char* trap_name(Trap t);

struct CpuState {
  uint32_t regs[32] = {0};
  uint32_t pc = 0;
  Trap trap = Trap::None;
  uint32_t trap_value = 0;  // fault address or exit code
  uint64_t insns_retired = 0;

  void reset(uint32_t entry_pc);
};

class Cpu {
public:
  Cpu(Memory& mem, uint32_t entry_pc);

  CpuState& state() { return state_; }
  const CpuState& state() const { return state_; }

  // Execute a single instruction. Returns false once the CPU has halted
  // (Exit / fatal trap / instruction cap).
  bool step();

  bool halted() const { return halted_; }
  void set_max_insns(uint64_t n) { max_insns_ = n; }

private:
  [[maybe_unused]] Memory& mem_;
  CpuState state_;
  bool halted_ = false;
  uint64_t max_insns_ = 0;  // 0 = unlimited
};

}  // namespace rvtune

#pragma once
//
// Architectural CPU state and the functional RV32IM interpreter.
//
#include <cstdint>
#include <string>
#include <unordered_map>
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

// Everything the tracer/timing model needs about the instruction just retired.
struct StepInfo {
  uint64_t seq = 0;
  uint32_t pc = 0;
  uint32_t word = 0;
  DecodedInsn insn;
  uint32_t rs1_val = 0;
  uint32_t rs2_val = 0;
  bool wrote_rd = false;
  uint8_t dest_reg = 0;
  uint32_t dest_val = 0;
  uint32_t next_pc = 0;
  bool branched = false;  // control transfer was taken
  bool is_control = false;  // this instruction is a branch/jump
};

// Deterministic, byte-stable single-line rendering of a retired instruction.
std::string format_trace_line(const StepInfo& s);

class Cpu {
public:
  Cpu(Memory& mem, uint32_t entry_pc);

  CpuState& state() { return state_; }
  const CpuState& state() const { return state_; }
  const StepInfo& last_step() const { return last_step_; }

  // Execute a single instruction. Returns false once the CPU has halted.
  bool step();

  bool halted() const { return halted_; }
  void halt() { halted_ = true; }
  void set_max_insns(uint64_t n) { max_insns_ = n; }

  // riscv-tests convention: a word store to this address halts the machine.
  void set_tohost(uint32_t addr) { tohost_ = addr; has_tohost_ = true; }

  void clear_decode_cache() { decode_cache_.clear(); }

private:
  const DecodedInsn& decode_at(uint32_t pc, uint32_t word);
  void raise(Trap t, uint32_t value);

  Memory& mem_;
  CpuState state_;
  StepInfo last_step_;
  bool halted_ = false;
  uint64_t max_insns_ = 0;  // 0 = unlimited
  uint32_t tohost_ = 0;
  bool has_tohost_ = false;
  std::unordered_map<uint32_t, DecodedInsn> decode_cache_;
};

}  // namespace rvtune

#include "rvtune/cpu.h"

namespace rvtune {

const char* trap_name(Trap t) {
  switch (t) {
    case Trap::None: return "none";
    case Trap::IllegalInstruction: return "illegal-instruction";
    case Trap::InstructionAddressMisaligned: return "instruction-address-misaligned";
    case Trap::InstructionAccessFault: return "instruction-access-fault";
    case Trap::LoadAddressMisaligned: return "load-address-misaligned";
    case Trap::LoadAccessFault: return "load-access-fault";
    case Trap::StoreAddressMisaligned: return "store-address-misaligned";
    case Trap::StoreAccessFault: return "store-access-fault";
    case Trap::EnvironmentCall: return "environment-call";
    case Trap::Breakpoint: return "breakpoint";
    case Trap::MaxInstructions: return "max-instructions";
    case Trap::Exit: return "exit";
  }
  return "unknown";
}

void CpuState::reset(uint32_t entry_pc) {
  for (auto& r : regs) r = 0;
  pc = entry_pc;
  trap = Trap::None;
  trap_value = 0;
  insns_retired = 0;
}

Cpu::Cpu(Memory& mem, uint32_t entry_pc) : mem_(mem) { state_.reset(entry_pc); }

// Execution lands here in step 2. For now the engine reports that it cannot
// retire the instruction, so callers observe an illegal-instruction trap.
bool Cpu::step() {
  state_.trap = Trap::IllegalInstruction;
  state_.trap_value = state_.pc;
  halted_ = true;
  return false;
}

}  // namespace rvtune

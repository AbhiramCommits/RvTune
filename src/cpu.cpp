#include "rvtune/cpu.h"

#include <cstdio>
#include <cstring>

namespace rvtune {

const char* trap_name(Trap t) {
  switch (t) {
    case Trap::None:
      return "none";
    case Trap::IllegalInstruction:
      return "illegal-instruction";
    case Trap::InstructionAddressMisaligned:
      return "instruction-address-misaligned";
    case Trap::InstructionAccessFault:
      return "instruction-access-fault";
    case Trap::LoadAddressMisaligned:
      return "load-address-misaligned";
    case Trap::LoadAccessFault:
      return "load-access-fault";
    case Trap::StoreAddressMisaligned:
      return "store-address-misaligned";
    case Trap::StoreAccessFault:
      return "store-access-fault";
    case Trap::EnvironmentCall:
      return "environment-call";
    case Trap::Breakpoint:
      return "breakpoint";
    case Trap::MaxInstructions:
      return "max-instructions";
    case Trap::Exit:
      return "exit";
  }
  return "unknown";
}

std::string format_trace_line(const StepInfo& s) {
  char operands[192];
  std::snprintf(operands, sizeof operands, "rd=x%u rs1=x%u=0x%08x rs2=x%u=0x%08x imm=%d", s.insn.rd,
                s.insn.rs1, s.rs1_val, s.insn.rs2, s.rs2_val, s.insn.imm);
  char tail[32];
  if (s.wrote_rd) {
    std::snprintf(tail, sizeof tail, "x%u:%08x", s.dest_reg, s.dest_val);
  } else {
    std::snprintf(tail, sizeof tail, "-");
  }
  char line[320];
  std::snprintf(line, sizeof line, "%llu %08x %08x %s %s | %s\n",
                static_cast<unsigned long long>(s.seq), s.pc, s.word, op_mnemonic(s.insn.op),
                operands, tail);
  return std::string(line);
}

void CpuState::reset(uint32_t entry_pc) {
  for (auto& r : regs) r = 0;
  pc = entry_pc;
  trap = Trap::None;
  trap_value = 0;
  insns_retired = 0;
}

Cpu::Cpu(Memory& mem, uint32_t entry_pc) : mem_(mem) {
  state_.reset(entry_pc);
}

const DecodedInsn& Cpu::decode_at(uint32_t pc, uint32_t word) {
  auto it = decode_cache_.find(pc);
  if (it != decode_cache_.end()) return it->second;
  auto res = decode_cache_.emplace(pc, decode(word));
  return res.first->second;
}

void Cpu::raise(Trap t, uint32_t value) {
  state_.trap = t;
  state_.trap_value = value;
  halted_ = true;
}

bool Cpu::step() {
  if (halted_) return false;
  if (max_insns_ != 0 && state_.insns_retired >= max_insns_) {
    raise(Trap::MaxInstructions, state_.pc);
    return false;
  }

  StepInfo info;
  info.seq = state_.insns_retired;
  uint32_t pc = state_.pc;
  info.pc = pc;

  uint32_t word = 0;
  try {
    word = mem_.read32(pc);
  } catch (const MemTrap& t) {
    raise(t.fault == MemFault::Misaligned ? Trap::InstructionAddressMisaligned
                                          : Trap::InstructionAccessFault,
          t.addr);
    last_step_ = info;
    return false;
  }
  info.word = word;

  const DecodedInsn& d = decode_at(pc, word);
  info.insn = d;
  if (d.op == Op::ILLEGAL) {
    raise(Trap::IllegalInstruction, pc);
    // still count as retired for the trace
    state_.insns_retired++;
    info.seq = state_.insns_retired - 1;
    last_step_ = info;
    return true;
  }

  // Snapshot operand values for the trace.
  info.rs1_val = d.rs1 == 0 ? 0 : state_.regs[d.rs1];
  info.rs2_val = d.rs2 == 0 ? 0 : state_.regs[d.rs2];

  auto read_reg = [&](uint32_t i) -> uint32_t { return i == 0 ? 0u : state_.regs[i]; };
  auto write_reg = [&](uint32_t i, uint32_t v) {
    if (i != 0) state_.regs[i] = v;
    info.wrote_rd = true;
    info.dest_reg = static_cast<uint8_t>(i);
    info.dest_val = i == 0 ? 0u : v;
  };

  uint32_t next_pc = pc + 4;
  uint32_t a = info.rs1_val;
  uint32_t b = info.rs2_val;
  uint32_t imm = static_cast<uint32_t>(d.imm);
  bool is_control = false;
  bool branched = false;

  switch (d.op) {
    case Op::LUI:
      write_reg(d.rd, imm);
      break;
    case Op::AUIPC:
      write_reg(d.rd, pc + imm);
      break;
    case Op::JAL: {
      write_reg(d.rd, pc + 4);
      next_pc = pc + imm;
      is_control = true;
      branched = true;
      break;
    }
    case Op::JALR: {
      uint32_t t = (a + imm) & ~1u;
      write_reg(d.rd, pc + 4);
      next_pc = t;
      is_control = true;
      branched = true;
      break;
    }
    case Op::BEQ:
    case Op::BNE:
    case Op::BLT:
    case Op::BGE:
    case Op::BLTU:
    case Op::BGEU: {
      bool take = false;
      switch (d.op) {
        case Op::BEQ:
          take = (a == b);
          break;
        case Op::BNE:
          take = (a != b);
          break;
        case Op::BLT:
          take = (static_cast<int32_t>(a) < static_cast<int32_t>(b));
          break;
        case Op::BGE:
          take = (static_cast<int32_t>(a) >= static_cast<int32_t>(b));
          break;
        case Op::BLTU:
          take = (a < b);
          break;
        case Op::BGEU:
          take = (a >= b);
          break;
        default:
          break;
      }
      is_control = true;
      if (take) {
        next_pc = pc + imm;
        branched = true;
      }
      break;
    }
    case Op::LB:
    case Op::LH:
    case Op::LW:
    case Op::LBU:
    case Op::LHU: {
      uint32_t addr = a + imm;
      try {
        uint32_t v = 0;
        switch (d.op) {
          case Op::LB:
            v = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(mem_.read8(addr))));
            break;
          case Op::LH:
            v = static_cast<uint32_t>(
                static_cast<int32_t>(static_cast<int16_t>(mem_.read16(addr))));
            break;
          case Op::LW:
            v = mem_.read32(addr);
            break;
          case Op::LBU:
            v = mem_.read8(addr);
            break;
          case Op::LHU:
            v = mem_.read16(addr);
            break;
          default:
            break;
        }
        write_reg(d.rd, v);
      } catch (const MemTrap& t) {
        raise(t.fault == MemFault::Misaligned ? Trap::LoadAddressMisaligned : Trap::LoadAccessFault,
              t.addr);
        last_step_ = info;
        state_.insns_retired++;
        return true;
      }
      break;
    }
    case Op::SB:
    case Op::SH:
    case Op::SW: {
      uint32_t addr = a + imm;
      try {
        switch (d.op) {
          case Op::SB:
            mem_.write8(addr, static_cast<uint8_t>(b));
            break;
          case Op::SH:
            mem_.write16(addr, static_cast<uint16_t>(b));
            break;
          case Op::SW:
            mem_.write32(addr, b);
            break;
          default:
            break;
        }
        if (has_tohost_ && d.op == Op::SW && addr == tohost_) {
          // riscv-tests: bit0 set => failure with code value>>1.
          uint32_t v = b;
          raise(Trap::Exit, (v & 1u) ? (v >> 1) : 0u);
          info.wrote_rd = false;
          last_step_ = info;
          state_.insns_retired++;
          return true;
        }
      } catch (const MemTrap& t) {
        raise(
            t.fault == MemFault::Misaligned ? Trap::StoreAddressMisaligned : Trap::StoreAccessFault,
            t.addr);
        last_step_ = info;
        state_.insns_retired++;
        return true;
      }
      break;
    }
    case Op::ADDI:
      write_reg(d.rd, a + imm);
      break;
    case Op::SLTI:
      write_reg(d.rd, (static_cast<int32_t>(a) < d.imm) ? 1u : 0u);
      break;
    case Op::SLTIU:
      write_reg(d.rd, (a < imm) ? 1u : 0u);
      break;
    case Op::XORI:
      write_reg(d.rd, a ^ imm);
      break;
    case Op::ORI:
      write_reg(d.rd, a | imm);
      break;
    case Op::ANDI:
      write_reg(d.rd, a & imm);
      break;
    case Op::SLLI:
      write_reg(d.rd, a << (imm & 0x1f));
      break;
    case Op::SRLI:
      write_reg(d.rd, a >> (imm & 0x1f));
      break;
    case Op::SRAI:
      write_reg(d.rd, static_cast<uint32_t>(static_cast<int32_t>(a) >> (imm & 0x1f)));
      break;
    case Op::ADD:
      write_reg(d.rd, a + b);
      break;
    case Op::SUB:
      write_reg(d.rd, a - b);
      break;
    case Op::SLL:
      write_reg(d.rd, a << (b & 0x1f));
      break;
    case Op::SLT:
      write_reg(d.rd, (static_cast<int32_t>(a) < static_cast<int32_t>(b)) ? 1u : 0u);
      break;
    case Op::SLTU:
      write_reg(d.rd, (a < b) ? 1u : 0u);
      break;
    case Op::XOR:
      write_reg(d.rd, a ^ b);
      break;
    case Op::SRL:
      write_reg(d.rd, a >> (b & 0x1f));
      break;
    case Op::SRA:
      write_reg(d.rd, static_cast<uint32_t>(static_cast<int32_t>(a) >> (b & 0x1f)));
      break;
    case Op::OR:
      write_reg(d.rd, a | b);
      break;
    case Op::AND:
      write_reg(d.rd, a & b);
      break;
    case Op::FENCE:
      break;
    case Op::ECALL: {
      uint32_t a7 = read_reg(17);
      if (a7 == 93) {
        // Termination convention: exit code in a2.
        raise(Trap::Exit, read_reg(12));
        info.wrote_rd = false;
        last_step_ = info;
        state_.insns_retired++;
        return true;
      }
      raise(Trap::EnvironmentCall, a7);
      info.wrote_rd = false;
      last_step_ = info;
      state_.insns_retired++;
      return true;
    }
    case Op::EBREAK:
      raise(Trap::Breakpoint, 0);
      info.wrote_rd = false;
      last_step_ = info;
      state_.insns_retired++;
      return true;
    case Op::MUL:
      write_reg(d.rd, static_cast<uint32_t>(static_cast<uint64_t>(a) * static_cast<uint64_t>(b)));
      break;
    case Op::MULH:
      write_reg(d.rd, static_cast<uint32_t>((static_cast<int64_t>(static_cast<int32_t>(a)) *
                                             static_cast<int64_t>(static_cast<int32_t>(b))) >>
                                            32));
      break;
    case Op::MULHSU:
      write_reg(d.rd, static_cast<uint32_t>((static_cast<int64_t>(static_cast<int32_t>(a)) *
                                             static_cast<int64_t>(static_cast<uint64_t>(b))) >>
                                            32));
      break;
    case Op::MULHU:
      write_reg(d.rd,
                static_cast<uint32_t>((static_cast<uint64_t>(a) * static_cast<uint64_t>(b)) >> 32));
      break;
    case Op::DIV: {
      int32_t sa = static_cast<int32_t>(a);
      int32_t sb = static_cast<int32_t>(b);
      uint32_t r;
      if (sb == 0) {
        r = 0xffffffffu;
      } else if (sa == INT32_MIN && sb == -1) {
        r = static_cast<uint32_t>(INT32_MIN);
      } else {
        r = static_cast<uint32_t>(sa / sb);
      }
      write_reg(d.rd, r);
      break;
    }
    case Op::DIVU:
      write_reg(d.rd, b == 0 ? 0xffffffffu : (a / b));
      break;
    case Op::REM: {
      int32_t sa = static_cast<int32_t>(a);
      int32_t sb = static_cast<int32_t>(b);
      uint32_t r;
      if (sb == 0) {
        r = a;
      } else if (sa == INT32_MIN && sb == -1) {
        r = 0;
      } else {
        r = static_cast<uint32_t>(sa % sb);
      }
      write_reg(d.rd, r);
      break;
    }
    case Op::REMU:
      write_reg(d.rd, b == 0 ? a : (a % b));
      break;
    case Op::ILLEGAL:
    case Op::COUNT:
      raise(Trap::IllegalInstruction, pc);
      last_step_ = info;
      state_.insns_retired++;
      return true;
  }

  info.next_pc = next_pc;
  info.is_control = is_control;
  info.branched = branched;
  state_.pc = next_pc;
  state_.insns_retired++;
  last_step_ = info;
  return true;
}

}  // namespace rvtune

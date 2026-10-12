#include "rvtune/decode.h"

namespace rvtune {

const char* op_mnemonic(Op op) {
  switch (op) {
    case Op::LUI: return "lui";
    case Op::AUIPC: return "auipc";
    case Op::JAL: return "jal";
    case Op::JALR: return "jalr";
    case Op::BEQ: return "beq";
    case Op::BNE: return "bne";
    case Op::BLT: return "blt";
    case Op::BGE: return "bge";
    case Op::BLTU: return "bltu";
    case Op::BGEU: return "bgeu";
    case Op::LB: return "lb";
    case Op::LH: return "lh";
    case Op::LW: return "lw";
    case Op::LBU: return "lbu";
    case Op::LHU: return "lhu";
    case Op::SB: return "sb";
    case Op::SH: return "sh";
    case Op::SW: return "sw";
    case Op::ADDI: return "addi";
    case Op::SLTI: return "slti";
    case Op::SLTIU: return "sltiu";
    case Op::XORI: return "xori";
    case Op::ORI: return "ori";
    case Op::ANDI: return "andi";
    case Op::SLLI: return "slli";
    case Op::SRLI: return "srli";
    case Op::SRAI: return "srai";
    case Op::ADD: return "add";
    case Op::SUB: return "sub";
    case Op::SLL: return "sll";
    case Op::SLT: return "slt";
    case Op::SLTU: return "sltu";
    case Op::XOR: return "xor";
    case Op::SRL: return "srl";
    case Op::SRA: return "sra";
    case Op::OR: return "or";
    case Op::AND: return "and";
    case Op::FENCE: return "fence";
    case Op::ECALL: return "ecall";
    case Op::EBREAK: return "ebreak";
    case Op::MUL: return "mul";
    case Op::MULH: return "mulh";
    case Op::MULHSU: return "mulhsu";
    case Op::MULHU: return "mulhu";
    case Op::DIV: return "div";
    case Op::DIVU: return "divu";
    case Op::REM: return "rem";
    case Op::REMU: return "remu";
    case Op::ILLEGAL:
    case Op::COUNT: return "illegal";
  }
  return "illegal";
}

OpCategory op_category(Op op) {
  switch (op) {
    case Op::MUL:
    case Op::MULH:
    case Op::MULHSU:
    case Op::MULHU:
    case Op::DIV:
    case Op::DIVU:
    case Op::REM:
    case Op::REMU:
      return OpCategory::MulDiv;
    case Op::LB:
    case Op::LH:
    case Op::LW:
    case Op::LBU:
    case Op::LHU:
      return OpCategory::Load;
    case Op::SB:
    case Op::SH:
    case Op::SW:
      return OpCategory::Store;
    case Op::BEQ:
    case Op::BNE:
    case Op::BLT:
    case Op::BGE:
    case Op::BLTU:
    case Op::BGEU:
      return OpCategory::Branch;
    case Op::JAL:
    case Op::JALR:
      return OpCategory::Jump;
    case Op::FENCE:
    case Op::ECALL:
    case Op::EBREAK:
      return OpCategory::System;
    case Op::ILLEGAL:
    case Op::COUNT:
      return OpCategory::System;
    default:
      return OpCategory::ALU;
  }
}

const char* category_name(OpCategory cat) {
  switch (cat) {
    case OpCategory::ALU: return "alu";
    case OpCategory::MulDiv: return "muldiv";
    case OpCategory::Load: return "load";
    case OpCategory::Store: return "store";
    case OpCategory::Branch: return "branch";
    case OpCategory::Jump: return "jump";
    case OpCategory::System: return "system";
    case OpCategory::Count: return "count";
  }
  return "unknown";
}

// Full decoder is implemented in step 2 of the build; this scaffold returns
// an illegal instruction so the loader/tracer plumbing can be exercised.
DecodedInsn decode(uint32_t word) {
  DecodedInsn d;
  d.raw = word;
  d.op = Op::ILLEGAL;
  return d;
}

}  // namespace rvtune

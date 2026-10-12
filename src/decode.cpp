#include "rvtune/decode.h"

namespace rvtune {

const char* op_mnemonic(Op op) {
  switch (op) {
    case Op::LUI:
      return "lui";
    case Op::AUIPC:
      return "auipc";
    case Op::JAL:
      return "jal";
    case Op::JALR:
      return "jalr";
    case Op::BEQ:
      return "beq";
    case Op::BNE:
      return "bne";
    case Op::BLT:
      return "blt";
    case Op::BGE:
      return "bge";
    case Op::BLTU:
      return "bltu";
    case Op::BGEU:
      return "bgeu";
    case Op::LB:
      return "lb";
    case Op::LH:
      return "lh";
    case Op::LW:
      return "lw";
    case Op::LBU:
      return "lbu";
    case Op::LHU:
      return "lhu";
    case Op::SB:
      return "sb";
    case Op::SH:
      return "sh";
    case Op::SW:
      return "sw";
    case Op::ADDI:
      return "addi";
    case Op::SLTI:
      return "slti";
    case Op::SLTIU:
      return "sltiu";
    case Op::XORI:
      return "xori";
    case Op::ORI:
      return "ori";
    case Op::ANDI:
      return "andi";
    case Op::SLLI:
      return "slli";
    case Op::SRLI:
      return "srli";
    case Op::SRAI:
      return "srai";
    case Op::ADD:
      return "add";
    case Op::SUB:
      return "sub";
    case Op::SLL:
      return "sll";
    case Op::SLT:
      return "slt";
    case Op::SLTU:
      return "sltu";
    case Op::XOR:
      return "xor";
    case Op::SRL:
      return "srl";
    case Op::SRA:
      return "sra";
    case Op::OR:
      return "or";
    case Op::AND:
      return "and";
    case Op::FENCE:
      return "fence";
    case Op::ECALL:
      return "ecall";
    case Op::EBREAK:
      return "ebreak";
    case Op::MUL:
      return "mul";
    case Op::MULH:
      return "mulh";
    case Op::MULHSU:
      return "mulhsu";
    case Op::MULHU:
      return "mulhu";
    case Op::DIV:
      return "div";
    case Op::DIVU:
      return "divu";
    case Op::REM:
      return "rem";
    case Op::REMU:
      return "remu";
    case Op::ILLEGAL:
    case Op::COUNT:
      return "illegal";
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
    case Op::ILLEGAL:
    case Op::COUNT:
      return OpCategory::System;
    default:
      return OpCategory::ALU;
  }
}

const char* category_name(OpCategory cat) {
  switch (cat) {
    case OpCategory::ALU:
      return "alu";
    case OpCategory::MulDiv:
      return "muldiv";
    case OpCategory::Load:
      return "load";
    case OpCategory::Store:
      return "store";
    case OpCategory::Branch:
      return "branch";
    case OpCategory::Jump:
      return "jump";
    case OpCategory::System:
      return "system";
    case OpCategory::Count:
      return "count";
  }
  return "unknown";
}

bool op_uses_rs1(Op op) {
  switch (op) {
    case Op::LUI:
    case Op::AUIPC:
    case Op::JAL:
    case Op::ECALL:
    case Op::EBREAK:
    case Op::FENCE:
    case Op::ILLEGAL:
    case Op::COUNT:
      return false;
    default:
      return true;
  }
}

bool op_uses_rs2(Op op) {
  switch (op) {
    case Op::ADD:
    case Op::SUB:
    case Op::SLL:
    case Op::SLT:
    case Op::SLTU:
    case Op::XOR:
    case Op::SRL:
    case Op::SRA:
    case Op::OR:
    case Op::AND:
    case Op::MUL:
    case Op::MULH:
    case Op::MULHSU:
    case Op::MULHU:
    case Op::DIV:
    case Op::DIVU:
    case Op::REM:
    case Op::REMU:
    case Op::BEQ:
    case Op::BNE:
    case Op::BLT:
    case Op::BGE:
    case Op::BLTU:
    case Op::BGEU:
    case Op::SB:
    case Op::SH:
    case Op::SW:
      return true;
    default:
      return false;
  }
}

bool op_writes_rd(Op op) {
  switch (op) {
    case Op::SB:
    case Op::SH:
    case Op::SW:
    case Op::BEQ:
    case Op::BNE:
    case Op::BLT:
    case Op::BGE:
    case Op::BLTU:
    case Op::BGEU:
    case Op::ECALL:
    case Op::EBREAK:
    case Op::FENCE:
    case Op::ILLEGAL:
    case Op::COUNT:
      return false;
    default:
      return true;
  }
}

bool op_is_load(Op op) {
  switch (op) {
    case Op::LB:
    case Op::LH:
    case Op::LW:
    case Op::LBU:
    case Op::LHU:
      return true;
    default:
      return false;
  }
}

bool op_is_store(Op op) {
  switch (op) {
    case Op::SB:
    case Op::SH:
    case Op::SW:
      return true;
    default:
      return false;
  }
}

bool op_is_branch(Op op) {
  switch (op) {
    case Op::BEQ:
    case Op::BNE:
    case Op::BLT:
    case Op::BGE:
    case Op::BLTU:
    case Op::BGEU:
      return true;
    default:
      return false;
  }
}

bool op_is_jump(Op op) {
  return op == Op::JAL || op == Op::JALR;
}

namespace {

// Sign-extend the low `bits` bits of v to 32 bits.
inline int32_t sext(uint32_t v, int bits) {
  uint32_t sign = 1u << (bits - 1);
  uint32_t mask = (bits == 32) ? 0xffffffffu : ((1u << bits) - 1);
  v &= mask;
  return static_cast<int32_t>((v ^ sign) - sign);
}

inline int32_t imm_i(uint32_t w) {
  return static_cast<int32_t>(w) >> 20;
}

inline int32_t imm_s(uint32_t w) {
  uint32_t v = ((w >> 25) << 5) | ((w >> 7) & 0x1f);
  return sext(v, 12);
}

inline int32_t imm_b(uint32_t w) {
  uint32_t v = ((w >> 31) << 12) | (((w >> 7) & 1) << 11) | (((w >> 25) & 0x3f) << 5) |
               (((w >> 8) & 0xf) << 1);
  return sext(v, 13);
}

inline int32_t imm_u(uint32_t w) {
  return static_cast<int32_t>(w & 0xfffff000u);
}

inline int32_t imm_j(uint32_t w) {
  uint32_t v = ((w >> 31) << 20) | (((w >> 12) & 0xff) << 12) | (((w >> 20) & 1) << 11) |
               (((w >> 21) & 0x3ff) << 1);
  return sext(v, 21);
}

}  // namespace

DecodedInsn decode(uint32_t w) {
  DecodedInsn d;
  d.raw = w;
  d.rd = (w >> 7) & 0x1f;
  d.rs1 = (w >> 15) & 0x1f;
  d.rs2 = (w >> 20) & 0x1f;
  uint32_t funct3 = (w >> 12) & 0x7;
  uint32_t funct7 = (w >> 25) & 0x7f;
  uint32_t opcode = w & 0x7f;

  switch (opcode) {
    case 0x37:  // LUI
      d.op = Op::LUI;
      d.imm = imm_u(w);
      return d;
    case 0x17:  // AUIPC
      d.op = Op::AUIPC;
      d.imm = imm_u(w);
      return d;
    case 0x6f:  // JAL
      d.op = Op::JAL;
      d.imm = imm_j(w);
      return d;
    case 0x67:  // JALR
      if (funct3 != 0) break;
      d.op = Op::JALR;
      d.imm = imm_i(w);
      return d;
    case 0x63:  // BRANCH
      d.imm = imm_b(w);
      switch (funct3) {
        case 0:
          d.op = Op::BEQ;
          return d;
        case 1:
          d.op = Op::BNE;
          return d;
        case 4:
          d.op = Op::BLT;
          return d;
        case 5:
          d.op = Op::BGE;
          return d;
        case 6:
          d.op = Op::BLTU;
          return d;
        case 7:
          d.op = Op::BGEU;
          return d;
      }
      break;
    case 0x03:  // LOAD
      d.imm = imm_i(w);
      switch (funct3) {
        case 0:
          d.op = Op::LB;
          return d;
        case 1:
          d.op = Op::LH;
          return d;
        case 2:
          d.op = Op::LW;
          return d;
        case 4:
          d.op = Op::LBU;
          return d;
        case 5:
          d.op = Op::LHU;
          return d;
      }
      break;
    case 0x23:  // STORE
      d.imm = imm_s(w);
      switch (funct3) {
        case 0:
          d.op = Op::SB;
          return d;
        case 1:
          d.op = Op::SH;
          return d;
        case 2:
          d.op = Op::SW;
          return d;
      }
      break;
    case 0x13:  // OP-IMM
      d.imm = imm_i(w);
      switch (funct3) {
        case 0:
          d.op = Op::ADDI;
          return d;
        case 2:
          d.op = Op::SLTI;
          return d;
        case 3:
          d.op = Op::SLTIU;
          return d;
        case 4:
          d.op = Op::XORI;
          return d;
        case 6:
          d.op = Op::ORI;
          return d;
        case 7:
          d.op = Op::ANDI;
          return d;
        case 1:  // SLLI: funct7 must be 0
          if (funct7 != 0) break;
          d.op = Op::SLLI;
          d.imm = static_cast<int32_t>(d.rs2);
          return d;
        case 5:  // SRLI / SRAI
          if (funct7 == 0x00) {
            d.op = Op::SRLI;
            d.imm = static_cast<int32_t>(d.rs2);
            return d;
          }
          if (funct7 == 0x20) {
            d.op = Op::SRAI;
            d.imm = static_cast<int32_t>(d.rs2);
            return d;
          }
          break;
      }
      break;
    case 0x33:  // OP / OP-M
      if (funct7 == 0x01) {
        switch (funct3) {
          case 0:
            d.op = Op::MUL;
            return d;
          case 1:
            d.op = Op::MULH;
            return d;
          case 2:
            d.op = Op::MULHSU;
            return d;
          case 3:
            d.op = Op::MULHU;
            return d;
          case 4:
            d.op = Op::DIV;
            return d;
          case 5:
            d.op = Op::DIVU;
            return d;
          case 6:
            d.op = Op::REM;
            return d;
          case 7:
            d.op = Op::REMU;
            return d;
        }
        break;
      }
      if (funct7 == 0x00) {
        switch (funct3) {
          case 0:
            d.op = Op::ADD;
            return d;
          case 1:
            d.op = Op::SLL;
            return d;
          case 2:
            d.op = Op::SLT;
            return d;
          case 3:
            d.op = Op::SLTU;
            return d;
          case 4:
            d.op = Op::XOR;
            return d;
          case 5:
            d.op = Op::SRL;
            return d;
          case 6:
            d.op = Op::OR;
            return d;
          case 7:
            d.op = Op::AND;
            return d;
        }
        break;
      }
      if (funct7 == 0x20) {
        switch (funct3) {
          case 0:
            d.op = Op::SUB;
            return d;
          case 5:
            d.op = Op::SRA;
            return d;
        }
        break;
      }
      break;
    case 0x0f:  // FENCE / FENCE.I -> modeled as a no-op fence
      if (funct3 == 0 || funct3 == 1) {
        d.op = Op::FENCE;
        return d;
      }
      break;
    case 0x73:  // SYSTEM
      if (funct3 == 0 && d.rd == 0 && d.rs1 == 0 && funct7 == 0) {
        uint32_t imm12 = (w >> 20) & 0xfff;
        if (imm12 == 0) {
          d.op = Op::ECALL;
          return d;
        }
        if (imm12 == 1) {
          d.op = Op::EBREAK;
          return d;
        }
      }
      break;
    default:
      break;
  }
  d.op = Op::ILLEGAL;
  return d;
}

}  // namespace rvtune

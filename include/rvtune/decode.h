#pragma once
//
// RV32IM instruction decoding.
//
#include <cstdint>

namespace rvtune {

enum class Op : uint16_t {
  ILLEGAL = 0,
  // RV32I
  LUI,
  AUIPC,
  JAL,
  JALR,
  BEQ,
  BNE,
  BLT,
  BGE,
  BLTU,
  BGEU,
  LB,
  LH,
  LW,
  LBU,
  LHU,
  SB,
  SH,
  SW,
  ADDI,
  SLTI,
  SLTIU,
  XORI,
  ORI,
  ANDI,
  SLLI,
  SRLI,
  SRAI,
  ADD,
  SUB,
  SLL,
  SLT,
  SLTU,
  XOR,
  SRL,
  SRA,
  OR,
  AND,
  FENCE,
  ECALL,
  EBREAK,
  // RV32M
  MUL,
  MULH,
  MULHSU,
  MULHU,
  DIV,
  DIVU,
  REM,
  REMU,
  COUNT
};

enum class OpCategory : uint8_t { ALU = 0, MulDiv, Load, Store, Branch, Jump, System, Count };

struct DecodedInsn {
  Op op = Op::ILLEGAL;
  uint32_t rd = 0;
  uint32_t rs1 = 0;
  uint32_t rs2 = 0;
  int32_t imm = 0;
  uint32_t raw = 0;
};

const char* op_mnemonic(Op op);
const char* category_name(OpCategory cat);
OpCategory op_category(Op op);

// Operand usage, used by the timing model to build the dependency graph.
bool op_uses_rs1(Op op);
bool op_uses_rs2(Op op);
bool op_writes_rd(Op op);
bool op_is_load(Op op);
bool op_is_store(Op op);
bool op_is_branch(Op op);
bool op_is_jump(Op op);

// Decode a 32-bit instruction word. Illegal encodings map to Op::ILLEGAL.
DecodedInsn decode(uint32_t word);

}  // namespace rvtune

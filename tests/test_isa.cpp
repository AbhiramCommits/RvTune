#include <catch2/catch_test_macros.hpp>
#include <cstdint>

#include "helpers.h"
#include "rvtune/cpu.h"
#include "rvtune/decode.h"

using namespace rvtune;

// ---------------------------------------------------------------------------
// Instruction semantics
// ---------------------------------------------------------------------------

TEST_CASE("ADDI sign-extends a negative immediate", "[isa][i]") {
  rvt::Machine m;
  m.set_reg(1, 5);
  m.place(0x1000, rvt::enc_i(-1, 1, 0, 2, 0x13));  // addi x2, x1, -1
  m.step_n(1);
  REQUIRE(m.reg(2) == 4u);
  m.place(0x1004, rvt::enc_i(-2048, 0, 0, 3, 0x13));  // addi x3, x0, -2048
  m.step_n(1);
  REQUIRE(m.reg(3) == 0xfffff800u);
}

TEST_CASE("ADD/SUB wrap modulo 2^32", "[isa][r]") {
  rvt::Machine m;
  m.set_reg(1, 0xffffffffu);
  m.set_reg(2, 0);
  m.place(0x1000, rvt::enc_r(0x00, 2, 1, 0, 3, 0x33));  // add x3,x1,x2
  m.step_n(1);
  REQUIRE(m.reg(3) == 0xffffffffu);
  m.place(0x1004, rvt::enc_r(0x20, 2, 1, 0, 4, 0x33));  // sub x4,x1,x2
  m.step_n(1);
  REQUIRE(m.reg(4) == 0xffffffffu);
}

TEST_CASE("SLTI is signed, SLTIU is unsigned", "[isa][i]") {
  rvt::Machine m;
  m.set_reg(1, 0xffffffffu);                      // -1 signed, 4294967295 unsigned
  m.place(0x1000, rvt::enc_i(1, 1, 2, 2, 0x13));  // slti x2,x1,1
  m.step_n(1);
  REQUIRE(m.reg(2) == 1u);                        // -1 < 1 signed
  m.place(0x1004, rvt::enc_i(1, 1, 3, 3, 0x13));  // sltiu x3,x1,1
  m.step_n(1);
  REQUIRE(m.reg(3) == 0u);  // 4294967295 < 1 unsigned is false
}

TEST_CASE("SLT/SLTU signedness", "[isa][r]") {
  rvt::Machine m;
  m.set_reg(1, 0xffffffffu);
  m.set_reg(2, 1);
  m.place(0x1000, rvt::enc_r(0, 2, 1, 2, 3, 0x33));  // slt x3,x1,x2
  m.step_n(1);
  REQUIRE(m.reg(3) == 1u);
  m.place(0x1004, rvt::enc_r(0, 2, 1, 3, 4, 0x33));  // sltu x4,x1,x2
  m.step_n(1);
  REQUIRE(m.reg(4) == 0u);
}

TEST_CASE("LUI and AUIPC build upper immediates", "[isa][u]") {
  rvt::Machine m(0x1000);
  m.place(0x1000, rvt::enc_u(0x12345, 5, 0x37));  // lui x5, 0x12345
  m.place(0x1004, rvt::enc_u(0x00001, 6, 0x17));  // auipc x6, 1 -> pc(0x1004)+0x1000
  m.step_n(1);
  REQUIRE(m.reg(5) == 0x12345000u);
  m.step_n(1);
  REQUIRE(m.reg(6) == 0x2004u);
}

TEST_CASE("XORI/ORI/ANDI", "[isa][i]") {
  rvt::Machine m;
  m.set_reg(1, 0x0f0f0f0fu);
  m.place(0x1000, rvt::enc_i(0xff, 1, 4, 2, 0x13));   // xori x2,x1,0xff
  m.place(0x1004, rvt::enc_i(0x00f, 1, 6, 3, 0x13));  // ori
  m.place(0x1008, rvt::enc_i(0x0ff, 1, 7, 4, 0x13));  // andi
  m.step_n(3);
  REQUIRE(m.reg(2) == (0x0f0f0f0fu ^ 0x0ffu));
  REQUIRE(m.reg(3) == (0x0f0f0f0fu | 0x00fu));
  REQUIRE(m.reg(4) == (0x0f0f0f0fu & 0x0ffu));
}

TEST_CASE("SLLI/SRLI/SRAI shift amounts", "[isa][shift]") {
  rvt::Machine m;
  m.set_reg(1, 0x80000001u);
  m.place(0x1000, rvt::enc_i(4, 1, 1, 2, 0x13));                // slli x2,x1,4
  m.place(0x1004, rvt::enc_i(4, 1, 5, 3, 0x13));                // srli x3,x1,4
  m.place(0x1008, rvt::enc_i((0x20 << 5) | 4, 1, 5, 4, 0x13));  // srai x4,x1,4
  m.step_n(3);
  REQUIRE(m.reg(2) == 0x00000010u);
  REQUIRE(m.reg(3) == 0x08000000u);
  REQUIRE(m.reg(4) == 0xf8000000u);  // arithmetic shift keeps the sign
}

TEST_CASE("SRL vs SRA on a negative value", "[isa][r]") {
  rvt::Machine m;
  m.set_reg(1, 0x80000000u);
  m.set_reg(2, 4);
  m.place(0x1000, rvt::enc_r(0x00, 2, 1, 5, 3, 0x33));  // srl
  m.place(0x1004, rvt::enc_r(0x20, 2, 1, 5, 4, 0x33));  // sra
  m.step_n(2);
  REQUIRE(m.reg(3) == 0x08000000u);
  REQUIRE(m.reg(4) == 0xf8000000u);
}

TEST_CASE("JAL links and jumps", "[isa][jump]") {
  rvt::Machine m(0x1000);
  m.place(0x1000, rvt::enc_j(8, 1, 0x6f));  // jal x1, +8
  m.step_n(1);
  REQUIRE(m.reg(1) == 0x1004u);
  REQUIRE(m.cpu.state().pc == 0x1008u);
}

TEST_CASE("JALR clears the low bit and links", "[isa][jump]") {
  rvt::Machine m(0x1000);
  m.set_reg(2, 0x2001u);
  m.place(0x1000, rvt::enc_i(0, 2, 0, 1, 0x67));  // jalr x1, x2, 0
  m.step_n(1);
  REQUIRE(m.reg(1) == 0x1004u);
  REQUIRE(m.cpu.state().pc == 0x2000u);
}

TEST_CASE("Branches: beq/bne taken and not taken", "[isa][branch]") {
  rvt::Machine m(0x1000);
  m.set_reg(1, 7);
  m.set_reg(2, 7);
  m.place(0x1000, rvt::enc_b(12, 2, 1, 0, 0x63));  // beq x1,x2,+12 -> take
  m.step_n(1);
  REQUIRE(m.cpu.state().pc == 0x100cu);

  rvt::Machine m2(0x1000);
  m2.set_reg(1, 7);
  m2.set_reg(2, 8);
  m2.place(0x1000, rvt::enc_b(12, 2, 1, 0, 0x63));  // beq, not taken
  m2.step_n(1);
  REQUIRE(m2.cpu.state().pc == 0x1004u);

  rvt::Machine m3(0x1000);
  m3.set_reg(1, 7);
  m3.set_reg(2, 8);
  m3.place(0x1000, rvt::enc_b(12, 2, 1, 1, 0x63));  // bne x1,x2 -> take
  m3.step_n(1);
  REQUIRE(m3.cpu.state().pc == 0x100cu);
}

TEST_CASE("BLT/BGE use signed comparison", "[isa][branch]") {
  rvt::Machine m(0x1000);
  m.set_reg(1, 0xffffffffu);  // -1
  m.set_reg(2, 1);
  m.place(0x1000, rvt::enc_b(8, 2, 1, 4, 0x63));  // blt x1,x2 -> take
  m.step_n(1);
  REQUIRE(m.cpu.state().pc == 0x1008u);

  rvt::Machine m2(0x1000);
  m2.set_reg(1, 0xffffffffu);
  m2.set_reg(2, 1);
  m2.place(0x1000, rvt::enc_b(8, 2, 1, 7, 0x63));  // bgeu x1,x2 -> take (unsigned -1 large)
  m2.step_n(1);
  REQUIRE(m2.cpu.state().pc == 0x1008u);
}

TEST_CASE("BLTU/BGEU use unsigned comparison", "[isa][branch]") {
  rvt::Machine m(0x1000);
  m.set_reg(1, 0xffffffffu);
  m.set_reg(2, 1);
  m.place(0x1000, rvt::enc_b(8, 2, 1, 6, 0x63));  // bltu x1,x2 -> not taken
  m.step_n(1);
  REQUIRE(m.cpu.state().pc == 0x1004u);
}

TEST_CASE("Loads sign/zero extend correctly", "[isa][load]") {
  rvt::Machine m;
  m.mem.write8(0x2000, 0x80);
  m.mem.write16(0x2004, 0x8001);
  m.mem.write32(0x2008, 0xdeadbeefu);
  m.set_reg(2, 0x2000);
  uint32_t base = 0x1000;
  m.place(base + 0, rvt::enc_i(0, 2, 0, 3, 0x03));   // lb x3, 0(x2)
  m.place(base + 4, rvt::enc_i(0, 2, 4, 4, 0x03));   // lbu x4, 0(x2)
  m.place(base + 8, rvt::enc_i(4, 2, 1, 5, 0x03));   // lh x5, 4(x2)
  m.place(base + 12, rvt::enc_i(4, 2, 5, 6, 0x03));  // lhu x6, 4(x2)
  m.place(base + 16, rvt::enc_i(8, 2, 2, 7, 0x03));  // lw x7, 8(x2)
  m.step_n(5);
  REQUIRE(m.reg(3) == 0xffffff80u);
  REQUIRE(m.reg(4) == 0x00000080u);
  REQUIRE(m.reg(5) == 0xffff8001u);
  REQUIRE(m.reg(6) == 0x00008001u);
  REQUIRE(m.reg(7) == 0xdeadbeefu);
}

TEST_CASE("Stores write the low bytes little-endian", "[isa][store]") {
  rvt::Machine m;
  m.set_reg(1, 0x12345678u);
  m.set_reg(2, 0x3000);
  uint32_t base = 0x1000;
  m.place(base + 0, rvt::enc_s(0, 1, 2, 0, 0x23));  // sb x1, 0(x2)
  m.place(base + 4, rvt::enc_s(0, 1, 2, 1, 0x23));  // sh x1, 0(x2)
  m.place(base + 8, rvt::enc_s(0, 1, 2, 2, 0x23));  // sw x1, 0(x2)
  m.step_n(3);
  REQUIRE(m.mem.read32(0x3000) == 0x12345678u);
  REQUIRE(m.mem.read8(0x3000) == 0x78);
  REQUIRE(m.mem.read16(0x3000) == 0x5678u);
}

TEST_CASE("MUL returns the low 32 bits", "[isa][m]") {
  rvt::Machine m;
  m.set_reg(1, 0xffffffffu);  // -1
  m.set_reg(2, 0xffffffffu);
  m.place(0x1000, rvt::enc_r(0x01, 2, 1, 0, 3, 0x33));  // mul x3,x1,x2
  m.step_n(1);
  REQUIRE(m.reg(3) == 1u);
}

TEST_CASE("MULH signed high part", "[isa][m]") {
  rvt::Machine m;
  m.set_reg(1, 0xffffffffu);                            // -1
  m.set_reg(2, 0x80000000u);                            // INT_MIN
  m.place(0x1000, rvt::enc_r(0x01, 2, 1, 1, 3, 0x33));  // mulh x3,x1,x2
  m.step_n(1);
  // (-1 * INT_MIN) >> 32 == 0
  REQUIRE(m.reg(3) == 0u);

  rvt::Machine m2;
  m2.set_reg(1, 0x80000000u);
  m2.set_reg(2, 0x80000000u);
  m2.place(0x1000, rvt::enc_r(0x01, 2, 1, 1, 3, 0x33));
  m2.step_n(1);
  // INT_MIN*INT_MIN = 2^62 -> high 32 bits = 0x40000000
  REQUIRE(m2.reg(3) == 0x40000000u);
}

TEST_CASE("MULHSU / MULHU high parts", "[isa][m]") {
  rvt::Machine m;
  m.set_reg(1, 0xffffffffu);                            // signed -1
  m.set_reg(2, 0xffffffffu);                            // unsigned large
  m.place(0x1000, rvt::enc_r(0x01, 2, 1, 2, 3, 0x33));  // mulhsu
  m.place(0x1004, rvt::enc_r(0x01, 2, 1, 3, 4, 0x33));  // mulhu
  m.step_n(2);
  // signed -1 * 0xffffffff = -(2^32-1) = 0xffffffff00000001 -> high = 0xffffffff
  REQUIRE(m.reg(3) == 0xffffffffu);
  // 0xffffffff * 0xffffffff = 0xfffffffe00000001 -> high = 0xfffffffe
  REQUIRE(m.reg(4) == 0xfffffffeu);
}

TEST_CASE("DIV signed with truncation toward zero", "[isa][m]") {
  rvt::Machine m;
  m.set_reg(1, static_cast<uint32_t>(-7));
  m.set_reg(2, 2);
  m.place(0x1000, rvt::enc_r(0x01, 2, 1, 4, 3, 0x33));  // div
  m.step_n(1);
  REQUIRE(m.reg(3) == static_cast<uint32_t>(-3));
}

TEST_CASE("DIV by zero returns -1", "[isa][m]") {
  rvt::Machine m;
  m.set_reg(1, 42);
  m.set_reg(2, 0);
  m.place(0x1000, rvt::enc_r(0x01, 2, 1, 4, 3, 0x33));  // div
  m.step_n(1);
  REQUIRE(m.reg(3) == 0xffffffffu);
}

TEST_CASE("DIV overflow INT_MIN / -1 returns INT_MIN", "[isa][m]") {
  rvt::Machine m;
  m.set_reg(1, 0x80000000u);
  m.set_reg(2, 0xffffffffu);
  m.place(0x1000, rvt::enc_r(0x01, 2, 1, 4, 3, 0x33));  // div
  m.step_n(1);
  REQUIRE(m.reg(3) == 0x80000000u);
}

TEST_CASE("DIVU by zero returns 2^32-1", "[isa][m]") {
  rvt::Machine m;
  m.set_reg(1, 5);
  m.set_reg(2, 0);
  m.place(0x1000, rvt::enc_r(0x01, 2, 1, 5, 3, 0x33));  // divu
  m.step_n(1);
  REQUIRE(m.reg(3) == 0xffffffffu);
}

TEST_CASE("REM / REMU semantics", "[isa][m]") {
  rvt::Machine m;
  m.set_reg(1, static_cast<uint32_t>(-7));
  m.set_reg(2, 3);
  m.place(0x1000, rvt::enc_r(0x01, 2, 1, 6, 3, 0x33));  // rem
  m.step_n(1);
  REQUIRE(m.reg(3) == static_cast<uint32_t>(-1));
  // remu 0xffffffff % 16 = 15
  rvt::Machine m2;
  m2.set_reg(1, 0xffffffffu);
  m2.set_reg(2, 16);
  m2.place(0x1000, rvt::enc_r(0x01, 2, 1, 7, 3, 0x33));  // remu
  m2.step_n(1);
  REQUIRE(m2.reg(3) == 15u);
}

TEST_CASE("REM by zero returns the dividend", "[isa][m]") {
  rvt::Machine m;
  m.set_reg(1, 42);
  m.set_reg(2, 0);
  m.place(0x1000, rvt::enc_r(0x01, 2, 1, 6, 3, 0x33));  // rem
  m.step_n(1);
  REQUIRE(m.reg(3) == 42u);
}

TEST_CASE("REM overflow INT_MIN % -1 returns 0", "[isa][m]") {
  rvt::Machine m;
  m.set_reg(1, 0x80000000u);
  m.set_reg(2, 0xffffffffu);
  m.place(0x1000, rvt::enc_r(0x01, 2, 1, 6, 3, 0x33));  // rem
  m.step_n(1);
  REQUIRE(m.reg(3) == 0u);
}

TEST_CASE("FENCE is a no-op that retires", "[isa][system]") {
  rvt::Machine m(0x1000);
  m.place(0x1000, 0x0ff0000fu);  // fence
  m.step_n(1);
  REQUIRE(m.cpu.state().pc == 0x1004u);
  REQUIRE_FALSE(m.cpu.halted());
}

TEST_CASE("ECALL with a7=93 halts with the a0 exit code", "[isa][system]") {
  rvt::Machine m(0x1000);
  m.set_reg(10, 7);   // a0 = exit code
  m.set_reg(17, 93);  // a7 = exit
  m.place(0x1000, rvt::r_ecall());
  m.step_n(1);
  REQUIRE(m.cpu.halted());
  REQUIRE(m.cpu.state().trap == Trap::Exit);
  REQUIRE(m.cpu.state().trap_value == 7u);
}

TEST_CASE("Illegal instruction traps", "[isa][trap]") {
  rvt::Machine m(0x1000);
  m.place(0x1000, 0x00000000u);
  m.step_n(1);
  REQUIRE(m.cpu.halted());
  REQUIRE(m.cpu.state().trap == Trap::IllegalInstruction);
  REQUIRE(m.cpu.state().insns_retired == 0u);
}

TEST_CASE("Code that overwrites itself runs the new instruction", "[isa]") {
  rvt::Machine m(0x1000);
  m.place(0x1000, rvt::r_addi(3, 0, 1));
  m.step_n(1);
  m.place(0x1000, rvt::r_addi(3, 0, 2));
  m.cpu.state().pc = 0x1000;
  m.step_n(1);
  REQUIRE(m.reg(3) == 2u);
}

TEST_CASE("Misaligned load/store trap", "[isa][trap]") {
  rvt::Machine m;
  m.set_reg(2, 0x2001);
  m.place(0x1000, rvt::enc_i(0, 2, 2, 3, 0x03));  // lw x3,0(x2)
  m.step_n(1);
  REQUIRE(m.cpu.state().trap == Trap::LoadAddressMisaligned);

  rvt::Machine m2;
  m2.set_reg(1, 1);
  m2.set_reg(2, 0x2002);
  m2.place(0x1000, rvt::enc_s(0, 1, 2, 2, 0x23));  // sw x1,0(x2)
  m2.step_n(1);
  REQUIRE(m2.cpu.state().trap == Trap::StoreAddressMisaligned);
}

TEST_CASE("x0 is hardwired to zero", "[isa][base]") {
  rvt::Machine m;
  m.place(0x1000, rvt::enc_i(123, 0, 0, 0, 0x13));  // addi x0,x0,123
  m.step_n(1);
  REQUIRE(m.reg(0) == 0u);
}

TEST_CASE("Decode classifies every opcode category", "[isa][decode]") {
  REQUIRE(op_category(Op::ADD) == OpCategory::ALU);
  REQUIRE(op_category(Op::MUL) == OpCategory::MulDiv);
  REQUIRE(op_category(Op::LW) == OpCategory::Load);
  REQUIRE(op_category(Op::SW) == OpCategory::Store);
  REQUIRE(op_category(Op::BEQ) == OpCategory::Branch);
  REQUIRE(op_category(Op::JAL) == OpCategory::Jump);
  REQUIRE(op_category(Op::ECALL) == OpCategory::System);
}

// ---------------------------------------------------------------------------
// End-to-end program tests
// ---------------------------------------------------------------------------

TEST_CASE("sum_array fixture computes the expected sum", "[e2e]") {
  bool ok = false;
  uint32_t result = rvt::run_fixture_result("sum_array", ok);
  REQUIRE(ok);
  REQUIRE(result == 8386560u);
}

TEST_CASE("fib fixture computes fib(20)", "[e2e]") {
  bool ok = false;
  uint32_t result = rvt::run_fixture_result("fib", ok);
  REQUIRE(ok);
  REQUIRE(result == 6765u);
}

TEST_CASE("strided fixture walks every stride step", "[e2e]") {
  bool ok = false;
  uint32_t result = rvt::run_fixture_result("strided", ok);
  REQUIRE(ok);
  REQUIRE(result == 129024u);
}

TEST_CASE("matmul fixtures agree on C[0][0]", "[e2e]") {
  bool ok1 = false, ok2 = false;
  uint32_t m1 = rvt::run_fixture_result("matmul", ok1);
  uint32_t m2 = rvt::run_fixture_result("matmul_tuned", ok2);
  REQUIRE(ok1);
  REQUIRE(ok2);
  REQUIRE(m1 == 333312u);
  REQUIRE(m2 == 333312u);
}

TEST_CASE("branchy fixture produces a deterministic count", "[e2e]") {
  bool ok = false;
  uint32_t result = rvt::run_fixture_result("branchy", ok);
  REQUIRE(ok);
  REQUIRE(result == 2062u);
}

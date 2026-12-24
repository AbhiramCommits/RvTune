#include <catch2/catch_test_macros.hpp>
#include <cstdint>

#include "helpers.h"
#include "rvtune/timing.h"

using namespace rvtune;

namespace {

TimingConfig zero_penalty_cfg(PredictorType pred) {
  TimingConfig c = TimingConfig::defaults();
  c.icache.miss_penalty = 0;
  c.dcache.miss_penalty = 0;
  c.predictor = pred;
  return c;
}

// Run a micro-program to completion, feeding every retired instruction to the
// timing model.  Returns the model so callers can assert on cycle counts.
struct Timed {
  rvt::Machine m;
  TimingModel tm;
  Timed(const TimingConfig& cfg, uint32_t entry = 0x1000) : m(entry), tm(cfg) {}
  // Run exactly `n` instructions (the cap prevents the zero-filled word after
  // the placed program from being retired as an illegal instruction).
  void run(uint64_t n) {
    m.cpu.set_max_insns(n);
    while (true) {
      bool retired = m.cpu.step();
      if (retired) tm.observe(m.cpu.last_step());
      if (m.cpu.halted()) break;
    }
  }
};

}  // namespace

TEST_CASE("timing: independent ALU ops issue one per cycle", "[timing]") {
  Timed t(zero_penalty_cfg(PredictorType::AlwaysNotTaken));
  for (int i = 0; i < 5; ++i) {
    t.m.place(0x1000 + 4 * i, rvt::r_addi(1, 0, i + 1));
  }
  t.run(5);
  REQUIRE(t.tm.instructions() == 5u);
  REQUIRE(t.tm.cycles() == 5u);
  REQUIRE(t.tm.stall_total() == 0u);
}

TEST_CASE("timing: load-use hazard costs one cycle", "[timing]") {
  Timed t(zero_penalty_cfg(PredictorType::AlwaysNotTaken));
  t.m.mem.write32(0x2000, 0x11111111u);
  t.m.set_reg(5, 0x2000);                                 // t0
  t.m.place(0x1000, rvt::r_lw(6, 5, 0));                  // lw t1,0(t0)
  t.m.place(0x1004, rvt::enc_r(0x00, 6, 6, 0, 7, 0x33));  // add t2,t1,t1
  t.run(2);
  REQUIRE(t.tm.instructions() == 2u);
  REQUIRE(t.tm.cycles() == 3u);
  REQUIRE(t.tm.stall_count(StallReason::LoadUse) == 1u);
}

TEST_CASE("timing: independent instruction after a load does not stall", "[timing]") {
  Timed t(zero_penalty_cfg(PredictorType::AlwaysNotTaken));
  t.m.mem.write32(0x2000, 0x1u);
  t.m.mem.write32(0x2000, 1);
  t.m.set_reg(5, 0x2000);
  t.m.place(0x1000, rvt::r_lw(6, 5, 0));    // lw t1,0(t0)
  t.m.place(0x1004, rvt::r_addi(7, 0, 1));  // addi t2,x0,1 (no dependency)
  t.run(2);
  REQUIRE(t.tm.cycles() == 2u);
  REQUIRE(t.tm.stall_total() == 0u);
}

TEST_CASE("timing: MUL latency stalls a dependent by 2 cycles", "[timing]") {
  Timed t(zero_penalty_cfg(PredictorType::AlwaysNotTaken));
  t.m.set_reg(5, 6);  // operands are not loads, so no load-use
  t.m.set_reg(6, 7);
  t.m.place(0x1000, rvt::enc_r(0x01, 6, 5, 0, 7, 0x33));  // mul t2,t0,t1 (lat 3)
  t.m.place(0x1004, rvt::enc_r(0x00, 7, 7, 0, 8, 0x33));  // add t3,t2,t2
  t.run(2);
  REQUIRE(t.tm.cycles() == 4u);
  REQUIRE(t.tm.stall_count(StallReason::MulDiv) == 2u);
}

TEST_CASE("timing: DIV latency stalls a dependent by 11 cycles", "[timing]") {
  Timed t(zero_penalty_cfg(PredictorType::AlwaysNotTaken));
  t.m.set_reg(5, 100);
  t.m.set_reg(6, 3);
  t.m.place(0x1000, rvt::enc_r(0x01, 6, 5, 4, 7, 0x33));  // div t2,t0,t1 (lat 12)
  t.m.place(0x1004, rvt::enc_r(0x00, 7, 7, 0, 8, 0x33));  // add t3,t2,t2
  t.run(2);
  REQUIRE(t.tm.cycles() == 13u);
  REQUIRE(t.tm.stall_count(StallReason::MulDiv) == 11u);
}

TEST_CASE("timing: back-to-back independent MULs have no stall", "[timing]") {
  Timed t(zero_penalty_cfg(PredictorType::AlwaysNotTaken));
  t.m.set_reg(5, 2);
  t.m.set_reg(6, 3);
  t.m.place(0x1000, rvt::enc_r(0x01, 6, 5, 0, 7, 0x33));  // mul t2
  t.m.place(0x1004, rvt::enc_r(0x01, 6, 5, 0, 8, 0x33));  // mul t3 (independent)
  t.run(2);
  REQUIRE(t.tm.cycles() == 2u);
}

TEST_CASE("timing: branch mispredict costs the penalty", "[timing]") {
  TimingConfig cfg = zero_penalty_cfg(PredictorType::AlwaysNotTaken);
  cfg.mispredict_penalty = 3;
  Timed t(cfg);
  t.m.set_reg(5, 1);
  t.m.set_reg(6, 1);
  // beq t0,t1,+8 -> taken, but the predictor says not-taken.
  t.m.place(0x1000, rvt::enc_b(8, 6, 5, 0, 0x63));
  t.m.place(0x1008, rvt::r_addi(7, 0, 1));
  t.run(2);
  REQUIRE(t.tm.branches() == 1u);
  REQUIRE(t.tm.mispredicts() == 1u);
  REQUIRE(t.tm.cycles() == 5u);  // branch + 1 + penalty 3
  REQUIRE(t.tm.stall_count(StallReason::BranchMispredict) == 3u);
}

TEST_CASE("timing: correctly predicted not-taken branch does not stall", "[timing]") {
  TimingConfig cfg = zero_penalty_cfg(PredictorType::AlwaysNotTaken);
  Timed t(cfg);
  t.m.set_reg(5, 1);
  t.m.set_reg(6, 2);
  t.m.place(0x1000, rvt::enc_b(8, 6, 5, 0, 0x63));  // beq t0,t1 (not taken)
  t.m.place(0x1004, rvt::r_addi(7, 0, 1));
  t.run(2);
  REQUIRE(t.tm.branches() == 1u);
  REQUIRE(t.tm.mispredicts() == 0u);
  REQUIRE(t.tm.cycles() == 2u);
}

TEST_CASE("timing: I-cache cold miss adds the miss penalty", "[timing]") {
  TimingConfig cfg = zero_penalty_cfg(PredictorType::AlwaysNotTaken);
  cfg.icache.miss_penalty = 5;
  Timed t(cfg);
  t.m.place(0x1000, rvt::r_addi(1, 0, 1));
  t.m.place(0x1004, rvt::r_addi(2, 0, 2));  // same 32-byte line -> hit
  t.run(2);
  REQUIRE(t.tm.icache().accesses() == 2u);
  REQUIRE(t.tm.icache().misses() == 1u);
  REQUIRE(t.tm.stall_count(StallReason::ICache) == 5u);
  REQUIRE(t.tm.cycles() == 7u);  // 1 + 5 + 1
}

TEST_CASE("timing: D-cache miss adds the miss penalty", "[timing]") {
  TimingConfig cfg = zero_penalty_cfg(PredictorType::AlwaysNotTaken);
  cfg.icache.miss_penalty = 0;
  cfg.dcache.miss_penalty = 10;
  Timed t(cfg);
  t.m.mem.write32(0x2000, 0x55u);
  t.m.mem.write32(0x2000, 1);
  t.m.set_reg(5, 0x2000);
  t.m.place(0x1000, rvt::r_lw(6, 5, 0));    // miss -> +10
  t.m.place(0x1004, rvt::r_addi(7, 0, 1));  // independent
  t.run(2);
  REQUIRE(t.tm.dcache().accesses() == 1u);
  REQUIRE(t.tm.dcache().misses() == 1u);
  REQUIRE(t.tm.stall_count(StallReason::DCache) == 10u);
  REQUIRE(t.tm.cycles() == 12u);  // 1 + 10 + 1
}

TEST_CASE("cache: line reuse is a hit", "[cache]") {
  Cache c;
  CacheConfig cc;
  cc.size = 64;
  cc.line_size = 16;
  cc.assoc = 1;
  c.configure(cc);
  REQUIRE_FALSE(c.access(0x0, false));   // miss
  REQUIRE(c.access(0x4, false));         // same line hit
  REQUIRE(c.access(0xc, false));         // same line hit
  REQUIRE_FALSE(c.access(0x10, false));  // next line miss
  REQUIRE(c.access(0x0, false));         // hit again
  REQUIRE(c.accesses() == 5u);
  REQUIRE(c.misses() == 2u);
}

TEST_CASE("cache: LRU evicts the least recently used way", "[cache]") {
  Cache c;
  CacheConfig cc;
  cc.size = 32;  // 2 lines
  cc.line_size = 16;
  cc.assoc = 2;  // 1 set, 2 ways
  c.configure(cc);
  REQUIRE_FALSE(c.access(0x00, false));  // tag0 miss
  REQUIRE_FALSE(c.access(0x10, false));  // tag1 miss
  REQUIRE(c.access(0x00, false));        // tag0 hit -> most recent
  REQUIRE_FALSE(c.access(0x20, false));  // tag2 miss -> evict LRU (tag1)
  REQUIRE_FALSE(c.access(0x10, false));  // tag1 was evicted -> miss
  REQUIRE(c.access(0x20, false));        // tag2 still present
}

TEST_CASE("cache: load and store misses are counted separately", "[cache]") {
  Cache c;
  CacheConfig cc;
  cc.size = 64;
  cc.line_size = 16;
  cc.assoc = 1;
  c.configure(cc);
  c.access(0x0, false);  // load miss
  c.access(0x0, true);   // store hit
  c.access(0x40, true);  // store miss
  REQUIRE(c.loads() == 1u);
  REQUIRE(c.load_misses() == 1u);
  REQUIRE(c.stores() == 2u);
  REQUIRE(c.store_misses() == 1u);
}

TEST_CASE("predictor: 2-bit saturating counter behaviour", "[predictor]") {
  TwoBitPredictor p(16);
  const uint32_t pc = 0x1000;
  REQUIRE_FALSE(p.predict(pc));  // starts weakly not-taken (state 1)
  p.update(pc, true);            // -> state 2
  REQUIRE(p.predict(pc));
  p.update(pc, true);  // -> state 3
  REQUIRE(p.predict(pc));
  p.update(pc, false);  // -> state 2
  REQUIRE(p.predict(pc));
  p.update(pc, false);  // -> state 1
  REQUIRE_FALSE(p.predict(pc));
}

TEST_CASE("predictor: always-not-taken never predicts taken", "[predictor]") {
  AlwaysNotTakenPredictor p;
  REQUIRE_FALSE(p.predict(0x1000));
  p.update(0x1000, true);
  REQUIRE_FALSE(p.predict(0x1000));
}

TEST_CASE("timing: nothing waits for x0", "[timing]") {
  Timed t(zero_penalty_cfg(PredictorType::AlwaysNotTaken));
  t.m.mem.write32(0x2000, 1);
  t.m.set_reg(5, 0x2000);
  t.m.place(0x1000, rvt::r_lw(0, 5, 0));    // the load result is thrown away
  t.m.place(0x1004, rvt::r_addi(7, 0, 1));  // reads x0
  t.run(2);
  REQUIRE(t.tm.cycles() == 2u);
}

TEST_CASE("timing: a jump costs the redirect penalty", "[timing]") {
  TimingConfig cfg = zero_penalty_cfg(PredictorType::AlwaysNotTaken);
  cfg.redirect_penalty = 1;
  Timed t(cfg);
  t.m.place(0x1000, rvt::enc_j(8, 0, 0x6f));
  t.m.place(0x1008, rvt::r_addi(7, 0, 1));
  t.run(2);
  REQUIRE(t.tm.cycles() == 3u);
  REQUIRE(t.tm.stall_count(StallReason::Redirect) == 1u);
}

TEST_CASE("timing: a blocking load holds instructions that do not need it", "[timing]") {
  TimingConfig cfg = zero_penalty_cfg(PredictorType::AlwaysNotTaken);
  cfg.memory_blocks = true;
  Timed t(cfg);
  t.m.mem.write32(0x2000, 1);
  t.m.set_reg(5, 0x2000);
  t.m.place(0x1000, rvt::r_lw(6, 5, 0));
  t.m.place(0x1004, rvt::r_addi(7, 0, 1));
  t.run(2);
  REQUIRE(t.tm.cycles() == 3u);
  REQUIRE(t.tm.stall_count(StallReason::MemoryBusy) == 1u);
}

TEST_CASE("timing: division by zero has its own latency", "[timing]") {
  TimingConfig cfg = zero_penalty_cfg(PredictorType::AlwaysNotTaken);
  cfg.muldiv_blocks = true;
  cfg.div_latency = 37;
  cfg.div_by_zero_latency = 2;
  for (uint32_t divisor : {0u, 5u}) {
    Timed t(cfg);
    t.m.set_reg(6, divisor);
    t.m.place(0x1000, rvt::enc_r(0x01, 6, 5, 4, 7, 0x33));  // div t2,t0,t1
    t.m.place(0x1004, rvt::r_addi(8, 0, 1));
    t.run(2);
    REQUIRE(t.tm.cycles() == (divisor ? 38u : 3u));
  }
}

TEST_CASE("timing: the fetch after a mispredicted branch starts after the penalty", "[timing]") {
  TimingConfig cfg = zero_penalty_cfg(PredictorType::AlwaysNotTaken);
  cfg.mispredict_penalty = 3;
  cfg.icache.miss_penalty = 10;
  Timed t(cfg);
  t.m.place(0x1000, rvt::enc_b(64, 0, 0, 0, 0x63));  // beq x0,x0: taken, to another cache line
  t.m.place(0x1040, rvt::r_addi(7, 0, 1));
  t.run(2);
  REQUIRE(t.tm.cycles() == 25u);  // 1 + 10, then 1 + 3 + 10
}

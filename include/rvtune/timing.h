#pragma once
//
// In-order, single-issue pipeline timing model layered on top of the
// functional RV32IM core.
//
// Model summary
// -------------
//   * one instruction issues per cycle when there is no hazard;
//   * an instruction's result is available `latency` cycles after issue
//     (ALU 1, load = load_latency, MUL = mul_latency, DIV/REM = div_latency);
//   * a consumer that needs a not-yet-ready register stalls until it is ready
//     ("load-use" / "mul-div" stalls, attributed to the producer PC);
//   * L1I fetch misses and L1D access misses add their miss penalty to the
//     issuing instruction (attributed to that PC);
//   * conditional branches use a pluggable predictor; a mispredict adds the
//     mispredict penalty before the next instruction is fetched.
//
#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "rvtune/config.h"
#include "rvtune/cpu.h"
#include "rvtune/elf_loader.h"
#include "rvtune/json.h"

namespace rvtune {

enum class StallReason : uint8_t {
  LoadUse = 0,
  MulDiv,
  ICache,
  DCache,
  BranchMispredict,
  Redirect,
  MemoryBusy,
  Count
};

const char* stall_reason_name(StallReason r);

// --- set-associative LRU cache --------------------------------------------
class Cache {
 public:
  void configure(const CacheConfig& c);
  bool access(uint32_t addr, bool is_store);  // returns true on hit
  void reset();

  uint64_t accesses() const {
    return accesses_;
  }
  uint64_t misses() const {
    return misses_;
  }
  uint64_t loads() const {
    return loads_;
  }
  uint64_t stores() const {
    return stores_;
  }
  uint64_t load_misses() const {
    return load_misses_;
  }
  uint64_t store_misses() const {
    return store_misses_;
  }
  double miss_rate() const {
    return accesses_ ? static_cast<double>(misses_) / static_cast<double>(accesses_) : 0.0;
  }
  uint32_t sets() const {
    return num_sets_;
  }
  uint32_t assoc() const {
    return assoc_;
  }
  uint32_t line_size() const {
    return line_size_;
  }

 private:
  struct Line {
    uint32_t tag = 0;
    bool valid = false;
    uint64_t stamp = 0;
  };
  std::vector<std::vector<Line>> sets_;
  uint32_t line_size_ = 32;
  uint32_t num_sets_ = 0;
  uint32_t assoc_ = 1;
  uint64_t tick_ = 0;
  uint64_t accesses_ = 0, misses_ = 0, loads_ = 0, stores_ = 0, load_misses_ = 0, store_misses_ = 0;
};

// --- branch predictors -----------------------------------------------------
class BranchPredictor {
 public:
  virtual ~BranchPredictor() = default;
  virtual bool predict(uint32_t pc) = 0;
  virtual void update(uint32_t pc, bool taken) = 0;
  virtual const char* name() const = 0;
};

class AlwaysNotTakenPredictor : public BranchPredictor {
 public:
  bool predict(uint32_t) override {
    return false;
  }
  void update(uint32_t, bool) override {}
  const char* name() const override {
    return "always-not-taken";
  }
};

// 2-bit saturating counters indexed by pc.  States: 0/1 = predict not-taken,
// 2/3 = predict taken.
class TwoBitPredictor : public BranchPredictor {
 public:
  explicit TwoBitPredictor(uint32_t entries)
      : entries_(entries ? entries : 1), table_(entries_, 1) {}
  bool predict(uint32_t pc) override {
    return table_[index(pc)] >= 2;
  }
  void update(uint32_t pc, bool taken) override {
    uint8_t& s = table_[index(pc)];
    if (taken) {
      if (s < 3) ++s;
    } else {
      if (s > 0) --s;
    }
  }
  const char* name() const override {
    return "2bit";
  }
  uint32_t entries() const {
    return entries_;
  }

 private:
  uint32_t index(uint32_t pc) const {
    return (pc >> 2) % entries_;
  }
  uint32_t entries_;
  std::vector<uint8_t> table_;
};

// --- per-PC attribution ----------------------------------------------------
struct PcStat {
  uint64_t cycles = 0;  // self cycles charged to this PC
  uint64_t instructions = 0;
  uint64_t stalls[static_cast<int>(StallReason::Count)] = {};
};

struct RunMetadata {
  std::string elf_path;
  std::string config_path;
  std::string timestamp;
  std::string tool_version = "rvtune 0.1.0";
  uint32_t entry = 0;
  std::string halt = "none";
  uint32_t exit_code = 0;
};

class TimingModel {
 public:
  explicit TimingModel(const TimingConfig& cfg);

  void observe(const StepInfo& info);
  void finalize() {}

  uint64_t cycles() const {
    return cycle_;
  }
  uint64_t instructions() const {
    return instructions_;
  }
  double cpi() const {
    return instructions_ ? static_cast<double>(cycle_) / static_cast<double>(instructions_) : 0.0;
  }
  double ipc() const {
    return cycle_ ? static_cast<double>(instructions_) / static_cast<double>(cycle_) : 0.0;
  }
  uint64_t stall_total() const;
  uint64_t stall_count(StallReason r) const {
    return stalls_[static_cast<int>(r)];
  }
  uint64_t branches() const {
    return branches_;
  }
  uint64_t mispredicts() const {
    return mispredicts_;
  }
  double mispredict_rate() const {
    return branches_ ? static_cast<double>(mispredicts_) / static_cast<double>(branches_) : 0.0;
  }

  const Cache& icache() const {
    return icache_;
  }
  const Cache& dcache() const {
    return dcache_;
  }
  const TimingConfig& config() const {
    return cfg_;
  }
  const std::unordered_map<uint32_t, PcStat>& pc_stats() const {
    return pc_stats_;
  }
  const std::set<uint32_t>& leaders() const {
    return leaders_;
  }

  JsonValue build_report(const ElfLoader& elf, const RunMetadata& meta) const;

 private:
  int latency_for(const StepInfo& info) const;
  void charge(uint32_t pc, StallReason r, uint64_t cycles);
  uint32_t block_start(uint32_t pc) const;

  TimingConfig cfg_;
  Cache icache_;
  Cache dcache_;
  BranchPredictor* predictor_;
  AlwaysNotTakenPredictor not_taken_;
  TwoBitPredictor two_bit_;

  uint64_t cycle_ = 0;
  uint64_t instructions_ = 0;
  uint64_t branches_ = 0;
  uint64_t mispredicts_ = 0;
  uint64_t stalls_[static_cast<int>(StallReason::Count)] = {};

  uint64_t reg_ready_[32] = {0};
  struct Producer {
    uint32_t pc = 0;
    StallReason reason = StallReason::LoadUse;
  } producer_[32];

  struct Pending {
    uint64_t until = 0;
    uint32_t pc = 0;
    StallReason reason = StallReason::BranchMispredict;
  } pending_;

  std::unordered_map<uint32_t, PcStat> pc_stats_;
  std::set<uint32_t> leaders_;
};

}  // namespace rvtune

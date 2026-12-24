#include "rvtune/timing.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <sstream>

namespace rvtune {

const char* stall_reason_name(StallReason r) {
  switch (r) {
    case StallReason::LoadUse:
      return "load_use";
    case StallReason::MulDiv:
      return "muldiv";
    case StallReason::ICache:
      return "icache_miss";
    case StallReason::DCache:
      return "dcache_miss";
    case StallReason::BranchMispredict:
      return "branch_mispredict";
    case StallReason::Redirect:
      return "redirect";
    case StallReason::MemoryBusy:
      return "memory_busy";
    case StallReason::Count:
      return "count";
  }
  return "unknown";
}

// --- Cache -----------------------------------------------------------------
void Cache::configure(const CacheConfig& c) {
  line_size_ = c.line_size ? c.line_size : 32;
  assoc_ = c.assoc ? c.assoc : 1;
  uint32_t num_lines = std::max<uint32_t>(1, c.size / line_size_);
  num_sets_ = std::max<uint32_t>(1, num_lines / assoc_);
  sets_.assign(num_sets_, std::vector<Line>(assoc_));
  reset();
}

void Cache::reset() {
  for (auto& s : sets_) {
    for (auto& l : s) {
      l.valid = false;
      l.tag = 0;
      l.stamp = 0;
    }
  }
  tick_ = 0;
  accesses_ = misses_ = loads_ = stores_ = load_misses_ = store_misses_ = 0;
}

bool Cache::access(uint32_t addr, bool is_store) {
  ++accesses_;
  if (is_store) {
    ++stores_;
  } else {
    ++loads_;
  }
  uint32_t line = addr / line_size_;
  uint32_t set = line % num_sets_;
  uint32_t tag = line / num_sets_;
  auto& ways = sets_[set];
  for (auto& l : ways) {
    if (l.valid && l.tag == tag) {
      l.stamp = ++tick_;
      return true;
    }
  }
  // miss
  ++misses_;
  if (is_store) {
    ++store_misses_;
  } else {
    ++load_misses_;
  }
  Line* victim = &ways[0];
  for (auto& l : ways) {
    if (!l.valid) {
      victim = &l;
      break;
    }
    if (l.stamp < victim->stamp) victim = &l;
  }
  victim->valid = true;
  victim->tag = tag;
  victim->stamp = ++tick_;
  return false;
}

// --- TimingModel -----------------------------------------------------------
TimingModel::TimingModel(const TimingConfig& cfg)
    : cfg_(cfg),
      predictor_(cfg.predictor == PredictorType::TwoBit
                     ? static_cast<BranchPredictor*>(&two_bit_)
                     : static_cast<BranchPredictor*>(&not_taken_)),
      two_bit_(static_cast<uint32_t>(cfg.predictor_entries)) {
  icache_.configure(cfg.icache);
  dcache_.configure(cfg.dcache);
}

int TimingModel::latency_for(const StepInfo& info) const {
  switch (info.insn.op) {
    case Op::MUL:
      return cfg_.mul_latency;
    case Op::MULH:
    case Op::MULHSU:
    case Op::MULHU:
      return cfg_.mulh_latency;
    case Op::DIV:
    case Op::DIVU:
    case Op::REM:
    case Op::REMU:
      return info.rs2_val == 0 ? cfg_.div_by_zero_latency : cfg_.div_latency;
    case Op::LB:
    case Op::LH:
    case Op::LW:
    case Op::LBU:
    case Op::LHU:
      return cfg_.load_latency;
    case Op::SB:
    case Op::SH:
    case Op::SW:
      return cfg_.store_latency;
    default:
      return 1;
  }
}

void TimingModel::charge(uint32_t pc, StallReason r, uint64_t cycles) {
  stalls_[static_cast<int>(r)] += cycles;
  pc_stats_[pc].stalls[static_cast<int>(r)] += cycles;
}

uint64_t TimingModel::stall_total() const {
  uint64_t t = 0;
  for (int i = 0; i < static_cast<int>(StallReason::Count); ++i) t += stalls_[i];
  return t;
}

void TimingModel::observe(const StepInfo& info) {
  const Op op = info.insn.op;
  const uint32_t pc = info.pc;
  if (instructions_ == 0) leaders_.insert(pc);

  uint64_t t = cycle_ + 1;

  // After a jump or a mispredicted branch, the fetch below starts only once the target is known.
  const bool new_target = pending_.reason == StallReason::Redirect ||
                          pending_.reason == StallReason::BranchMispredict;
  auto wait_for_previous = [&] {
    if (pending_.until > t) {
      charge(pending_.pc, pending_.reason, pending_.until - t);
      t = pending_.until;
    }
    pending_.until = 0;
  };
  if (new_target) wait_for_previous();

  // Front-end: instruction fetch.
  if (!icache_.access(pc, false)) {
    t += cfg_.icache.miss_penalty;
    charge(pc, StallReason::ICache, cfg_.icache.miss_penalty);
  }

  // Otherwise the fetch overlaps with an instruction that still holds the pipeline.
  wait_for_previous();

  // Register read dependencies. x0 never has one.
  auto depend = [&](uint32_t reg) {
    if (reg != 0 && reg_ready_[reg] > t) {
      uint64_t delta = reg_ready_[reg] - t;
      charge(producer_[reg].pc, producer_[reg].reason, delta);
      t = reg_ready_[reg];
    }
  };
  if (op_uses_rs1(op)) depend(info.insn.rs1);
  if (op_uses_rs2(op)) depend(info.insn.rs2);

  // Data cache.
  if (op_is_load(op) || op_is_store(op)) {
    uint32_t addr = info.rs1_val + static_cast<uint32_t>(info.insn.imm);
    if (!dcache_.access(addr, op_is_store(op))) {
      t += cfg_.dcache.miss_penalty;
      charge(pc, StallReason::DCache, cfg_.dcache.miss_penalty);
    }
  }

  // The next instruction can issue no earlier than t + 1 + extra.
  auto hold = [&](int extra, StallReason reason) {
    if (extra > 0) pending_ = {t + 1 + static_cast<uint64_t>(extra), pc, reason};
  };
  const OpCategory kind = op_category(op);
  const int latency = latency_for(info);
  if (cfg_.memory_blocks && (op_is_load(op) || op_is_store(op))) {
    hold(latency - 1, StallReason::MemoryBusy);
  }
  if (cfg_.muldiv_blocks && kind == OpCategory::MulDiv) {
    hold(latency - 1, StallReason::MulDiv);
  }
  if (op_is_jump(op)) hold(cfg_.redirect_penalty, StallReason::Redirect);

  // Branch prediction.
  if (op_is_branch(op)) {
    ++branches_;
    bool predicted = predictor_->predict(pc);
    bool actual = info.branched;
    if (predicted != actual) {
      ++mispredicts_;
      hold(cfg_.mispredict_penalty, StallReason::BranchMispredict);
    } else if (actual) {
      hold(cfg_.redirect_penalty, StallReason::Redirect);
    }
    predictor_->update(pc, actual);
  }

  // Basic-block leaders.
  if (op_is_branch(op) || op_is_jump(op)) {
    leaders_.insert(info.next_pc);
    leaders_.insert(pc + 4);
  }

  // Result availability for dependent consumers.
  if (op_writes_rd(op)) {
    uint32_t rd = info.insn.rd;
    reg_ready_[rd] = t + static_cast<uint64_t>(latency);
    Producer p;
    p.pc = pc;
    p.reason = kind == OpCategory::MulDiv ? StallReason::MulDiv : StallReason::LoadUse;
    producer_[rd] = p;
  }

  uint64_t self = t - cycle_;
  pc_stats_[pc].cycles += self;
  pc_stats_[pc].instructions += 1;
  cycle_ = t;
  instructions_ += 1;
}

uint32_t TimingModel::block_start(uint32_t pc) const {
  if (leaders_.empty()) return pc;
  auto it = leaders_.upper_bound(pc);
  if (it == leaders_.begin()) return *it;
  --it;
  return *it;
}

namespace {

JsonValue stalls_to_json(const uint64_t* counts) {
  JsonValue o = JsonValue::make_object();
  for (int i = 0; i < static_cast<int>(StallReason::Count); ++i) {
    o.set(stall_reason_name(static_cast<StallReason>(i)),
          JsonValue(static_cast<long long>(counts[i])));
  }
  return o;
}

StallReason dominant_reason(const uint64_t* counts) {
  StallReason best = StallReason::LoadUse;
  uint64_t bestv = 0;
  for (int i = 0; i < static_cast<int>(StallReason::Count); ++i) {
    if (counts[i] > bestv) {
      bestv = counts[i];
      best = static_cast<StallReason>(i);
    }
  }
  return best;
}

std::string hex32(uint32_t v) {
  char buf[16];
  std::snprintf(buf, sizeof buf, "0x%08x", v);
  return buf;
}

}  // namespace

JsonValue TimingModel::build_report(const ElfLoader& elf, const RunMetadata& meta) const {
  JsonValue root = JsonValue::make_object();
  root.set("schema_version", JsonValue(1LL));

  JsonValue md = JsonValue::make_object();
  md.set("tool", JsonValue("rvtune"));
  md.set("tool_version", JsonValue(meta.tool_version));
  md.set("elf", JsonValue(meta.elf_path));
  md.set("config", JsonValue(meta.config_path));
  md.set("timestamp", JsonValue(meta.timestamp));
  md.set("entry", JsonValue(hex32(meta.entry)));
  md.set("halt", JsonValue(meta.halt));
  md.set("exit_code", JsonValue(static_cast<long long>(meta.exit_code)));
  root.set("metadata", md);

  root.set("config", cfg_.to_json());

  JsonValue agg = JsonValue::make_object();
  agg.set("cycles", JsonValue(static_cast<long long>(cycle_)));
  agg.set("instructions", JsonValue(static_cast<long long>(instructions_)));
  agg.set("cpi", JsonValue(cpi()));
  agg.set("ipc", JsonValue(ipc()));
  agg.set("stalls", stalls_to_json(stalls_));
  agg.set("stall_total", JsonValue(static_cast<long long>(stall_total())));
  agg.set("branches", JsonValue(static_cast<long long>(branches_)));
  agg.set("mispredicts", JsonValue(static_cast<long long>(mispredicts_)));
  agg.set("mispredict_rate", JsonValue(mispredict_rate()));
  JsonValue ic = JsonValue::make_object();
  ic.set("accesses", JsonValue(static_cast<long long>(icache_.accesses())));
  ic.set("misses", JsonValue(static_cast<long long>(icache_.misses())));
  ic.set("miss_rate", JsonValue(icache_.miss_rate()));
  agg.set("icache", ic);
  JsonValue dc = JsonValue::make_object();
  dc.set("accesses", JsonValue(static_cast<long long>(dcache_.accesses())));
  dc.set("misses", JsonValue(static_cast<long long>(dcache_.misses())));
  dc.set("miss_rate", JsonValue(dcache_.miss_rate()));
  dc.set("loads", JsonValue(static_cast<long long>(dcache_.loads())));
  dc.set("stores", JsonValue(static_cast<long long>(dcache_.stores())));
  dc.set("load_misses", JsonValue(static_cast<long long>(dcache_.load_misses())));
  dc.set("store_misses", JsonValue(static_cast<long long>(dcache_.store_misses())));
  agg.set("dcache", dc);
  root.set("aggregate", agg);

  // --- per-function aggregation ---
  struct FnAgg {
    uint32_t start = 0;
    std::string name = "<unknown>";
    uint64_t cycles = 0;
    uint64_t instructions = 0;
    uint64_t stalls[static_cast<int>(StallReason::Count)] = {0, 0, 0, 0, 0};
  };
  std::map<std::string, FnAgg> funcs;
  for (const auto& kv : pc_stats_) {
    const Symbol* sym = elf.function_for(kv.first);
    std::string name = sym ? sym->name : "<unknown>";
    std::string key = name;
    FnAgg& f = funcs[key];
    f.name = name;
    if (sym) f.start = sym->addr;
    f.cycles += kv.second.cycles;
    f.instructions += kv.second.instructions;
    for (int i = 0; i < static_cast<int>(StallReason::Count); ++i)
      f.stalls[i] += kv.second.stalls[i];
  }
  std::vector<FnAgg> fn_rows;
  for (auto& kv : funcs) fn_rows.push_back(kv.second);
  std::sort(fn_rows.begin(), fn_rows.end(),
            [](const FnAgg& a, const FnAgg& b) { return a.cycles > b.cycles; });
  JsonValue fns = JsonValue::make_array();
  for (const auto& f : fn_rows) {
    JsonValue o = JsonValue::make_object();
    o.set("name", JsonValue(f.name));
    o.set("start", JsonValue(hex32(f.start)));
    o.set("cycles", JsonValue(static_cast<long long>(f.cycles)));
    o.set("instructions", JsonValue(static_cast<long long>(f.instructions)));
    o.set("cpi", JsonValue(f.instructions
                               ? static_cast<double>(f.cycles) / static_cast<double>(f.instructions)
                               : 0.0));
    o.set("dominant_stall", JsonValue(std::string(stall_reason_name(dominant_reason(f.stalls)))));
    o.set("stalls", stalls_to_json(f.stalls));
    fns.push(o);
  }
  root.set("functions", fns);

  // --- per-basic-block aggregation ---
  struct BlkAgg {
    uint64_t cycles = 0;
    uint64_t instructions = 0;
    uint64_t executions = 0;
    uint64_t stalls[static_cast<int>(StallReason::Count)] = {0, 0, 0, 0, 0};
  };
  std::map<uint32_t, BlkAgg> blocks;
  for (const auto& kv : pc_stats_) {
    uint32_t start = block_start(kv.first);
    BlkAgg& b = blocks[start];
    b.cycles += kv.second.cycles;
    b.instructions += kv.second.instructions;
    for (int i = 0; i < static_cast<int>(StallReason::Count); ++i)
      b.stalls[i] += kv.second.stalls[i];
  }
  // The leader executes once per block entry, so its dynamic instruction count
  // is exactly the number of times the block was entered.
  for (auto& kv : blocks) {
    auto it = pc_stats_.find(kv.first);
    if (it != pc_stats_.end()) kv.second.executions = it->second.instructions;
  }
  std::vector<std::pair<uint32_t, BlkAgg>> blk_rows(blocks.begin(), blocks.end());
  std::sort(blk_rows.begin(), blk_rows.end(),
            [](const auto& a, const auto& b) { return a.second.cycles > b.second.cycles; });
  JsonValue blks = JsonValue::make_array();
  for (const auto& kv : blk_rows) {
    JsonValue o = JsonValue::make_object();
    o.set("pc", JsonValue(hex32(kv.first)));
    o.set("cycles", JsonValue(static_cast<long long>(kv.second.cycles)));
    o.set("instructions", JsonValue(static_cast<long long>(kv.second.instructions)));
    o.set("executions", JsonValue(static_cast<long long>(kv.second.executions)));
    o.set("dominant_stall",
          JsonValue(std::string(stall_reason_name(dominant_reason(kv.second.stalls)))));
    o.set("stalls", stalls_to_json(kv.second.stalls));
    blks.push(o);
  }
  root.set("basic_blocks", blks);

  // --- per-source-line aggregation (only if a line map is available) ---
  if (!elf.line_table().empty()) {
    struct SrcAgg {
      std::string file;
      int line = 0;
      uint64_t cycles = 0;
      uint64_t instructions = 0;
    };
    std::map<std::pair<std::string, int>, SrcAgg> srclines;
    for (const auto& kv : pc_stats_) {
      const LineEntry* le = elf.line_table().lookup(kv.first);
      if (!le) continue;
      auto key = std::make_pair(le->file, le->line);
      SrcAgg& s = srclines[key];
      s.file = le->file;
      s.line = le->line;
      s.cycles += kv.second.cycles;
      s.instructions += kv.second.instructions;
    }
    std::vector<SrcAgg> rows;
    for (auto& kv : srclines) rows.push_back(kv.second);
    std::sort(rows.begin(), rows.end(),
              [](const SrcAgg& a, const SrcAgg& b) { return a.cycles > b.cycles; });
    JsonValue out = JsonValue::make_array();
    for (const auto& s : rows) {
      JsonValue o = JsonValue::make_object();
      o.set("file", JsonValue(s.file));
      o.set("line", JsonValue(static_cast<long long>(s.line)));
      o.set("cycles", JsonValue(static_cast<long long>(s.cycles)));
      o.set("instructions", JsonValue(static_cast<long long>(s.instructions)));
      out.push(o);
    }
    root.set("source_lines", out);
  }

  return root;
}

}  // namespace rvtune

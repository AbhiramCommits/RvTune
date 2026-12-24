//
// rv-tune command line entry point.
//
// Commands:
//   rvtune run <elf> [flags]   load (and later execute) an RV32IM ELF
//   rvtune help                print usage
//   rvtune version             print version banner
//
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "rvtune/config.h"
#include "rvtune/cpu.h"
#include "rvtune/decode.h"
#include "rvtune/elf_loader.h"
#include "rvtune/memory.h"
#include "rvtune/timing.h"

namespace {

constexpr const char* kVersion = "rvtune 0.1.0";

void print_usage(FILE* out) {
  std::fprintf(out,
               "%s\n"
               "Usage:\n"
               "  rvtune run <elf> [flags]   Load and execute an RV32IM ELF program\n"
               "  rvtune help                Show this help\n"
               "  rvtune version             Show version\n"
               "\n"
               "Common flags for `run`:\n"
               "  --max-insns <n>     Stop after n retired instructions\n"
               "  --trace <file>      Write a deterministic instruction trace\n"
               "  --stats             Print instruction/opcode statistics\n"
               "  --linemap <csv>     Load an addr,file,line CSV (DWARF fallback)\n"
               "  --timing            Count cycles with the timing model\n"
               "  --config <json>     Timing-model configuration file\n"
               "  --json <file>       Export a JSON run report\n"
               "  --signature <file>  Write the words from begin_signature to end_signature\n"
               "\n"
               "Exit codes: 0 success, 1 usage error, other = simulated program exit\n",
               kVersion);
}

struct RunOptions {
  std::string elf;
  std::string trace_file;
  std::string linemap;
  std::string config;
  std::string json_out;
  std::string signature;
  uint64_t max_insns = 0;
  bool stats = false;
  bool timing = false;
  bool show_help = false;
};

// Hand-rolled argument parser (no external deps).
bool parse_run_args(const std::vector<std::string>& args, RunOptions& opt, std::string& err) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string& a = args[i];
    auto need_value = [&](const char* name, std::string& dst) -> bool {
      if (i + 1 >= args.size()) {
        err = std::string("missing value for ") + name;
        return false;
      }
      dst = args[++i];
      return true;
    };
    if (a == "-h" || a == "--help") {
      opt.show_help = true;
    } else if (a == "--trace") {
      if (!need_value("--trace", opt.trace_file)) return false;
    } else if (a == "--linemap") {
      if (!need_value("--linemap", opt.linemap)) return false;
    } else if (a == "--config") {
      if (!need_value("--config", opt.config)) return false;
    } else if (a == "--json") {
      if (!need_value("--json", opt.json_out)) return false;
    } else if (a == "--signature") {
      if (!need_value("--signature", opt.signature)) return false;
    } else if (a == "--max-insns") {
      std::string v;
      if (!need_value("--max-insns", v)) return false;
      opt.max_insns = std::strtoull(v.c_str(), nullptr, 0);
    } else if (a == "--stats") {
      opt.stats = true;
    } else if (a == "--timing") {
      opt.timing = true;
    } else if (!a.empty() && a[0] == '-') {
      err = "unknown flag: " + a;
      return false;
    } else if (opt.elf.empty()) {
      opt.elf = a;
    } else {
      err = "unexpected extra argument: " + a;
      return false;
    }
  }
  return true;
}

int cmd_run(const std::vector<std::string>& args) {
  RunOptions opt;
  std::string err;
  if (!parse_run_args(args, opt, err)) {
    std::fprintf(stderr, "rvtune: %s\n\n", err.c_str());
    print_usage(stderr);
    return 1;
  }
  if (opt.show_help || opt.elf.empty()) {
    print_usage(opt.show_help ? stdout : stderr);
    return opt.show_help ? 0 : 1;
  }

  rvtune::Memory mem;
  rvtune::ElfLoader loader;
  if (!loader.load_file(opt.elf, mem, err)) {
    std::fprintf(stderr, "rvtune: %s\n", err.c_str());
    return 1;
  }
  if (!opt.linemap.empty()) {
    if (!loader.load_linemap_csv(opt.linemap, err)) {
      std::fprintf(stderr, "rvtune: %s\n", err.c_str());
      return 1;
    }
  }

  std::printf("loaded %s\n", opt.elf.c_str());
  std::printf("  entry      : 0x%08x\n", loader.entry());
  std::printf("  segments   : %zu (loaded %zu bytes)\n", loader.segments().size(),
              loader.loaded_bytes());
  std::printf("  pages      : %zu\n", mem.page_count());
  std::printf("  symbols    : %zu (%zu functions)\n", loader.symbols().size(),
              loader.functions().size());
  std::printf("  line rows  : %zu\n", loader.line_table().size());

  bool want_timing = opt.timing || !opt.json_out.empty();

  rvtune::TimingConfig tcfg = rvtune::TimingConfig::defaults();
  if (want_timing && !opt.config.empty()) {
    if (!rvtune::TimingConfig::load_file(opt.config, tcfg, err)) {
      std::fprintf(stderr, "rvtune: %s\n", err.c_str());
      return 1;
    }
  }
  std::unique_ptr<rvtune::TimingModel> timing;
  if (want_timing) timing = std::make_unique<rvtune::TimingModel>(tcfg);

  rvtune::Cpu cpu(mem, loader.entry());
  if (opt.max_insns) cpu.set_max_insns(opt.max_insns);
  for (const auto& s : loader.symbols()) {
    if (s.name == "tohost") {
      cpu.set_tohost(s.addr);
      break;
    }
  }

  unsigned long counts[static_cast<int>(rvtune::OpCategory::Count)] = {0};

  std::ofstream trace;
  if (!opt.trace_file.empty()) {
    trace.open(opt.trace_file, std::ios::binary);
    if (!trace) {
      std::fprintf(stderr, "rvtune: cannot open trace file: %s\n", opt.trace_file.c_str());
      return 1;
    }
  }

  while (true) {
    bool retired = cpu.step();
    if (retired) {
      if (trace) trace << rvtune::format_trace_line(cpu.last_step());
      counts[static_cast<int>(rvtune::op_category(cpu.last_step().insn.op))]++;
      if (timing) timing->observe(cpu.last_step());
    }
    if (cpu.halted()) break;
  }

  const rvtune::CpuState& st = cpu.state();
  if (opt.stats) {
    std::printf("stats:\n");
    std::printf("  retired instructions : %llu\n",
                static_cast<unsigned long long>(st.insns_retired));
    static const char* names[] = {"alu", "muldiv", "load", "store", "branch", "jump", "system"};
    for (int i = 0; i < static_cast<int>(rvtune::OpCategory::Count); ++i) {
      std::printf("  %-7s              : %lu\n", names[i], counts[i]);
    }
  }
  std::printf("  halted             : %s (value=%u, pc=0x%08x)\n", rvtune::trap_name(st.trap),
              st.trap_value, st.pc);

  if (timing) {
    const rvtune::TimingModel& tm = *timing;
    std::printf("timing:\n");
    std::printf("  cycles             : %llu\n", static_cast<unsigned long long>(tm.cycles()));
    std::printf("  instructions       : %llu\n",
                static_cast<unsigned long long>(tm.instructions()));
    std::printf("  CPI                : %.4f\n", tm.cpi());
    std::printf("  IPC                : %.4f\n", tm.ipc());
    std::printf(
        "  stall cycles       : %llu (load-use=%llu muldiv=%llu icache=%llu dcache=%llu "
        "mispredict=%llu redirect=%llu memory-busy=%llu)\n",
        static_cast<unsigned long long>(tm.stall_total()),
        static_cast<unsigned long long>(tm.stall_count(rvtune::StallReason::LoadUse)),
        static_cast<unsigned long long>(tm.stall_count(rvtune::StallReason::MulDiv)),
        static_cast<unsigned long long>(tm.stall_count(rvtune::StallReason::ICache)),
        static_cast<unsigned long long>(tm.stall_count(rvtune::StallReason::DCache)),
        static_cast<unsigned long long>(tm.stall_count(rvtune::StallReason::BranchMispredict)),
        static_cast<unsigned long long>(tm.stall_count(rvtune::StallReason::Redirect)),
        static_cast<unsigned long long>(tm.stall_count(rvtune::StallReason::MemoryBusy)));
    std::printf("  branches           : %llu (mispredicts=%llu, rate=%.4f)\n",
                static_cast<unsigned long long>(tm.branches()),
                static_cast<unsigned long long>(tm.mispredicts()), tm.mispredict_rate());
    std::printf("  I$ access/miss     : %llu / %llu (miss rate %.4f)\n",
                static_cast<unsigned long long>(tm.icache().accesses()),
                static_cast<unsigned long long>(tm.icache().misses()), tm.icache().miss_rate());
    std::printf("  D$ access/miss     : %llu / %llu (miss rate %.4f)\n",
                static_cast<unsigned long long>(tm.dcache().accesses()),
                static_cast<unsigned long long>(tm.dcache().misses()), tm.dcache().miss_rate());
  }

  if (!opt.json_out.empty()) {
    std::time_t now = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&now));
    rvtune::RunMetadata meta;
    meta.elf_path = opt.elf;
    meta.config_path = opt.config.empty() ? "<defaults>" : opt.config;
    meta.timestamp = stamp;
    meta.entry = loader.entry();
    meta.halt = rvtune::trap_name(st.trap);
    meta.exit_code = st.trap_value;
    rvtune::JsonValue report = timing->build_report(loader, meta);
    std::ofstream out(opt.json_out, std::ios::binary);
    if (!out) {
      std::fprintf(stderr, "rvtune: cannot write JSON: %s\n", opt.json_out.c_str());
      return 1;
    }
    out << report.dump(2) << "\n";
    std::printf("  json report        : %s\n", opt.json_out.c_str());
  }

  if (!opt.signature.empty()) {
    uint32_t begin = 0, end = 0;
    for (const auto& s : loader.symbols()) {
      if (s.name == "begin_signature") begin = s.addr;
      if (s.name == "end_signature") end = s.addr;
    }
    std::ofstream out(opt.signature);
    if (!out || begin >= end) {
      std::fprintf(stderr, "rvtune: cannot write signature: %s\n", opt.signature.c_str());
      return 1;
    }
    char word[16];
    for (uint32_t addr = begin; addr < end; addr += 4) {
      std::snprintf(word, sizeof word, "%08x\n", mem.is_mapped(addr) ? mem.read32(addr) : 0u);
      out << word;
    }
  }

  if (st.trap == rvtune::Trap::Exit) {
    return static_cast<int>(st.trap_value);
  }
  return st.trap == rvtune::Trap::Breakpoint ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> args;
  for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);

  if (args.empty()) {
    print_usage(stderr);
    return 1;
  }
  const std::string cmd = args[0];
  std::vector<std::string> rest(args.begin() + 1, args.end());

  if (cmd == "help" || cmd == "-h" || cmd == "--help") {
    print_usage(stdout);
    return 0;
  }
  if (cmd == "version" || cmd == "--version") {
    std::printf("%s\n", kVersion);
    return 0;
  }
  if (cmd == "run") {
    return cmd_run(rest);
  }
  std::fprintf(stderr, "rvtune: unknown command '%s'\n\n", cmd.c_str());
  print_usage(stderr);
  return 1;
}

#pragma once
//
// Configuration for the timing model, loadable from JSON.
//
#include <cstdint>
#include <string>

#include "rvtune/json.h"

namespace rvtune {

struct CacheConfig {
  uint32_t size = 4096;        // bytes
  uint32_t line_size = 32;     // bytes
  uint32_t assoc = 2;          // ways
  uint32_t miss_penalty = 10;  // cycles
};

enum class PredictorType { AlwaysNotTaken, TwoBit };

struct TimingConfig {
  int schema_version = 1;
  int mul_latency = 3;         // cycles for MUL* results
  int div_latency = 12;        // cycles for DIV*/REM* results
  int load_latency = 2;        // cycles for a load hit
  int mispredict_penalty = 3;  // cycles added on a branch mispredict
  int div_by_zero_latency = 12;  // same as div_latency if not given
  int mulh_latency = 3;        // cycles for MULH* results; equals mul_latency if not given
  int store_latency = 1;       // cycles a store holds the pipeline when memory_blocks is set
  int redirect_penalty = 1;    // cycles added after a jump or a branch correctly predicted taken
  bool memory_blocks = false;  // loads and stores hold the pipeline until they are done
  bool muldiv_blocks = false;  // so do multiplications and divisions
  PredictorType predictor = PredictorType::TwoBit;
  int predictor_entries = 256;
  CacheConfig icache;
  CacheConfig dcache;

  static TimingConfig defaults();
  static TimingConfig from_json(const JsonValue& v);
  JsonValue to_json() const;
  static bool load_file(const std::string& path, TimingConfig& out, std::string& err);
};

const char* predictor_name(PredictorType t);

}  // namespace rvtune

#include "rvtune/config.h"

#include <fstream>
#include <sstream>

namespace rvtune {

const char* predictor_name(PredictorType t) {
  return t == PredictorType::AlwaysNotTaken ? "always-not-taken" : "2bit";
}

TimingConfig TimingConfig::defaults() {
  return TimingConfig{};
}

TimingConfig TimingConfig::from_json(const JsonValue& v) {
  TimingConfig c;
  c.schema_version = static_cast<int>(v.get_int("schema_version", c.schema_version));
  const JsonValue& p = v["pipeline"];
  if (p.is_object()) {
    c.mul_latency = static_cast<int>(p.get_int("mul_latency", c.mul_latency));
    c.div_latency = static_cast<int>(p.get_int("div_latency", c.div_latency));
    c.load_latency = static_cast<int>(p.get_int("load_latency", c.load_latency));
    c.mispredict_penalty = static_cast<int>(p.get_int("mispredict_penalty", c.mispredict_penalty));
    c.div_by_zero_latency =
        static_cast<int>(p.get_int("div_by_zero_latency", c.div_latency));
    c.mulh_latency = static_cast<int>(p.get_int("mulh_latency", c.mul_latency));
    c.store_latency = static_cast<int>(p.get_int("store_latency", c.store_latency));
    c.redirect_penalty = static_cast<int>(p.get_int("redirect_penalty", c.redirect_penalty));
    c.memory_blocks = p.get_int("memory_blocks", c.memory_blocks) != 0;
    c.muldiv_blocks = p.get_int("muldiv_blocks", c.muldiv_blocks) != 0;
    const JsonValue& bp = p["branch_predictor"];
    if (bp.is_object()) {
      std::string type = bp.get_string("type", "2bit");
      if (type == "always-not-taken" || type == "not-taken" || type == "static") {
        c.predictor = PredictorType::AlwaysNotTaken;
      } else {
        c.predictor = PredictorType::TwoBit;
      }
      c.predictor_entries = static_cast<int>(bp.get_int("entries", c.predictor_entries));
    }
    auto read_cache = [](const JsonValue& node, CacheConfig& cc) {
      if (!node.is_object()) return;
      cc.size = static_cast<uint32_t>(node.get_int("size", cc.size));
      cc.line_size = static_cast<uint32_t>(node.get_int("line_size", cc.line_size));
      cc.assoc = static_cast<uint32_t>(node.get_int("assoc", cc.assoc));
      cc.miss_penalty = static_cast<uint32_t>(node.get_int("miss_penalty", cc.miss_penalty));
    };
    read_cache(p["icache"], c.icache);
    read_cache(p["dcache"], c.dcache);
  }
  // Sanitize.
  if (c.icache.line_size == 0) c.icache.line_size = 32;
  if (c.dcache.line_size == 0) c.dcache.line_size = 32;
  if (c.icache.assoc == 0) c.icache.assoc = 1;
  if (c.dcache.assoc == 0) c.dcache.assoc = 1;
  if (c.predictor_entries <= 0) c.predictor_entries = 1;
  return c;
}

static JsonValue cache_to_json(const CacheConfig& cc) {
  JsonValue o = JsonValue::make_object();
  o.set("size", JsonValue(static_cast<long long>(cc.size)));
  o.set("line_size", JsonValue(static_cast<long long>(cc.line_size)));
  o.set("assoc", JsonValue(static_cast<long long>(cc.assoc)));
  o.set("miss_penalty", JsonValue(static_cast<long long>(cc.miss_penalty)));
  return o;
}

JsonValue TimingConfig::to_json() const {
  JsonValue root = JsonValue::make_object();
  root.set("schema_version", JsonValue(static_cast<long long>(schema_version)));
  JsonValue p = JsonValue::make_object();
  p.set("mul_latency", JsonValue(static_cast<long long>(mul_latency)));
  p.set("div_latency", JsonValue(static_cast<long long>(div_latency)));
  p.set("load_latency", JsonValue(static_cast<long long>(load_latency)));
  p.set("mispredict_penalty", JsonValue(static_cast<long long>(mispredict_penalty)));
  p.set("div_by_zero_latency", JsonValue(static_cast<long long>(div_by_zero_latency)));
  p.set("mulh_latency", JsonValue(static_cast<long long>(mulh_latency)));
  p.set("store_latency", JsonValue(static_cast<long long>(store_latency)));
  p.set("redirect_penalty", JsonValue(static_cast<long long>(redirect_penalty)));
  p.set("memory_blocks", JsonValue(static_cast<long long>(memory_blocks)));
  p.set("muldiv_blocks", JsonValue(static_cast<long long>(muldiv_blocks)));
  JsonValue bp = JsonValue::make_object();
  bp.set("type", JsonValue(std::string(predictor_name(predictor))));
  bp.set("entries", JsonValue(static_cast<long long>(predictor_entries)));
  p.set("branch_predictor", bp);
  p.set("icache", cache_to_json(icache));
  p.set("dcache", cache_to_json(dcache));
  root.set("pipeline", p);
  return root;
}

bool TimingConfig::load_file(const std::string& path, TimingConfig& out, std::string& err) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open config: " + path;
    return false;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  JsonValue v;
  if (!JsonValue::parse(ss.str(), v, err)) {
    err = path + ": " + err;
    return false;
  }
  out = from_json(v);
  return true;
}

}  // namespace rvtune

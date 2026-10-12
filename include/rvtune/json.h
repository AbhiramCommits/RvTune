#pragma once
//
// Minimal JSON value type with a recursive-descent parser and a deterministic
// (sorted-key) writer.  No external dependencies.
//
#include <map>
#include <string>
#include <vector>

namespace rvtune {

class JsonValue {
 public:
  enum class Type { Null, Bool, Int, Double, String, Array, Object };

  JsonValue() : type_(Type::Null) {}
  explicit JsonValue(bool b) : type_(Type::Bool), bool_(b) {}
  explicit JsonValue(long long i) : type_(Type::Int), int_(i) {}
  explicit JsonValue(double d) : type_(Type::Double), dbl_(d) {}
  explicit JsonValue(const std::string& s) : type_(Type::String), str_(s) {}
  explicit JsonValue(const char* s) : type_(Type::String), str_(s) {}

  static JsonValue make_object() {
    JsonValue v;
    v.type_ = Type::Object;
    return v;
  }
  static JsonValue make_array() {
    JsonValue v;
    v.type_ = Type::Array;
    return v;
  }

  Type type() const {
    return type_;
  }
  bool is_null() const {
    return type_ == Type::Null;
  }
  bool is_object() const {
    return type_ == Type::Object;
  }
  bool is_array() const {
    return type_ == Type::Array;
  }
  bool is_number() const {
    return type_ == Type::Int || type_ == Type::Double;
  }
  bool is_string() const {
    return type_ == Type::String;
  }
  bool is_bool() const {
    return type_ == Type::Bool;
  }

  // Object access (returns a null value if absent / wrong type).
  bool has(const std::string& key) const {
    return type_ == Type::Object && obj_.count(key) != 0;
  }
  const JsonValue& operator[](const std::string& key) const;
  void set(const std::string& key, JsonValue v) {
    type_ = Type::Object;
    obj_[key] = std::move(v);
  }
  const std::map<std::string, JsonValue>& object_items() const {
    return obj_;
  }

  // Array access.
  void push(JsonValue v) {
    type_ = Type::Array;
    arr_.push_back(std::move(v));
  }
  size_t size() const {
    if (type_ == Type::Array) return arr_.size();
    if (type_ == Type::Object) return obj_.size();
    return 0;
  }
  const JsonValue& at(size_t i) const {
    return arr_.at(i);
  }
  const std::vector<JsonValue>& items() const {
    return arr_;
  }

  // Scalar access with defaults.
  long long as_int(long long def = 0) const {
    if (type_ == Type::Int) return int_;
    if (type_ == Type::Double) return static_cast<long long>(dbl_);
    return def;
  }
  double as_double(double def = 0.0) const {
    if (type_ == Type::Double) return dbl_;
    if (type_ == Type::Int) return static_cast<double>(int_);
    return def;
  }
  bool as_bool(bool def = false) const {
    return type_ == Type::Bool ? bool_ : def;
  }
  std::string as_string(const std::string& def = "") const {
    return type_ == Type::String ? str_ : def;
  }

  // Convenience: read a nested key with a default.
  long long get_int(const std::string& key, long long def) const {
    return has(key) ? this->operator[](key).as_int(def) : def;
  }
  double get_double(const std::string& key, double def) const {
    return has(key) ? this->operator[](key).as_double(def) : def;
  }
  bool get_bool(const std::string& key, bool def) const {
    return has(key) ? this->operator[](key).as_bool(def) : def;
  }
  std::string get_string(const std::string& key, const std::string& def) const {
    return has(key) ? this->operator[](key).as_string(def) : def;
  }

  std::string dump(int indent = 0) const;

  static bool parse(const std::string& text, JsonValue& out, std::string& err);

 private:
  Type type_;
  bool bool_ = false;
  long long int_ = 0;
  double dbl_ = 0.0;
  std::string str_;
  std::vector<JsonValue> arr_;
  std::map<std::string, JsonValue> obj_;
};

}  // namespace rvtune

#include "rvtune/json.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace rvtune {

const JsonValue& JsonValue::operator[](const std::string& key) const {
  static const JsonValue kNull;
  if (type_ != Type::Object) return kNull;
  auto it = obj_.find(key);
  return it == obj_.end() ? kNull : it->second;
}

namespace {

void escape_string(std::ostream& os, const std::string& s) {
  os << '"';
  for (char c : s) {
    switch (c) {
      case '"':
        os << "\\\"";
        break;
      case '\\':
        os << "\\\\";
        break;
      case '\n':
        os << "\\n";
        break;
      case '\r':
        os << "\\r";
        break;
      case '\t':
        os << "\\t";
        break;
      default:
        os << c;
        break;
    }
  }
  os << '"';
}

void dump_impl(const JsonValue& v, std::ostream& os, int indent, int depth) {
  auto pad = [&](int d) {
    if (indent > 0) {
      os << '\n';
      for (int i = 0; i < d * indent; ++i) os << ' ';
    }
  };
  switch (v.type()) {
    case JsonValue::Type::Null:
      os << "null";
      break;
    case JsonValue::Type::Bool:
      os << (v.as_bool() ? "true" : "false");
      break;
    case JsonValue::Type::Int:
      os << v.as_int();
      break;
    case JsonValue::Type::Double: {
      char buf[64];
      std::snprintf(buf, sizeof buf, "%.6g", v.as_double());
      os << buf;
      break;
    }
    case JsonValue::Type::String:
      escape_string(os, v.as_string());
      break;
    case JsonValue::Type::Array: {
      os << '[';
      const auto& items = v.items();
      for (size_t i = 0; i < items.size(); ++i) {
        if (i) os << ',';
        pad(depth + 1);
        dump_impl(items[i], os, indent, depth + 1);
      }
      if (!items.empty()) pad(depth);
      os << ']';
      break;
    }
    case JsonValue::Type::Object: {
      os << '{';
      const auto& items = v.object_items();
      size_t i = 0;
      for (const auto& kv : items) {
        if (i++) os << ',';
        pad(depth + 1);
        escape_string(os, kv.first);
        os << (indent > 0 ? ": " : ":");
        dump_impl(kv.second, os, indent, depth + 1);
      }
      if (!items.empty()) pad(depth);
      os << '}';
      break;
    }
  }
}

struct Parser {
  const std::string& s;
  size_t i = 0;
  std::string err;

  explicit Parser(const std::string& text) : s(text) {}

  void skip_ws() {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
  }
  bool fail(const std::string& msg) {
    if (err.empty()) err = msg + " at offset " + std::to_string(i);
    return false;
  }

  bool parse_value(JsonValue& out) {
    skip_ws();
    if (i >= s.size()) return fail("unexpected end of input");
    char c = s[i];
    if (c == '{') return parse_object(out);
    if (c == '[') return parse_array(out);
    if (c == '"') {
      std::string str;
      if (!parse_string(str)) return false;
      out = JsonValue(str);
      return true;
    }
    if (c == 't' || c == 'f') {
      if (s.compare(i, 4, "true") == 0) {
        out = JsonValue(true);
        i += 4;
        return true;
      }
      if (s.compare(i, 5, "false") == 0) {
        out = JsonValue(false);
        i += 5;
        return true;
      }
      return fail("bad literal");
    }
    if (c == 'n') {
      if (s.compare(i, 4, "null") == 0) {
        out = JsonValue();
        i += 4;
        return true;
      }
      return fail("bad literal");
    }
    return parse_number(out);
  }

  bool parse_number(JsonValue& out) {
    size_t start = i;
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) ++i;
    bool is_double = false;
    while (i < s.size() && (std::isdigit(static_cast<unsigned char>(s[i])) || s[i] == '.' ||
                            s[i] == 'e' || s[i] == 'E' || s[i] == '+' || s[i] == '-')) {
      if (s[i] == '.' || s[i] == 'e' || s[i] == 'E') is_double = true;
      ++i;
    }
    if (i == start) return fail("expected number");
    std::string num = s.substr(start, i - start);
    if (is_double) {
      out = JsonValue(std::strtod(num.c_str(), nullptr));
    } else {
      out = JsonValue(static_cast<long long>(std::strtoll(num.c_str(), nullptr, 10)));
    }
    return true;
  }

  bool parse_string(std::string& out) {
    if (s[i] != '"') return fail("expected string");
    ++i;
    out.clear();
    while (i < s.size() && s[i] != '"') {
      char c = s[i++];
      if (c == '\\') {
        if (i >= s.size()) return fail("bad escape");
        char e = s[i++];
        switch (e) {
          case '"':
            out += '"';
            break;
          case '\\':
            out += '\\';
            break;
          case '/':
            out += '/';
            break;
          case 'n':
            out += '\n';
            break;
          case 't':
            out += '\t';
            break;
          case 'r':
            out += '\r';
            break;
          case 'b':
            out += '\b';
            break;
          case 'f':
            out += '\f';
            break;
          case 'u': {
            if (i + 4 > s.size()) return fail("bad \\u escape");
            unsigned code = 0;
            for (int k = 0; k < 4; ++k) {
              char h = s[i++];
              code <<= 4;
              if (h >= '0' && h <= '9')
                code |= static_cast<unsigned>(h - '0');
              else if (h >= 'a' && h <= 'f')
                code |= static_cast<unsigned>(h - 'a' + 10);
              else if (h >= 'A' && h <= 'F')
                code |= static_cast<unsigned>(h - 'A' + 10);
            }
            if (code < 0x80) {
              out += static_cast<char>(code);
            } else {
              out += '?';  // non-ASCII simplified
            }
            break;
          }
          default:
            return fail("unknown escape");
        }
      } else {
        out += c;
      }
    }
    if (i >= s.size()) return fail("unterminated string");
    ++i;  // closing quote
    return true;
  }

  bool parse_array(JsonValue& out) {
    out = JsonValue::make_array();
    ++i;  // [
    skip_ws();
    if (i < s.size() && s[i] == ']') {
      ++i;
      return true;
    }
    while (true) {
      JsonValue v;
      if (!parse_value(v)) return false;
      out.push(std::move(v));
      skip_ws();
      if (i >= s.size()) return fail("unterminated array");
      if (s[i] == ',') {
        ++i;
        continue;
      }
      if (s[i] == ']') {
        ++i;
        return true;
      }
      return fail("expected , or ] in array");
    }
  }

  bool parse_object(JsonValue& out) {
    out = JsonValue::make_object();
    ++i;  // {
    skip_ws();
    if (i < s.size() && s[i] == '}') {
      ++i;
      return true;
    }
    while (true) {
      skip_ws();
      std::string key;
      if (!parse_string(key)) return false;
      skip_ws();
      if (i >= s.size() || s[i] != ':') return fail("expected :");
      ++i;
      JsonValue v;
      if (!parse_value(v)) return false;
      out.set(key, std::move(v));
      skip_ws();
      if (i >= s.size()) return fail("unterminated object");
      if (s[i] == ',') {
        ++i;
        continue;
      }
      if (s[i] == '}') {
        ++i;
        return true;
      }
      return fail("expected , or } in object");
    }
  }
};

}  // namespace

std::string JsonValue::dump(int indent) const {
  std::ostringstream os;
  dump_impl(*this, os, indent, 0);
  return os.str();
}

bool JsonValue::parse(const std::string& text, JsonValue& out, std::string& err) {
  Parser p(text);
  if (!p.parse_value(out)) {
    err = p.err;
    return false;
  }
  p.skip_ws();
  if (p.i != text.size()) {
    err = "trailing characters after JSON value";
    return false;
  }
  return true;
}

}  // namespace rvtune

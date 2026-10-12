#pragma once
//
// 32-bit little-endian RISC-V ELF loader.
//
// Loads PT_LOAD segments into a Memory image, parses the section header table,
// extracts the static symbol table (.symtab/.strtab, falling back to
// .dynsym/.dynstr) for function attribution, and optionally decodes DWARF
// .debug_line into an address -> file:line table.
//
#include <cstdint>
#include <string>
#include <vector>

#include "rvtune/memory.h"

namespace rvtune {

struct Symbol {
  std::string name;
  uint32_t addr = 0;
  uint32_t size = 0;
};

struct LineEntry {
  uint32_t addr = 0;
  std::string file;
  int line = 0;
  bool end_sequence = false;
};

class LineTable {
 public:
  bool empty() const {
    return entries_.empty();
  }
  size_t size() const {
    return entries_.size();
  }
  const std::vector<LineEntry>& entries() const {
    return entries_;
  }
  void add(LineEntry e) {
    entries_.push_back(std::move(e));
  }
  void sort();

  // Nearest line-table row at or before pc, or nullptr.
  const LineEntry* lookup(uint32_t pc) const;

 private:
  std::vector<LineEntry> entries_;
};

struct Segment {
  uint32_t vaddr = 0;
  uint32_t filesz = 0;
  uint32_t memsz = 0;
  uint32_t flags = 0;
};

class ElfLoader {
 public:
  bool load_file(const std::string& path, Memory& mem, std::string& err);
  bool load_bytes(const std::vector<uint8_t>& bytes, Memory& mem, std::string& err);

  // Simple addr,file,line CSV fallback ("--linemap").
  bool load_linemap_csv(const std::string& path, std::string& err);

  uint32_t entry() const {
    return entry_;
  }
  uint32_t text_base() const {
    return text_base_;
  }
  size_t loaded_bytes() const {
    return loaded_bytes_;
  }

  const std::vector<Symbol>& symbols() const {
    return symbols_;
  }
  const std::vector<Symbol>& functions() const {
    return functions_;
  }
  const std::vector<Segment>& segments() const {
    return segments_;
  }
  const LineTable& line_table() const {
    return line_table_;
  }

  // Nearest enclosing function symbol (largest addr <= pc), or nullptr.
  const Symbol* function_for(uint32_t pc) const;

 private:
  bool parse(const std::vector<uint8_t>& bytes, Memory& mem, std::string& err);
  bool parse_symbols(const std::vector<uint8_t>& bytes);
  bool parse_debug_line(const std::vector<uint8_t>& bytes);
  void finalize();

  uint32_t entry_ = 0;
  uint32_t text_base_ = 0;
  size_t loaded_bytes_ = 0;
  std::vector<Symbol> symbols_;
  std::vector<Symbol> functions_;
  std::vector<Segment> segments_;
  LineTable line_table_;
  std::string default_file_;
};

}  // namespace rvtune

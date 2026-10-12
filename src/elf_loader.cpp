#include "rvtune/elf_loader.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

namespace rvtune {

namespace {

// --- ELF constants ---------------------------------------------------------
constexpr uint8_t kElfClass32 = 1;
constexpr uint8_t kElfDataLsb = 1;
constexpr uint16_t kEmRiscV = 243;
constexpr uint32_t kPtLoad = 1;
constexpr uint32_t kShtSymtab = 2;
constexpr uint8_t kSttObject = 1;
constexpr uint8_t kSttFunc = 2;

// --- little-endian readers -------------------------------------------------
uint16_t rd16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}
uint32_t rd32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

std::string read_cstr(const uint8_t* base, size_t size, uint32_t off) {
  if (off >= size) return {};
  const char* s = reinterpret_cast<const char*>(base + off);
  size_t maxlen = size - off;
  size_t len = 0;
  while (len < maxlen && s[len] != '\0') ++len;
  return std::string(s, len);
}

// --- tiny byte cursor for DWARF -------------------------------------------
struct Cursor {
  const uint8_t* p;
  const uint8_t* end;

  bool ok() const { return p <= end; }
  size_t remaining() const { return static_cast<size_t>(end - p); }

  uint8_t u8() {
    if (remaining() < 1) {
      p = end + 1;
      return 0;
    }
    return *p++;
  }
  uint16_t u16() {
    if (remaining() < 2) {
      p = end + 1;
      return 0;
    }
    uint16_t v = rd16(p);
    p += 2;
    return v;
  }
  uint32_t u32() {
    if (remaining() < 4) {
      p = end + 1;
      return 0;
    }
    uint32_t v = rd32(p);
    p += 4;
    return v;
  }
  uint64_t uleb() {
    uint64_t result = 0;
    int shift = 0;
    while (remaining() > 0) {
      uint8_t b = *p++;
      result |= static_cast<uint64_t>(b & 0x7f) << shift;
      if (!(b & 0x80)) break;
      shift += 7;
    }
    return result;
  }
  int64_t sleb() {
    int64_t result = 0;
    int shift = 0;
    uint8_t b = 0;
    do {
      if (remaining() == 0) {
        p = end + 1;
        return 0;
      }
      b = *p++;
      result |= static_cast<int64_t>(b & 0x7f) << shift;
      shift += 7;
    } while (b & 0x80);
    if (shift < 64 && (b & 0x40)) result |= -(static_cast<int64_t>(1) << shift);
    return result;
  }
  std::string cstr() {
    const char* s = reinterpret_cast<const char*>(p);
    size_t maxlen = remaining();
    size_t len = 0;
    while (len < maxlen && s[len] != '\0') ++len;
    std::string out(s, len);
    p += len;
    if (remaining() > 0) ++p;  // consume NUL
    return out;
  }
  void skip(size_t n) {
    if (remaining() < n) {
      p = end + 1;
    } else {
      p += n;
    }
  }
};

}  // namespace

void LineTable::sort() {
  std::stable_sort(entries_.begin(), entries_.end(),
                   [](const LineEntry& a, const LineEntry& b) { return a.addr < b.addr; });
}

const LineEntry* LineTable::lookup(uint32_t pc) const {
  if (entries_.empty()) return nullptr;
  auto it = std::upper_bound(entries_.begin(), entries_.end(), pc,
                             [](uint32_t v, const LineEntry& e) { return v < e.addr; });
  // step back over any end_sequence markers
  while (it != entries_.begin()) {
    --it;
    if (!it->end_sequence) return &*it;
  }
  return nullptr;
}

const Symbol* ElfLoader::function_for(uint32_t pc) const {
  if (functions_.empty()) return nullptr;
  auto it = std::upper_bound(functions_.begin(), functions_.end(), pc,
                             [](uint32_t v, const Symbol& s) { return v < s.addr; });
  if (it == functions_.begin()) return nullptr;
  --it;
  if (it->size != 0 && pc >= it->addr + it->size) return nullptr;
  return &*it;
}

bool ElfLoader::load_file(const std::string& path, Memory& mem, std::string& err) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    err = "cannot open ELF file: " + path;
    return false;
  }
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                             std::istreambuf_iterator<char>());
  return load_bytes(bytes, mem, err);
}

bool ElfLoader::load_bytes(const std::vector<uint8_t>& bytes, Memory& mem, std::string& err) {
  return parse(bytes, mem, err);
}

bool ElfLoader::load_linemap_csv(const std::string& path, std::string& err) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open linemap: " + path;
    return false;
  }
  std::string line;
  size_t lineno = 0;
  while (std::getline(in, line)) {
    ++lineno;
    if (line.empty() || line[0] == '#') continue;
    std::stringstream ss(line);
    std::string addr_s, file, line_s;
    if (!std::getline(ss, addr_s, ',')) continue;
    std::getline(ss, file, ',');
    std::getline(ss, line_s, ',');
    try {
      uint32_t addr = static_cast<uint32_t>(std::stoul(addr_s, nullptr, 0));
      int ln = line_s.empty() ? 0 : std::stoi(line_s);
      LineEntry e;
      e.addr = addr;
      e.file = file;
      e.line = ln;
      line_table_.add(std::move(e));
    } catch (const std::exception&) {
      err = "bad linemap line " + std::to_string(lineno);
      return false;
    }
  }
  line_table_.sort();
  return true;
}

bool ElfLoader::parse(const std::vector<uint8_t>& b, Memory& mem, std::string& err) {
  if (b.size() < 52) {
    err = "file too small to be an ELF32 header";
    return false;
  }
  const uint8_t* d = b.data();
  if (!(d[0] == 0x7f && d[1] == 'E' && d[2] == 'L' && d[3] == 'F')) {
    err = "not an ELF file (bad magic)";
    return false;
  }
  if (d[4] != kElfClass32) {
    err = "not an ELF32 file";
    return false;
  }
  if (d[5] != kElfDataLsb) {
    err = "not little-endian";
    return false;
  }
  uint16_t e_type = rd16(d + 16);
  uint16_t e_machine = rd16(d + 18);
  if (e_machine != kEmRiscV) {
    err = "not a RISC-V ELF (e_machine=" + std::to_string(e_machine) + ")";
    return false;
  }
  (void)e_type;
  entry_ = rd32(d + 24);
  uint32_t e_phoff = rd32(d + 28);
  uint32_t e_shoff = rd32(d + 32);
  uint16_t e_phentsize = rd16(d + 42);
  uint16_t e_phnum = rd16(d + 44);
  uint16_t e_shentsize = rd16(d + 46);
  uint16_t e_shnum = rd16(d + 48);

  // Program headers -> memory image.
  for (uint16_t i = 0; i < e_phnum; ++i) {
    uint32_t off = e_phoff + static_cast<uint32_t>(i) * e_phentsize;
    if (off + 32 > b.size()) {
      err = "program header out of bounds";
      return false;
    }
    const uint8_t* ph = d + off;
    uint32_t p_type = rd32(ph + 0);
    uint32_t p_offset = rd32(ph + 4);
    uint32_t p_vaddr = rd32(ph + 8);
    uint32_t p_filesz = rd32(ph + 16);
    uint32_t p_memsz = rd32(ph + 20);
    uint32_t p_flags = rd32(ph + 24);
    segments_.push_back(Segment{p_vaddr, p_filesz, p_memsz, p_flags});
    if (p_type != kPtLoad) continue;
    if (p_filesz > 0) {
      if (p_offset + p_filesz > b.size()) {
        err = "PT_LOAD file range out of bounds";
        return false;
      }
      mem.write_block(p_vaddr, d + p_offset, p_filesz);
      loaded_bytes_ += p_filesz;
      if (text_base_ == 0 || (p_flags & 1u) == 1u) {
        if (text_base_ == 0) text_base_ = p_vaddr;
      }
    }
    if (p_memsz > p_filesz) {
      mem.zero_block(p_vaddr + p_filesz, p_memsz - p_filesz);
    }
  }

  if (!parse_symbols(b)) {
    // Symbol table is not strictly required to run, but we warn via err only
    // when the caller asks; keep going with an empty table.
  }

  // Record raw section table for later line-map extraction.
  if (e_shoff != 0 && e_shnum != 0) {
    // find .debug_line by name using shstrtab
    uint16_t e_shstrndx = rd16(d + 50);
    if (e_shstrndx < e_shnum) {
      uint32_t shstr_off = e_shoff + static_cast<uint32_t>(e_shstrndx) * e_shentsize;
      if (shstr_off + 40 <= b.size()) {
        uint32_t strtab_off = rd32(d + shstr_off + 16);
        uint32_t strtab_size = rd32(d + shstr_off + 20);
        for (uint16_t i = 0; i < e_shnum; ++i) {
          uint32_t off = e_shoff + static_cast<uint32_t>(i) * e_shentsize;
          if (off + 40 > b.size()) break;
          const uint8_t* sh = d + off;
          uint32_t name_off = rd32(sh + 0);
          uint32_t type = rd32(sh + 4);
          std::string name = read_cstr(d + strtab_off, strtab_size, name_off);
          if (type == 1 && name == ".debug_line") {
            uint32_t data_off = rd32(sh + 16);
            uint32_t data_size = rd32(sh + 20);
            if (data_off + data_size <= b.size()) {
              std::vector<uint8_t> dbg(d + data_off, d + data_off + data_size);
              parse_debug_line(dbg);
            }
          }
        }
      }
    }
  }

  finalize();
  return true;
}

bool ElfLoader::parse_symbols(const std::vector<uint8_t>& b) {
  const uint8_t* d = b.data();
  uint32_t e_shoff = rd32(d + 32);
  uint16_t e_shentsize = rd16(d + 46);
  uint16_t e_shnum = rd16(d + 48);
  if (e_shoff == 0 || e_shnum == 0) return false;

  auto section = [&](uint16_t i, uint32_t* out_off, uint32_t* out_size, uint32_t* out_type,
                     uint32_t* out_link, uint32_t* out_name) -> bool {
    uint32_t off = e_shoff + static_cast<uint32_t>(i) * e_shentsize;
    if (off + 40 > b.size()) return false;
    const uint8_t* sh = d + off;
    if (out_name) *out_name = rd32(sh + 0);
    if (out_type) *out_type = rd32(sh + 4);
    if (out_off) *out_off = rd32(sh + 16);
    if (out_size) *out_size = rd32(sh + 20);
    if (out_link) *out_link = rd32(sh + 24);
    return true;
  };

  for (uint16_t i = 0; i < e_shnum; ++i) {
    uint32_t type = 0, link = 0, off = 0, size = 0;
    if (!section(i, &off, &size, &type, &link, nullptr)) continue;
    if (type != kShtSymtab && type != 11 /* .dynsym */) continue;
    // linked string table
    uint32_t stroff = 0, strsize = 0, strtype = 0, strlink = 0;
    if (!section(static_cast<uint16_t>(link), &stroff, &strsize, &strtype, &strlink, nullptr))
      continue;
    (void)strtype;
    (void)strlink;
    if (stroff + strsize > b.size() || off + size > b.size()) continue;
    const uint8_t* sym = d + off;
    const uint8_t* str = d + stroff;
    size_t count = size / 16;
    for (size_t s = 0; s < count; ++s) {
      const uint8_t* e = sym + s * 16;
      uint32_t st_name = rd32(e + 0);
      uint32_t st_value = rd32(e + 4);
      uint32_t st_size = rd32(e + 8);
      uint8_t st_info = e[12];
      uint8_t st_shndx = e[14];
      if (st_name == 0) continue;
      if (st_shndx == 0 /* SHN_UNDEF */) continue;
      std::string name = read_cstr(str, strsize, st_name);
      if (name.empty()) continue;
      Symbol symr{name, st_value, st_size};
      symbols_.push_back(symr);
      uint8_t stype = st_info & 0xf;
      if (stype == kSttFunc || (stype == kSttObject && st_size > 0)) {
        if (st_value != 0) functions_.push_back(symr);
      }
      if (stype == kSttFunc && st_value != 0) {
        // also include global function aliases
      }
    }
  }
  return true;
}

// Minimal DWARF .debug_line parser (versions 2/3/4). Version 5 uses a
// different, form-based header and is intentionally declined so callers can
// use the CSV linemap fallback instead.
bool ElfLoader::parse_debug_line(const std::vector<uint8_t>& dbg) {
  if (dbg.size() < 4) return false;
  Cursor c{dbg.data(), dbg.data() + dbg.size()};
  uint32_t unit_length = c.u32();
  if (unit_length == 0xffffffffu) return false;  // DWARF64 unsupported
  const uint8_t* unit_end = c.p + unit_length;
  if (unit_end > dbg.data() + dbg.size()) return false;
  Cursor u{c.p, unit_end};

  uint16_t version = u.u16();
  if (version < 2 || version > 4) return false;  // v5 uses form-based header
  uint32_t header_length = u.u32();
  const uint8_t* program_start = u.p + header_length;
  if (program_start > unit_end) return false;

  uint8_t min_inst_len = u.u8();
  if (version >= 4) (void)u.u8();  // max_ops_per_instruction
  uint8_t default_is_stmt = u.u8();
  int8_t line_base = static_cast<int8_t>(u.u8());
  uint8_t line_range = u.u8();
  if (line_range == 0) return false;
  uint8_t opcode_base = u.u8();
  std::vector<uint8_t> std_lens(opcode_base > 1 ? opcode_base - 1 : 0);
  for (auto& v : std_lens) v = u.u8();

  // include_directories (v2/3/4): NUL-terminated strings, empty list terminator.
  while (u.ok() && u.remaining() > 0) {
    std::string d = u.cstr();
    if (d.empty()) break;
  }
  // file_names: name, dir_index(ULEB), mtime(ULEB), length(ULEB)
  std::vector<std::string> files;
  while (u.ok() && u.remaining() > 0) {
    std::string f = u.cstr();
    if (f.empty()) break;
    (void)u.uleb();
    (void)u.uleb();
    (void)u.uleb();
    files.push_back(f);
  }

  uint32_t address = 0;
  int line = 1;
  uint32_t file_index = 1;
  bool is_stmt = default_is_stmt != 0;
  (void)is_stmt;

  auto emit = [&](bool end_seq) {
    LineEntry e;
    e.addr = address;
    e.line = line;
    e.end_sequence = end_seq;
    if (file_index >= 1 && file_index <= files.size()) {
      e.file = files[file_index - 1];
    } else if (!files.empty()) {
      e.file = files.front();
    }
    line_table_.add(std::move(e));
  };
  auto reset = [&]() {
    address = 0;
    line = 1;
    file_index = 1;
    is_stmt = default_is_stmt != 0;
  };

  Cursor p{program_start, unit_end};
  while (p.ok() && p.remaining() > 0) {
    uint8_t op = p.u8();
    if (op == 0) {
      uint64_t len = p.uleb();
      const uint8_t* next = p.p + len;
      uint8_t sub = p.u8();
      if (sub == 1) {  // DW_LNE_end_sequence
        emit(true);
        reset();
      } else if (sub == 2) {  // DW_LNE_set_address
        address = p.u32();     // 4-byte address for ELF32
      } else if (sub == 3) {   // DW_LNE_define_file
        (void)p.cstr();
        (void)p.uleb();
        (void)p.uleb();
        (void)p.uleb();
      }
      p.p = (next <= unit_end) ? next : unit_end + 1;
      continue;
    }
    if (op >= opcode_base) {
      uint8_t adjusted = static_cast<uint8_t>(op - opcode_base);
      address += static_cast<uint32_t>(min_inst_len) * (adjusted / line_range);
      line += line_base + static_cast<int>(adjusted % line_range);
      emit(false);
      continue;
    }
    switch (op) {
      case 1:  // DW_LNS_copy
        emit(false);
        break;
      case 2:  // advance_pc
        address += static_cast<uint32_t>(min_inst_len) * static_cast<uint32_t>(p.uleb());
        break;
      case 3:  // advance_line
        line += static_cast<int>(p.sleb());
        break;
      case 4:  // set_file
        file_index = static_cast<uint32_t>(p.uleb());
        break;
      case 5:  // set_column
        (void)p.uleb();
        break;
      case 6:  // negate_stmt
        is_stmt = !is_stmt;
        break;
      case 7:  // set_basic_block
        break;
      case 8: {  // const_add_pc
        uint8_t adjusted = static_cast<uint8_t>(255 - opcode_base);
        address += static_cast<uint32_t>(min_inst_len) * (adjusted / line_range);
        break;
      }
      case 9:  // fixed_advance_pc
        address += p.u16();
        break;
      case 10:  // set_prologue_end
      case 11:  // set_epilogue_begin
        break;
      case 12:  // set_isa
        (void)p.uleb();
        break;
      default: {
        size_t idx = static_cast<size_t>(op) - 1;
        if (idx < std_lens.size()) {
          for (uint8_t k = 0; k < std_lens[idx]; ++k) (void)p.uleb();
        }
        break;
      }
    }
  }
  line_table_.sort();
  return true;
}

void ElfLoader::finalize() {
  std::sort(functions_.begin(), functions_.end(),
            [](const Symbol& a, const Symbol& b) {
              if (a.addr != b.addr) return a.addr < b.addr;
              return a.size > b.size;
            });
  std::sort(symbols_.begin(), symbols_.end(),
            [](const Symbol& a, const Symbol& b) { return a.addr < b.addr; });
  if (text_base_ == 0) {
    uint32_t best = 0xffffffffu;
    for (const auto& f : functions_) best = std::min(best, f.addr);
    if (best != 0xffffffffu) text_base_ = best;
  }
}

}  // namespace rvtune

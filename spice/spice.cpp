#include "sgm/spice.h"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <mutex>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "expression.h"
#include "lines.h"
#include "sgm/device_types.h"
#include "text.h"

namespace sgm {
namespace {

// -- which device is it? ----------------------------------------------------------------------------------------------

bool is_one_of(std::string_view word, std::initializer_list<std::string_view> words) {
  return std::find(words.begin(), words.end(), word) != words.end();
}
bool has_one_of(std::string_view text, std::initializer_list<std::string_view> parts) {
  return std::any_of(parts.begin(), parts.end(), [&](std::string_view p) { return contains(text, p); });
}

/// Where a model name first says that it is an NMOS (letter = 'n') or a PMOS ('p'): nmos, pfet, nch, n_lvt, ulvtp ...
std::size_t find_mos(std::string_view name, char letter) {
  const auto flavour = [](char c) { return is_one_of(std::string_view(&c, 1), {"l", "s", "h", "r", "u"}); };
  const auto fits = [&](std::size_t i) {
    std::string_view s = name.substr(i);
    if (s[0] == letter && (starts_with(s.substr(1), "mos") || starts_with(s.substr(1), "fet"))) return true;
    if (flavour(s[0]) && s.size() >= 4 && s.substr(1, 2) == "vt" && s[3] == letter &&
        (s.size() == 4 || s[4] == '_' || is_digit(s[4]))) {
      return true;
    }
    if (i != 0 && s[0] != '_') return false;  // the rest only at the start of a word
    if (s[0] == '_') s.remove_prefix(1);
    if (s.empty() || s[0] != letter) return false;
    if (starts_with(s.substr(1), "ch")) return true;
    for (std::size_t k = 1; k <= 3 && k + 2 < s.size() && is_letter(s[k]); ++k) {
      if (flavour(s[k]) && s.substr(k + 1, 2) == "vt") return true;
    }
    return false;
  };
  for (std::size_t i = 0; i < name.size(); ++i) {
    if (fits(i)) return i;
  }
  return std::string_view::npos;
}

/// "nmos", "pmos", or nothing if the name does not say.
std::string_view mos_by_name(std::string_view model) {
  const std::size_t n = find_mos(model, 'n'), p = find_mos(model, 'p');
  return n == p ? "" : n < p ? "nmos" : "pmos";
}

bool is_capacitor_name(std::string_view s) {
  for (std::size_t i = s.find("cap"); i != std::string_view::npos; i = s.find("cap", i + 1)) {
    if (s.substr(i + 3, 1) != "t") return true;  // not "capture"
  }
  return has_one_of(s, {"mim", "mom", "varac"});
}
bool is_wire_name(std::string_view s) {
  return (starts_with(s, "rm") && s.size() > 2 && is_digit(s[2])) ||
         has_one_of(s, {"metres", "res_generic_m", "net_tie", "nettie", "jumper"});
}

const DeviceTypes& standard_types() {
  static const DeviceTypes types = DeviceTypes::standard();
  return types;
}

// -- cells ------------------------------------------------------------------------------------------------------------

struct Card {  // one device, such as "m1 d g s b nch w=1u l=30n"
  char letter;
  std::uint32_t line;
  std::string_view name;
  std::uint32_t word, words;            // range of CellText::words
  std::uint32_t parameter, parameters;  // range of CellText::parameters
};

struct CellText {
  std::string label;  // as it is written
  std::string file;
  std::uint32_t line = 0;
  std::size_t scope = 0;
  std::vector<std::string_view> ports;
  std::vector<Parameter> defaults;
  std::vector<Card> cards;
  std::vector<std::string_view> words;
  std::vector<Parameter> parameters;
  std::vector<std::pair<std::string_view, std::string_view>> joined;  // by .connect

  std::string_view word(const Card& c, std::size_t i) const { return words[c.word + i]; }
  std::string_view last_word(const Card& c) const { return words[c.word + c.words - 1]; }
  /// The text of a parameter. If it is given twice, the last one counts.
  std::string_view parameter(const Card& c, std::initializer_list<std::string_view> names) const {
    for (const std::string_view name : names) {
      for (std::uint32_t i = c.parameters; i-- > 0;) {
        if (parameters[c.parameter + i].name == name) return parameters[c.parameter + i].text;
      }
    }
    return {};
  }
  /// A macro model: one transistor or resistor with parasitics around it.
  bool is_wrapper() const {
    return cards.size() <= 12 && std::count_if(cards.begin(), cards.end(), [](const Card& c) {
                                   return is_one_of(std::string_view(&c.letter, 1), {"m", "x", "q"});
                                 }) <= 1;
  }
};

/// What a card stands for.
struct Meaning {
  enum class Kind { unclear, call, device } kind = Kind::unclear;
  std::string type;             // of the device
  std::uint32_t nets = 0;       // that many words are nets
  std::string_view model;
  std::string_view length, width, value;  // given by position
};

}  // namespace

// -- reading ----------------------------------------------------------------------------------------------------------

class SpiceReader::Library {
 public:
  explicit Library(SpiceOptions options) : options_(std::move(options)) {
    for (const auto& [name, type] : options_.models) known_models_.emplace(lower(name), type);
    for (std::string& name : options_.global_nets) name = lower(name);
  }

  void read_file(const std::string& path) {
    if (!seen_.insert(real_path(path)).second) return;
    std::string text;
    if (!load(path, text)) throw std::runtime_error("cannot read " + path);
    read_text(text, path);
  }

  void read_text(std::string_view text, const std::string& path) {
    Reading r;
    r.scope = scopes_.size();
    scopes_.emplace_back();
    r.top.label = std::filesystem::path(path).stem().string();
    r.top.file = path;
    r.top.line = 1;
    r.top.scope = r.scope;
    r.trail.push_back(real_path(path));
    const std::size_t before = cells_.size();
    feed(text, path, r);
    while (!r.open.empty()) {
      note(path + ": .subckt " + r.open.back().label + " has no .ends");
      close(r);
    }
    const bool flat = std::any_of(r.top.cards.begin(), r.top.cards.end(), [](const Card& c) {
      return is_one_of(std::string_view(&c.letter, 1), {"m", "x", "q"});
    });
    if (cells_.size() == before && flat) add(std::move(r.top));
  }

  const std::deque<CellText>& cells() const { return cells_; }
  Circuit flatten(const CellText& cell) const;

  /// The cell with the name that a card ends with, or nullptr. Cells in the same file come first.
  const CellText* called_by(const CellText& cell, const Card& card) const {
    if (card.letter != 'x' || card.words == 0) return nullptr;
    const std::string_view name = cell.last_word(card);
    for (const auto* table : {&scopes_[cell.scope], &everywhere_}) {
      if (const auto it = table->find(name); it != table->end()) return &cells_[it->second];
    }
    return nullptr;
  }

  void note(std::string text) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (notes_.size() < 1000) notes_.insert(std::move(text));
  }
  std::vector<std::string> notes() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return {notes_.begin(), notes_.end()};
  }
  std::vector<std::string> undefined() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return {undefined_.begin(), undefined_.end()};
  }

 private:
  class Flattener;

  bool is_global(std::string_view net) const {
    return globals_.count(net) != 0 || ends_with(net, "!") ||
           is_one_of(net, {"vdd", "vss", "vcc", "vee", "avdd", "avss", "dvdd", "dvss", "vddq", "vssq", "vpp", "vbb",
                           "vpwr", "vgnd"}) ||
           std::any_of(options_.global_nets.begin(), options_.global_nets.end(),
                       [&](const std::string& pattern) { return fits_pattern(net, pattern); });
  }

  Meaning meaning_of(const CellText& cell, const Card& card, const CellText* target) const;

  /// What is known while a file and its include files are being read.
  struct Reading {
    std::size_t scope = 0;
    CellText top;                    // cards outside of any .subckt
    std::vector<CellText> open;      // .subckt without .ends so far, they can be nested
    std::vector<std::string> trail;  // files that include each other
  };

  static std::string real_path(const std::string& path) {
    std::error_code error;
    const std::filesystem::path real = std::filesystem::weakly_canonical(path, error);
    return error ? path : real.string();
  }

  static bool load(const std::string& path, std::string& text) {
    std::error_code error;
    if (std::filesystem::is_directory(path, error)) return false;
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    if (starts_with(text, "\xEF\xBB\xBF")) text.erase(0, 3);
    return true;
  }

  static std::string with_environment(std::string_view text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
      if (text[i] != '$') {
        out.push_back(text[i]);
        continue;
      }
      const bool braces = text.substr(i + 1, 1) == "{";
      const std::size_t begin = i + (braces ? 2 : 1);
      std::size_t end = begin;
      while (end < text.size() && (is_letter(text[end]) || is_digit(text[end]) || text[end] == '_')) ++end;
      const char* const value = std::getenv(std::string(text.substr(begin, end - begin)).c_str());
      if (value == nullptr) {
        out.push_back('$');
        continue;
      }
      out += value;
      i = braces ? end : end - 1;
    }
    return out;
  }

  void feed(std::string_view text, const std::string& path, Reading& r) {
    Words words;
    for_each_line(text, [&](std::uint32_t line, std::string_view content) {
      words.split(content);
      if (words.size() == 0) return;
      const std::string head = lower(words[0]);
      CellText& here = r.open.empty() ? r.top : r.open.back();
      if (is_letter(head[0])) {
        // The first line of a netlist is its title, whatever it looks like.
        if (r.open.empty() && r.trail.size() == 1 && line == 1) return;
        words.make_lower();
        add_card(here, words, line);
      } else if (head[0] == '.') {
        command(head, words, path, line, here, r);
      }
    });
  }

  void command(const std::string& head, Words& words, const std::string& path, std::uint32_t line, CellText& here,
               Reading& r) {
    if (is_one_of(head, {".include", ".inc"}) && words.size() > 1) {
      include(std::string(words[1]), path, r);
    } else if (is_one_of(head, {".subckt", ".macro"}) && words.size() > 1) {
      CellText cell;
      cell.label = words[1];
      cell.file = path;
      cell.line = line;
      cell.scope = r.scope;
      words.make_lower();
      split(words, 2, cell.ports, cell.defaults);
      r.open.push_back(std::move(cell));
    } else if (is_one_of(head, {".ends", ".eom"})) {
      if (!r.open.empty()) close(r);
    } else if (is_one_of(head, {".param", ".params", ".parameter", ".parameters"})) {
      words.make_lower();
      std::vector<std::string_view> other;
      std::vector<Parameter> found;
      split(words, 1, other, found);
      if (r.open.empty()) {
        for (const Parameter& p : found) parameters_[p.name] = p.text;
      } else {
        here.defaults.insert(here.defaults.end(), found.begin(), found.end());
      }
    } else if (head == ".global") {
      words.make_lower();
      for (std::size_t i = 1; i < words.size(); ++i) globals_.insert(store_.keep(words[i]));
    } else if (head == ".model" && words.size() > 2) {
      words.make_lower();
      const std::string_view name = words[1], type = words[2];
      models_[store_.keep(name.substr(0, name.find('.')))] = store_.keep(type.substr(0, type.find('(')));
    } else if (head == ".connect" && words.size() > 2) {
      words.make_lower();
      here.joined.emplace_back(store_.keep(words[1]), store_.keep(words[2]));
    } else if (head == ".lib" && words.size() > 2) {
      note(".lib " + std::string(words[1]) + " was not opened: model libraries are not needed");
    } else if (head == ".if") {
      note(path + " uses .if blocks: every branch is read");
    }
  }

  void include(std::string name, const std::string& path, Reading& r) {
    name.erase(std::remove_if(name.begin(), name.end(), [](char c) { return c == '\'' || c == '"'; }), name.end());
    const std::string file = (std::filesystem::path(path).parent_path() / with_environment(name)).string();
    const std::string real = real_path(file);
    if (std::find(r.trail.begin(), r.trail.end(), real) != r.trail.end()) return;
    if (r.open.empty() && seen_.count(real) != 0) return;
    std::string text;
    if (!load(file, text)) {
      note(path + ": include file not found: " + name);
      return;
    }
    seen_.insert(real);
    r.trail.push_back(real);
    feed(text, file, r);
    r.trail.pop_back();
  }

  /// Sorts words from `first` on into plain ones and name=value.
  void split(const Words& words, std::size_t first, std::vector<std::string_view>& plain,
             std::vector<Parameter>& parameters) {
    for (std::size_t i = first; i < words.size(); ++i) {
      const std::string_view w = words[i];
      const std::size_t equals = w[0] == '\'' || w[0] == '"' ? std::string_view::npos : w.find('=');
      if (equals != std::string_view::npos) {
        const std::string_view kept = store_.keep(w);
        parameters.push_back({kept.substr(0, equals), kept.substr(equals + 1)});
      } else if (w != "/" && w != "params:") {
        plain.push_back(store_.keep(w));
      }
    }
  }

  void add_card(CellText& cell, const Words& words, std::uint32_t line) {
    Card card{};
    card.letter = words[0][0];
    card.line = line;
    card.name = store_.keep(words[0]);
    card.word = static_cast<std::uint32_t>(cell.words.size());
    card.parameter = static_cast<std::uint32_t>(cell.parameters.size());
    split(words, 1, cell.words, cell.parameters);
    card.words = static_cast<std::uint32_t>(cell.words.size()) - card.word;
    card.parameters = static_cast<std::uint32_t>(cell.parameters.size()) - card.parameter;
    cell.cards.push_back(card);
  }

  void close(Reading& r) {
    CellText cell = std::move(r.open.back());
    r.open.pop_back();
    add(std::move(cell));
  }

  void add(CellText&& cell) {
    const std::string_view name = store_.keep(lower(cell.label));
    const std::size_t number = cells_.size();
    if (!everywhere_.emplace(name, number).second) note("subckt " + cell.label + " is defined more than once");
    scopes_[cell.scope][name] = number;
    cells_.push_back(std::move(cell));
  }

  SpiceOptions options_;
  std::map<std::string, std::string, std::less<>> known_models_;  // from the options
  TextStore store_;
  std::deque<CellText> cells_;
  std::vector<std::unordered_map<std::string_view, std::size_t>> scopes_;  // cells of one file and what it includes
  std::unordered_map<std::string_view, std::size_t> everywhere_;
  std::unordered_set<std::string_view> globals_;
  std::unordered_map<std::string_view, std::string_view> models_;      // .model: name -> type
  std::unordered_map<std::string_view, std::string_view> parameters_;  // .param outside of cells
  std::unordered_set<std::string> seen_;                               // files
  mutable std::mutex mutex_;
  mutable std::set<std::string> notes_, undefined_;
};

/// Finds out what a card is. `target` is the cell with the name of its model, if there is one.
Meaning SpiceReader::Library::meaning_of(const CellText& cell, const Card& card, const CellText* target) const {
  Meaning out;
  const auto word = [&](std::size_t i) { return cell.word(card, i); };
  const auto given = [&](std::string_view name) { return !cell.parameter(card, {name}).empty(); };
  const auto device = [&](std::string type, std::uint32_t nets, std::string_view model) {
    out.kind = Meaning::Kind::device;
    out.type = std::move(type);
    out.nets = nets;
    out.model = model;
    if (const auto it = known_models_.find(model); it != known_models_.end()) {
      out.type = it->second == "block" ? box_type(model) : it->second;
    }
    return out;
  };
  const auto model_type = [&](std::string_view model) {
    const auto it = models_.find(model);
    return it == models_.end() ? std::string_view() : it->second;
  };
  /// Position of the model name. The bulk or substrate net in front of it can be missing.
  const auto find_model = [&](std::uint32_t first, std::uint32_t last) -> std::uint32_t {
    if (card.words <= first) return 0;
    const std::uint32_t top = std::min(last + 2, card.words - 1);
    for (std::uint32_t i = top; i >= first; --i) {
      if (known_models_.count(word(i)) != 0 || models_.count(word(i)) != 0 || !mos_by_name(word(i)).empty()) {
        return i;
      }
    }
    for (std::uint32_t i = std::min(last, top); i >= first; --i) {
      if (!spice_number(word(i))) return i;
    }
    return 0;
  };

  switch (card.letter) {
    case 'm':
    case 'j': {
      const std::uint32_t i = find_model(3, 4);
      if (i == 0) return out;
      const std::string_view model = word(i), known = model_type(model).substr(0, 1);
      std::string_view type = known == "n" ? "nmos" : known == "p" ? "pmos" : mos_by_name(model);
      for (const char c : {model.front(), model.back()}) {  // n12_ckt, p33 ... lvn, hvp
        if (type.empty() && (c == 'n' || c == 'p')) type = c == 'n' ? "nmos" : "pmos";
      }
      if (i + 1 < card.words) out.length = word(i + 1);
      if (i + 2 < card.words) out.width = word(i + 2);
      return device(std::string(type.empty() ? "mos" : type), i, model);
    }
    case 'q': {
      const std::uint32_t i = find_model(3, 4);
      if (i == 0) return out;
      const std::string text = std::string(model_type(word(i))) + " " + std::string(word(i));
      const bool pnp = contains(text, "pnp") || (!contains(text, "npn") && word(i)[0] == 'p');
      return device(pnp ? "pnp" : "npn", i, word(i));
    }
    case 'd':
      if (card.words < 2) return out;
      return device("diode", 2, card.words > 2 ? word(2) : "");
    case 'r':
    case 'c':
    case 'l': {
      if (card.words < 2) return out;
      std::string_view model = cell.parameter(card, {"cdl_model"});
      for (std::uint32_t i = 2; i < card.words; ++i) {
        const std::string_view w = word(i);
        if (w[0] == '\'' || w[0] == '"' || w[0] == '{' || spice_number(w)) {
          if (out.value.empty()) out.value = w;
        } else if (model.empty()) {
          model = w;
        }
      }
      return device(card.letter == 'r' ? "res" : card.letter == 'c' ? "cap" : "ind", 2, model);
    }
    case 'v':
    case 'i':
    case 'f':
    case 'h':
      if (card.words < 2) return out;
      return device(card.letter == 'v'   ? "vsource"
                    : card.letter == 'i' ? "isource"
                    : card.letter == 'f' ? "cccs"
                                         : "ccvs",
                    2, "");
    case 'e':
    case 'g': {  // the controlling nets count as pins, unless there is an expression or a table instead
      if (card.words < 2) return out;
      const bool four = card.words >= 5 && !contains(word(2), "(") && !is_one_of(word(2), {"poly", "vcvs", "vccs"});
      return device(card.letter == 'e' ? "vcvs" : "vccs", four ? 4 : 2, "");
    }
    case 'x':
      break;
    default:
      return out;
  }

  // An X card calls a cell. In a PDK it can also be the macro model of one transistor, resistor or capacitor.
  if (card.words == 0) return out;
  const std::string_view name = cell.last_word(card);
  const std::uint32_t nets = card.words - 1;
  if (known_models_.count(name) != 0) return device("", nets, name);
  const bool sized = given("l") && (given("w") || given("nfin"));
  const bool plain_mos = (name[0] == 'n' || name[0] == 'p') &&
                         (name.substr(1, 2) == "ch" || name.substr(1, 3) == "mos" || name.substr(1, 3) == "fet");
  const std::string_view mos = mos_by_name(name);
  std::string type;
  if (has_one_of(name, {"npn", "pnp"}) && nets >= 3 && nets <= 4) {
    type = contains(name, "npn") ? "npn" : "pnp";
  } else if (nets >= 3 && nets <= 6 && !mos.empty() && (sized || plain_mos)) {
    type = mos;
  } else if (nets >= 4 && nets <= 6 && sized && !is_capacitor_name(name) && !contains(name, "res")) {
    type = name[0] == 'n' ? "nmos" : name[0] == 'p' ? "pmos" : "mos";  // "mos": its well decides
  } else if (nets >= 2 && nets <= 3) {
    if (is_capacitor_name(name) || (name[0] == 'c' && (sized || given("c")))) {
      type = "cap";
    } else if (((name[0] == 'r' || has_one_of(name, {"res", "poly"})) && (given("l") || given("r"))) ||
               is_wire_name(name)) {
      type = "res";
    } else if (contains(name, "dio") || (name[0] == 'd' && given("area"))) {
      type = "diode";
    }
  }
  if (target != nullptr && (type.empty() || !target->is_wrapper())) {
    out.kind = Meaning::Kind::call;
    out.nets = nets;
    out.model = name;
    return out;
  }
  if (type.empty()) {
    const std::lock_guard<std::mutex> lock(mutex_);
    undefined_.emplace(name);
    type = box_type(name);
  }
  return device(std::move(type), nets, name);
}

// -- flattening -------------------------------------------------------------------------------------------------------

/// Expands every call of a cell.
class SpiceReader::Library::Flattener {
 public:
  Flattener(const Library& library, const CellText& cell) : library_(library) {
    out_.name = cell.label;
    out_.source = cell.file + ":" + std::to_string(cell.line);
    Level level{cell, nullptr, "", {}, {}, 1};
    for (const std::string_view port : cell.ports) {
      const std::uint32_t n = new_net(std::string(port));
      out_.nets[n].port = true;
      level.nets.emplace(port, n);
      shared_.emplace(port, n);  // a global net of the same name inside a cell is the same net
    }
    expand(level);
  }
  Circuit result() { return std::move(out_); }

 private:
  struct Level {
    const CellText& cell;
    const Level* caller;
    std::string prefix;
    std::unordered_map<std::string_view, std::uint32_t> nets;
    Scope scope;
    double copies;
  };

  std::uint32_t new_net(std::string name) {
    out_.nets.push_back({std::move(name), Role::automatic, false});
    return static_cast<std::uint32_t>(out_.nets.size() - 1);
  }

  std::uint32_t net(Level& level, std::string_view name) {
    if (const auto it = level.nets.find(name); it != level.nets.end()) return it->second;
    const bool ground = is_one_of(name, {"0", "gnd", "gnd!", "ground"});
    std::uint32_t n;
    if (ground || library_.is_global(name)) {
      const std::string_view shared = ground ? std::string_view("0") : name;
      if (!ground && level.caller != nullptr && !ends_with(name, "!")) {
        library_.note(level.cell.label + " uses " + std::string(name) + " without a port: taken as a global net");
      }
      const auto it = shared_.find(shared);
      if (it != shared_.end()) {
        n = it->second;
      } else {
        n = new_net(std::string(shared));
        out_.nets[n].port = true;
        shared_.emplace(shared, n);
      }
    } else {
      n = new_net(level.prefix + std::string(name));
    }
    level.nets.emplace(name, n);
    return n;
  }

  void expand(Level& level) {
    const CellText& cell = level.cell;
    level.scope.own = &cell.defaults;
    level.scope.global = &library_.parameters_;
    for (const auto& [a, b] : cell.joined) add_wire(level.prefix + "connect", net(level, a), net(level, b));
    for (const Card& card : cell.cards) {
      const CellText* const target = library_.called_by(cell, card);
      const Meaning meaning = library_.meaning_of(cell, card, target);
      switch (meaning.kind) {
        case Meaning::Kind::unclear:
          library_.note(cell.file + ":" + std::to_string(card.line) + ": " + std::string(card.name) +
                        " was not understood and is ignored");
          break;
        case Meaning::Kind::call: call(level, card, *target); break;
        case Meaning::Kind::device: add_device(level, card, meaning); break;
      }
    }
  }

  void call(Level& level, const Card& card, const CellText& target) {
    const CellText& cell = level.cell;
    for (const Level* l = &level; l != nullptr; l = l->caller) {
      if (&l->cell != &target) continue;
      library_.note(target.label + " calls itself: the call is ignored");
      return;
    }
    const std::size_t nets = card.words - 1;
    if (nets != target.ports.size()) {
      library_.note(cell.label + ": " + std::string(card.name) + " has " + std::to_string(nets) + " nets, but " +
                    target.label + " has " + std::to_string(target.ports.size()) + " ports");
    }
    Level inner{target, &level, level.prefix + std::string(card.name) + ".", {}, {}, level.copies};
    for (std::size_t i = 0; i < std::min(nets, target.ports.size()); ++i) {
      inner.nets.emplace(target.ports[i], net(level, cell.word(card, i)));
    }
    for (std::uint32_t i = card.parameters; i-- > 0;) {  // the last one counts, so it has to be found first
      const Parameter& p = cell.parameters[card.parameter + i];
      if (const std::optional<double> value = spice_value(p.text, level.scope)) {
        inner.scope.given.emplace_back(p.name, *value);
      }
    }
    if (const std::string_view m = cell.parameter(card, {"m"}); !m.empty()) {
      const double times = spice_value(m, level.scope).value_or(1);
      if (times != 0) inner.copies *= times;
    }
    expand(inner);
  }

  void add_device(Level& level, const Card& card, const Meaning& meaning) {
    const CellText& cell = level.cell;
    if (out_.devices.size() >= library_.options_.max_devices) {
      throw std::length_error(out_.name + " has more than " + std::to_string(library_.options_.max_devices) + " devices");
    }
    Device d;
    d.name = level.prefix + std::string(card.name);
    d.type = meaning.type;
    for (std::uint32_t i = 0; i < meaning.nets; ++i) d.pins.push_back(net(level, cell.word(card, i)));

    const DeviceType* const type = standard_types().find(d.type);
    const Behaviour behaviour = type == nullptr ? Behaviour::block : type->behaviour;
    const auto value = [&](std::initializer_list<std::string_view> names, std::string_view by_position = {}) {
      const std::string_view text = by_position.empty() ? cell.parameter(card, names) : by_position;
      return text.empty() ? 0.0 : spice_value(text, level.scope).value_or(0);
    };
    // "r1 a b 10k", "r1 a b r=10k" or "r1 a b rload", where rload is a parameter
    const std::string_view letter = behaviour == Behaviour::resistor ? "r" : "c";
    std::string_view main = meaning.value.empty() ? cell.parameter(card, {letter}) : meaning.value;
    if (main.empty() && !meaning.model.empty() && spice_value(meaning.model, level.scope)) main = meaning.model;
    double copies = value({"m", "mult", "multi"});
    copies = (copies > 0 ? copies : 1) * level.copies;
    double length = value({"l", "lr"}), width = value({"w", "wr"});
    bool wire = false;
    switch (behaviour) {
      case Behaviour::transistor: {
        if (length <= 0) length = value({}, meaning.length);
        if (width <= 0) width = value({}, meaning.width);
        if (width <= 0) {  // a fin counts as roughly 0.1 um
          const double fingers = value({"nf", "nfinger", "fingers"});
          width = 1e-7 * value({"nfin", "nfins"}) * (fingers > 0 ? fingers : 1);
        }
        if (width > 0 && length > 0) d.size = width / length * copies;
        break;
      }
      case Behaviour::resistor: {
        const std::optional<double> ohms = spice_value(main, level.scope);
        wire = d.type == "res" && (is_wire_name(meaning.model) || (ohms && *ohms <= library_.options_.short_ohms));
        if (ohms && *ohms > 0) d.size = *ohms / copies;
        if (main.empty() && length > 0 && width > 0) d.size = length / width / copies;  // squares
        break;
      }
      case Behaviour::capacitor:
        if (const std::optional<double> farads = spice_value(main, level.scope); farads && *farads > 0) {
          d.size = *farads * copies;
        } else if (length > 0 && width > 0) {
          d.size = length * width * copies;
        }
        break;
      default: {
        const double area = value({"area"});
        d.size = (area > 0 ? area : 1) * copies;
        break;
      }
    }
    if (d.type == "vsource") wire = is_zero_volts(cell, card, level);
    // Wells and substrates around a device do not matter.
    const std::size_t pins = type == nullptr                      ? d.pins.size()
                             : behaviour == Behaviour::transistor ? 4
                             : behaviour == Behaviour::block      ? type->pins.size()
                                                                  : 2;
    if (d.pins.size() > pins) d.pins.resize(pins);
    if (wire) {
      add_wire(std::move(d.name), d.pins[0], d.pins[1]);
    } else {
      out_.devices.push_back(std::move(d));
    }
  }

  /// A source of 0 V, as it is used to measure a current.
  bool is_zero_volts(const CellText& cell, const Card& card, const Level& level) const {
    std::string_view volts = cell.parameter(card, {"dc"});
    for (std::uint32_t i = card.words; i-- > 2;) {
      if (cell.word(card, i) != "dc") volts = cell.word(card, i);
    }
    return !volts.empty() && spice_value(volts, level.scope) == 0.0;
  }

  void add_wire(std::string name, std::uint32_t a, std::uint32_t b) {
    out_.devices.push_back({std::move(name), "wire", {a, b}, 0});
  }

  const Library& library_;
  Circuit out_;
  std::unordered_map<std::string_view, std::uint32_t> shared_;  // nets that are the same in every cell
};

Circuit SpiceReader::Library::flatten(const CellText& cell) const { return Flattener(*this, cell).result(); }

// -- the public interface ---------------------------------------------------------------------------------------------

std::string box_type(std::string_view cell) {  // a cell must not be taken for a resistor because it is called "r"
  return (standard_types().find(cell) != nullptr ? "x:" : "") + lower(cell);
}

SpiceReader::SpiceReader(SpiceOptions options) : library_(std::make_unique<Library>(std::move(options))) {}
SpiceReader::~SpiceReader() = default;
SpiceReader::SpiceReader(SpiceReader&&) noexcept = default;
SpiceReader& SpiceReader::operator=(SpiceReader&&) noexcept = default;

void SpiceReader::read_file(const std::string& path) { library_->read_file(path); }
void SpiceReader::read_text(std::string_view text, const std::string& path) { library_->read_text(text, path); }
std::vector<std::string> SpiceReader::notes() const { return library_->notes(); }
std::vector<std::string> SpiceReader::undefined() const { return library_->undefined(); }

std::vector<SpiceReader::Cell> SpiceReader::cells() const {
  std::unordered_set<const CellText*> called;
  for (const CellText& cell : library_->cells()) {
    for (const Card& card : cell.cards) called.insert(library_->called_by(cell, card));
  }
  std::vector<Cell> out;
  for (const CellText& c : library_->cells()) {
    out.push_back({c.label, c.file + ":" + std::to_string(c.line), called.count(&c) != 0,
                   !mos_by_name(lower(c.label)).empty() && c.is_wrapper()});
  }
  return out;
}

Circuit SpiceReader::flatten(std::size_t cell) const {
  return library_->flatten(library_->cells().at(cell));
}

}  // namespace sgm

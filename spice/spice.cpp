#include "sgm/spice.h"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "devices.h"
#include "expression.h"
#include "lines.h"
#include "text.h"

namespace sgm {
namespace {

bool is_one_of(std::string_view word, std::initializer_list<std::string_view> words) {
  return std::find(words.begin(), words.end(), word) != words.end();
}

// -- cells ------------------------------------------------------------------------------------------------------------

struct Card {  // one device, such as "m1 d g s b nch w=1u l=30n"
  char letter;
  bool is_active() const { return letter == 'm' || letter == 'x' || letter == 'q'; }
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
  bool included = false;
  std::vector<std::string_view> ports;
  std::vector<Parameter> defaults;
  std::vector<Card> cards;
  std::vector<std::string_view> words;
  std::vector<Parameter> parameters;
  std::vector<std::pair<std::string_view, std::string_view>> joined;  // by .connect

  std::string_view word(const Card& c, std::size_t i) const { return words[c.word + i]; }
  std::string_view last_word(const Card& c) const { return words[c.word + c.words - 1]; }
  /// The text of a parameter. If it is given twice, the last one counts.
  std::string_view parameter(const Card& c, std::string_view name) const {
    for (std::uint32_t i = c.parameters; i-- > 0;) {
      if (parameters[c.parameter + i].name == name) return parameters[c.parameter + i].text;
    }
    return {};
  }
  bool is_macro_sized() const {
    const auto active = std::count_if(cards.begin(), cards.end(), [](const Card& c) { return c.is_active(); });
    return sgm::is_macro_sized(cards.size(), static_cast<std::size_t>(active));
  }
  /// The model of one transistor in a PDK
  bool is_wrapper() const { return is_macro_sized() && !mos_by_name(lower(label)).empty(); }
};

/// What a card stands for.
struct Meaning {
  enum class Kind { unclear, call, device } kind = Kind::unclear;
  std::string type;             // of the device
  std::uint32_t nets = 0;       // that many words are nets
  std::string_view model;
  std::string_view length, width, area, value;  // given by position
};

}  // namespace

// -- reading ----------------------------------------------------------------------------------------------------------

class SpiceReader::Library {
 public:
  explicit Library(const SpiceOptions& options) : rules_(options) {}

  void read_file(const std::string& path) {
    const std::string real = real_path(path);
    if (!seen_.insert(real).second) {
      for (const std::size_t i : in_included_file_[real]) cells_[i].included = false;
      return;
    }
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
      remarks_.note(path + ": .subckt " + r.open.back().label + " has no .ends");
      close(r);
    }
    TopLevel lines;
    for (const Card& c : r.top.cards) {
      if (is_one_of(std::string_view(&c.letter, 1), {"m", "q", "j"}) ||
          (c.letter == 'x' && !type_of_macro(r.top, c).empty())) {
        ++lines.transistors;
      } else if (c.letter == 'x') {
        ++lines.calls;
      }
    }
    std::size_t circuits = 0, included = 0;
    for (std::size_t i = before; i < cells_.size(); ++i) {
      if (cells_[i].is_wrapper()) continue;
      ++circuits;
      if (cells_[i].included) ++included;
    }
    const bool is_circuit = lines.is_circuit(circuits);
    if (circuits == included && !is_circuit) {  // the file stands for the ones that it includes
      for (std::size_t i = before; i < cells_.size(); ++i) cells_[i].included = false;
    }
    if (is_circuit) add(std::move(r.top), {});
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

  Remarks& remarks() const { return remarks_; }

 private:
  class Flattener;

  Meaning meaning_of(const CellText& cell, const Card& card, const CellText* target) const;

  /// The device that an X card stands for if it calls a macro model, see macro_type().
  static std::string_view type_of_macro(const CellText& cell, const Card& card) {
    if (card.words == 0) return {};
    const auto given = [&](std::string_view name) { return !cell.parameter(card, name).empty(); };
    return macro_type(cell.last_word(card), card.words - 1,
                      {given("l"), given("w"), given("nfin"), given("r"), given("c"), given("area")});
  }

  /// What is known while a file and its include files are being read.
  struct Reading {
    std::size_t scope = 0;
    CellText top;                    // cards outside of any .subckt
    std::vector<CellText> open;      // .subckt without .ends so far, they can be nested
    std::vector<std::string> trail;  // files that include each other
    bool done = false;               // the rest belongs to other simulations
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
      if (r.done) return;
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
      remarks_.note(".lib " + std::string(words[1]) + " was not opened: model libraries are not needed");
    } else if (head == ".alter") {
      r.done = true;
    } else if (head == ".if") {
      remarks_.note(path + " uses .if blocks: every branch is read");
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
      remarks_.note(path + ": include file not found: " + name);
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
    if (card.letter == 'e' || card.letter == 'g') {  // "e1 a b vcvs c d 2" is "e1 a b c d 2"
      const auto first = cell.words.begin() + card.word;
      const auto is_keyword = [](std::string_view w) { return w == "vcvs" || w == "vccs"; };
      cell.words.erase(std::remove_if(first, cell.words.end(), is_keyword), cell.words.end());
    }
    card.words = static_cast<std::uint32_t>(cell.words.size()) - card.word;
    card.parameters = static_cast<std::uint32_t>(cell.parameters.size()) - card.parameter;
    cell.cards.push_back(card);
  }

  void close(Reading& r) {
    CellText cell = std::move(r.open.back());
    r.open.pop_back();
    add(std::move(cell), r.trail.size() > 1 ? r.trail.back() : std::string());
  }

  /// `included` is the file that holds the cell, if another one includes it.
  void add(CellText&& cell, const std::string& included) {
    const std::string_view name = store_.keep(lower(cell.label));
    const std::size_t number = cells_.size();
    cell.included = !included.empty();
    if (cell.included) in_included_file_[included].push_back(number);
    if (!everywhere_.emplace(name, number).second) remarks_.note("subckt " + cell.label + " is defined more than once");
    scopes_[cell.scope][name] = number;
    cells_.push_back(std::move(cell));
  }

  Rules rules_;
  TextStore store_;
  std::deque<CellText> cells_;
  std::vector<std::unordered_map<std::string_view, std::size_t>> scopes_;  // cells of one file and what it includes
  std::unordered_map<std::string_view, std::size_t> everywhere_;
  std::unordered_set<std::string_view> globals_;
  std::unordered_map<std::string_view, std::string_view> models_;      // .model: name -> type
  std::unordered_map<std::string_view, std::string_view> parameters_;  // .param outside of cells
  std::unordered_set<std::string> seen_;                               // files
  std::unordered_map<std::string, std::vector<std::size_t>> in_included_file_;  // cells
  mutable Remarks remarks_;
};

/// Finds out what a card is. `target` is the cell with the name of its model, if there is one.
Meaning SpiceReader::Library::meaning_of(const CellText& cell, const Card& card, const CellText* target) const {
  Meaning out;
  const auto word = [&](std::size_t i) { return cell.word(card, i); };
  const auto device = [&](std::string_view type, std::uint32_t nets, std::string_view model) {
    const std::string* const chosen = rules_.chosen(model);
    out.kind = Meaning::Kind::device;
    out.type = chosen != nullptr ? *chosen : std::string(type);
    out.nets = nets;
    out.model = model;
    return out;
  };
  const auto model_type = [&](std::string_view model) {  // in its .model card
    const auto it = models_.find(model);
    return it == models_.end() ? std::string_view() : it->second;
  };
  /// Position of the model name. The bulk or substrate net in front of it can be missing.
  const auto find_model = [&](std::uint32_t first, std::uint32_t last) -> std::uint32_t {
    if (card.words <= first) return 0;
    const std::uint32_t top = std::min(last + 2, card.words - 1);
    for (std::uint32_t i = top; i >= first; --i) {
      if (rules_.chosen(word(i)) != nullptr || models_.count(word(i)) != 0 || !mos_by_name(word(i)).empty()) {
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
      if (i + 1 < card.words) out.length = word(i + 1);
      if (i + 2 < card.words) out.width = word(i + 2);
      return device(transistor_type(word(i), model_type(word(i))), i, word(i));
    }
    case 'q': {
      const std::uint32_t i = find_model(3, 4);
      if (i == 0) return out;
      if (i + 1 < card.words) out.area = word(i + 1);
      return device(bipolar_type(word(i), model_type(word(i))), i, word(i));
    }
    case 'd':
      if (card.words < 2) return out;
      if (card.words > 3) out.area = word(3);
      return device("diode", 2, card.words > 2 ? word(2) : "");
    case 'r':
    case 'c':
    case 'l': {
      if (card.words < 2) return out;
      std::string_view model = cell.parameter(card, "cdl_model");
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
      const bool four = card.words >= 5 && !contains(word(2), "(") && word(2) != "poly";
      return device(card.letter == 'e' ? "vcvs" : "vccs", four ? 4 : 2, "");
    }
    case 'x':
      break;
    default:
      return out;
  }

  if (card.words == 0) return out;
  const std::string_view name = cell.last_word(card);
  const std::uint32_t nets = card.words - 1;
  if (rules_.chosen(name) != nullptr) return device("", nets, name);
  const std::string_view type = type_of_macro(cell, card);
  if (target != nullptr && (type.empty() || !target->is_macro_sized())) {
    out.kind = Meaning::Kind::call;
    out.nets = nets;
    out.model = name;
    return out;
  }
  if (!type.empty()) return device(type, nets, name);
  remarks_.undefined(name);
  return device(box_type(name), nets, name);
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
      if (level.nets.count(net_key(port)) != 0) continue;
      const std::uint32_t n = new_net(std::string(port));
      out_.nets[n].port = true;
      level.nets.emplace(net_key(port), n);
      shared_.emplace(net_key(port), n);  // a global net of the same name inside a cell is the same net
    }
    expand(level);
  }
  Circuit result() { return std::move(out_); }

 private:
  struct Level {
    const CellText& cell;
    const Level* caller;
    std::string prefix;
    std::unordered_map<std::string_view, std::uint32_t> nets;  // by net_key()
    Scope scope;
    double copies;
  };

  std::uint32_t new_net(std::string name) {
    out_.nets.push_back({std::move(name), Role::automatic, false});
    return static_cast<std::uint32_t>(out_.nets.size() - 1);
  }

  std::uint32_t net(Level& level, std::string_view name) {
    name = net_key(name);  // where a port has a name of the ground, all of them mean this port, as in HSPICE
    if (const auto it = level.nets.find(name); it != level.nets.end()) return it->second;
    std::uint32_t n;
    if (name == "0" || library_.rules_.is_shared(name)) {
      if (name != "0" && level.caller != nullptr && !ends_with(name, "!")) {
        library_.remarks_.note(level.cell.label + " uses " + std::string(name) + " without a port: taken as a global net");
      }
      const auto it = shared_.find(name);
      if (it != shared_.end()) {
        n = it->second;
      } else {
        n = new_net(std::string(name));
        out_.nets[n].global = true;
        shared_.emplace(name, n);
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
    for (const auto& [a, b] : cell.joined) add({level.prefix + "connect", "wire", {net(level, a), net(level, b)}, 0});
    for (const Card& card : cell.cards) {
      const CellText* const target = library_.called_by(cell, card);
      const Meaning meaning = library_.meaning_of(cell, card, target);
      switch (meaning.kind) {
        case Meaning::Kind::unclear:
          library_.remarks_.note(cell.file + ":" + std::to_string(card.line) + ": " + std::string(card.name) +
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
      library_.remarks_.note(target.label + " calls itself: the call is ignored");
      return;
    }
    const std::size_t nets = card.words - 1;
    if (nets != target.ports.size()) {
      library_.remarks_.note(cell.label + ": " + std::string(card.name) + " has " + std::to_string(nets) + " nets, but " +
                    target.label + " has " + std::to_string(target.ports.size()) + " ports");
    }
    Level inner{target, &level, level.prefix + std::string(card.name) + ".", {}, {}, level.copies};
    for (std::size_t i = 0; i < std::min(nets, target.ports.size()); ++i) {
      inner.nets.emplace(net_key(target.ports[i]), net(level, cell.word(card, i)));
    }
    for (std::uint32_t i = card.parameters; i-- > 0;) {  // the last one counts, so it has to be found first
      const Parameter& p = cell.parameters[card.parameter + i];
      if (const std::optional<double> value = spice_value(p.text, level.scope)) {
        inner.scope.given.emplace_back(p.name, *value);
      }
    }
    if (const std::string_view m = cell.parameter(card, "m"); !m.empty()) {
      const double times = spice_value(m, level.scope).value_or(1);
      if (times != 0) inner.copies *= times;
    }
    expand(inner);
  }

  void add_device(Level& level, const Card& card, const Meaning& meaning) {
    const CellText& cell = level.cell;
    std::vector<std::uint32_t> pins;
    for (std::uint32_t i = 0; i < meaning.nets; ++i) pins.push_back(net(level, cell.word(card, i)));

    const auto computed = [&](std::string_view text) -> std::optional<double> {
      if (text.empty()) return {};
      return spice_value(text, level.scope).value_or(std::numeric_limits<double>::quiet_NaN());
    };
    Measures m;
    m.read(meaning.type, [&](std::string_view name) { return computed(cell.parameter(card, name)); });
    if (m.length <= 0) m.length = computed(meaning.length).value_or(0);
    if (m.width <= 0) m.width = computed(meaning.width).value_or(0);
    if (m.area <= 0) m.area = computed(meaning.area).value_or(0);
    if (meaning.type == "vsource") m.value = dc_volts(level, card);
    if (!meaning.value.empty()) m.value = computed(meaning.value);
    if (!m.value && !meaning.model.empty()) m.value = spice_value(meaning.model, level.scope);  // "r1 a b rload"
    m.copies *= level.copies;
    add(library_.rules_.device(level.prefix + std::string(card.name), meaning.type, std::move(pins), meaning.model, m));
  }

  /// The voltage of a source, if it gives nothing but a DC voltage.
  std::optional<double> dc_volts(const Level& level, const Card& card) const {
    std::string_view volts = level.cell.parameter(card, "dc");
    if (!level.cell.parameter(card, "ac").empty()) return {};
    for (std::uint32_t i = 2; i < card.words; ++i) {
      const std::string_view word = level.cell.word(card, i);
      if (word == "dc") continue;
      if (!volts.empty()) return {};  // "0 ac 1", "0 pulse(...)"
      volts = word;
    }
    return volts.empty() ? std::nullopt : spice_value(volts, level.scope);
  }

  void add(Device&& device) {
    if (out_.devices.size() >= library_.rules_.max_devices()) library_.rules_.too_large(out_.name);
    out_.devices.push_back(std::move(device));
  }

  const Library& library_;
  Circuit out_;
  std::unordered_map<std::string_view, std::uint32_t> shared_;  // nets that are the same in every cell
};

Circuit SpiceReader::Library::flatten(const CellText& cell) const { return Flattener(*this, cell).result(); }

// -- the public interface ---------------------------------------------------------------------------------------------

SpiceReader::SpiceReader(const SpiceOptions& options) : library_(std::make_unique<Library>(options)) {}
SpiceReader::~SpiceReader() = default;
SpiceReader::SpiceReader(SpiceReader&&) noexcept = default;
SpiceReader& SpiceReader::operator=(SpiceReader&&) noexcept = default;

void SpiceReader::read_file(const std::string& path) { library_->read_file(path); }
void SpiceReader::read_text(std::string_view text, const std::string& path) { library_->read_text(text, path); }
std::vector<std::string> SpiceReader::notes() const { return library_->remarks().notes(); }
std::vector<std::string> SpiceReader::undefined() const { return library_->remarks().undefined(); }

std::vector<SpiceReader::Cell> SpiceReader::cells() const {
  std::unordered_set<const CellText*> called;
  for (const CellText& cell : library_->cells()) {
    for (const Card& card : cell.cards) called.insert(library_->called_by(cell, card));
  }
  std::vector<Cell> out;
  for (const CellText& c : library_->cells()) {
    out.push_back({c.label, c.file + ":" + std::to_string(c.line), called.count(&c) != 0, c.is_wrapper(), c.included});
  }
  return out;
}

Circuit SpiceReader::flatten(std::size_t cell) const {
  return library_->flatten(library_->cells().at(cell));
}

}  // namespace sgm

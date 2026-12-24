#include "sgm/netlist_db.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "devices.h"
#include "text.h"

namespace sgm {
namespace {

constexpr std::uint32_t kNoNet = std::numeric_limits<std::uint32_t>::max();

std::string place(const spice::SourceFile& file, std::uint32_t line) { return file.path + ":" + std::to_string(line); }

void check_readable(const spice::SourceFile& file) {
  for (const spice::Diagnostic& d : file.root.diagnostics) {
    if (d.kind == spice::DiagnosticKind::Io) throw std::runtime_error("cannot read " + file.path);
  }
}

// -- lines of the parse tree ------------------------------------------------------------------------------------------

/// The device that an X line stands for if it calls a macro model, or nothing.
std::string_view macro_type(const std::string& name, std::string_view text, const spice::SubcktCall& call) {
  Given given;
  for (const spice::KeyValue& p : call.params) {
    const std::string key = lower(spice::text_of(text, p.key));
    given.l |= key == "l";
    given.w |= key == "w";
    given.nfin |= key == "nfin";
    given.r |= key == "r";
    given.c |= key == "c";
    given.area |= key == "area";
  }
  return sgm::macro_type(name, call.nodes.size(), given);
}

/// The same for the lines of a cell and for the devices that they have become.
template <class Cell>
bool is_macro_sized(const Cell& c, std::size_t calls) {
  const std::size_t active = c.mosfets.size() + c.bjts.size() + calls;
  return sgm::is_macro_sized(active + c.jfets.size() + c.diodes.size() + c.resistors.size() + c.capacitors.size() +
                                 c.inductors.size() + c.voltage_sources.size() + c.current_sources.size() +
                                 c.controlled_sources.size(),
                             active);
}

/// CDL has the model of a resistor in a comment: "r1 a b 0.2 $[rm1]"
std::string cdl_model(const spice::ElementLine& line) {
  std::string_view text = line.file->text;
  text.remove_prefix(line.name_span().start);
  std::size_t end = text.find('\n');
  while (end != std::string_view::npos && text.substr(end + 1, 1) == "+") end = text.find('\n', end + 1);
  text = text.substr(0, end);
  const std::size_t begin = text.find("$[");
  if (begin == std::string_view::npos) return {};
  text.remove_prefix(begin + 2);
  return lower(text.substr(0, text.find(']')));
}

// -- which cells are there? -------------------------------------------------------------------------------------------

/// Goes through a top file and the files that it includes.
class Listing {
 public:
  using Cell = NetlistDbReader::Cell;
  using Wanted = std::function<bool(const std::string&)>;

  Listing(const spice::Deck& deck, Remarks& remarks, Wanted wanted = {})
      : deck_(deck), remarks_(remarks), wanted_(std::move(wanted)) {}

  std::vector<Cell> run(const spice::SourceFile& top) {
    read(top, false);
    std::size_t circuits = unwanted_, included = unwanted_;
    for (const Found& f : found_) {
      if (f.cell.wrapper) continue;
      ++circuits;
      if (f.cell.included) ++included;
    }
    const bool is_circuit = lines_.is_circuit(circuits);
    std::vector<Cell> out;
    for (const Found& f : found_) look_inside(*f.file, f.subckt->body);
    if (is_circuit) {
      for (const std::string& name : called_) mark_called(name);
    }
    for (Found& f : found_) {
      if (circuits == included && !is_circuit) f.cell.included = false;  // the file stands for the ones that it includes
      out.push_back(std::move(f.cell));
    }
    if (is_circuit) {
      Cell cell;
      cell.name = std::filesystem::path(top.path).stem().string();
      cell.source = place(top, 1);
      cell.top_level = true;
      out.push_back(std::move(cell));
    }
    return out;
  }

 private:
  struct Found {
    Cell cell;
    const spice::SourceFile* file;
    const spice::Subckt* subckt;
  };

  void read(const spice::SourceFile& file, bool included) {
    if (!read_.insert(&file).second) return;
    const spice::Scope& root = file.root;
    const bool wanted = !included || !wanted_ || wanted_(file.path);
    if (wanted) {
      tell_errors(file);
    } else {
      unwanted_ += root.subckts.size();
    }
    if (file.has_after_end && file.after_end.lines > 0) {
      remarks_.note(place(file, file.after_end.line) + ": what comes after .end is not read");
    }
    for (const spice::Record& record : root.order) {
      switch (record.kind) {
        case spice::RecordKind::Mosfet:
        case spice::RecordKind::Bjt:
        case spice::RecordKind::Jfet:
          ++lines_.transistors;
          break;
        case spice::RecordKind::SubcktCall: {
          const spice::SubcktCall& call = root.subckt_calls[record.index];
          std::string name = lower(spice::text_of(file.text, call.subckt));
          if (macro_type(name, file.text, call).empty()) {
            ++lines_.calls;
          } else {
            ++lines_.transistors;
          }
          called_.push_back(std::move(name));
          break;
        }
        case spice::RecordKind::Subckt:
          if (wanted) add(file, root.subckts[record.index], included);
          break;
        case spice::RecordKind::Include: {
          const spice::SourceFile* const more = included_by(file, root.includes[record.index]);
          if (more != nullptr && more->section.empty()) read(*more, true);
          break;
        }
        case spice::RecordKind::Alter: return;  // the rest belongs to other simulations
        default: break;
      }
    }
  }

  /// nullptr if it is missing. A missing section of a .lib does not matter: it has models.
  const spice::SourceFile* included_by(const spice::SourceFile& file, const spice::Include& line) {
    const spice::IncludeResult& result = deck_.includes[line.request];
    if (result.ok()) return deck_.files[result.file].get();
    if (result.section.empty()) remarks_.note(place(file, line.pos.line) + ": include file not found: " + result.path);
    return nullptr;
  }

  void add(const spice::SourceFile& file, const spice::Subckt& subckt, bool included) {
    Cell cell;
    cell.name = std::string(spice::text_of(file.text, subckt.name));
    cell.source = place(file, subckt.name.line);
    cell.included = included;
    const std::string key = lower(cell.name);
    cell.wrapper = subckt.body.includes.empty() && is_macro_sized(subckt.body, subckt.body.subckt_calls.size()) &&
                   !mos_by_name(key).empty();
    const auto [it, is_new] = by_name_.emplace(key, found_.size());
    if (is_new) {
      found_.push_back({std::move(cell), &file, &subckt});
      return;
    }
    if (file.root.cond_lines.empty()) remarks_.note("subckt " + cell.name + " is defined more than once");
    found_[it->second] = {std::move(cell), &file, &subckt};  // the last one counts
  }

  void mark_called(const std::string& name) {
    if (const auto it = by_name_.find(name); it != by_name_.end()) found_[it->second].cell.called = true;
  }
  /// The cells that a cell calls, and the files that hold more of its lines.
  void look_inside(const spice::SourceFile& file, const spice::Scope& body) {
    for (const spice::SubcktCall& call : body.subckt_calls) mark_called(lower(spice::text_of(file.text, call.subckt)));
    for (const spice::Subckt& inner : body.subckts) look_inside(file, inner.body);
    for (const spice::Include& line : body.includes) {
      const spice::SourceFile* const more = included_by(file, line);
      if (more == nullptr || !inside_.insert(more).second) continue;
      tell_errors(*more);
      look_inside(*more, more->root);
    }
  }

  /// Lines of which something is missing.
  void tell_errors(const spice::SourceFile& file) {
    std::size_t errors = 0;
    const auto tell = [&](const auto& self, const spice::Scope& scope) -> void {
      for (const spice::Diagnostic& d : scope.diagnostics) {
        if (d.is_warning() || d.kept == spice::Diagnostic::Kept::Statement) continue;
        if (++errors <= 3) remarks_.note(place(file, d.pos.line) + ": " + d.message);
      }
      for (const spice::Subckt& subckt : scope.subckts) self(self, subckt.body);
    };
    tell(tell, file.root);
    if (errors > 3) remarks_.note(file.path + ": " + std::to_string(errors - 3) + " more lines have errors");
  }

  const spice::Deck& deck_;
  Remarks& remarks_;
  const Wanted wanted_;
  std::vector<Found> found_;
  std::unordered_map<std::string, std::size_t> by_name_;
  std::unordered_set<const spice::SourceFile*> read_, inside_;  // files with cells, and with lines of a cell
  std::size_t unwanted_ = 0;                                    // cells that are not listed
  TopLevel lines_;
  std::vector<std::string> called_;  // by the lines outside of any .subckt
};

// -- cells from other files -------------------------------------------------------------------------------------------

/// The cells that netlists call without defining them.
class Library {
 public:
  Library(const std::vector<std::string>& files, const Rules& rules, Remarks& remarks)
      : rules_(rules), remarks_(remarks), deck_(spice::parse_deck(files)), netlist_(spice::build_netlist(deck_)) {
    for (const std::uint32_t top : deck_.top_files) {
      check_readable(*deck_.files[top]);
      Listing(deck_, remarks_).run(*deck_.files[top]);  // tells what is wrong with it
    }
    netlist_.top.elements.clear();  // only the cells matter
    collect(netlist_.top);
  }

  /// The definition of a cell, or nullptr.
  const spice::Subckt* find(const std::string& name) const {
    const auto it = cells_.find(name);
    return it == cells_.end() ? nullptr : it->second;
  }

  /// What a line stands for that calls the cell `name`. The first nets of the circuit are the ports of the cell. nullptr
  /// if the call does not fit.
  std::shared_ptr<const Circuit> call(const spice::BlackBox& line, const std::string& name);

 private:
  void collect(const spice::Level& level) {
    for (const spice::SubcktDef& def : level.subckts) cells_[lower(def.name())] = def.def;
    for (const spice::IfBlock& block : level.blocks) {
      for (const spice::IfBranch& branch : block.branches) collect(branch.level);
    }
  }

  const Rules& rules_;
  Remarks& remarks_;
  const spice::Deck deck_;
  spice::Netlist netlist_;
  std::unordered_map<std::string, const spice::Subckt*> cells_;
  std::mutex mutex_;
  std::unordered_map<std::string, std::shared_ptr<const Circuit>> calls_;  // done so far, by their text
};

// -- flattening -------------------------------------------------------------------------------------------------------

/// Turns an elaborated circuit into a flat one.
class Flattener {
 public:
  Flattener(const spice::Circuit& in, const Rules& rules, Remarks& remarks, Library* library)
      : in_(in), rules_(rules), remarks_(remarks), library_(library), plans_(in.cells.size()) {}

  /// From the root on, or from an instance in it.
  Circuit run(const spice::Call* call = nullptr) {
    spice::Instance start = call == nullptr ? in_.root() : in_.child(in_.root(), *call);
    start.path.clear();
    if (const spice::SubcktDef* const def = start.cell->def; def != nullptr) {
      out_.name = std::string(def->name());
      out_.source = place(*def->file, def->def->name.line);
    }
    tell_problems();
    if (plan(*start.cell).total > static_cast<double>(rules_.max_devices())) rules_.too_large(out_.name);
    nets_.assign(in_.node_count(), kNoNet);
    add_ports(start);
    expand(start);
    return std::move(out_);
  }

 private:
  struct LibraryCall {
    std::string name;
    std::vector<spice::NodeId> nodes;
    double copies;
    std::shared_ptr<const Circuit> circuit;
  };
  /// What an instance of a cell adds to the circuit. The pins of its devices are nodes of the cell.
  struct Plan {
    struct Node {
      std::string name;
      bool shared;
    };
    std::vector<Node> nodes;
    std::vector<Device> devices;
    std::vector<const spice::Call*> calls;
    std::vector<LibraryCall> library_calls;
    double total = -1;  // number of devices, with those of the calls. -1: not known yet
  };

  void tell_problems() {
    using Kind = spice::ElabProblem::Kind;
    for (const spice::ElabProblem& p : in_.problems) {
      switch (p.kind) {
        case Kind::TooLarge: rules_.too_large(out_.name);
        case Kind::PortCount:
        case Kind::Cycle:
        case Kind::TooDeep:
        case Kind::NodeCount:
        case Kind::Condition:
        case Kind::Connect:
          remarks_.note((p.file == nullptr ? "" : place(*p.file, p.at.line) + ": ") +
                        (p.line == nullptr ? "" : std::string(p.line->name()) + ": ") + p.message);
          break;
        default: break;  // values and models that are missing do not change the wiring
      }
    }
  }

  // ---- what is in a cell

  Plan& plan(const spice::Cell& cell) {
    Plan& p = plans_[static_cast<std::size_t>(&cell - in_.cells.data())];
    if (p.total >= 0) return p;
    for (const std::string_view node : cell.nodes) {
      std::string name = lower(node);
      const bool shared = rules_.is_shared(name);
      p.nodes.push_back({std::move(name), shared});
    }
    for (const spice::PassiveDevice& d : cell.resistors) add_passive(p, d, "res");
    for (const spice::PassiveDevice& d : cell.capacitors) add_passive(p, d, "cap");
    for (const spice::PassiveDevice& d : cell.inductors) add_passive(p, d, "ind");
    for (const spice::MosfetDevice& d : cell.mosfets) {
      const std::string model = model_of(d);
      add(p, d, std::string(transistor_type(model, card_of(d))), model, measures_of(d));
    }
    for (const spice::Device& d : cell.jfets) {
      const std::string model = model_of(d);
      add(p, d, std::string(transistor_type(model, card_of(d))), model, measures_of(d, ""));
    }
    for (const spice::Device& d : cell.bjts) {
      const std::string model = model_of(d);
      add(p, d, std::string(bipolar_type(model, card_of(d))), model, measures_of(d, ""));
    }
    for (const spice::Device& d : cell.diodes) add(p, d, "diode", model_of(d), measures_of(d, ""));
    for (const spice::SourceDevice& d : cell.voltage_sources) {
      Measures m = measures_of(d, "");
      if (d.has_dc && !d.has_ac && d.function.empty()) m.value = d.dc;
      add(p, d, "vsource", "", m);
    }
    for (const spice::SourceDevice& d : cell.current_sources) add(p, d, "isource", "", measures_of(d, ""));
    for (const spice::ControlledSourceDevice& d : cell.controlled_sources) {
      const char* const type = d.kind == 'E' ? "vcvs" : d.kind == 'G' ? "vccs" : d.kind == 'F' ? "cccs" : "ccvs";
      add(p, d, type, "", measures_of(d, ""), d.form == spice::ControlledSource::Form::Linear ? 4 : 2);
    }
    const auto add_by_letter = [&](const spice::Device& d) {  // transmission lines and the like
      add(p, d, std::string(1, lower(d.name()[0])) + "_element", "", measures_of(d, ""));
    };
    for (const spice::Device& d : cell.multiports) add_by_letter(d);
    for (const spice::Device& d : cell.port_elements) add_by_letter(d);
    for (const spice::MutualInductorDevice& d : cell.mutual_inductors) {
      remarks_.note(place(*d.line->file, d.line->name_span().line) + ": the coupling " + lower(d.name()) +
                    " between inductors is not compared");
    }
    for (const spice::BlackBox& d : cell.black_boxes) add_box(p, d);
    for (const spice::Call& call : cell.calls) add_call(p, call);

    double total = static_cast<double>(p.devices.size());
    for (const LibraryCall& call : p.library_calls) total += static_cast<double>(call.circuit->devices.size());
    for (const spice::Call* const call : p.calls) total += plan(in_.cells[call->cell]).total;
    p.total = total;
    return p;
  }

  void add(Plan& p, const spice::Device& d, std::string type, const std::string& model, const Measures& measures,
           std::size_t pins = std::numeric_limits<std::size_t>::max()) {
    if (const std::string* const chosen = rules_.chosen(model)) type = *chosen;
    std::vector<spice::NodeId> nodes = d.nodes;
    if (nodes.size() > pins) nodes.resize(pins);
    p.devices.push_back(rules_.device(lower(d.name()), std::move(type), std::move(nodes), model, measures));
  }

  void add_passive(Plan& p, const spice::PassiveDevice& d, const char* type) {
    Measures m = measures_of(d, type);
    if (d.has_value) {
      m.value = d.value;
    } else if (!d.expressions.empty()) {
      m.value = std::numeric_limits<double>::quiet_NaN();
    }
    add(p, d, type, d.model == spice::kNoId ? cdl_model(*d.line) : model_of(d), m);
  }

  /// An X line whose cell is in the netlist.
  void add_call(Plan& p, const spice::Call& call) {
    const spice::ElementLine& line = *call.line;
    const spice::Cell* cell = &in_.cells[call.cell];
    const std::string name = lower(line.text(line.subckt_call().subckt));
    std::string type(macro_type(name, line.file->text, line.subckt_call()));
    if (rules_.chosen(name) == nullptr &&
        (type.empty() || !is_macro_sized(*cell, cell->calls.size() + cell->black_boxes.size()))) {
      p.calls.push_back(&call);
      return;
    }
    // A macro model. Its line can have expressions, whose values are only known for the transistor inside of it.
    Measures m;
    m.read(type, [&](std::string_view parameter) -> std::optional<double> {
      if (parameter == "m") return call.m;
      std::optional<double> value;
      for (const spice::KeyValue& kv : line.subckt_call().params) {
        if (kv.value.is_number() && lower(line.text(kv.key)) == parameter) value = kv.value.as_number();
      }
      return value;
    });
    double copies = call.m;
    while (cell->mosfets.empty() && cell->calls.size() == 1) {
      copies *= cell->calls.front().m;
      cell = &in_.cells[cell->calls.front().cell];
    }
    if (cell->mosfets.size() == 1) {
      const spice::MosfetDevice& inside = cell->mosfets.front();
      if (type == "mos") type = std::string(transistor_type(model_of(inside), card_of(inside)));
      if (m.length <= 0 || (m.width <= 0 && m.fins <= 0)) {
        m = measures_of(inside);
        m.copies *= copies > 0 ? copies : 1;
      }
    }
    if (const std::string* const chosen = rules_.chosen(name)) type = *chosen;
    p.devices.push_back(rules_.device(lower(call.name()), std::move(type), call.nodes, name, m));
  }

  /// An X line whose cell is not in the netlist.
  void add_box(Plan& p, const spice::BlackBox& d) {
    const spice::ElementLine& line = *d.line;
    const std::string name = lower(line.text(line.subckt_call().subckt));
    std::string type(macro_type(name, line.file->text, line.subckt_call()));
    if (rules_.chosen(name) == nullptr) {
      const bool is_missing = d.def == nullptr;  // else the line does not fit to it
      const spice::Subckt* const known = is_missing && library_ != nullptr ? library_->find(name) : nullptr;
      if (known != nullptr && (type.empty() || !is_macro_sized(known->body, known->body.subckt_calls.size()))) {
        if (auto circuit = library_->call(d, name)) {
          p.library_calls.push_back({lower(d.name()), d.nodes, d.m > 0 ? d.m : 1, std::move(circuit)});
          return;
        }
        remarks_.note(place(*line.file, line.name_span().line) + ": " + lower(d.name()) + " has " +
                      std::to_string(d.nodes.size()) + " nets, but " + name + " has " +
                      std::to_string(known->ports.size()) + " ports");
      }
      if (type.empty()) {
        type = box_type(name);
        if (is_missing && known == nullptr) remarks_.undefined(name);
      }
    }
    const Measures m = measures_of(d, type);
    add(p, d, std::move(type), name, m);
  }

  // ---- names and numbers of its devices

  /// In lower case, and without the number of the bin: "nch.3" is a card of "nch".
  std::string model_of(const spice::Device& d) const {
    if (d.model == spice::kNoId) return {};
    const std::string_view name = in_.models[d.model].name;
    return lower(name.substr(0, name.find('.')));
  }
  std::string_view card_of(const spice::Device& d) const {
    switch (d.model == spice::kNoId ? spice::ModelType::Unknown : in_.models[d.model].type()) {
      case spice::ModelType::Nmos:
      case spice::ModelType::Njf: return "n";
      case spice::ModelType::Pmos:
      case spice::ModelType::Pjf: return "p";
      case spice::ModelType::Npn: return "npn";
      case spice::ModelType::Pnp: return "pnp";
      default: return {};
    }
  }

  static Measures measures_of(const spice::Device& d, std::string_view type) {
    Measures m;
    m.read(type, [&](std::string_view name) -> std::optional<double> {
      if (name == "m") return d.m;
      const spice::Param* const found = d.param(name);
      return found == nullptr ? std::nullopt : std::optional<double>(found->value);
    });
    return m;
  }
  /// netlist-db also has a length and a width where the line does not give them.
  static Measures measures_of(const spice::MosfetDevice& d) {
    Measures m = measures_of(d, "");
    const std::size_t by_place = d.line->mosfet().positional.size();
    if (by_place > 0) m.length = d.l;
    if (by_place > 1) m.width = d.w;
    m.fingers = d.nf;
    return m;
  }

  // ---- the flat circuit

  std::uint32_t new_net(std::string name, bool port) {
    out_.nets.push_back({std::move(name), Role::automatic, port});
    return static_cast<std::uint32_t>(out_.nets.size() - 1);
  }

  /// A net that is the same in every cell.
  std::uint32_t shared(const std::string& name) {
    const auto [it, is_new] = shared_.emplace(name, 0);
    if (is_new) {
      it->second = new_net(name, false);
      out_.nets.back().global = true;
    }
    return it->second;
  }

  std::uint32_t net(const spice::Instance& at, spice::NodeId node) {
    const spice::FlatNode number = in_.node(at, node);
    std::uint32_t& net = nets_[number];
    if (net == kNoNet) {
      if (number == spice::kGround) {
        net = shared("0");
      } else if (number < in_.shared_nodes.size()) {
        net = shared(lower(in_.shared_nodes[number]));
      } else {  // a line names a node inside of a macro model
        net = new_net(lower(in_.node_name(number)), false);
      }
    }
    return net;
  }

  void add_ports(const spice::Instance& start) {
    if (start.cell->def == nullptr) return;
    const spice::SubcktDef& def = *start.cell->def;
    std::size_t next = 0;
    for (std::size_t i = 0; i < def.def->ports.size(); ++i) {
      const std::string name = lower(spice::text_of(def.file->text, def.def->ports[i]));
      if (!start.ports.empty()) {
        nets_[start.ports[i]] = new_net(name, true);
        continue;
      }
      // At the root, the ports are the first nodes of the cell. Those with the name of a global net are that net.
      const std::string node = kept_name(def.body, name);
      const auto known = shared_.find(std::string(net_key(node)));
      const std::uint32_t net = known != shared_.end() ? known->second : new_net(name, true);
      out_.nets[net].port = true;
      shared_.emplace(net_key(name), net);
      shared_.emplace(net_key(node), net);
      if (next < start.cell->nodes.size() && lower(start.cell->nodes[next]) == node) {
        nets_[start.first_node + next++] = net;
      }
    }
  }

  /// ".connect a b" makes one node of two, with the name of the first. (Cell::port_names is empty at the root.)
  static std::string kept_name(const spice::Level& body, std::string name) {
    for (std::size_t i = 0; i < body.connects.size(); ++i) {
      for (const spice::Item<spice::Connect>& c : body.connects) {
        if (lower(c.text(c->node2)) == name) name = lower(c.text(c->node1));
      }
    }
    return name;
  }

  void expand(const spice::Instance& at) {
    const Plan& p = plan(*at.cell);
    const std::string prefix = at.path.empty() ? "" : lower(at.path) + ".";
    for (std::size_t i = 0; i < p.nodes.size(); ++i) {
      const auto& [name, is_shared] = p.nodes[i];
      std::uint32_t& net = nets_[at.first_node + i];
      if (net != kNoNet) continue;  // a port
      if (is_shared && at.depth > 0 && !ends_with(name, "!")) {
        remarks_.note(std::string(at.cell->def->name()) + " uses " + name + " without a port: taken as a global net");
      }
      net = is_shared ? shared(name) : new_net(prefix + name, false);
    }
    for (const spice::Call* const call : p.calls) expand(in_.child(at, *call));
    const double copies = at.m > 0 ? at.m : 1;
    add_devices(p.devices, prefix, copies, [&](spice::NodeId node) { return net(at, node); });
    for (const LibraryCall& call : p.library_calls) {
      const std::string inner = prefix + call.name + ".";
      std::vector<std::uint32_t> nets;
      for (const Net& n : call.circuit->nets) {
        nets.push_back(nets.size() < call.nodes.size() ? net(at, call.nodes[nets.size()])
                       : n.global                      ? shared(n.name)
                                                       : new_net(inner + n.name, false));
      }
      add_devices(call.circuit->devices, inner, copies * call.copies, [&](std::uint32_t pin) { return nets[pin]; });
    }
  }

  template <class F>
  void add_devices(const std::vector<Device>& devices, const std::string& prefix, double copies, const F& net_of) {
    for (const Device& d : devices) {
      Device& out = out_.devices.emplace_back(d);
      out.name.insert(0, prefix);
      for (std::uint32_t& pin : out.pins) pin = net_of(pin);
      if (copies != 1) out.size = Rules::size_of_copies(d, copies);
    }
  }

  const spice::Circuit& in_;
  const Rules& rules_;
  Remarks& remarks_;
  Library* const library_;
  std::vector<Plan> plans_;  // of each cell
  Circuit out_;
  std::vector<std::uint32_t> nets_;                       // of each node
  std::unordered_map<std::string, std::uint32_t> shared_;  // nets that are the same in every cell
};

spice::ElabOptions elab_options(const Rules& rules) {
  spice::ElabOptions options;  // the lines of macro models do not count as devices, so there can be a few more
  options.max_lines = std::min<std::uint64_t>(options.max_lines, 16 * static_cast<std::uint64_t>(rules.max_devices()));
  return options;
}

std::shared_ptr<const Circuit> Library::call(const spice::BlackBox& line, const std::string& name) {
  // The same line, but with its computed values, is added to the netlist of the library.
  std::string text = "x1";
  for (std::size_t i = 0; i < line.nodes.size(); ++i) text += " port_" + std::to_string(i);
  text += " " + name;
  for (const spice::Param& p : line.params) {
    const std::string key = lower(p.name);
    if (key != "m" && std::isfinite(p.value)) text += " " + key + "=" + number_text(p.value);
  }
  const std::lock_guard<std::mutex> lock(mutex_);
  if (const auto it = calls_.find(text); it != calls_.end()) return it->second;

  spice::ParseOptions parse_options;
  parse_options.title_line = spice::TitleLine::No;
  parse_options.threads = 1;
  parse_options.supply = [&](const std::string&, spice::SuppliedText& supplied) {
    supplied.text = spice::decode_text(text + "\n");
    return true;
  };
  const spice::Deck deck = spice::parse_deck({"call"}, parse_options);
  const spice::SourceFile& file = *deck.files.front();
  std::shared_ptr<const Circuit> out;
  if (file.root.subckt_calls.size() == 1) {
    std::vector<spice::ElementLine>& lines = netlist_.top.elements;
    struct Added {  // takes the line out again, also after an exception
      std::vector<spice::ElementLine>& to;
      ~Added() { to.pop_back(); }
    };
    lines.push_back({&file, &file.root, {spice::RecordKind::SubcktCall, false, 0}});
    const Added added{lines};
    spice::Circuit circuit;
    spice::elaborate(netlist_, elab_options(rules_), circuit);
    const spice::Cell& root = circuit.cells[circuit.root_cell];
    if (!root.calls.empty() && root.calls.back().line == &lines.back()) {
      out = std::make_shared<const Circuit>(Flattener(circuit, rules_, remarks_, nullptr).run(&root.calls.back()));
    }
  }
  if (calls_.size() >= 10'000) calls_.clear();
  return calls_[text] = out;
}

}  // namespace

// -- the public interface ---------------------------------------------------------------------------------------------

struct NetlistDbReader::State {
  explicit State(const SpiceOptions& options) : rules(options) {}
  Rules rules;
  Remarks remarks;
  std::unique_ptr<Library> library;
};

NetlistDbReader::NetlistDbReader(const SpiceOptions& options, const std::vector<std::string>& library)
    : state_(std::make_unique<State>(options)) {
  if (!library.empty()) state_->library = std::make_unique<Library>(library, state_->rules, state_->remarks);
}
NetlistDbReader::~NetlistDbReader() = default;
NetlistDbReader::NetlistDbReader(NetlistDbReader&&) noexcept = default;
NetlistDbReader& NetlistDbReader::operator=(NetlistDbReader&&) noexcept = default;

std::vector<std::string> NetlistDbReader::notes() const { return state_->remarks.notes(); }
std::vector<std::string> NetlistDbReader::undefined() const { return state_->remarks.undefined(); }

std::vector<NetlistDbReader::Cell> NetlistDbReader::cells(const spice::Deck& deck, std::size_t top,
                                                          const std::function<bool(const std::string&)>& wanted) const {
  const spice::SourceFile& file = *deck.files[deck.top_files.at(top)];
  check_readable(file);
  return Listing(deck, state_->remarks, wanted).run(file);
}

Circuit NetlistDbReader::flatten(const spice::Netlist& netlist, const Cell& cell) const {
  spice::ElabOptions options = elab_options(state_->rules);
  if (!cell.top_level) options.subckt = cell.name;
  spice::Circuit circuit;
  Circuit out;
  if (spice::elaborate(netlist, options, circuit)) {
    out = flatten(circuit);
    if (!cell.top_level) return out;  // it knows its name, and which of several definitions was used
  } else {
    state_->remarks.note(cell.source + ": " + cell.name + " is in a branch of an .if block that does not apply");
  }
  out.name = cell.name;
  out.source = cell.source;
  return out;
}

Circuit NetlistDbReader::flatten(const spice::Circuit& circuit) const {
  return Flattener(circuit, state_->rules, state_->remarks, state_->library.get()).run();
}

}  // namespace sgm

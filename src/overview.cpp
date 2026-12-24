#include <algorithm>
#include <map>

#include "clean.h"
#include "function.h"
#include "sgm/matcher.h"
#include "stacks.h"

namespace sgm {
namespace {

void add_word(std::string& text, const std::string& word, const char* between = " ") {
  if (!text.empty()) text += between;
  text += word;
}

std::string counted(const std::map<std::string, int>& counts) {
  std::string out;
  for (const auto& [name, times] : counts) add_word(out, std::to_string(times) + " " + name, ", ");
  return out.empty() ? "none" : out;
}

std::string function_text(const Cleaned& circuit) {
  const FunctionResult result = find_function(circuit);
  if (!result.function) return "not compared: no logic, too large, or just a buffer";
  const std::vector<Function::Pin>& pins = result.function->forms.front().pins;
  std::string text[2];
  for (std::size_t i = 0; i < pins.size(); ++i) {
    std::string name = circuit.net_name(pins[i].net);
    if (pins[i].opposite != kNone) name += "/" + circuit.net_name(pins[i].opposite);
    add_word(text[i < result.function->inputs ? 0 : 1], name);
  }
  return "inputs " + text[0] + ", outputs " + text[1] + (result.function->memory ? ", keeps a state" : "");
}

}  // namespace

Overview look_at(const Circuit& source, const Options& options) {
  const Cleaned circuit = clean_up(source, options);
  Overview out;
  out.devices = count_devices(circuit);

  std::string ports, guessed, globals, supplies;
  for (const Net& n : source.nets) {
    if (n.port) add_word(ports, n.name);
    if (n.global) add_word(globals, n.name);
  }
  std::map<std::string, Role> roles;
  for (NetId n = 0; n < circuit.nets.size(); ++n) {
    if (circuit.nets[n].role != Role::signal) roles.emplace(circuit.net_name(n), circuit.nets[n].role);
    if (circuit.nets[n].port && !source.nets[circuit.nets[n].source].global) add_word(guessed, circuit.net_name(n));
  }
  for (const auto& [name, role] : roles) add_word(supplies, name + (role == Role::power ? " = power" : " = ground"), ", ");
  const Chains chains = find_chains(circuit);
  std::map<std::string, int> types, removed;
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    const Unit& u = circuit.units[i];
    ++types[u.type != nullptr ? u.type->name : source.devices[u.device].type];
  }
  for (const auto& [what, times] : circuit.removed) removed[what] = times;

  const auto line = [&](std::string title, const std::string& text) {
    title.resize(12, ' ');
    out.text += title + text + "\n";
  };
  line("ports", !ports.empty() ? ports : guessed.empty() ? "none" : "not given, so these are taken for ports: " + guessed);
  if (!globals.empty()) line("global nets", globals);
  line("supplies", supplies.empty() ? "none recognised" : supplies);
  line("devices", std::to_string(source.devices.size()) + " in the netlist, after clean-up " + counted(types));
  if (!removed.empty()) line("dropped", counted(removed));
  if (options.compare_function) line("function", function_text(circuit));
  for (const std::string& note : circuit.notes) line("note", note);

  // Every branch on a line of its own, in the order of the netlist.
  std::vector<std::pair<std::uint32_t, std::string>> lines;
  const auto add_line = [&](std::uint32_t part, std::string type, const std::string& text) {
    std::uint32_t first = kNone;
    circuit.merged.for_each(circuit.units[chains.parts.list[part].unit].device,
                            [&](std::uint32_t device) { first = std::min(first, device); });
    type.resize(std::max<std::size_t>(type.size() + 1, 10), ' ');
    lines.emplace_back(first, "  " + type + text + "\n");
  };
  const auto add_lines = [&](const char* title) {
    std::sort(lines.begin(), lines.end());
    if (!lines.empty()) out.text += title;
    for (const auto& [first, text] : lines) out.text += text;
    lines.clear();
  };
  for (const Chain& c : chains.list) {
    std::string gates, names;
    for (std::uint32_t k = c.first; k <= c.first + c.inner.size(); ++k) {
      const DeviceGroup device = describe(circuit, chains.parts, k);
      add_word(gates, device.gate, ", ");
      add_word(names, device.label(), ", ");
    }
    add_line(c.first, describe(circuit, chains.parts, c.first).type,
             circuit.net_name(c.a) + " - " + circuit.net_name(c.b) + "   gates " + gates + "   " + names);
  }
  add_lines("stacks of transistors, with their gates from the first net to the second\n");
  for (std::uint32_t k = chains.others; k < chains.parts.list.size(); ++k) {
    const Unit& u = circuit.units[chains.parts.list[k].unit];
    const DeviceGroup device = describe(circuit, chains.parts, k);
    std::string nets;
    if (u.is_branch()) nets = circuit.net_name(u.a) + " - " + circuit.net_name(u.b);
    for (const Pin& p : u.pins) add_word(nets, circuit.net_name(p.net));
    add_line(k, device.type, nets + "   " + device.label());
  }
  add_lines("other devices\n");
  return out;
}

}  // namespace sgm

#include "devices.h"

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <utility>

#include "sgm/device_types.h"
#include "text.h"

namespace sgm {
namespace {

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

bool is_capacitor_name(std::string_view s) {
  for (std::size_t i = s.find("cap"); i != std::string_view::npos; i = s.find("cap", i + 1)) {
    if (s.substr(i + 3, 1) != "t") return true;  // not "capture"
  }
  return has_one_of(s, {"mim", "mom", "varac"});
}

/// Metal resistors, which only give a net another name.
bool is_wire_name(std::string_view s) {
  return (starts_with(s, "rm") && s.size() > 2 && is_digit(s[2])) ||
         has_one_of(s, {"metres", "res_generic_m", "net_tie", "nettie", "jumper"});
}

const DeviceTypes& standard_types() {
  static const DeviceTypes types = DeviceTypes::standard();
  return types;
}

Behaviour behaviour_of(std::string_view type) {
  const DeviceType* const known = standard_types().find(type);
  return known == nullptr ? Behaviour::block : known->behaviour;
}

double size_of_one(Behaviour behaviour, const Measures& m) {
  double width = m.width;
  if (width <= 0) width = 1e-7 * m.fins * (m.fingers > 0 ? m.fingers : 1);  // a fin counts as roughly 0.1 um
  const bool drawn = m.length > 0 && width > 0;
  const double value = m.value.value_or(0) > 0 ? *m.value : 0;  // also 0 if it is not a number
  switch (behaviour) {
    case Behaviour::transistor: return drawn ? width / m.length : 0;
    case Behaviour::resistor: return m.value ? value : drawn ? m.length / width : 0;  // ohms or squares
    case Behaviour::capacitor: return m.value ? value : drawn ? m.length * width : 0;
    default: return m.area > 0 ? m.area : 1;
  }
}

}  // namespace

std::string box_type(std::string_view cell) {  // a cell must not be taken for a resistor because it is called "r"
  return (standard_types().find(cell) != nullptr ? "x:" : "") + lower(cell);
}

std::string_view net_key(std::string_view net) { return is_one_of(net, {"0", "gnd", "gnd!", "ground"}) ? "0" : net; }

std::string_view mos_by_name(std::string_view model) {
  const std::size_t n = find_mos(model, 'n'), p = find_mos(model, 'p');
  return n == p ? "" : n < p ? "nmos" : "pmos";
}

std::string_view transistor_type(std::string_view model, std::string_view card) {
  if (starts_with(card, "n")) return "nmos";
  if (starts_with(card, "p")) return "pmos";
  if (const std::string_view type = mos_by_name(model); !type.empty()) return type;
  if (model.empty()) return "mos";
  for (const char c : {model.front(), model.back()}) {  // n12_ckt, p33 ... lvn, hvp
    if (c == 'n' || c == 'p') return c == 'n' ? "nmos" : "pmos";
  }
  return "mos";
}

std::string_view bipolar_type(std::string_view model, std::string_view card) {
  const auto says = [&](std::string_view type) { return contains(card, type) || contains(model, type); };
  return says("pnp") || (!says("npn") && starts_with(model, "p")) ? "pnp" : "npn";
}

std::string_view macro_type(std::string_view name, std::size_t nets, const Given& given) {
  const bool sized = given.l && (given.w || given.nfin);
  const bool n_or_p = starts_with(name, "n") || starts_with(name, "p");
  const bool plain_mos =
      n_or_p && (name.substr(1, 2) == "ch" || name.substr(1, 3) == "mos" || name.substr(1, 3) == "fet");
  const std::string_view mos = mos_by_name(name);
  if (has_one_of(name, {"npn", "pnp"}) && nets >= 3 && nets <= 4) return contains(name, "npn") ? "npn" : "pnp";
  if (nets >= 3 && nets <= 6 && !mos.empty() && (sized || plain_mos)) return mos;
  if (nets >= 4 && nets <= 6 && sized && !is_capacitor_name(name) && !contains(name, "res")) {
    return !n_or_p ? "mos" : name[0] == 'n' ? "nmos" : "pmos";  // "mos": its well decides
  }
  if (nets >= 2 && nets <= 3) {
    if (is_capacitor_name(name) || (starts_with(name, "c") && (sized || given.c))) return "cap";
    if (((starts_with(name, "r") || has_one_of(name, {"res", "poly"})) && (given.l || given.r)) || is_wire_name(name)) {
      return "res";
    }
    if (contains(name, "dio") || (starts_with(name, "d") && given.area)) return "diode";
  }
  return "";
}

Rules::Rules(const SpiceOptions& options) : short_ohms_(options.short_ohms), max_devices_(options.max_devices) {
  for (const auto& [name, type] : options.models) chosen_.emplace(lower(name), type == "block" ? box_type(name) : type);
  for (const std::string& name : options.global_nets) global_nets_.push_back(lower(name));
}

const std::string* Rules::chosen(std::string_view name) const {
  const auto it = chosen_.find(name);
  return it == chosen_.end() ? nullptr : &it->second;
}

bool Rules::is_shared(std::string_view net) const {
  return ends_with(net, "!") ||
         is_one_of(net, {"vdd", "vss", "vcc", "vee", "avdd", "avss", "dvdd", "dvss", "vddq", "vssq", "vpp", "vbb",
                         "vpwr", "vgnd"}) ||
         std::any_of(global_nets_.begin(), global_nets_.end(),
                     [&](const std::string& pattern) { return fits_pattern(net, pattern); });
}

void Rules::too_large(const std::string& circuit) const {
  throw std::length_error(circuit + " has more than " + std::to_string(max_devices_) + " devices");
}

double Rules::size_of_copies(const Device& device, double copies) {
  return behaviour_of(device.type) == Behaviour::resistor ? device.size / copies : device.size * copies;
}

Device Rules::device(std::string name, std::string type, std::vector<std::uint32_t> pins, std::string_view model,
                     const Measures& measures) const {
  if ((type == "res" && (is_wire_name(model) || (measures.value && *measures.value <= short_ohms_))) ||
      (type == "vsource" && measures.value == 0.0)) {
    type = "wire";
  }
  const DeviceType* const known = standard_types().find(type);
  if (known != nullptr) {
    const std::size_t most = known->behaviour == Behaviour::transistor ? 4
                             : known->behaviour == Behaviour::block    ? known->pins.size()
                                                                       : 2;
    if (pins.size() > most) pins.resize(most);
  }
  Device out{std::move(name), std::move(type), std::move(pins), 0};
  if (out.type != "wire") {
    out.size = size_of_one(behaviour_of(out.type), measures);
    out.size = size_of_copies(out, measures.copies);
  }
  return out;
}

void Remarks::note(std::string text) {
  const std::lock_guard<std::mutex> lock(mutex_);
  notes_.insert(std::move(text));
  if (notes_.size() > 1000) notes_.erase(std::prev(notes_.end()));  // the same ones, whatever the order
}
void Remarks::undefined(std::string_view cell) {
  const std::lock_guard<std::mutex> lock(mutex_);
  undefined_.emplace(cell);
}
std::vector<std::string> Remarks::notes() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return {notes_.begin(), notes_.end()};
}
std::vector<std::string> Remarks::undefined() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return {undefined_.begin(), undefined_.end()};
}

}  // namespace sgm

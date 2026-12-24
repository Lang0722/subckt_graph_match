// Which device a line of a netlist stands for, how large it is, and which nets are the same in every cell.
//
// All readers share these rules, so that a netlist gives the same circuit with each of them. Names are in lower case.
#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "sgm/circuit.h"
#include "sgm/spice.h"

namespace sgm {

/// The name under which a net is looked up: "0" for every name of the ground.
std::string_view net_key(std::string_view net);

/// "nmos", "pmos", or nothing if the name of the model does not say.
std::string_view mos_by_name(std::string_view model);
/// The type of an M or J line, "mos" if in doubt. `card` is the type in its .model card, or empty.
std::string_view transistor_type(std::string_view model, std::string_view card);
/// "npn" or "pnp"
std::string_view bipolar_type(std::string_view model, std::string_view card);

/// Which parameters a line gives.
struct Given {
  bool l = false, w = false, nfin = false, r = false, c = false, area = false;
};
/// In a PDK, an X line can also stand for one transistor, resistor or capacitor: it calls a macro model with parasitics
/// around the device. The type of that device, or nothing if the name and the parameters do not look like it.
std::string_view macro_type(std::string_view name, std::size_t nets, const Given& given);
/// Is a cell as small as a macro model? `active` counts its transistors and calls.
inline bool is_macro_sized(std::size_t devices, std::size_t active) { return devices <= 12 && active <= 1; }

/// Lines outside of any .subckt.
struct TopLevel {
  std::size_t transistors = 0, calls = 0;
  /// Are they a circuit to compare? If they only call one of the other circuits, they are its test bench.
  bool is_circuit(std::size_t others) const { return transistors > 0 || calls > 1 || (calls == 1 && others == 0); }
};

/// The numbers of a device. 0 = not given.
struct Measures {
  /// Ohms, henries, farads or volts. Not a number: there is a value, but it could not be computed.
  std::optional<double> value;
  double length = 0, width = 0, fins = 0, fingers = 0, area = 0;
  double copies = 1;

  /// Takes them from the named parameters of a device. `number` returns a std::optional<double> for a name.
  template <class F>
  void read(std::string_view type, const F& number) {
    const auto first = [&](std::initializer_list<std::string_view> names) {
      for (const std::string_view name : names) {
        if (const std::optional<double> found = number(name); found && *found > 0) return *found;
      }
      return 0.0;
    };
    length = first({"l", "lr"});
    width = first({"w", "wr"});
    fins = first({"nfin", "nfins"});
    fingers = first({"nf", "nfinger", "fingers"});
    area = first({"area"});
    for (const double times : {first({"m"}), first({"mult", "multi"})}) copies *= times > 0 ? times : 1;
    if (type == "res") value = number("r");
    if (type == "cap") value = number("c");
    if (type == "ind") value = number("l");
  }
};

/// The rules that depend on what the user has chosen.
class Rules {
 public:
  explicit Rules(const SpiceOptions& options);

  /// The type that the user has given to a model or a cell, or nullptr.
  const std::string* chosen(std::string_view name) const;
  /// Is the net the same in every cell? "vdd!", the usual names of supplies, and those that the user has named.
  bool is_shared(std::string_view net) const;

  /// Puts a device together: with its size, without the wells around it, and as a wire if it is nothing but a wire.
  Device device(std::string name, std::string type, std::vector<std::uint32_t> pins, std::string_view model,
                const Measures& measures) const;
  /// The size of several such devices in parallel.
  static double size_of_copies(const Device& device, double copies);

  std::size_t max_devices() const { return max_devices_; }
  [[noreturn]] void too_large(const std::string& circuit) const;

 private:
  std::map<std::string, std::string, std::less<>> chosen_;
  std::vector<std::string> global_nets_;
  double short_ohms_;
  std::size_t max_devices_;
};

/// What a reader has to tell its user, from all threads.
class Remarks {
 public:
  void note(std::string text);
  void undefined(std::string_view cell);
  std::vector<std::string> notes() const;
  std::vector<std::string> undefined() const;

 private:
  mutable std::mutex mutex_;
  std::set<std::string> notes_, undefined_;
};

}  // namespace sgm

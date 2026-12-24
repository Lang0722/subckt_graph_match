// Clean-up: removes everything from a circuit that does not change what it is.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "reduce.h"
#include "sgm/circuit.h"
#include "sgm/matcher.h"

namespace sgm {

/// Disjoint groups of the numbers 0 .. n-1. Joining two groups takes constant time.
class Groups {
 public:
  Groups() = default;
  explicit Groups(std::size_t n) : next_(n) {
    for (std::uint32_t i = 0; i < n; ++i) next_[i] = i;
  }
  /// a and b must be in different groups.
  void join(std::uint32_t a, std::uint32_t b) { std::swap(next_[a], next_[b]); }
  bool is_alone(std::uint32_t member) const { return next_[member] == member; }
  template <class F>
  void for_each(std::uint32_t member, F&& f) const {
    std::uint32_t i = member;
    do {
      f(i);
      i = next_[i];
    } while (i != member);
  }

 private:
  std::vector<std::uint32_t> next_;
};

struct CleanNet {
  std::uint32_t source;  ///< index in Circuit::nets, for its name
  Role role;             ///< signal, power or ground
  bool port;
};

/// Labels of pins that every transistor, resistor and capacitor has. Those of blocks start at kFirstBlockPin.
inline constexpr std::uint32_t kEnd = 1, kGate = 2, kFirstBlockPin = 16;

struct Pin {
  NetId net;
  std::uint32_t label;  ///< pins of a device with equal labels are interchangeable
};

/// How many devices something stands for: `wide` in parallel, and each of these consists of `deep` in series.
///
/// If it is less regular, then there are `wide` ways through it that have nothing in common, and the shortest one has `deep`
/// devices.
struct Extent {
  std::uint32_t wide = 1, deep = 1;

  void add(const Extent& other, bool in_series) {
    wide = in_series ? std::min(wide, other.wide) : wide + other.wide;
    deep = in_series ? deep + other.deep : std::min(deep, other.deep);
  }
  bool holds(const Extent& other) const { return wide >= other.wide && deep >= other.deep; }
};

/// A device after clean-up: it may stand for many fingers in parallel or units in series.
struct Unit {
  const DeviceType* type = nullptr;  ///< nullptr if the type is not in the table
  std::uint64_t label = 0;           ///< equal for devices that can correspond to each other
  Behaviour behaviour = Behaviour::block;
  NetId a = kNone, b = kNone;  ///< transistors, resistors, capacitors: the two ends
  NetId gate = kNone;          ///< transistors
  std::vector<Pin> pins;       ///< diodes and blocks
  double size = 0;
  std::uint32_t device = 0;  ///< one of the devices it stands for, see Cleaned::merged
  Extent extent;             ///< only counted if all devices are kept, see Keep
  bool idle = false;         ///< it does nothing, so that Keep::what_works leaves it out

  bool is_branch() const {
    return behaviour == Behaviour::transistor || behaviour == Behaviour::resistor || behaviour == Behaviour::capacitor;
  }
};

/// How much of a circuit is left. What a device does depends on where its pins go. If a circuit is part of a bigger one,
/// some of its devices may do nothing there, or the same as others, because its pins are tied to a supply or to each other.
enum class Keep : std::uint8_t {
  what_works,      ///< only what makes the circuit what it is
  as_transistors,  ///< here and in the next two, a transistor that is used as a capacitor is still a transistor
  all_devices,     ///< also dummies, tied-off transistors and decaps
  as_written       ///< and nothing is merged, except equal devices in parallel
};

struct Cleaned {
  const Circuit* source = nullptr;
  std::vector<CleanNet> nets;
  std::vector<Unit> units;
  Groups merged;                                      ///< devices of the source that became one unit
  std::vector<std::pair<std::string, int>> removed;  ///< what was dropped, and how often
  bool is_literal = true;                             ///< nothing was dropped or merged
  bool has_mos_capacitors = false;                    ///< transistors that became capacitors
  std::vector<std::string> notes;

  std::string net_name(NetId n) const { return source->nets[nets[n].source].name; }
};

DeviceCount count_devices(const Cleaned& circuit);

/// How two sizes add up. Unknown sizes (0) stay unknown.
double joined_size(Behaviour behaviour, bool in_series, double x, double y);

/// The circuit and the options must outlive the result.
Cleaned clean_up(const Circuit& circuit, const Options& options, Keep keep = Keep::what_works);

/// The same circuit with NMOS and PMOS, and supply and ground, exchanged.
Cleaned mirrored(const Cleaned& circuit, const DeviceTypes& types);

}  // namespace sgm

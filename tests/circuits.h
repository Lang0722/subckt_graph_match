// Circuits for the tests, and ways to disguise and to change them.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "sgm/circuit.h"

namespace check {

/// Random numbers that are the same on every machine.
class Random {
 public:
  explicit Random(std::uint64_t seed) : state_(seed) {}
  std::uint64_t bits();
  /// 0 .. n - 1
  std::size_t below(std::size_t n) { return static_cast<std::size_t>(bits() % n); }
  /// least .. most
  std::size_t between(std::size_t least, std::size_t most) { return least + below(most - least + 1); }
  /// 0 .. 1
  double share() { return static_cast<double>(bits() >> 11) * 0x1p-53; }
  bool chance(double p) { return share() < p; }
  template <class T>
  const T& pick(const std::vector<T>& list) {
    return list[below(list.size())];
  }
  template <class T>
  void shuffle(std::vector<T>& list) {
    for (std::size_t i = list.size(); i > 1; --i) std::swap(list[i - 1], list[below(i)]);
  }

 private:
  std::uint64_t state_;
};

/// One line per device, such as "m1 nmos z a vss vss 33.3333", in alphabetical order. The first line has the ports.
std::string described(const sgm::Circuit& circuit);

/// The circuits of tests/circuits/<name>.sp.
std::vector<sgm::Circuit> library(const std::string& name);
/// All of them.
std::vector<sgm::Circuit> whole_library();
/// The one with this name.
sgm::Circuit from_library(const std::string& name);

/// The same circuit with nets and devices in another order.
sgm::Circuit shuffled(const sgm::Circuit& circuit, Random& random);

/// The same circuit as somebody else would have drawn it: other names and sizes, drain and source exchanged, fingers,
/// long channels made of units, another order in series stacks, stacks laid out side by side, dummies, decaps, antenna
/// diodes, nets split by a metal resistor. The supplies get other telling names, or keep theirs.
sgm::Circuit disguised(const sgm::Circuit& circuit, Random& random, bool same_supplies = false);

/// NMOS and PMOS, supply and ground exchanged.
sgm::Circuit upside_down(const sgm::Circuit& circuit);

/// The same circuit with everything that is connected to net b moved to net a.
sgm::Circuit with_nets_tied(const sgm::Circuit& circuit, std::uint32_t a, std::uint32_t b);

/// Another circuit: `steps` times, a random device is added, removed or connected to something else.
sgm::Circuit changed(const sgm::Circuit& circuit, Random& random, int steps);

/// Is it one of the supplies of the library?
bool is_supply(const sgm::Net& net);

/// Both circuits in one: supplies are joined, and most of the other pins of `inner` are connected to nets of `around`.
/// `number`, if given, tells where the nets of `inner` went.
sgm::Circuit embedded(const sgm::Circuit& inner, const sgm::Circuit& around, Random& random,
                      std::vector<std::uint32_t>* number = nullptr);

/// Several circuits in one that share nothing but the supplies. The names of the first one's nets and devices begin with
/// "p1_", and so on.
sgm::Circuit side_by_side(const std::vector<sgm::Circuit>& parts);

/// The circuit somewhere among random `others`, with at least this many devices around it.
sgm::Circuit hidden(const sgm::Circuit& inner, const std::vector<sgm::Circuit>& others, std::size_t devices, Random& random);

/// A circuit in a few words: its pins, and the type, nets and size of each device, such as "res a b 1000". Types that nobody
/// knows are closed boxes.
sgm::Circuit drawn(const std::string& name, const std::string& pins, const std::vector<std::string>& devices);

}  // namespace check

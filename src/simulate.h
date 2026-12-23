// Simulates a circuit with its transistors as switches.
#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

#include "clean.h"

namespace sgm {

using Value = std::uint8_t;
inline constexpr Value kLow = 0, kHigh = 1, kUnknown = 2;
using State = std::vector<Value>;  ///< one value per net

struct HashState {
  std::size_t operator()(const State& s) const {
    std::uint64_t h = 0xcbf29ce484222325u;
    for (const Value v : s) h = (h ^ v) * 0x100000001b3u;
    return static_cast<std::size_t>(h ^ (h >> 32));
  }
};

/// A net takes the value of what it is connected to, and keeps its value without a connection. If high and low meet, the
/// resistances decide.
///
/// Where they do not give a clear winner, a net keeps its value while other nets still change. Usually one side turns off
/// by then. If not, the present value is assumed to give way, because a latch that is written to is the common case. If
/// that does not end it either, the value is unknown.
class Simulator {
 public:
  /// Only for transistors of known polarity, resistors and capacitors. The circuit must outlive the simulator.
  explicit Simulator(const Cleaned& circuit);

  /// The nets that are held from outside, besides the supplies. To be called first.
  void set_inputs(const std::vector<NetId>& inputs);

  /// All nets at this value, apart from the supplies.
  State start(Value value) const;

  /// Lets the circuit react until nothing changes. All nets switch in step, so the shorter path wins a race. What never
  /// comes to rest becomes unknown, but with break_ties, one net after the other may switch then.
  void settle(State& now, bool break_ties = false);

  /// Right after settle(): is a net that is not held connected to nothing? 0 = no, 1 = yes, kUnknown = it depends.
  Value floats(NetId net) const { return last_[place_[net].island]->floats[place_[net].number]; }

  /// Did high and low meet anywhere, so that other sizes could change the result?
  bool uses_sizes() const { return uses_sizes_; }

  /// Grows with the effort, by about one in 0.1 microseconds.
  std::size_t work() const { return work_; }

 private:
  struct Switch {
    std::uint32_t a, b, gate;  // nets, gate = kNone: always on
    int polarity;
    double conductance;
    bool size_known;
  };
  /// What the nets of an island do next.
  struct Reaction {
    State next, floats;
    std::vector<char> undecided;
    bool any_undecided = false;
  };
  /// Nets that switches can connect with each other without going through a held net. What they do only depends on the
  /// nets that the island sees, so it is computed once for each combination of values.
  struct Island {
    std::vector<NetId> nets;  // first its own, then the others it sees: gates and held nets
    std::size_t own = 0;
    std::vector<char> big;    // own nets that hold more charge than those inside a stack
    std::vector<Switch> switches;  // with positions in `nets`
    std::unordered_map<State, Reaction, HashState> known;
  };
  struct Place {
    std::uint32_t island, number;
  };

  const Reaction& react(Island& island, const State& now);
  void connect(const Island& island, bool n_on, bool p_on, Reaction& out);
  void fight(const Island& island, std::uint32_t root, Reaction& out);
  std::uint32_t find(std::uint32_t n);

  const Cleaned& circuit_;
  std::vector<Switch> switches_;
  std::vector<char> big_, held_;
  std::vector<Island> islands_;
  std::vector<Place> place_;                         // [net] if it is not held
  std::vector<std::vector<std::uint32_t>> viewers_;  // [net] islands that see it
  std::vector<const Reaction*> last_;                // [island]
  bool uses_sizes_ = false;
  std::size_t work_ = 0;
  // scratch
  State view_;               // [net of the island]
  std::vector<char> gates_;  // [switch] 1 = on, 2 = the gate is unknown
  std::vector<char> on_;     // [switch] is it on in the case that is being looked at?
  std::vector<std::uint32_t> group_, nets_, row_of_;
  std::vector<char> pulled_, charge_;
  std::vector<double> matrix_;
  Reaction other_;
  std::vector<char> dirty_, gave_way_, restless_;
  std::vector<std::pair<NetId, Value>> changes_;
};

}  // namespace sgm

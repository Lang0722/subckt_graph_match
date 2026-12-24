#include "function.h"

#include <algorithm>
#include <set>
#include <unordered_map>

#include "hash.h"
#include "isomorphism.h"
#include "simulate.h"
#include "stacks.h"

namespace sgm {
namespace {

constexpr Value kFloating = 3;  // only for what is seen at an output

constexpr std::size_t kMaxInputs = 8;
constexpr std::size_t kMaxOpen = 6;       // pins that could be inputs or outputs
constexpr std::size_t kMaxWork = 100'000;  // see Simulator::work(), about 10 ms

struct GiveUp {};  // thrown when the effort limit is reached

// -- behaviour --------------------------------------------------------------------------------------------------------

/// An input, or two that always have opposite values.
struct Input {
  NetId net;
  NetId opposite = kNone;
};

/// States with the values of the outputs, and the state that follows when an input changes.
struct Machine {
  std::size_t inputs = 0, outputs = 0;
  std::vector<std::uint32_t> given;  // [state] input values as bits
  std::vector<Value> value;          // [state * outputs + output]
  std::vector<std::uint32_t> next;   // [state * inputs + input]
  std::size_t size() const { return given.size(); }
  bool has_memory() const { return size() > (std::size_t{1} << inputs); }
};

/// Gives pairs of numbers a number, in the order in which they first come up.
class PairNumbers {
 public:
  /// Starts again, with room for this many pairs.
  void clear(std::size_t pairs) {
    std::size_t size = 4;
    while (size < 2 * pairs) size *= 2;
    slots_.assign(size, {0, kNone});
    count_ = 0;
  }
  std::uint32_t operator()(std::uint32_t a, std::uint32_t b) {
    const std::uint64_t pair = std::uint64_t{a} << 32 | b;
    std::size_t at = mix(pair) & (slots_.size() - 1);
    while (slots_[at].number != kNone && slots_[at].pair != pair) at = (at + 1) & (slots_.size() - 1);
    if (slots_[at].number == kNone) slots_[at] = {pair, count_++};
    return slots_[at].number;
  }
  std::uint32_t count() const { return count_; }

 private:
  struct Slot {
    std::uint64_t pair;
    std::uint32_t number;
  };
  std::vector<Slot> slots_;
  std::uint32_t count_ = 0;
};

/// Puts states that no sequence of inputs can tell apart into the same group, looking only at some of the inputs.
std::vector<std::uint32_t> equal_states(const Machine& m, std::uint32_t inputs_seen) {
  std::vector<std::uint32_t> group(m.size()), now;
  PairNumbers number;
  const auto split = [&](std::vector<std::uint32_t>& groups, auto&& by) {
    number.clear(m.size());
    for (std::size_t s = 0; s < m.size(); ++s) groups[s] = number(groups[s], by(s));
  };
  for (std::size_t s = 0; s < m.size(); ++s) group[s] = m.given[s] & inputs_seen;
  split(group, [](std::size_t) { return 0u; });
  for (std::size_t o = 0; o < m.outputs; ++o) {
    split(group, [&](std::size_t s) { return std::uint32_t{m.value[s * m.outputs + o]}; });
  }
  for (std::uint32_t before = 0; before != number.count();) {
    before = number.count();
    now = group;
    for (std::size_t i = 0; i < m.inputs; ++i) split(now, [&](std::size_t s) { return group[m.next[s * m.inputs + i]]; });
    group.swap(now);
  }
  return group;  // numbered in the order of their first state
}

Machine smallest(const Machine& m) {
  const std::vector<std::uint32_t> group = equal_states(m, ~0u);
  Machine out;
  out.inputs = m.inputs;
  out.outputs = m.outputs;
  for (std::size_t s = 0; s < m.size(); ++s) {
    if (group[s] != out.size()) continue;
    out.given.push_back(m.given[s]);
    for (std::size_t o = 0; o < m.outputs; ++o) out.value.push_back(m.value[s * m.outputs + o]);
    for (std::size_t i = 0; i < m.inputs; ++i) out.next.push_back(group[m.next[s * m.inputs + i]]);
  }
  return out;
}

/// Both must have the same inputs and outputs, and a way from every state to every other.
bool same_behaviour(const Machine& a, const Machine& b) {
  Machine both = a;
  both.given.insert(both.given.end(), b.given.begin(), b.given.end());
  both.value.insert(both.value.end(), b.value.begin(), b.value.end());
  for (const std::uint32_t s : b.next) both.next.push_back(s + static_cast<std::uint32_t>(a.size()));
  const std::vector<std::uint32_t> group = equal_states(both, ~0u);
  return std::find(group.begin() + static_cast<std::ptrdiff_t>(a.size()), group.end(), group[0]) != group.end();
}

/// Does every input make a difference at some time?
bool all_inputs_matter(const Machine& m) {
  for (std::size_t i = 0; i < m.inputs; ++i) {
    const std::vector<std::uint32_t> group = equal_states(m, ~(1u << i));
    bool matters = false;
    for (std::size_t s = 0; s < m.size() && !matters; ++s) matters = group[s] != group[m.next[s * m.inputs + i]];
    if (!matters) return false;
  }
  return true;
}

/// Simulates a circuit with given inputs and outputs until all its states are known.
class Explorer {
 public:
  Explorer(Simulator& simulator, std::vector<Input> inputs, std::vector<NetId> outputs)
      : sim_(simulator), inputs_(std::move(inputs)), outputs_(std::move(outputs)) {
    std::vector<NetId> nets;
    for (const Input& i : inputs_) {
      nets.push_back(i.net);
      if (i.opposite != kNone) nets.push_back(i.opposite);
    }
    sim_.set_inputs(nets);
  }

  /// The smallest machine, or nothing if the outputs do not become definite.
  std::optional<Machine> run(bool choose_start) {
    if (without_memory()) return outputs_work() ? std::optional(machine_) : std::nullopt;
    if (with_memory(kUnknown)) return finished();
    if (!choose_start || !with_memory(kLow)) return std::nullopt;
    std::optional<Machine> low = finished();
    if (!low || !with_memory(kHigh)) return std::nullopt;
    const std::optional<Machine> high = finished();
    return high && same_behaviour(*low, *high) ? low : std::nullopt;
  }

  /// How often do the outputs float?
  double floating() const { return floating_; }

 private:
  /// The smallest machine that behaves like the one that was found.
  std::optional<Machine> finished() {
    if (!outputs_work()) return std::nullopt;
    // An output that floats at times: if the inputs alone tell when, it is a three-state output. If not, it stores a
    // value, like the output of a dynamic flip-flop, and what counts is this value.
    Machine m = smallest(machine_);
    if (!m.has_memory()) return m;
    machine_.value = held_;
    return smallest(machine_);
  }

  /// Is every output driven high at times and low at others?
  bool outputs_work() {
    std::size_t count = 0;
    for (std::size_t o = 0; o < machine_.outputs; ++o) {
      std::size_t seen[4] = {};
      for (std::size_t s = 0; s < machine_.size(); ++s) ++seen[machine_.value[s * machine_.outputs + o]];
      if (seen[kLow] == 0 || seen[kHigh] == 0) return false;
      count += seen[kFloating];
    }
    floating_ = static_cast<double>(count) / static_cast<double>(machine_.value.size());
    return true;
  }

  void settle(State& s, bool break_ties = false) {
    sim_.settle(s, break_ties);
    if (sim_.work() > kMaxWork) throw GiveUp();
  }

  void set_input(State& s, std::size_t i, bool value) const {
    s[inputs_[i].net] = value;
    if (inputs_[i].opposite != kNone) s[inputs_[i].opposite] = !value;
  }

  void clear() {
    machine_ = Machine();
    machine_.inputs = inputs_.size();
    machine_.outputs = outputs_.size();
    held_.clear();
  }

  /// Notes the values of the outputs, right after settle(). False if something is unknown.
  bool look(const State& s, bool with_held) {
    for (const NetId n : outputs_) {
      const Value floats = sim_.floats(n), value = floats == 1 ? kFloating : floats == 0 ? s[n] : kUnknown;
      if (value == kUnknown || (with_held && s[n] == kUnknown)) return false;
      machine_.value.push_back(value);
      held_.push_back(s[n]);
    }
    return true;
  }

  /// If the inputs alone settle all outputs, whatever was there before, the truth table is everything.
  bool without_memory() {
    clear();
    for (std::uint32_t given = 0; given < (1u << inputs_.size()); ++given) {
      State s = sim_.start(kUnknown);
      for (std::size_t i = 0; i < inputs_.size(); ++i) set_input(s, i, (given >> i) & 1);
      settle(s);
      if (!look(s, false)) return false;
      machine_.given.push_back(given);
      for (std::size_t i = 0; i < inputs_.size(); ++i) machine_.next.push_back(given ^ (1u << i));
    }
    return true;
  }

  /// Changes one input after the other, first in a random order, then once through all combinations. If this leads from
  /// "all nets unknown" to known outputs, the same changes lead there from every real start, so it does not matter how
  /// the circuit wakes up. Some circuits, such as frequency dividers, never get there. For those a start is chosen, and
  /// two different ones have to give the same result.
  bool with_memory(Value start) {
    State s = sim_.start(start);
    for (std::size_t i = 0; i < inputs_.size(); ++i) set_input(s, i, false);
    settle(s, start != kUnknown);
    std::uint32_t given = 0;
    const std::size_t random_steps = 8 * inputs_.size(), all_steps = random_steps + (std::size_t{1} << inputs_.size());
    for (std::size_t k = 1; k < all_steps; ++k) {
      if (start == kUnknown && std::find(s.begin(), s.end(), kUnknown) == s.end()) break;
      std::size_t i = 0;
      if (k < random_steps) {
        i = mix(k) % inputs_.size();
      } else {  // the Gray code: only one input changes from one combination to the next
        while (((k - random_steps + 1) >> i & 1) == 0) ++i;
        if (i == inputs_.size()) break;
      }
      given ^= 1u << i;
      set_input(s, i, (given >> i) & 1);
      settle(s, start != kUnknown);
    }
    clear();
    if (!look(s, true)) return false;
    machine_.given = {given};
    std::unordered_map<State, std::uint32_t, HashState> number{{s, 0}};
    std::vector<const State*> states{&number.begin()->first};
    State after;
    for (std::uint32_t k = 0; k < states.size(); ++k) {
      for (std::size_t i = 0; i < inputs_.size(); ++i) {
        after = *states[k];
        const std::uint32_t bits = machine_.given[k] ^ (1u << i);
        set_input(after, i, (bits >> i) & 1);
        settle(after);
        const auto [it, added] = number.try_emplace(after, static_cast<std::uint32_t>(states.size()));
        machine_.next.push_back(it->second);
        if (!added) continue;
        if (!look(it->first, true)) return false;
        states.push_back(&it->first);
        machine_.given.push_back(bits);
      }
    }
    return keep_lasting();
  }

  /// The states that can be reached from this one, or with `back` those that lead to it.
  std::vector<char> connected(std::uint32_t from, bool back) const {
    const Machine& m = machine_;
    std::vector<std::vector<std::uint32_t>> before(back ? m.size() : 0);
    for (std::size_t k = 0; back && k < m.next.size(); ++k) {
      before[m.next[k]].push_back(static_cast<std::uint32_t>(k / m.inputs));
    }
    std::vector<char> reached(m.size(), 0);
    std::vector<std::uint32_t> queue{from};
    reached[from] = 1;
    const auto visit = [&](std::uint32_t s) {
      if (reached[s]) return;
      reached[s] = 1;
      queue.push_back(s);
    };
    for (std::size_t k = 0; k < queue.size(); ++k) {
      const std::uint32_t s = queue[k];
      if (back) {
        for (const std::uint32_t x : before[s]) visit(x);
      } else {
        for (std::size_t i = 0; i < m.inputs; ++i) visit(m.next[s * m.inputs + i]);
      }
    }
    return reached;
  }

  /// Drops states that are only passed once, on the way from the start to those that the circuit returns to again and
  /// again. False if it can end up in two such sets, because then the start decides what the circuit does.
  bool keep_lasting() {
    std::uint32_t start = 0;
    std::vector<char> lasting;
    for (bool found = false; !found;) {  // go on to a state without a way back, until there is always one
      lasting = connected(start, false);
      const std::vector<char> can_return = connected(start, true);
      found = true;
      for (std::uint32_t s = 0; s < lasting.size() && found; ++s) {
        if (!lasting[s] || can_return[s]) continue;
        start = s;
        found = false;
      }
      if (found && std::find(can_return.begin(), can_return.end(), 0) != can_return.end()) return false;
    }
    const Machine all = std::move(machine_);
    const std::vector<Value> all_held = std::move(held_);
    clear();
    std::vector<std::uint32_t> number(all.size(), 0);
    std::uint32_t kept = 0;
    for (std::size_t s = 0; s < all.size(); ++s) {
      if (lasting[s]) number[s] = kept++;
    }
    for (std::size_t s = 0; s < all.size(); ++s) {
      if (!lasting[s]) continue;
      machine_.given.push_back(all.given[s]);
      for (std::size_t o = 0; o < all.outputs; ++o) {
        machine_.value.push_back(all.value[s * all.outputs + o]);
        held_.push_back(all_held[s * all.outputs + o]);
      }
      for (std::size_t i = 0; i < all.inputs; ++i) machine_.next.push_back(number[all.next[s * all.inputs + i]]);
    }
    return true;
  }

  Simulator& sim_;
  std::vector<Input> inputs_;
  std::vector<NetId> outputs_;
  Machine machine_;
  std::vector<Value> held_;  // like machine_.value, but with the stored value where an output floats
  double floating_ = 0;
};

// -- which pins are inputs? -------------------------------------------------------------------------------------------

struct Pins {
  std::vector<Input> inputs;
  std::vector<NetId> outputs;
  Machine machine;
};

/// Pins that only lead to gates are inputs. Pins at channels can be both. A choice is possible if all outputs are driven,
/// high at times and low at others, and if every input makes a difference.
class PinFinder {
 public:
  explicit PinFinder(const Cleaned& circuit) : circuit_(circuit), sim_(circuit) {}

  std::optional<Pins> run() {
    std::vector<char> at_gates[2];  // of NMOS, of PMOS
    for (auto& v : at_gates) v.assign(circuit_.nets.size(), 0);
    contacts_.assign(circuit_.nets.size(), 0);
    for (const Unit& u : circuit_.units) {
      if (u.behaviour == Behaviour::capacitor) continue;
      ++contacts_[u.a];
      ++contacts_[u.b];
      if (u.gate != kNone) at_gates[u.type->polarity > 0 ? 0 : 1][u.gate] = 1;
    }
    for (NetId n = 0; n < circuit_.nets.size(); ++n) {
      if (!circuit_.nets[n].port || circuit_.nets[n].role != Role::signal) continue;
      if (contacts_[n] > 0) {
        sort_out(n);
      } else if (at_gates[0][n] || at_gates[1][n]) {
        sure_.push_back({n});
      }
    }
    join_clocks();
    if (open_.empty() || open_.size() > kMaxOpen || sure_.size() > kMaxInputs) return std::nullopt;
    try {
      if (std::optional<Pins> found = search()) return found;
      // Maybe two inputs must not be equal, such as rst and rstb: one that leads to NMOS, the other to PMOS.
      std::vector<std::size_t> only[2];
      for (std::size_t i = 0; i < sure_.size(); ++i) {
        const bool n_side = at_gates[0][sure_[i].net], p_side = at_gates[1][sure_[i].net];
        if (sure_[i].opposite == kNone && n_side != p_side) only[n_side ? 0 : 1].push_back(i);
      }
      if (only[0].size() != 1 || only[1].size() != 1) return std::nullopt;
      sure_[only[0][0]].opposite = sure_[only[1][0]].net;
      sure_.erase(sure_.begin() + static_cast<std::ptrdiff_t>(only[1][0]));
      return search();
    } catch (const GiveUp&) {
      return std::nullopt;
    }
  }

  bool uses_sizes() const { return sim_.uses_sizes(); }

 private:
  struct Attempt {
    Pins pins;
    double floating;       // how often the outputs float
    std::size_t contacts;  // at the inputs
  };

  /// What can this pin be? An output needs something that pulls it high and something that pulls it low: a supply or
  /// another pin. If the supplies alone cannot do it, it is most likely an input.
  void sort_out(NetId pin) {
    bool pins = false, high = false, low = false;
    std::vector<NetId> queue{pin};
    std::vector<char> seen(circuit_.nets.size(), 0);
    seen[pin] = 1;
    for (std::size_t k = 0; k < queue.size(); ++k) {
      for (const Unit& u : circuit_.units) {
        if (u.behaviour == Behaviour::capacitor || (u.a != queue[k] && u.b != queue[k])) continue;
        const NetId other = u.a == queue[k] ? u.b : u.a;
        if (seen[other]) continue;
        seen[other] = 1;
        const CleanNet& net = circuit_.nets[other];
        high = high || net.role == Role::power;
        low = low || net.role == Role::ground;
        pins = pins || (net.role == Role::signal && net.port);
        if (net.role == Role::signal && !net.port) queue.push_back(other);
      }
    }
    if (!pins && !(high && low)) {
      sure_.push_back({pin});
    } else {
      if (!(high && low)) likely_inputs_ |= 1u << std::min<std::size_t>(open_.size(), kMaxOpen);
      open_.push_back(pin);
    }
  }

  /// `choice`: which of the open pins are inputs, as bits.
  std::optional<Attempt> attempt(std::uint32_t choice) {
    Attempt out{{sure_, {}, {}}, 0, 0};
    for (std::size_t k = 0; k < open_.size(); ++k) {
      if ((choice >> k) & 1) {
        out.pins.inputs.push_back({open_[k]});
        out.contacts += contacts_[open_[k]];
      } else {
        out.pins.outputs.push_back(open_[k]);
      }
    }
    if (out.pins.inputs.empty() || out.pins.outputs.empty() || out.pins.inputs.size() > kMaxInputs) return std::nullopt;
    Explorer explorer(sim_, out.pins.inputs, out.pins.outputs);
    std::optional<Machine> machine = explorer.run(choice == 0);
    if (!machine || !all_inputs_matter(*machine)) return std::nullopt;
    out.pins.machine = std::move(*machine);
    out.floating = explorer.floating();
    return out;
  }

  /// The best choice has outputs that rarely float, and few inputs with few contacts.
  std::optional<Pins> search() {
    std::optional<Attempt> best = attempt(likely_inputs_);
    if (best && best->floating == 0) return std::move(best->pins);
    best.reset();
    bool unique = true;
    for (std::size_t size = 0; size < open_.size(); ++size) {
      for (std::uint32_t choice = 0; choice < (1u << open_.size()); ++choice) {
        std::size_t count = 0;
        for (std::uint32_t bits = choice; bits != 0; bits &= bits - 1) ++count;
        if (count != size) continue;
        std::optional<Attempt> now = attempt(choice);
        if (!now) continue;
        if (best) {
          if (now->floating > best->floating) continue;
          if (now->floating == best->floating) {  // more inputs would have to be worth it
            if (now->pins.inputs.size() > best->pins.inputs.size() || now->contacts > best->contacts) continue;
            if (now->contacts == best->contacts) {
              unique = false;
              continue;
            }
          }
        }
        best = std::move(now);
        unique = true;
      }
      if (best && best->floating == 0) break;
    }
    // Two equal choices: signals can go both ways, as in a transmission gate or a memory cell.
    if (!best || !unique) return std::nullopt;
    return std::move(best->pins);
  }

  /// Two inputs are opposites if one opens the NMOS and the other the PMOS side of a transmission gate or of a clocked
  /// inverter.
  void join_clocks() {
    const Chains chains = find_chains(circuit_);
    std::vector<std::pair<std::vector<NetId>, const Chain*>> sides[2];  // N, P: gates in order of number
    for (const Chain& c : chains.list) {
      std::vector<NetId> gates;
      for (std::size_t k = 0; k <= c.inner.size(); ++k) gates.push_back(chains.parts.list[c.first + k].gate);
      std::sort(gates.begin(), gates.end());
      const int polarity = circuit_.units[chains.parts.list[c.first].unit].type->polarity;
      sides[polarity > 0 ? 0 : 1].emplace_back(std::move(gates), &c);
    }
    for (const auto& [n_gates, n] : sides[0]) {
      for (const auto& [p_gates, p] : sides[1]) {
        const bool same_ends = std::minmax(n->a, n->b) == std::minmax(p->a, p->b);
        const bool share_end = n->a == p->a || n->a == p->b || n->b == p->a || n->b == p->b;
        if (n_gates.size() != p_gates.size() || !(same_ends || (share_end && n_gates.size() > 1))) continue;
        std::vector<NetId> only_n, only_p;
        std::set_difference(n_gates.begin(), n_gates.end(), p_gates.begin(), p_gates.end(), std::back_inserter(only_n));
        std::set_difference(p_gates.begin(), p_gates.end(), n_gates.begin(), n_gates.end(), std::back_inserter(only_p));
        if (only_n.size() != 1 || only_p.size() != 1) continue;
        const auto find = [&](NetId net) {
          return std::find_if(sure_.begin(), sure_.end(), [&](const Input& i) { return i.net == net; });
        };
        const auto a = find(only_n[0]), b = find(only_p[0]);
        if (a == sure_.end() || b == sure_.end() || a->opposite != kNone || b->opposite != kNone) continue;
        a->opposite = b->net;
        sure_.erase(b);
      }
    }
  }

  const Cleaned& circuit_;
  Simulator sim_;
  std::vector<Input> sure_;            // certainly inputs
  std::vector<NetId> open_;            // inputs or outputs
  std::uint32_t likely_inputs_ = 0;    // some of open_, as bits
  std::vector<std::size_t> contacts_;  // [net] of channels and resistors
};

// -- writing it down --------------------------------------------------------------------------------------------------

/// Which outputs are not driven from the supply of the first stage? Those belong to a level shifter.
class SupplyFinder {
 public:
  explicit SupplyFinder(const Cleaned& circuit) : circuit_(circuit) {}

  std::vector<char> shifted(const Pins& pins) const {
    std::set<NetId> first;
    for (const Unit& u : circuit_.units) {
      if (u.behaviour != Behaviour::transistor || u.type->polarity > 0) continue;
      const bool at_input = std::any_of(pins.inputs.begin(), pins.inputs.end(),
                                        [&](const Input& i) { return u.gate == i.net || u.gate == i.opposite; });
      if (at_input) add_supplies(u.a, u.b, first);
    }
    std::vector<char> out;
    for (const NetId n : pins.outputs) {
      std::set<NetId> own;
      add_supplies(n, n, own);
      out.push_back(!own.empty() && !std::includes(own.begin(), own.end(), first.begin(), first.end()));
    }
    return out;
  }

 private:
  /// Adds the power nets that can be reached through PMOS channels.
  void add_supplies(NetId a, NetId b, std::set<NetId>& supplies) const {
    std::vector<NetId> queue{a, b};
    std::set<NetId> seen{a, b};
    for (std::size_t k = 0; k < queue.size(); ++k) {
      if (circuit_.nets[queue[k]].role != Role::signal) {
        if (circuit_.nets[queue[k]].role == Role::power) supplies.insert(queue[k]);
        continue;
      }
      for (const Unit& u : circuit_.units) {
        if (u.behaviour != Behaviour::transistor || u.type->polarity > 0) continue;
        if (u.a != queue[k] && u.b != queue[k]) continue;
        const NetId other = u.a == queue[k] ? u.b : u.a;
        if (seen.insert(other).second) queue.push_back(other);
      }
    }
  }

  const Cleaned& circuit_;
};

Function write_down(const Pins& pins, const std::vector<char>& shifted) {
  const Machine& m = pins.machine;
  // Outputs that are equal or opposite in every state belong together. Only one of them is needed.
  struct Output {
    std::size_t number;
    NetId net, opposite = kNone;
    bool any_polarity;
  };
  std::vector<Output> outputs;
  const auto compare = [&](std::size_t x, std::size_t y, bool opposite) {
    for (std::size_t s = 0; s < m.size(); ++s) {
      const Value a = m.value[s * m.outputs + x], b = m.value[s * m.outputs + y];
      if (a == kFloating || b == kFloating ? a != b : (a == b) == opposite) return false;
    }
    return shifted[x] == shifted[y];
  };
  for (std::size_t o = 0; o < m.outputs; ++o) {
    bool known = false;
    for (std::size_t k = 0; k < outputs.size() && !known; ++k) {
      known = compare(o, outputs[k].number, false);
      if (known || !compare(o, outputs[k].number, true)) continue;
      known = true;
      if (outputs[k].opposite == kNone) outputs[k].opposite = pins.outputs[o];
    }
    if (!known) outputs.push_back({o, pins.outputs[o], kNone, m.has_memory() || shifted[o]});
  }

  // Complementary pairs of which one pin has to be chosen: numbers of inputs, then of outputs.
  std::vector<std::size_t> pairs;
  for (std::size_t i = 0; i < pins.inputs.size(); ++i) {
    if (pins.inputs[i].opposite != kNone) pairs.push_back(i);
  }
  for (std::size_t o = 0; o < outputs.size(); ++o) {
    if (outputs[o].opposite != kNone && !outputs[o].any_polarity) pairs.push_back(pins.inputs.size() + o);
  }
  if (pairs.size() > 4) pairs.resize(4);

  Function f;
  f.inputs = pins.inputs.size();
  f.memory = m.has_memory();
  for (std::uint32_t choice = 0; choice < (1u << pairs.size()); ++choice) {
    std::vector<char> flip(pins.inputs.size() + outputs.size(), 0);
    for (std::size_t k = 0; k < pairs.size(); ++k) flip[pairs[k]] = (choice >> k) & 1;
    Function::Form form;
    GraphBuilder graph;
    const auto add_pin = [&](std::uint64_t label, NetId net, NetId opposite) {
      const bool swap = flip[form.pins.size()] != 0;
      form.pins.push_back({swap ? opposite : net, swap ? net : opposite, kNone});
      return graph.node(label);
    };
    for (const Input& i : pins.inputs) add_pin(hash_text("input"), i.net, i.opposite);
    for (std::size_t o = 0; o < outputs.size(); ++o) {
      add_pin(hash_text(shifted[outputs[o].number] ? "shifted output" : "output"), outputs[o].net, outputs[o].opposite);
    }
    for (std::size_t o = 0; o < outputs.size(); ++o) {  // low and high look alike if the polarity does not count
      if (!outputs[o].any_polarity) continue;
      const auto pin = static_cast<Node>(pins.inputs.size() + o);
      form.pins[pin].low = graph.node(hash_text("value"));
      graph.edge(form.pins[pin].low, pin, 1);
      graph.edge(graph.node(hash_text("value")), pin, 1);
    }
    std::vector<Node> state(m.size());
    for (std::size_t s = 0; s < m.size(); ++s) {
      state[s] = graph.node(hash_text("state"));
      // States are told apart by their edges. What is low has none, unless its polarity does not count.
      for (std::size_t i = 0; i < m.inputs; ++i) {
        if (((m.given[s] >> i) & 1) != static_cast<unsigned>(flip[i])) graph.edge(state[s], static_cast<Node>(i), kHigh);
      }
      for (std::size_t o = 0; o < outputs.size(); ++o) {
        const auto pin = static_cast<Node>(pins.inputs.size() + o);
        Value v = m.value[s * m.outputs + outputs[o].number];
        if (v != kFloating && flip[pin]) v = v == kLow ? kHigh : kLow;
        if (v == kFloating) {
          graph.edge(state[s], pin, kFloating);
        } else if (outputs[o].any_polarity) {
          graph.edge(state[s], form.pins[pin].low + v, kHigh);
        } else if (v == kHigh) {
          graph.edge(state[s], pin, kHigh);
        }
      }
    }
    for (std::size_t s = 0; m.has_memory() && s < m.size(); ++s) {
      for (std::size_t i = 0; i < m.inputs; ++i) {
        const Node step = graph.node(hash_text("step"));
        graph.edge(step, static_cast<Node>(i), 1);
        graph.edge(step, state[s], 2);
        graph.edge(step, state[m.next[s * m.inputs + i]], 3);
      }
    }
    form.graph = graph.build();
    form.key = Partition(form.graph).fingerprint();
    f.forms.push_back(std::move(form));
  }
  return f;
}

}  // namespace

std::vector<std::pair<NetId, NetId>> Function::opposites() const {
  std::vector<std::pair<NetId, NetId>> out;
  for (std::size_t k = 0; k < inputs; ++k) {
    const Pin& pin = forms[0].pins[k];
    if (pin.opposite != kNone) out.emplace_back(pin.net, pin.opposite);
  }
  return out;
}

FunctionResult find_function(const Cleaned& circuit) {
  FunctionResult out;
  if (circuit.units.empty() || circuit.units.size() > 400) return out;
  for (const Unit& u : circuit.units) {
    const bool known = u.behaviour == Behaviour::resistor || u.behaviour == Behaviour::capacitor ||
                       (u.behaviour == Behaviour::transistor && u.type->polarity != 0);
    if (!known) return out;
  }
  PinFinder finder(circuit);
  const std::optional<Pins> pins = finder.run();
  out.uses_sizes = finder.uses_sizes();
  if (!pins) return out;
  const std::vector<char> shifted = SupplyFinder(circuit).shifted(*pins);
  const bool shifts = std::find(shifted.begin(), shifted.end(), 1) != shifted.end();
  if (pins->inputs.size() < 2 && !shifts) return out;  // buffers and inverters all do the same, that says nothing
  out.function = write_down(*pins, shifted);
  return out;
}

bool same_function(const Function& a, const Function& b, std::vector<PinPair>& pins) {
  std::vector<Node> map;
  for (const Function::Form& x : a.forms) {
    for (const Function::Form& y : b.forms) {
      if (x.key != y.key || find_isomorphism(x.graph, y.graph, map, 2'000'000) != Answer::yes) continue;
      pins.clear();
      for (Node v = 0; v < x.pins.size(); ++v) {
        const Function::Pin &p = x.pins[v], &q = y.pins[map[v]];
        const bool inverted = p.low != kNone && map[p.low] != q.low;
        const NetId like_net = inverted ? q.opposite : q.net, like_opposite = inverted ? q.net : q.opposite;
        if (like_net != kNone) pins.push_back({p.net, like_net, false});
        if (p.opposite != kNone && like_opposite != kNone) pins.push_back({p.opposite, like_opposite, false});
        if (like_net == kNone && p.opposite == kNone) pins.push_back({p.net, q.net, true});
      }
      return true;
    }
  }
  return false;
}

}  // namespace sgm

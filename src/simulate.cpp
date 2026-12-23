#include "simulate.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace sgm {

Simulator::Simulator(const Cleaned& circuit) : circuit_(circuit) {
  for (const CleanNet& n : circuit.nets) big_.push_back(n.port);
  for (const Unit& u : circuit.units) {
    if (u.behaviour == Behaviour::capacitor) {
      big_[u.a] = big_[u.b] = 1;
    } else if (u.behaviour == Behaviour::resistor) {
      switches_.push_back({u.a, u.b, kNone, 0, u.size > 0 ? 1 / u.size : 1e-5, true});
    } else {
      big_[u.gate] = 1;
      // Roughly 10 kOhm for an NMOS with W/L = 1, a PMOS is weaker. Transistors that are always on are loads, so they are
      // taken as weak if their size is not known. A diode cannot win against a switch: its net ends up at a level where
      // the other side of the current mirror is on.
      const int polarity = u.type->polarity;
      const bool load = circuit.nets[u.gate].role != Role::signal, diode = u.gate == u.a || u.gate == u.b;
      double conductance = u.size > 0 ? u.size * (polarity > 0 ? 1e-4 : 4e-5) : load ? 2e-5 : 4e-4;
      if (diode) conductance *= 0.02;
      switches_.push_back({u.a, u.b, u.gate, polarity, conductance, u.size > 0 || load || diode});
    }
  }
}

std::uint32_t Simulator::find(std::uint32_t n) {
  while (group_[n] != n) n = group_[n] = group_[group_[n]];
  return n;
}

void Simulator::set_inputs(const std::vector<NetId>& inputs) {
  const std::size_t count = circuit_.nets.size();
  held_.assign(count, 0);
  for (NetId n = 0; n < count; ++n) held_[n] = circuit_.nets[n].role != Role::signal;
  for (const NetId n : inputs) held_[n] = 1;

  group_.resize(count);
  std::iota(group_.begin(), group_.end(), 0);
  for (const Switch& s : switches_) {
    if (!held_[s.a] && !held_[s.b]) group_[find(s.a)] = find(s.b);
  }
  islands_.clear();
  place_.assign(count, {kNone, kNone});
  viewers_.assign(count, {});
  std::vector<std::uint32_t> island_of(count, kNone);  // [root]
  for (NetId n = 0; n < count; ++n) {
    if (held_[n]) continue;
    std::uint32_t& i = island_of[find(n)];
    if (i == kNone) {
      i = static_cast<std::uint32_t>(islands_.size());
      islands_.emplace_back();
    }
    place_[n] = {i, static_cast<std::uint32_t>(islands_[i].nets.size())};
    islands_[i].nets.push_back(n);
    islands_[i].big.push_back(big_[n]);
    islands_[i].own = islands_[i].nets.size();
  }
  for (const Switch& s : switches_) {
    if (s.a == s.b || (held_[s.a] && held_[s.b])) continue;
    Island& island = islands_[place_[held_[s.a] ? s.b : s.a].island];
    const auto local = [&](NetId n) {
      const auto it = std::find(island.nets.begin(), island.nets.end(), n);
      if (it == island.nets.end()) {
        island.nets.push_back(n);
        return static_cast<std::uint32_t>(island.nets.size() - 1);
      }
      return static_cast<std::uint32_t>(it - island.nets.begin());
    };
    Switch copy = s;
    copy.a = local(s.a);
    copy.b = local(s.b);
    if (s.gate != kNone) copy.gate = local(s.gate);
    island.switches.push_back(copy);
  }
  for (std::uint32_t i = 0; i < islands_.size(); ++i) {
    for (const NetId n : islands_[i].nets) viewers_[n].push_back(i);
  }
  last_.assign(islands_.size(), nullptr);
}

State Simulator::start(Value value) const {
  State s(circuit_.nets.size(), value);
  for (NetId n = 0; n < s.size(); ++n) {
    if (circuit_.nets[n].role != Role::signal) s[n] = circuit_.nets[n].role == Role::power ? kHigh : kLow;
  }
  return s;
}

void Simulator::settle(State& now, bool break_ties) {
  const std::size_t patience = 2 * now.size() + 20;
  gave_way_.assign(now.size(), 0);
  restless_.assign(now.size(), 0);
  dirty_.assign(islands_.size(), 1);
  for (std::size_t step = 0;; ++step) {
    changes_.clear();
    for (std::size_t i = 0; i < islands_.size(); ++i) {
      if (!dirty_[i]) continue;
      dirty_[i] = 0;
      last_[i] = &react(islands_[i], now);
      for (std::size_t k = 0; k < islands_[i].own; ++k) {
        const NetId n = islands_[i].nets[k];
        if (last_[i]->next[k] != now[n] && !restless_[n]) changes_.emplace_back(n, last_[i]->next[k]);
      }
    }
    if (changes_.empty()) {
      for (std::size_t i = 0; i < islands_.size(); ++i) {
        for (std::size_t k = 0; last_[i]->any_undecided && k < islands_[i].own; ++k) {
          const NetId n = islands_[i].nets[k];
          if (!last_[i]->undecided[k] || now[n] == kUnknown) continue;
          changes_.emplace_back(n, gave_way_[n] ? kUnknown : now[n] == kLow ? kHigh : kLow);
          gave_way_[n] = 1;
        }
      }
      if (changes_.empty()) return;
    } else if (step > patience) {
      if (break_ties && step < 4 * patience) {
        changes_.resize(1);
        dirty_.assign(islands_.size(), 1);  // the others have to try again
      } else {
        for (auto& [n, value] : changes_) {
          value = kUnknown;
          restless_[n] = 1;  // and stays unknown, so this comes to an end
        }
      }
    }
    for (const auto& [n, value] : changes_) {
      now[n] = value;
      for (const std::uint32_t i : viewers_[n]) dirty_[i] = 1;
    }
  }
}

const Simulator::Reaction& Simulator::react(Island& island, const State& now) {
  view_.clear();
  for (const NetId n : island.nets) view_.push_back(now[n]);
  ++work_;
  const auto [it, is_new] = island.known.try_emplace(view_);
  Reaction& out = it->second;
  if (!is_new) return out;
  work_ += 10 + island.switches.size();

  bool unsure = false;
  gates_.clear();
  for (const Switch& s : island.switches) {
    const Value gate = s.gate == kNone ? kHigh : view_[s.gate];
    gates_.push_back(s.polarity == 0 ? 1 : gate == kUnknown ? 2 : (gate == kHigh) == (s.polarity > 0));
    unsure = unsure || gates_.back() == 2;
  }
  out.undecided.assign(island.own, 0);
  connect(island, false, false, out);
  // Some gates are unknown: only what comes out the same with these transistors on and off is certain.
  for (int k = 1; unsure && k < 4; ++k) {
    other_.undecided.assign(island.own, 0);
    connect(island, k != 3, k != 2, other_);
    for (std::size_t n = 0; n < island.own; ++n) {
      if (other_.next[n] != out.next[n]) out.next[n] = kUnknown;
      if (other_.floats[n] != out.floats[n]) out.floats[n] = kUnknown;
      out.undecided[n] = out.undecided[n] || other_.undecided[n];
    }
  }
  out.any_undecided = std::find(out.undecided.begin(), out.undecided.end(), 1) != out.undecided.end();
  return out;
}

/// One case. n_on, p_on: are transistors with an unknown gate on?
void Simulator::connect(const Island& island, bool n_on, bool p_on, Reaction& out) {
  const std::size_t own = island.own;
  on_ = gates_;
  for (std::size_t i = 0; i < on_.size(); ++i) {
    if (on_[i] == 2) on_[i] = island.switches[i].polarity > 0 ? n_on : p_on;
  }
  group_.resize(own);
  std::iota(group_.begin(), group_.end(), 0);
  pulled_.assign(own, 0);
  charge_.assign(own, 0);
  for (std::size_t i = 0; i < on_.size(); ++i) {
    const Switch& s = island.switches[i];
    if (on_[i] && s.a < own && s.b < own) group_[find(s.a)] = find(s.b);
  }
  for (std::size_t i = 0; i < on_.size(); ++i) {  // bit 0: to low, bit 1: to high
    const Switch& s = island.switches[i];
    if (!on_[i] || (s.a < own && s.b < own)) continue;
    char& pull = pulled_[find(std::min(s.a, s.b))];
    pull = static_cast<char>(pull | 1 << view_[std::max(s.a, s.b)]);
  }
  // Floating groups keep their charge. Nets that lead to gates or pins hold far more of it than those inside stacks.
  for (std::uint32_t n = 0; n < own; ++n) {
    char& kept = charge_[find(n)];
    kept = static_cast<char>(kept | 1 << (view_[n] + (island.big[n] ? 0 : 3)));
  }
  out.next.assign(view_.begin(), view_.begin() + static_cast<std::ptrdiff_t>(own));
  out.floats.assign(own, 0);
  for (std::uint32_t n = 0; n < own; ++n) {
    const std::uint32_t root = find(n);
    if (pulled_[root] == 0) {
      const int held = (charge_[root] & 7) != 0 ? charge_[root] & 7 : charge_[root] >> 3;
      out.next[n] = held == 1 ? kLow : held == 2 ? kHigh : kUnknown;
      out.floats[n] = 1;
    } else if (pulled_[root] != 3) {
      out.next[n] = pulled_[root] == 1 ? kLow : kHigh;
    } else if (n == root) {
      fight(island, root, out);
    }
  }
}

/// High and low meet in this group of nets: solves the network of resistors.
void Simulator::fight(const Island& island, std::uint32_t root, Reaction& out) {
  uses_sizes_ = true;
  nets_.clear();
  row_of_.resize(island.own);
  for (std::uint32_t n = 0; n < island.own; ++n) {
    if (find(n) != root) continue;
    row_of_[n] = static_cast<std::uint32_t>(nets_.size());
    nets_.push_back(n);
  }
  const std::size_t size = nets_.size(), width = size + 1;
  matrix_.assign(size * width, 0);  // conductances, and the current from the high side in the last column
  double* const m = matrix_.data();
  bool all_known = true;
  for (std::size_t i = 0; i < on_.size(); ++i) {
    const Switch& s = island.switches[i];
    if (!on_[i] || find(std::min(s.a, s.b)) != root) continue;
    all_known = all_known && s.size_known;
    for (const auto& [x, y] : {std::make_pair(s.a, s.b), std::make_pair(s.b, s.a)}) {
      if (x >= island.own) continue;
      double* row = &m[row_of_[x] * width];
      row[row_of_[x]] += s.conductance;
      if (y < island.own) {
        row[row_of_[y]] -= s.conductance;
      } else if (view_[y] == kHigh) {
        row[size] += s.conductance;
      }
    }
  }
  for (std::size_t k = 0; k < size; ++k) {  // the matrix is diagonally dominant, so no pivoting is needed
    for (std::size_t r = 0; r < size; ++r) {
      if (r == k || m[r * width + k] == 0) continue;
      const double factor = m[r * width + k] / m[k * width + k];
      for (std::size_t c = k; c < width; ++c) m[r * width + c] -= factor * m[k * width + c];
    }
  }
  const double margin = all_known ? 0.3 : 0.1;
  for (std::size_t k = 0; k < size; ++k) {
    const double level = m[k * width + size] / m[k * width + k];
    if (level < margin || level > 1 - margin) {
      out.next[nets_[k]] = level < margin ? kLow : kHigh;
    } else {
      out.undecided[nets_[k]] = 1;  // keeps its value
    }
  }
  work_ += size * size;
}

}  // namespace sgm

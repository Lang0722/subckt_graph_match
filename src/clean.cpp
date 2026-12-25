#include "clean.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>
#include <tuple>

#include "hash.h"
#include "roles.h"
#include "text.h"

namespace sgm {

double joined_size(Behaviour behaviour, bool in_series, double x, double y) {
  if (x <= 0 || y <= 0) return 0;
  const bool adds = (behaviour == Behaviour::resistor) == in_series;
  return adds ? x + y : x * y / (x + y);
}

namespace {

std::uint64_t label_of(const DeviceType* type, const Device& device) {
  if (type != nullptr) return hash_text(type->name);
  return combine(hash_text(lower(device.type)), device.pins.size());  // closed box: name and number of pins must agree
}

struct Raw : Unit {
  NetId bulk = kNone;
  bool was_transistor = false;  ///< but is used as a capacitor
};

class Cleaner {
 public:
  Cleaner(const Circuit& circuit, const Options& options, Keep keep)
      : circuit_(circuit), options_(options), keep_(keep), parent_(circuit.nets.size()) {
    out_.source = &circuit;
    out_.merged = Groups(circuit.devices.size());
    for (NetId n = 0; n < parent_.size(); ++n) {
      parent_[n] = n;
      port_.push_back(is_outside(circuit.nets[n]));
      given_.push_back(circuit.nets[n].role);
    }
  }

  Cleaned run() {
    read_devices();
    join_wires();
    const std::vector<Net>& nets = circuit_.nets;
    if (std::none_of(nets.begin(), nets.end(), [](const Net& n) { return n.port; })) guess_ports();
    find_roles();
    settle_polarity();
    if (!options_.keep_dummies) {
      std::vector<Raw> all;
      if (keep_ != Keep::what_works) all = units_;
      drop_dummies();
      if (keep_ != Keep::what_works) take_back(std::move(all));
      out_.has_mos_capacitors = std::any_of(units_.begin(), units_.end(), [](const Raw& u) { return u.was_transistor; });
    }
    if (keep_ != Keep::as_written) join_stack_copies();
    merge_units();
    number_nets();
    return std::move(out_);
  }

 private:
  // -- step 1: look up types, join the nets of wires ---------------------------------------------------------------

  void read_devices() {
    for (std::uint32_t i = 0; i < circuit_.devices.size(); ++i) {
      const Device& d = circuit_.devices[i];
      for (const std::uint32_t n : d.pins) {
        if (n >= circuit_.nets.size()) {
          throw std::invalid_argument(circuit_.name + ": device " + d.name + " refers to net number " +
                                      std::to_string(n) + ", but there are only " +
                                      std::to_string(circuit_.nets.size()));
        }
      }
      Raw u;
      u.type = options_.types.find(d.type);
      u.behaviour = u.type != nullptr ? u.type->behaviour : Behaviour::block;
      u.size = std::isfinite(d.size) ? d.size : 0;
      u.device = i;
      const std::size_t needed = u.behaviour == Behaviour::transistor ? 3 : u.behaviour == Behaviour::block ? 0 : 2;
      if (d.pins.size() < needed) {
        out_.notes.push_back(d.name + ": a " + u.type->name + " needs " + std::to_string(needed) +
                             " pins, so it is compared as a closed box");
        u.type = nullptr;
        u.behaviour = Behaviour::block;
      }
      u.label = label_of(u.type, d);
      switch (u.behaviour) {
        case Behaviour::transistor:
          u.a = d.pins[0];
          u.gate = d.pins[1];
          u.b = d.pins[2];
          if (d.pins.size() > 3) u.bulk = d.pins[3];
          break;
        case Behaviour::resistor:
        case Behaviour::capacitor:
          u.a = d.pins[0];
          u.b = d.pins[1];
          if (options_.ignore_rc) {
            if (u.behaviour == Behaviour::resistor) wires_.emplace_back(u.a, u.b);
            continue;
          }
          break;
        case Behaviour::wire:
          wires_.emplace_back(d.pins[0], d.pins[1]);
          continue;
        case Behaviour::diode:
          u.pins = {{d.pins[0], kFirstBlockPin + 'a'}, {d.pins[1], kFirstBlockPin + 'k'}};
          break;
        case Behaviour::block: {
          const std::string_view letters = u.type != nullptr ? std::string_view(u.type->pins) : std::string_view();
          for (std::uint32_t k = 0; k < d.pins.size(); ++k) {
            if (k >= letters.size()) {
              u.pins.push_back({d.pins[k], kFirstBlockPin + 256 + k});
            } else if (letters[k] != '-') {
              u.pins.push_back({d.pins[k], kFirstBlockPin + static_cast<unsigned char>(letters[k])});
            }
          }
          break;
        }
      }
      units_.push_back(std::move(u));
    }
  }

  std::string_view name(NetId n) const { return circuit_.nets[n].name; }
  static bool is_outside(const Net& n) { return n.port || n.global; }

  NetId find(NetId n) {
    while (parent_[n] != n) n = parent_[n] = parent_[parent_[n]];
    return n;
  }

  void join_wires() {
    if (wires_.empty()) return;
    // The net that survives is the one a reader would rather see: a supply, then a port, then the shortest name.
    const auto rank = [&](NetId n) {
      const Net& x = circuit_.nets[n];
      const bool supply = x.role == Role::power || x.role == Role::ground ||
                          (x.role == Role::automatic && role_from_name(x.name, options_) != Role::automatic);
      return std::make_tuple(!supply, !is_outside(x), x.name.size(), std::string_view(x.name));
    };
    for (const auto& [x, y] : wires_) {
      NetId keep = find(x), drop = find(y);
      if (keep == drop) continue;
      if (rank(drop) < rank(keep)) std::swap(keep, drop);
      parent_[drop] = keep;
    }
    // Its role is the surest one among the joined nets, so that the order of the wires does not matter.
    const auto how_sure = [&](NetId n) {
      const Net& x = circuit_.nets[n];
      if (x.role == Role::ground) return 4;
      if (x.role == Role::power) return 3;
      if (x.role == Role::signal) return 1;
      const bool outside = is_outside(x) || is_global_supply(x.name, options_);
      return outside && role_from_name(x.name, options_) != Role::automatic ? 2 : 0;
    };
    std::vector<int> sure(port_.size(), -1);
    for (NetId n = 0; n < port_.size(); ++n) {
      const NetId keep = find(n);
      if (is_outside(circuit_.nets[n])) port_[keep] = 1;
      if (const int now = how_sure(n); now > sure[keep]) {
        sure[keep] = now;
        given_[keep] = circuit_.nets[n].role;
      }
    }
    for (Raw& u : units_) {
      for (NetId* n : {&u.a, &u.b, &u.gate, &u.bulk}) {
        if (*n != kNone) *n = find(*n);
      }
      for (Pin& p : u.pins) p.net = find(p.net);
    }
  }

  // -- step 2: ports and supplies ----------------------------------------------------------------------------------

  template <class F>
  static void for_each_pin(const Unit& u, F&& f) {
    if (!u.is_branch()) {
      for (const Pin& p : u.pins) f(p.net);
      return;
    }
    f(u.a);
    f(u.b);
    if (u.gate != kNone) f(u.gate);
  }

  std::vector<std::uint32_t> count_pins() const {
    std::vector<std::uint32_t> count(port_.size(), 0);
    for (const Raw& u : units_) for_each_pin(u, [&](NetId n) { ++count[n]; });
    return count;
  }

  /// Both ends of a device that current flows through from one net to another, kNone for all others.
  static std::pair<NetId, NetId> ends_of(const Unit& u) {
    if (u.is_branch()) return {u.a, u.b};
    return u.pins.size() == 2 ? std::make_pair(u.pins[0].net, u.pins[1].net) : std::make_pair(kNone, kNone);
  }

  /// Which nets do nothing but lead to one other net, no matter by how many devices?
  std::vector<char> one_way() const {
    std::vector<char> out(port_.size(), 1);
    std::vector<NetId> next(port_.size(), kNone);
    for (const Raw& u : units_) {
      if (u.gate != kNone) out[u.gate] = 0;
      const auto [x, y] = ends_of(u);
      if (x == kNone) {
        for (const Pin& p : u.pins) out[p.net] = 0;
      } else if (x != y) {
        if (next[x] != kNone && next[x] != y) out[x] = 0;
        if (next[y] != kNone && next[y] != x) out[y] = 0;
        next[x] = y;
        next[y] = x;
      }
    }
    for (NetId n = 0; n < out.size(); ++n) out[n] = out[n] && next[n] != kNone;
    return out;
  }

  /// A circuit whose pins are not known: nets that nothing drives, or that go to one place only, lead outside.
  void guess_ports() {
    std::vector<char> driven(port_.size(), 0);
    for (const Raw& u : units_) {
      for_each_pin(u, [&](NetId n) {
        if (n != u.gate) driven[n] = 1;
      });
    }
    const std::vector<std::uint32_t> count = count_pins();
    const std::vector<char> end = one_way();
    for (NetId n = 0; n < port_.size(); ++n) {
      if (count[n] == 1 || end[n] || (count[n] > 0 && !driven[n])) port_[n] = 1;
    }
  }

  void find_roles() {
    role_.assign(port_.size(), Role::signal);
    std::vector<char> outside(port_.size(), 0);
    bool known[2] = {false, false};  // is there a ground, a power net?
    for (NetId n = 0; n < port_.size(); ++n) {
      if (given_[n] != Role::automatic) {
        role_[n] = given_[n];
      } else if (port_[n] || is_global_supply(name(n), options_)) {
        outside[n] = 1;
        const Role role = role_from_name(name(n), options_);
        if (role != Role::automatic) role_[n] = role;
      }
    }
    // No telling name? Then the wells show it: NMOS sit in the ground net, PMOS in the supply.
    std::vector<std::uint32_t> wells[2], gates(port_.size(), 0), channels(port_.size(), 0);
    std::uint32_t total[2] = {0, 0};
    wells[0].assign(port_.size(), 0);
    wells[1].assign(port_.size(), 0);
    for (const Raw& u : units_) {
      for_each_pin(u, [&](NetId n) {
        known[0] = known[0] || role_[n] == Role::ground;
        known[1] = known[1] || role_[n] == Role::power;
      });
      if (u.behaviour != Behaviour::transistor) continue;
      ++channels[u.a];
      ++channels[u.b];
      if (u.a != u.b && u.gate != u.a && u.gate != u.b) ++gates[u.gate];
      if (u.bulk != kNone && u.type->polarity != 0) {
        const int side = u.type->polarity > 0 ? 0 : 1;
        ++wells[side][u.bulk];
        ++total[side];
      }
    }
    const std::vector<std::uint32_t> count = count_pins();
    for (const int side : {0, 1}) {
      if (known[side]) continue;
      for (NetId n = 0; n < port_.size(); ++n) {
        const bool main_well = 2 * wells[side][n] > total[side];
        if (count[n] > 0 && outside[n] && wells[side][n] > 0 && wells[1 - side][n] == 0 &&
            (main_well || (channels[n] > 0 && gates[n] == 0))) {
          role_[n] = side == 0 ? Role::ground : Role::power;
        }
      }
    }
  }

  /// Transistors of unknown type: the well tells N from P.
  void settle_polarity() {
    for (Raw& u : units_) {
      if (u.behaviour != Behaviour::transistor || u.type->polarity != 0) continue;
      Role well = Role::automatic;
      if (u.bulk != kNone) {
        well = role_[u.bulk];
        if (well == Role::signal) well = role_from_name(name(u.bulk), options_);
      }
      const DeviceType* type = well == Role::ground  ? options_.types.find("nmos")
                               : well == Role::power ? options_.types.find("pmos")
                                                     : nullptr;
      if (type != nullptr) {
        u.type = type;
        u.label = hash_text(type->name);
      } else {
        out_.notes.push_back(circuit_.devices[u.device].name + ": cannot tell whether it is an NMOS or a PMOS");
      }
    }
  }

  // -- step 3: drop what carries no signal -------------------------------------------------------------------------

  void removed(const char* what) {
    out_.is_literal = false;
    for (auto& [name, times] : out_.removed) {
      if (name == what) {
        ++times;
        return;
      }
    }
    out_.removed.emplace_back(what, 1);
  }

  /// Puts everything back as it was, but remembers what was dropped.
  void take_back(std::vector<Raw>&& all) {
    std::vector<char> works(circuit_.devices.size(), 0);
    for (const Raw& u : units_) works[u.device] = 1;
    units_ = std::move(all);
    for (Raw& u : units_) u.idle = works[u.device] == 0;
    out_.is_literal = true;
    if (keep_ != Keep::as_transistors) return;
    const auto working = std::remove_if(units_.begin(), units_.end(), [](const Raw& u) { return u.idle; });
    out_.is_literal = working == units_.end();
    units_.erase(working, units_.end());
  }

  void drop_dummies() {
    drop_dead_devices();
    // Tied-off transistors, decaps and clamp diodes are accessories, but only next to a circuit that works without them.
    // In an ESD clamp or a decap cell they are the circuit.
    if (std::none_of(units_.begin(), units_.end(), [&](const Raw& u) { return accessory(u) != nullptr; })) return;
    const std::vector<Raw> all = units_;
    const std::vector<std::pair<std::string, int>> before = out_.removed;
    const bool was_literal = out_.is_literal;
    std::size_t kept = 0;
    for (std::size_t i = 0; i < units_.size(); ++i) {
      if (const char* const why = accessory(units_[i]); why != nullptr) {
        removed(why);
      } else {
        if (kept != i) units_[kept] = std::move(units_[i]);
        ++kept;
      }
    }
    units_.resize(kept);
    drop_dead_devices();
    const auto works = [](const Raw& u) { return u.behaviour == Behaviour::transistor || u.pins.size() >= 3; };
    if (std::count_if(units_.begin(), units_.end(), works) >= 2) return;
    units_ = all;
    out_.removed = before;
    out_.is_literal = was_literal;
  }

  const char* accessory(const Unit& u) const {
    const auto role = [&](NetId n) { return role_[n]; };
    switch (u.behaviour) {
      case Behaviour::transistor:
        if ((u.type->polarity > 0 && role(u.gate) == Role::ground) ||
            (u.type->polarity < 0 && role(u.gate) == Role::power)) {
          return "tied-off transistor";
        }
        break;
      case Behaviour::capacitor:
        if (role(u.a) != Role::signal && role(u.b) != Role::signal) return "decap";
        break;
      case Behaviour::diode:
        if (role(u.pins[0].net) == Role::ground || role(u.pins[1].net) == Role::power) return "antenna or clamp diode";
        break;
      default:
        break;
    }
    return nullptr;
  }

  /// Transistors that are used as capacitors: gate against source and drain.
  void find_capacitors() {
    const DeviceType* const capacitor = options_.types.find("cap");
    for (Raw& u : units_) {
      if (u.behaviour != Behaviour::transistor || u.a != u.b || u.gate == u.a || capacitor == nullptr) continue;
      u.type = capacitor;
      u.label = hash_text(capacitor->name);
      u.behaviour = Behaviour::capacitor;
      u.was_transistor = true;
      u.b = u.gate;
      u.gate = u.bulk = kNone;
      u.size = 0;
      out_.is_literal = false;
    }
  }

  /// Devices that no current can flow through: both ends are the same net, or behind one of them it only goes back.
  void drop_dead_devices() {
    find_capacitors();
    for (bool changed = true; changed;) {
      const std::vector<char> back = one_way();
      const auto open = [&](NetId n) { return back[n] && !port_[n] && role_[n] == Role::signal; };
      std::size_t kept = 0;
      for (std::size_t i = 0; i < units_.size(); ++i) {
        const auto [x, y] = ends_of(units_[i]);
        if (x != kNone && (x == y || open(x) || open(y))) {
          const bool transistor = units_[i].behaviour == Behaviour::transistor;
          removed(transistor ? "dummy transistor" : "dangling two-terminal device");
          continue;
        }
        if (kept != i) units_[kept] = std::move(units_[i]);
        ++kept;
      }
      changed = kept < units_.size();
      units_.resize(kept);
    }
  }

  // -- step 4: merge fingers ---------------------------------------------------------------------------------------

  /// Joins the inner nets of a stack that was laid out as several stacks side by side.
  ///
  /// A net is hidden when only transistor channels touch it. Two hidden nets are copies when the same gates lead from
  /// them to the same places, where "the same place" may again be a pair of copies. Found by starting with all hidden
  /// nets in one class and splitting the classes until they are consistent.
  void join_stack_copies() {
    struct Step {
      NetId from, to, gate;
      std::uint64_t label;
    };
    std::vector<Step> steps;
    std::vector<char> hidden(port_.size(), 0);
    for (const Raw& u : units_) {
      if (u.behaviour != Behaviour::transistor || u.a == u.b) continue;
      steps.push_back({u.a, u.b, u.gate, u.label});
      steps.push_back({u.b, u.a, u.gate, u.label});
      hidden[u.a] = hidden[u.b] = 1;
    }
    for (NetId n = 0; n < port_.size(); ++n) {
      if (port_[n] || role_[n] != Role::signal) hidden[n] = 0;
    }
    for (const Raw& u : units_) {
      if (u.behaviour != Behaviour::transistor || u.a == u.b) for_each_pin(u, [&](NetId n) { hidden[n] = 0; });
      if (u.gate != kNone) hidden[u.gate] = 0;
    }
    steps.erase(std::remove_if(steps.begin(), steps.end(), [&](const Step& s) { return !hidden[s.from]; }),
                steps.end());
    std::sort(steps.begin(), steps.end(), [](const Step& x, const Step& y) { return x.from < y.from; });

    std::vector<std::uint64_t> group(port_.size());
    for (NetId n = 0; n < port_.size(); ++n) group[n] = hidden[n] ? 0 : mix(n + 1);
    std::vector<std::pair<std::uint64_t, NetId>> next;
    std::vector<std::uint64_t> seen;
    for (std::size_t classes = 1;;) {
      next.clear();
      for (std::size_t i = 0; i < steps.size();) {
        const NetId n = steps[i].from;
        seen.clear();
        for (; i < steps.size() && steps[i].from == n; ++i) {
          seen.push_back(combine(combine(steps[i].label, steps[i].gate), group[steps[i].to]));
        }
        std::sort(seen.begin(), seen.end());
        seen.erase(std::unique(seen.begin(), seen.end()), seen.end());  // the number of fingers does not matter
        std::uint64_t h = group[n];
        for (const std::uint64_t s : seen) h = combine(h, s);
        next.emplace_back(h, n);
      }
      for (const auto& [h, n] : next) group[n] = h;
      std::sort(next.begin(), next.end());
      std::size_t now = 0;
      for (std::size_t i = 0; i < next.size(); ++i) now += i == 0 || next[i].first != next[i - 1].first;
      if (now <= classes) break;
      classes = now;
    }
    std::vector<NetId> rename(port_.size());
    for (NetId n = 0; n < port_.size(); ++n) rename[n] = n;
    for (std::size_t i = 1; i < next.size(); ++i) {
      if (next[i].first == next[i - 1].first) rename[next[i].second] = rename[next[i - 1].second];
    }
    std::size_t kept = 0;
    for (std::size_t i = 0; i < units_.size(); ++i) {
      Raw& u = units_[i];
      if (u.behaviour == Behaviour::transistor && u.a != u.b) {
        if (rename[u.a] != u.a || rename[u.b] != u.b) out_.is_literal = false;
        u.a = rename[u.a];
        u.b = rename[u.b];
        if (u.a == u.b) {  // from one copy to the other
          removed("dummy transistor");
          continue;
        }
      }
      if (kept != i) units_[kept] = std::move(u);
      ++kept;
    }
    units_.resize(kept);
  }

  /// Fingers in parallel, long channels made of units in series, and all series and parallel R and C.
  void merge_units() {
    struct Rules {
      Cleaned& out;
      const Keep keep;
      void turn(Raw&) {}
      bool can_join(const Raw& p, const Raw& q) const { return keep != Keep::as_written && p.gate == q.gate; }
      bool parallel(Raw& p, Raw&& q) {
        if (p.gate != q.gate) return false;
        // If all devices are kept, a long one stays apart from a short one, because it can be a stack whose gates are tied.
        const bool is_kept = keep == Keep::all_devices && p.behaviour == Behaviour::transistor;
        if (is_kept && p.extent.deep != q.extent.deep) return false;
        p.size = joined_size(p.behaviour, false, p.size, q.size);
        p.extent.add(q.extent, false);
        p.idle = p.idle && q.idle;
        join(p, q);
        return true;
      }
      void series(Raw& p, Raw&& q, NetId) {
        p.size = joined_size(p.behaviour, true, p.size, q.size);
        p.extent.add(q.extent, true);
        p.idle = p.idle || q.idle;
        join(p, q);
      }
      void join(const Raw& p, const Raw& q) {
        out.merged.join(p.device, q.device);
        out.is_literal = false;
      }
    };
    std::vector<char> fixed(port_.size(), 0);
    for (NetId n = 0; n < port_.size(); ++n) fixed[n] = port_[n] || role_[n] != Role::signal;
    std::vector<Branch<Raw>> branches;
    std::map<std::vector<std::uint64_t>, std::size_t> boxes;
    for (Raw& u : units_) {
      if (u.gate != kNone) fixed[u.gate] = 1;
      if (u.is_branch()) {
        branches.push_back({u.label, u.a, u.b, std::move(u)});
        continue;
      }
      std::vector<std::uint64_t> key{u.label};
      for (const Pin& p : u.pins) {
        fixed[p.net] = 1;
        key.push_back((static_cast<std::uint64_t>(p.label) << 32) | p.net);
      }
      std::sort(key.begin() + 1, key.end());
      const auto [it, first] = boxes.try_emplace(std::move(key), out_.units.size());
      if (first) {
        out_.units.push_back(std::move(u));
      } else {
        Unit& same = out_.units[it->second];
        same.size = same.size > 0 && u.size > 0 ? same.size + u.size : 0;
        same.extent.add(u.extent, false);
        same.idle = same.idle && u.idle;
        out_.merged.join(same.device, u.device);
        out_.is_literal = false;
      }
    }
    reduce(branches, fixed, Rules{out_, keep_});
    for (Branch<Raw>& e : branches) {
      e.body.a = e.a;
      e.body.b = e.b;
      out_.units.push_back(std::move(e.body));
    }
    if (keep_ == Keep::all_devices || keep_ == Keep::as_written) return;
    for (Unit& u : out_.units) u.extent = Extent();
  }

  /// Gives the nets that are still in use new numbers without gaps.
  void number_nets() {
    std::vector<NetId> number(port_.size(), kNone);
    const auto renumber = [&](NetId& n) {
      if (n == kNone) return;
      if (number[n] == kNone) {
        number[n] = static_cast<NetId>(out_.nets.size());
        out_.nets.push_back({n, role_[n], port_[n] != 0});
      }
      n = number[n];
    };
    for (Unit& u : out_.units) {
      renumber(u.a);
      renumber(u.b);
      renumber(u.gate);
      for (Pin& p : u.pins) renumber(p.net);
    }
  }

  const Circuit& circuit_;
  const Options& options_;
  const Keep keep_;
  Cleaned out_;
  // One entry per net of the circuit. Nets joined by wires use the entry of the one that survives, see find().
  std::vector<NetId> parent_;
  std::vector<char> port_;
  std::vector<Role> given_;  // as given in the circuit
  std::vector<Role> role_;   // as decided
  std::vector<Raw> units_;
  std::vector<std::pair<NetId, NetId>> wires_;
};

}  // namespace

Cleaned clean_up(const Circuit& circuit, const Options& options, Keep keep) {
  return Cleaner(circuit, options, keep).run();
}

DeviceCount count_devices(const Cleaned& circuit) {
  DeviceCount out;
  for (const Unit& u : circuit.units) {
    ++(u.behaviour == Behaviour::transistor ? out.transistors : u.is_branch() ? out.passives : out.others);
  }
  return out;
}

Cleaned mirrored(const Cleaned& circuit, const DeviceTypes& types) {
  Cleaned out = circuit;
  for (CleanNet& n : out.nets) {
    if (n.role != Role::signal) n.role = n.role == Role::power ? Role::ground : Role::power;
  }
  for (Unit& u : out.units) {
    if (u.behaviour == Behaviour::diode) std::swap(u.pins[0].label, u.pins[1].label);
    if (u.type == nullptr || u.type->mirror.empty()) continue;
    const DeviceType* const other = types.find(u.type->mirror);
    if (other == nullptr || other->behaviour != u.behaviour) continue;
    u.type = other;
    u.label = hash_text(other->name);
  }
  return out;
}

}  // namespace sgm

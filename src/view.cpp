#include "view.h"

#include <array>
#include <numeric>
#include <tuple>
#include <utility>

namespace sgm {

namespace {

/// Every circuit is aligned with itself.
Alignment identity(const View& v) {
  Alignment self{v.total, std::vector<std::uint32_t>(v.nets.size()), std::vector<std::uint32_t>(v.items.size())};
  std::iota(self.net.begin(), self.net.end(), 0u);
  std::iota(self.item.begin(), self.item.end(), 0u);
  return self;
}

/// Calls f(contact of e, contact of c) for the pins that are on the same net on both sides, if item i is item j.
template <class F>
void for_each_kept(const View& e, const View& c, const Alignment& map, std::size_t i, F&& f) {
  const View::Item &a = e.items[i], &b = c.items[map.item[i]];
  for (std::uint32_t x = a.contacts; x < a.contacts_end; ++x) {
    for (std::uint32_t y = b.contacts; y < b.contacts_end; ++y) {
      const View::Contact &p = e.contacts[x], &q = c.contacts[y];
      if (map.net[p.net] == q.net && e.slots[p.slot].label == c.slots[q.slot].label) f(p, q);
    }
  }
}

/// Joins numbers to groups.
class Joined {
 public:
  explicit Joined(std::size_t n) : up_(n) { std::iota(up_.begin(), up_.end(), 0u); }
  std::uint32_t find(std::uint32_t x) {
    while (up_[x] != x) x = up_[x] = up_[up_[x]];
    return x;
  }
  /// False if they were in one group already.
  bool join(std::uint32_t x, std::uint32_t y) {
    x = find(x);
    y = find(y);
    up_[x] = y;
    return x != y;
  }

 private:
  std::vector<std::uint32_t> up_;
};

}  // namespace

View make_view(const Cleaned& circuit, const Chains& chains, Stacks stacks) {
  View v;
  struct Draft {
    std::uint64_t label;
    std::uint32_t parts, parts_end;
    std::vector<Pin> pins;  // sorted by label, then net
  };
  std::vector<Draft> drafts;
  const auto add = [&](std::uint64_t label, std::uint32_t parts, std::uint32_t parts_end, std::vector<Pin> pins) {
    std::sort(pins.begin(), pins.end(),
              [](const Pin& x, const Pin& y) { return x.label != y.label ? x.label < y.label : x.net < y.net; });
    drafts.push_back({label, parts, parts_end, std::move(pins)});
  };
  const auto& parts = chains.parts.list;
  for (const Chain& c : chains.list) {
    const auto size = static_cast<std::uint32_t>(c.inner.size()) + 1;
    if (stacks == Stacks::whole || size == 1) {
      std::vector<Pin> pins{{c.a, kEnd}, {c.b, kEnd}};
      for (std::uint32_t i = 0; i < size; ++i) pins.push_back({parts[c.first + i].gate, kGate});
      add(c.label, c.first, c.first + size, std::move(pins));
      continue;
    }
    for (std::uint32_t i = 0; i < size; ++i) {
      const NetId a = i == 0 ? c.a : c.inner[i - 1], b = i + 1 == size ? c.b : c.inner[i];
      add(c.label, c.first + i, c.first + i + 1, {{a, kEnd}, {b, kEnd}, {parts[c.first + i].gate, kGate}});
    }
    v.series.push_back({{c.first}, {c.a}});  // in numbers of the circuit for now
    v.series.back().nets.insert(v.series.back().nets.end(), c.inner.begin(), c.inner.end());
    v.series.back().nets.push_back(c.b);
  }
  for (std::uint32_t i = chains.others; i < parts.size(); ++i) {
    const Unit& u = circuit.units[parts[i].unit];
    add(u.label, i, i + 1, u.is_branch() ? std::vector<Pin>{{u.a, kEnd}, {u.b, kEnd}} : u.pins);
  }
  std::stable_sort(drafts.begin(), drafts.end(), [](const Draft& x, const Draft& y) { return x.label < y.label; });

  // nets, kinds and slots get numbers without gaps
  std::vector<std::uint32_t> number(circuit.nets.size(), kNone);
  std::vector<std::pair<std::uint32_t, std::uint32_t>> slots;
  for (const Draft& d : drafts) {
    if (v.kinds.empty() || v.kinds.back() != d.label) v.kinds.push_back(d.label);
    for (const Pin& p : d.pins) {
      number[p.net] = 0;
      slots.emplace_back(static_cast<std::uint32_t>(v.kinds.size() - 1), p.label);
    }
  }
  for (NetId n = 0; n < number.size(); ++n) {
    if (number[n] == kNone) continue;
    number[n] = static_cast<std::uint32_t>(v.nets.size());
    v.nets.push_back(n);
    v.role.push_back(circuit.nets[n].role);
    v.port.push_back(circuit.nets[n].port);
  }
  std::sort(slots.begin(), slots.end());
  slots.erase(std::unique(slots.begin(), slots.end()), slots.end());
  for (const auto& [kind, label] : slots) v.slots.push_back({kind, label});

  const std::vector<std::uint32_t> gates = ordinary_gates(circuit);
  struct Shared {  // a contact of an ordinary gate
    std::uint32_t gate, net, contact;
  };
  std::vector<Shared> shared;
  v.pins_on.assign(v.nets.size(), 0);
  v.weight_on.assign(v.nets.size(), 0);
  v.count.assign(v.nets.size() * v.slots.size(), 0);
  v.weight.assign(v.nets.size() * v.slots.size(), 0);
  v.user_first.assign(v.nets.size() * v.slots.size() + 1, 0);
  for (const Draft& d : drafts) {
    if (v.items.empty() || v.kinds[v.items.back().kind] != d.label) {
      v.kind_first.push_back(static_cast<std::uint32_t>(v.items.size()));
    }
    const auto kind = static_cast<std::uint32_t>(v.kind_first.size() - 1);
    const std::uint32_t gate = gates[parts[d.parts].unit];
    View::Item item{kind, static_cast<std::uint32_t>(v.contacts.size()), 0, d.parts, d.parts_end,
                    static_cast<std::uint32_t>(d.pins.size()), gate,
                    (d.parts_end - d.parts - 1) * (gate == kNone ? 1.0 : 0.5)};
    auto slot = static_cast<std::uint32_t>(
        std::lower_bound(slots.begin(), slots.end(), std::make_pair(kind, std::uint32_t{0})) - slots.begin());
    for (std::size_t i = 0; i < d.pins.size(); ++i) {
      while (slots[slot].second != d.pins[i].label) ++slot;
      const std::uint32_t net = number[d.pins[i].net];
      if (i > 0 && d.pins[i].label == d.pins[i - 1].label && d.pins[i].net == d.pins[i - 1].net) {
        ++v.contacts.back().count;
      } else {
        if (gate != kNone) shared.push_back({gate, net, static_cast<std::uint32_t>(v.contacts.size())});
        v.contacts.push_back({slot, net, 1, 1});
        ++v.user_first[net * slots.size() + slot + 1];
      }
      ++v.count[net * slots.size() + slot];
      ++v.pins_on[net];
    }
    item.contacts_end = static_cast<std::uint32_t>(v.contacts.size());
    v.items.push_back(item);
    if (item.inside > 0) v.inside.push_back(item.inside);
  }
  v.kind_first.push_back(static_cast<std::uint32_t>(v.items.size()));
  std::partial_sum(v.user_first.begin(), v.user_first.end(), v.user_first.begin());
  v.users.resize(v.contacts.size());
  std::sort(shared.begin(), shared.end(), [](const Shared& x, const Shared& y) {
    return std::tie(x.gate, x.net, x.contact) < std::tie(y.gate, y.net, y.contact);
  });
  for (std::size_t i = 0; i < shared.size();) {  // k pins of one gate on a net make k - 1 connections, or half of that
    const std::size_t begin = i;
    std::uint32_t pins = 0;
    for (; i < shared.size() && shared[i].gate == shared[begin].gate && shared[i].net == shared[begin].net; ++i) {
      pins += v.contacts[shared[i].contact].count;
    }
    const bool signal = v.role[shared[begin].net] == Role::signal;
    const double weight = signal ? 0.5 + 0.5 / pins : 0.5;
    for (std::size_t k = begin; k < i; ++k) v.contacts[shared[k].contact].weight = weight;
  }
  std::vector<std::uint32_t> fill(v.user_first.begin(), v.user_first.end() - 1);
  for (std::uint32_t i = 0; i < v.items.size(); ++i) {
    for (std::uint32_t k = v.items[i].contacts; k < v.items[i].contacts_end; ++k) {
      const View::Contact& contact = v.contacts[k];
      const std::size_t at = contact.net * slots.size() + contact.slot;
      v.users[fill[at]++] = {i, contact.count, contact.weight};
      v.weight[at] += contact.count * contact.weight;
      v.weight_on[contact.net] += contact.count * contact.weight;
    }
  }

  std::vector<std::uint32_t> item_of(parts.size(), kNone);
  for (std::uint32_t i = 0; i < v.items.size(); ++i) item_of[v.items[i].parts] = i;
  for (View::Series& s : v.series) {
    const std::uint32_t first = s.items[0];
    s.items.clear();
    for (std::uint32_t k = 0; k + 1 < s.nets.size(); ++k) s.items.push_back(item_of[first + k]);
    for (std::uint32_t& n : s.nets) n = number[n];
  }

  std::vector<std::uint32_t> alike(v.nets.size());
  std::iota(alike.begin(), alike.end(), 0u);
  const auto compare = [&](std::uint32_t x, std::uint32_t y) {  // < 0, 0 or > 0
    if (v.role[x] != v.role[y]) return v.role[x] < v.role[y] ? -1 : 1;
    const auto a = v.weight.begin() + static_cast<std::ptrdiff_t>(x * v.slots.size()),
               b = v.weight.begin() + static_cast<std::ptrdiff_t>(y * v.slots.size());
    for (std::size_t s = 0; s < v.slots.size(); ++s) {
      const auto k = static_cast<std::ptrdiff_t>(s);
      if (a[k] != b[k]) return a[k] < b[k] ? -1 : 1;
    }
    return 0;
  };
  std::sort(alike.begin(), alike.end(), [&](std::uint32_t x, std::uint32_t y) { return compare(x, y) < 0; });
  for (const std::uint32_t n : alike) {
    if (v.profiles.empty() || compare(v.profiles.back().net, n) != 0) v.profiles.push_back({n, 0});
    ++v.profiles.back().count;
  }

  for (std::size_t n = 0; n < v.nets.size(); ++n) v.wiring.push_back(connections(v.role[n], v.role[n], v.weight_on[n]));
  v.total = std::accumulate(v.wiring.begin(), v.wiring.end(), 0.0) +
            std::accumulate(v.inside.begin(), v.inside.end(), 0.0);
  std::sort(v.wiring.begin(), v.wiring.end(), std::greater<>());
  std::sort(v.inside.begin(), v.inside.end(), std::greater<>());

  v.outside = count_kept(v, v, identity(v)).outside;
  return v;
}

void put_in_series(View& v, std::size_t number, const std::vector<std::uint32_t>& items) {
  View::Series& s = v.series[number];
  const std::vector<std::uint32_t> before = std::exchange(s.items, items);
  const auto ends = [&](std::uint32_t item) {  // both lie next to each other
    std::uint32_t k = v.items[item].contacts;
    while (v.slots[v.contacts[k].slot].label != kEnd) ++k;
    return v.contacts.begin() + k;
  };
  std::vector<std::array<View::Contact, 2>> places;
  std::vector<View::User*> users;  // who is at the nets of each place
  for (const std::uint32_t item : before) {
    const auto at = ends(item);
    places.push_back({at[0], at[1]});
    for (const View::Contact& contact : places.back()) {
      const std::size_t slot = contact.net * v.slots.size() + contact.slot;
      const auto first = v.users.begin() + v.user_first[slot], last = v.users.begin() + v.user_first[slot + 1];
      users.push_back(&*std::find_if(first, last, [&](const View::User& u) { return u.item == item; }));
    }
  }
  for (std::size_t p = 0; p < items.size(); ++p) {
    std::copy(places[p].begin(), places[p].end(), ends(items[p]));
    users[2 * p]->item = users[2 * p + 1]->item = items[p];
  }
}

Kept count_kept(const View& e, const View& c, const Alignment& map) {
  struct Weights {
    double all = 0, outside = 0, outside_e = 0, outside_c = 0;
    void add(double pins, double x, double y) {
      all += pins * std::min(x, y);
      outside += pins * (2 * std::min(x, y) - 1);  // inside an ordinary gate, half of the weight is always there
      outside_e += pins * (2 * x - 1);
      outside_c += pins * (2 * y - 1);
    }
  };
  std::vector<Weights> on(e.net_count());
  Weights stacks;
  for (std::size_t i = 0; i < map.item.size(); ++i) {
    if (map.item[i] == kNone) continue;
    const View::Item &a = e.items[i], &b = c.items[map.item[i]];
    const std::uint32_t depth_a = a.parts_end - a.parts - 1, depth_b = b.parts_end - b.parts - 1;
    if (depth_a > 0 && depth_b > 0) stacks.add(std::min(depth_a, depth_b), a.inside / depth_a, b.inside / depth_b);
    for_each_kept(e, c, map, i, [&](const View::Contact& p, const View::Contact& q) {
      on[p.net].add(std::min(p.count, q.count), p.weight, q.weight);
    });
  }
  Kept out{stacks.all, stacks.outside, stacks.outside_e, stacks.outside_c};
  for (std::size_t p = 0; p < on.size(); ++p) {
    if (map.net[p] == kNone) continue;
    const Role x = e.role[p], y = c.role[map.net[p]];
    out.all += connections(x, y, on[p].all);
    out.outside += connections(x, y, on[p].outside);
    out.outside_e += connections(x, y, on[p].outside_e);
    out.outside_c += connections(x, y, on[p].outside_c);
  }
  return out;
}

namespace {

/// Signal nets in groups. Loops are counted between groups of nets and devices.
struct Wires {
  std::vector<std::uint32_t> group;  ///< of each net, named after one of its nets
  std::vector<char> is_wire;         ///< items that only connect the nets of a group with each other
  std::vector<std::size_t> loops;    ///< [group] within the group
};

/// Each net on its own, or with inverters as wires: they change the sign and the delay of a signal, but not what is
/// connected with what.
Wires find_wires(const View& v, bool inverters) {
  Wires out{std::vector<std::uint32_t>(v.net_count()), std::vector<char>(v.items.size(), 0),
            std::vector<std::size_t>(v.net_count(), 0)};
  Joined nets(v.net_count());
  std::vector<std::pair<std::uint32_t, std::uint32_t>> in_gate;  // gate, item
  for (std::uint32_t i = 0; inverters && i < v.items.size(); ++i) {
    if (v.items[i].gate != kNone) in_gate.emplace_back(v.items[i].gate, i);
  }
  std::sort(in_gate.begin(), in_gate.end());
  std::vector<std::uint32_t> closing;  // nets of the inverters that close a loop
  for (std::size_t k = 0; k < in_gate.size();) {
    const std::size_t begin = k;
    while (k < in_gate.size() && in_gate[k].first == in_gate[begin].first) ++k;
    if (k - begin != 2) continue;
    std::vector<std::uint32_t> inputs, outputs;
    for (std::size_t n = begin; n < k; ++n) {
      const View::Item& item = v.items[in_gate[n].second];
      for (std::uint32_t x = item.contacts; x < item.contacts_end; ++x) {
        const std::uint32_t net = v.contacts[x].net;
        if (v.role[net] == Role::signal) (v.slots[v.contacts[x].slot].label == kGate ? inputs : outputs).push_back(net);
      }
    }
    if (inputs.size() != 2 || outputs.size() != 2 || inputs[0] != inputs[1] || outputs[0] != outputs[1]) continue;
    out.is_wire[in_gate[begin].second] = out.is_wire[in_gate[begin + 1].second] = 1;
    if (!nets.join(inputs[0], outputs[0])) closing.push_back(inputs[0]);
  }
  for (std::uint32_t n = 0; n < v.net_count(); ++n) out.group[n] = nets.find(n);
  for (const std::uint32_t n : closing) ++out.loops[out.group[n]];
  return out;
}

/// Which group of nets corresponds to which, by the number of nets that do. One to one.
std::vector<std::uint32_t> map_groups(const View& e, const View& c, const Alignment& map, const Wires& in_e,
                                      const Wires& in_c) {
  std::vector<std::pair<std::uint32_t, std::uint32_t>> pairs;
  for (std::size_t p = 0; p < map.net.size(); ++p) {
    if (map.net[p] == kNone || e.role[p] != Role::signal || c.role[map.net[p]] != Role::signal) continue;
    pairs.emplace_back(in_e.group[p], in_c.group[map.net[p]]);
  }
  std::sort(pairs.begin(), pairs.end());
  std::vector<std::tuple<std::size_t, std::uint32_t, std::uint32_t>> votes;
  for (std::size_t k = 0; k < pairs.size();) {
    const std::size_t begin = k;
    while (k < pairs.size() && pairs[k] == pairs[begin]) ++k;
    votes.emplace_back(k - begin, pairs[begin].first, pairs[begin].second);
  }
  std::stable_sort(votes.begin(), votes.end(), [](const auto& x, const auto& y) { return std::get<0>(x) > std::get<0>(y); });
  std::vector<std::uint32_t> out(e.net_count(), kNone);
  std::vector<char> taken(c.net_count(), 0);
  for (const auto& [n, p, q] : votes) {
    if (out[p] != kNone || taken[q]) continue;
    out[p] = q;
    taken[q] = 1;
  }
  return out;
}

std::size_t count_loops(const View& e, const View& c, const Alignment& map, bool inverters) {
  const Wires in_e = find_wires(e, inverters), in_c = find_wires(c, inverters);
  const std::vector<std::uint32_t> partner = map_groups(e, c, map, in_e, in_c);
  struct Touch {  // of a device and a group of nets
    std::uint32_t item, group, net_e, net_c, pins;
    bool end;   // with a source, a drain or the like
    bool gate;  // the item is in an ordinary gate, on at least one side
  };
  std::vector<Touch> touches;
  for (std::uint32_t i = 0; i < map.item.size(); ++i) {
    if (map.item[i] == kNone || in_e.is_wire[i] || in_c.is_wire[map.item[i]]) continue;
    const View::Item &a = e.items[i], &b = c.items[map.item[i]];
    const bool gate = a.gate != kNone || b.gate != kNone;
    for (std::uint32_t x = a.contacts; x < a.contacts_end; ++x) {
      for (std::uint32_t y = b.contacts; y < b.contacts_end; ++y) {
        const View::Contact &p = e.contacts[x], &q = c.contacts[y];
        const std::uint32_t group = in_e.group[p.net], label = e.slots[p.slot].label;
        if (partner[group] != in_c.group[q.net] || label != c.slots[q.slot].label) continue;  // supplies have no partner
        touches.push_back({i, group, p.net, q.net, std::min(p.count, q.count), label == kEnd, gate});
      }
    }
  }

  // Which items are one device? Those that lie in parallel, and those of a gate that have a net in common on both sides.
  Joined devices(e.items.size());
  struct Reason {
    std::uint64_t key;
    std::uint32_t net, item;
    bool operator<(const Reason& other) const {
      return std::tie(net, key, item) < std::tie(other.net, other.key, other.item);
    }
  };
  std::vector<Reason> reasons;
  const auto join = [&] {
    std::sort(reasons.begin(), reasons.end());
    for (std::size_t k = 1; k < reasons.size(); ++k) {
      const Reason &x = reasons[k - 1], &y = reasons[k];
      if (x.net == y.net && x.key == y.key) devices.join(x.item, y.item);
    }
    reasons.clear();
  };
  for (const bool ours : {true, false}) {
    for (const Touch& t : touches) {
      const std::uint32_t gate = ours ? e.items[t.item].gate : c.items[map.item[t.item]].gate;
      if (gate != kNone) reasons.push_back({gate, t.group, t.item});
    }
    join();
  }
  for (std::size_t k = 1; k < touches.size(); ++k) {  // the touches of an item are next to each other
    const Touch &x = touches[k - 1], &y = touches[k];
    if (x.item != y.item || !x.end || !y.end || x.group == y.group) continue;
    reasons.push_back({std::min(x.group, y.group), std::max(x.group, y.group), x.item});
  }
  join();

  for (Touch& t : touches) t.item = devices.find(t.item);
  std::sort(touches.begin(), touches.end(),
            [](const Touch& x, const Touch& y) { return std::tie(x.item, x.group) < std::tie(y.item, y.group); });
  Joined all(e.items.size() + e.net_count());
  std::size_t loops = 0;
  std::vector<std::uint32_t> nets_e, nets_c;
  const auto count = [](std::vector<std::uint32_t>& nets) {
    std::sort(nets.begin(), nets.end());
    return static_cast<std::size_t>(std::unique(nets.begin(), nets.end()) - nets.begin());
  };
  for (std::size_t k = 0; k < touches.size();) {
    const Touch& first = touches[k];
    std::size_t connections = 0;
    nets_e.clear();
    nets_c.clear();
    for (; k < touches.size() && touches[k].item == first.item && touches[k].group == first.group; ++k) {
      if (!touches[k].gate && !touches[k].end) {
        connections += touches[k].pins;
        continue;
      }
      nets_e.push_back(touches[k].net_e);
      nets_c.push_back(touches[k].net_c);
    }
    connections += std::min(count(nets_e), count(nets_c));
    loops += connections;
    if (all.join(first.item, static_cast<std::uint32_t>(e.items.size()) + first.group)) --loops;
  }
  for (std::uint32_t g = 0; g < partner.size(); ++g) {
    if (partner[g] != kNone) loops += std::min(in_e.loops[g], in_c.loops[partner[g]]);
  }
  return loops;
}

}  // namespace

std::size_t count_loops(const View& e, const View& c, const Alignment& map) {
  return std::max(count_loops(e, c, map, false), count_loops(e, c, map, true));
}

std::size_t count_loops(const View& v) { return count_loops(v, v, identity(v)); }

Translation translate(const View& from, const View& to) {
  Translation t;
  t.kind.assign(from.kinds.size(), kNone);
  t.slot.assign(from.slots.size(), kNone);
  for (std::size_t i = 0, j = 0; i < from.kinds.size() && j < to.kinds.size();) {
    if (from.kinds[i] == to.kinds[j]) {
      t.kind[i++] = static_cast<std::uint32_t>(j++);
    } else {
      ++(from.kinds[i] < to.kinds[j] ? i : j);
    }
  }
  for (std::size_t s = 0; s < from.slots.size(); ++s) {
    for (std::size_t k = 0; k < to.slots.size(); ++k) {
      if (t.kind[from.slots[s].kind] == to.slots[k].kind && from.slots[s].label == to.slots[k].label) {
        t.slot[s] = static_cast<std::uint32_t>(k);
      }
    }
  }
  return t;
}

namespace {

double overlap(const std::vector<double>& a, const std::vector<double>& b) {
  double sum = 0;
  for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) sum += std::min(a[i], b[i]);
  return sum;
}

/// Bounds for pairs of nets.
class NetBound {
 public:
  NetBound(const View& e, const View& c) : e_(e), c_(c) {
    const Translation t = translate(e, c);
    for (std::size_t s = 0; s < t.slot.size(); ++s) {
      if (t.slot[s] != kNone) slots_.emplace_back(s, t.slot[s]);
    }
  }
  /// No alignment can keep more connections than this on net p of e and net q of c.
  double operator()(std::size_t p, std::size_t q) const {
    const double *const a = e_.weight.data() + p * e_.slots.size(), *const b = c_.weight.data() + q * c_.slots.size();
    double common = 0;
    for (const auto& [s, k] : slots_) common += std::min(a[s], b[k]);
    return connections(e_.role[p], c_.role[q], common);
  }

 private:
  const View &e_, &c_;
  std::vector<std::pair<std::size_t, std::size_t>> slots_;  // that exist on both sides
};

}  // namespace

double quick_bound(const View& e, const View& c) { return overlap(e.wiring, c.wiring) + overlap(e.inside, c.inside); }

std::vector<double> bound_per_net(const View& e, const View& c) {
  const NetBound bound(e, c);
  std::vector<double> out;
  out.reserve(e.net_count() * c.net_count());
  for (std::size_t p = 0; p < e.net_count(); ++p) {
    for (std::size_t q = 0; q < c.net_count(); ++q) out.push_back(bound(p, q));
  }
  return out;
}

double close_bound(const View& e, const View& c) {
  // Every net has one partner at most, on either side.
  const NetBound bound(e, c);
  std::vector<double> best(c.profiles.size(), 0);
  double rows = 0, columns = 0;
  for (const View::Profile& p : e.profiles) {
    double row = 0;
    for (std::size_t k = 0; k < c.profiles.size(); ++k) {
      const double kept = bound(p.net, c.profiles[k].net);
      row = std::max(row, kept);
      best[k] = std::max(best[k], kept);
    }
    rows += p.count * row;
  }
  for (std::size_t k = 0; k < c.profiles.size(); ++k) columns += c.profiles[k].count * best[k];
  return std::min(rows, columns) + overlap(e.inside, c.inside);
}

}  // namespace sgm

#include "view.h"

#include <functional>
#include <numeric>

namespace sgm {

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
    if (stacks == Stacks::whole) {
      std::vector<Pin> pins{{c.a, kEnd}, {c.b, kEnd}};
      for (std::uint32_t i = 0; i < size; ++i) pins.push_back({parts[c.first + i].gate, kGate});
      add(c.label, c.first, c.first + size, std::move(pins));
      continue;
    }
    for (std::uint32_t i = 0; i < size; ++i) {
      const NetId a = i == 0 ? c.a : c.inner[i - 1], b = i + 1 == size ? c.b : c.inner[i];
      add(c.label, c.first + i, c.first + i + 1, {{a, kEnd}, {b, kEnd}, {parts[c.first + i].gate, kGate}});
    }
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

  v.pins_on.assign(v.nets.size(), 0);
  v.count.assign(v.nets.size() * v.slots.size(), 0);
  v.user_first.assign(v.nets.size() * v.slots.size() + 1, 0);
  for (const Draft& d : drafts) {
    if (v.items.empty() || v.kinds[v.items.back().kind] != d.label) {
      v.kind_first.push_back(static_cast<std::uint32_t>(v.items.size()));
    }
    const auto kind = static_cast<std::uint32_t>(v.kind_first.size() - 1);
    View::Item item{kind, static_cast<std::uint32_t>(v.contacts.size()), 0, d.parts, d.parts_end,
                    static_cast<std::uint32_t>(d.pins.size())};
    auto slot = static_cast<std::uint32_t>(
        std::lower_bound(slots.begin(), slots.end(), std::make_pair(kind, std::uint32_t{0})) - slots.begin());
    for (std::size_t i = 0; i < d.pins.size(); ++i) {
      while (slots[slot].second != d.pins[i].label) ++slot;
      const std::uint32_t net = number[d.pins[i].net];
      if (i > 0 && d.pins[i].label == d.pins[i - 1].label && d.pins[i].net == d.pins[i - 1].net) {
        ++v.contacts.back().count;
      } else {
        v.contacts.push_back({slot, net, 1});
        ++v.user_first[net * slots.size() + slot + 1];
      }
      ++v.count[net * slots.size() + slot];
      ++v.pins_on[net];
    }
    item.contacts_end = static_cast<std::uint32_t>(v.contacts.size());
    v.items.push_back(item);
    if (item.inside() > 0) v.inside.push_back(item.inside());
  }
  v.kind_first.push_back(static_cast<std::uint32_t>(v.items.size()));
  std::partial_sum(v.user_first.begin(), v.user_first.end(), v.user_first.begin());
  v.users.resize(v.contacts.size());
  std::vector<std::uint32_t> fill(v.user_first.begin(), v.user_first.end() - 1);
  for (std::uint32_t i = 0; i < v.items.size(); ++i) {
    for (std::uint32_t k = v.items[i].contacts; k < v.items[i].contacts_end; ++k) {
      v.users[fill[v.contacts[k].net * slots.size() + v.contacts[k].slot]++] = {i, v.contacts[k].count};
    }
  }

  for (std::size_t n = 0; n < v.nets.size(); ++n) v.wiring.push_back(connections(v.role[n], v.role[n], v.pins_on[n]));
  v.total = std::accumulate(v.wiring.begin(), v.wiring.end(), 0.0) +
            std::accumulate(v.inside.begin(), v.inside.end(), 0.0);
  std::sort(v.wiring.begin(), v.wiring.end(), std::greater<>());
  std::sort(v.inside.begin(), v.inside.end(), std::greater<>());
  return v;
}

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

}  // namespace

double quick_bound(const View& e, const View& c) { return overlap(e.wiring, c.wiring) + overlap(e.inside, c.inside); }

double close_bound(const View& e, const View& c) {
  const Translation t = translate(e, c);
  const std::size_t se = e.slots.size(), sc = c.slots.size();
  std::vector<std::uint32_t> pins(c.net_count() * se, 0);  // like c.count, in the slots of e
  for (std::size_t s = 0; s < se; ++s) {
    if (t.slot[s] == kNone) continue;
    for (std::size_t q = 0; q < c.net_count(); ++q) pins[q * se + s] = c.count[q * sc + t.slot[s]];
  }
  std::vector<double> best(c.net_count(), 0);
  double rows = 0;
  for (std::size_t p = 0; p < e.net_count(); ++p) {
    double row = 0;
    for (std::size_t q = 0; q < c.net_count(); ++q) {
      std::uint32_t common = 0;
      for (std::size_t s = 0; s < se; ++s) common += std::min(e.count[p * se + s], pins[q * se + s]);
      const double kept = connections(e.role[p], c.role[q], common);
      row = std::max(row, kept);
      best[q] = std::max(best[q], kept);
    }
    rows += row;
  }
  return std::min(rows, std::accumulate(best.begin(), best.end(), 0.0)) + overlap(e.inside, c.inside);
}

}  // namespace sgm

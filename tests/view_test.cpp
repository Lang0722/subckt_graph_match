// What a circuit is judged by: its ordinary gates, which prove little, and its closed loops, which prove much.
#include "view.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "check.h"
#include "circuits.h"
#include "compare.h"
#include "gates.h"

using check::Random;
using namespace sgm;

namespace {

/// The circuits of these tests are drawn without wells.
CircuitBuilder with_supplies() {
  CircuitBuilder c("c");
  c.port("vdd", Role::power).port("vss", Role::ground);
  return c;
}

void inverter(CircuitBuilder& c, const std::string& in, const std::string& out) {
  c.device("nmos", "mn_" + out, {out, in, "vss"}).device("pmos", "mp_" + out, {out, in, "vdd"});
}

/// The names of the devices in ordinary gates, gate by gate, in alphabetical order.
std::string gates_of(const Circuit& circuit) {
  const Options options;
  const Cleaned cleaned = clean_up(circuit, options);
  std::map<std::uint32_t, std::set<std::string>> gates;
  const std::vector<std::uint32_t> gate = ordinary_gates(cleaned);
  for (std::size_t i = 0; i < gate.size(); ++i) {
    if (gate[i] == kNone) continue;
    cleaned.merged.for_each(cleaned.units[i].device, [&](std::uint32_t d) { gates[gate[i]].insert(circuit.devices[d].name); });
  }
  std::set<std::string> lines;
  for (const auto& [number, names] : gates) {
    std::string line;
    for (const std::string& name : names) line += (line.empty() ? "" : " ") + name;
    lines.insert(line);
  }
  std::string out;
  for (const std::string& line : lines) out += (out.empty() ? "" : ", ") + line;
  return out;
}

struct Seen {
  explicit Seen(const Circuit& c, const Options& options = {}) : all(prepare(clean_up(c, options))) {}
  const View& view() const { return all.views[0]; }
  std::size_t loops() const { return count_loops(view()); }
  Prepared all;
};

Alignment reversed(const Alignment& map, const View& target) {
  Alignment out{map.kept, std::vector<std::uint32_t>(target.net_count(), kNone),
                std::vector<std::uint32_t>(target.items.size(), kNone)};
  for (std::uint32_t n = 0; n < map.net.size(); ++n) {
    if (map.net[n] != kNone) out.net[map.net[n]] = n;
  }
  for (std::uint32_t i = 0; i < map.item.size(); ++i) {
    if (map.item[i] != kNone) out.item[map.item[i]] = i;
  }
  return out;
}

Circuit cell(const std::string& name) {
  for (const Circuit& c : check::library("examples")) {
    if (c.name == name) return c;
  }
  CHECK(false, "no example " + name);
  return {};
}

}  // namespace

// -- ordinary gates ---------------------------------------------------------------------------------------------------

TEST("gates: what is an ordinary CMOS gate") {
  CircuitBuilder c = with_supplies();
  inverter(c, "a", "z");
  CHECK_EQUAL(gates_of(c.build()), "mn_z mp_z", "inverter");

  c = with_supplies();
  c.device("nmos", "n1", {"z", "a", "x"}).device("nmos", "n2", {"x", "b", "vss"});
  c.device("pmos", "p1", {"z", "a", "vdd"}).device("pmos", "p2", {"z", "b", "vdd"});
  CHECK_EQUAL(gates_of(c.build()), "n1 n2 p1 p2", "NAND");

  c = with_supplies();
  c.device("nmos", "n1", {"z", "a", "vss"}).device("nmos", "n2", {"z", "b", "vss"});
  c.device("pmos", "p1", {"z", "a", "x"}).device("pmos", "p2", {"x", "b", "vdd"});
  CHECK_EQUAL(gates_of(c.build()), "n1 n2 p1 p2", "NOR");

  c = with_supplies();  // z = not (a b or c), with its three nets inside
  c.device("nmos", "n1", {"z", "a", "x"}).device("nmos", "n2", {"x", "b", "vss"}).device("nmos", "n3", {"z", "c", "vss"});
  c.device("pmos", "p1", {"y", "a", "vdd"}).device("pmos", "p2", {"y", "b", "vdd"}).device("pmos", "p3", {"z", "c", "y"});
  CHECK_EQUAL(gates_of(c.build()), "n1 n2 n3 p1 p2 p3", "AOI");

  c = with_supplies();  // fingers, and a channel made of two units in series
  c.device("nmos", "n1", {"z", "a", "vss"}, 1).device("nmos", "n2", {"vss", "a", "z"}, 1);
  c.device("pmos", "p1", {"z", "a", "x"}, 1).device("pmos", "p2", {"x", "a", "vdd"}, 1);
  CHECK_EQUAL(gates_of(c.build()), "n1 n2 p1 p2", "inverter of units");

  c = with_supplies();  // what else is connected with the output does not matter
  inverter(c, "a", "z");
  c.device("nmos", "pass", {"z", "en", "q"}).device("pmos", "pass_p", {"z", "enb", "q"});
  c.device("cap", "load", {"z", "vss"});
  CHECK_EQUAL(gates_of(c.build()), "mn_z mp_z", "inverter with a transmission gate");

  c = with_supplies();  // memory cell
  inverter(c, "q", "qb");
  inverter(c, "qb", "q");
  c.device("nmos", "access1", {"bl", "wl", "q"}).device("nmos", "access2", {"blb", "wl", "qb"});
  CHECK_EQUAL(gates_of(c.build()), "mn_q mp_q, mn_qb mp_qb", "memory cell");

  CHECK_EQUAL(gates_of(cell("ls_dcvs")), "mi1n mi1p, mo1 mo2", "level shifter: only its input and its output");
}

TEST("gates: what is none") {
  CircuitBuilder c = with_supplies();  // the clock goes to one side, its complement to the other
  c.device("nmos", "n1", {"z", "a", "x"}).device("nmos", "n2", {"x", "en", "vss"});
  c.device("pmos", "p1", {"z", "a", "y"}).device("pmos", "p2", {"y", "enb", "vdd"});
  CHECK_EQUAL(gates_of(c.build()), "", "tristate inverter");

  c = with_supplies();
  c.device("nmos", "n1", {"z", "a", "x"}).device("nmos", "n2", {"x", "b", "vss"}).device("cap", "c1", {"x", "vss"}, 5);
  c.device("pmos", "p1", {"z", "a", "vdd"}).device("pmos", "p2", {"z", "b", "vdd"});
  CHECK_EQUAL(gates_of(c.build()), "", "NAND with a capacitor inside");

  for (const char* what : {"port", "gate", "box"}) {  // something else touches the net inside
    c = with_supplies();
    c.device("nmos", "n1", {"z", "a", "x"}).device("nmos", "n2", {"x", "b", "vss"});
    c.device("pmos", "p1", {"z", "a", "vdd"}).device("pmos", "p2", {"z", "b", "vdd"});
    if (*what == 'p') c.port("x");
    if (*what == 'g') c.port("i").port("j").device("nmos", "other", {"i", "x", "j"});
    if (*what == 'b') c.device("sensor", "other", {"x"});
    CHECK_EQUAL(gates_of(c.build()), "", std::string("NAND with a ") + what + " inside");
  }

  c = with_supplies();
  c.device("nmos", "n1", {"z", "a", "vss"}).device("pmos", "p1", {"z", "vss", "vdd"});
  CHECK_EQUAL(gates_of(c.build()), "", "NMOS with a load");

  c = with_supplies();
  c.device("nmos", "n1", {"z", "a", "vss"}).device("nmos", "n2", {"z", "b", "vss"}).device("pmos", "p1", {"z", "clk", "vdd"});
  CHECK_EQUAL(gates_of(c.build()), "", "dynamic NOR");

  c = with_supplies();
  inverter(c, "z", "z");
  c.port("z");
  CHECK_EQUAL(gates_of(c.build()), "", "inverter on its own input");

  c = with_supplies();  // source follower: the wrong way round
  c.device("nmos", "n1", {"z", "a", "vdd"}).device("pmos", "p1", {"z", "a", "vss"});
  CHECK_EQUAL(gates_of(c.build()), "", "push-pull follower");

  for (const char* name : {"schmitt", "ota_5t", "strongarm_sa", "swd_3t"}) {
    const std::string in_gates = gates_of(cell(name));
    CHECK(in_gates.empty(), std::string(name) + ": " + in_gates);
  }
}

// -- transistors in series --------------------------------------------------------------------------------------------

TEST("series: another order moves the ends of the transistors, and nothing else") {
  Random random(24);
  int series = 0;
  for (const char* file : {"examples", "variants", "others", "top"}) {
    for (const Circuit& c : check::library(file)) {
      const Prepared p = prepare(clean_up(c, {}));
      View v = p.views[1];
      for (std::size_t s = 0; s < v.series.size(); ++s) {
        ++series;
        std::vector<std::uint32_t> order = v.series[s].items;
        random.shuffle(order);
        put_in_series(v, s, order);
        CHECK(v.series[s].items == order, c.name);
        CHECK(v.series[s].nets == p.views[1].series[s].nets, c.name);
      }
      // Who is on which net? That is written down twice.
      using Pin = std::tuple<std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, double>;  // net, slot, item ...
      std::vector<Pin> by_item, by_net;
      for (std::uint32_t i = 0; i < v.items.size(); ++i) {
        const View::Item &now = v.items[i], &before = p.views[1].items[i];
        std::vector<std::uint32_t> ends;
        for (std::uint32_t k = now.contacts; k < now.contacts_end; ++k) {
          const View::Contact &x = v.contacts[k], &y = p.views[1].contacts[before.contacts + k - now.contacts];
          by_item.emplace_back(x.net, x.slot, i, x.count, x.weight);
          CHECK(k == now.contacts || v.contacts[k - 1].slot <= x.slot, c.name);
          if (v.slots[x.slot].label == kEnd) {
            ends.push_back(x.net);
          } else {
            CHECK(x.net == y.net && x.slot == y.slot && x.count == y.count, c.name);
          }
        }
        for (const View::Series& s : v.series) {
          const auto at = std::find(s.items.begin(), s.items.end(), i);
          if (at == s.items.end()) continue;
          const auto place = static_cast<std::size_t>(at - s.items.begin());
          std::vector<std::uint32_t> want{s.nets[place], s.nets[place + 1]};
          std::sort(want.begin(), want.end());
          std::sort(ends.begin(), ends.end());
          CHECK(ends == want, c.name);
        }
      }
      for (std::uint32_t n = 0; n < v.net_count(); ++n) {
        for (std::uint32_t slot = 0; slot < v.slots.size(); ++slot) {
          for (const View::User* u = v.users_begin(n, slot); u != v.users_end(n, slot); ++u) {
            by_net.emplace_back(n, slot, u->item, u->count, u->weight);
          }
        }
      }
      std::sort(by_item.begin(), by_item.end());
      std::sort(by_net.begin(), by_net.end());
      CHECK(by_item == by_net, c.name);
    }
  }
  CHECK(series > 300, std::to_string(series));
}

// -- closed loops -----------------------------------------------------------------------------------------------------

TEST("loops: of circuits that everybody knows") {
  const std::map<std::string, std::size_t> known{
      {"sram_6t", 2},  // the two inverters, and the word line that both access transistors share
      {"ota_5t", 3},   // the pair, its mirror, and the bias
      {"swd_3t", 1},  {"ls_dcvs", 2},   {"clk_nonoverlap", 2}, {"pll_cp", 3}, {"duty_corrector", 6},
      {"dff_tg", 11}, {"mux4_tree", 10}};
  for (const auto& [name, loops] : known) CHECK_EQUAL(Seen(cell(name)).loops(), loops, name);

  for (const int length : {1, 2, 5, 8}) {
    CircuitBuilder chain = with_supplies(), ring = with_supplies();
    for (int k = 0; k < length; ++k) {
      inverter(chain, "n" + std::to_string(k), "n" + std::to_string(k + 1));
      inverter(ring, "n" + std::to_string(k), "n" + std::to_string((k + 1) % length));
    }
    CHECK_EQUAL(Seen(chain.build()).loops(), 0u, "chain of " + std::to_string(length));
    if (length > 1) CHECK_EQUAL(Seen(ring.build()).loops(), 1u, "ring of " + std::to_string(length));
  }
}

TEST("loops: as many as a cut-up of the graph says") {
  // Boxes on signal nets: a graph of nets and boxes with E edges, V nodes and C parts has E - V + C loops.
  Random random(21);
  Options options;
  options.keep_dummies = true;
  int with_loops = 0;
  for (int test = 0; test < 2000; ++test) {
    const std::size_t nets = random.between(2, 12), boxes = random.between(1, 12);
    CircuitBuilder c = with_supplies();
    std::vector<std::size_t> group(nets + boxes);
    for (std::size_t k = 0; k < group.size(); ++k) group[k] = k;
    const std::function<std::size_t(std::size_t)> find = [&](std::size_t x) { return group[x] == x ? x : find(group[x]); };
    std::size_t loops = 0;
    for (std::size_t b = 0; b < boxes; ++b) {
      std::vector<std::string> pins;
      for (std::size_t k = random.between(1, 4); k > 0; --k) {
        if (random.chance(0.15)) {
          pins.push_back("vdd");  // everything is connected with a supply, so that proves nothing
          continue;
        }
        const std::size_t n = random.below(nets), x = find(n), y = find(nets + b);
        pins.push_back("n" + std::to_string(n));
        loops += x == y;
        group[x] = y;
      }
      c.device("box" + std::to_string(b), "x" + std::to_string(b), pins);
    }
    const Seen seen(check::shuffled(c.build(), random), options);
    with_loops += loops > 0;
    CHECK_EQUAL(seen.loops(), loops, "test " + std::to_string(test));
  }
  CHECK(with_loops > 500, std::to_string(with_loops));
}

TEST("loops: the same however a circuit is drawn, and never more in common than either has") {
  Random random(22);
  std::vector<Circuit> circuits;
  for (const char* file : {"examples", "variants", "others"}) {
    for (Circuit& c : check::library(file)) circuits.push_back(std::move(c));
  }
  std::vector<Seen> seen;
  for (const Circuit& c : circuits) {
    seen.emplace_back(c);
    CHECK_EQUAL(Seen(check::disguised(c, random)).loops(), seen.back().loops(), c.name);
  }
  std::size_t most = 0;
  for (int test = 0; test < 3000; ++test) {
    const std::size_t i = random.below(circuits.size()), j = random.below(circuits.size());
    const bool other = random.chance(0.5);
    const Seen changed(other ? circuits[j] : check::changed(circuits[i], random, static_cast<int>(random.between(1, 8))));
    Aligner aligner(seen[i].view(), changed.view());
    aligner.search(2, 2);
    const std::size_t common = count_loops(seen[i].view(), changed.view(), aligner.best());
    const std::string about = circuits[i].name + " and " + (other ? circuits[j].name : "a changed copy");
    CHECK(common <= std::min(seen[i].loops(), changed.loops()), about);
    CHECK_EQUAL(count_loops(changed.view(), seen[i].view(), reversed(aligner.best(), changed.view())), common, about);
    if (other && i != j) most = std::max(most, common);
  }
  CHECK(most > 3, std::to_string(most));
}

TEST("loops: what is in common, with devices missing and with longer chains of inverters") {
  Random random(23);
  const auto common = [](const Circuit& a, const Circuit& b) {
    const Seen x(a), y(b);
    Aligner aligner(x.view(), y.view());
    aligner.search(20, 50);
    return count_loops(x.view(), y.view(), aligner.best());
  };
  const auto ring = [](int length) {
    CircuitBuilder c = with_supplies();
    for (int k = 0; k < length; ++k) inverter(c, "n" + std::to_string(k), "n" + std::to_string((k + 1) % length));
    return c.build();
  };
  CHECK_EQUAL(common(ring(5), ring(5)), 1u);
  CHECK_EQUAL(common(ring(3), ring(9)), 1u);

  // An inverter more between two nets does not hide any loop, even if inverters count as wires.
  for (const Circuit& c : check::library("examples")) {
    const std::size_t loops = Seen(c).loops();
    std::vector<std::string> signals;
    for (const Net& n : c.nets) {
      if (!check::is_supply(n)) signals.push_back(n.name);
    }
    Circuit more = c;
    const auto net = [&] {
      const std::string name = random.pick(signals);
      const auto same = [&](const Net& n) { return n.name == name; };
      return static_cast<std::uint32_t>(std::find_if(more.nets.begin(), more.nets.end(), same) - more.nets.begin());
    };
    const std::uint32_t in = net(), out = net();
    const auto rail = [&](Role role) {
      more.nets.push_back({role == Role::power ? "vdd_more" : "vss_more", role, true});
      return static_cast<std::uint32_t>(more.nets.size() - 1);
    };
    more.devices.push_back({"more_n", "nmos", {out, in, rail(Role::ground)}});
    more.devices.push_back({"more_p", "pmos", {out, in, rail(Role::power)}});
    const Seen x(c), y(check::shuffled(more, random));
    Aligner aligner(x.view(), y.view());
    aligner.search(20, 50);
    if (aligner.best().kept < x.view().total - 1e-9) continue;
    CHECK_EQUAL(count_loops(x.view(), y.view(), aligner.best()), loops, c.name);
  }

  const Circuit bit = cell("sram_6t");
  for (std::size_t d = 0; d < bit.devices.size(); ++d) {  // without one transistor, one of the two loops is open
    Circuit less = bit;
    less.devices.erase(less.devices.begin() + static_cast<std::ptrdiff_t>(d));
    const std::size_t loops = common(bit, check::shuffled(less, random));
    CHECK(loops <= 2 && loops >= 1, bit.devices[d].name + " " + std::to_string(loops));
  }
  CircuitBuilder chain = with_supplies();
  for (int k = 0; k < 8; ++k) inverter(chain, "n" + std::to_string(k), "n" + std::to_string(k + 1));
  const Circuit inverters = chain.build();
  for (const Circuit& c : check::library("examples")) CHECK_EQUAL(common(c, inverters), 0u, c.name);
}

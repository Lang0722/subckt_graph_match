// The clean-up that comes before every comparison: what is merged, what is dropped, which nets are supplies.
#include <algorithm>
#include <set>

#include "check.h"
#include "clean.h"
#include "text.h"

using namespace sgm;

namespace {

using Nets = std::vector<std::string>;

/// What is left, as one line per device in alphabetical order: type, nets, size, number of devices merged into it.
std::string left_of(const Circuit& circuit, const Options& options = {}) {
  const Cleaned c = clean_up(circuit, options);
  std::vector<std::string> lines;
  for (const Unit& u : c.units) {
    std::string line = u.type != nullptr ? u.type->name : circuit.devices[u.device].type;
    if (u.is_branch()) {
      const std::string a = c.net_name(u.a), b = c.net_name(u.b);
      line += " " + std::min(a, b) + "-" + std::max(a, b);
      if (u.gate != kNone) line += " gate " + c.net_name(u.gate);
    }
    for (const Pin& p : u.pins) line += " " + c.net_name(p.net);
    if (u.size > 0) line += " size " + check::show(u.size);
    int merged = 0;
    c.merged.for_each(u.device, [&](std::uint32_t) { ++merged; });
    if (merged > 1) line += " x" + std::to_string(merged);
    lines.push_back(line);
  }
  std::sort(lines.begin(), lines.end());
  std::string out;
  for (const std::string& line : lines) out += (out.empty() ? "" : "; ") + line;
  return out;
}

std::string dropped_from(const Circuit& circuit) {
  const Options options;
  std::vector<std::string> parts;
  for (const auto& [what, times] : clean_up(circuit, options).removed) parts.push_back(std::to_string(times) + " " + what);
  std::sort(parts.begin(), parts.end());
  std::string out;
  for (const std::string& p : parts) out += (out.empty() ? "" : ", ") + p;
  return out;
}

/// The nets that are taken for supplies, "+" for power and "-" for ground, in alphabetical order.
std::string supplies(const Circuit& circuit, const Options& options = {}) {
  const Cleaned c = clean_up(circuit, options);
  std::vector<std::string> out;
  for (NetId n = 0; n < c.nets.size(); ++n) {
    if (c.nets[n].role != Role::signal) out.push_back((c.nets[n].role == Role::power ? "+" : "-") + c.net_name(n));
  }
  std::sort(out.begin(), out.end());
  std::string text;
  for (const std::string& s : out) text += (text.empty() ? "" : " ") + s;
  return text;
}

/// An inverter that keeps the rest company, so that accessories are recognised as such.
CircuitBuilder with_inverter() {
  CircuitBuilder c("test");
  c.port("a").port("z").port("vdd").port("vss");
  c.device("nmos", "mn", {"z", "a", "vss", "vss"}, 1).device("pmos", "mp", {"z", "a", "vdd", "vdd"}, 2);
  return c;
}
const std::string kInverter = "nmos vss-z gate a size 1; pmos vdd-z gate a size 2";

}  // namespace

TEST("clean-up: fingers, long channels, R and C in series and in parallel") {
  CircuitBuilder c("fingers");
  c.port("a").port("z").port("s");
  c.device("nmos", "m1", {"z", "a", "s"}, 10).device("nmos", "m2", {"s", "a", "z"}, 10).device("nmos", "m3", {"z", "a", "s"}, 5);
  CHECK_EQUAL(left_of(c.build()), "nmos s-z gate a size 25 x3");
  c.port("a").port("z").port("s");
  c.device("nmos", "m1", {"z", "a", "x"}, 30).device("nmos", "m2", {"y", "a", "x"}, 30).device("nmos", "m3", {"y", "a", "s"}, 30);
  CHECK_EQUAL(left_of(c.build()), "nmos s-z gate a size 10 x3");
  c.port("a").port("z").port("s").port("x");  // a tap in the middle: these are two transistors
  c.device("nmos", "m1", {"z", "a", "x"}, 30).device("nmos", "m2", {"x", "a", "s"}, 30);
  CHECK_EQUAL(left_of(c.build()), "nmos s-x gate a size 30; nmos x-z gate a size 30");
  c.port("a").port("b");
  c.device("res", "r1", {"a", "x"}, 100).device("res", "r2", {"x", "b"}, 200);
  c.device("res", "r3", {"b", "a"}, 600).device("res", "r4", {"a", "b"}, 0);  // one of unknown size
  CHECK_EQUAL(left_of(c.build()), "res a-b x4");
  c.port("a").port("b");
  c.device("res", "r1", {"a", "x"}, 100).device("res", "r2", {"x", "b"}, 200).device("res", "r3", {"b", "a"}, 600);
  CHECK_EQUAL(left_of(c.build()), "res a-b size 200 x3");
  c.port("a").port("b");
  c.device("cap", "c1", {"a", "x"}, 3).device("cap", "c2", {"x", "b"}, 6).device("cap", "c3", {"b", "a"}, 1);
  CHECK_EQUAL(left_of(c.build()), "cap a-b size 3 x3");
  c.port("a").port("b");  // a resistor and a capacitor in series stay what they are
  c.device("res", "r1", {"a", "x"}, 1).device("cap", "c2", {"x", "b"}, 1);
  CHECK_EQUAL(left_of(c.build()), "cap b-x size 1; res a-x size 1");
}

TEST("clean-up: a stack laid out as several stacks side by side") {
  CircuitBuilder c("nand");
  c.port("a").port("b").port("z").port("vss");
  for (const char* x : {"x1", "x2", "x3"}) {
    c.device("nmos", std::string("m") + x, {"z", "a", x}, 10).device("nmos", std::string("n") + x, {x, "b", "vss"}, 10);
  }
  CHECK_EQUAL(left_of(c.build()), "nmos vss-x1 gate b size 30 x3; nmos x1-z gate a size 30 x3");
  c.port("a").port("b").port("z").port("vss").port("probe");  // unless something else is connected to one of them
  for (const char* x : {"x1", "x2"}) {
    c.device("nmos", std::string("m") + x, {"z", "a", x}, 10).device("nmos", std::string("n") + x, {x, "b", "vss"}, 10);
  }
  c.device("res", "r", {"x2", "probe"}, 1);
  CHECK_EQUAL(left_of(c.build()), "nmos vss-x1 gate b size 10; nmos vss-x2 gate b size 10; nmos x1-z gate a size 10; "
                                  "nmos x2-z gate a size 10; res probe-x2 size 1");
}

TEST("clean-up: wires join nets, and the best name survives") {
  CircuitBuilder c("wires");
  c.port("in").port("vdd").port("vss").port("z");
  c.device("wire", "w1", {"in", "in_far"}).device("wire", "w2", {"in_far", "in_very_far"}).device("wire", "w3", {"in_very_far", "in"});
  c.device("wire", "w4", {"vss_local_net", "vss"}).device("wire", "w5", {"longer_name", "name"});
  c.device("nmos", "m1", {"name", "in_far", "vss_local_net"}).device("pmos", "m2", {"longer_name", "in_very_far", "vdd"});
  c.device("nmos", "m3", {"z", "name", "vss"}).device("res", "r", {"in", "in_far"}, 5);
  CHECK_EQUAL(left_of(c.build()), "nmos name-vss gate in; nmos vss-z gate name; pmos name-vdd gate in");
}

TEST("clean-up: a net made of several has the surest of their roles, in whatever order the wires come") {
  const auto joined = [](std::vector<Net> nets, const std::string& expected) {
    std::vector<int> order{0, 1, 2};
    do {
      for (const bool other_way : {false, true}) {
        Circuit c;
        for (const int k : order) c.nets.push_back(nets[static_cast<std::size_t>(k)]);
        c.nets.push_back({"z", Role::automatic, true});
        c.devices = {{"w1", "wire", {0, 1}}, {"w2", "wire", {2, 1}}, {"r", "res", {1, 3}}};
        if (other_way) std::swap(c.devices[0], c.devices[1]);
        CHECK_EQUAL(supplies(c), expected);
      }
    } while (std::next_permutation(order.begin(), order.end()));
  };
  joined({{"vdd", Role::automatic, true}, {"probe", Role::signal, false}, {"x", Role::automatic, false}}, "+vdd");
  joined({{"vbb1", Role::automatic, true}, {"probe", Role::signal, false}, {"vbb0", Role::ground, false}}, "-vbb1");
  joined({{"vdd", Role::automatic, true}, {"tail", Role::ground, false}, {"x", Role::signal, false}}, "-vdd");
  joined({{"a", Role::power, true}, {"b", Role::ground, true}, {"x", Role::signal, true}}, "-a");
  joined({{"vdd_inside", Role::automatic, false}, {"a", Role::automatic, true}, {"x", Role::automatic, false}}, "+vdd_inside");
  joined({{"vdd_inside", Role::automatic, false}, {"a", Role::signal, true}, {"x", Role::automatic, false}}, "");
}

TEST("clean-up: accessories are dropped") {
  CHECK_EQUAL(left_of(with_inverter().build()), kInverter);
  const std::vector<std::pair<std::string, std::string>> cases = {
      {"nmos z vss vss", "1 tied-off transistor"},
      {"pmos vdd vdd z", "1 tied-off transistor"},
      {"nmos z vss open", "1 dummy transistor"},
      {"nmos z a open", "1 dummy transistor"},
      {"nmos z a z", "1 dummy transistor"},           // both ends on one net, next to a finger of the same gate
      {"nmos vss vdd vss", "1 decap"},
      {"cap vdd vss", "1 decap"},
      {"cap z open", "1 dangling two-terminal device"},
      {"res z z", "1 dangling two-terminal device"},
      {"diode vss a", "1 antenna or clamp diode"},
      {"diode a vdd", "1 antenna or clamp diode"}};
  for (const auto& [text, what] : cases) {
    std::vector<std::string> words;
    std::istringstream in(text);
    for (std::string w; in >> w;) words.push_back(w);
    const Circuit c = with_inverter().device(words[0], "extra", Nets(words.begin() + 1, words.end()), 1).build();
    if (text == "nmos z a z") {  // its gate is a capacitor to z
      CHECK_EQUAL(left_of(c), "cap a-z; " + kInverter);
      continue;
    }
    CHECK_EQUAL(left_of(c), kInverter, text);
    CHECK_EQUAL(dropped_from(c), what, text);
  }
  // A whole row of dummies next to each other goes, too, and so do several fingers, and what only leads back.
  const std::vector<std::vector<Nets>> groups = {{{"z", "vss", "x"}, {"x", "a", "y"}},
                                                 {{"z", "a", "x"}, {"x", "a", "z"}},
                                                 {{"z", "a", "x"}, {"x", "vdd", "z"}},
                                                 {{"z", "a", "x"}, {"x", "a", "y"}, {"y", "a", "x"}}};
  for (const std::vector<Nets>& group : groups) {
    CircuitBuilder c = with_inverter();
    for (const Nets& nets : group) c.device("nmos", "d" + std::to_string(&nets - group.data()), nets);
    CHECK_EQUAL(left_of(c.build()), kInverter);
  }
  const Circuit both = with_inverter().device("cap", "c", {"z", "x"}, 1).device("res", "r", {"x", "z"}, 1).build();
  CHECK_EQUAL(left_of(both), kInverter);
  CHECK_EQUAL(dropped_from(both), "2 dangling two-terminal device");
  // The same between two different nets is a part of the circuit.
  const Circuit alive = with_inverter().device("nmos", "d1", {"z", "a", "x"}).device("nmos", "d2", {"x", "vdd", "vss"}).build();
  CHECK_EQUAL(left_of(alive), "nmos vss-x gate vdd; nmos vss-z gate a size 1; nmos x-z gate a; pmos vdd-z gate a size 2");

  Options keep;
  keep.keep_dummies = true;
  CHECK_EQUAL(left_of(with_inverter().device("cap", "c", {"vdd", "vss"}, 4).build(), keep), "cap vdd-vss size 4; " + kInverter);
  CHECK_EQUAL(left_of(with_inverter().device("nmos", "c", {"vss", "vdd", "vss"}).build(), keep),
              "nmos vss-vss gate vdd; " + kInverter);
}

TEST("clean-up: where accessories are the circuit, they stay") {
  CircuitBuilder c("decap_cell");
  c.port("vdd").port("vss").device("nmos", "m1", {"vss", "vdd", "vss"}, 1).device("cap", "c1", {"vdd", "vss"}, 2);
  CHECK_EQUAL(left_of(c.build()), "cap vdd-vss x2");
  c.port("pad").port("vdd").port("vss").device("diode", "d1", {"vss", "pad"}, 1).device("diode", "d2", {"pad", "vdd"}, 1);
  CHECK_EQUAL(left_of(c.build()), "diode pad vdd size 1; diode vss pad size 1");
}

TEST("clean-up: a stack that never conducts goes as a whole or stays as a whole, however it is drawn") {
  Nets gates{"a", "b", "vss"};
  do {
    const auto with_stack = [&](CircuitBuilder c) {
      c.device("nmos", "s1", {"z", gates[0], "x"}).device("nmos", "s2", {"x", gates[1], "y"});
      return c.device("nmos", "s3", {"y", gates[2], "vss"}).build();
    };
    CHECK_EQUAL(left_of(with_stack(with_inverter())), kInverter);
    CircuitBuilder alone("stack");
    alone.port("a").port("b").port("z").port("vss");
    CHECK_EQUAL(left_of(with_stack(alone)),
                "nmos vss-y gate " + gates[2] + "; nmos x-y gate " + gates[1] + "; nmos x-z gate " + gates[0]);
    alone = CircuitBuilder("stack");  // what is left of it does not work without it, either
    alone.port("a").port("b").port("z").port("vss").port("far").device("nmos", "m", {"far", "a", "z"});
    const Circuit circuit = with_stack(alone);
    const Cleaned clean = clean_up(circuit, Options{});
    CHECK(clean.units.size() == 4 && clean.removed.empty() && clean.is_literal);
  } while (std::next_permutation(gates.begin(), gates.end()));
}

TEST("clean-up: supplies by name, by well, by declaration") {
  const auto inverter = [](const char* power, const char* ground, bool wells) {
    CircuitBuilder c("inv");
    c.port("a").port("z").port(power).port(ground);
    Nets n{"z", "a", ground}, p{"z", "a", power};
    if (wells) n.push_back(ground), p.push_back(power);
    return c.device("nmos", "mn", n).device("pmos", "mp", p);
  };
  for (const auto& [power, ground] : std::vector<std::pair<const char*, const char*>>{
           {"vdd", "vss"}, {"VDDQ", "GND"}, {"avdd_io", "agnd"}, {"vcc!", "0"}, {"io_vdd", "vssa"}, {"vpp", "vbb"}}) {
    CHECK_EQUAL(supplies(inverter(power, ground, false).build()), std::string("+") + power + " -" + ground);
  }
  for (const char* control : {"vdd_en", "vddok", "vss_sense2", "vref", "vddv", "supply"}) {
    CHECK_EQUAL(supplies(inverter(control, "vss", false).build()), "-vss", control);
  }
  CHECK_EQUAL(supplies(inverter("top", "bottom", true).build()), "+top -bottom");
  CHECK_EQUAL(supplies(inverter("top", "bottom", false).build()), "");
  CHECK_EQUAL(supplies(inverter("vdd", "vss", true).role("vdd", Role::signal).build()), "-vss");
  Options options;
  options.power_names = {"v18*"};
  options.ground_names = {"SUB"};
  CHECK_EQUAL(supplies(inverter("V18_core", "sub", false).build(), options), "+V18_core -sub");
}

TEST("clean-up: a circuit without declared ports") {
  CircuitBuilder c("flat");
  c.device("nmos", "m1", {"x", "in", "vss!"}).device("nmos", "m2", {"out", "x", "vss!"}).device("res", "r", {"x", "vdd!"}, 1);
  Circuit circuit = c.build();
  const auto ports = [&] {
    const Cleaned clean = clean_up(circuit, Options{});
    std::set<std::string> out;
    for (NetId n = 0; n < clean.nets.size(); ++n) {
      if (clean.nets[n].port) out.insert(clean.net_name(n));
    }
    CHECK_EQUAL(clean.units.size(), 3u);
    return out;
  };
  CHECK(ports() == (std::set<std::string>{"in", "out", "vdd!"}));
  // That some nets are the same in every circuit does not say what the pins of this one are.
  for (Net& n : circuit.nets) n.global = n.name.back() == '!';
  CHECK(ports() == (std::set<std::string>{"in", "out", "vdd!", "vss!"}));
  CHECK(contains(look_at(circuit).text, "ports       not given, so these are taken for ports: in out\nglobal nets vss! vdd!\n"));
  // An output with two fingers is one, too.
  CircuitBuilder two("two");
  two.device("nmos", "m1", {"out", "in", "vss!"}, 1).device("nmos", "m2", {"vss!", "in", "out"}, 1);
  CHECK_EQUAL(left_of(two.build()), "nmos out-vss! gate in size 2 x2");
}

TEST("clean-up: boxes") {
  Options options;
  options.types.add({"nand2", Behaviour::block, "aaz-", 0, ""});
  CircuitBuilder c("boxes");
  c.device("nand2", "x1", {"a", "b", "z", "well1"}, 2).device("NAND2", "x2", {"b", "a", "z", "well2"}, 3);  // the same twice
  c.device("nand2", "x3", {"a", "z", "b", "well1"}, 2);
  c.device("macro", "u1", {"a", "b"}).device("macro", "u2", {"b", "a"}).device("macro", "u3", {"a", "b"});
  c.device("macro", "u4", {"a", "b", "z"});
  CHECK_EQUAL(left_of(c.build(), options),
              "macro a b x2; macro a b z; macro b a; nand2 a b z size 5 x2; nand2 a z b size 2");
}

TEST("overview: what the matcher sees") {
  CircuitBuilder c("nand2");
  c.port("a").port("b").port("z").port("vdd").port("vss");
  c.device("nmos", "m1", {"z", "a", "x", "vss"}, 4).device("nmos", "m2", {"x", "b", "vss", "vss"}, 4);
  c.device("pmos", "m3", {"z", "a", "vdd", "vdd"}, 2).device("pmos", "m4", {"z", "b", "vdd", "vdd"}, 2);
  c.device("pmos", "m5", {"vdd", "b", "z", "vdd"}, 2).device("cap", "cd", {"vdd", "vss"}, 1);
  const Overview o = look_at(c.build());
  CHECK_EQUAL(o.devices.transistors, 4u);
  CHECK_EQUAL(o.devices.total(), 4u);
  CHECK_EQUAL(o.text,
              "ports       a b z vdd vss\n"
              "supplies    vdd = power, vss = ground\n"
              "devices     6 in the netlist, after clean-up 2 nmos, 2 pmos\n"
              "dropped     1 decap\n"
              "function    inputs a b, outputs z\n"
              "stacks of transistors, with their gates from the first net to the second\n"
              "  nmos      z - vss   gates a, b   m1, m2\n"
              "  pmos      z - vdd   gates a   m3\n"
              "  pmos      z - vdd   gates b   m4 (+1 merged)\n");
  CHECK(!look_at(Circuit{}).text.empty());
}

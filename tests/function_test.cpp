// What circuits do, found by simulation: compared with truth tables for random logic, and with common knowledge for the
// circuits of the library.
#include <algorithm>
#include <functional>
#include <map>
#include <numeric>
#include <optional>

#include "check.h"
#include "circuits.h"
#include "clean.h"
#include "function.h"

using check::Random;
using namespace sgm;

namespace {

/// A Boolean expression. A leaf is an input, maybe inverted.
struct Expression {
  char kind = 'x';  ///< x, & or |
  std::size_t input = 0;
  bool inverted = false;
  std::vector<Expression> of;

  bool value(unsigned given) const {
    if (kind == 'x') return ((given >> input) & 1) != static_cast<unsigned>(inverted);
    const auto on = [&](const Expression& x) { return x.value(given); };
    return kind == '&' ? std::all_of(of.begin(), of.end(), on) : std::any_of(of.begin(), of.end(), on);
  }
  /// The opposite, by De Morgan's laws.
  Expression opposite() const {
    Expression out = *this;
    if (kind == 'x') {
      out.inverted = !inverted;
    } else {
      out.kind = kind == '&' ? '|' : '&';
      for (Expression& x : out.of) x = x.opposite();
    }
    return out;
  }
};

/// Bit x is the value for the inputs x.
using Table = std::uint32_t;

Table table_of(const Expression& f, std::size_t inputs) {
  Table t = 0;
  for (unsigned x = 0; x < (1u << inputs); ++x) t |= static_cast<Table>(f.value(x)) << x;
  return t;
}

/// The table if input i is called order[i].
Table renamed(Table t, const std::vector<std::size_t>& order) {
  Table out = 0;
  for (unsigned x = 0; x < (1u << order.size()); ++x) {
    unsigned y = 0;
    for (std::size_t i = 0; i < order.size(); ++i) y |= ((x >> i) & 1) << order[i];
    out |= ((t >> x) & 1) << y;
  }
  return out;
}

/// The same for all functions that differ only in the names of their inputs.
Table class_of(Table t, std::size_t inputs) {
  std::vector<std::size_t> order(inputs);
  std::iota(order.begin(), order.end(), std::size_t{0});
  Table least = ~0u;
  do least = std::min(least, renamed(t, order));
  while (std::next_permutation(order.begin(), order.end()));
  return least;
}

bool all_matter(Table t, std::size_t inputs) {
  for (std::size_t i = 0; i < inputs; ++i) {
    bool matters = false;
    for (unsigned x = 0; x < (1u << inputs); ++x) matters = matters || ((t >> x) & 1) != ((t >> (x ^ (1u << i))) & 1);
    if (!matters) return false;
  }
  return true;
}

Expression random_expression(Random& random, std::size_t inputs, int depth) {
  Expression e;
  e.kind = depth == 0 ? 'x' : random.chance(0.5) ? '&' : '|';
  e.input = random.below(inputs);
  e.inverted = random.chance(0.4);
  if (depth == 0) return e;
  for (std::size_t k = random.between(2, 3); k > 0; --k) {
    e.of.push_back(random_expression(random, inputs, random.chance(0.4) ? depth - 1 : 0));
  }
  return e;
}

Expression random_function(Random& random, std::size_t inputs) {
  for (;;) {
    Expression e = random_expression(random, inputs, 2);
    if (all_matter(table_of(e, inputs), inputs)) return e;
  }
}

enum class Style { complex_gate, simple_gates, transmission_gates };
enum class Storage { none, transmission_gates, c2mos, latch };
const std::vector<Style> kStyles{Style::complex_gate, Style::simple_gates, Style::transmission_gates};

/// Builds logic with transistors. Input i is the net "i<i>", the output is "z".
class LogicBuilder {
 public:
  LogicBuilder(std::size_t inputs) : c("logic"), inputs_(inputs) {
    for (std::size_t i = 0; i < inputs; ++i) c.port(input(i));
    c.port("z").port("vdd").port("vss");
  }

  Circuit build(const Expression& f, Style style, Storage storage) {
    const std::string out = storage == Storage::none ? "z" : net();
    if (style == Style::complex_gate) {
      const Expression off = f.opposite();
      network(off, "nmos", out, "vss", true);
      network(off, "pmos", out, "vdd", false);
    } else if (style == Style::simple_gates) {
      inverter(inverted(simple(f)), out);
    } else {
      inverter(inverted(select(table_of(f, inputs_), inputs_)), out);
    }
    if (storage != Storage::none) store(out, storage);
    return c.build();
  }

 private:
  static std::string input(std::size_t i) { return "i" + std::to_string(i); }
  std::string net() { return "n" + std::to_string(++count_); }
  void mos(const char* type, const std::string& drain, const std::string& gate, const std::string& source) {
    c.device(type, "m" + std::to_string(++count_), {drain, gate, source}, 10);
  }
  void inverter(const std::string& in, const std::string& out) {
    mos("nmos", out, in, "vss");
    mos("pmos", out, in, "vdd");
  }
  std::string inverted(const std::string& in) {
    std::string& out = inverted_[in];
    if (out.empty()) inverter(in, out = net());
    return out;
  }
  void pass(const std::string& a, const std::string& b, const std::string& on, const std::string& off) {
    mos("nmos", a, on, b);
    mos("pmos", a, off, b);
  }

  /// Transistors that conduct if `e` is true (NMOS) or false (PMOS).
  void network(const Expression& e, const char* type, const std::string& from, const std::string& to, bool on) {
    if (e.kind == 'x') {
      mos(type, from, e.inverted ? inverted(input(e.input)) : input(e.input), to);
    } else if ((e.kind == '&') == on) {
      std::string last = from;
      for (std::size_t k = 0; k < e.of.size(); ++k) {
        const std::string next = k + 1 == e.of.size() ? to : net();
        network(e.of[k], type, last, next, on);
        last = next;
      }
    } else {
      for (const Expression& x : e.of) network(x, type, from, to, on);
    }
  }

  /// One NAND or NOR and an inverter for each operation.
  std::string simple(const Expression& e) {
    if (e.kind == 'x') return e.inverted ? inverted(input(e.input)) : input(e.input);
    std::vector<std::string> in;
    for (const Expression& x : e.of) in.push_back(simple(x));
    const bool nand = e.kind == '&';
    const std::string out = net();
    std::string last = out;
    for (std::size_t k = 0; k < in.size(); ++k) {
      const std::string next = k + 1 == in.size() ? (nand ? "vss" : "vdd") : net();
      mos(nand ? "nmos" : "pmos", last, in[k], next);
      mos(nand ? "pmos" : "nmos", out, in[k], nand ? "vdd" : "vss");
      last = next;
    }
    return inverted(out);
  }

  /// A tree of switches: the inputs choose between the values of the table.
  std::string select(Table t, std::size_t inputs) {
    const Table all = (Table{1} << (1u << inputs)) - 1;
    if (t == 0) return "vss";
    if (t == all) return "vdd";
    const std::string in = input(inputs - 1);
    const std::size_t half = std::size_t{1} << (inputs - 1);
    const Table low = t & ((Table{1} << half) - 1), high = t >> half;
    if (low == high) return select(low, inputs - 1);
    const std::string a = select(low, inputs - 1), b = select(high, inputs - 1), out = net();
    pass(a, out, inverted(in), in);
    pass(b, out, in, inverted(in));
    return out;
  }

  /// A rising-edge flip-flop or a latch for d, with output z.
  void store(const std::string& d, Storage storage) {
    c.port("clk");
    const std::string on = "clk", off = inverted("clk");
    if (storage == Storage::latch) {
      const std::string x = net(), y = inverted(x), back = net();
      pass(d, x, on, off);
      inverter(y, back);
      pass(back, x, off, on);
      inverter(y, "z");
      return;
    }
    if (storage == Storage::transmission_gates) {
      const std::string x = net(), y = inverted(x), back = net();
      pass(d, x, off, on);
      inverter(y, back);
      pass(back, x, on, off);
      const std::string p = net(), q = inverted(p), again = net();
      pass(y, p, on, off);
      inverter(q, again);
      pass(again, p, off, on);
      inverter(inverted(q), "z");
      return;
    }
    const auto clocked = [&](const std::string& in, const std::string& out, const std::string& n, const std::string& p) {
      const std::string low = net(), high = net();
      mos("nmos", out, n, low);
      mos("nmos", low, in, "vss");
      mos("pmos", out, p, high);
      mos("pmos", high, in, "vdd");
    };
    const std::string x = net(), y = net();
    clocked(d, x, off, on);
    clocked(x, y, on, off);
    inverter(y, "z");
  }

  CircuitBuilder c;
  std::size_t inputs_;
  int count_ = 0;
  std::map<std::string, std::string> inverted_;
};

struct Found {
  Cleaned circuit;
  FunctionResult result;
};
Found look(const Circuit& circuit) {
  static const Options options;
  Found out{clean_up(circuit, options), {}};
  out.result = find_function(out.circuit);
  return out;
}

std::map<std::string, Circuit> whole_library() {
  std::map<std::string, Circuit> out;
  for (const char* file : {"examples", "variants", "others"}) {
    for (Circuit& c : check::library(file)) {
      const std::string name = c.name;
      out.emplace(name, std::move(c));
    }
  }
  return out;
}

}  // namespace

TEST("function: random logic in three styles, against truth tables") {
  Random random(21);
  int equal = 0, different = 0;
  for (int test = 0; test < 1200; ++test) {
    const std::size_t inputs = random.between(2, 4);
    const Expression f = random_function(random, inputs);
    Expression g = f;  // often the same with other names, maybe inverted, else something else
    if (random.chance(0.5)) {
      std::vector<std::size_t> order(inputs);
      std::iota(order.begin(), order.end(), std::size_t{0});
      random.shuffle(order);
      const std::function<void(Expression&)> rename = [&](Expression& e) {
        e.input = order[e.input];
        for (Expression& x : e.of) rename(x);
      };
      rename(g);
      if (random.chance(0.2)) g = g.opposite();
    } else {
      g = random_function(random, inputs);
    }
    const Storage storage = random.pick(std::vector<Storage>{Storage::none, Storage::none, Storage::none,
                                                             Storage::transmission_gates, Storage::latch});
    const Storage other = storage == Storage::transmission_gates && random.chance(0.5) ? Storage::c2mos : storage;
    const Table f_table = table_of(f, inputs), g_table = table_of(g, inputs);
    // The output of a flip-flop or latch may be inverted.
    const Table opposite = g_table ^ ((Table{1} << (1u << inputs)) - 1);
    const bool plain = class_of(f_table, inputs) == class_of(g_table, inputs);
    const bool want = plain || (storage != Storage::none && class_of(f_table, inputs) == class_of(opposite, inputs));
    (want ? equal : different) += 1;

    const std::string about = "test " + std::to_string(test);
    const Circuit a = check::shuffled(LogicBuilder(inputs).build(f, random.pick(kStyles), storage), random);
    const Circuit b = check::disguised(LogicBuilder(inputs).build(g, random.pick(kStyles), other), random);
    const Found x = look(a), y = look(b);
    CHECK(x.result.function.has_value() && y.result.function.has_value(), about);
    if (!x.result.function || !y.result.function) continue;
    const std::size_t pins_in = inputs + (storage == Storage::none ? 0 : 1);
    CHECK_EQUAL(x.result.function->inputs, pins_in, about);
    CHECK_EQUAL(x.result.function->memory, storage != Storage::none, about);
    std::vector<PinPair> pins;
    CHECK_EQUAL(same_function(*x.result.function, *y.result.function, pins), want, about);
    if (!want) continue;
    CHECK_EQUAL(pins.size(), pins_in + 1, about);
  }
  CHECK(equal > 400 && different > 400);
}

TEST("function: the pins that are said to correspond really do") {
  Random random(22);
  for (int test = 0; test < 400; ++test) {
    const std::size_t inputs = random.between(2, 4);
    const Expression f = random_function(random, inputs);
    std::vector<std::size_t> order(inputs);  // input i of f is input order[i] of g
    std::iota(order.begin(), order.end(), std::size_t{0});
    random.shuffle(order);
    Expression g = f;
    const std::function<void(Expression&)> rename = [&](Expression& e) {
      e.input = order[e.input];
      for (Expression& x : e.of) rename(x);
    };
    rename(g);
    const Circuit a = LogicBuilder(inputs).build(f, random.pick(kStyles), Storage::none);
    const Circuit b = check::shuffled(LogicBuilder(inputs).build(g, random.pick(kStyles), Storage::none), random);
    const Found x = look(a), y = look(b);
    std::vector<PinPair> pins;
    const std::string about = "test " + std::to_string(test);
    if (!x.result.function || !y.result.function || !same_function(*x.result.function, *y.result.function, pins)) {
      CHECK(false, about);
      continue;
    }
    std::vector<std::size_t> said(inputs, 99);
    for (const PinPair& p : pins) {
      const std::string from = x.circuit.net_name(p.a), to = y.circuit.net_name(p.b);
      CHECK(!p.inverted, about);
      CHECK_EQUAL(from == "z", to == "z", about);
      if (from != "z") said[std::stoul(from.substr(1))] = std::stoul(to.substr(1));
    }
    CHECK_EQUAL(renamed(table_of(f, inputs), said), table_of(g, inputs), about);
  }
}

TEST("function: circuits that do the same, and that do not") {
  const std::map<std::string, Circuit> library = whole_library();
  // ~ in front: with inverted output, which does not count for these
  const std::vector<std::vector<std::string>> classes = {
      {"dff_tg", "dff_tspc", "dff_tg__feedback_inverter_plus_tg", "~dff_tspc__no_output_inverter",
       "samefunc__dff_tg__c2mos"},
      {"dff_tg__falling_edge"},
      {"dff_tg__async_reset"},
      {"dff_tspc__reset"},
      {"dff_tg__scan_mux"},
      {"ls_dcvs", "ls_dcvs__contention_reduced", "~samefunc__ls_dcvs__current_mirror"},
      {"xor2", "xor2__output_buffer", "samefunc__xor2__transmission_gate"},
      {"xor2__xnor"},
      {"schmitt__enable", "other__nand2_x"},
      {"other__nor2_x"},
      {"other__nand4"},
      {"other__aoi22"},
      {"oai21_bank"},
      {"pfd_nand", "pfd_nand__delayed_reset"},
      {"mux4_tree"},
      {"mux4_tree__inverted_output", "mux4_tree__nmos_only_with_keeper"},
      {"other__tg_mux2"},
      {"other__full_adder_mirror"},
      {"other__decoder2to4"},
      {"other__muller_c"},
      {"other__clock_gate"},
      {"other__sr_latch_nor"},
      {"other__tristate_pad_driver"},
      {"other__carry_lookahead"}};
  struct Member {
    std::string name;
    std::size_t of;
    bool inverted;
    Function function;
  };
  std::vector<Member> members;
  Random random(23);
  for (std::size_t k = 0; k < classes.size(); ++k) {
    for (std::string name : classes[k]) {
      const bool inverted = name[0] == '~';
      if (inverted) name.erase(0, 1);
      for (int copy = 0; copy < 3; ++copy) {
        const Circuit& c = library.at(name);
        const Found found = look(copy == 0 ? c : check::disguised(c, random));
        CHECK(found.result.function.has_value(), name);
        if (found.result.function) members.push_back({name, k, inverted, *found.result.function});
      }
    }
  }
  for (const Member& a : members) {
    for (const Member& b : members) {
      std::vector<PinPair> pins;
      const bool same = same_function(a.function, b.function, pins);
      CHECK_EQUAL(same, a.of == b.of, a.name + " and " + b.name);
      if (!same || a.of != b.of) continue;
      const bool inverted = std::any_of(pins.begin(), pins.end(), [](const PinPair& p) { return p.inverted; });
      CHECK_EQUAL(inverted, a.inverted != b.inverted, a.name + " and " + b.name);
    }
  }
}

TEST("function: with both clocks outside, a flip-flop reacts to either edge") {
  const std::map<std::string, Circuit> library = whole_library();
  const Found both = look(library.at("dff_tg__external_clocks"));
  for (const char* name : {"dff_tg", "dff_tg__falling_edge"}) {
    const Found one = look(library.at(name));
    std::vector<PinPair> pins;
    CHECK(same_function(*one.result.function, *both.result.function, pins), name);
    for (const PinPair& p : pins) {
      if (one.circuit.net_name(p.a) != "clk") continue;
      CHECK_EQUAL(both.circuit.net_name(p.b), std::string(name) == "dff_tg" ? "cki" : "ckb", name);
    }
  }
}

TEST("function: nothing is said about analog circuits, buffers and memory cells") {
  const std::map<std::string, Circuit> library = whole_library();
  for (const char* name :
       {"ota_5t", "opamp_miller", "ota_folded", "bias_beta", "bandgap", "ldo", "vco_ring5", "cp_doubler", "telescopic_ota",
        "cml_dlatch", "pll_cp", "por_pulse", "duty_corrector", "dram_blsa", "sram_6t", "sram_6t__8t_read_port", "schmitt",
        "other__delay_chain8", "other__inverter_x", "other__buffer_x", "other__tgate", "other__current_mirror",
        "other__source_follower", "other__gilbert_mixer", "other__lna", "other__rc_filter3", "other__resistor_ladder8"}) {
    CHECK(!look(library.at(name)).result.function.has_value(), name);
  }
}

TEST("function: found whatever the order of nets and devices") {
  Random random(24);
  for (const auto& [name, circuit] : whole_library()) {
    const auto keys = [](const FunctionResult& r) {
      std::vector<std::uint64_t> out;
      if (r.function) {
        for (const Function::Form& f : r.function->forms) out.push_back(f.key);
      }
      std::sort(out.begin(), out.end());
      return out;
    };
    const FunctionResult first = look(circuit).result;
    for (int k = 0; k < 5; ++k) {
      const FunctionResult again = look(check::shuffled(circuit, random)).result;
      CHECK(keys(first) == keys(again), name);
      CHECK_EQUAL(first.uses_sizes, again.uses_sizes, name);
    }
  }
}

// Different ways of writing the same netlist must be read as the same circuit.
#include "sgm/spice.h"

#include <cmath>
#include <sstream>
#include <stdexcept>

#include "check.h"
#include "circuits.h"
#include "expression.h"
#include "spellings.h"
#include "text.h"

using namespace sgm;

namespace {

Circuit cell(const SpiceReader& reader, const std::string& name) {
  const std::vector<SpiceReader::Cell> cells = reader.cells();
  for (std::size_t i = 0; i < cells.size(); ++i) {
    if (lower(cells[i].name) == name) return reader.flatten(i);
  }
  CHECK(false, "no cell " + name);
  return {};
}

Circuit read(const std::string& text) {
  SpiceReader reader;
  reader.read_text(text, "test.sp");
  return cell(reader, "t");
}

std::vector<std::string> lines_of(const std::string& text) {
  std::vector<std::string> out;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) out.push_back(line);
  return out;
}

std::string joined(const std::vector<std::string>& lines, std::size_t first, std::size_t last, const std::string& end) {
  std::string out;
  for (std::size_t i = first; i < last; ++i) out += lines[i] + end;
  return out;
}

}  // namespace

TEST("spice: unusual spellings of one circuit") {
  for (const auto& [about, text] : check::spellings()) CHECK(check::is_reference(read(text)), about);
}

TEST("spice: small differences are seen") {
  for (const auto& [about, text] : check::changed_spellings()) CHECK(!check::is_reference(read(text)), about);
}

TEST("spice: numbers and expressions") {
  const std::vector<Parameter> own = {{"a", "2"}, {"b", "'a*3'"}, {"c", "1.5k"}, {"loop", "loop+1"}, {"twice", "7"}, {"twice", "8"}};
  Scope scope;
  scope.own = &own;
  const std::pair<const char*, double> known[] = {
      {"10u", 1e-5},      {"1.5meg", 1.5e6},   {"'a+b'", 8},          {"'c/1k'", 1.5},   {"2e-9", 2e-9},
      {".5n", 5e-10},     {"'a^3'", 8},        {"'max(a,5)*2u'", 1e-5}, {"1e+06u", 1},   {"10kohm", 1e4},
      {"-3", -3},         {"'-a**2'", -4},     {"'2*(a + b)/4'", 4},  {"{a}", 2},        {"'min(4, a, 3)'", 2},
      {"' sqrt( 16 ) '", 4}, {"1mil", 25.4e-6}, {"'2**3**2'", 512},   {"'10-4-3'", 3},   {"'twice'", 8},
      {"'int(2.7)'", 2},  {"5v", 5},           {"1e", 1},             {"'pow(2,10)'", 1024}};
  for (const auto& [text, want] : known) {
    const std::optional<double> got = spice_value(text, scope);
    CHECK(got && std::abs(*got - want) <= 1e-9 * std::abs(want), text);
  }
  for (const char* text : {"'unknown*2'", "loop", "", "'", "'2+'", "'(2'", "'2 3'", "'1/0'", "'foo(2)'", "a b", "'max()'"}) {
    CHECK(!spice_value(text, scope), text);
  }
  CHECK(!spice_number("a1") && !spice_number("3v3") && !spice_number("") && spice_number("5"));
  const std::string deep = std::string(100'000, '(') + "1" + std::string(100'000, ')');
  CHECK(!spice_value(deep, scope));
}

TEST("spice: include files, line ends, flat netlists, cells of the same name") {
  const check::ScratchFolder folder;
  const std::vector<std::string> body = lines_of(check::kReference);
  const std::string pull_down = "* raw device lines, no .subckt around them\r\n" + joined(body, 2, 5, "\r\n");
  folder.save("pulldown.inc", pull_down);
  folder.save("main.sp", "\xEF\xBB\xBF.subckt t a b en z vdd vss\r\n.include 'pulldown.inc'\r\n" +
                             joined(body, 5, body.size(), "\r\n"));
  {
    SpiceReader reader;
    reader.read_file(folder.path("main.sp"));
    CHECK(check::is_reference(cell(reader, "t")), ".include inside a .subckt, Windows line ends");
    CHECK(reader.notes().empty());
  }
  {
    SpiceReader reader;
    reader.read_file(folder.save("flat.sp", "my test circuit title line\n" + joined(body, 2, 9, "\n") + ".end\n"));
    CHECK(check::is_reference(cell(reader, "flat")), "flat netlist without .subckt");
  }
  {
    const std::string inv = ".subckt cell a z vdd vss\nm1 z a vss vss nch\nm2 z a vdd vdd pch\n.ends\n";
    const auto top = [](const std::string& name) {
      return ".subckt " + name + " a z vdd vss\nx1 a z vdd vss cell\n.ends\n";
    };
    SpiceReader reader;
    reader.read_file(folder.save("one.sp", inv + top("top1")));
    reader.read_file(folder.save("two.sp", check::replaced(inv, "m1 z a", "m0 z vdd q vss nch\nm1 q a") + top("top2")));
    CHECK_EQUAL(cell(reader, "top1").devices.size(), 2u);
    CHECK_EQUAL(cell(reader, "top2").devices.size(), 3u, "each file uses its own cell");
    CHECK_EQUAL(reader.notes().size(), 1u, "defined twice");
    int called = 0;
    for (const SpiceReader::Cell& c : reader.cells()) called += c.called;
    CHECK_EQUAL(called, 2);
  }
  {
    SpiceReader reader;
    reader.read_file(folder.save("loop.sp", ".include loop.sp\n.include missing.sp\n.subckt a x\nx1 x b\n.ends\n"
                                              ".subckt b x\nx1 x a\nm1 x x x x nch\n"));
    CHECK_EQUAL(cell(reader, "a").devices.size(), 1u, "a cell that calls itself");
    CHECK_EQUAL(reader.notes().size(), 3u, "include file not found, no .ends, calls itself");
  }
  bool thrown = false;
  try {
    SpiceReader().read_file(folder.path("missing.sp"));
  } catch (const std::runtime_error&) {
    thrown = true;
  }
  CHECK(thrown);
}

TEST("spice: sizes, multipliers and closed boxes") {
  const Circuit c = read(R"(
.param rr=2k
.subckt unit d g s b w=1u
m1 d g s b nch w=w l=100n m=2
.ends
.subckt t a b c vdd vss
xu a b c vss unit w=3u m=4
xv a b c vss unit
r1 a b rr
r2 a b r=100 m=4
r3 a b rppoly l=10u w=2u
c1 a b 1p m=3
xm a b c vss pfet_lvt nfin=4 nf=2 l=20n
xb a b c my_adc gain=3
xr a b r
e1 a vss b c 10
e2 a vss vol='v(b)*2'
i1 vdd a 10u
q1 a b c vss npn_10
qp a b c mypnp
d1 a b dmod area=3
.ends
)");
  const auto device = [&](const std::string& name) {
    for (const Device& d : c.devices) {
      if (d.name == name) return d;
    }
    CHECK(false, "no device " + name);
    return Device{};
  };
  const auto is = [&](const std::string& name, const std::string& type, std::size_t pins, double size) {
    const Device d = device(name);
    CHECK_EQUAL(d.type, type, name);
    CHECK_EQUAL(d.pins.size(), pins, name);
    CHECK(std::abs(d.size - size) <= 1e-9 * size, name + " " + check::show(d.size));
  };
  is("xu.m1", "nmos", 4, 30 * 8);
  is("xv.m1", "nmos", 4, 20);
  is("r1", "res", 2, 2000);
  is("r2", "res", 2, 25);
  is("r3", "res", 2, 5);
  is("c1", "cap", 2, 3e-12);
  is("xm", "pmos", 4, 40);
  is("xb", "my_adc", 3, 1);
  is("xr", "x:r", 2, 1);  // a cell that is called r, but has nothing of a resistor
  is("e1", "vcvs", 4, 1);
  is("e2", "vcvs", 2, 1);
  is("i1", "isource", 2, 1);
  is("q1", "npn", 4, 1);
  is("qp", "pnp", 3, 1);
  is("d1", "diode", 2, 3);
  CHECK_EQUAL(c.devices.size(), 15u);
  int ports = 0;
  for (const Net& n : c.nets) ports += n.port;
  CHECK_EQUAL(ports, 5);
}

TEST("spice: grounds, sources, multipliers and values given by place") {
  const Circuit c = read(R"(
.subckt t a b gnd
m1 a b 0 gnd! nch w=1u l=100n m=2 mult=3
v1 a n1 dc 0 ac 1
v2 a n2 pulse(0 1 1n)
v3 a n3 dc 0
v4 a n4 0
v5 a n5 1.2
e1 a n1 vcvs b n2 2
g1 a n1 b n2 2
x1 a b n1 n2 vcvs
q1 a b n1 mynpn 4
d1 a b dmod 3
.ends
.subckt vcvs p1 p2 p3 p4
r1 p1 p2 1k
c1 p3 p4 1p
.ends
)");
  // The port gnd means every ground inside of the cell. A cell can have the name of a keyword.
  CHECK_EQUAL(check::described(c), R"(ports a b gnd
d1 diode a b 3
e1 vcvs a n1 b n2 1
g1 vccs a n1 b n2 1
m1 nmos a b gnd gnd 60
q1 npn a b n1 4
v1 vsource a n1 1
v2 vsource a n2 1
v3 wire a n3 0
v4 wire a n4 0
v5 vsource a n5 1
x1.c1 cap n1 n2 1e-12
x1.r1 res a b 1000)");
}

TEST("spice: which circuits are in a file") {
  const check::ScratchFolder folder;
  folder.save("cells.inc", check::kIncluded);
  for (const auto& [about, text, want] : check::files_with_cells()) {
    SpiceReader reader;
    reader.read_file(folder.save("main.sp", text));
    std::string got;
    for (const SpiceReader::Cell& c : reader.cells()) got += check::described(c) + "\n";
    CHECK_EQUAL(got, want, about);
  }
  SpiceReader reader;
  reader.read_file(folder.save("main.sp", "* title\n.include cells.inc\n.subckt t a\nr1 a 0 1\n.ends\n"));
  reader.read_file(folder.path("cells.inc"));
  for (const SpiceReader::Cell& c : reader.cells()) CHECK(!c.included, "the include file is wanted itself: " + c.name);
}

TEST("spice: models and boxes chosen by the user") {
  SpiceOptions options;
  options.models = {{"weird", "pmos"}, {"NAND", "block"}};
  options.global_nets = {"vint*"};
  options.max_devices = 4;
  SpiceReader reader(options);
  reader.read_text(R"(
.subckt nand a b z
m1 z a b vint1 nch
.ends
.subckt t a b z
x1 a b n1 nand
x2 n1 z vint1 vint1 weird
xi a z inner
.ends
.subckt inner a z
m1 z a vint1 vint1 weird
.ends
.subckt big a b
x1 a b nand
x2 a b nand
x3 a b nand
x4 a b nand
x5 a b nand
.ends
)", "x.sp");
  const Circuit t = cell(reader, "t");
  CHECK_EQUAL(t.devices.size(), 3u);
  CHECK_EQUAL(t.devices[0].type, "nand");
  CHECK_EQUAL(t.devices[1].type, "pmos");
  CHECK_EQUAL(t.devices[2].type, "pmos");
  CHECK_EQUAL(t.devices[2].pins[2], t.devices[1].pins[2], "vint1 is one net everywhere");
  bool thrown = false;
  try {
    cell(reader, "big");
  } catch (const std::length_error&) {
    thrown = true;
  }
  CHECK(thrown, "limit of devices");
}

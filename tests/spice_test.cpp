// Different ways of writing the same netlist must be read as the same circuit.
#include "sgm/spice.h"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "check.h"
#include "expression.h"
#include "sgm/matcher.h"

using namespace sgm;

namespace {

const std::string kReference = R"(
.subckt ref a b en z vdd vss
m1 z  a  n1 vss nch w=1u l=30n
m2 n1 b  n2 vss nch w=1u l=30n
m3 n2 en vss vss nch w=1u l=30n
m4 z  a  vdd vdd pch w=2u l=30n
m5 z  b  vdd vdd pch w=2u l=30n
r1 z  f  10k
c1 f  vss 20f
.ends
)";

struct Case {
  const char* name;
  const char* text;
};

const Case kSame[] = {
    {"continuation lines, comments, upper case, tabs", R"(
* a title comment
.SUBCKT T A B EN
*  comment between continuation lines
+ Z VDD
+)" "\t" R"(VSS      $ inline comment w=3
M1 Z A N1 VSS NCH W = 1U   L= 30N
M2 N1 B
+ N2 VSS
+ NCH W=1U L=30N   $another comment

M3 N2 EN VSS VSS NCH W=1U L=30N
M4 Z A VDD VDD PCH W=2U L=30N
M5 Z B VDD VDD PCH W=2U L=30N
R1 Z F 10K
C1 F VSS 20F
.ENDS T
)"},
    {"parameters and expressions", R"(
.param lmin=30n scale=2
.subckt t a b en z vdd vss wn=1u wp='wn * scale'
m1 z a n1 vss nch w=wn l=lmin
m2 n1 b n2 vss nch w='wn*1' l='lmin'
m3 n2 en vss vss nch w="wn" l=lmin
m4 z a vdd vdd pch w='wp' l=lmin
m5 z b vdd vdd pch w={ wp } l=lmin
r1 z f r='5k*2'
c1 f vss c='10f*scale'
.ends
)"},
    {"PDK macros, fingers, swapped drain and source, unit resistors", R"(
.subckt t a b en z vdd vss
xm1 n1 a z vss nch_svt_mac l=30n nfin=4 nf=2 m=1
xm1b z a n1 vss nch_svt_mac l=30n nfin=4 nf=2
xm2 n1 b n2 vss nch_svt_mac l=30n nfin=8
xm3 vss en n2 vss nch_svt_mac l=30n nfin=8
xm4 vdd a z vdd pch_svt_mac l=30n w=2u
xm5 z b vdd vdd pch_svt_mac l=30n w=2u
xr1 z k rppolywo l=5u w=1u
xr2 k f rppolywo l=5u w=1u
xc1 f vss crtmom nv=10 w=50n
.ends
)"},
    {"sky130-style names", R"(
.subckt t A B EN Z VGND VNB VPB VPWR
X0 VPWR A Z VPB sky130_fd_pr__pfet_01v8_hvt w=1e+06u l=150000u
X1 Z B VPWR VPB sky130_fd_pr__pfet_01v8_hvt w=1e+06u l=150000u
X2 Z A n1 VNB sky130_fd_pr__nfet_01v8 w=650000u l=150000u
X3 n1 B n2 VNB sky130_fd_pr__nfet_01v8 w=650000u l=150000u
X4 n2 EN VGND VNB sky130_fd_pr__nfet_01v8 w=650000u l=150000u
X5 Z f VNB sky130_fd_pr__res_high_po_0p35 l=3
X6 f VGND sky130_fd_pr__cap_mim_m3_1 l=2 w=2
.ends
)"},
    {"transistor macros with unknown names: type taken from the body tie", R"(
.subckt t a b en z vdd vss
xm1 z a n1 vss ehvt_a_mac l=30n w=1u
xm2 n1 b n2 vss ehvt_a_mac l=30n w=1u
xm3 n2 en vss vss ehvt_a_mac l=30n w=1u
xm4 z a vdd vdd ehvt_b_mac l=30n w=2u
xm5 z b vdd vdd ehvt_b_mac l=30n w=2u
r1 z f 10k
c1 f vss 20f
.ends
)"},
    {"three-terminal MOS with positional L W, .model cards", R"(
.model mydev1 nmos level=54
.model mydev2 pmos (level=54)
.subckt t a b en z vdd vss
m1 z a n1 mydev1 30n 1u
m2 n1 b n2 mydev1 30n 1u
m3 n2 en vss mydev1 30n 1u
m4 z a vdd mydev2 30n 2u
m5 z b vdd mydev2 30n 2u
r1 z f rmod 10k
c1 f vss cmod 20f
.ends
)"},
    {"CDL style: slash before the cell name, $[model], *.PININFO", R"(
.SUBCKT NMOS_PAIR T G1 G2 S B
*.PININFO T:B G1:I G2:I S:B B:B
MM0 T G1 net1 B nch W=1u L=30n
MM1 net1 G2 S B nch W=1u L=30n
.ENDS
.SUBCKT t A B EN Z VDD VSS
*.PININFO A:I B:I EN:I Z:O VDD:B VSS:B
XI0 Z A B net5 VSS / NMOS_PAIR
MM2 net5 EN VSS VSS nch W=1u L=30n m=1
MM3 Z A VDD VDD pch W=2u L=30n
MM4 Z B VDD VDD pch W=2u L=30n
RR0 Z F 10000 $[rppolywo] $W=1u $L=10u
CC0 F VSS 20f $[mimcap]
.ENDS
)"},
    {"hierarchy, global supplies, nested definition, .macro", R"(
.global vdd! gnd!
.macro inner x y z
.subckt pull g d
mp d g vdd! vdd! pch w=2u l=30n
.ends pull
xp1 x z pull
xp2 y z pull
.eom
.subckt t a b en z
xpull a b z inner
mna z a n1 gnd! nch w=1u l=30n
mnb n1 b n2 gnd! nch w=1u l=30n
mnc n2 en 0 0 nch w=1u l=30n
r1 z f 10k
c1 f gnd! 20f
.ends
)"},
    {"bus names, zero-ohm links, 0 V source, .connect", R"(
.subckt t a<0> a<1> en[3] z/q vdd vss
m1 z/q a<0> n#1 vss nch w=1u l=30n
m2 n#1x a<1> n@2 vss nch w=1u l=30n
rlink n#1 n#1x 0
m3 n@2 en[3] vs vss nch w=1u l=30n
vsense vs vss dc 0
m4 z/q a<0> vdd vdd pch w=2u l=30n
m5 zz a<1> vdd vdd pch w=2u l=30n
.connect zz z/q
r1 z/q f 10k
c1 f vss 20f
.ends
)"},
    {"dummies, decaps, antenna diodes, MOS capacitor", R"(
.subckt t a b en z vdd vss
m1 z a n1 vss nch w=1u l=30n
m2 n1 b n2 vss nch w=1u l=30n
m3 n2 en vss vss nch w=1u l=30n
m4 z a vdd vdd pch w=2u l=30n
m5 z b vdd vdd pch w=2u l=30n
r1 z f 10k
mc1 vss f vss vss nch w=5u l=1u
md1 z vss vss vss nch w=1u l=30n
md2 open1 a vss vss nch w=1u l=30n
md3 vdd vdd open2 vdd pch w=1u l=30n
mdec vss vdd vss vss nch w=10u l=1u
cdec vdd vss 1p
dant vss a ndio area=0.1p
rdmy z dangling 1k
.ends
)"},
    {"stack drawn in another order and split into two finger stacks", R"(
.subckt t a b en z vdd vss
m1 z b p1 vss nch w=0.5u l=30n
m2 p1 en p2 vss nch w=0.5u l=30n
m3 p2 a vss vss nch w=0.5u l=30n
m1x z b q1 vss nch w=0.5u l=30n
m2x q1 en q2 vss nch w=0.5u l=30n
m3x q2 a vss vss nch w=0.5u l=30n
m4 z a vdd vdd pch w=2u l=30n
m5 z b vdd vdd pch w=2u l=30n
r1 z f 10k
c1 f vss 20f
.ends
)"},
    {"supplies without telling names", R"(
.subckt t p1 p2 p3 p4 p5 p6
m1 p4 p1 n1 p6 nch w=1u l=30n
m2 n1 p2 n2 p6 nch w=1u l=30n
m3 n2 p3 p6 p6 nch w=1u l=30n
m4 p4 p1 p5 p5 pch w=2u l=30n
m5 p4 p2 p5 p5 pch w=2u l=30n
r1 p4 f 10k
c1 f p6 20f
.ends
)"},
};

struct Change {
  const char* name;
  const char* from;
  const char* to;
};

const Change kDifferent[] = {
    {"one gate moved", "m3 n2 en vss", "m3 n2 b vss"},
    {"one PMOS turned into an NMOS", "vdd vdd pch w=2u l=30n\nr1", "vdd vss nch w=2u l=30n\nr1"},
    {"one PMOS tied to another net", "m5 z  b  vdd", "m5 n1 b  vdd"},
    {"capacitor on the other side of the resistor", "c1 f  vss", "c1 z  vss"},
    {"one transistor missing", "m5 z  b  vdd vdd pch w=2u l=30n\n", ""},
};

std::string replaced(std::string text, const std::string& from, const std::string& to) {
  const std::size_t at = text.find(from);
  CHECK(at != std::string::npos, from);
  return at == std::string::npos ? text : text.replace(at, from.size(), to);
}

Circuit cell(const SpiceReader& reader, const std::string& name) {
  const std::vector<SpiceReader::Cell> cells = reader.cells();
  for (std::size_t i = 0; i < cells.size(); ++i) {
    if (cells[i].name == name) return reader.flatten(i);
  }
  CHECK(false, "no cell " + name);
  return {};
}

Circuit read(const std::string& text, const std::string& name) {
  SpiceReader reader;
  reader.read_text(text, "test.sp");
  return cell(reader, name);
}

/// Compares with the reference.
Match match(const Circuit& candidate) {
  Options options;
  options.min_score = 0;
  Matcher matcher(options);
  matcher.add_example(read(kReference, "ref"));
  const Result r = matcher.match(candidate);
  return r.matches.empty() ? Match{} : r.matches[0];
}
bool is_same(const Match& m) { return !m.swapped && (m.verdict == Verdict::identical || m.verdict == Verdict::equivalent); }

std::filesystem::path scratch_folder() {
  const auto folder = std::filesystem::temp_directory_path() / ("sgm_spice_test_" + std::to_string(std::rand()));
  std::filesystem::create_directories(folder);
  return folder;
}

std::string save(const std::filesystem::path& path, const std::string& text) {
  std::ofstream(path, std::ios::binary) << text;
  return path.string();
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
  for (const Case& c : kSame) {
    std::string text = c.text;
    const Match m = match(read(text, text.find(".SUBCKT T ") != std::string::npos ? "T" : "t"));
    CHECK(is_same(m), std::string(c.name) + ": " + to_text(m.verdict));
  }
}

TEST("spice: small differences are seen") {
  for (const Change& c : kDifferent) {
    CHECK(!is_same(match(read(replaced(kReference, c.from, c.to), "ref"))), c.name);
  }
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
  const auto folder = scratch_folder();
  const std::vector<std::string> body = lines_of(kReference);
  const std::string pull_down = "* raw device lines, no .subckt around them\r\n" + joined(body, 2, 5, "\r\n");
  save(folder / "pulldown.inc", pull_down);
  save(folder / "main.sp", "\xEF\xBB\xBF.subckt t a b en z vdd vss\r\n.include 'pulldown.inc'\r\n" +
                               joined(body, 5, body.size(), "\r\n"));
  {
    SpiceReader reader;
    reader.read_file((folder / "main.sp").string());
    CHECK(is_same(match(cell(reader, "t"))), ".include inside a .subckt, Windows line ends");
    CHECK(reader.notes().empty());
  }
  {
    SpiceReader reader;
    reader.read_file(save(folder / "flat.sp", "my test circuit title line\n" + joined(body, 2, 9, "\n") + ".end\n"));
    CHECK(is_same(match(cell(reader, "flat"))), "flat netlist without .subckt");
  }
  {
    const std::string inv = ".subckt cell a z vdd vss\nm1 z a vss vss nch\nm2 z a vdd vdd pch\n.ends\n";
    const auto top = [](const std::string& name) {
      return ".subckt " + name + " a z vdd vss\nx1 a z vdd vss cell\n.ends\n";
    };
    SpiceReader reader;
    reader.read_file(save(folder / "one.sp", inv + top("top1")));
    reader.read_file(save(folder / "two.sp", replaced(inv, "m1 z a", "m0 z vdd q vss nch\nm1 q a") + top("top2")));
    CHECK_EQUAL(cell(reader, "top1").devices.size(), 2u);
    CHECK_EQUAL(cell(reader, "top2").devices.size(), 3u, "each file uses its own cell");
    CHECK_EQUAL(reader.notes().size(), 1u, "defined twice");
    int called = 0;
    for (const SpiceReader::Cell& c : reader.cells()) called += c.called;
    CHECK_EQUAL(called, 2);
  }
  {
    SpiceReader reader;
    reader.read_file(save(folder / "loop.sp", ".include loop.sp\n.include missing.sp\n.subckt a x\nx1 x b\n.ends\n"
                                              ".subckt b x\nx1 x a\nm1 x x x x nch\n"));
    CHECK_EQUAL(cell(reader, "a").devices.size(), 1u, "a cell that calls itself");
    CHECK_EQUAL(reader.notes().size(), 3u, "include file not found, no .ends, calls itself");
  }
  bool thrown = false;
  try {
    SpiceReader().read_file((folder / "missing.sp").string());
  } catch (const std::runtime_error&) {
    thrown = true;
  }
  CHECK(thrown);
  std::filesystem::remove_all(folder);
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
)", "t");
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

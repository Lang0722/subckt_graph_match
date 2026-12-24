// netlist-db and the matcher together. What the small reader understands as well has to give the same circuit with both.
#include "sgm/netlist_db.h"

#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <thread>

#include "check.h"
#include "circuits.h"
#include "spellings.h"
#include "text.h"

using namespace sgm;
using check::described;
using check::ScratchFolder;

namespace {

/// A netlist that netlist-db has read. It must not move, because its parts point to each other.
struct Input {
  explicit Input(const std::string& path) : deck(spice::parse_deck({path})), netlist(spice::build_netlist(deck, 0)) {}
  Input(const Input&) = delete;
  Input& operator=(const Input&) = delete;

  const spice::Deck deck;
  const spice::Netlist netlist;
};

Circuit cell(const NetlistDbReader& reader, const Input& in, const std::string& name) {
  for (const NetlistDbReader::Cell& c : reader.cells(in.deck, 0)) {
    if (lower(c.name) == name) return reader.flatten(in.netlist, c);
  }
  CHECK(false, "no cell " + name);
  return {};
}

/// The cell "t" of a netlist.
Circuit read(const std::string& text, const NetlistDbReader& reader = NetlistDbReader()) {
  const ScratchFolder folder;
  return cell(reader, Input(folder.save("test.sp", text)), "t");
}

template <class Error, class F>
bool throws(const F& f) {
  try {
    f();
  } catch (const Error&) {
    return true;
  }
  return false;
}

std::string joined(const std::vector<std::string>& lines) {
  std::string out;
  for (const std::string& line : lines) out += line + "\n";
  return out;
}

}  // namespace

TEST("netlist-db: unusual spellings of one circuit") {
  for (const auto& [about, text] : check::spellings()) CHECK(check::is_reference(read(text)), about);
  for (const auto& [about, text] : check::changed_spellings()) CHECK(!check::is_reference(read(text)), about);
}

TEST("netlist-db: the same circuits as with the small reader") {
  const std::vector<std::string> library = {SGM_DEMO "cells/cells.sp"};
  const NetlistDbReader reader({}, library);
  std::size_t circuits = 0;
  for (const char* const folder : {SGM_DEMO "examples", SGM_DEMO "candidates", SGM_DEMO "cells", SGM_CIRCUITS}) {
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
      const std::string file = entry.path().string();
      SpiceReader small;
      small.read_file(file);
      const std::vector<SpiceReader::Cell> cells = small.cells();
      for (const std::string& path : library) small.read_file(path);

      const Input in(file);
      const std::vector<NetlistDbReader::Cell> theirs = reader.cells(in.deck, 0);
      CHECK_EQUAL(theirs.size(), cells.size(), file);
      for (std::size_t i = 0; i < std::min(cells.size(), theirs.size()); ++i, ++circuits) {
        CHECK_EQUAL(theirs[i].source, cells[i].source);
        CHECK_EQUAL(described(theirs[i]), described(cells[i]), file);
        const Circuit c = reader.flatten(in.netlist, theirs[i]);
        CHECK_EQUAL(c.name, cells[i].name);
        CHECK_EQUAL(described(c), described(small.flatten(i)), cells[i].source);
      }
    }
  }
  CHECK(circuits > 200, check::show(circuits));
  CHECK_EQUAL(joined(reader.notes()), "");
  CHECK_EQUAL(joined(reader.undefined()), "");
}

TEST("netlist-db: which circuits are in a file") {
  const ScratchFolder folder;
  folder.save("cells.inc", check::kIncluded);
  const NetlistDbReader reader;
  for (const auto& [about, text, want] : check::files_with_cells()) {
    const Input in(folder.save("main.sp", text));
    std::string got, again;
    for (const auto& c : reader.cells(in.deck, 0)) got += described(c) + "\n";
    CHECK_EQUAL(got, want, about);

    // Without the cells of the include file, the rest stays as it is. A file that only stands for them has no rest.
    std::string rest;
    for (const auto& c : reader.cells(in.deck, 0)) {
      if (c.source.find("cells.inc") == std::string::npos) rest += described(c) + "\n";
    }
    const auto known = [](const std::string& file) { return file.find("cells.inc") == std::string::npos; };
    for (const auto& c : reader.cells(in.deck, 0, known)) again += described(c) + "\n";
    CHECK_EQUAL(again, rest, about);
  }
}

TEST("netlist-db: values by the rules of HSPICE") {
  CHECK_EQUAL(described(read(R"(* a title
.option scale=1u
.param corner=2 lmin=0.03 twice(x)='2*x'
.model dev.1 pmos level=54 lmin=0 lmax=1u wmin=0 wmax=1u
.model dev.2 pmos level=54 lmin=0 lmax=1u wmin=1u wmax=1
.subckt t a z vdd vss wn=1
.param wp='twice(wn)'
m1 z a vss vss nch w=wn l=lmin m='corner+1'
m2 z a vdd vdd dev w=wp l=lmin
m3 z a vss vss nch 0.06 3
m4 z a vss vss nch w=3
.if (corner == 1)
r1 z a 1k
.elseif (corner == 2)
r2 z a '1k*corner'
.else
r3 z a 1k
.endif
c1 z vss '1p*unknown'
x1 a z vss inner
x2 a z vss inner cc=3f w1='corner*3'
.subckt inner a b c w1=6 cc=1f
m1 a b c c nch w=w1 l=0.06
c1 a c cc
.ends
.ends
)")),
              "ports a vdd vss z\n"
              "c1 cap z vss 0\n"  // not known
              "m1 nmos z a vss vss 100\n"
              "m2 pmos z a vdd vdd 66.6667\n"  // by the card of its bin
              "m3 nmos z a vss vss 50\n"
              "m4 nmos z a vss vss 0\n"
              "r2 res z a 2000\n"
              "x1.c1 cap a vss 1e-15\n"
              "x1.m1 nmos a z vss vss 100\n"
              "x2.c1 cap a vss 3e-15\n"
              "x2.m1 nmos a z vss vss 100");
}

TEST("netlist-db: macro models of a PDK") {
  const std::string text = R"(* a title
.subckt nch_mac d g s b w=1u l=30n nf=1 mult=1
rd d d1 10
main d1 g s b nch w='w*nf' l=l nf=nf m=mult
dd b d1 dio
.ends
.subckt anything d g s b w=1u l=30n
main d g s b pch w=w l=l
.ends
.subckt rppoly a b sub w=1u l=1u
r1 a m 'l/w*50'
r2 m b 'l/w*50'
.ends
.subckt nch_stack d g s b w=1u l=30n
m1 d g n1 b nch w=w l=l
m2 n1 g s b nch w=w l=l
.ends
.subckt t a z vdd vss wn=3u
x1 z a vss vss nch_mac w=2u l=40n m=2
x2 z a vss vss nch_mac w=wn l=30n nf=2 mult=2
x3 z a vdd vdd anything w=1u l=50n
x4 z a vss rppoly w=1u l=4u
x5 z a vss vss nch_stack w=1u l=20n
r1 a x3.main_not_there 1k
c1 a x1.d1 1f
.ends
)";
  const std::string rest =
      "c1 cap a x1.d1 1e-15\n"  // a node inside of a macro model
      "r1 res a x3.main_not_there 1000\n"
      "x1 nmos z a vss vss 100\n"
      "x2 nmos z a vss vss 400\n"  // the values come from the transistor inside
      "x3 pmos z a vdd vdd 20\n";
  CHECK_EQUAL(described(read(text)), "ports a vdd vss z\n" + rest +
                                         "x4 res z a 4\n"
                                         "x5.m1 nmos z a x5.n1 vss 50\n"
                                         "x5.m2 nmos x5.n1 a vss vss 50");
  SpiceOptions options;
  options.models = {{"RPPOLY", "wire"}, {"nch_stack", "block"}};
  CHECK_EQUAL(described(read(text, NetlistDbReader(options))),
              "ports a vdd vss z\n" + rest + "x4 wire z a 0\nx5 nch_stack z a vss vss 1");
}

TEST("netlist-db: ports, grounds and nets that are the same in every cell") {
  CHECK_EQUAL(described(read(R"(* a title
.global vbias
.subckt t a z gnd p vdd
x1 a z inner
x2 a z inner
m1 z a 0 gnd! nch w=1u l=100n
.connect zz p
r1 zz a 1k
r2 vint1 vdd! 1k
.ends
.subckt inner a z
m1 z a n1 vss nch w=1u l=100n
m2 n1 vbias gnd vdd nch w=1u l=100n
r1 z vint1 1k
.ends
)",
                             [] {
                               SpiceOptions options;
                               options.global_nets = {"VINT*"};
                               return NetlistDbReader(options);
                             }())),
              "ports a gnd p vdd z\n"
              "global vbias vdd! vint1 vss\n"
              "m1 nmos z a gnd gnd 10\n"
              "r1 res p a 1000\n"
              "r2 res vint1 vdd! 1000\n"
              "x1.m1 nmos z a x1.n1 vss 10\n"
              "x1.m2 nmos x1.n1 vbias gnd vdd 10\n"
              "x1.r1 res z vint1 1000\n"
              "x2.m1 nmos z a x2.n1 vss 10\n"
              "x2.m2 nmos x2.n1 vbias gnd vdd 10\n"
              "x2.r1 res z vint1 1000");
}

TEST("netlist-db: lines that become closed boxes or are left out") {
  const NetlistDbReader reader;
  CHECK_EQUAL(described(read(R"(* a title
.subckt t a b c d
t1 a b c d z0=50 td=1n
e1 a b vcvs c d 2
g1 a b cur='v(c)*2'
f1 a b v1 3
h1 a b v1 3
v1 a c 0
v2 a c dc 0 ac 1
i1 a b 1m
j1 a b c myjfet
q1 a b c mypnp 3
d1 a b dio 2
l1 a b 1n
l2 c d 1n
k1 l1 l2 0.9
x1 a b nowhere
x2 a b c two
.ends
.subckt two a b
r1 a b 1k
.ends
.model myjfet pjf
)",
                             reader)),
              "ports a b c d\n"
              "d1 diode a b 2\n"
              "e1 vcvs a b c d 1\n"
              "f1 cccs a b 1\n"
              "g1 vccs a b 1\n"
              "h1 ccvs a b 1\n"
              "i1 isource a b 1\n"
              "j1 pmos a b c 0\n"
              "l1 ind a b 1e-09\n"
              "l2 ind c d 1e-09\n"
              "q1 pnp a b c 3\n"
              "t1 t_element a b c d 1\n"
              "v1 wire a c 0\n"
              "v2 vsource a c 1\n"
              "x1 nowhere a b 1\n"
              "x2 two a b c 1");
  CHECK_EQUAL(joined(reader.undefined()), "nowhere\n");
  const std::string notes = joined(reader.notes());
  CHECK(contains(notes, "k1"), notes);
  CHECK(contains(notes, "x2"), notes);
}

TEST("netlist-db: cells of a library") {
  const ScratchFolder folder;
  const std::string library = folder.save("library.sp", R"(* cells that the netlists do not define
.param lmin=40n
.global vdd!
.subckt inv a y vdd gnd wn=1u wp='wn*2'
mn y a gnd 0 nch w=wn l=lmin
mp y a vdd vdd pch w=wp l=lmin
xk y keeper
.ends
.subckt keeper a
mk a a vdd! vdd! pch w=1u l=lmin
.ends
.subckt nch_mac d g s b w=1u l=30n
m1 d g s b nch w=w l=l
.ends
.subckt own a b
r1 a b 1
.ends
xbench 1 2 3 4 inv
)");
  const NetlistDbReader reader({}, {library});
  CHECK_EQUAL(described(read(R"(* a title
.param big=4u
.subckt t in out vdd vss
x1 in m vdd vss inv wn=big m=2
x2 m out vdd vss INV wn='big/2' wp=1u
x3 m out vss vss nch_mac w=2u l=40n
x4 in out own
x5 in out vdd inv
.ends
.subckt own a b
c1 a b 1p
.ends
)",
                             reader)),
              "ports in out vdd vss\n"
              "global vdd!\n"
              "x1.mn nmos m in vss vss 200\n"
              "x1.mp pmos m in vdd vdd 400\n"
              "x1.xk.mk pmos m m vdd! vdd! 50\n"
              "x2.mn nmos out m vss vss 50\n"
              "x2.mp pmos out m vdd vdd 25\n"
              "x2.xk.mk pmos out out vdd! vdd! 25\n"
              "x3 nmos m out vss vss 50\n"
              "x4.c1 cap in out 1e-12\n"  // its own cell, not the one in the library
              "x5 inv in out vdd 1");
  CHECK_EQUAL(joined(reader.undefined()), "");
  CHECK_EQUAL(reader.notes().size(), 1u, "x5 does not fit: " + joined(reader.notes()));
  CHECK(throws<std::runtime_error>([&] { NetlistDbReader({}, {folder.path("missing.sp")}); }));
}

TEST("netlist-db: lines of a cell in an include file, and definitions in .if blocks") {
  const ScratchFolder folder;
  folder.save("cells.inc", check::kIncluded);
  folder.save("body.inc", "* the rest of the cell\nx1 n1 z vdd vss inv\nr1 n1 z 1k\n");
  const std::string cell_t = ".subckt nch_like a z vdd vss\n.include body.inc\n.ends\n";
  const NetlistDbReader reader;
  const Input in(folder.save("main.sp", "* a title\n.include cells.inc\n" + cell_t + R"(
.param corner=1
.if (corner == 1)
.subckt t a b
r1 a b 1k
.ends
.else
.subckt t a b
r1 a b 2k
.ends
.endif
)"));
  std::string cells;
  for (const auto& c : reader.cells(in.deck, 0)) cells += described(c) + "\n";
  CHECK_EQUAL(cells, "inv called included\nbuf included\nnch_mac wrapper included\nnch_like\nt\n");
  CHECK_EQUAL(described(cell(reader, in, "nch_like")),
              "ports a vdd vss z\nr1 res n1 z 1000\nx1.m1 nmos z n1 vss vss 33.3333\nx1.m2 pmos z n1 vdd vdd 66.6667");
  const Circuit t = cell(reader, in, "t");
  CHECK_EQUAL(described(t), "ports a b\nr1 res a b 1000");
  CHECK_EQUAL(t.source, folder.path("main.sp") + ":9", "the definition that applies");
}

TEST("netlist-db: what the reader tells") {
  const ScratchFolder folder;
  const auto notes = [&](const std::string& text) {
    const NetlistDbReader reader;
    const Input in(folder.save("main.sp", "* a title\n" + text));
    for (const auto& c : reader.cells(in.deck, 0)) reader.flatten(in.netlist, c);
    return joined(reader.notes());
  };
  folder.save("more.inc", "* the rest of a cell\nm9 a\n");
  const std::string cell = ".subckt t a b\nm1 a b 0 0 nch\n.ends\n";
  CHECK_EQUAL(notes(cell), "");
  const std::pair<std::string, std::string> cases[] = {
      {".include missing.inc\n" + cell, "main.sp:2: include file not found"},
      {".subckt t a b\n.include missing.inc\n.ends\n", "main.sp:3: include file not found"},
      {".subckt t a b\n.include more.inc\n.ends\n", "more.inc:2"},
      {cell + cell, "defined more than once"},
      {".param x=1\n.if (x==2)\n" + cell + ".endif\n", "does not apply"},
      {cell + ".end\n" + cell, "after .end"},
      {".subckt t a b\nm1 a\nm2 a b 0 0 nch\n.ends\n", "main.sp:3"},
      {".subckt t a b\nx1 a b t\nm1 a b vss vss nch\n.ends\n", "main.sp:3"},
      {cell + ".subckt u a b\nx1 a b v\n.ends\n.subckt v a b\nm1 a b vss vss nch\n.ends\n", "v uses vss without a port"},
  };
  for (const auto& [text, want] : cases) CHECK(contains(notes(text), want), want + ": " + notes(text));

  const std::string library = "* a title\n.include missing.inc\n.subckt t a b\nm1 a\n.ends\n";
  const std::string of_library = joined(NetlistDbReader({}, {folder.save("library.sp", library)}).notes());
  CHECK(contains(of_library, "missing.inc") && contains(of_library, "library.sp:4"), of_library);
}

TEST("netlist-db: limits, and files that cannot be read") {
  const ScratchFolder folder;
  std::string text = "* a title\n.subckt c0 a b\nm1 a b 0 0 nch\nm2 b a 0 0 nch\n.ends\n";
  for (int i = 1; i <= 40; ++i) {  // each has twice the devices of the one before
    const std::string n = std::to_string(i), below = std::to_string(i - 1);
    text += ".subckt c" + n + " a b\nx1 a b c" + below + "\nx2 b a c" + below + "\n.ends\n";
  }
  const Input in(folder.save("tree.sp", text));
  SpiceOptions options;
  options.max_devices = 16;
  const NetlistDbReader reader(options);
  CHECK_EQUAL(cell(reader, in, "c3").devices.size(), 16u);
  CHECK(throws<std::length_error>([&] { cell(reader, in, "c4"); }));
  CHECK(throws<std::length_error>([&] { cell(NetlistDbReader(), in, "c40"); }));

  const Input calls(folder.save("calls.sp", "* a title\n.subckt large a b\nx1 a b c40\n.ends\n"
                                            ".subckt small a b\nx1 a b c1\n.ends\n"));
  const NetlistDbReader with_library(options, {folder.path("tree.sp")});
  for (int i = 0; i < 3; ++i) {
    CHECK(throws<std::length_error>([&] { cell(with_library, calls, "large"); }), "a cell of the library is too large");
    CHECK_EQUAL(cell(with_library, calls, "small").devices.size(), 4u, "the library is still in order");
  }

  const spice::Deck missing = spice::parse_deck({folder.path("missing.sp")});
  CHECK(throws<std::runtime_error>([&] { reader.cells(missing, 0); }));
}

TEST("netlist-db: a circuit that the program has elaborated itself") {
  const ScratchFolder folder;
  const Input in(folder.save("chip.sp", R"(* a title
x1 a b inv
x2 b c inv m=2
.subckt inv in out w=1u
m1 out in vss vss nch w=w l=100n
m2 out in vdd vdd pch w='2*w' l=100n
.ends
)"));
  const NetlistDbReader reader;
  spice::Circuit circuit;
  spice::elaborate(in.netlist, {}, circuit);
  const Circuit top = reader.flatten(circuit);
  CHECK_EQUAL(top.name, "");
  CHECK_EQUAL(described(top),
              "ports\nglobal vdd vss\nx1.m1 nmos b a vss vss 10\nx1.m2 pmos b a vdd vdd 20\n"
              "x2.m1 nmos c b vss vss 20\nx2.m2 pmos c b vdd vdd 40");

  spice::ElabOptions options;
  options.subckt = "inv";
  spice::elaborate(in.netlist, options, circuit);
  const Circuit inv = reader.flatten(circuit);
  CHECK_EQUAL(inv.name, "inv");
  CHECK_EQUAL(inv.source, folder.path("chip.sp") + ":4");
  CHECK_EQUAL(described(inv), "ports in out\nglobal vdd vss\nm1 nmos out in vss vss 10\nm2 pmos out in vdd vdd 20");
}

TEST("netlist-db: many threads") {
  const ScratchFolder folder;
  const std::string library = folder.save("library.sp", check::kIncluded);
  std::string text = "* a title\n";
  for (int i = 0; i < 200; ++i) {
    const std::string n = std::to_string(i);
    text += ".subckt c" + n + " a z vdd vss\nx1 a n1 vdd vss inv\nx2 n1 z vdd vss buf\nr1 a z " + n + "k\nx3 a z box" + n +
            "\nx4 a z nch_mac\n.ends\n";
  }
  const Input in(folder.save("main.sp", text));
  const auto run = [&](std::size_t threads) {
    const NetlistDbReader reader({}, {library});
    const std::vector<NetlistDbReader::Cell> cells = reader.cells(in.deck, 0);
    std::vector<std::string> out(cells.size());
    std::vector<std::thread> pool;
    for (std::size_t t = 0; t < threads; ++t) {
      pool.emplace_back([&, t] {
        for (std::size_t i = t; i < cells.size(); i += threads) out[i] = described(reader.flatten(in.netlist, cells[i]));
      });
    }
    for (std::thread& t : pool) t.join();
    return joined(out) + joined(reader.notes()) + joined(reader.undefined());
  };
  const std::string alone = run(1);
  CHECK(contains(alone, "x2.x2.m1 nmos z x2.n vss vss 33.3333"), alone.substr(0, 2000));
  CHECK(contains(alone, "box199"));
  for (int i = 0; i < 5; ++i) CHECK(run(8) == alone, "the same result with 8 threads");
}

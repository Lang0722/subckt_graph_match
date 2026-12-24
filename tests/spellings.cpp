#include "spellings.h"

#include <fstream>
#include <random>

#include "check.h"
#include "sgm/matcher.h"

namespace check {

const std::string kReference = R"(
.subckt t a b en z vdd vss
m1 z  a  n1 vss nch w=1u l=30n
m2 n1 b  n2 vss nch w=1u l=30n
m3 n2 en vss vss nch w=1u l=30n
m4 z  a  vdd vdd pch w=2u l=30n
m5 z  b  vdd vdd pch w=2u l=30n
r1 z  f  10k
c1 f  vss 20f
.ends
)";

namespace {

const std::vector<Spelling> kSame = {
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

const std::vector<FileWithCells> kFiles = {
    {"a circuit that calls an included cell",
     "* title\n.include cells.inc\n.subckt t a z vdd vss\nx1 a z vdd vss inv\nr1 a z 1k\n.ends\n",
     "inv called included\nbuf included\nnch_mac wrapper included\nt\n"},
    {"nothing but an include file", "* title\n.include cells.inc\n", "inv called\nbuf\nnch_mac wrapper\n"},
    {"a test bench", "* title\n.include cells.inc\nx1 a z vdd vss buf\nvdd vdd 0 1\nc1 z 0 1f\n.tran 1n 9n\n.end\n",
     "inv called\nbuf\nnch_mac wrapper\n"},
    {"two calls outside of any .subckt", "* title\n.include cells.inc\nx1 a n vdd vss buf\nx2 n z vdd vss inv\n",
     "inv called included\nbuf called included\nnch_mac wrapper included\nmain\n"},
    {"a transistor outside of any .subckt", "* title\n.include cells.inc\nx1 z a vss vss nch_mac w=2u l=30n\n",
     "inv called included\nbuf included\nnch_mac called wrapper included\nmain\n"},
    {"a call of something unknown", "* title\nx1 a z somewhere_else\n", "main\n"},
    {"no circuit", "* title\nr1 a z 1k\nc1 z 0 1p\n", ""},
    {"only the first simulation counts",
     "* title\n.subckt t a z\nm1 z a 0 0 nch\n.ends\n.alter\n.subckt t2 a z\nm1 z a 0 0 nch\n.ends\n.end\n", "t\n"},
};

}  // namespace

const std::string kIncluded = R"(* cells
.subckt inv a z vdd vss
m1 z a vss vss nch w=1u l=30n
m2 z a vdd vdd pch w=2u l=30n
.ends
.subckt buf a z vdd vss
x1 a n vdd vss inv
x2 n z vdd vss inv
.ends
.subckt nch_mac d g s b w=1u l=30n
m1 d g s b nch w=w l=l
.ends
)";

const std::vector<FileWithCells>& files_with_cells() { return kFiles; }

std::string described(const sgm::SpiceReader::Cell& cell) {
  return cell.name + (cell.called ? " called" : "") + (cell.wrapper ? " wrapper" : "") +
         (cell.included ? " included" : "");
}

const std::vector<Spelling>& spellings() { return kSame; }

std::vector<Spelling> changed_spellings() {
  std::vector<Spelling> out;
  for (const Change& c : kDifferent) out.push_back({c.name, replaced(kReference, c.from, c.to)});
  return out;
}

bool is_reference(const sgm::Circuit& circuit) {
  sgm::SpiceReader reader;
  reader.read_text(kReference, "reference.sp");
  sgm::Options options;
  options.min_score = 0;
  sgm::Matcher matcher(options);
  matcher.add_example(reader.flatten(0));
  const sgm::Result r = matcher.match(circuit);
  if (r.matches.empty()) return false;
  const sgm::Match& m = r.matches.front();
  return !m.swapped && (m.verdict == sgm::Verdict::identical || m.verdict == sgm::Verdict::equivalent);
}

std::string replaced(std::string text, const std::string& from, const std::string& to) {
  const std::size_t at = text.find(from);
  CHECK(at != std::string::npos, from);
  return at == std::string::npos ? text : text.replace(at, from.size(), to);
}

ScratchFolder::ScratchFolder() {
  std::random_device random;
  do {
    path_ = std::filesystem::temp_directory_path() / ("sgm_test_" + std::to_string(random()));
  } while (!std::filesystem::create_directory(path_));
}
ScratchFolder::~ScratchFolder() {
  std::error_code ignored;
  std::filesystem::remove_all(path_, ignored);
}

std::string ScratchFolder::save(const std::string& name, const std::string& text) const {
  std::ofstream(path_ / name, std::ios::binary) << text;
  return path(name);
}

}  // namespace check

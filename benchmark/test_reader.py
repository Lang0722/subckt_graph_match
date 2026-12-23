#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
test_reader.py - checks that different ways of writing the same HSPICE netlist are read the same way.

    python3 test_reader.py

Every case is an unusual spelling of the reference circuit. The matcher must prove it is the same.
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import subckt_match as sm

REFERENCE = """
.subckt ref a b en z vdd vss
m1 z  a  n1 vss nch w=1u l=30n
m2 n1 b  n2 vss nch w=1u l=30n
m3 n2 en vss vss nch w=1u l=30n
m4 z  a  vdd vdd pch w=2u l=30n
m5 z  b  vdd vdd pch w=2u l=30n
r1 z  f  10k
c1 f  vss 20f
.ends
"""

CASES = {
    'continuation lines, comments, upper case, tabs': """
* a title comment
.SUBCKT T A B EN
*  comment between continuation lines
+ Z VDD
+\tVSS      $ inline comment w=3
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
""",
    'parameters and expressions': """
.param lmin=30n scale=2
.subckt t a b en z vdd vss wn=1u wp='wn * scale'
m1 z a n1 vss nch w=wn l=lmin
m2 n1 b n2 vss nch w='wn*1' l='lmin'
m3 n2 en vss vss nch w="wn" l=lmin
m4 z a vdd vdd pch w='wp' l=lmin
m5 z b vdd vdd pch w=wp l=lmin
r1 z f r='5k*2'
c1 f vss c='10f*scale'
.ends
""",
    'PDK macros, fingers, swapped drain and source, unit resistors': """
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
""",
    'sky130-style names': """
.subckt t A B EN Z VGND VNB VPB VPWR
X0 VPWR A Z VPB sky130_fd_pr__pfet_01v8_hvt w=1e+06u l=150000u
X1 Z B VPWR VPB sky130_fd_pr__pfet_01v8_hvt w=1e+06u l=150000u
X2 Z A n1 VNB sky130_fd_pr__nfet_01v8 w=650000u l=150000u
X3 n1 B n2 VNB sky130_fd_pr__nfet_01v8 w=650000u l=150000u
X4 n2 EN VGND VNB sky130_fd_pr__nfet_01v8 w=650000u l=150000u
X5 Z f VNB sky130_fd_pr__res_high_po_0p35 l=3
X6 f VGND sky130_fd_pr__cap_mim_m3_1 l=2 w=2
.ends
""",
    'transistor macros with unknown names: type taken from the body tie': """
.subckt t a b en z vdd vss
xm1 z a n1 vss ehvt_a_mac l=30n w=1u
xm2 n1 b n2 vss ehvt_a_mac l=30n w=1u
xm3 n2 en vss vss ehvt_a_mac l=30n w=1u
xm4 z a vdd vdd ehvt_b_mac l=30n w=2u
xm5 z b vdd vdd ehvt_b_mac l=30n w=2u
r1 z f 10k
c1 f vss 20f
.ends
""",
    'three-terminal MOS with positional L W, .model cards': """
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
""",
    'CDL style: slash before the cell name, $[model], *.PININFO': """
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
""",
    'hierarchy, global supplies, nested definition, .macro': """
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
""",
    'bus names, zero-ohm links, 0 V source, .connect': """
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
""",
    'dummies, decaps, antenna diodes, MOS capacitor': """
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
""",
    'stack drawn in another order and split into two finger stacks': """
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
""",
    'supplies without telling names': """
.subckt t p1 p2 p3 p4 p5 p6
m1 p4 p1 n1 p6 nch w=1u l=30n
m2 n1 p2 n2 p6 nch w=1u l=30n
m3 n2 p3 p6 p6 nch w=1u l=30n
m4 p4 p1 p5 p5 pch w=2u l=30n
m5 p4 p2 p5 p5 pch w=2u l=30n
r1 p4 f 10k
c1 f p6 20f
.ends
""",
}

DIFFERENT = {
    'one gate moved': ('m3 n2 en vss', 'm3 n2 b vss'),
    'one PMOS turned into an NMOS': ('vdd vdd pch w=2u l=30n\nr1', 'vdd vss nch w=2u l=30n\nr1'),
    'one PMOS tied to another net': ('m5 z  b  vdd', 'm5 n1 b  vdd'),
    'capacitor on the other side of the resistor': ('c1 f  vss', 'c1 z  vss'),
    'one transistor missing': ('m5 z  b  vdd vdd pch w=2u l=30n\n', ''),
}


def circuit(text, name, cfg=None):
    cfg = cfg or sm.Config()
    lib = sm.Netlist(cfg)
    lib.read_text(text, name + '.sp')
    return sm.build_circuit(lib.by_name[name], lib), lib


def main():
    ref, _ = circuit(REFERENCE, 'ref')
    failed = 0

    def report(ok, text, detail=''):
        print('%s  %s%s' % ('ok  ' if ok else 'FAIL', text, '' if ok else '   -> ' + detail))
        return not ok

    for title, text in CASES.items():
        c, lib = circuit(text, 't')
        m = sm.compare(ref, c, lib.cfg)
        failed += report(m.verdict in sm.PROVEN_SAME and not m.swapped, title, '%s %.1f %s %s %s' % (
            m.verdict, m.score, m.extra, m.missing, m.rewired))
    for title, (old, new) in DIFFERENT.items():
        assert old in REFERENCE, title
        c, lib = circuit(REFERENCE.replace(old, new), 'ref')
        m = sm.compare(ref, c, lib.cfg)
        failed += report(m.verdict not in sm.PROVEN_SAME, 'told apart: ' + title, m.verdict)

    # numbers and expressions
    env = {'a': '2', 'b': "'a*3'", 'c': '1.5k'}
    for text, want in (('10u', 1e-5), ('1.5meg', 1.5e6), ("'a+b'", 8.0), ("'c/1k'", 1.5), ('2e-9', 2e-9),
                       ("'max(a,5)*2u'", 1e-5), ('.5n', 5e-10), ("'unknown*2'", None), ("'a^3'", 8.0)):
        got = sm.number(text, env)
        failed += report(got is None if want is None else got is not None and abs(got - want) < 1e-9 * abs(want),
                         'value of %s' % text, str(got))

    # files: includes, CRLF line ends, a flat netlist, two files with different cells of the same name
    folder = tempfile.mkdtemp()

    def save(name, text):
        with open(os.path.join(folder, name), 'wb') as f:
            f.write(text.encode('utf-8'))
        return os.path.join(folder, name)

    body = REFERENCE.split('\n')
    save('pulldown.inc', '* raw device lines, no .subckt around them\r\n' + '\r\n'.join(body[2:5]) + '\r\n')
    path = save('main.sp', '\r\n'.join(['\ufeff.subckt t a b en z vdd vss', ".include 'pulldown.inc'"] + body[5:]))
    lib = sm.Netlist(sm.Config())
    lib.read_file(path)
    m = sm.compare(ref, sm.build_circuit(lib.by_name['t'], lib), lib.cfg)
    failed += report(m.verdict in sm.PROVEN_SAME, '.include inside a .subckt, Windows line ends', m.verdict)

    flat = save('flat.sp', 'my test circuit title line\n' + '\n'.join(body[2:9]) + '\n.end\n')
    lib = sm.Netlist(sm.Config())
    lib.read_file(flat)
    m = sm.compare(ref, sm.build_circuit(lib.by_name['flat'], lib), lib.cfg)
    failed += report(m.verdict in sm.PROVEN_SAME, 'flat netlist without .subckt', m.verdict)

    inv = '.subckt cell a z vdd vss\nm1 z a vss vss nch\nm2 z a vdd vdd pch\n.ends\n'
    top = '.subckt %s a z vdd vss\nx1 a z vdd vss cell\n.ends\n'
    lib = sm.Netlist(sm.Config())
    lib.read_file(save('one.sp', inv + top % 'top1'))
    lib.read_file(save('two.sp', inv.replace('m1 z a', 'm0 z vdd q vss nch\nm1 q a') + top % 'top2'))
    n1 = sm.build_circuit(lib.by_name['top1'], lib).n_mos
    n2 = sm.build_circuit(lib.by_name['top2'], lib).n_mos
    failed += report((n1, n2) == (2, 3), 'same cell name in two files: each file uses its own', str((n1, n2)))

    print('\n%s' % ('all checks passed' if not failed else '%d checks FAILED' % failed))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())

* Circuits written after the ranking method was fixed. They were only used to test it, not to tune the ranking.
* name: base circuits have no "__"; variants are <base>__<change>; unrelated ones start with none__
.subckt pfd_nand up dn ref fb vdd vss
* NAND-type phase-frequency detector (hand-flattened): 2 input NANDs, 2 SR latches, reset NAND4, output inverters
mr1n a1 ref w1 vss nch
mr2n w1 upb vss vss nch
mr1p a1 ref vdd vdd pch
mr2p a1 upb vdd vdd pch
mf1n a2 fb w2 vss nch
mf2n w2 dnb vss vss nch
mf1p a2 fb vdd vdd pch
mf2p a2 dnb vdd vdd pch
ms1n b1 a1 w3 vss nch
ms2n w3 c1 vss vss nch
ms1p b1 a1 vdd vdd pch
ms2p b1 c1 vdd vdd pch
ms3n c1 b1 w4 vss nch
ms4n w4 rst vss vss nch
ms3p c1 b1 vdd vdd pch
ms4p c1 rst vdd vdd pch
mt1n b2 a2 w5 vss nch
mt2n w5 c2 vss vss nch
mt1p b2 a2 vdd vdd pch
mt2p b2 c2 vdd vdd pch
mt3n c2 b2 w6 vss nch
mt4n w6 rst vss vss nch
mt3p c2 b2 vdd vdd pch
mt4p c2 rst vdd vdd pch
mg1n rst a1 x1 vss nch
mg2n x1 b1 x2 vss nch
mg3n x2 b2 x3 vss nch
mg4n x3 a2 vss vss nch
mg1p rst a1 vdd vdd pch
mg2p rst b1 vdd vdd pch
mg3p rst b2 vdd vdd pch
mg4p rst a2 vdd vdd pch
mu1n upb a1 y1 vss nch
mu2n y1 b1 y2 vss nch
mu3n y2 rst vss vss nch
mu1p upb a1 vdd vdd pch
mu2p upb b1 vdd vdd pch
mu3p upb rst vdd vdd pch
md1n dnb a2 y3 vss nch
md2n y3 b2 y4 vss nch
md3n y4 rst vss vss nch
md1p dnb a2 vdd vdd pch
md2p dnb b2 vdd vdd pch
md3p dnb rst vdd vdd pch
mo1n up upb vss vss nch
mo1p up upb vdd vdd pch
mo2n dn dnb vss vss nch
mo2p dn dnb vdd vdd pch
.ends
.subckt telescopic_ota inp inn out ibias vcn vcp vdd vss
mb ibias ibias vss vss nch
mt t   ibias vss vss nch
m1 a   inp t   vss nch
m2 b   inn t   vss nch
m3 x   vcn a   vss nch
m4 out vcn b   vss nch
m5 x   vcp c   vdd pch
m6 out vcp d   vdd pch
m7 c   x   vdd vdd pch
m8 d   x   vdd vdd pch
.ends
.subckt cml_dlatch clk clkb dp dn qp qn ibias vdd vss
mb  ibias ibias vss vss nch
mt  t   ibias vss vss nch
mc1 s1  clk   t   vss nch
mc2 s2  clkb  t   vss nch
m1  qn  dp    s1  vss nch
m2  qp  dn    s1  vss nch
m3  qn  qp    s2  vss nch
m4  qp  qn    s2  vss nch
r1  vdd qn rpoly 1k
r2  vdd qp rpoly 1k
.ends
.subckt pll_cp upb dn ibias out vdd vss
mb1 ibias ibias vss vss nch
mb2 pb    ibias vss vss nch
mb3 pb    pb    vdd vdd pch
mp1 s1    pb    vdd vdd pch
mp2 out   upb   s1  vdd pch
mn1 s2    ibias vss vss nch
mn2 out   dn    s2  vss nch
.ends
.subckt por_pulse vdd vss porb
* RC power-on reset with Schmitt buffer
r1 vdd a rpoly 500k
c1 a vss mim 2p
mp1 x1 a vdd vdd pch
mp2 y  a x1 vdd pch
mp3 vss y x1 vdd pch
mn1 x2 a vss vss nch
mn2 y  a x2 vss nch
mn3 vdd y x2 vss nch
mi1 porb y vss vss nch
mi2 porb y vdd vdd pch
md1 a vss vdd vdd pch
.ends
.subckt mux4_tree d0 d1 d2 d3 s0 s1 z vdd vss
min0 s0b s0 vss vss nch
mip0 s0b s0 vdd vdd pch
min1 s1b s1 vss vss nch
mip1 s1b s1 vdd vdd pch
m0n d0 s0b a vss nch
m0p d0 s0  a vdd pch
m1n d1 s0  a vss nch
m1p d1 s0b a vdd pch
m2n d2 s0b b vss nch
m2p d2 s0  b vdd pch
m3n d3 s0  b vss nch
m3p d3 s0b b vdd pch
m4n a s1b y vss nch
m4p a s1  y vdd pch
m5n b s1  y vss nch
m5p b s1b y vdd pch
mb1n yb y vss vss nch
mb1p yb y vdd vdd pch
mb2n z yb vss vss nch
mb2p z yb vdd vdd pch
.ends
.subckt oai21_bank a b c z vdd vss
mn1 z  c n1 vss nch
mn2 n1 a vss vss nch
mn3 n1 b vss vss nch
mp1 p1 a vdd vdd pch
mp2 z  b p1 vdd pch
mp3 z  c vdd vdd pch
.ends
.subckt duty_corrector clkp clkn vcp vcn outp outn vdd vss
* current-steering duty adjuster with cross-coupled output latch
mt1 t vcp vss vss nch
mt2 t vcn vss vss nch
m1 op clkp t vss nch
m2 on clkn t vss nch
mp1 op op vdd vdd pch
mp2 on on vdd vdd pch
mp3 op on vdd vdd pch
mp4 on op vdd vdd pch
mi1n outp op vss vss nch
mi1p outp op vdd vdd pch
mi2n outn on vss vss nch
mi2p outn on vdd vdd pch
ml1n outp outn vss vss nch
ml1p outp outn vdd vdd pch
ml2n outn outp vss vss nch
ml2p outn outp vdd vdd pch
.ends
.subckt pfd_nand__delayed_reset up dn ref fb vdd vss
mr1n a1 ref w1 vss nch
mr2n w1 upb vss vss nch
mr1p a1 ref vdd vdd pch
mr2p a1 upb vdd vdd pch
mf1n a2 fb w2 vss nch
mf2n w2 dnb vss vss nch
mf1p a2 fb vdd vdd pch
mf2p a2 dnb vdd vdd pch
ms1n b1 a1 w3 vss nch
ms2n w3 c1 vss vss nch
ms1p b1 a1 vdd vdd pch
ms2p b1 c1 vdd vdd pch
ms3n c1 b1 w4 vss nch
ms4n w4 rst vss vss nch
ms3p c1 b1 vdd vdd pch
ms4p c1 rst vdd vdd pch
mt1n b2 a2 w5 vss nch
mt2n w5 c2 vss vss nch
mt1p b2 a2 vdd vdd pch
mt2p b2 c2 vdd vdd pch
mt3n c2 b2 w6 vss nch
mt4n w6 rst vss vss nch
mt3p c2 b2 vdd vdd pch
mt4p c2 rst vdd vdd pch
mg1n r0 a1 x1 vss nch
mg2n x1 b1 x2 vss nch
mg3n x2 b2 x3 vss nch
mg4n x3 a2 vss vss nch
mg1p r0 a1 vdd vdd pch
mg2p r0 b1 vdd vdd pch
mg3p r0 b2 vdd vdd pch
mg4p r0 a2 vdd vdd pch
mdl1n r1 r0 vss vss nch
mdl1p r1 r0 vdd vdd pch
mdl2n rst r1 vss vss nch
mdl2p rst r1 vdd vdd pch
mu1n upb a1 y1 vss nch
mu2n y1 b1 y2 vss nch
mu3n y2 rst vss vss nch
mu1p upb a1 vdd vdd pch
mu2p upb b1 vdd vdd pch
mu3p upb rst vdd vdd pch
md1n dnb a2 y3 vss nch
md2n y3 b2 y4 vss nch
md3n y4 rst vss vss nch
md1p dnb a2 vdd vdd pch
md2p dnb b2 vdd vdd pch
md3p dnb rst vdd vdd pch
mo1n up upb vss vss nch
mo1p up upb vdd vdd pch
mo2n dn dnb vss vss nch
mo2p dn dnb vdd vdd pch
.ends
.subckt telescopic_ota__fully_differential inp inn outp outn ibias vcn vcp vcmfb vdd vss
mb ibias ibias vss vss nch
mt t   ibias vss vss nch
m1 a   inp t   vss nch
m2 b   inn t   vss nch
m3 outn vcn a  vss nch
m4 outp vcn b  vss nch
m5 outn vcp c  vdd pch
m6 outp vcp d  vdd pch
m7 c   vcmfb vdd vdd pch
m8 d   vcmfb vdd vdd pch
.ends
.subckt telescopic_ota__second_stage inp inn out ibias vcn vcp vdd vss
mb ibias ibias vss vss nch
mt t   ibias vss vss nch
m1 a   inp t   vss nch
m2 b   inn t   vss nch
m3 x   vcn a   vss nch
m4 y   vcn b   vss nch
m5 x   vcp c   vdd pch
m6 y   vcp d   vdd pch
m7 c   x   vdd vdd pch
m8 d   x   vdd vdd pch
m9 out y   vdd vdd pch
m10 out ibias vss vss nch
cc y out mim 1p
.ends
.subckt cml_dlatch__pmos_loads clk clkb dp dn qp qn ibias vb vdd vss
mb  ibias ibias vss vss nch
mt  t   ibias vss vss nch
mc1 s1  clk   t   vss nch
mc2 s2  clkb  t   vss nch
m1  qn  dp    s1  vss nch
m2  qp  dn    s1  vss nch
m3  qn  qp    s2  vss nch
m4  qp  qn    s2  vss nch
ml1 qn  vb    vdd vdd pch
ml2 qp  vb    vdd vdd pch
.ends
.subckt cml_dlatch__reset clk clkb rst dp dn qp qn ibias vdd vss
mb  ibias ibias vss vss nch
mt  t   ibias vss vss nch
mc1 s1  clk   t   vss nch
mc2 s2  clkb  t   vss nch
m1  qn  dp    s1  vss nch
m2  qp  dn    s1  vss nch
m3  qn  qp    s2  vss nch
m4  qp  qn    s2  vss nch
mr  qp  rst   vss vss nch
r1  vdd qn rpoly 1k
r2  vdd qp rpoly 1k
.ends
.subckt pll_cp__dummy_branch up upb dn dnb ibias out vdd vss
mb1 ibias ibias vss vss nch
mb2 pb    ibias vss vss nch
mb3 pb    pb    vdd vdd pch
mp1 s1    pb    vdd vdd pch
mp2 out   upb   s1  vdd pch
mp3 dmy   up    s1  vdd pch
mn1 s2    ibias vss vss nch
mn2 out   dn    s2  vss nch
mn3 dmy   dnb   s2  vss nch
.ends
.subckt pll_cp__cascoded upb dn ibias vcn vcp out vdd vss
mb1 ibias ibias vss vss nch
mb2 pb    ibias vss vss nch
mb3 pb    pb    vdd vdd pch
mp1 s1    pb    vdd vdd pch
mpc s3    vcp   s1  vdd pch
mp2 out   upb   s3  vdd pch
mn1 s2    ibias vss vss nch
mnc s4    vcn   s2  vss nch
mn2 out   dn    s4  vss nch
.ends
.subckt por_pulse__two_inverters vdd vss por porb
r1 vdd a rpoly 500k
c1 a vss mim 2p
mp1 x1 a vdd vdd pch
mp2 y  a x1 vdd pch
mp3 vss y x1 vdd pch
mn1 x2 a vss vss nch
mn2 y  a x2 vss nch
mn3 vdd y x2 vss nch
mi1 porb y vss vss nch
mi2 porb y vdd vdd pch
mi3 por porb vss vss nch
mi4 por porb vdd vdd pch
.ends
.subckt mux4_tree__inverted_output d0 d1 d2 d3 s0 s1 z vdd vss
min0 s0b s0 vss vss nch
mip0 s0b s0 vdd vdd pch
min1 s1b s1 vss vss nch
mip1 s1b s1 vdd vdd pch
m0n d0 s0b a vss nch
m0p d0 s0  a vdd pch
m1n d1 s0  a vss nch
m1p d1 s0b a vdd pch
m2n d2 s0b b vss nch
m2p d2 s0  b vdd pch
m3n d3 s0  b vss nch
m3p d3 s0b b vdd pch
m4n a s1b y vss nch
m4p a s1  y vdd pch
m5n b s1  y vss nch
m5p b s1b y vdd pch
mb1n z y vss vss nch
mb1p z y vdd vdd pch
.ends
.subckt mux4_tree__nmos_only_with_keeper d0 d1 d2 d3 s0 s1 z vdd vss
min0 s0b s0 vss vss nch
mip0 s0b s0 vdd vdd pch
min1 s1b s1 vss vss nch
mip1 s1b s1 vdd vdd pch
m0n d0 s0b a vss nch
m1n d1 s0  a vss nch
m2n d2 s0b b vss nch
m3n d3 s0  b vss nch
m4n a s1b y vss nch
m5n b s1  y vss nch
mk  y z vdd vdd pch
mb1n z y vss vss nch
mb1p z y vdd vdd pch
.ends
.subckt oai21_bank__buffered a b c z vdd vss
mn1 y  c n1 vss nch
mn2 n1 a vss vss nch
mn3 n1 b vss vss nch
mp1 p1 a vdd vdd pch
mp2 y  b p1 vdd pch
mp3 y  c vdd vdd pch
mo1 z y vss vss nch
mo2 z y vdd vdd pch
.ends
.subckt duty_corrector__enable clkp clkn vcp vcn en enb outp outn vdd vss
mt1 t vcp f vss nch
mt2 t vcn f vss nch
me  f en vss vss nch
m1 op clkp t vss nch
m2 on clkn t vss nch
mp1 op op vdd vdd pch
mp2 on on vdd vdd pch
mp3 op on vdd vdd pch
mp4 on op vdd vdd pch
mi1n outp op vss vss nch
mi1p outp op vdd vdd pch
mi2n outn on vss vss nch
mi2p outn on vdd vdd pch
ml1n outp outn vss vss nch
ml1p outp outn vdd vdd pch
ml2n outn outp vss vss nch
ml2p outn outp vdd vdd pch
mpd outn enb vss vss nch
.ends
.subckt duty_corrector__no_latch clkp clkn vcp vcn outp outn vdd vss
mt1 t vcp vss vss nch
mt2 t vcn vss vss nch
m1 op clkp t vss nch
m2 on clkn t vss nch
mp1 op op vdd vdd pch
mp2 on on vdd vdd pch
mp3 op on vdd vdd pch
mp4 on op vdd vdd pch
mi1n outp op vss vss nch
mi1p outp op vdd vdd pch
mi2n outn on vss vss nch
mi2p outn on vdd vdd pch
.ends
.subckt none__rom_column wl0 wl1 wl2 wl3 bl pre vdd vss
m0 bl wl0 vss vss nch
m1 bl wl1 vss vss nch
m2 bl wl2 vss vss nch
m3 bl wl3 vss vss nch
mp bl pre vdd vdd pch
.ends
.subckt none__carry_lookahead g0 p0 g1 p1 cin c2 vdd vss
mn1 y g1 vss vss nch
mn2 y p1 a vss nch
mn3 a g0 vss vss nch
mn4 a p0 b vss nch
mn5 b cin vss vss nch
mp1 e g1 vdd vdd pch
mp2 y p1 e vdd pch
mp3 f g0 e vdd pch
mp4 y p0 f vdd pch
mp5 y cin f vdd pch
mo1 c2 y vss vss nch
mo2 c2 y vdd vdd pch
.ends
.subckt none__lna rfin rfout vb vdd vss
m1 x rfin vss vss nch
m2 rfout vb x vss nch
r1 vdd rfout rpoly 300
c1 rfout rfin mim 50f
.ends
.subckt none__temp_sensor ptat vdd vss
m1 a a vdd vdd pch
m2 b a vdd vdd pch
m3 ptat a vdd vdd pch
q1 vss vss a1 pnp5
q2 vss vss b1 pnp5
r1 a a1 rpoly 10k
r2 b b1 rpoly 50k
r3 ptat vss rpoly 100k
.ends
.subckt none__sample_hold in ck ckb out vdd vss
m1 in ck h vss nch
m2 in ckb h vdd pch
c1 h vss mim 200f
m3 h ckb h vss nch
.ends
.subckt none__inverter_x a z vdd vss
m1 z a vss vss nch
m2 z a vdd vdd pch
.ends
.subckt none__sr_latch_nor s r q qb vdd vss
m1 q r vss vss nch
m2 q qb vss vss nch
m3 p1 r vdd vdd pch
m4 q qb p1 vdd pch
m5 qb s vss vss nch
m6 qb q vss vss nch
m7 p2 s vdd vdd pch
m8 qb q p2 vdd pch
.ends
.subckt none__nand2_x a b z vdd vss
m1 z a w vss nch
m2 w b vss vss nch
m3 z a vdd vdd pch
m4 z b vdd vdd pch
.ends
.subckt none__nor2_x a b z vdd vss
m1 z a vss vss nch
m2 z b vss vss nch
m3 w a vdd vdd pch
m4 z b w vdd pch
.ends
.subckt none__tgate a b en vdd vss
m1 enb en vss vss nch
m2 enb en vdd vdd pch
m3 a en b vss nch
m4 a enb b vdd pch
.ends
.subckt none__buffer_x a z vdd vss
m1 y a vss vss nch
m2 y a vdd vdd pch
m3 z y vss vss nch
m4 z y vdd vdd pch
.ends
.subckt none__current_mirror iin iout vss
m1 iin iin vss vss nch
m2 iout iin vss vss nch
.ends

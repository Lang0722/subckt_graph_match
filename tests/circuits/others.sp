* Circuits that match none of the examples: other__<what it is>

.subckt other__cml_buffer inp inn outp outn ibias vdd vss
mt t    ibias vss vss nch
m1 outn inp   t   vss nch
m2 outp inn   t   vss nch
r1 vdd  outn  rpoly 500
r2 vdd  outp  rpoly 500
.ends

.subckt other__nand4 a b c d z vdd vss
mn1 z  a n1  vss nch
mn2 n1 b n2  vss nch
mn3 n2 c n3  vss nch
mn4 n3 d vss vss nch
mp1 z  a vdd vdd pch
mp2 z  b vdd vdd pch
mp3 z  c vdd vdd pch
mp4 z  d vdd vdd pch
.ends

.subckt other__aoi22 a b c d z vdd vss
mn1 z  a n1  vss nch
mn2 n1 b vss vss nch
mn3 z  c n2  vss nch
mn4 n2 d vss vss nch
mp1 p1 a vdd vdd pch
mp2 p1 b vdd vdd pch
mp3 z  c p1  vdd pch
mp4 z  d p1  vdd pch
.ends

.subckt other__tg_mux2 a b s z vdd vss
min sb s  vss vss nch
mip sb s  vdd vdd pch
m1n a  sb y   vss nch
m1p a  s  y   vdd pch
m2n b  s  y   vss nch
m2p b  sb y   vdd pch
mon yb y  vss vss nch
mop yb y  vdd vdd pch
mqn z  yb vss vss nch
mqp z  yb vdd vdd pch
.ends

.subckt other__full_adder_mirror a b ci s co vdd vss
mp1  p1  a   vdd vdd pch
mp2  p1  b   vdd vdd pch
mp3  cob ci  p1  vdd pch
mp4  p2  a   vdd vdd pch
mp5  cob b   p2  vdd pch
mn1  n1  a   vss vss nch
mn2  n1  b   vss vss nch
mn3  cob ci  n1  vss nch
mn4  n2  a   vss vss nch
mn5  cob b   n2  vss nch
mp6  p3  a   vdd vdd pch
mp7  p3  b   vdd vdd pch
mp8  p3  ci  vdd vdd pch
mp9  sb  cob p3  vdd pch
mp10 p4  a   vdd vdd pch
mp11 p5  b   p4  vdd pch
mp12 sb  ci  p5  vdd pch
mn6  n3  a   vss vss nch
mn7  n3  b   vss vss nch
mn8  n3  ci  vss vss nch
mn9  sb  cob n3  vss nch
mn10 n4  a   vss vss nch
mn11 n5  b   n4  vss nch
mn12 sb  ci  n5  vss nch
mp13 co  cob vdd vdd pch
mn13 co  cob vss vss nch
mp14 s   sb  vdd vdd pch
mn14 s   sb  vss vss nch
.ends

.subckt other__delay_chain8 in out vdd vss
mn1 a1 in vss vss nch
mp1 a1 in vdd vdd pch
mn2 a2 a1 vss vss nch
mp2 a2 a1 vdd vdd pch
mn3 a3 a2 vss vss nch
mp3 a3 a2 vdd vdd pch
mn4 a4 a3 vss vss nch
mp4 a4 a3 vdd vdd pch
mn5 a5 a4 vss vss nch
mp5 a5 a4 vdd vdd pch
mn6 a6 a5 vss vss nch
mp6 a6 a5 vdd vdd pch
mn7 a7 a6 vss vss nch
mp7 a7 a6 vdd vdd pch
mn8 out a7 vss vss nch
mp8 out a7 vdd vdd pch
.ends

.subckt other__decoder2to4 a0 a1 y0 y1 y2 y3 vdd vss
mi0n b0 a0 vss vss nch
mi0p b0 a0 vdd vdd pch
mi1n b1 a1 vss vss nch
mi1p b1 a1 vdd vdd pch
m0a z0 b0 k0  vss nch
m0b k0 b1 vss vss nch
m0c z0 b0 vdd vdd pch
m0d z0 b1 vdd vdd pch
m1a z1 a0 k1  vss nch
m1b k1 b1 vss vss nch
m1c z1 a0 vdd vdd pch
m1d z1 b1 vdd vdd pch
m2a z2 b0 k2  vss nch
m2b k2 a1 vss vss nch
m2c z2 b0 vdd vdd pch
m2d z2 a1 vdd vdd pch
m3a z3 a0 k3  vss nch
m3b k3 a1 vss vss nch
m3c z3 a0 vdd vdd pch
m3d z3 a1 vdd vdd pch
mo0n y0 z0 vss vss nch
mo0p y0 z0 vdd vdd pch
mo1n y1 z1 vss vss nch
mo1p y1 z1 vdd vdd pch
mo2n y2 z2 vss vss nch
mo2p y2 z2 vdd vdd pch
mo3n y3 z3 vss vss nch
mo3p y3 z3 vdd vdd pch
.ends

.subckt other__esd_power_clamp vdd vss
r1  vdd  trg rpoly 200k
mc  vss  trg vss vss nch
mp1 g1   trg vdd vdd pch
mn1 g1   trg vss vss nch
mp2 g2   g1  vdd vdd pch
mn2 g2   g1  vss vss nch
mp3 g3   g2  vdd vdd pch
mn3 g3   g2  vss vss nch
mbig vdd g3  vss vss nch
.ends

.subckt other__rc_filter3 in out vss
r1 in n1  rpoly 10k
c1 n1 vss mim 1p
r2 n1 n2  rpoly 10k
c2 n2 vss mim 1p
r3 n2 out rpoly 10k
c3 out vss mim 1p
.ends

.subckt other__current_dac4 b0 b0b b1 b1b b2 b2b b3 b3b iop ion vbn vcn vss
ma0 x0  vbn vss vss nch
mb0 y0  vcn x0  vss nch
mc0 iop b0  y0  vss nch
md0 ion b0b y0  vss nch
ma1 x1  vbn vss vss nch
mb1 y1  vcn x1  vss nch
mc1 iop b1  y1  vss nch
md1 ion b1b y1  vss nch
ma2 x2  vbn vss vss nch
mb2 y2  vcn x2  vss nch
mc2 iop b2  y2  vss nch
md2 ion b2b y2  vss nch
ma3 x3  vbn vss vss nch
mb3 y3  vcn x3  vss nch
mc3 iop b3  y3  vss nch
md3 ion b3b y3  vss nch
.ends

.subckt other__muller_c a b q vdd vss
mp1 p1 a  vdd vdd pch
mp2 qb b  p1  vdd pch
mn1 qb b  n1  vss nch
mn2 n1 a  vss vss nch
mp3 q  qb vdd vdd pch
mn3 q  qb vss vss nch
mp4 qb q  vdd vdd pch
mn4 qb q  vss vss nch
.ends

.subckt other__source_follower in out ibias vdd vss
mb ibias ibias vss vss nch
m1 vdd  in    out vss nch
m2 out  ibias vss vss nch
.ends

.subckt other__clock_gate en clk gclk vdd vss
mi1n ckb clk vss vss nch
mi1p ckb clk vdd vdd pch
mt1n en  ckb m   vss nch
mt1p en  clk m   vdd pch
mi2n mb  m   vss vss nch
mi2p mb  m   vdd vdd pch
mf1n n1  mb  vss vss nch
mf1p p1  mb  vdd vdd pch
mf2n m   clk n1  vss nch
mf2p m   ckb p1  vdd pch
mqn  q   mb  vss vss nch
mqp  q   mb  vdd vdd pch
ma1  gb  q   k1  vss nch
ma2  k1  clk vss vss nch
ma3  gb  q   vdd vdd pch
ma4  gb  clk vdd vdd pch
mon  gclk gb vss vss nch
mop  gclk gb vdd vdd pch
.ends

.subckt other__gilbert_mixer rfp rfn lop lon ifp ifn ibias vdd vss
mt t   ibias vss vss nch
m1 a   rfp t   vss nch
m2 b   rfn t   vss nch
m3 ifp lop a   vss nch
m4 ifn lon a   vss nch
m5 ifp lon b   vss nch
m6 ifn lop b   vss nch
r1 vdd ifp rpoly 1k
r2 vdd ifn rpoly 1k
.ends

.subckt other__tristate_pad_driver d oe pad vdd vss
mi1n oeb oe vss vss nch
mi1p oeb oe vdd vdd pch
ma1 pg d  k1  vss nch
ma2 k1 oe vss vss nch
ma3 pg d  vdd vdd pch
ma4 pg oe vdd vdd pch
mb1 ng d  vss vss nch
mb2 ng oeb vss vss nch
mb3 k2 oeb vdd vdd pch
mb4 ng d  k2  vdd pch
mup pad pg vdd vdd pch
mdn pad ng vss vss nch
.ends

.subckt other__shunt_feedback_tia in out vdd vss
m1 out in vss vss nch
m2 out in vdd vdd pch
rf in  out rpoly 5k
.ends

.subckt other__resistor_ladder8 vtop vbot t1 t2 t3 t4 t5 t6 t7
r1 vtop t1 rpoly 1k
r2 t1 t2 rpoly 1k
r3 t2 t3 rpoly 1k
r4 t3 t4 rpoly 1k
r5 t4 t5 rpoly 1k
r6 t5 t6 rpoly 1k
r7 t6 t7 rpoly 1k
r8 t7 vbot rpoly 1k
.ends

.subckt other__hysteresis_comparator inp inn out ibias vdd vss
mb ibias ibias vss vss nch
mt t   ibias vss vss nch
m1 x   inp t   vss nch
m2 y   inn t   vss nch
m3 x   x   vdd vdd pch
m4 y   y   vdd vdd pch
m5 x   y   vdd vdd pch
m6 y   x   vdd vdd pch
m7 out y   vdd vdd pch
m8 z   x   vdd vdd pch
m9 z   z   vss vss nch
m10 out z  vss vss nch
.ends

.subckt other__rom_column wl0 wl1 wl2 wl3 bl pre vdd vss
m0 bl wl0 vss vss nch
m1 bl wl1 vss vss nch
m2 bl wl2 vss vss nch
m3 bl wl3 vss vss nch
mp bl pre vdd vdd pch
.ends

.subckt other__carry_lookahead g0 p0 g1 p1 cin c2 vdd vss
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

.subckt other__lna rfin rfout vb vdd vss
m1 x rfin vss vss nch
m2 rfout vb x vss nch
r1 vdd rfout rpoly 300
c1 rfout rfin mim 50f
.ends

.subckt other__temp_sensor ptat vdd vss
m1 a a vdd vdd pch
m2 b a vdd vdd pch
m3 ptat a vdd vdd pch
q1 vss vss a1 pnp5
q2 vss vss b1 pnp5
r1 a a1 rpoly 10k
r2 b b1 rpoly 50k
r3 ptat vss rpoly 100k
.ends

.subckt other__sample_hold in ck ckb out vdd vss
m1 in ck h vss nch
m2 in ckb h vdd pch
c1 h vss mim 200f
m3 h ckb h vss nch
.ends

.subckt other__inverter_x a z vdd vss
m1 z a vss vss nch
m2 z a vdd vdd pch
.ends

.subckt other__sr_latch_nor s r q qb vdd vss
m1 q r vss vss nch
m2 q qb vss vss nch
m3 p1 r vdd vdd pch
m4 q qb p1 vdd pch
m5 qb s vss vss nch
m6 qb q vss vss nch
m7 p2 s vdd vdd pch
m8 qb q p2 vdd pch
.ends

.subckt other__nand2_x a b z vdd vss
m1 z a w vss nch
m2 w b vss vss nch
m3 z a vdd vdd pch
m4 z b vdd vdd pch
.ends

.subckt other__nor2_x a b z vdd vss
m1 z a vss vss nch
m2 z b vss vss nch
m3 w a vdd vdd pch
m4 z b w vdd pch
.ends

.subckt other__tgate a b en vdd vss
m1 enb en vss vss nch
m2 enb en vdd vdd pch
m3 a en b vss nch
m4 a enb b vdd pch
.ends

.subckt other__buffer_x a z vdd vss
m1 y a vss vss nch
m2 y a vdd vdd pch
m3 z y vss vss nch
m4 z y vdd vdd pch
.ends

.subckt other__current_mirror iin iout vss
m1 iin iin vss vss nch
m2 iout iin vss vss nch
.ends

* Other wiring, but the same function as an example: samefunc__<example>__<what it is>

.subckt samefunc__xor2__transmission_gate a b z vdd vss
mi1n an a  vss vss nch
mi1p an a  vdd vdd pch
mi2n bn b  vss vss nch
mi2p bn b  vdd vdd pch
mt1n a  bn z   vss nch
mt1p a  b  z   vdd pch
mt2n an b  z   vss nch
mt2p an bn z   vdd pch
.ends

.subckt samefunc__dff_tg__c2mos d clk q vdd vss
mcn ckb clk vss vss nch
mcp ckb clk vdd vdd pch
mp1 a   d   vdd vdd pch
mp2 x   clk a   vdd pch
mn1 x   ckb b   vss nch
mn2 b   d   vss vss nch
mp3 e   x   vdd vdd pch
mp4 q   ckb e   vdd pch
mn3 q   clk f   vss nch
mn4 f   x   vss vss nch
.ends

.subckt samefunc__ls_dcvs__current_mirror in out vddl vddh vss
mi1n inb in  vss  vss  nch
mi1p inb in  vddl vddl pch
mn1  a   in  vss  vss  nch_25
mn2  b   inb vss  vss  nch_25
mp1  a   a   vddh vddh pch_25
mp2  b   a   vddh vddh pch_25
mo1  out b   vss  vss  nch_25
mo2  out b   vddh vddh pch_25
.ends

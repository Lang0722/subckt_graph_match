* The examples of the benchmark: common analog, memory and logic cells.

* ---------------------------------------------------------------- comparators and sense amps
.subckt strongarm_sa clk inp inn outp outn vdd vss
* StrongARM latch comparator, precharged on outputs and internal nodes
mtail tail clk  vss  vss nch w=4u   l=30n
minp  x    inp  tail vss nch w=2u   l=30n
minn  y    inn  tail vss nch w=2u   l=30n
mn1   outn outp x    vss nch w=1.5u l=30n
mn2   outp outn y    vss nch w=1.5u l=30n
mp1   outn outp vdd  vdd pch w=1u   l=30n
mp2   outp outn vdd  vdd pch w=1u   l=30n
mpc1  outn clk  vdd  vdd pch w=1u   l=30n
mpc2  outp clk  vdd  vdd pch w=1u   l=30n
mpc3  x    clk  vdd  vdd pch w=0.5u l=30n
mpc4  y    clk  vdd  vdd pch w=0.5u l=30n
.ends

.subckt double_tail_sa clk clkb inp inn outp outn vdd vss
* Double-tail comparator: input stage plus separate latch stage
mt1  t1   clk  vss vss nch w=4u   l=30n
mi1  dn   inp  t1  vss nch w=2u   l=30n
mi2  dp   inn  t1  vss nch w=2u   l=30n
mpr1 dn   clk  vdd vdd pch w=1u   l=30n
mpr2 dp   clk  vdd vdd pch w=1u   l=30n
mt2  t2   clkb vdd vdd pch w=6u   l=30n
mlp1 outn outp t2  vdd pch w=2u   l=30n
mlp2 outp outn t2  vdd pch w=2u   l=30n
mln1 outn outp vss vss nch w=1u   l=30n
mln2 outp outn vss vss nch w=1u   l=30n
mr1  outn dn   vss vss nch w=1u   l=30n
mr2  outp dp   vss vss nch w=1u   l=30n
.ends

.subckt dram_blsa bl blb eq csl io iob san sap vblp vbb vpp
* DRAM bit-line sense amplifier: latch, equalise/precharge, column select
mn1  bl  blb san  vbb nch w=0.5u l=60n
mn2  blb bl  san  vbb nch w=0.5u l=60n
mp1  bl  blb sap  vpp pch w=0.4u l=60n
mp2  blb bl  sap  vpp pch w=0.4u l=60n
meq  bl  eq  blb  vbb nch w=0.3u l=50n
mpc1 bl  eq  vblp vbb nch w=0.3u l=50n
mpc2 blb eq  vblp vbb nch w=0.3u l=50n
mcs1 io  csl bl   vbb nch w=0.4u l=50n
mcs2 iob csl blb  vbb nch w=0.4u l=50n
.ends

* ---------------------------------------------------------------- memory cells and row circuits
.subckt sram_6t bl blb wl vdd vss
* 6T SRAM bit cell
mpu1 q   qb vdd vdd pch w=0.08u l=30n
mpu2 qb  q  vdd vdd pch w=0.08u l=30n
mpd1 q   qb vss vss nch w=0.2u  l=30n
mpd2 qb  q  vss vss nch w=0.2u  l=30n
mpg1 bl  wl q   vss nch w=0.12u l=30n
mpg2 blb wl qb  vss nch w=0.12u l=30n
.ends

.subckt swd_3t mwlb px pxb wl vpp vbb
* DRAM sub-word-line driver
mp1 wl mwlb px  vpp pch w=1u   l=80n
mn1 wl mwlb vbb vbb nch w=0.5u l=80n
mn2 wl pxb  vbb vbb nch w=0.3u l=80n
.ends

* ---------------------------------------------------------------- flip-flops
.subckt dff_tg d clk q vdd vss
* Transmission-gate master-slave flip-flop, rising edge, tri-state feedback
mi1n ckb clk vss vss nch w=0.2u l=30n
mi1p ckb clk vdd vdd pch w=0.4u l=30n
mi2n cki ckb vss vss nch w=0.2u l=30n
mi2p cki ckb vdd vdd pch w=0.4u l=30n
mi3n db  d   vss vss nch w=0.2u l=30n
mi3p db  d   vdd vdd pch w=0.4u l=30n
mt1n db  ckb m   vss nch w=0.2u l=30n
mt1p db  cki m   vdd pch w=0.2u l=30n
mi4n mb  m   vss vss nch w=0.2u l=30n
mi4p mb  m   vdd vdd pch w=0.4u l=30n
mf1n n1  mb  vss vss nch w=0.1u l=30n
mf2n m   cki n1  vss nch w=0.1u l=30n
mf1p p1  mb  vdd vdd pch w=0.1u l=30n
mf2p m   ckb p1  vdd pch w=0.1u l=30n
mt2n mb  cki s   vss nch w=0.2u l=30n
mt2p mb  ckb s   vdd pch w=0.2u l=30n
mi5n sb  s   vss vss nch w=0.2u l=30n
mi5p sb  s   vdd vdd pch w=0.4u l=30n
mf3n n2  sb  vss vss nch w=0.1u l=30n
mf4n s   ckb n2  vss nch w=0.1u l=30n
mf3p p2  sb  vdd vdd pch w=0.1u l=30n
mf4p s   cki p2  vdd pch w=0.1u l=30n
mi6n q   sb  vss vss nch w=0.4u l=30n
mi6p q   sb  vdd vdd pch w=0.8u l=30n
.ends

.subckt dff_tspc d clk q vdd vss
* True single-phase-clock flip-flop (rising edge) with output inverter
mp1 a  d   vdd vdd pch w=0.4u l=30n
mp2 x  clk a   vdd pch w=0.4u l=30n
mn1 x  d   vss vss nch w=0.2u l=30n
mp3 y  clk vdd vdd pch w=0.4u l=30n
mn2 y  x   b   vss nch w=0.3u l=30n
mn3 b  clk vss vss nch w=0.3u l=30n
mp4 qb y   vdd vdd pch w=0.4u l=30n
mn4 qb clk c   vss nch w=0.3u l=30n
mn5 c  y   vss vss nch w=0.3u l=30n
mp5 q  qb  vdd vdd pch w=0.8u l=30n
mn6 q  qb  vss vss nch w=0.4u l=30n
.ends

* ---------------------------------------------------------------- level shifter
.subckt ls_dcvs in out vddl vddh vss
* Cross-coupled (DCVS) level shifter, low to high
mi1n inb in  vss  vss  nch    w=0.4u l=30n
mi1p inb in  vddl vddl pch    w=0.8u l=30n
mn1  a   in  vss  vss  nch_25 w=2u   l=270n
mn2  b   inb vss  vss  nch_25 w=2u   l=270n
mp1  a   b   vddh vddh pch_25 w=0.5u l=270n
mp2  b   a   vddh vddh pch_25 w=0.5u l=270n
mo1  out a   vss  vss  nch_25 w=1u   l=270n
mo2  out a   vddh vddh pch_25 w=2u   l=270n
.ends

* ---------------------------------------------------------------- amplifiers and references
.subckt ota_5t inp inn out ibias vdd vss
* Five-transistor OTA with its bias mirror
mb ibias ibias vss  vss nch w=2u l=0.5u
mt tail  ibias vss  vss nch w=4u l=0.5u
m1 x     inp   tail vss nch w=5u l=0.2u
m2 out   inn   tail vss nch w=5u l=0.2u
m3 x     x     vdd  vdd pch w=3u l=0.3u
m4 out   x     vdd  vdd pch w=3u l=0.3u
.ends

.subckt opamp_miller inp inn out ibias vdd vss
* Two-stage Miller op-amp with nulling resistor
mb ibias ibias vss  vss nch w=2u  l=0.5u
mt tail  ibias vss  vss nch w=4u  l=0.5u
m1 x     inn   tail vss nch w=5u  l=0.2u
m2 y     inp   tail vss nch w=5u  l=0.2u
m3 x     x     vdd  vdd pch w=3u  l=0.3u
m4 y     x     vdd  vdd pch w=3u  l=0.3u
m5 out   y     vdd  vdd pch w=20u l=0.2u
m6 out   ibias vss  vss nch w=10u l=0.5u
rz y     z     rpoly 2k
cc z     out   mim 1p
.ends

.subckt ota_folded inp inn out vbp vbn vcn vcp vdd vss
* Folded-cascode OTA, PMOS input, cascoded PMOS mirror load
mt  tail vbp vdd  vdd pch w=8u l=0.4u
m1  f1   inp tail vdd pch w=6u l=0.2u
m2  f2   inn tail vdd pch w=6u l=0.2u
mn1 f1   vbn vss  vss nch w=4u l=0.4u
mn2 f2   vbn vss  vss nch w=4u l=0.4u
mc1 g    vcn f1   vss nch w=3u l=0.2u
mc2 out  vcn f2   vss nch w=3u l=0.2u
mp1 h1   g   vdd  vdd pch w=5u l=0.4u
mp2 h2   g   vdd  vdd pch w=5u l=0.4u
mp3 g    vcp h1   vdd pch w=5u l=0.2u
mp4 out  vcp h2   vdd pch w=5u l=0.2u
.ends

.subckt bias_beta iout vdd vss
* Constant-gm (beta-multiplier) bias with start-up
mpa n1   n2  vdd vdd pch w=2u   l=1u
mpb n2   n2  vdd vdd pch w=2u   l=1u
mna n1   n1  vss vss nch w=1u   l=1u
mnb n2   n1  ns  vss nch w=4u   l=1u
rs  ns   vss rpoly 5k
ms1 st   n1  vss vss nch w=1u   l=0.2u
ms2 st   vss vdd vdd pch w=0.2u l=5u
ms3 n2   st  vss vss nch w=0.5u l=0.2u
mpo iout n2  vdd vdd pch w=2u   l=1u
.ends

.subckt bandgap vbg vdd vss
* Bandgap reference core with a PMOS-input error amplifier
mp1 va  pg vdd vdd pch w=5u l=1u
mp2 vb  pg vdd vdd pch w=5u l=1u
mp3 vbg pg vdd vdd pch w=5u l=1u
q1  vss vss va pnp5 area=1
q2  vss vss vc pnp5 area=8
q3  vss vss vd pnp5 area=1
r1  vb  vc rpoly 10k
r2  vbg vd rpoly 95k
mta tl  pg vdd vdd pch w=5u l=1u
mi1 pg  va tl  vdd pch w=4u l=0.5u
mi2 x   vb tl  vdd pch w=4u l=0.5u
mn1 x   x  vss vss nch w=2u l=1u
mn2 pg  x  vss vss nch w=2u l=1u
cc  pg  vdd mim 2p
.ends

.subckt ldo vref ibias vout vdd vss
* Low-dropout regulator: error amplifier, PMOS pass device, feedback divider
mb ibias ibias vss  vss nch w=2u   l=0.5u
mt tl    ibias vss  vss nch w=4u   l=0.5u
m1 pg    vref  tl   vss nch w=5u   l=0.3u
m2 x     fb    tl   vss nch w=5u   l=0.3u
m3 x     x     vdd  vdd pch w=3u   l=0.3u
m4 pg    x     vdd  vdd pch w=3u   l=0.3u
mpass vout pg  vdd  vdd pch w=500u l=0.2u
r1 vout  fb    rpoly 100k
r2 fb    vss   rpoly 100k
cc pg    vout  mim 3p
.ends

* ---------------------------------------------------------------- clocks, pumps, logic
.subckt vco_ring5 vctrl out vdd vss
* Five-stage current-starved ring oscillator
mbn  vbp vctrl vss vss nch w=1u l=0.1u
mbp  vbp vbp   vdd vdd pch w=2u l=0.1u
mns1 s1  vctrl vss vss nch w=1u l=0.1u
mn1  a1  a5    s1  vss nch w=1u l=30n
mp1  a1  a5    t1  vdd pch w=2u l=30n
mps1 t1  vbp   vdd vdd pch w=2u l=0.1u
mns2 s2  vctrl vss vss nch w=1u l=0.1u
mn2  a2  a1    s2  vss nch w=1u l=30n
mp2  a2  a1    t2  vdd pch w=2u l=30n
mps2 t2  vbp   vdd vdd pch w=2u l=0.1u
mns3 s3  vctrl vss vss nch w=1u l=0.1u
mn3  a3  a2    s3  vss nch w=1u l=30n
mp3  a3  a2    t3  vdd pch w=2u l=30n
mps3 t3  vbp   vdd vdd pch w=2u l=0.1u
mns4 s4  vctrl vss vss nch w=1u l=0.1u
mn4  a4  a3    s4  vss nch w=1u l=30n
mp4  a4  a3    t4  vdd pch w=2u l=30n
mps4 t4  vbp   vdd vdd pch w=2u l=0.1u
mns5 s5  vctrl vss vss nch w=1u l=0.1u
mn5  a5  a4    s5  vss nch w=1u l=30n
mp5  a5  a4    t5  vdd pch w=2u l=30n
mps5 t5  vbp   vdd vdd pch w=2u l=0.1u
mon  out a5    vss vss nch w=2u l=30n
mop  out a5    vdd vdd pch w=4u l=30n
.ends

.subckt cp_doubler vin vout ck ckb vss
* Cross-coupled charge-pump cell (voltage doubler)
mn1 vin  b a vss  nch w=5u l=0.1u
mn2 vin  a b vss  nch w=5u l=0.1u
mp1 vout b a vout pch w=8u l=0.1u
mp2 vout a b vout pch w=8u l=0.1u
c1  ck   a mim 5p
c2  ckb  b mim 5p
.ends

.subckt schmitt in out vdd vss
* CMOS Schmitt trigger
mp1 x1  in  vdd vdd pch w=1u l=60n
mp2 out in  x1  vdd pch w=1u l=60n
mp3 vss out x1  vdd pch w=2u l=60n
mn1 x2  in  vss vss nch w=1u l=60n
mn2 out in  x2  vss nch w=1u l=60n
mn3 vdd out x2  vss nch w=2u l=60n
.ends

.subckt xor2 a b z vdd vss
* Static CMOS XOR2
mi1n an a  vss vss nch w=0.2u l=30n
mi1p an a  vdd vdd pch w=0.4u l=30n
mi2n bn b  vss vss nch w=0.2u l=30n
mi2p bn b  vdd vdd pch w=0.4u l=30n
mn1  z  a  n1  vss nch w=0.4u l=30n
mn2  n1 b  vss vss nch w=0.4u l=30n
mn3  z  an n2  vss nch w=0.4u l=30n
mn4  n2 bn vss vss nch w=0.4u l=30n
mp1  p1 a  vdd vdd pch w=0.8u l=30n
mp2  p1 b  vdd vdd pch w=0.8u l=30n
mp3  z  an p1  vdd pch w=0.8u l=30n
mp4  z  bn p1  vdd pch w=0.8u l=30n
.ends

.subckt clk_nonoverlap clk ph1 ph2 vdd vss
* Two-phase non-overlapping clock generator (cross-coupled NANDs with delay)
mi0n cb  clk vss vss nch w=0.2u l=30n
mi0p cb  clk vdd vdd pch w=0.4u l=30n
ma1n g1  clk k1  vss nch w=0.4u l=30n
ma2n k1  f2  vss vss nch w=0.4u l=30n
ma1p g1  clk vdd vdd pch w=0.4u l=30n
ma2p g1  f2  vdd vdd pch w=0.4u l=30n
mb1n g2  cb  k2  vss nch w=0.4u l=30n
mb2n k2  f1  vss vss nch w=0.4u l=30n
mb1p g2  cb  vdd vdd pch w=0.4u l=30n
mb2p g2  f1  vdd vdd pch w=0.4u l=30n
mc1n ph1 g1  vss vss nch w=0.8u l=30n
mc1p ph1 g1  vdd vdd pch w=1.6u l=30n
mc2n ph2 g2  vss vss nch w=0.8u l=30n
mc2p ph2 g2  vdd vdd pch w=1.6u l=30n
md1n h1  g1  vss vss nch w=0.2u l=30n
md1p h1  g1  vdd vdd pch w=0.4u l=30n
md2n f1  h1  vss vss nch w=0.2u l=30n
md2p f1  h1  vdd vdd pch w=0.4u l=30n
me1n h2  g2  vss vss nch w=0.2u l=30n
me1p h2  g2  vdd vdd pch w=0.4u l=30n
me2n f2  h2  vss vss nch w=0.2u l=30n
me2p f2  h2  vdd vdd pch w=0.4u l=30n
.ends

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

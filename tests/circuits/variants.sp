* Design variants of the examples. Name = <example>__<what is different>

* ---------------------------------------------------------------------------------------- strongarm_sa
.subckt strongarm_sa__no_internal_precharge clk inp inn outp outn vdd vss
mtail tail clk  vss  vss nch
minp  x    inp  tail vss nch
minn  y    inn  tail vss nch
mn1   outn outp x    vss nch
mn2   outp outn y    vss nch
mp1   outn outp vdd  vdd pch
mp2   outp outn vdd  vdd pch
mpc1  outn clk  vdd  vdd pch
mpc2  outp clk  vdd  vdd pch
.ends

.subckt strongarm_sa__enable_and_output_inverters clk en inp inn q qb vdd vss
mtail tail clk  ft   vss nch
men   ft   en   vss  vss nch
minp  x    inp  tail vss nch
minn  y    inn  tail vss nch
mn1   outn outp x    vss nch
mn2   outp outn y    vss nch
mp1   outn outp vdd  vdd pch
mp2   outp outn vdd  vdd pch
mpc1  outn clk  vdd  vdd pch
mpc2  outp clk  vdd  vdd pch
mpc3  x    clk  vdd  vdd pch
mpc4  y    clk  vdd  vdd pch
mo1n  q    outn vss  vss nch
mo1p  q    outn vdd  vdd pch
mo2n  qb   outp vss  vss nch
mo2p  qb   outp vdd  vdd pch
.ends

.subckt strongarm_sa__with_sr_latch clk inp inn q qb vdd vss
mtail tail clk  vss  vss nch
minp  x    inp  tail vss nch
minn  y    inn  tail vss nch
mn1   outn outp x    vss nch
mn2   outp outn y    vss nch
mp1   outn outp vdd  vdd pch
mp2   outp outn vdd  vdd pch
mpc1  outn clk  vdd  vdd pch
mpc2  outp clk  vdd  vdd pch
mpc3  x    clk  vdd  vdd pch
mpc4  y    clk  vdd  vdd pch
ma1   q    outn ka   vss nch
ma2   ka   qb   vss  vss nch
ma3   q    outn vdd  vdd pch
ma4   q    qb   vdd  vdd pch
mb1   qb   outp kb   vss nch
mb2   kb   q    vss  vss nch
mb3   qb   outp vdd  vdd pch
mb4   qb   q    vdd  vdd pch
.ends

.subckt strongarm_sa__pmos_input clkb inp inn outp outn vdd vss
mtail tail clkb vdd  vdd pch
minp  x    inp  tail vdd pch
minn  y    inn  tail vdd pch
mp1   outn outp x    vdd pch
mp2   outp outn y    vdd pch
mn1   outn outp vss  vss nch
mn2   outp outn vss  vss nch
mpc1  outn clkb vss  vss nch
mpc2  outp clkb vss  vss nch
mpc3  x    clkb vss  vss nch
mpc4  y    clkb vss  vss nch
.ends

.subckt strongarm_sa__two_input_pairs clk inp inn refp refn outp outn vdd vss
mt1   ta   clk  vss  vss nch
mt2   tb   clk  vss  vss nch
mi1   x    inp  ta   vss nch
mi2   y    refp ta   vss nch
mi3   y    inn  tb   vss nch
mi4   x    refn tb   vss nch
mn1   outn outp x    vss nch
mn2   outp outn y    vss nch
mp1   outn outp vdd  vdd pch
mp2   outp outn vdd  vdd pch
mpc1  outn clk  vdd  vdd pch
mpc2  outp clk  vdd  vdd pch
mpc3  x    clk  vdd  vdd pch
mpc4  y    clk  vdd  vdd pch
.ends

* -------------------------------------------------------------------------------------- double_tail_sa
.subckt double_tail_sa__output_inverters clk clkb inp inn q qb vdd vss
mt1  t1   clk  vss vss nch
mi1  dn   inp  t1  vss nch
mi2  dp   inn  t1  vss nch
mpr1 dn   clk  vdd vdd pch
mpr2 dp   clk  vdd vdd pch
mt2  t2   clkb vdd vdd pch
mlp1 outn outp t2  vdd pch
mlp2 outp outn t2  vdd pch
mln1 outn outp vss vss nch
mln2 outp outn vss vss nch
mr1  outn dn   vss vss nch
mr2  outp dp   vss vss nch
mo1n q    outn vss vss nch
mo1p q    outn vdd vdd pch
mo2n qb   outp vss vss nch
mo2p qb   outp vdd vdd pch
.ends

.subckt double_tail_sa__local_clkb clk inp inn outp outn vdd vss
mcn  clkb clk  vss vss nch
mcp  clkb clk  vdd vdd pch
mt1  t1   clk  vss vss nch
mi1  dn   inp  t1  vss nch
mi2  dp   inn  t1  vss nch
mpr1 dn   clk  vdd vdd pch
mpr2 dp   clk  vdd vdd pch
mt2  t2   clkb vdd vdd pch
mlp1 outn outp t2  vdd pch
mlp2 outp outn t2  vdd pch
mln1 outn outp vss vss nch
mln2 outp outn vss vss nch
mr1  outn dn   vss vss nch
mr2  outp dp   vss vss nch
.ends

.subckt double_tail_sa__first_stage_regeneration clk clkb inp inn outp outn vdd vss
mt1  t1   clk  vss vss nch
mi1  dn   inp  t1  vss nch
mi2  dp   inn  t1  vss nch
mpr1 dn   clk  vdd vdd pch
mpr2 dp   clk  vdd vdd pch
mpx1 dn   dp   vdd vdd pch
mpx2 dp   dn   vdd vdd pch
mt2  t2   clkb vdd vdd pch
mlp1 outn outp t2  vdd pch
mlp2 outp outn t2  vdd pch
mln1 outn outp vss vss nch
mln2 outp outn vss vss nch
mr1  outn dn   vss vss nch
mr2  outp dp   vss vss nch
.ends

* ------------------------------------------------------------------------------------------- dram_blsa
.subckt dram_blsa__isolation bl blb iso eq csl io iob san sap vblp vbb vpp
mis1 bl  iso sbl  vbb nch
mis2 blb iso sblb vbb nch
mn1  sbl  sblb san  vbb nch
mn2  sblb sbl  san  vbb nch
mp1  sbl  sblb sap  vpp pch
mp2  sblb sbl  sap  vpp pch
meq  bl   eq   blb  vbb nch
mpc1 bl   eq   vblp vbb nch
mpc2 blb  eq   vblp vbb nch
mcs1 io   csl  sbl  vbb nch
mcs2 iob  csl  sblb vbb nch
.ends

.subckt dram_blsa__no_column_select bl blb eq san sap vblp vbb vpp
mn1  bl  blb san  vbb nch
mn2  blb bl  san  vbb nch
mp1  bl  blb sap  vpp pch
mp2  blb bl  sap  vpp pch
meq  bl  eq  blb  vbb nch
mpc1 bl  eq  vblp vbb nch
mpc2 blb eq  vblp vbb nch
.ends

.subckt dram_blsa__direct_sense_read bl blb eq csl rcsl io iob rio riob san sap vblp vbb vpp vss
mn1  bl  blb san  vbb nch
mn2  blb bl  san  vbb nch
mp1  bl  blb sap  vpp pch
mp2  blb bl  sap  vpp pch
meq  bl  eq  blb  vbb nch
mpc1 bl  eq  vblp vbb nch
mpc2 blb eq  vblp vbb nch
mcs1 io  csl bl   vbb nch
mcs2 iob csl blb  vbb nch
mr1  rio  rcsl ra vbb nch
mr2  ra   blb  vss vbb nch
mr3  riob rcsl rb vbb nch
mr4  rb   bl   vss vbb nch
.ends

* --------------------------------------------------------------------------------------------- sram_6t
.subckt sram_6t__8t_read_port bl blb wl rbl rwl vdd vss
mpu1 q   qb  vdd vdd pch
mpu2 qb  q   vdd vdd pch
mpd1 q   qb  vss vss nch
mpd2 qb  q   vss vss nch
mpg1 bl  wl  q   vss nch
mpg2 blb wl  qb  vss nch
mr1  rbl rwl rx  vss nch
mr2  rx  qb  vss vss nch
.ends

.subckt sram_6t__dual_port bla blab blb blbb wla wlb vdd vss
mpu1 q    qb  vdd vdd pch
mpu2 qb   q   vdd vdd pch
mpd1 q    qb  vss vss nch
mpd2 qb   q   vss vss nch
mpg1 bla  wla q   vss nch
mpg2 blab wla qb  vss nch
mpg3 blb  wlb q   vss nch
mpg4 blbb wlb qb  vss nch
.ends

* ---------------------------------------------------------------------------------------------- dff_tg
.subckt dff_tg__async_reset d clk rstb q vdd vss
mi1n ckb clk vss vss nch
mi1p ckb clk vdd vdd pch
mi2n cki ckb vss vss nch
mi2p cki ckb vdd vdd pch
mi3n db  d   vss vss nch
mi3p db  d   vdd vdd pch
mt1n db  ckb m   vss nch
mt1p db  cki m   vdd pch
mi4n mb  m   vss vss nch
mi4p mb  m   vdd vdd pch
mf1n n1  mb  n1b vss nch
mfrn n1b rstb vss vss nch
mf2n m   cki n1  vss nch
mf1p p1  mb  vdd vdd pch
mfrp p1  rstb vdd vdd pch
mf2p m   ckb p1  vdd pch
mt2n mb  cki s   vss nch
mt2p mb  ckb s   vdd pch
ms1n sb  s   ns  vss nch
ms2n ns  rstb vss vss nch
ms1p sb  s   vdd vdd pch
ms2p sb  rstb vdd vdd pch
mf3n n2  sb  vss vss nch
mf4n s   ckb n2  vss nch
mf3p p2  sb  vdd vdd pch
mf4p s   cki p2  vdd pch
mi6n q   sb  vss vss nch
mi6p q   sb  vdd vdd pch
.ends

.subckt dff_tg__scan_mux d si se clk q vdd vss
msn  seb se  vss vss nch
msp  seb se  vdd vdd pch
mx1n d   seb dx  vss nch
mx1p d   se  dx  vdd pch
mx2n si  se  dx  vss nch
mx2p si  seb dx  vdd pch
mi1n ckb clk vss vss nch
mi1p ckb clk vdd vdd pch
mi2n cki ckb vss vss nch
mi2p cki ckb vdd vdd pch
mi3n db  dx  vss vss nch
mi3p db  dx  vdd vdd pch
mt1n db  ckb m   vss nch
mt1p db  cki m   vdd pch
mi4n mb  m   vss vss nch
mi4p mb  m   vdd vdd pch
mf1n n1  mb  vss vss nch
mf2n m   cki n1  vss nch
mf1p p1  mb  vdd vdd pch
mf2p m   ckb p1  vdd pch
mt2n mb  cki s   vss nch
mt2p mb  ckb s   vdd pch
mi5n sb  s   vss vss nch
mi5p sb  s   vdd vdd pch
mf3n n2  sb  vss vss nch
mf4n s   ckb n2  vss nch
mf3p p2  sb  vdd vdd pch
mf4p s   cki p2  vdd pch
mi6n q   sb  vss vss nch
mi6p q   sb  vdd vdd pch
.ends

.subckt dff_tg__external_clocks d cki ckb q qb vdd vss
mi3n db  d   vss vss nch
mi3p db  d   vdd vdd pch
mt1n db  ckb m   vss nch
mt1p db  cki m   vdd pch
mi4n mb  m   vss vss nch
mi4p mb  m   vdd vdd pch
mf1n n1  mb  vss vss nch
mf2n m   cki n1  vss nch
mf1p p1  mb  vdd vdd pch
mf2p m   ckb p1  vdd pch
mt2n mb  cki s   vss nch
mt2p mb  ckb s   vdd pch
mi5n qb  s   vss vss nch
mi5p qb  s   vdd vdd pch
mf3n n2  qb  vss vss nch
mf4n s   ckb n2  vss nch
mf3p p2  qb  vdd vdd pch
mf4p s   cki p2  vdd pch
mi6n q   qb  vss vss nch
mi6p q   qb  vdd vdd pch
.ends

.subckt dff_tg__feedback_inverter_plus_tg d clk q vdd vss
mi1n ckb clk vss vss nch
mi1p ckb clk vdd vdd pch
mi2n cki ckb vss vss nch
mi2p cki ckb vdd vdd pch
mi3n db  d   vss vss nch
mi3p db  d   vdd vdd pch
mt1n db  ckb m   vss nch
mt1p db  cki m   vdd pch
mi4n mb  m   vss vss nch
mi4p mb  m   vdd vdd pch
mf1n fm  mb  vss vss nch
mf1p fm  mb  vdd vdd pch
mf2n fm  cki m   vss nch
mf2p fm  ckb m   vdd pch
mt2n mb  cki s   vss nch
mt2p mb  ckb s   vdd pch
mi5n sb  s   vss vss nch
mi5p sb  s   vdd vdd pch
mf3n fs  sb  vss vss nch
mf3p fs  sb  vdd vdd pch
mf4n fs  ckb s   vss nch
mf4p fs  cki s   vdd pch
mi6n q   sb  vss vss nch
mi6p q   sb  vdd vdd pch
.ends

.subckt dff_tg__falling_edge d clk q vdd vss
mi1n ckb clk vss vss nch
mi1p ckb clk vdd vdd pch
mi2n cki ckb vss vss nch
mi2p cki ckb vdd vdd pch
mi3n db  d   vss vss nch
mi3p db  d   vdd vdd pch
mt1n db  cki m   vss nch
mt1p db  ckb m   vdd pch
mi4n mb  m   vss vss nch
mi4p mb  m   vdd vdd pch
mf1n n1  mb  vss vss nch
mf2n m   ckb n1  vss nch
mf1p p1  mb  vdd vdd pch
mf2p m   cki p1  vdd pch
mt2n mb  ckb s   vss nch
mt2p mb  cki s   vdd pch
mi5n sb  s   vss vss nch
mi5p sb  s   vdd vdd pch
mf3n n2  sb  vss vss nch
mf4n s   cki n2  vss nch
mf3p p2  sb  vdd vdd pch
mf4p s   ckb p2  vdd pch
mi6n q   sb  vss vss nch
mi6p q   sb  vdd vdd pch
.ends

* -------------------------------------------------------------------------------------------- dff_tspc
.subckt dff_tspc__no_output_inverter d clk qb vdd vss
mp1 a  d   vdd vdd pch
mp2 x  clk a   vdd pch
mn1 x  d   vss vss nch
mp3 y  clk vdd vdd pch
mn2 y  x   b   vss nch
mn3 b  clk vss vss nch
mp4 qb y   vdd vdd pch
mn4 qb clk c   vss nch
mn5 c  y   vss vss nch
.ends

.subckt dff_tspc__reset d clk rst rstb q vdd vss
mp1 a  d   vdd vdd pch
mp2 x  clk a   vdd pch
mn1 x  d   vss vss nch
mrx x  rst vss vss nch
mp3 y  clk vdd vdd pch
mry y  rstb vdd vdd pch
mn2 y  x   b   vss nch
mn3 b  clk vss vss nch
mp4 qb y   vdd vdd pch
mn4 qb clk c   vss nch
mn5 c  y   vss vss nch
mp5 q  qb  vdd vdd pch
mn6 q  qb  vss vss nch
.ends

* --------------------------------------------------------------------------------------------- ls_dcvs
.subckt ls_dcvs__contention_reduced in out vddl vddh vss
mi1n inb in  vss  vss  nch
mi1p inb in  vddl vddl pch
mn1  a   in  vss  vss  nch_25
mn2  b   inb vss  vss  nch_25
mp1  pa  b   vddh vddh pch_25
mp3  a   in  pa   vddh pch_25
mp2  pb  a   vddh vddh pch_25
mp4  b   inb pb   vddh pch_25
mo1  out a   vss  vss  nch_25
mo2  out a   vddh vddh pch_25
.ends

.subckt ls_dcvs__both_outputs_and_enable in enb out outb vddl vddh vss
mi1n inb in  vss  vss  nch
mi1p inb in  vddl vddl pch
mn1  a   in  vss  vss  nch_25
mn2  b   inb vss  vss  nch_25
mp1  a   b   vddh vddh pch_25
mp2  b   a   vddh vddh pch_25
mo1  out a   vss  vss  nch_25
mo2  out a   vddh vddh pch_25
mo3  outb b  vss  vss  nch_25
mo4  outb b  vddh vddh pch_25
men  b   enb vss  vss  nch_25
.ends

.subckt ls_dcvs__hv_cascode in out vddl vddh vss
mi1n inb in  vss  vss  nch
mi1p inb in  vddl vddl pch
mn1  da  in  vss  vss  nch
mn2  db  inb vss  vss  nch
mc1  a   vddl da  vss  nch_25
mc2  b   vddl db  vss  nch_25
mp1  a   b   vddh vddh pch_25
mp2  b   a   vddh vddh pch_25
mo1  out a   vss  vss  nch_25
mo2  out a   vddh vddh pch_25
.ends

* ---------------------------------------------------------------------------------------------- ota_5t
.subckt ota_5t__pmos_input inp inn out ibias vdd vss
mb ibias ibias vdd  vdd pch
mt tail  ibias vdd  vdd pch
m1 x     inp   tail vdd pch
m2 out   inn   tail vdd pch
m3 x     x     vss  vss nch
m4 out   x     vss  vss nch
.ends

.subckt ota_5t__power_down inp inn out ibias pd pdb vdd vss
mb ibias ibias vss  vss nch
mt tail  ibias vss  vss nch
m1 x     inp   tail vss nch
m2 out   inn   tail vss nch
m3 x     x     vdd  vdd pch
m4 out   x     vdd  vdd pch
ms1 ibias pd   vss  vss nch
ms2 x    pdb   vdd  vdd pch
.ends

.subckt ota_5t__source_degeneration inp inn out ibias vdd vss
mb ibias ibias vss  vss nch
mt tail  ibias vss  vss nch
m1 x     inp   e1   vss nch
m2 out   inn   e2   vss nch
rs1 e1   tail  rpoly 1k
rs2 e2   tail  rpoly 1k
m3 x     x     vdd  vdd pch
m4 out   x     vdd  vdd pch
.ends

* ---------------------------------------------------------------------------------------- opamp_miller
.subckt opamp_miller__no_nulling_resistor inp inn out ibias vdd vss
mb ibias ibias vss  vss nch
mt tail  ibias vss  vss nch
m1 x     inn   tail vss nch
m2 y     inp   tail vss nch
m3 x     x     vdd  vdd pch
m4 y     x     vdd  vdd pch
m5 out   y     vdd  vdd pch
m6 out   ibias vss  vss nch
cc y     out   mim 1p
.ends

.subckt opamp_miller__pmos_input inp inn out ibias vdd vss
mb ibias ibias vdd  vdd pch
mt tail  ibias vdd  vdd pch
m1 x     inn   tail vdd pch
m2 y     inp   tail vdd pch
m3 x     x     vss  vss nch
m4 y     x     vss  vss nch
m5 out   y     vss  vss nch
m6 out   ibias vdd  vdd pch
rz y     z     rpoly 2k
cc z     out   mim 1p
.ends

.subckt opamp_miller__triode_nulling_and_power_down inp inn out ibias pd pdb vdd vss
mb ibias ibias vss  vss nch
mt tail  ibias vss  vss nch
m1 x     inn   tail vss nch
m2 y     inp   tail vss nch
m3 x     x     vdd  vdd pch
m4 y     x     vdd  vdd pch
m5 out   y     vdd  vdd pch
m6 out   ibias vss  vss nch
mz y     vdd   z    vss nch
cc z     out   mim 1p
ms1 ibias pd   vss  vss nch
ms2 y    pdb   vdd  vdd pch
.ends

* ------------------------------------------------------------------------------------------ ota_folded
.subckt ota_folded__nmos_input inp inn out vbn vbp vcp vcn vdd vss
mt  tail vbn vss  vss nch
m1  f1   inp tail vss nch
m2  f2   inn tail vss nch
mp1 f1   vbp vdd  vdd pch
mp2 f2   vbp vdd  vdd pch
mc1 g    vcp f1   vdd pch
mc2 out  vcp f2   vdd pch
mn1 h1   g   vss  vss nch
mn2 h2   g   vss  vss nch
mn3 g    vcn h1   vss nch
mn4 out  vcn h2   vss nch
.ends

.subckt ota_folded__fully_differential inp inn outp outn vbp vcmfb vcn vcp vbp2 vdd vss
mt  tail vbp vdd  vdd pch
m1  f1   inp tail vdd pch
m2  f2   inn tail vdd pch
mn1 f1   vcmfb vss vss nch
mn2 f2   vcmfb vss vss nch
mc1 outn vcn f1   vss nch
mc2 outp vcn f2   vss nch
mp1 h1   vbp2 vdd vdd pch
mp2 h2   vbp2 vdd vdd pch
mp3 outn vcp h1   vdd pch
mp4 outp vcp h2   vdd pch
.ends

.subckt ota_folded__output_stage inp inn out vbp vbn vcn vcp vdd vss
mt  tail vbp vdd  vdd pch
m1  f1   inp tail vdd pch
m2  f2   inn tail vdd pch
mn1 f1   vbn vss  vss nch
mn2 f2   vbn vss  vss nch
mc1 g    vcn f1   vss nch
mc2 y    vcn f2   vss nch
mp1 h1   g   vdd  vdd pch
mp2 h2   g   vdd  vdd pch
mp3 g    vcp h1   vdd pch
mp4 y    vcp h2   vdd pch
mo1 out  y   vdd  vdd pch
mo2 out  vbn vss  vss nch
cc  y    out mim 2p
.ends

* ------------------------------------------------------------------------------------------- bias_beta
.subckt bias_beta__no_startup iout vdd vss
mpa n1   n2  vdd vdd pch
mpb n2   n2  vdd vdd pch
mna n1   n1  vss vss nch
mnb n2   n1  ns  vss nch
rs  ns   vss rpoly 5k
mpo iout n2  vdd vdd pch
.ends

.subckt bias_beta__cascode_mirror iout vcp vdd vss
mpa  c1   n2  vdd vdd pch
mpac n1   vcp c1  vdd pch
mpb  c2   n2  vdd vdd pch
mpbc n2   vcp c2  vdd pch
mna  n1   n1  vss vss nch
mnb  n2   n1  ns  vss nch
rs   ns   vss rpoly 5k
ms1  st   n1  vss vss nch
ms2  st   vss vdd vdd pch
ms3  n2   st  vss vss nch
mpo  c3   n2  vdd vdd pch
mpoc iout vcp c3  vdd pch
.ends

* --------------------------------------------------------------------------------------------- bandgap
.subckt bandgap__startup vbg vdd vss
mp1 va  pg vdd vdd pch
mp2 vb  pg vdd vdd pch
mp3 vbg pg vdd vdd pch
q1  vss vss va pnp5 area=1
q2  vss vss vc pnp5 area=8
q3  vss vss vd pnp5 area=1
r1  vb  vc rpoly 10k
r2  vbg vd rpoly 95k
mta tl  pg vdd vdd pch
mi1 pg  va tl  vdd pch
mi2 x   vb tl  vdd pch
mn1 x   x  vss vss nch
mn2 pg  x  vss vss nch
cc  pg  vdd mim 2p
ms1 st  vbg vss vss nch
ms2 st  vss vdd vdd pch
ms3 pg  st  vss vss nch
.ends

.subckt bandgap__low_voltage_shunt vbg vdd vss
mp1 va  pg vdd vdd pch
mp2 vb  pg vdd vdd pch
mp3 vbg pg vdd vdd pch
q1  vss vss va pnp5 area=1
q2  vss vss vc pnp5 area=8
r1  vb  vc rpoly 10k
rs1 va  vss rpoly 100k
rs2 vb  vss rpoly 100k
r2  vbg vss rpoly 60k
mta tl  pg vdd vdd pch
mi1 pg  va tl  vdd pch
mi2 x   vb tl  vdd pch
mn1 x   x  vss vss nch
mn2 pg  x  vss vss nch
cc  pg  vdd mim 2p
.ends

* ------------------------------------------------------------------------------------------------- ldo
.subckt ldo__enable_and_nulling_resistor vref ibias en enb vout vdd vss
mb ibias ibias vss  vss nch
mt tl    ibias vss  vss nch
m1 pg    vref  tl   vss nch
m2 x     fb    tl   vss nch
m3 x     x     vdd  vdd pch
m4 pg    x     vdd  vdd pch
mpass vout pg  vdd  vdd pch
r1 vout  fb    rpoly 100k
r2 fb    vss   rpoly 100k
rz pg    cz    rpoly 5k
cc cz    vout  mim 3p
ms1 pg   en    vdd  vdd pch
ms2 ibias enb  vss  vss nch
.ends

.subckt ldo__buffered_gate vref ibias vout vdd vss
mb ibias ibias vss  vss nch
mt tl    ibias vss  vss nch
m1 ea    vref  tl   vss nch
m2 x     fb    tl   vss nch
m3 x     x     vdd  vdd pch
m4 ea    x     vdd  vdd pch
mbf vss  ea    pg   vdd pch
mbs pg   x     vdd  vdd pch
mpass vout pg  vdd  vdd pch
r1 vout  fb    rpoly 100k
r2 fb    vss   rpoly 100k
cc ea    vout  mim 3p
.ends

* ------------------------------------------------------------------------------------------- vco_ring5
.subckt vco_ring5__three_stage vctrl out vdd vss
mbn  vbp vctrl vss vss nch
mbp  vbp vbp   vdd vdd pch
mns1 s1  vctrl vss vss nch
mn1  a1  a3    s1  vss nch
mp1  a1  a3    t1  vdd pch
mps1 t1  vbp   vdd vdd pch
mns2 s2  vctrl vss vss nch
mn2  a2  a1    s2  vss nch
mp2  a2  a1    t2  vdd pch
mps2 t2  vbp   vdd vdd pch
mns3 s3  vctrl vss vss nch
mn3  a3  a2    s3  vss nch
mp3  a3  a2    t3  vdd pch
mps3 t3  vbp   vdd vdd pch
mon  out a3    vss vss nch
mop  out a3    vdd vdd pch
.ends

.subckt vco_ring5__seven_stage vctrl out vdd vss
mbn  vbp vctrl vss vss nch
mbp  vbp vbp   vdd vdd pch
mns1 s1  vctrl vss vss nch
mn1  a1  a7    s1  vss nch
mp1  a1  a7    t1  vdd pch
mps1 t1  vbp   vdd vdd pch
mns2 s2  vctrl vss vss nch
mn2  a2  a1    s2  vss nch
mp2  a2  a1    t2  vdd pch
mps2 t2  vbp   vdd vdd pch
mns3 s3  vctrl vss vss nch
mn3  a3  a2    s3  vss nch
mp3  a3  a2    t3  vdd pch
mps3 t3  vbp   vdd vdd pch
mns4 s4  vctrl vss vss nch
mn4  a4  a3    s4  vss nch
mp4  a4  a3    t4  vdd pch
mps4 t4  vbp   vdd vdd pch
mns5 s5  vctrl vss vss nch
mn5  a5  a4    s5  vss nch
mp5  a5  a4    t5  vdd pch
mps5 t5  vbp   vdd vdd pch
mns6 s6  vctrl vss vss nch
mn6  a6  a5    s6  vss nch
mp6  a6  a5    t6  vdd pch
mps6 t6  vbp   vdd vdd pch
mns7 s7  vctrl vss vss nch
mn7  a7  a6    s7  vss nch
mp7  a7  a6    t7  vdd pch
mps7 t7  vbp   vdd vdd pch
mon  out a7    vss vss nch
mop  out a7    vdd vdd pch
.ends

.subckt vco_ring5__nmos_starved_with_enable vctrl en out vdd vss
mns1 s1  vctrl vss vss nch
mn1  a1  a5    e1  vss nch
mne  e1  en    s1  vss nch
mp1  a1  a5    vdd vdd pch
mpe  a1  en    vdd vdd pch
mns2 s2  vctrl vss vss nch
mn2  a2  a1    s2  vss nch
mp2  a2  a1    vdd vdd pch
mns3 s3  vctrl vss vss nch
mn3  a3  a2    s3  vss nch
mp3  a3  a2    vdd vdd pch
mns4 s4  vctrl vss vss nch
mn4  a4  a3    s4  vss nch
mp4  a4  a3    vdd vdd pch
mns5 s5  vctrl vss vss nch
mn5  a5  a4    s5  vss nch
mp5  a5  a4    vdd vdd pch
mon  out a5    vss vss nch
mop  out a5    vdd vdd pch
.ends

* ------------------------------------------------------------------------------------------ cp_doubler
.subckt cp_doubler__local_clock_drivers vin vout clk vdd vss
mi1n ckb clk vss vss nch
mi1p ckb clk vdd vdd pch
mi2n ck  ckb vss vss nch
mi2p ck  ckb vdd vdd pch
mn1 vin  b a vss  nch
mn2 vin  a b vss  nch
mp1 vout b a vout pch
mp2 vout a b vout pch
c1  ck   a mim 5p
c2  ckb  b mim 5p
.ends

.subckt cp_doubler__two_stage vin vout ck ckb vss
mn1 vin  b a vss  nch
mn2 vin  a b vss  nch
mp1 v1   b a v1   pch
mp2 v1   a b v1   pch
c1  ck   a mim 5p
c2  ckb  b mim 5p
mn3 v1   d c vss  nch
mn4 v1   c d vss  nch
mp3 vout d c vout pch
mp4 vout c d vout pch
c3  ck   c mim 5p
c4  ckb  d mim 5p
.ends

* --------------------------------------------------------------------------------------------- schmitt
.subckt schmitt__output_inverter in out vdd vss
mp1 x1  in  vdd vdd pch
mp2 y   in  x1  vdd pch
mp3 vss y   x1  vdd pch
mn1 x2  in  vss vss nch
mn2 y   in  x2  vss nch
mn3 vdd y   x2  vss nch
mo1 out y   vss vss nch
mo2 out y   vdd vdd pch
.ends

.subckt schmitt__enable in en out vdd vss
mp1 x1  in  vdd vdd pch
mp2 out in  x1  vdd pch
mp3 vss out x1  vdd pch
mpe out en  vdd vdd pch
mn1 x2  in  ft  vss nch
mne ft  en  vss vss nch
mn2 out in  x2  vss nch
mn3 vdd out x2  vss nch
.ends

* ------------------------------------------------------------------------------------------------ xor2
.subckt xor2__xnor a b z vdd vss
mi1n an a  vss vss nch
mi1p an a  vdd vdd pch
mi2n bn b  vss vss nch
mi2p bn b  vdd vdd pch
mn1  z  a  n1  vss nch
mn2  n1 bn vss vss nch
mn3  z  an n2  vss nch
mn4  n2 b  vss vss nch
mp1  p1 a  vdd vdd pch
mp2  p1 bn vdd vdd pch
mp3  z  an p1  vdd pch
mp4  z  b  p1  vdd pch
.ends

.subckt xor2__output_buffer a b z vdd vss
mi1n an a  vss vss nch
mi1p an a  vdd vdd pch
mi2n bn b  vss vss nch
mi2p bn b  vdd vdd pch
mn1  y  a  n1  vss nch
mn2  n1 bn vss vss nch
mn3  y  an n2  vss nch
mn4  n2 b  vss vss nch
mp1  p1 a  vdd vdd pch
mp2  p1 bn vdd vdd pch
mp3  y  an p1  vdd pch
mp4  y  b  p1  vdd pch
mo1  z  y  vss vss nch
mo2  z  y  vdd vdd pch
.ends

* -------------------------------------------------------------------------------------- clk_nonoverlap
.subckt clk_nonoverlap__nor_type clk ph1 ph2 vdd vss
mi0n cb  clk vss vss nch
mi0p cb  clk vdd vdd pch
ma1p k1  clk vdd vdd pch
ma2p g1  f2  k1  vdd pch
ma1n g1  clk vss vss nch
ma2n g1  f2  vss vss nch
mb1p k2  cb  vdd vdd pch
mb2p g2  f1  k2  vdd pch
mb1n g2  cb  vss vss nch
mb2n g2  f1  vss vss nch
mc1n x1  g1  vss vss nch
mc1p x1  g1  vdd vdd pch
mc3n ph1 x1  vss vss nch
mc3p ph1 x1  vdd vdd pch
mc2n x2  g2  vss vss nch
mc2p x2  g2  vdd vdd pch
mc4n ph2 x2  vss vss nch
mc4p ph2 x2  vdd vdd pch
md1n h1  g1  vss vss nch
md1p h1  g1  vdd vdd pch
md2n f1  h1  vss vss nch
md2p f1  h1  vdd vdd pch
me1n h2  g2  vss vss nch
me1p h2  g2  vdd vdd pch
me2n f2  h2  vss vss nch
me2p f2  h2  vdd vdd pch
.ends

.subckt clk_nonoverlap__short_delay clk ph1 ph2 ph1b ph2b vdd vss
mi0n cb  clk vss vss nch
mi0p cb  clk vdd vdd pch
ma1n ph1b clk  k1  vss nch
ma2n k1   ph2b vss vss nch
ma1p ph1b clk  vdd vdd pch
ma2p ph1b ph2b vdd vdd pch
mb1n ph2b cb   k2  vss nch
mb2n k2   ph1b vss vss nch
mb1p ph2b cb   vdd vdd pch
mb2p ph2b ph1b vdd vdd pch
mc1n ph1  ph1b vss vss nch
mc1p ph1  ph1b vdd vdd pch
mc2n ph2  ph2b vss vss nch
mc2p ph2  ph2b vdd vdd pch
.ends

* -------------------------------------------------------------------------------------------- pfd_nand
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

* -------------------------------------------------------------------------------------- telescopic_ota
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

* ------------------------------------------------------------------------------------------ cml_dlatch
.subckt cml_dlatch__no_bias_mirror clk clkb dp dn qp qn ibias vdd vss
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

* ---------------------------------------------------------------------------------------------- pll_cp
.subckt pll_cp__output_capacitor upb dn ibias out vdd vss
mb1 ibias ibias vss vss nch
mb2 pb    ibias vss vss nch
mb3 pb    pb    vdd vdd pch
mp1 s1    pb    vdd vdd pch
mp2 out   upb   s1  vdd pch
mn1 s2    ibias vss vss nch
mn2 out   dn    s2  vss nch
cl  out   vss   mim 20p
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

* ------------------------------------------------------------------------------------------- por_pulse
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

* ------------------------------------------------------------------------------------------- mux4_tree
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

* ------------------------------------------------------------------------------------------ oai21_bank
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

* -------------------------------------------------------------------------------------- duty_corrector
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

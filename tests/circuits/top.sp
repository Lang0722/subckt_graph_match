* A small chip as a top netlist: ordinary logic cells, blocks made of them, and a few blocks with an example inside.
* tests/benchmark.cpp knows which cells have something to do with which example. All the others should not be reported.

* ---------------------------------------------------------------- gates
.subckt inv a y vdd vss
mn y a vss vss nch w=0.4u l=30n
mp y a vdd vdd pch w=0.6u l=30n
.ends
.subckt inv_x4 a y vdd vss
mn1 y a vss vss nch w=0.4u l=30n
mn2 y a vss vss nch w=0.4u l=30n
mn3 y a vss vss nch w=0.4u l=30n
mn4 y a vss vss nch w=0.4u l=30n
mp1 y a vdd vdd pch w=0.6u l=30n
mp2 y a vdd vdd pch w=0.6u l=30n
mp3 y a vdd vdd pch w=0.6u l=30n
mp4 y a vdd vdd pch w=0.6u l=30n
.ends
.subckt buf a y vdd vss
x1 a n vdd vss inv
x2 n y vdd vss inv_x4
.ends
.subckt dly4 a y vdd vss
x1 a n1 vdd vss inv
x2 n1 n2 vdd vss inv
x3 n2 n3 vdd vss inv
x4 n3 y vdd vss inv
.ends
.subckt nand2 a b y vdd vss
mna y  a n1  vss nch w=0.4u l=30n
mnb n1 b vss vss nch w=0.4u l=30n
mpa y  a vdd vdd pch w=0.6u l=30n
mpb y  b vdd vdd pch w=0.6u l=30n
.ends
.subckt nand3 a b c y vdd vss
mna y  a n1  vss nch w=0.4u l=30n
mnb n1 b n2  vss nch w=0.4u l=30n
mnc n2 c vss vss nch w=0.4u l=30n
mpa y  a vdd vdd pch w=0.6u l=30n
mpb y  b vdd vdd pch w=0.6u l=30n
mpc y  c vdd vdd pch w=0.6u l=30n
.ends
.subckt nand4 a b c d y vdd vss
mna y  a n1  vss nch w=0.4u l=30n
mnb n1 b n2  vss nch w=0.4u l=30n
mnc n2 c n3  vss nch w=0.4u l=30n
mnd n3 d vss vss nch w=0.4u l=30n
mpa y  a vdd vdd pch w=0.6u l=30n
mpb y  b vdd vdd pch w=0.6u l=30n
mpc y  c vdd vdd pch w=0.6u l=30n
mpd y  d vdd vdd pch w=0.6u l=30n
.ends
.subckt nor2 a b y vdd vss
mna y  a vss vss nch w=0.4u l=30n
mnb y  b vss vss nch w=0.4u l=30n
mpa p1 a vdd vdd pch w=0.6u l=30n
mpb y  b p1  vdd pch w=0.6u l=30n
.ends
.subckt nor3 a b c y vdd vss
mna y  a vss vss nch w=0.4u l=30n
mnb y  b vss vss nch w=0.4u l=30n
mnc y  c vss vss nch w=0.4u l=30n
mpa p1 a vdd vdd pch w=0.6u l=30n
mpb p2 b p1  vdd pch w=0.6u l=30n
mpc y  c p2  vdd pch w=0.6u l=30n
.ends
.subckt nor4 a b c d y vdd vss
mna y  a vss vss nch w=0.4u l=30n
mnb y  b vss vss nch w=0.4u l=30n
mnc y  c vss vss nch w=0.4u l=30n
mnd y  d vss vss nch w=0.4u l=30n
mpa p1 a vdd vdd pch w=0.6u l=30n
mpb p2 b p1  vdd pch w=0.6u l=30n
mpc p3 c p2  vdd pch w=0.6u l=30n
mpd y  d p3  vdd pch w=0.6u l=30n
.ends
.subckt and2 a b y vdd vss
x1 a b n vdd vss nand2
x2 n y vdd vss inv
.ends
.subckt and3 a b c y vdd vss
x1 a b c n vdd vss nand3
x2 n y vdd vss inv
.ends
.subckt and4 a b c d y vdd vss
x1 a b c d n vdd vss nand4
x2 n y vdd vss inv
.ends
.subckt or2 a b y vdd vss
x1 a b n vdd vss nor2
x2 n y vdd vss inv
.ends
.subckt or3 a b c y vdd vss
x1 a b c n vdd vss nor3
x2 n y vdd vss inv
.ends
.subckt aoi21 a1 a2 b y vdd vss
mna1 y  a1 n1  vss nch w=0.4u l=30n
mna2 n1 a2 vss vss nch w=0.4u l=30n
mnb  y  b  vss vss nch w=0.4u l=30n
mpa1 p1 a1 vdd vdd pch w=0.6u l=30n
mpa2 p1 a2 vdd vdd pch w=0.6u l=30n
mpb  y  b  p1  vdd pch w=0.6u l=30n
.ends
.subckt aoi22 a1 a2 b1 b2 y vdd vss
mna1 y  a1 n1  vss nch w=0.4u l=30n
mna2 n1 a2 vss vss nch w=0.4u l=30n
mnb1 y  b1 n2  vss nch w=0.4u l=30n
mnb2 n2 b2 vss vss nch w=0.4u l=30n
mpa1 p1 a1 vdd vdd pch w=0.6u l=30n
mpa2 p1 a2 vdd vdd pch w=0.6u l=30n
mpb1 y  b1 p1  vdd pch w=0.6u l=30n
mpb2 y  b2 p1  vdd pch w=0.6u l=30n
.ends
.subckt aoi211 a1 a2 b c y vdd vss
mna1 y  a1 n1  vss nch w=0.4u l=30n
mna2 n1 a2 vss vss nch w=0.4u l=30n
mnb  y  b  vss vss nch w=0.4u l=30n
mnc  y  c  vss vss nch w=0.4u l=30n
mpa1 p1 a1 vdd vdd pch w=0.6u l=30n
mpa2 p1 a2 vdd vdd pch w=0.6u l=30n
mpb  p2 b  p1  vdd pch w=0.6u l=30n
mpc  y  c  p2  vdd pch w=0.6u l=30n
.ends
.subckt aoi222 a1 a2 b1 b2 c1 c2 y vdd vss
mna1 y  a1 n1  vss nch w=0.4u l=30n
mna2 n1 a2 vss vss nch w=0.4u l=30n
mnb1 y  b1 n2  vss nch w=0.4u l=30n
mnb2 n2 b2 vss vss nch w=0.4u l=30n
mnc1 y  c1 n3  vss nch w=0.4u l=30n
mnc2 n3 c2 vss vss nch w=0.4u l=30n
mpa1 p1 a1 vdd vdd pch w=0.6u l=30n
mpa2 p1 a2 vdd vdd pch w=0.6u l=30n
mpb1 p2 b1 p1  vdd pch w=0.6u l=30n
mpb2 p2 b2 p1  vdd pch w=0.6u l=30n
mpc1 y  c1 p2  vdd pch w=0.6u l=30n
mpc2 y  c2 p2  vdd pch w=0.6u l=30n
.ends
.subckt oai21 a1 a2 b y vdd vss
mna1 n1 a1 vss vss nch w=0.4u l=30n
mna2 n1 a2 vss vss nch w=0.4u l=30n
mnb  y  b  n1  vss nch w=0.4u l=30n
mpa1 p1 a1 vdd vdd pch w=0.6u l=30n
mpa2 y  a2 p1  vdd pch w=0.6u l=30n
mpb  y  b  vdd vdd pch w=0.6u l=30n
.ends
.subckt oai22 a1 a2 b1 b2 y vdd vss
mna1 n1 a1 vss vss nch w=0.4u l=30n
mna2 n1 a2 vss vss nch w=0.4u l=30n
mnb1 y  b1 n1  vss nch w=0.4u l=30n
mnb2 y  b2 n1  vss nch w=0.4u l=30n
mpa1 p1 a1 vdd vdd pch w=0.6u l=30n
mpa2 y  a2 p1  vdd pch w=0.6u l=30n
mpb1 p2 b1 vdd vdd pch w=0.6u l=30n
mpb2 y  b2 p2  vdd pch w=0.6u l=30n
.ends
.subckt oai211 a1 a2 b c y vdd vss
mna1 n1 a1 vss vss nch w=0.4u l=30n
mna2 n1 a2 vss vss nch w=0.4u l=30n
mnb  n2 b  n1  vss nch w=0.4u l=30n
mnc  y  c  n2  vss nch w=0.4u l=30n
mpa1 p1 a1 vdd vdd pch w=0.6u l=30n
mpa2 y  a2 p1  vdd pch w=0.6u l=30n
mpb  y  b  vdd vdd pch w=0.6u l=30n
mpc  y  c  vdd vdd pch w=0.6u l=30n
.ends
.subckt ao21 a1 a2 b y vdd vss
x1 a1 a2 b n vdd vss aoi21
x2 n y vdd vss inv
.ends
.subckt oa21 a1 a2 b y vdd vss
x1 a1 a2 b n vdd vss oai21
x2 n y vdd vss inv
.ends
.subckt maj3 a b c y vdd vss
mna1 n1 a  vss vss nch w=0.4u l=30n
mnb1 n1 b  vss vss nch w=0.4u l=30n
mnc1 yn c  n1  vss nch w=0.4u l=30n
mna2 n2 a  vss vss nch w=0.4u l=30n
mnb2 yn b  n2  vss nch w=0.4u l=30n
mpa1 p1 a  vdd vdd pch w=0.6u l=30n
mpb1 p1 b  vdd vdd pch w=0.6u l=30n
mpc1 yn c  p1  vdd pch w=0.6u l=30n
mpa2 p2 a  vdd vdd pch w=0.6u l=30n
mpb2 yn b  p2  vdd pch w=0.6u l=30n
x1 yn y vdd vss inv
.ends
* exclusive or as a NOR and an AOI21, exclusive nor as a NAND and an OAI21
.subckt xor2_10t a b y vdd vss
x1 a b n vdd vss nor2
x2 a b n y vdd vss aoi21
.ends
.subckt xnor2_10t a b y vdd vss
x1 a b n vdd vss nand2
x2 a b n y vdd vss oai21
.ends
.subckt tgate a b en enb vdd vss
mn a en  b vss nch w=0.3u l=30n
mp a enb b vdd pch w=0.3u l=30n
.ends
.subckt mux2 d0 d1 s y vdd vss
x0 s  sb vdd vss inv
x1 d0 m  sb s vdd vss tgate
x2 d1 m  s sb vdd vss tgate
x3 m  yn vdd vss inv
x4 yn y  vdd vss inv
.ends
.subckt mux2_aoi d0 d1 s y vdd vss
x0 s sb vdd vss inv
x1 d0 sb d1 s yn vdd vss aoi22
x2 yn y vdd vss inv
.ends
.subckt tinv a en enb y vdd vss
mn1 n1 a   vss vss nch w=0.4u l=30n
mn2 y  en  n1  vss nch w=0.4u l=30n
mp1 p1 a   vdd vdd pch w=0.6u l=30n
mp2 y  enb p1  vdd pch w=0.6u l=30n
.ends
.subckt tbuf a en y vdd vss
x0 en enb vdd vss inv
x1 a an vdd vss inv
x2 an en enb y vdd vss tinv
.ends
.subckt tieh y vdd vss
mn n n vss vss nch w=0.4u l=30n
mp y n vdd vdd pch w=0.6u l=30n
.ends
.subckt tiel y vdd vss
mp n n vdd vdd pch w=0.6u l=30n
mn y n vss vss nch w=0.4u l=30n
.ends
.subckt decap vdd vss
mn vss vdd vss vss nch w=1u l=0.2u
mp vdd vss vdd vdd pch w=1u l=0.2u
.ends

* ---------------------------------------------------------------- arithmetic
.subckt ha a b s co vdd vss
x1 a b s vdd vss xor2_10t
x2 a b co vdd vss and2
.ends
.subckt fa a b ci s co vdd vss
* mirror adder, 28 transistors
mn1 n1  a   vss vss nch w=0.4u l=30n
mn2 n1  b   vss vss nch w=0.4u l=30n
mn3 con ci  n1  vss nch w=0.4u l=30n
mn4 con b   n2  vss nch w=0.4u l=30n
mn5 n2  a   vss vss nch w=0.4u l=30n
mp1 p1  a   vdd vdd pch w=0.6u l=30n
mp2 p1  b   vdd vdd pch w=0.6u l=30n
mp3 con ci  p1  vdd pch w=0.6u l=30n
mp4 con b   p2  vdd pch w=0.6u l=30n
mp5 p2  a   vdd vdd pch w=0.6u l=30n
mn6 n3  a   vss vss nch w=0.4u l=30n
mn7 n3  b   vss vss nch w=0.4u l=30n
mn8 n3  ci  vss vss nch w=0.4u l=30n
mn9 sn  con n3  vss nch w=0.4u l=30n
mna sn  ci  n4  vss nch w=0.4u l=30n
mnb n4  b   n5  vss nch w=0.4u l=30n
mnc n5  a   vss vss nch w=0.4u l=30n
mp6 p3  a   vdd vdd pch w=0.6u l=30n
mp7 p3  b   vdd vdd pch w=0.6u l=30n
mp8 p3  ci  vdd vdd pch w=0.6u l=30n
mp9 sn  con p3  vdd pch w=0.6u l=30n
mpa sn  ci  p4  vdd pch w=0.6u l=30n
mpb p4  b   p5  vdd pch w=0.6u l=30n
mpc p5  a   vdd vdd pch w=0.6u l=30n
x1 con co vdd vss inv
x2 sn  s  vdd vss inv
.ends
.subckt fa_gates a b ci s co vdd vss
x1 a b p vdd vss xor2_10t
x2 p ci s vdd vss xor2_10t
x3 a b n1 vdd vss nand2
x4 p ci n2 vdd vss nand2
x5 n1 n2 co vdd vss nand2
.ends
.subckt adder4 a0 a1 a2 a3 b0 b1 b2 b3 ci s0 s1 s2 s3 co vdd vss
x0 a0 b0 ci s0 c1 vdd vss fa
x1 a1 b1 c1 s1 c2 vdd vss fa
x2 a2 b2 c2 s2 c3 vdd vss fa
x3 a3 b3 c3 s3 co vdd vss fa
.ends
.subckt parity8 d0 d1 d2 d3 d4 d5 d6 d7 y vdd vss
x0 d0 d1 a0 vdd vss xor2_10t
x1 d2 d3 a1 vdd vss xor2_10t
x2 d4 d5 a2 vdd vss xor2_10t
x3 d6 d7 a3 vdd vss xor2_10t
x4 a0 a1 b0 vdd vss xor2_10t
x5 a2 a3 b1 vdd vss xor2_10t
x6 b0 b1 y vdd vss xor2_10t
.ends
.subckt equal4 a0 a1 a2 a3 b0 b1 b2 b3 y vdd vss
x0 a0 b0 e0 vdd vss xnor2_10t
x1 a1 b1 e1 vdd vss xnor2_10t
x2 a2 b2 e2 vdd vss xnor2_10t
x3 a3 b3 e3 vdd vss xnor2_10t
x4 e0 e1 e2 e3 y vdd vss and4
.ends
.subckt dec3to8 a0 a1 a2 en y0 y1 y2 y3 y4 y5 y6 y7 vdd vss
xi0 a0 n0 vdd vss inv
xi1 a1 n1 vdd vss inv
xi2 a2 n2 vdd vss inv
x0 n0 n1 n2 en y0 vdd vss and4
x1 a0 n1 n2 en y1 vdd vss and4
x2 n0 a1 n2 en y2 vdd vss and4
x3 a0 a1 n2 en y3 vdd vss and4
x4 n0 n1 a2 en y4 vdd vss and4
x5 a0 n1 a2 en y5 vdd vss and4
x6 n0 a1 a2 en y6 vdd vss and4
x7 a0 a1 a2 en y7 vdd vss and4
.ends
.subckt alu_slice a b ci op0 op1 y co vdd vss
x0 a b n1 vdd vss nand2
x1 n1 f0 vdd vss inv
x2 a b f1 vdd vss or2
x3 a b f2 vdd vss xor2_10t
x4 a b ci f3 co vdd vss fa
x5 f0 f1 op0 m0 vdd vss mux2_aoi
x6 f2 f3 op0 m1 vdd vss mux2_aoi
x7 m0 m1 op1 y vdd vss mux2_aoi
.ends
.subckt clktree8 ck y0 y1 y2 y3 y4 y5 y6 y7 vdd vss
x0 ck r vdd vss buf
x1 r a vdd vss buf
x2 r b vdd vss buf
x3 a y0 vdd vss buf
x4 a y1 vdd vss buf
x5 a y2 vdd vss buf
x6 a y3 vdd vss buf
x7 b y4 vdd vss buf
x8 b y5 vdd vss buf
x9 b y6 vdd vss buf
xa b y7 vdd vss buf
.ends

* ---------------------------------------------------------------- latches and flip-flops
.subckt srlatch sn rn q qn vdd vss
x1 sn qn q vdd vss nand2
x2 rn q qn vdd vss nand2
.ends
.subckt latch d g q vdd vss
x0 g gb vdd vss inv
x1 d dn vdd vss inv
x2 dn m g gb vdd vss tgate
x3 m mb vdd vss inv
x4 mb gb g m vdd vss tinv
x5 m q vdd vss inv
.ends
.subckt icg e te ck gck vdd vss
x0 ck ckb vdd vss inv
x1 e te n vdd vss nor2
x2 n m ckb ck vdd vss tgate
x3 m mb vdd vss inv
x4 mb ck ckb m vdd vss tinv
x5 ck mb gn vdd vss nand2
x6 gn gck vdd vss inv
.ends
.subckt dff d ck q qn vdd vss
x0 ck c1 vdd vss inv
x1 c1 c2 vdd vss inv
x2 d dn vdd vss inv
x3 dn m c1 c2 vdd vss tgate
x4 m mb vdd vss inv
x5 mb c2 c1 m vdd vss tinv
x6 mb s c2 c1 vdd vss tgate
x7 s sb vdd vss inv
x8 sb c1 c2 s vdd vss tinv
x9 sb q vdd vss inv
xa s qn vdd vss inv
.ends
.subckt dffr d ck rn q vdd vss
x0 ck c1 vdd vss inv
x1 c1 c2 vdd vss inv
x2 d dn vdd vss inv
x3 dn m c1 c2 vdd vss tgate
x4 m mb vdd vss inv
x5 mb rn mf vdd vss nand2
x6 mf m c2 c1 vdd vss tgate
x7 mb s c2 c1 vdd vss tgate
x8 s rn sb vdd vss nand2
x9 sb c1 c2 s vdd vss tinv
xa sb q vdd vss inv
.ends
.subckt sdff d si se ck q vdd vss
xm d si se dm vdd vss mux2_aoi
x0 ck c1 vdd vss inv
x1 c1 c2 vdd vss inv
x2 dm dn vdd vss inv
x3 dn m c1 c2 vdd vss tgate
x4 m mb vdd vss inv
x5 mb c2 c1 m vdd vss tinv
x6 mb s c2 c1 vdd vss tgate
x7 s sb vdd vss inv
x8 sb c1 c2 s vdd vss tinv
x9 sb q vdd vss inv
.ends
* the flip-flop of the 7474: six NAND gates
.subckt dff_nand6 d ck q qn vdd vss
x1 b2 a2 a1 vdd vss nand2
x2 a1 ck a2 vdd vss nand2
x3 a2 ck b2 b1 vdd vss nand3
x4 b1 d b2 vdd vss nand2
x5 a2 qn q vdd vss nand2
x6 q b1 qn vdd vss nand2
.ends
.subckt sync2 d ck q vdd vss
x1 d ck n nn vdd vss dff
x2 n ck q qn vdd vss dff
.ends
.subckt reg4 d0 d1 d2 d3 ck q0 q1 q2 q3 vdd vss
x0 d0 ck q0 n0 vdd vss dff
x1 d1 ck q1 n1 vdd vss dff
x2 d2 ck q2 n2 vdd vss dff
x3 d3 ck q3 n3 vdd vss dff
.ends
.subckt count3 ck rn q0 q1 q2 vdd vss
x0 d0 ck rn q0 vdd vss dffr
x1 d1 ck rn q1 vdd vss dffr
x2 d2 ck rn q2 vdd vss dffr
x3 q0 d0 vdd vss inv
x4 q0 q1 d1 vdd vss xor2_10t
x5 q0 q1 c vdd vss and2
x6 c q2 d2 vdd vss xor2_10t
.ends

* ---------------------------------------------------------------- blocks with an example inside, or something close to one
.subckt sense_top clk inp inn q qn vdd vss
* StrongARM comparator with buffers and an SR latch in one flat cell
mtail tail clk  vss  vss nch w=6u   l=30n
minp  x    inp  tail vss nch w=3u   l=30n
minn  y    inn  tail vss nch w=3u   l=30n
mn1   on   op   x    vss nch w=2u   l=30n
mn2   op   on   y    vss nch w=2u   l=30n
mp1   on   op   vdd  vdd pch w=1u   l=30n
mp2   op   on   vdd  vdd pch w=1u   l=30n
mpc1  on   clk  vdd  vdd pch w=1u   l=30n
mpc2  op   clk  vdd  vdd pch w=1u   l=30n
mpc3  x    clk  vdd  vdd pch w=0.5u l=30n
mpc4  y    clk  vdd  vdd pch w=0.5u l=30n
xb1 on s0 vdd vss inv
xb2 s0 sn vdd vss inv
xb3 op r0 vdd vss inv
xb4 r0 rn vdd vss inv
xl sn rn q qn vdd vss srlatch
.ends
.subckt sense_top_eq clk inp inn q qn vdd vss
* the same with an equaliser between the inner nodes instead of their precharge
mtail tail clk  vss  vss nch w=6u   l=30n
minp  x    inp  tail vss nch w=3u   l=30n
minn  y    inn  tail vss nch w=3u   l=30n
mn1   on   op   x    vss nch w=2u   l=30n
mn2   op   on   y    vss nch w=2u   l=30n
mp1   on   op   vdd  vdd pch w=1u   l=30n
mp2   op   on   vdd  vdd pch w=1u   l=30n
mpc1  on   clk  vdd  vdd pch w=1u   l=30n
mpc2  op   clk  vdd  vdd pch w=1u   l=30n
meq   x    clk  y    vdd pch w=0.5u l=30n
xb1 on s0 vdd vss inv
xb2 s0 sn vdd vss inv
xb3 op r0 vdd vss inv
xb4 r0 rn vdd vss inv
xl sn rn q qn vdd vss srlatch
.ends
.subckt sram_col4 bl blb wl0 wl1 wl2 wl3 pcb vdd vss
* four bit cells with precharge
mp1 bl  pcb vdd vdd pch w=0.5u l=30n
mp2 blb pcb vdd vdd pch w=0.5u l=30n
mp3 bl  pcb blb vdd pch w=0.5u l=30n
x0 bl blb wl0 vdd vss bitcell
x1 bl blb wl1 vdd vss bitcell
x2 bl blb wl2 vdd vss bitcell
x3 bl blb wl3 vdd vss bitcell
.ends
.subckt bitcell bl blb wl vdd vss
x1 q  qb vdd vss inv
x2 qb q  vdd vss inv
ma bl  wl q  vss nch w=0.1u l=30n
mb blb wl qb vss nch w=0.1u l=30n
.ends
.subckt levelshift in en out vddl vddh vss
* cross-coupled level shifter with an enable
x1 in inb vddl vss inv
mn1 a in  t   vss nch w=2u   l=0.1u
mn2 b inb t   vss nch w=2u   l=0.1u
mt  t en  vss vss nch w=4u   l=0.1u
mp1 a b vddh vddh pch w=0.5u l=0.1u
mp2 b a vddh vddh pch w=0.5u l=0.1u
mk  b en vddh vddh pch w=0.2u l=0.1u
mo1 n1 b vss  vss  nch w=1u l=0.1u
mo2 n1 b vddh vddh pch w=2u l=0.1u
mo3 out n1 vss  vss  nch w=1u l=0.1u
mo4 out n1 vddh vddh pch w=2u l=0.1u
.ends
.subckt amp_top inp inn out en ibn vdd vss
* two-stage amplifier with its bias, a power-down and an output buffer
md  ibn enb vss vss nch w=1u l=0.1u
xe  en enb vdd vss inv
mb  ibn ibn vss vss nch w=2u l=0.5u
mt  t   ibn vss vss nch w=4u l=0.5u
m1  x   inn t   vss nch w=5u l=0.2u
m2  y   inp t   vss nch w=5u l=0.2u
m3  x   x   vdd vdd pch w=3u l=0.3u
m4  y   x   vdd vdd pch w=3u l=0.3u
m5  o1  y   vdd vdd pch w=20u l=0.2u
m6  o1  ibn vss vss nch w=10u l=0.5u
rz  y   z   rpoly 2k
cc  z   o1  mim 1p
mf1 vdd o1  out vss nch w=20u l=0.1u
mf2 out ibn vss vss nch w=20u l=0.5u
.ends
.subckt ldo_top en ibias vout vdd vss
* bandgap free test regulator: reference divider, regulator with a soft start
rr1 vdd vref rpoly 100k
rr2 vref vss rpoly 100k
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
men pg   en    vdd  vdd pch w=2u   l=0.1u
xe en enb vdd vss inv
mdis vout enb vss vss nch w=5u l=0.1u
.ends
.subckt pll_top ref fb vctrl out vdd vss
* phase detector made of flip-flops, charge pump, loop filter and a ring oscillator
x1 vdd ref rn up vdd vss dffr
x2 vdd fb  rn dn vdd vss dffr
x3 up dn rn vdd vss nand2
x4 up upb vdd vss inv
mb  ibn ibn vss vss nch w=1u l=0.5u
rb  vdd ibn rpoly 50k
mb2 ibp ibn vss vss nch w=1u l=0.5u
mb3 ibp ibp vdd vdd pch w=2u l=0.5u
mu1 pu  ibp vdd vdd pch w=2u l=0.5u
mu2 vctrl upb pu vdd pch w=2u l=0.1u
md2 vctrl dn pd vss nch w=1u l=0.1u
md1 pd  ibn vss vss nch w=1u l=0.5u
r1 vctrl vz rpoly 10k
c1 vz vss mim 20p
c2 vctrl vss mim 1p
mbn  vbp vctrl vss vss nch w=1u l=0.1u
mbp  vbp vbp   vdd vdd pch w=2u l=0.1u
mns1 s1  vctrl vss vss nch w=1u l=0.1u
mn1  a1  a3    s1  vss nch w=1u l=30n
mp1  a1  a3    t1  vdd pch w=2u l=30n
mps1 t1  vbp   vdd vdd pch w=2u l=0.1u
mns2 s2  vctrl vss vss nch w=1u l=0.1u
mn2  a2  a1    s2  vss nch w=1u l=30n
mp2  a2  a1    t2  vdd pch w=2u l=30n
mps2 t2  vbp   vdd vdd pch w=2u l=0.1u
mns3 s3  vctrl vss vss nch w=1u l=0.1u
mn3  a3  a2    s3  vss nch w=1u l=30n
mp3  a3  a2    t3  vdd pch w=2u l=30n
mps3 t3  vbp   vdd vdd pch w=2u l=0.1u
xo a3 out vdd vss inv
.ends

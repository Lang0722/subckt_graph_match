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

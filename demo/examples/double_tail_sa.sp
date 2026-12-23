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

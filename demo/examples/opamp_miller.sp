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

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

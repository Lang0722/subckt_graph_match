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

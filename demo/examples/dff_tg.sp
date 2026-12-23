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

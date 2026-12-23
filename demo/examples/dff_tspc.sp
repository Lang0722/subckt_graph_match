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

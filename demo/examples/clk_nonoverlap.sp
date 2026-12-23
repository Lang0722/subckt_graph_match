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

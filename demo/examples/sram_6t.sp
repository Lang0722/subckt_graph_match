.subckt sram_6t bl blb wl vdd vss
* 6T SRAM bit cell
mpu1 q   qb vdd vdd pch w=0.08u l=30n
mpu2 qb  q  vdd vdd pch w=0.08u l=30n
mpd1 q   qb vss vss nch w=0.2u  l=30n
mpd2 qb  q  vss vss nch w=0.2u  l=30n
mpg1 bl  wl q   vss nch w=0.12u l=30n
mpg2 blb wl qb  vss nch w=0.12u l=30n
.ends

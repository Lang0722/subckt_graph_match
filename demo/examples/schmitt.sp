.subckt schmitt in out vdd vss
* CMOS Schmitt trigger
mp1 x1  in  vdd vdd pch w=1u l=60n
mp2 out in  x1  vdd pch w=1u l=60n
mp3 vss out x1  vdd pch w=2u l=60n
mn1 x2  in  vss vss nch w=1u l=60n
mn2 out in  x2  vss nch w=1u l=60n
mn3 vdd out x2  vss nch w=2u l=60n
.ends

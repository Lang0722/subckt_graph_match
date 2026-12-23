.subckt xor2 a b z vdd vss
* Static CMOS XOR2
mi1n an a  vss vss nch w=0.2u l=30n
mi1p an a  vdd vdd pch w=0.4u l=30n
mi2n bn b  vss vss nch w=0.2u l=30n
mi2p bn b  vdd vdd pch w=0.4u l=30n
mn1  z  a  n1  vss nch w=0.4u l=30n
mn2  n1 b  vss vss nch w=0.4u l=30n
mn3  z  an n2  vss nch w=0.4u l=30n
mn4  n2 bn vss vss nch w=0.4u l=30n
mp1  p1 a  vdd vdd pch w=0.8u l=30n
mp2  p1 b  vdd vdd pch w=0.8u l=30n
mp3  z  an p1  vdd pch w=0.8u l=30n
mp4  z  bn p1  vdd pch w=0.8u l=30n
.ends

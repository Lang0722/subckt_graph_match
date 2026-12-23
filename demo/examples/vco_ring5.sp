.subckt vco_ring5 vctrl out vdd vss
* Five-stage current-starved ring oscillator
mbn  vbp vctrl vss vss nch w=1u l=0.1u
mbp  vbp vbp   vdd vdd pch w=2u l=0.1u
mns1 s1  vctrl vss vss nch w=1u l=0.1u
mn1  a1  a5    s1  vss nch w=1u l=30n
mp1  a1  a5    t1  vdd pch w=2u l=30n
mps1 t1  vbp   vdd vdd pch w=2u l=0.1u
mns2 s2  vctrl vss vss nch w=1u l=0.1u
mn2  a2  a1    s2  vss nch w=1u l=30n
mp2  a2  a1    t2  vdd pch w=2u l=30n
mps2 t2  vbp   vdd vdd pch w=2u l=0.1u
mns3 s3  vctrl vss vss nch w=1u l=0.1u
mn3  a3  a2    s3  vss nch w=1u l=30n
mp3  a3  a2    t3  vdd pch w=2u l=30n
mps3 t3  vbp   vdd vdd pch w=2u l=0.1u
mns4 s4  vctrl vss vss nch w=1u l=0.1u
mn4  a4  a3    s4  vss nch w=1u l=30n
mp4  a4  a3    t4  vdd pch w=2u l=30n
mps4 t4  vbp   vdd vdd pch w=2u l=0.1u
mns5 s5  vctrl vss vss nch w=1u l=0.1u
mn5  a5  a4    s5  vss nch w=1u l=30n
mp5  a5  a4    t5  vdd pch w=2u l=30n
mps5 t5  vbp   vdd vdd pch w=2u l=0.1u
mon  out a5    vss vss nch w=2u l=30n
mop  out a5    vdd vdd pch w=4u l=30n
.ends

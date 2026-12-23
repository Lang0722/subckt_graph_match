.subckt ota_folded inp inn out vbp vbn vcn vcp vdd vss
* Folded-cascode OTA, PMOS input, cascoded PMOS mirror load
mt  tail vbp vdd  vdd pch w=8u l=0.4u
m1  f1   inp tail vdd pch w=6u l=0.2u
m2  f2   inn tail vdd pch w=6u l=0.2u
mn1 f1   vbn vss  vss nch w=4u l=0.4u
mn2 f2   vbn vss  vss nch w=4u l=0.4u
mc1 g    vcn f1   vss nch w=3u l=0.2u
mc2 out  vcn f2   vss nch w=3u l=0.2u
mp1 h1   g   vdd  vdd pch w=5u l=0.4u
mp2 h2   g   vdd  vdd pch w=5u l=0.4u
mp3 g    vcp h1   vdd pch w=5u l=0.2u
mp4 out  vcp h2   vdd pch w=5u l=0.2u
.ends

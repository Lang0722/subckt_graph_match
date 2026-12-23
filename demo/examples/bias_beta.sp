.subckt bias_beta iout vdd vss
* Constant-gm (beta-multiplier) bias with start-up
mpa n1   n2  vdd vdd pch w=2u   l=1u
mpb n2   n2  vdd vdd pch w=2u   l=1u
mna n1   n1  vss vss nch w=1u   l=1u
mnb n2   n1  ns  vss nch w=4u   l=1u
rs  ns   vss rpoly 5k
ms1 st   n1  vss vss nch w=1u   l=0.2u
ms2 st   vss vdd vdd pch w=0.2u l=5u
ms3 n2   st  vss vss nch w=0.5u l=0.2u
mpo iout n2  vdd vdd pch w=2u   l=1u
.ends

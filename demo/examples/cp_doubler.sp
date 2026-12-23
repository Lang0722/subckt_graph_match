.subckt cp_doubler vin vout ck ckb vss
* Cross-coupled charge-pump cell (voltage doubler)
mn1 vin  b a vss  nch w=5u l=0.1u
mn2 vin  a b vss  nch w=5u l=0.1u
mp1 vout b a vout pch w=8u l=0.1u
mp2 vout a b vout pch w=8u l=0.1u
c1  ck   a mim 5p
c2  ckb  b mim 5p
.ends

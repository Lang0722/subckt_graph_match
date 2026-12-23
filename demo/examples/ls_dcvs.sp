.subckt ls_dcvs in out vddl vddh vss
* Cross-coupled (DCVS) level shifter, low to high
mi1n inb in  vss  vss  nch    w=0.4u l=30n
mi1p inb in  vddl vddl pch    w=0.8u l=30n
mn1  a   in  vss  vss  nch_25 w=2u   l=270n
mn2  b   inb vss  vss  nch_25 w=2u   l=270n
mp1  a   b   vddh vddh pch_25 w=0.5u l=270n
mp2  b   a   vddh vddh pch_25 w=0.5u l=270n
mo1  out a   vss  vss  nch_25 w=1u   l=270n
mo2  out a   vddh vddh pch_25 w=2u   l=270n
.ends

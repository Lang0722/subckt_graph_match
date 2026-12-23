.subckt dram_blsa bl blb eq csl io iob san sap vblp vbb vpp
* DRAM bit-line sense amplifier: latch, equalise/precharge, column select
mn1  bl  blb san  vbb nch w=0.5u l=60n
mn2  blb bl  san  vbb nch w=0.5u l=60n
mp1  bl  blb sap  vpp pch w=0.4u l=60n
mp2  blb bl  sap  vpp pch w=0.4u l=60n
meq  bl  eq  blb  vbb nch w=0.3u l=50n
mpc1 bl  eq  vblp vbb nch w=0.3u l=50n
mpc2 blb eq  vblp vbb nch w=0.3u l=50n
mcs1 io  csl bl   vbb nch w=0.4u l=50n
mcs2 iob csl blb  vbb nch w=0.4u l=50n
.ends

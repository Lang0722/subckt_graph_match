.subckt swd_3t mwlb px pxb wl vpp vbb
* DRAM sub-word-line driver
mp1 wl mwlb px  vpp pch w=1u   l=80n
mn1 wl mwlb vbb vbb nch w=0.5u l=80n
mn2 wl pxb  vbb vbb nch w=0.3u l=80n
.ends

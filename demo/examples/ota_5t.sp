.subckt ota_5t inp inn out ibias vdd vss
* Five-transistor OTA with its bias mirror
mb ibias ibias vss  vss nch w=2u l=0.5u
mt tail  ibias vss  vss nch w=4u l=0.5u
m1 x     inp   tail vss nch w=5u l=0.2u
m2 out   inn   tail vss nch w=5u l=0.2u
m3 x     x     vdd  vdd pch w=3u l=0.3u
m4 out   x     vdd  vdd pch w=3u l=0.3u
.ends

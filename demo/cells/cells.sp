* sub-blocks called by the candidates

.subckt blk_001_sub0 p0 p1 pin91 p3 p4 pin90 p6 p7
xm16 p0 p1 pin91 pin91 nch_svt_mac w=1.5u l=0.04u
xm2 p3 p4 p1 pin90 pch_svt_mac w=2u l=0.03u
xm13 p6 p7 p1 pin90 pch_svt_mac l=0.03u w=0.4u nf=2 m=1
.ends blk_001_sub0

.subckt blk_003_sub0 p0 p1 gnd p3 p4 vdd_core p6 p7 p8 p9 p10 p11 p12 p13 p14 p15 p16
m2 p0 p1 gnd gnd nmos_lvt l=0.04u w=0.4u nf=2 m=1
m4 p3 p4 vdd_core vdd_core pmos_lvt w=1.5u l=0.06u
m8 p6 p3 p7 gnd nmos_lvt l=0.06u w=2u nf=2 m=1
m5 p8 p9 p10 vdd_core pmos_lvt w=1.5u l=0.04u
m40 p3 p4 gnd gnd nmos_lvt l=0.03u nfin=20 nf=2
m32 gnd p3 p1 gnd nmos_lvt w=3u l=0.06u
m43 p11 p12 p10 vdd_core pmos_lvt l=0.03u nfin=20 nf=2
m24 p6 p1 p13 gnd nmos_lvt w='0.6*1u' l=40n
m36 p14 p15 vdd_core vdd_core pmos_lvt w='2*1u' l=30n
m42 p7 p3 p6 gnd nmos_lvt l=0.06u nfin=20 nf=2
m26 gnd p16 p7 gnd nmos_lvt w=0.6u l=0.04u
m28 p13 p15 p14 vdd_core pmos_lvt l=0.03u nfin=20 nf=2
.ends blk_003_sub0

.subckt blk_004_sub0 p0 p1 p2 dvdd p4 p5 vss p7 p8 p9 p10 p11
m10 p0 p1 p2 dvdd pch l=0.04u nfin=4 nf=2
m3 dvdd p4 p5 dvdd pch l=0.04u w=1u nf=2 m=1
m5 vss p7 p8 vss nch w=0.4u l=0.03u
m15 dvdd p4 p9 dvdd pch l=0.06u nfin=30 nf=2
m18 p0 p7 vss vss nch w=0.2u l=0.04u
m14 p9 p10 p11 dvdd pch w=0.4u l=0.03u
.ends blk_004_sub0

.SUBCKT BLK_005_SUB0 P0 P1 P2 VSS VCC P5 P6 P7
XM9 P0 P1 P2 VSS NCH_SVT_MAC L=0.06U NFIN=2 NF=2
XM13 VSS VCC VSS VSS NCH_SVT_MAC W=0.2U L=0.03U
XM2 P5 P6 P7 VSS NCH_SVT_MAC L=0.03U W=0.6U NF=2 M=1
XM3 VSS P1 P1 VSS NCH_SVT_MAC L=0.03U NFIN=15 NF=2
.ENDS BLK_005_SUB0

.SUBCKT BLK_006_SUB0 GND P1 P2 P3 P4 P5 P6 P7 P8 VPERI P10 P11 P12 P13 P14 P15 P16 P17 P18 P19 P20 P21 P22
XM32 GND P1 P2 GND NFET_01V8 W=0.4U L=0.03U
XM39 P3 P1 GND GND NFET_01V8 W='1*1U' L=30N
XM26 P4 P5 GND GND NFET_01V8 W='0.2*1U' L=30N
XM27 P6 P7 P8 VPERI PFET_01V8 W=2U L=0.03U
XM33 P10 P11 GND GND NFET_01V8 L=0.04U W=0.2U NF=2 M=1
XM54 VPERI P7 P12 VPERI PFET_01V8 L=0.03U NFIN=15 NF=2
XM8 GND P13 P14 GND NFET_01V8 W=3U L=0.06U
XM16 VPERI P15 P8 VPERI PFET_01V8 L=0.03U NFIN=15 NF=2
XM17 GND P5 P16 GND NFET_01V8 W=0.2U L=0.03U
XM52 P17 P5 P18 VPERI PFET_01V8 W='1.5*1U' L=60N
XM18 P18 P5 P17 VPERI PFET_01V8 L=0.06U NFIN=15 NF=2
XM10 P16 P1 P18 GND NFET_01V8 W='3*1U' L=30N
XM62 P19 P20 P11 VPERI PFET_01V8 W=1.5U L=0.04U
XM20 VPERI P13 P21 VPERI PFET_01V8 L=0.03U NFIN=6 NF=2
XM28 VPERI P15 P8 VPERI PFET_01V8 W='1.5*1U' L=30N
XM15 P15 P11 P2 GND NFET_01V8 L=0.04U NFIN=15 NF=2
XM53 P5 P7 P21 VPERI PFET_01V8 W=2U L=0.03U
XM40 P22 P6 P13 VPERI PFET_01V8 L=0.04U NFIN=4 NF=2
XM7 VPERI P7 P12 VPERI PFET_01V8 W='1.5*1U' L=30N
XM21 P16 P1 P18 GND NFET_01V8 L=0.03U W=3U NF=2 M=1
.ENDS BLK_006_SUB0

.SUBCKT BLK_006_SUB1 P0 P1 P2 VPERI P4 P5 P6 P7 P8 P9 P10 P11 GND P13 P14 P15 P16 P17 P18 P19 P20 P21
XM5 P0 P1 P2 VPERI PFET_01V8 W=1.5U L=0.06U
XM57 VPERI P4 P0 VPERI PFET_01V8 L=0.06U W=0.2U NF=2 M=1
XM51 P5 P6 P7 VPERI PFET_01V8 L=0.04U NFIN=15 NF=2
XM63 VPERI P8 P9 VPERI PFET_01V8 L=0.03U NFIN=6 NF=2
XM48 P2 P10 P11 GND NFET_01V8 W=3U L=0.03U
XM49 P13 P7 P14 VPERI PFET_01V8 W=0.2U L=0.03U
XM34 VPERI P4 P15 VPERI PFET_01V8 W='0.4*1U' L=30N
XM44 P16 P2 P6 VPERI PFET_01V8 L=0.04U NFIN=10 NF=2
XM41 P5 P4 VPERI VPERI PFET_01V8 L=0.03U W=1.5U NF=2 M=1
XM24 P17 P10 P4 GND NFET_01V8 W=0.2U L=0.03U
XM12 VPERI P4 P15 VPERI PFET_01V8 L=0.03U W=0.4U NF=2 M=1
XM29 P18 P10 P19 GND NFET_01V8 L=0.06U W=0.2U NF=2 M=1
XM1 P20 P7 GND GND NFET_01V8 L=0.04U W=0.2U NF=2 M=1
XM19 VPERI P4 P21 VPERI PFET_01V8 L=0.06U NFIN=2 NF=2
.ENDS BLK_006_SUB1

.SUBCKT BLK_006_SUB2 P0 P1 VPERI P3 P4 P5 P6 GND P8 P9 P10 P11 P12 P13 P14
XM36 P0 P1 VPERI VPERI PFET_01V8 L=0.06U W=1U NF=2 M=1
XM35 VPERI P3 P4 VPERI PFET_01V8 W=0.4U L=0.03U
XM3 P5 P6 GND GND NFET_01V8 W='0.2*1U' L=30N
XM56 GND P8 P9 GND NFET_01V8 L=0.06U W=0.6U NF=2 M=1
XM4 P0 P1 GND GND NFET_01V8 W='0.2*1U' L=40N
XM13 P0 P1 GND GND NFET_01V8 W='0.2*1U' L=40N
XM58 P10 P11 GND GND NFET_01V8 W=1U L=0.06U
XM55 P12 P6 P13 GND NFET_01V8 L=0.03U W=0.2U NF=2 M=1
XM59 P14 P6 GND GND NFET_01V8 L=0.06U W=0.2U NF=2 M=1
.ENDS BLK_006_SUB2

.SUBCKT BLK_008_SUB0 VDDL P1 P2 P3 P4 VDDH VSS P7
M2 VDDL P1 P2 VDDL PCH W='2*1U' L=30N
M13 P3 P4 VDDH VDDH PCH_25 L=0.06U NFIN=2 NF=2
M8 P2 P1 VSS VSS NCH L=0.04U W=2U NF=2 M=1
M6 P7 P4 VDDH VDDH PCH_25 L=0.03U W=1.5U NF=2 M=1
.ENDS BLK_008_SUB0

.subckt blk_009_sub0 p0 p1 p2 vddq dvss p5 p6 p7 p8 p9
xm20 p0 p1 p2 vddq pch_svt_mac l=0.06u nfin=30 nf=2
xm4 dvss p5 p6 dvss nch_svt_mac w=0.2u l=0.03u
xm18 p0 p7 p8 dvss nch_svt_mac w=1u l=0.03u
xm26 p9 p7 p6 dvss nch_svt_mac w=2u l=0.03u
.ends blk_009_sub0

.subckt blk_009_sub1 p0 p1 p2 vddq p4 p5 p6 p7 dvss p9
xm23 p0 p1 p2 vddq pch_svt_mac l=0.03u nfin=10 nf=2
xm29 p4 p5 p2 vddq pch_svt_mac l=0.06u nfin=10 nf=2
xc3 p6 p7 mimcap_sin c=2p
xm21 dvss p9 p4 dvss nch_svt_mac w='0.2*1u' l=30n
xc2 p6 p7 mimcap_sin c=2p
.ends blk_009_sub1

.subckt blk_010_sub0 p0 p1 dvss p3 p4 p5 p6 vperi p8 p9
xm1 p0 p1 dvss dvss nfet_01v8 l=0.03u w=3u nf=2 m=1
xm3 p3 p4 dvss dvss nfet_01v8 l=0.04u nfin=6 nf=2
xm11 p5 p3 p6 vperi pfet_01v8 w=0.6u l=0.03u
xm13 p8 p3 p6 vperi pfet_01v8 l=0.03u w=0.6u nf=2 m=1
xm18 vperi p1 p9 vperi pfet_01v8 l=0.04u w=3u nf=2 m=1
xm15 p3 p9 dvss dvss nfet_01v8 w=0.4u l=0.03u
.ends blk_010_sub0

.SUBCKT BLK_014_SUB0 P0 P1 P2 VBB P4 P5
XM6 P0 P1 P2 VBB NFET_01V8 W='1.5*1U' L=40N
XM7 P4 P1 P5 VBB NFET_01V8 L=0.06U NFIN=20 NF=2
.ENDS BLK_014_SUB0

.SUBCKT BLK_014_SUB1 P0 P1 P2 VBB P4 P5
XM10 P0 P1 P2 VBB NFET_01V8 W='1.5*1U' L=30N
XM2 P1 P4 P5 VBB NFET_01V8 W='0.6*1U' L=30N
.ENDS BLK_014_SUB1

.SUBCKT BLK_014_SUB2 P0 P1 P2 VBB P4 P5 VPP
XM8 P0 P1 P2 VBB NFET_01V8 W='1.5*1U' L=30N
XM3 P4 P5 P0 VPP PFET_01V8 W=0.4U L=0.03U
.ENDS BLK_014_SUB2

.subckt blk_015_sub0 p0 gnd p2
c5 p0 gnd 1p
r4 p2 p0 10k
.ends blk_015_sub0

.subckt blk_015_sub1 gnd p1 p2 p3
c6 gnd p1 1p
r12 p2 p3 10k
c7 p2 gnd 1p
.ends blk_015_sub1

.subckt blk_015_sub2 gnd p1 p2
c8 gnd p1 1p
c2 gnd p2 1p
.ends blk_015_sub2

.subckt blk_016_sub0 dvss vcc p2
m6 dvss vcc dvss dvss nch w=0.2u l=0.03u
m1 dvss p2 p2 dvss nch w=0.6u l=0.03u
.ends blk_016_sub0

.subckt blk_016_sub1 p0 dvss p2
m7 p0 p0 dvss dvss nch w=0.6u l=0.03u
d9 dvss p2 ndio area=0.1p
.ends blk_016_sub1

.subckt blk_016_sub2 dvss vcc p2
m10 dvss vcc dvss dvss nch w='0.2*1u' l=30n
m5 p2 p2 vcc vcc pch w=2u l=0.06u
.ends blk_016_sub2

.subckt blk_017_sub0 p0 p1 p2 vss vperi p5 p6 p7 p8
xm24 p0 p1 p2 vss nch_svt_mac w='3*1u' l=60n
xm1 vperi p5 p6 vperi pch_svt_mac w=1.5u l=0.03u
xm17 vperi p7 p5 vperi pch_svt_mac l=0.06u nfin=6 nf=2
r23 p8 p6 0.02
xm2 vperi p7 p5 vperi pch_svt_mac w='0.6*1u' l=60n
xm3 p2 p7 vperi vperi pch_svt_mac l=0.04u w=3u nf=2 m=1
.ends blk_017_sub0

.subckt blk_017_sub1 p0 p1 p2 vss p4 p5
xm14 p0 p1 p2 vss nch_svt_mac l=0.04u w=0.6u nf=2 m=1
xm7 vss p4 p5 vss nch_svt_mac w=0.6u l=0.06u
.ends blk_017_sub1

.SUBCKT BLK_018_SUB0 VSS P1 P2 P3 VDDIO P5
XM8 VSS P1 P2 VSS NFET_01V8 L=0.04U W=0.6U NF=2 M=1
XM10 P3 P2 VSS VSS NFET_25UD18_MAC L=0.04U W=1U NF=2 M=1
XM12 VDDIO P5 P3 VDDIO PFET_25UD18_MAC W='0.6*1U' L=60N
XM5 P2 P1 VSS VSS NFET_01V8 L=0.04U NFIN=6 NF=2
.ENDS BLK_018_SUB0

.SUBCKT BLK_018_SUB1 VDDIO P1 P2 VSS P4
XM9 VDDIO P1 P2 VDDIO PFET_25UD18_MAC W=2U L=0.03U
XM1 VSS P4 P2 VSS NFET_25UD18_MAC W='0.6*1U' L=30N
XM6 VDDIO P1 P2 VDDIO PFET_25UD18_MAC W=2U L=0.03U
.ENDS BLK_018_SUB1

.subckt blk_020_sub0 p0 p1 p2 vss p4 p5
m13 p0 p1 p2 vss nch w='0.4*1u' l=60n
m5 p4 p5 vss vss nch w=0.4u l=0.04u
.ends blk_020_sub0

.subckt blk_020_sub1 dvdd p1 p2 p3 p4 p5 vss p7 p8
m7 dvdd p1 p2 dvdd pch w=3u l=0.03u
m2 p3 p4 p5 vss nch w=0.4u l=0.06u
m6 p7 p8 vss vss nch l=0.04u w=0.4u nf=2 m=1
.ends blk_020_sub1

.subckt blk_023_sub0 p0 p1 p2 vss p4 p5 vdd p7
m9 p0 p1 p2 vss nmos_lvt l=0.06u nfin=10 nf=2
m5 p4 p5 vdd vdd pmos_lvt w=0.4u l=0.04u
m7 vdd p2 p7 vdd pmos_lvt l=0.03u w=0.6u nf=2 m=1
.ends blk_023_sub0

.subckt blk_023_sub1 vss p1 p2 p3 p4
m6 vss p1 p2 vss nmos_lvt w='3*1u' l=30n
m4 vss p3 p4 vss nmos_lvt w='0.6*1u' l=60n
.ends blk_023_sub1

.SUBCKT BLK_027_SUB0 P0 P1 DVSS VDD_CORE
M7 P0 P1 DVSS DVSS NMOS_LVT W='3*1U' L=40N
M17 DVSS VDD_CORE DVSS DVSS NMOS_LVT L=0.03U NFIN=2 NF=2
.ENDS BLK_027_SUB0

.subckt blk_029_sub0 vperi p1 p2 p3 p4 gnd p6 p7 p8 p9 p10 p11 p12 p13
xm25 vperi p1 p2 vperi pch_svt_mac w=2u l=0.06u
xm12 p3 p4 gnd gnd nch_svt_mac l=0.06u w=0.4u nf=2 m=1
xm5 p6 p7 p3 gnd nch_svt_mac w=2u l=0.03u
xm11 p8 p9 gnd gnd nch_svt_mac l=0.04u nfin=4 nf=2
xm13 p10 p11 vperi vperi pch_svt_mac w='0.4*1u' l=30n
xm18 gnd p9 p11 gnd nch_svt_mac l=0.03u w=2u nf=2 m=1
xm1 gnd p6 p12 gnd nch_svt_mac l=0.06u nfin=2 nf=2
xm10 p2 p9 p11 vperi pch_svt_mac l=0.04u nfin=30 nf=2
xm4 p9 p13 gnd gnd nch_svt_mac l=0.06u nfin=4 nf=2
.ends blk_029_sub0

.subckt blk_029_sub1 gnd p1 p2 p3 p4 vperi p6
xm19 gnd p1 p2 gnd nch_svt_mac l=0.03u w=0.4u nf=2 m=1
xm8 p3 p4 vperi vperi pch_svt_mac l=0.04u w=0.2u nf=2 m=1
xm17 p2 p1 vperi vperi pch_svt_mac l=0.03u w=0.4u nf=2 m=1
xm6 p6 p1 gnd gnd nch_svt_mac l=0.03u w=3u nf=2 m=1
.ends blk_029_sub1

.SUBCKT BLK_033_SUB0 PIN90 P1 P2 P3 P4 P5 PIN91 P7 P8
XM19 PIN90 P1 P2 PIN90 PCH_SVT_MAC W=2U L=0.06U
XR24 P3 P4 RPPOLYWO L=10U W=1U
XR9 P5 PIN91 RPPOLYWO L=60U W=1U
XM2 P7 P8 P8 PIN91 NCH_SVT_MAC L=0.06U NFIN=20 NF=2
.ENDS BLK_033_SUB0

.SUBCKT BLK_033_SUB1 P0 P1 PIN91 P3 P4 P5 P6 P7 P8 PIN90
XR10 P0 P1 RPPOLYWO L=60U W=1U
XM15 PIN91 P3 P4 PIN91 NCH_SVT_MAC W=2U L=0.06U
XM17 P5 PIN91 P6 PIN91 NCH_SVT_MAC L=0.03U NFIN=2 NF=2
XM1 P7 P8 PIN90 PIN90 PCH_SVT_MAC W='1.5*1U' L=40N
.ENDS BLK_033_SUB1

.subckt blk_034_sub0 p0 vss vdd_core p3 p4 p5 p6 p7 p8 p9 p10
xr24 p0 vss rppolywo l=100u w=1u
xm10 vdd_core p3 p3 vdd_core pfet_01v8 w='1*1u' l=30n
xc12 p4 p5 mimcap_sin c=3p
xm17 p6 p0 p3 vss nfet_01v8 w='0.2*1u' l=60n
xm7 vss p5 p7 vdd_core pfet_01v8 l=0.06u nfin=6 nf=2
xm23 vss p8 p8 vss nfet_01v8 w=2u l=0.03u
xc19 p5 p4 mimcap_sin c=3p
xr15 p9 p10 rppolywo l=100u w=1u
.ends blk_034_sub0

.subckt blk_034_sub1 vdd_core p1 p2 vss p4 p5 p6 p7 p8
xm3 vdd_core p1 p2 vdd_core pfet_01v8 l=0.03u nfin=2 nf=2
d26 vss p4 ndio area=0.1p
xm22 p5 p6 p7 vss nfet_01v8 w='3*1u' l=60n
xm2 vdd_core p8 p5 vdd_core pfet_01v8 l=0.03u nfin=10 nf=2
.ends blk_034_sub1

.subckt blk_034_sub2 vss p1 p2 p3 p4 p5 p6 p7
xm21 vss p1 p2 vss nfet_01v8 l=0.06u nfin=15 nf=2
xc4 p3 p4 mimcap_sin c=3p
xr18 p5 p4 rppolywo l=100u w=1u
xm8 p6 vss p7 vss nfet_01v8 l=0.03u nfin=2 nf=2
.ends blk_034_sub2

.SUBCKT BLK_035_SUB0 VDDQ P1 P2 DVSS P4 P5 P6 P7 P8 P9 P10
M29 VDDQ P1 P2 VDDQ PMOS_LVT W='0.4*1U' L=40N
M23 DVSS P4 P5 DVSS NMOS_LVT W='0.2*1U' L=30N
M43 VDDQ P6 P7 VDDQ PMOS_LVT W=0.2U L=0.03U
M11 P8 P5 P9 DVSS NMOS_LVT W=0.4U L=0.03U
M7 DVSS P10 P6 DVSS NMOS_LVT L=0.03U NFIN=20 NF=2
M42 P8 P5 VDDQ VDDQ PMOS_LVT W='0.4*1U' L=30N
.ENDS BLK_035_SUB0

.subckt blk_036_sub0 vperi p1 p2 p3 vssq
m2 vperi p1 p2 vperi pch w='1*1u' l=30n
m5 vperi p1 p1 vperi pch w=1.5u l=0.03u
r13 p3 p2 0.02
m3 vssq p3 p3 vssq nch w='1*1u' l=30n
.ends blk_036_sub0

.subckt blk_038_sub0 vss p1 p2 p3 p4 vperi p6 p7 p8 p9
xm32 vss p1 p2 vss nfet_01v8 w=0.2u l=0.06u
xm7 p3 p4 vperi vperi pfet_01v8 l=0.06u w=0.2u nf=2 m=1
xm30 vperi p6 p4 vperi pfet_01v8 w='0.4*1u' l=60n
xm4 vss p3 p1 vss nfet_01v8 l=0.06u w=0.2u nf=2 m=1
xm19 p4 p6 vperi vperi pfet_01v8 w=0.4u l=0.06u
xm25 p7 p8 vperi vperi pfet_01v8 w=3u l=0.03u
xm12 p9 p4 vss vss nfet_01v8 l=0.04u w=2u nf=2 m=1
.ends blk_038_sub0

.subckt blk_038_sub1 p0 p1 vss p3 p4 p5 p6 p7 p8 p9 p10 vperi
xm21 p0 p1 vss vss nfet_01v8 w='0.2*1u' l=60n
xm14 p3 p4 p5 vss nfet_01v8 w=1u l=0.06u
xm20 vss p6 p4 vss nfet_01v8 l=0.06u w=0.4u nf=2 m=1
xm11 vss p6 p7 vss nfet_01v8 l=0.03u w=0.4u nf=2 m=1
xm9 p8 p0 vss vss nfet_01v8 l=0.06u nfin=2 nf=2
xm35 p9 p10 vperi vperi pfet_01v8 w=0.6u l=0.03u
xm29 p4 p6 vperi vperi pfet_01v8 l=0.03u nfin=30 nf=2
.ends blk_038_sub1

.subckt blk_038_sub2 vperi p1 p2 p3 vss p5 p6 p7 p8 p9 p10 p11
xm16 vperi p1 p2 vperi pfet_01v8 l=0.03u nfin=20 nf=2
xm5 p2 p3 vperi vperi pfet_01v8 l=0.03u nfin=30 nf=2
xm6 vss p5 p6 vss nfet_01v8 w=3u l=0.04u
xm27 vss p2 p7 vss nfet_01v8 w=0.4u l=0.03u
xm2 p8 p3 p2 vss nfet_01v8 w='0.2*1u' l=40n
xm1 p9 p10 p11 vss nfet_01v8 l=0.06u w=1u nf=2 m=1
.ends blk_038_sub2

.subckt blk_041_sub0 p0 p1 dvss vdd_core p4 p5 p6 p7
xm21 p0 p1 dvss dvss nch_svt_mac l=0.03u w=1.5u nf=2 m=1
xm28 p0 p1 vdd_core vdd_core pch_svt_mac l=0.04u w=0.2u nf=2 m=1
xm19 p4 p0 p5 vdd_core pch_svt_mac l=0.03u w=1.5u nf=2 m=1
xm35 dvss p6 p7 dvss nch_svt_mac w='1.5*1u' l=30n
.ends blk_041_sub0

.subckt blk_044_sub0 p0 p1 p2 vddq vss p5 p6
m21 p0 p1 p2 vddq pch w=0.6u l=0.06u
m19 vss p2 p2 vss nch l=0.06u w=3u nf=2 m=1
m4 vss p2 p5 vss nch l=0.03u nfin=6 nf=2
m12 p6 p5 vss vss nch l=0.06u nfin=10 nf=2
.ends blk_044_sub0

.subckt blk_044_sub1 p0 p1 p2 vddq p4
m8 p0 p1 p2 vddq pch w='0.6*1u' l=60n
m5 vddq p1 p4 vddq pch w=2u l=0.06u
.ends blk_044_sub1

.subckt blk_047_sub0 vdd2 p1 p2 p3 dvss p5 p6 p7
m5 vdd2 p1 p2 vdd2 pmos_lvt_25 w='0.6*1u' l=30n
m13 p2 p3 dvss dvss nmos_lvt_25 w='0.2*1u' l=40n
m21 p5 dvss p3 dvss nmos_lvt l=0.03u w=0.2u nf=2 m=1
m4 p6 p1 p7 vdd2 pmos_lvt_25 w=1.5u l=0.03u
.ends blk_047_sub0

.subckt blk_047_sub1 dvss p1 p2 vddl p4 p5 p6 vdd2
m7 dvss p1 p2 dvss nmos_lvt_25 w=2u l=0.03u
m18 vddl p1 p4 vddl pmos_lvt w=1.5u l=0.03u
m14 dvss p5 p6 dvss nmos_lvt_25 w=1u l=0.03u
m10 vdd2 p2 p5 vdd2 pmos_lvt_25 l=0.03u nfin=6 nf=2
.ends blk_047_sub1

.subckt blk_048_sub0 p0 p1 p2
c8 p0 p1 5p
r1 p2 p0 0.02
.ends blk_048_sub0

.subckt blk_049_sub0 p0 p1 p2 vssq p4
xm5 p0 p1 p2 vssq nch_svt_mac w='1*1u' l=40n
xm8 p2 p4 vssq vssq nch_svt_mac l=0.03u nfin=10 nf=2
.ends blk_049_sub0

.subckt blk_050_sub0 p0 p1 pin90 p3 p4 pin91 p6 p7
xm9 p0 p1 pin90 pin90 pfet_01v8 l=0.06u nfin=15 nf=2
xm2 p3 p4 pin91 pin91 nfet_01v8 l=0.06u nfin=10 nf=2
xm15 pin91 p4 p3 pin91 nfet_01v8 l=0.06u w=1u nf=2 m=1
xm4 pin90 p1 p1 pin90 pfet_01v8 w=3u l=0.03u
xc6 p6 p7 mimcap_sin c=1p
.ends blk_050_sub0

.subckt blk_050_sub1 pin91 p1 p2 p3 pin90
xm3 pin91 p1 p2 pin91 nfet_01v8 w='0.6*1u' l=30n
xm18 p3 p3 pin90 pin90 pfet_01v8 w=3u l=0.03u
.ends blk_050_sub1

.subckt blk_050_sub2 pin91 p1 p2 p3 p4 pin90 p6
xm19 pin91 p1 p2 pin91 nfet_01v8 l=0.06u nfin=10 nf=2
xm12 p3 p4 pin90 pin90 pfet_01v8 w='0.6*1u' l=30n
xm16 p2 p2 pin91 pin91 nfet_01v8 l=0.04u w=1.5u nf=2 m=1
xm14 p3 p2 pin91 pin91 nfet_01v8 l=0.03u nfin=6 nf=2
xc5 p6 p3 mimcap_sin c=1p
.ends blk_050_sub2

.SUBCKT BLK_052_SUB0 P0 P1 P2 DVDD P4 VSS P6 P7 P8 P9
M10 P0 P1 P2 DVDD PCH W='0.6*1U' L=60N
M24 P0 P4 VSS VSS NCH W='1.5*1U' L=30N
M8 P6 P1 P7 VSS NCH W=3U L=0.03U
M18 P6 P1 P8 VSS NCH L=0.03U NFIN=30 NF=2
M4 P9 P1 DVDD DVDD PCH W='0.6*1U' L=30N
M22 P6 P1 P7 VSS NCH W='3*1U' L=30N
.ENDS BLK_052_SUB0

.SUBCKT BLK_052_SUB1 DVDD P1 P2 P3
M29 DVDD P1 P2 DVDD PCH W=1U L=0.04U
M13 P3 DVDD DVDD DVDD PCH L=0.03U NFIN=2 NF=2
.ENDS BLK_052_SUB1

.SUBCKT BLK_052_SUB2 VSS P1 P2 P3 P4 P5 P6 P7 P8 DVDD
M16 VSS P1 P2 VSS NCH L=0.06U NFIN=6 NF=2
M3 P1 P3 P4 VSS NCH L=0.03U W=3U NF=2 M=1
M26 VSS P5 P6 VSS NCH W=0.4U L=0.03U
M17 P4 P3 P1 VSS NCH L=0.03U W=3U NF=2 M=1
M6 P7 P3 VSS VSS NCH L=0.03U W=1.5U NF=2 M=1
M15 P7 P8 P5 VSS NCH W=3U L=0.04U
M14 P5 P3 DVDD DVDD PCH L=0.03U NFIN=6 NF=2
M25 P4 P5 VSS VSS NCH L=0.03U W=0.4U NF=2 M=1
.ENDS BLK_052_SUB2

.subckt blk_053_sub0 p0 p1 p2 vss p4 p5 p6 p7 p8 p9
xm9 p0 p1 p2 vss nch_svt_mac l=0.04u nfin=2 nf=2
xm4 vss p4 p5 vss nch_svt_mac w='3*1u' l=30n
xm2 p5 p6 p7 vss nch_svt_mac l=0.04u w=1u nf=2 m=1
xm12 vss p8 p9 vss nch_svt_mac w=0.4u l=0.04u
.ends blk_053_sub0

.subckt blk_053_sub1 p0 p1 p2 vperi p4 p5 vss p7
xm6 p0 p1 p2 vperi pch_svt_mac w=0.2u l=0.04u
xm10 p4 p5 vperi vperi pch_svt_mac w=0.4u l=0.03u
xm14 vss p4 p1 vss nch_svt_mac l=0.03u nfin=6 nf=2
xm7 vperi p5 p7 vperi pch_svt_mac l=0.03u w=3u nf=2 m=1
.ends blk_053_sub1

.SUBCKT BLK_054_SUB0 VDDQ P1 P2 P3 P4 VSSQ P6 P7 P8 P9 P10 P11 P12 P13 P14 P15 P16 P17
XM12 VDDQ P1 P2 VDDQ PFET_01V8 W=0.2U L=0.06U
XM32 P3 P4 VSSQ VSSQ NFET_01V8 W=0.2U L=0.06U
XM19 P2 P6 P7 VDDQ PFET_01V8 L=0.06U W=3U NF=2 M=1
XM25 P8 P9 VDDQ VDDQ PFET_01V8 W=2U L=0.03U
XM23 VSSQ P10 P11 VSSQ NFET_01V8 L=0.03U NFIN=20 NF=2
XM1 P12 P3 P13 VDDQ PFET_01V8 L=0.03U NFIN=20 NF=2
XM16 P7 P6 P2 VDDQ PFET_01V8 W='3*1U' L=60N
XM36 P10 P6 P14 VDDQ PFET_01V8 W=0.2U L=0.03U
XM44 VSSQ P9 P15 VSSQ NFET_01V8 L=0.03U W=0.4U NF=2 M=1
XM37 P7 P6 P16 VSSQ NFET_01V8 L=0.03U W=0.2U NF=2 M=1
XM8 P6 P3 P17 VDDQ PFET_01V8 L=0.03U W=0.6U NF=2 M=1
XM26 VDDQ P4 P3 VDDQ PFET_01V8 L=0.04U W=0.2U NF=2 M=1
.ENDS BLK_054_SUB0

.subckt blk_056_sub0 p0 p1 p2 pin93 p4 p5 p6 p7 p8 pin92 p10
m1 p0 p1 p2 pin93 nch l=0.03u nfin=30 nf=2
m9 p0 p4 p5 pin93 nch l=0.04u nfin=10 nf=2
m13 p2 p6 p7 pin93 nch l=0.03u w=2u nf=2 m=1
m5 p2 p6 p8 pin92 pch l=0.03u w=1u nf=2 m=1
m4 p5 p4 p10 pin93 nch w='0.6*1u' l=30n
.ends blk_056_sub0

.SUBCKT BLK_060_SUB0 P0 P1 P2 P3 P4 VSS P6
R12 P0 P1 0.02
R3 P2 P3 2K
M15 P4 P1 VSS VSS NCH W=3U L=0.04U
R10 P3 P6 2K
M11 VSS P0 P0 VSS NCH W=1.5U L=0.04U
.ENDS BLK_060_SUB0

.SUBCKT BLK_060_SUB1 VDD_CORE P1 P2 P3 P4
M5 VDD_CORE P1 P2 VDD_CORE PCH L=0.03U W=1U NF=2 M=1
C14 P3 P4 1P
.ENDS BLK_060_SUB1

.subckt blk_064_sub0 vperi p1 p2 vss p4 p5 p6 p7 p8 p9 p10 p11
m5 vperi p1 p2 vperi pch l=0.06u w=0.2u nf=2 m=1
m4 vss p4 p5 vss nch l=0.06u nfin=30 nf=2
m9 p4 p2 p6 vss nch w='0.4*1u' l=40n
m10 p7 p2 p6 vss nch w='0.4*1u' l=40n
m2 p1 p8 vss vss nch w='0.4*1u' l=60n
m15 vperi p9 p8 vperi pch w='2*1u' l=40n
m23 p10 p11 vperi vperi pch l=0.06u w=2u nf=2 m=1
m19 p10 p11 vperi vperi pch w='2*1u' l=60n
.ends blk_064_sub0

.subckt blk_064_sub1 p0 p1 vperi p3 p4 vss p6 p7
m22 p0 p1 vperi vperi pch w='2*1u' l=40n
m20 p3 p4 vss vss nch w='3*1u' l=30n
m3 p6 p7 vss vss nch w=3u l=0.06u
.ends blk_064_sub1

.subckt blk_076_sub0 p0 p1 p2 dvss p4
m13 p0 p1 p2 dvss nch w='0.6*1u' l=30n
m5 p4 p2 dvss dvss nch l=0.04u nfin=30 nf=2
.ends blk_076_sub0

.subckt blk_076_sub1 dvss p1 p2 p3 p4
m12 dvss p1 p2 dvss nch l=0.03u nfin=4 nf=2
m4 p3 p4 p2 dvss nch w='0.6*1u' l=30n
.ends blk_076_sub1

.subckt blk_077_sub0 p0 p1 p2 vss p4 p5 vdd_core p7 p8 p9 p10 p11 p12 p13
xm14 p0 p1 p2 vss nch_svt_mac w=1u l=0.06u
xm19 p0 p1 p4 vss nch_svt_mac w='1*1u' l=60n
xm25 vss p5 p1 vss nch_svt_mac l=0.03u nfin=2 nf=2
xm17 vdd_core p5 p1 vdd_core pch_svt_mac w='2*1u' l=40n
xm23 p7 p5 p8 vdd_core pch_svt_mac w='0.6*1u' l=30n
xm11 vss p9 p2 vss nch_svt_mac w='1*1u' l=60n
xm18 p8 p10 p11 vdd_core pch_svt_mac w='0.4*1u' l=30n
xm6 vss p5 p1 vss nch_svt_mac w=0.2u l=0.03u
xm33 p12 p5 p0 vss nch_svt_mac l=0.06u nfin=20 nf=2
xm2 p8 p1 vdd_core vdd_core pch_svt_mac l=0.03u nfin=15 nf=2
xm27 p13 p5 p7 vdd_core pch_svt_mac w='0.6*1u' l=30n
.ends blk_077_sub0

.subckt blk_078_sub0 p0 p1 vss p3 p4 vperi p6 p7 p8 p9 p10
xm29 p0 p1 vss vss nfet_01v8 w=1u l=0.04u
xm37 p3 p1 p4 vperi pfet_01v8 w='3*1u' l=30n
xm25 p6 p1 p7 vperi pfet_01v8 w=1u l=0.03u
xm4 vperi p1 p0 vperi pfet_01v8 w=0.6u l=0.04u
xm12 vperi p3 p7 vperi pfet_01v8 l=0.06u nfin=20 nf=2
xm27 p8 p4 vperi vperi pfet_01v8 l=0.03u w=0.6u nf=2 m=1
xm22 p8 p4 vss vss nfet_01v8 w='2*1u' l=40n
xm1 p9 p10 vss vss nfet_01v8 w='2*1u' l=60n
xm31 p6 p0 p7 vss nfet_01v8 w=2u l=0.04u
.ends blk_078_sub0

.subckt blk_082_sub0 vperi p1 p2 dvss p4
xc9 vperi p1 mimcap_sin c=2p
xm14 vperi p1 p2 vperi pfet_01v8 w='1.5*1u' l=60n
xm17 dvss p4 p1 dvss nfet_01v8 l=0.06u nfin=6 nf=2
.ends blk_082_sub0

.subckt blk_084_sub0 p0 gnd p2 p3 p4 vperi
m5 p0 gnd p2 gnd nch w='0.2*1u' l=30n
m18 p3 p4 vperi vperi pch l=0.03u w=0.4u nf=2 m=1
.ends blk_084_sub0

.SUBCKT BLK_087_SUB0 P0 P1 P2 PIN91 P4 P5 PIN90 P7 P8
M6 P0 P1 P2 PIN91 NMOS_LVT W=1U L=0.04U
M13 P4 P5 PIN91 PIN91 NMOS_LVT L=0.06U W=3U NF=2 M=1
M8 PIN91 PIN90 PIN91 PIN91 NMOS_LVT W=0.2U L=0.03U
M7 PIN90 P7 P8 PIN90 PMOS_LVT L=0.06U W=0.6U NF=2 M=1
M11 P0 P5 PIN91 PIN91 NMOS_LVT L=0.06U W=3U NF=2 M=1
.ENDS BLK_087_SUB0

.SUBCKT BLK_087_SUB1 P0 P1 P2 PIN91 P4 P5 PIN90 P7
M10 P0 P1 P2 PIN91 NMOS_LVT W='1.5*1U' L=30N
M14 P4 P5 PIN90 PIN90 PMOS_LVT W='0.2*1U' L=60N
M1 PIN90 P7 P4 PIN90 PMOS_LVT L=0.03U W=1.5U NF=2 M=1
.ENDS BLK_087_SUB1

.SUBCKT BLK_087_SUB2 PIN90 P1 P2
M12 PIN90 P1 P2 PIN90 PMOS_LVT W=0.2U L=0.06U
M5 PIN90 P1 P2 PIN90 PMOS_LVT L=0.06U NFIN=2 NF=2
.ENDS BLK_087_SUB2

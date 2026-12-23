* demo candidates, style 2

.subckt blk_001 x201_i pin91 x300_i x284_i pin90 x51_i
r9 x68_i x51_i 0.02
xm1 x154_i x377_i x300_i pin90 pch_svt_mac l=0.03u nfin=4 nf=2
xm7 pin90 x316_i x51_i pin90 pch_svt_mac
+ l=0.06u nfin=15 nf=2
xm10 x51_i x316_i pin90 pin90 pch_svt_mac l=0.06u w=1.5u nf=2 m=1
xm15 x154_i x284_i x300_i pin91 nch_svt_mac
+ l=0.03u nfin=10 nf=2
xm6 x300_i x284_i x154_i pin91 nch_svt_mac l=0.03u w=1u nf=2 m=1
xm12 x154_i x377_i x300_i pin90 pch_svt_mac w='0.4*1u' l=30n
xm11 x316_i x154_i pin90 pin90 pch_svt_mac w='0.6*1u' l=60n
xm8 x201_i x377_i x154_i pin91 nch_svt_mac
+ l=0.03u w=2u nf=2 m=1
xi0 x316_i x154_i pin91 x201_i x284_i pin90 x300_i x377_i blk_001_sub0
xm17 pin90 x284_i x377_i pin90 pch_svt_mac
+ l=0.03u nfin=4 nf=2
xm14 x154_i x377_i x300_i pin90
+ pch_svt_mac l=0.03u nfin=4 nf=2
xm5 pin91 x284_i x377_i pin91 nch_svt_mac l=0.06u nfin=2 nf=2
xm3 x68_i x316_i pin91 pin91 nch_svt_mac
+ l=0.06u w=0.2u nf=2 m=1
xm4 x377_i x284_i pin90 pin90 pch_svt_mac l=0.03u nfin=4 nf=2
.ends blk_001

.SUBCKT BLK_005 VCC NET274 VSS NET147 NET388 NET391
XM1 NET391 NET274 NET142 VSS NCH_SVT_MAC W=0.4U L=0.04U
XM5 VSS VSS NET388 VSS NCH_SVT_MAC L=0.03U NFIN=2 NF=2
XM14 NET391 NET339 VCC VCC PCH_SVT_MAC L=0.06U W=0.6U NF=2 M=1
XM8 NET391 NET274 NET142 VSS NCH_SVT_MAC L=0.04U W=0.4U NF=2 M=1
R4 NET339 NET25 0.02
XR12 NET287 NET189 RPPOLYWO L=1U W=1U
XI0 NET370 NET388 NET189 VSS VCC NET25 NET147 NET287 BLK_005_SUB0
XM11 VSS NET388 NET370 VSS NCH_SVT_MAC
+ L=0.06U W=0.2U NF=2 M=1
XM6 NET25 NET339 VCC VCC PCH_SVT_MAC W='0.4*1U' L=30N $ CHECKED
XR7 NET142 NET344 RPPOLYWO L=1U W=1U
XR10 NET189 NET344 RPPOLYWO L=1U W=1U
.ENDS BLK_005

.subckt blk_009 net0298 net0191 net03 net050 net0236 net056 vddq net0210 dvss
xm15 net0195 net0298 net0152 dvss nch_svt_mac w='1*1u' l=30n
xm24 net0207 net0195 net046 vddq pch_svt_mac l=0.03u w=0.6u nf=2 m=1
xm16 net0263 net0195 vddq vddq pch_svt_mac
+ l=0.03u nfin=6 nf=2
xc6 net0195 net0236 mimcap_sin c=2p
xm28 vddq net0368 net0313 vddq pch_svt_mac w='0.6*1u' l=40n
xm7 dvss net056 net0105 dvss nch_svt_mac w='0.2*1u' l=30n
xm5 net0152 net0191 net0371 vddq pch_svt_mac l=0.03u w=1u nf=2 m=1
xc30 net0236 net0195 mimcap_sin c=2p
xm14 dvss dvss net0236 dvss nch_svt_mac l=0.03u nfin=2 nf=2
xm1 net0236 net0195 net046 vddq pch_svt_mac w='0.6*1u' l=30n
xm12 net0195 net0298 net0152 dvss nch_svt_mac w=1u l=0.03u
xm17 net0105 net056 dvss dvss nch_svt_mac w='0.2*1u' l=30n
xm9 net0371 net0191 net0152 vddq pch_svt_mac l=0.03u w=1u nf=2 m=1
xm31 net0362 net03 net0368 vddq pch_svt_mac l=0.04u nfin=20 nf=2
xm8 net0371 net0210 vddq vddq pch_svt_mac w='0.2*1u' l=30n
xm22 net0362 net0368 vddq vddq pch_svt_mac l=0.04u w=0.4u nf=2 m=1
xm32 dvss net056 net0152 dvss nch_svt_mac w='1.5*1u' l=40n
r25 net0263 net0207 0.02
xi1 net0152 net0191 net0371 vddq net0105 net050 net0236 net0195 dvss net056 blk_009_sub1
xm27 net0105 net050 net0371 vddq pch_svt_mac w='1*1u' l=60n
xm13 net0236 net056 dvss dvss nch_svt_mac l=0.04u w=0.4u nf=2 m=1
xm10 dvss net056 net0236 dvss nch_svt_mac
+ l=0.04u w=0.4u nf=2 m=1
xi0 net0195 net03 net0313 vddq dvss net056 net0105 net0298 net0152 net0368 blk_009_sub0
xm19 net0152 net0191 net0371 vddq pch_svt_mac w=1u l=0.03u
xm11 net0195 net0298 net0152 dvss
+ nch_svt_mac l=0.03u nfin=10 nf=2
.ends blk_009

.subckt blk_013 net0221 net0300 net0108 net0109 net079 vssq vperi net080 net02
xm14 net0221 net080 vperi vperi pch_svt_mac l=0.03u nfin=6 nf=2
xm15 net081 net080 vssq vssq nch_svt_mac
+ l=0.03u w=0.2u nf=2 m=1
xm4 net032 net080 vperi vperi pch_svt_mac w='1.5*1u' l=40n
xm20 vperi net0108 net0221 vperi pch_svt_mac w='2*1u' l=60n
xm18 net032 net02 net0311 vssq nch_svt_mac l=0.03u nfin=15 nf=2
xm11 net032 net0109 net0285 vssq nch_svt_mac l=0.06u nfin=4 nf=2
xm19 net0259 net0300 net0311 vssq nch_svt_mac l=0.03u nfin=6 nf=2
xm3 net0259 net0221 net0108 vssq nch_svt_mac w='1.5*1u' l=40n
xm12 net0259 net0300 net0311 vssq nch_svt_mac l=0.03u nfin=6 nf=2
xm17 net0108 net0221 net0259 vssq nch_svt_mac w=1.5u l=0.04u
xm8 vperi net080 net0259 vperi pch_svt_mac l=0.03u nfin=10 nf=2
xm2 net0311 net02 net032 vssq nch_svt_mac l=0.03u w=1.5u nf=2 m=1
xm1 vperi net0221 net0108 vperi pch_svt_mac w='1*1u' l=30n
xm22 net0285 net080 vssq vssq nch_svt_mac w='0.2*1u' l=40n
xm9 net0285 net079 net0259 vssq nch_svt_mac l=0.04u nfin=30 nf=2
xm10 net0311 net0300 net0259 vssq nch_svt_mac w=0.6u l=0.03u
xm5 net081 net080 net0311 vssq nch_svt_mac w='0.2*1u' l=30n
xm21 net0311 net02 net032 vssq nch_svt_mac w='1.5*1u' l=30n
xm13 vperi net080 net0108 vperi pch_svt_mac l=0.03u w=0.4u nf=2 m=1
xm16 net0221 net0108 net032 vssq nch_svt_mac w='0.4*1u' l=40n
xm7 net032 net02 net0311 vssq nch_svt_mac w='1.5*1u' l=30n
xm6 net0259 net0300 net0311 vssq nch_svt_mac w=0.6u l=0.03u
.ends blk_013

.subckt blk_017 n143 vperi n286 vss n137 n292 n149 n016
xm9 vperi n322 n343 vperi pch_svt_mac w='1.5*1u' l=30n
xm4 n343 n322 n025 vss nch_svt_mac w=1u l=0.06u
xm10 n025 n292 vperi vperi pch_svt_mac w='3*1u' l=40n
xm21 n343 n292 vperi vperi pch_svt_mac l=0.06u nfin=6 nf=2
xm11 n025 n292 vperi vperi pch_svt_mac w=3u l=0.04u
xi1 n102 n343 n322 vss n042 n137 blk_017_sub1
xm22 n042 n292 vperi vperi pch_svt_mac w='1*1u' l=40n
xm15 n143 n343 vperi vperi pch_svt_mac w='3*1u' l=40n
xm5 vperi n292 n343 vperi pch_svt_mac l=0.06u nfin=6 nf=2
xi0 n344 n149 n025 vss vperi n343 n042 n292 n322 blk_017_sub0
xm6 n102 n292 vperi vperi pch_svt_mac l=0.03u w=1u nf=2 m=1
xm13 n137 n042 vperi vperi pch_svt_mac l=0.03u nfin=2 nf=2
xm20 n160 n016 n102 vss nch_svt_mac w='1.5*1u' l=30n
xm18 n232 n292 vss vss nch_svt_mac w=0.6u l=0.03u
xm8 vss n343 n143 vss nch_svt_mac l=0.06u w=3u nf=2 m=1
xm16 n344 n016 n160 vss nch_svt_mac w='1.5*1u' l=30n
xm19 n232 n286 n344 vss nch_svt_mac l=0.03u w=0.4u nf=2 m=1 $ checked
xm12 vperi n292 n025 vperi pch_svt_mac w='3*1u' l=40n
.ends blk_017

.SUBCKT BLK_021 N128 N189 GND N092 VDD
XM2 VDD N128 N092 GND NCH_SVT_MAC W='0.6*1U' L=30N
XM3 N092 N189 GND GND NCH_SVT_MAC W='0.6*1U' L=30N
XM5 GND N189 N280 GND NCH_SVT_MAC W=0.6U L=0.03U
XM4 GND N189 N092 GND NCH_SVT_MAC W='0.6*1U' L=30N
XM1 N189 N189 N280 GND NCH_SVT_MAC W='0.6*1U' L=30N
.ENDS BLK_021

.subckt blk_025 x322_i vdd dvss
q23 dvss dvss x246_i pnp5 area=1
xm1 x277_i x246_i x53_i vdd pch_svt_mac l=0.04u nfin=15 nf=2
xm7 dvss vdd dvss dvss nch_svt_mac w=0.2u l=0.03u
xm37 x280_i x292_i x116_i vdd pch_svt_mac w=1.5u l=0.06u
xc14 vdd x53_i mimcap_sin c=2p
xm33 x280_i x280_i dvss dvss nch_svt_mac l=0.03u nfin=20 nf=2
xm8 x292_i x53_i vdd vdd pch_svt_mac w='0.6*1u' l=40n
xc28 vdd x53_i mimcap_sin c=2p
xr36 x43_i x312_i rppolywo l=95u w=1u
xm3 x53_i x280_i dvss dvss nch_svt_mac l=0.06u nfin=6 nf=2
xm24 x229_i x322_i dvss dvss nch_svt_mac w='2*1u' l=30n
xm12 x277_i vdd vdd vdd pch_svt_mac l=0.03u nfin=2 nf=2
xm25 x229_i dvss vdd vdd pch_svt_mac l=0.04u w=0.4u nf=2 m=1
xm35 dvss x280_i x280_i dvss nch_svt_mac w=2u l=0.03u
xm30 vdd x53_i x228_i vdd pch_svt_mac w=1u l=0.03u
q11 dvss dvss x64_i pnp5 area=1
xm20 vdd x53_i x246_i vdd pch_svt_mac l=0.03u w=0.4u nf=2 m=1
xm26 dvss x229_i x53_i dvss nch_svt_mac w='2*1u' l=30n
xm13 dvss x280_i x280_i dvss nch_svt_mac l=0.03u nfin=20 nf=2
xr4 x64_i x43_i rppolywo l=95u w=1u
xr19 x367_i x51_i rppolywo l=10u w=1u
xr9 x367_i x313_i rppolywo l=10u w=1u
xm34 x53_i x246_i x277_i vdd pch_svt_mac w='1.5*1u' l=40n
xr17 x278_i x312_i rppolywo l=95u w=1u
xm10 dvss x280_i x53_i dvss nch_svt_mac w='0.6*1u' l=60n
xm18 dvss x280_i x53_i dvss nch_svt_mac w='0.6*1u' l=60n
xm31 x116_i x292_i x277_i vdd pch_svt_mac w='1.5*1u' l=60n $ checked
xm29 x277_i x246_i x53_i vdd pch_svt_mac w='1.5*1u' l=40n
xm22 x53_i x246_i x277_i vdd pch_svt_mac w='1.5*1u' l=40n
xm21 x53_i x280_i dvss dvss nch_svt_mac l=0.06u nfin=6 nf=2 $ checked
xc2 vdd x53_i mimcap_sin c=2p
xm15 x292_i dvss x10_i dvss nch_svt_mac w='0.2*1u' l=30n
xm6 x277_i x53_i vdd vdd pch_svt_mac l=0.06u w=3u nf=2 m=1
q5 dvss dvss x313_i pnp5 area=8
xm32 x322_i x53_i x228_i vdd pch_svt_mac w=1u l=0.03u
xr16 x278_i x322_i rppolywo l=95u w=1u
xr27 x51_i x292_i rppolywo l=10u w=1u
.ends blk_025

.subckt blk_029 vperi net0100 net04 net0165 net0116 net0340 net0301 gnd
xm28 net0266 net073 net0258 gnd nch_svt_mac l=0.06u nfin=2 nf=2
xi0 vperi net0340 net0334 net0348 net0100 gnd net073 net04 net0165 net0102 net0301 net0266 net0258 net0164 blk_029_sub0
xm14 net0164 net0116 net0348 gnd nch_svt_mac w='1.5*1u' l=30n
xi1 gnd net0266 net0301 net0164 net0100
+ vperi net0102 blk_029_sub1
xm23 net0334 net0266 net0102 vperi
+ pch_svt_mac w='1*1u' l=30n
xm7 net0301 net0266 vperi vperi pch_svt_mac
+ l=0.03u w=0.4u nf=2 m=1 $ checked
xm24 net0348 net0100 gnd gnd nch_svt_mac w=0.4u l=0.06u
xm15 net0102 net0266 gnd gnd nch_svt_mac
+ l=0.03u nfin=30 nf=2
d3 gnd net0165 ndio area=0.1p
d2 gnd net0301 ndio area=0.1p
xm26 net073 net0100 vperi vperi pch_svt_mac w='1*1u' l=40n
xm9 net0334 net0266 net0102 vperi pch_svt_mac l=0.03u nfin=10 nf=2
xm27 net0102 net0266 gnd gnd nch_svt_mac l=0.03u w=3u nf=2 m=1
xm20 gnd net0102 net0266 gnd nch_svt_mac w=2u l=0.03u
d16 gnd net04 ndio area=0.1p
xm22 net0165 net0102 vperi vperi pch_svt_mac w=1u l=0.04u
xm21 net0266 net0102 gnd gnd nch_svt_mac
+ l=0.03u w=2u nf=2 m=1
.ends blk_029

.SUBCKT BLK_033 PIN91 N072 PIN90
XR8 N001 N267 RPPOLYWO L=10U W=1U
XM13 N137 N103 N394 PIN90 PCH_SVT_MAC W=0.2U L=0.04U
Q18 PIN91 PIN91 N101 PNP5 AREA=8
XR23 N011 N051 RPPOLYWO L=100U W=1U
XR7 N103 PIN91 RPPOLYWO L=100U W=1U
XM6 N107 N011 N394 PIN90 PCH_SVT_MAC L=0.03U NFIN=30 NF=2
XM12 PIN91 N137 N107 PIN91 NCH_SVT_MAC W='3*1U' L=40N
XC26 N107 PIN90 MIMCAP_SIN C=2P
XR14 N270 N051 RPPOLYWO L=100U W=1U
XM5 N107 N011 N394 PIN90 PCH_SVT_MAC L=0.03U NFIN=30 NF=2
XR20 N270 PIN91 RPPOLYWO L=100U W=1U
XC4 N107 PIN90 MIMCAP_SIN C=2P
XM11 N107 N011 N394 PIN90 PCH_SVT_MAC W='3*1U' L=30N
XI0 PIN90 N107 N103 N079 N101 N317 PIN91 N289 N137 BLK_033_SUB0
XM25 PIN90 N107 N011 PIN90 PCH_SVT_MAC W=3U L=0.03U
XR3 N103 N001 RPPOLYWO L=10U W=1U
XM22 PIN90 N107 N072 PIN90 PCH_SVT_MAC W=0.6U L=0.06U
Q21 PIN91 PIN91 N011 PNP5 AREA=1
XI1 N317 N072 PIN91 N137 N289 N267 N279 N394 N107 PIN90 BLK_033_SUB1
XR16 N267 N079 RPPOLYWO L=10U W=1U
.ENDS BLK_033

.SUBCKT BLK_037 NET76 DVSS NET12 VCC
XM13 VCC NET212 NET242 VCC PCH_SVT_MAC W=2U L=0.04U
XM6 DVSS NET76 NET218 DVSS NCH_SVT_MAC W='1*1U' L=60N
XM16 NET205 NET165 NET241 VCC PCH_SVT_MAC W=0.6U L=0.03U
XM1 NET268 NET205 NET212 DVSS NCH_SVT_MAC
+ L=0.03U W=0.2U NF=2 M=1
XM23 VCC NET354 NET354 VCC PCH_SVT_MAC W='1*1U' L=30N
XM28 NET218 NET165 NET205 DVSS NCH_SVT_MAC W=1U L=0.03U $ CHECKED
XM5 NET40 NET212 NET165 DVSS NCH_SVT_MAC W='0.6*1U' L=30N
XM10 NET205 NET165 NET218 DVSS NCH_SVT_MAC L=0.03U NFIN=10 NF=2
XM26 NET230 NET354 VCC VCC PCH_SVT_MAC W='0.4*1U' L=40N
XM4 NET301 NET165 NET205 VCC PCH_SVT_MAC
+ L=0.03U W=0.6U NF=2 M=1
XM32 NET12 NET205 DVSS DVSS NCH_SVT_MAC L=0.03U NFIN=15 NF=2
XM2 DVSS NET76 NET218 DVSS NCH_SVT_MAC L=0.06U NFIN=10 NF=2
XM12 NET97 NET354 VCC VCC PCH_SVT_MAC W=0.4U L=0.03U
XM22 NET268 NET76 DVSS DVSS NCH_SVT_MAC W=1U L=0.04U
XM20 NET218 NET165 NET205 DVSS NCH_SVT_MAC W=1U L=0.03U
XM30 NET242 NET354 NET165 VCC PCH_SVT_MAC W='0.6*1U' L=30N
XM7 NET241 NET354 VCC VCC PCH_SVT_MAC W='0.4*1U' L=40N
XM25 NET12 NET205 VCC VCC PCH_SVT_MAC W=3U L=0.06U
XM24 NET40 NET76 DVSS DVSS NCH_SVT_MAC L=0.03U NFIN=10 NF=2
XM18 NET40 NET212 NET165 DVSS NCH_SVT_MAC
+ L=0.03U NFIN=6 NF=2
XM9 NET40 NET212 NET165 DVSS NCH_SVT_MAC W=0.6U L=0.03U
XM11 NET301 NET165 NET205 VCC PCH_SVT_MAC W=0.6U L=0.03U
XM29 NET97 NET354 VCC VCC PCH_SVT_MAC L=0.03U NFIN=4 NF=2
XM15 NET97 NET354 VCC VCC PCH_SVT_MAC W=0.4U L=0.03U
XM33 DVSS NET76 NET268 DVSS NCH_SVT_MAC W=1U L=0.04U
XM19 NET354 NET76 DVSS DVSS NCH_SVT_MAC L=0.04U W=0.4U NF=2 M=1
R21 NET230 NET301 0.02
XM8 NET205 NET165 NET230 VCC PCH_SVT_MAC W='0.6*1U' L=30N
XM31 NET205 NET165 NET301 VCC PCH_SVT_MAC W=0.6U L=0.03U
D3 DVSS NET218 NDIO AREA=0.1P
XM17 VCC NET354 NET97 VCC PCH_SVT_MAC L=0.03U NFIN=4 NF=2
XM27 NET97 NET205 NET212 VCC PCH_SVT_MAC
+ L=0.06U W=3U NF=2 M=1
XM14 NET40 NET212 NET165 DVSS NCH_SVT_MAC L=0.03U NFIN=6 NF=2
.ENDS BLK_037

.subckt blk_041 x94_i vdd_core dvss x123_i x29_i
xm8 vdd_core x200_i x214_i vdd_core
+ pch_svt_mac w='0.2*1u' l=30n
xm22 x53_i x350_i x200_i vdd_core pch_svt_mac w=3u l=0.03u
xm5 x90_i x50_i dvss dvss nch_svt_mac w='1*1u' l=30n
xm3 x50_i x129_i x91_i vdd_core pch_svt_mac
+ l=0.03u nfin=15 nf=2
xm23 x90_i x350_i x200_i dvss nch_svt_mac l=0.04u nfin=2 nf=2
xm31 x55_i x129_i x200_i dvss nch_svt_mac l=0.03u w=0.2u nf=2 m=1
xm14 dvss x50_i x90_i dvss nch_svt_mac l=0.03u w=1u nf=2 m=1
xm33 x310_i x123_i vdd_core vdd_core pch_svt_mac w=1u l=0.03u
xm26 x55_i x214_i dvss dvss nch_svt_mac l=0.04u nfin=30 nf=2
xm15 dvss x123_i x310_i dvss nch_svt_mac w=0.2u l=0.03u
xm9 x50_i x350_i x118_i dvss nch_svt_mac w='1.5*1u' l=60n
xm18 x118_i x90_i dvss dvss nch_svt_mac l=0.06u w=1.5u nf=2 m=1
xm24 x50_i x129_i x310_i dvss nch_svt_mac
+ l=0.03u w=3u nf=2 m=1
xm36 x91_i x90_i vdd_core vdd_core pch_svt_mac w='0.4*1u' l=30n
xm29 vdd_core x214_i x29_i vdd_core
+ pch_svt_mac w='2*1u' l=30n
xm11 dvss x94_i x350_i dvss nch_svt_mac w='3*1u' l=60n
xm30 x55_i x129_i x200_i dvss nch_svt_mac l=0.03u w=0.2u nf=2 m=1
xm20 vdd_core x90_i x91_i vdd_core
+ pch_svt_mac w=0.4u l=0.03u
xi0 x129_i x350_i dvss vdd_core x50_i x91_i x200_i x214_i blk_041_sub0
xm12 vdd_core x94_i x350_i vdd_core
+ pch_svt_mac w=1.5u l=0.03u
xm27 dvss x214_i x29_i dvss nch_svt_mac
+ l=0.06u w=0.4u nf=2 m=1
xm17 vdd_core vdd_core x200_i vdd_core pch_svt_mac l=0.03u w=0.2u nf=2 m=1
xm16 x374_i x50_i x90_i vdd_core
+ pch_svt_mac l=0.03u nfin=10 nf=2
xm25 x200_i x129_i x90_i vdd_core
+ pch_svt_mac w='0.2*1u' l=40n
xm2 x350_i x94_i vdd_core vdd_core
+ pch_svt_mac w='1.5*1u' l=30n
xm7 x50_i x350_i x310_i vdd_core pch_svt_mac w='3*1u' l=30n
xm13 x53_i x214_i vdd_core vdd_core pch_svt_mac l=0.04u w=0.2u nf=2 m=1
xm1 vdd_core x50_i x374_i vdd_core pch_svt_mac l=0.03u w=1u nf=2 m=1
xm34 x91_i x129_i x50_i vdd_core
+ pch_svt_mac w='1.5*1u' l=30n
xm32 vdd_core x90_i x392_i vdd_core pch_svt_mac w='0.4*1u' l=30n
xm10 x91_i x129_i x50_i vdd_core
+ pch_svt_mac l=0.03u nfin=15 nf=2
xm6 x50_i x129_i x392_i vdd_core pch_svt_mac l=0.03u w=1.5u nf=2 m=1
xm4 x90_i x50_i dvss dvss nch_svt_mac l=0.03u nfin=10 nf=2 $ checked
xm37 x118_i x90_i dvss dvss nch_svt_mac w='1.5*1u' l=60n
.ends blk_041

.subckt blk_045 x28_i x158_i x227_i x384_i x328_i gnd vperi
xm12 x112_i x384_i x368_i gnd nch_svt_mac l=0.03u nfin=15 nf=2
xm4 x368_i x328_i vperi vperi pch_svt_mac w=2u l=0.03u
xm2 vperi x227_i x28_i vperi pch_svt_mac l=0.04u w=0.4u nf=2 m=1
xm6 x28_i x328_i vperi vperi pch_svt_mac w=0.4u l=0.04u
xm13 gnd x328_i x112_i gnd nch_svt_mac w=1u l=0.04u
xm7 x227_i x28_i vperi vperi pch_svt_mac w='1.5*1u' l=60n
xm10 vperi x328_i x227_i vperi pch_svt_mac
+ l=0.04u w=1u nf=2 m=1
xm3 vperi x328_i x146_i vperi pch_svt_mac
+ l=0.03u w=0.4u nf=2 m=1
xm14 x112_i x384_i x368_i gnd nch_svt_mac l=0.03u nfin=15 nf=2
xm9 vperi x227_i x28_i vperi pch_svt_mac w='0.4*1u' l=40n
xm8 x227_i x28_i x146_i gnd nch_svt_mac l=0.03u w=0.2u nf=2 m=1
xm1 vperi x328_i x28_i vperi pch_svt_mac w=0.4u l=0.04u
xm11 x28_i x227_i x368_i gnd nch_svt_mac w='0.4*1u' l=30n
xm5 x146_i x158_i x112_i gnd nch_svt_mac w='0.4*1u' l=40n $ checked
.ends blk_045

.subckt blk_049 net0315 net0370 net0303 net06 vdd_core net0119 vssq net0125
xm7 net0389 net0119 net0125 vssq nch_svt_mac w=0.4u l=0.06u
xm10 net028 net0119 net0303 vssq nch_svt_mac w='2*1u' l=40n
xm13 vdd_core net0389 net043 vdd_core
+ pch_svt_mac l=0.03u w=2u nf=2 m=1
xm2 net0298 net0119 net043 vssq nch_svt_mac l=0.04u nfin=20 nf=2 $ checked
xm12 net0125 net0119 net0389 vssq nch_svt_mac l=0.06u w=0.4u nf=2 m=1
xm9 net06 net0370 net043 vssq nch_svt_mac
+ l=0.06u nfin=2 nf=2
xm1 net0298 net0119 net028 vssq nch_svt_mac l=0.04u w=2u nf=2 m=1
xm3 vssq net0389 net043 vssq nch_svt_mac w=0.6u l=0.03u
xm4 vdd_core net043 net0389 vdd_core
+ pch_svt_mac w='0.4*1u' l=40n
xm6 net0389 net0119 net0125 vssq nch_svt_mac l=0.06u nfin=4 nf=2
xm11 net0389 net0119 net0125 vssq
+ nch_svt_mac l=0.06u nfin=4 nf=2
xi0 net0315 net0370 net0389 vssq net043 blk_049_sub0
.ends blk_049

.subckt blk_053 net143 net189 vss vperi net305 net396 net156 net215
xm13 net312 net189 net387 vss nch_svt_mac l=0.04u nfin=2 nf=2
xi0 net274 net189 net387 vss net396 net98 net215 net90 net143 net156 blk_053_sub0
xi1 net143 net156 net269 vperi net90
+ net396 vss net274 blk_053_sub1
xm15 vperi net305 net269 vperi pch_svt_mac l=0.03u w=3u nf=2 m=1
xm11 net143 net156 vss vss nch_svt_mac w='0.6*1u' l=30n
xm1 net274 net396 vperi vperi pch_svt_mac l=0.03u nfin=30 nf=2
xm8 net143 net274 vss vss nch_svt_mac l=0.04u nfin=6 nf=2 $ checked
xm5 net274 net396 vperi vperi pch_svt_mac l=0.03u nfin=30 nf=2
xm16 net156 net143 net269 vperi pch_svt_mac w='0.4*1u' l=40n
xm3 net98 net189 net312 vss nch_svt_mac l=0.04u w=0.2u nf=2 m=1
.ends blk_053

.subckt blk_057 vssq x204_i x56_i x168_i vddq
xm11 vddq x56_i x79_i vssq nch_svt_mac l=0.04u nfin=2 nf=2
xm8 x308_i x61_i x56_i vddq pch_svt_mac w='3*1u' l=60n
xm10 x308_i x61_i vddq vddq pch_svt_mac l=0.03u nfin=6 nf=2
xm12 vddq x168_i x56_i vddq pch_svt_mac w=0.4u l=0.03u
xm9 vddq x204_i x308_i vddq pch_svt_mac w='0.6*1u' l=30n
xm13 x308_i x204_i vddq vddq pch_svt_mac w=0.6u l=0.03u $ checked
xm16 x79_i x204_i x56_i vssq nch_svt_mac l=0.03u w=3u nf=2 m=1
xm7 vddq x204_i x308_i vddq pch_svt_mac l=0.03u nfin=6 nf=2
xm14 x79_i x61_i x56_i vssq nch_svt_mac l=0.03u w=3u nf=2 m=1
xm1 x30_i vssq x79_i vssq nch_svt_mac w=0.2u l=0.03u
xm6 x56_i vssq x278_i vssq nch_svt_mac w=0.2u l=0.03u
xm5 x308_i x56_i vssq vddq pch_svt_mac l=0.03u nfin=10 nf=2
xm3 x168_i vddq vddq vddq pch_svt_mac w=0.2u l=0.03u
xm2 vssq x61_i x354_i vssq nch_svt_mac l=0.03u nfin=2 nf=2
xm15 x79_i x168_i x354_i vssq nch_svt_mac w='1*1u' l=60n
r4 x204_i x61_i 0.02
.ends blk_057

.subckt blk_061 vss vdd net020 net0341 net04 net0178
xm6 net0341 net0341 vss vss nch_svt_mac w=2u l=0.04u
xc16 net0118 net0178 mimcap_sin c=1p
xm13 net04 vdd vdd vdd pch_svt_mac l=0.03u w=0.2u nf=2 m=1
xm10 net0211 net0368 net0118 vdd pch_svt_mac l=0.03u nfin=20 nf=2 $ checked
xm15 net0204 vss vss vss nch_svt_mac l=0.03u nfin=2 nf=2
xm8 net0204 net04 net0368 vss nch_svt_mac l=0.06u nfin=20 nf=2
xm14 net0341 net0341 vss vss nch_svt_mac w='2*1u' l=40n
xm7 net0341 net0341 vss vss nch_svt_mac w='2*1u' l=40n
xm5 net0118 net020 net0204 vss nch_svt_mac w='2*1u' l=30n
xc3 net0118 net0178 mimcap_sin c=1p
xm2 net0178 net0118 vdd vdd pch_svt_mac w='3*1u' l=40n
xm1 net0204 net0341 vss vss nch_svt_mac l=0.04u nfin=30 nf=2
xm4 vss net0341 net0178 vss nch_svt_mac l=0.06u nfin=20 nf=2
xm9 net052 net0368 vdd vdd pch_svt_mac l=0.03u w=2u nf=2 m=1
xm17 net0368 net0368 vdd vdd pch_svt_mac w='0.6*1u' l=40n
xm12 vss net0341 net0341 vss nch_svt_mac w='2*1u' l=40n
d11 vss net0178 ndio area=0.1p
xm18 net0211 net0368 net052 vdd pch_svt_mac w=2u l=0.03u
.ends blk_061

.subckt blk_065 pin90 sig286 sig98 pin91 sig170
xm7 sig363 sig170 sig98 pin91 nch_svt_mac w=1u l=0.03u
xm15 sig256 sig286 pin91 pin91 nch_svt_mac w='1*1u' l=40n
xm13 pin91 sig359 sig363 pin91 nch_svt_mac w=2u l=0.03u
xm10 sig359 sig170 pin90 pin90 pch_svt_mac w=0.2u l=0.06u
xm4 sig363 sig359 pin91 pin91 nch_svt_mac w='2*1u' l=30n
xm8 sig98 sig170 sig363 pin91 nch_svt_mac l=0.03u nfin=10 nf=2
xm16 sig98 sig170 sig390 pin91 nch_svt_mac w='1*1u' l=30n $ checked
xm11 sig98 sig170 sig363 pin91 nch_svt_mac w='1*1u' l=30n
xm9 pin91 sig170 sig246 pin91 nch_svt_mac l=0.06u nfin=10 nf=2
xm5 pin91 sig359 sig363 pin91 nch_svt_mac l=0.03u nfin=20 nf=2
xm2 pin90 sig170 sig268 pin90 pch_svt_mac w='3*1u' l=40n
xm17 sig256 sig286 sig268 pin90 pch_svt_mac w=0.2u l=0.03u
xm12 pin91 sig359 sig390 pin91 nch_svt_mac w='2*1u' l=30n
xm3 sig363 sig170 sig98 pin91 nch_svt_mac l=0.03u nfin=10 nf=2
xm1 sig363 sig359 pin91 pin91 nch_svt_mac w=2u l=0.03u
xm14 pin90 sig359 sig98 pin90 pch_svt_mac l=0.04u nfin=4 nf=2
xm6 sig246 sig256 sig359 pin91 nch_svt_mac l=0.03u nfin=20 nf=2
.ends blk_065

.SUBCKT BLK_069 NET118 GND DVDD NET387
XM10 DVDD NET230 NET118 DVDD PCH_SVT_MAC W=1.5U L=0.04U
XM6 NET230 NET387 NET115 GND NCH_SVT_MAC W=2U L=0.04U
XM9 GND NET230 NET382 DVDD PCH_SVT_MAC W='1.5*1U' L=60N
XM1 NET115 NET387 GND GND NCH_SVT_MAC W=2U L=0.04U
XM8 GND NET387 NET115 GND NCH_SVT_MAC L=0.04U W=2U NF=2 M=1
XM2 NET115 NET387 GND GND NCH_SVT_MAC L=0.04U NFIN=20 NF=2
XM4 NET230 NET387 NET382 DVDD PCH_SVT_MAC W='1*1U' L=40N
XM5 DVDD NET230 NET115 GND NCH_SVT_MAC L=0.06U W=2U NF=2 M=1
XM7 NET118 NET230 GND GND NCH_SVT_MAC L=0.03U W=3U NF=2 M=1
XM3 NET382 NET387 DVDD DVDD PCH_SVT_MAC L=0.03U NFIN=30 NF=2
.ENDS BLK_069

.subckt blk_073 sig327 sig389 sig126 sig129 pin90 pin91 sig76
r8 sig327 sig222 0.02
xm14 pin91 sig76 sig271 pin91 nch_svt_mac l=0.04u nfin=30 nf=2
xm12 sig271 sig76 pin91 pin91 nch_svt_mac l=0.04u w=3u nf=2 m=1
xm13 pin91 sig87 sig126 pin91 nch_svt_mac l=0.06u nfin=6 nf=2
xm15 pin90 sig129 sig51 pin90 pch_svt_mac w='2*1u' l=40n
xm6 sig227 sig129 sig87 pin91 nch_svt_mac
+ l=0.06u w=0.4u nf=2 m=1
xm10 pin90 sig327 sig51 pin90 pch_svt_mac l=0.03u nfin=20 nf=2
xm11 pin90 sig76 sig302 pin90 pch_svt_mac
+ l=0.04u nfin=20 nf=2
xm1 sig227 sig51 pin91 pin91 nch_svt_mac w='0.4*1u' l=60n
xm3 sig271 sig389 pin91 pin91 nch_svt_mac w=1.5u l=0.04u $ checked
xm7 pin91 sig271 sig344 pin91 nch_svt_mac w='0.4*1u' l=60n
xm2 sig51 sig129 sig344 pin91 nch_svt_mac w=1.5u l=0.03u
xm9 sig87 sig51 pin90 pin90 pch_svt_mac w='2*1u' l=30n
xm5 sig126 sig87 pin90 pin90 pch_svt_mac w=1u l=0.03u
xm4 sig271 sig129 sig302 pin90 pch_svt_mac w='1.5*1u' l=40n
.ends blk_073

.subckt blk_077 sig101 vss sig28 sig294 vdd_core
xm8 sig294 sig370 vss vss nch_svt_mac l=0.04u w=2u nf=2 m=1
xm12 sig370 sig101 sig199 vss nch_svt_mac w='2*1u' l=60n
xm29 sig203 sig101 vdd_core vdd_core pch_svt_mac w=2u l=0.04u
xm22 sig370 sig101 sig100 vss nch_svt_mac l=0.06u w=2u nf=2 m=1
xm1 vdd_core sig28 sig258 vdd_core pch_svt_mac l=0.06u w=0.2u nf=2 m=1
xm3 sig6 sig203 sig370 vss nch_svt_mac l=0.06u nfin=10 nf=2
xm34 sig370 sig101 sig199 vss nch_svt_mac
+ l=0.06u nfin=20 nf=2
xm24 sig356 sig98 sig370 vdd_core pch_svt_mac w=0.4u l=0.03u
xm4 sig258 sig203 vdd_core vdd_core pch_svt_mac w='1.5*1u' l=30n
r31 sig199 sig100 0.02
xm28 sig203 sig101 vdd_core vdd_core pch_svt_mac l=0.04u w=2u nf=2 m=1
xm30 sig203 sig101 vss vss nch_svt_mac
+ l=0.03u w=0.2u nf=2 m=1
xm35 vdd_core sig370 sig294 vdd_core pch_svt_mac l=0.04u w=0.6u nf=2 m=1
xm15 sig258 sig203 vdd_core vdd_core pch_svt_mac l=0.03u w=1.5u nf=2 m=1
xm32 sig203 sig101 vdd_core vdd_core pch_svt_mac w=2u l=0.04u
xm13 vdd_core sig28 sig258 vdd_core
+ pch_svt_mac l=0.06u w=0.2u nf=2 m=1
xi0 sig370 sig203 sig53 vss sig6 sig101 vdd_core sig293 sig258 sig28 sig98 sig356 sig199 sig261 blk_077_sub0
xm16 sig98 sig28 vss vss nch_svt_mac w=0.6u l=0.03u
xm21 sig6 sig28 vss vss nch_svt_mac l=0.06u nfin=10 nf=2
xm5 sig6 sig203 sig370 vss nch_svt_mac w=1u l=0.06u
xm26 sig100 sig98 vss vss nch_svt_mac w='1*1u' l=30n
xm20 sig258 sig28 vdd_core vdd_core pch_svt_mac l=0.06u w=0.2u nf=2 m=1
xm9 vss sig101 sig203 vss nch_svt_mac l=0.03u nfin=2 nf=2
xm7 sig370 sig101 sig261 vdd_core pch_svt_mac w=0.6u l=0.03u
xm10 vdd_core sig28 sig98 vdd_core
+ pch_svt_mac w='0.4*1u' l=30n
.ends blk_077

.subckt blk_081 x293_i x59_i vssq x251_i x67_i
xc3 x254_i x67_i mimcap_sin c=5p
xm5 x251_i x219_i x254_i vssq nch_svt_mac l=0.04u nfin=10 nf=2
xc1 x293_i x219_i mimcap_sin c=5p
xc8 x219_i x293_i mimcap_sin c=5p $ checked
xm4 x219_i x254_i x59_i x59_i pch_svt_mac l=0.06u w=2u nf=2 m=1
xm2 x219_i x254_i x251_i vssq nch_svt_mac l=0.06u nfin=2 nf=2
xc7 x219_i x293_i mimcap_sin c=5p
xm9 x59_i x219_i x254_i x59_i pch_svt_mac l=0.06u w=2u nf=2 m=1
xm6 x254_i x219_i x59_i x59_i pch_svt_mac
+ l=0.06u w=2u nf=2 m=1
.ends blk_081

.subckt blk_085 n177 n112 n342 vdd_core vss n225
d8 vss n225 ndio area=0.1p
xm6 vdd_core n305 n305 vdd_core
+ pch_svt_mac l=0.03u nfin=2 nf=2
xm2 n197 n225 n305 vss nch_svt_mac w=0.6u l=0.03u
xm11 n342 n177 n197 vss nch_svt_mac w='0.4*1u' l=60n
xm1 n305 n305 vdd_core vdd_core pch_svt_mac l=0.03u nfin=2 nf=2
xm3 vss n112 n197 vss nch_svt_mac w='1.5*1u' l=40n
xm5 n112 n112 vss vss nch_svt_mac w=2u l=0.03u
xm4 n305 n305 vdd_core vdd_core pch_svt_mac l=0.03u w=0.2u nf=2 m=1
r7 n392 n177 0.02
xm10 vdd_core n305 n342 vdd_core pch_svt_mac w='0.4*1u' l=40n
xm9 n305 n305 vdd_core vdd_core pch_svt_mac l=0.03u nfin=2 nf=2
.ends blk_085

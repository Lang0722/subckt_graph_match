* demo candidates, style 3

.subckt blk_002 x178_i x307_i x57_i x363_i x65_i x1_i x360_i pin91 pin90
xm4 pin91 x1_i x77_i pin91 nfet_01v8 l=0.03u nfin=6 nf=2
xm8 x57_i x307_i x308_i pin91 nfet_01v8 w=0.2u l=0.04u
xr11 x307_i pin90 rppolywo l=1u w=1u
xm2 x57_i x360_i x193_i pin91 nfet_01v8 l=0.03u w=2u nf=2 m=1
xm5 x308_i x65_i x77_i pin91 nfet_01v8 l=0.03u nfin=2 nf=2
xm3 x77_i x65_i x308_i pin91 nfet_01v8 w='0.2*1u' l=30n
xr7 pin90 x57_i rppolywo l=1u w=1u
xm6 x307_i x178_i x193_i pin91 nfet_01v8 l=0.03u nfin=4 nf=2
xm1 x307_i x57_i x308_i pin91 nfet_01v8 l=0.04u w=1u nf=2 m=1
xm10 x193_i x363_i x77_i pin91 nfet_01v8 w='3*1u' l=30n
xm9 x77_i x65_i x308_i pin91 nfet_01v8
+ l=0.03u w=0.2u nf=2 m=1
.ends blk_002

.SUBCKT BLK_006 X145_I X241_I GND VPERI
XI1 X39_I X397_I X172_I VPERI X248_I X130_I X332_I X246_I X283_I X21_I X145_I X100_I GND X225_I X364_I X169_I X310_I X352_I X292_I X159_I X241_I X254_I BLK_006_SUB1
XM42 X159_I X145_I X136_I GND NFET_01V8 W='0.2*1U' L=60N
XI2 X241_I X246_I VPERI X248_I X169_I X352_I X145_I GND X364_I
+ X142_I X331_I X332_I X362_I X397_I X292_I BLK_006_SUB2
XM25 X248_I X248_I VPERI VPERI PFET_01V8
+ L=0.03U W=3U NF=2 M=1
XM50 X331_I X145_I X246_I GND NFET_01V8 W='1.5*1U' L=30N
XM45 GND X145_I X96_I GND NFET_01V8 W='1*1U' L=30N
XM23 X142_I X145_I X245_I GND NFET_01V8 W=1U L=0.03U
XM66 VPERI X248_I X130_I VPERI PFET_01V8 W=1.5U L=0.03U
XM14 X172_I X145_I X100_I GND NFET_01V8 W='3*1U' L=30N
XM38 X96_I X145_I GND GND NFET_01V8 L=0.03U W=1U NF=2 M=1
XM6 VPERI X248_I X169_I VPERI PFET_01V8 L=0.03U W=0.4U NF=2 M=1 $ CHECKED
XM43 X323_I X248_I VPERI VPERI PFET_01V8 W='1.5*1U' L=30N
XI0 GND X145_I X394_I X96_I X208_I X397_I X245_I X248_I X329_I VPERI X241_I X246_I X130_I X283_I X362_I X364_I X100_I X254_I X172_I X323_I X332_I X349_I X270_I BLK_006_SUB0
R11 X21_I X43_I 0.02
XM2 X96_I X172_I X332_I GND NFET_01V8 W='1*1U' L=30N
XM60 X323_I X332_I X246_I VPERI
+ PFET_01V8 L=0.04U NFIN=15 NF=2
XM47 X169_I X172_I X325_I VPERI PFET_01V8 L=0.04U W=1U NF=2 M=1
XM37 X283_I X245_I X136_I GND NFET_01V8 W='2*1U' L=60N
XM65 X310_I X172_I X325_I VPERI PFET_01V8 W='1*1U' L=40N
XM46 X245_I X248_I X329_I VPERI PFET_01V8 W=2U L=0.03U
XM22 X323_I X332_I X246_I VPERI PFET_01V8 W=1.5U L=0.04U
XM9 X172_I X145_I X208_I GND NFET_01V8 L=0.03U W=3U NF=2 M=1
XM31 X225_I X248_I VPERI VPERI PFET_01V8 W='3*1U' L=30N
XM30 X329_I X248_I X245_I VPERI PFET_01V8 L=0.03U NFIN=20 NF=2
XM64 VPERI X248_I X270_I VPERI PFET_01V8 W=1U L=0.03U
XM61 X397_I X248_I X43_I VPERI PFET_01V8 L=0.03U NFIN=20 NF=2
.ENDS BLK_006

.subckt blk_010 x28_i x172_i x95_i x45_i dvss x156_i vperi
xm8 vperi x95_i x25_i vperi pfet_01v8 w=3u l=0.04u
xm12 vperi x95_i x393_i vperi pfet_01v8 l=0.04u w=1.5u nf=2 m=1
xi0 x121_i x95_i dvss x156_i x172_i x38_i
+ x160_i vperi x92_i x25_i blk_010_sub0
xm4 x172_i x156_i dvss dvss nfet_01v8 w=1u l=0.04u
xm10 x92_i x156_i x172_i vperi pfet_01v8
+ l=0.03u w=0.6u nf=2 m=1 $ checked
xm6 x121_i dvss x319_i dvss nfet_01v8
+ l=0.03u w=0.2u nf=2 m=1
xm23 vperi x95_i x25_i vperi pfet_01v8 w=3u l=0.04u
xm17 dvss x95_i x255_i dvss nfet_01v8 w='2*1u' l=40n
xm9 dvss x156_i x172_i dvss nfet_01v8 w=1u l=0.04u
xm19 x121_i x45_i x25_i dvss nfet_01v8 l=0.03u w=3u nf=2 m=1
xm14 x38_i x172_i x156_i vperi pfet_01v8 l=0.03u nfin=6 nf=2
xm16 dvss x393_i x172_i dvss nfet_01v8 l=0.03u nfin=15 nf=2
xm22 vperi x95_i x25_i vperi pfet_01v8 w=3u l=0.04u
xm20 dvss x156_i x172_i dvss nfet_01v8 l=0.04u nfin=10 nf=2
xm21 vperi x255_i x38_i vperi pfet_01v8 w='2*1u' l=40n
xm5 vperi x95_i x255_i vperi pfet_01v8 w=1.5u l=0.04u
xm7 x393_i x28_i x121_i dvss nfet_01v8 l=0.06u w=0.2u nf=2 m=1
d2 dvss x38_i ndio area=0.1p
.ends blk_010

.SUBCKT BLK_014 SIG210 SIG263 SIG221 SIG358 VPP SIG151 SIG293 VBB SIG103 SIG248 SIG36
XI0 SIG103 SIG210 SIG151 VBB SIG358 SIG293 BLK_014_SUB0
XM9 SIG103 SIG210 SIG151 VBB NFET_01V8 L=0.04U W=1.5U NF=2 M=1
XM4 SIG36 SIG151 SIG293 VBB NFET_01V8 W=0.4U L=0.04U
XI2 SIG151 SIG248 SIG221 VBB SIG263 SIG293 VPP BLK_014_SUB2
XM5 SIG263 SIG151 SIG293 VPP PFET_01V8
+ L=0.03U W=1.5U NF=2 M=1
XM1 SIG293 SIG248 SIG151 VBB NFET_01V8 L=0.06U W=1U NF=2 M=1
XI1 SIG151 SIG293 SIG36 VBB SIG248 SIG221 BLK_014_SUB1
.ENDS BLK_014

.SUBCKT BLK_018 VDD SIG367 VSS SIG218 VDDIO
XM2 VDDIO SIG345 SIG367 VDDIO PFET_25UD18_MAC L=0.03U W=1.5U NF=2 M=1
XM3 SIG223 SIG218 VDD VDD PFET_01V8 L=0.04U W=3U NF=2 M=1
XI1 VDDIO SIG96 SIG345 VSS SIG218 BLK_018_SUB1
XM7 SIG367 SIG345 VSS VSS NFET_25UD18_MAC W=1U L=0.03U
XM13 SIG345 SIG96 VDDIO VDDIO PFET_25UD18_MAC W=2U L=0.03U
XI0 VSS SIG218 SIG223 SIG96 VDDIO SIG345 BLK_018_SUB0
XM11 SIG223 SIG218 VSS VSS NFET_01V8 L=0.04U NFIN=6 NF=2
XM4 SIG345 SIG96 VDDIO VDDIO PFET_25UD18_MAC L=0.03U NFIN=20 NF=2
.ENDS BLK_018

.subckt blk_022 dvdd n392 vss n328
xm40 n268 n397 n037 dvdd pfet_01v8 l=0.03u w=0.4u nf=2 m=1
xm18 n354 n392 vss vss nfet_01v8 w=2u l=0.03u
xm1 n307 n151 dvdd dvdd pfet_01v8 l=0.03u w=0.6u nf=2 m=1
xm46 n047 n037 n373 vss nfet_01v8 l=0.03u w=0.6u nf=2 m=1
xm50 n307 n151 dvdd dvdd pfet_01v8 l=0.03u w=0.6u nf=2 m=1
xm9 n354 n373 n093 vss nfet_01v8 l=0.04u w=0.4u nf=2 m=1
xm15 n047 n037 n373 vss nfet_01v8 l=0.03u nfin=6 nf=2
xm24 vss n392 n354 vss nfet_01v8 l=0.03u w=2u nf=2 m=1
xm7 n354 n373 n093 vss nfet_01v8 l=0.04u w=0.4u nf=2 m=1
xm41 n340 n093 dvdd dvdd pfet_01v8 l=0.03u nfin=2 nf=2
xm34 vss n392 n030 vss nfet_01v8 w='1.5*1u' l=60n
xm23 dvdd n151 n268 dvdd pfet_01v8 w=1u l=0.04u $ checked
xm32 n373 n037 n047 vss nfet_01v8 w='0.6*1u' l=30n
xm35 n122 n037 n307 dvdd pfet_01v8 l=0.06u nfin=6 nf=2
xm3 n277 n343 n397 vss nfet_01v8 l=0.03u nfin=15 nf=2
xm10 n139 n037 n373 vss nfet_01v8 l=0.03u w=0.6u nf=2 m=1
xm37 n373 n037 n047 vss nfet_01v8 l=0.03u w=0.6u nf=2 m=1
xm6 n328 n093 dvdd dvdd pfet_01v8 l=0.04u nfin=4 nf=2
xm20 dvdd n151 n151 dvdd pfet_01v8 l=0.03u nfin=10 nf=2
xm45 n122 n037 n175 dvdd pfet_01v8 w=0.6u l=0.06u
xm31 dvdd n373 n066 dvdd pfet_01v8 l=0.04u w=2u nf=2 m=1
xm48 vss n093 n328 vss nfet_01v8 l=0.04u w=2u nf=2 m=1 $ checked
xm39 n361 n093 vss vss nfet_01v8 l=0.03u w=2u nf=2 m=1
xm43 n361 n392 n343 vss nfet_01v8 w=3u l=0.04u
xm36 vss n392 n151 vss nfet_01v8 l=0.06u nfin=15 nf=2
xm4 n047 n392 vss vss nfet_01v8 l=0.03u nfin=10 nf=2
xm44 vss vss n361 vss nfet_01v8 l=0.03u w=0.2u nf=2 m=1
xm30 dvdd n151 n298 dvdd pfet_01v8 w=3u l=0.03u
xm19 n343 n392 n361 vss nfet_01v8 l=0.04u nfin=30 nf=2
xm38 n037 n397 n030 vss nfet_01v8 l=0.03u w=1u nf=2 m=1
xm17 n307 n151 dvdd dvdd pfet_01v8 w=0.6u l=0.03u
xm16 n298 n343 n397 dvdd pfet_01v8 l=0.03u nfin=30 nf=2
xm5 n310 dvdd dvdd dvdd pfet_01v8 l=0.03u nfin=2 nf=2
xm11 n093 n373 n310 vss nfet_01v8 l=0.04u w=0.4u nf=2 m=1 $ checked
xm12 n361 n093 vss vss nfet_01v8 l=0.03u nfin=20 nf=2
xm8 n340 n151 n343 dvdd pfet_01v8 l=0.06u nfin=2 nf=2
xm47 n373 n037 n175 dvdd pfet_01v8 w='0.6*1u' l=60n
xm42 n397 n343 n298 dvdd pfet_01v8 w='3*1u' l=30n
xm27 n343 n392 n361 vss nfet_01v8 l=0.04u w=3u nf=2 m=1
xm13 n277 n392 vss vss nfet_01v8 w=1.5u l=0.03u
xm22 n354 n373 n093 vss nfet_01v8 w=0.4u l=0.04u
xm26 vss n093 n361 vss nfet_01v8 w='2*1u' l=30n
xm28 vss n392 n139 vss nfet_01v8 w='1*1u' l=30n
xm14 vss n392 n277 vss nfet_01v8 w='1.5*1u' l=30n
xm25 vss n392 n277 vss nfet_01v8 l=0.03u w=1.5u nf=2 m=1
xm33 vss n093 n361 vss nfet_01v8 l=0.03u w=2u nf=2 m=1
xm49 vss n392 n310 vss nfet_01v8 l=0.03u w=2u nf=2 m=1
xm29 vss n093 n328 vss nfet_01v8 l=0.04u nfin=20 nf=2
xm2 n066 n151 n093 dvdd pfet_01v8 w='0.2*1u' l=30n
xm21 n307 n151 dvdd dvdd pfet_01v8 w=0.6u l=0.03u
.ends blk_022

.subckt blk_026 gnd vperi net155 net82 net53 net254 net41
xm2 net167 net308 gnd gnd nfet_01v8 l=0.04u nfin=2 nf=2
xm15 net338 net41 gnd gnd nfet_01v8 w=0.2u l=0.06u
xm6 net338 net41 gnd gnd nfet_01v8 w=0.2u l=0.06u
xm8 net338 net167 net53 gnd nfet_01v8 w=0.2u l=0.04u
xm1 net167 net254 net82 gnd nfet_01v8 w=3u l=0.04u
xm16 net308 net167 vperi vperi
+ pfet_01v8 l=0.03u nfin=20 nf=2
xm11 vperi net167 net161 vperi pfet_01v8 l=0.03u nfin=20 nf=2
xm5 net161 net167 vperi vperi pfet_01v8 w=2u l=0.03u
r9 net161 net308 0.02
xm17 net167 net308 vperi vperi pfet_01v8 w=0.4u l=0.06u
xm4 gnd net167 net308 gnd nfet_01v8 w=1.5u l=0.06u
xm13 net161 net254 net155 gnd nfet_01v8 l=0.06u w=0.4u nf=2 m=1
xm7 gnd net41 net338 gnd nfet_01v8 l=0.06u w=0.2u nf=2 m=1 $ checked
xm10 vperi net167 net161 vperi pfet_01v8 w=2u l=0.03u
xm14 net161 net167 gnd gnd nfet_01v8 w='1.5*1u' l=60n
xm3 net155 net254 net308 gnd nfet_01v8 w=0.4u l=0.06u
xm12 net155 net254 net161 gnd nfet_01v8 l=0.06u w=0.4u nf=2 m=1
xm18 net338 net41 gnd gnd nfet_01v8 l=0.06u w=0.2u nf=2 m=1
.ends blk_026

.SUBCKT BLK_030 GND NET0145 NET0377 NET0346 VDDQ
XM22 NET0208 NET0145 GND GND NFET_01V8 W=0.6U L=0.04U
XM26 NET0336 NET0145 GND GND NFET_01V8 W=0.4U L=0.03U
XM32 NET0126 NET0311 NET0192 GND NFET_01V8 L=0.03U NFIN=4 NF=2
XM25 NET0311 NET0339 VDDQ VDDQ PFET_01V8 W='3*1U' L=30N
R30 NET0207 NET0288 0.02
XM21 NET0123 NET0279 NET076 GND NFET_01V8 L=0.03U W=1U NF=2 M=1
XM23 VDDQ NET0377 NET0311 VDDQ PFET_01V8 W='0.6*1U' L=60N $ CHECKED
XM7 NET0123 NET0279 NET076 GND NFET_01V8 W='1*1U' L=30N
XM6 NET0207 NET0126 NET0279 GND NFET_01V8 W=3U L=0.04U
XM2 NET0254 NET0145 NET0369 GND NFET_01V8 W=2U L=0.06U
XM20 GND NET0145 NET0123 GND NFET_01V8 W='0.6*1U' L=40N
XM28 NET0123 NET0279 NET076 GND
+ NFET_01V8 L=0.03U NFIN=10 NF=2
XM31 NET0339 NET076 NET0208 GND NFET_01V8 W=1U L=0.03U
XM9 GND NET0377 NET0286 GND NFET_01V8 W='0.2*1U' L=30N
XM5 NET0339 NET076 VDDQ VDDQ PFET_01V8 W=0.2U L=0.03U
XM10 NET0346 NET0339 VDDQ VDDQ
+ PFET_01V8 L=0.04U NFIN=30 NF=2
XM4 NET0286 NET0145 NET0254 GND NFET_01V8 W=2U L=0.06U
XM29 NET0311 NET0339 NET0254 GND NFET_01V8 W='2*1U' L=40N
XM15 NET0254 NET0339 NET0311 GND NFET_01V8 L=0.04U NFIN=20 NF=2
XM24 NET0369 NET0377 GND GND NFET_01V8
+ L=0.03U W=0.2U NF=2 M=1
XM3 VDDQ NET0311 NET0126 VDDQ PFET_01V8 L=0.06U NFIN=10 NF=2
XM19 VDDQ NET0339 NET0311 VDDQ PFET_01V8 L=0.03U NFIN=30 NF=2
XM1 NET0336 NET0311 NET0126 GND NFET_01V8 L=0.03U W=0.4U NF=2 M=1
XM14 NET0346 NET0339 GND GND NFET_01V8 L=0.03U NFIN=2 NF=2
XM12 NET076 NET0279 NET0123 GND NFET_01V8 L=0.03U W=1U NF=2 M=1
XM8 NET076 NET0279 VDDQ VDDQ PFET_01V8 W=3U L=0.04U
XM13 GND NET0145 NET0192 GND NFET_01V8 L=0.03U NFIN=4 NF=2
XM17 VDDQ NET0339 NET0311 VDDQ PFET_01V8 W='3*1U' L=30N
XM11 NET0311 NET0339 NET0254 GND NFET_01V8 L=0.04U W=2U NF=2 M=1 $ CHECKED
XM18 NET0288 NET0145 GND GND NFET_01V8 L=0.04U W=1.5U NF=2 M=1
XM16 NET0279 NET0126 VDDQ VDDQ PFET_01V8 W='1.5*1U' L=60N
XM27 VDDQ NET0339 NET0346 VDDQ
+ PFET_01V8 L=0.04U NFIN=30 NF=2
.ENDS BLK_030

.subckt blk_034 x252_i x136_i vdd_core x335_i vss
xr20 x271_i x151_i rppolywo l=100u w=1u
xr6 x346_i x62_i rppolywo l=100u w=1u
xm11 vdd_core x215_i x215_i vdd_core pfet_01v8 l=0.03u w=1u nf=2 m=1
xi0 x62_i vss vdd_core x215_i x252_i x47_i x237_i
+ x326_i x335_i x346_i x151_i blk_034_sub0
xm25 x215_i x215_i vdd_core vdd_core pfet_01v8 w=1u l=0.03u
xi2 vss x335_i x237_i x47_i x252_i x271_i x215_i x182_i blk_034_sub2
xi1 vdd_core x326_i x252_i vss x346_i x47_i x136_i x237_i x215_i blk_034_sub1
xc9 x47_i x252_i mimcap_sin c=3p $ checked
xm1 x47_i x136_i x237_i vss nfet_01v8 l=0.06u nfin=30 nf=2
xm5 x47_i x215_i vdd_core vdd_core pfet_01v8 w='1*1u' l=30n
xm13 x326_i x215_i vdd_core vdd_core pfet_01v8 l=0.04u nfin=2 nf=2
xm14 vdd_core x215_i x47_i vdd_core pfet_01v8 l=0.03u w=1u nf=2 m=1
xm16 vdd_core x215_i x215_i vdd_core pfet_01v8 l=0.03u w=1u nf=2 m=1
.ends blk_034

.subckt blk_038 vss net346 vperi net139 net36
xm10 net181 net385 net308 vss nfet_01v8 w=0.2u l=0.06u
xm17 vss net181 net330 vss nfet_01v8 w=2u l=0.04u
xi2 vperi net161 net206 net331 vss net139 net88
+ net36 net168 net59 net180 net302 blk_038_sub2
xm23 net161 net330 vss vss nfet_01v8 l=0.06u w=0.2u nf=2 m=1
xm24 vperi net139 net331 vperi pfet_01v8 l=0.04u nfin=6 nf=2
xm33 net206 net331 vperi vperi pfet_01v8 w=3u l=0.03u
xm18 vperi net161 net206 vperi
+ pfet_01v8 l=0.03u nfin=20 nf=2
xi0 vss net161 net168 net330 net181 vperi
+ net139 net206 net331 net346 blk_038_sub0
xm26 net161 net330 vperi vperi pfet_01v8 w=3u l=0.03u
xm37 net36 net206 vss vss nfet_01v8 w='0.4*1u' l=30n $ checked
xm34 net206 net331 vperi vperi pfet_01v8 w=3u l=0.03u
xm8 net331 net139 vss vss nfet_01v8 l=0.06u nfin=10 nf=2
xi1 net161 net330 vss net302 net180 net385 net206 net36 net168 net346 net181 vperi blk_038_sub1
xm31 net181 net385 vperi vperi pfet_01v8 l=0.03u w=0.2u nf=2 m=1
xm36 net88 net385 net181 vss nfet_01v8 l=0.06u nfin=2 nf=2
xm13 net36 net206 vperi vperi pfet_01v8 l=0.03u nfin=30 nf=2
xm15 vss net180 net59 vss nfet_01v8 l=0.06u nfin=10 nf=2
xm3 net206 net161 vperi vperi pfet_01v8 l=0.03u nfin=20 nf=2
xm22 vss net139 net308 vss nfet_01v8 l=0.04u w=3u nf=2 m=1 $ checked
xm28 vperi net180 net385 vperi pfet_01v8 l=0.06u nfin=15 nf=2
.ends blk_038

.subckt blk_042 net205 net204 vperi net162 vss
xm32 vperi net83 net187 vperi pfet_01v8 w='0.2*1u' l=60n
xm4 vperi net181 net175 vperi pfet_01v8 w='2*1u' l=30n
xm20 net299 net204 net162 vperi pfet_01v8 w='1.5*1u' l=30n
xm25 net83 net204 vss vss nfet_01v8 w=2u l=0.03u
xm29 net299 net204 net347 vss nfet_01v8 w='0.2*1u' l=60n
xm26 net181 net129 vperi vperi pfet_01v8
+ l=0.03u w=1.5u nf=2 m=1
xm8 vss net299 net129 vss nfet_01v8 l=0.03u nfin=15 nf=2
xm1 net299 net204 net162 vperi pfet_01v8 w='1.5*1u' l=30n
xm14 net103 vss net162 vss nfet_01v8 w='0.2*1u' l=30n
xm9 vperi net299 net129 vperi pfet_01v8 w=1.5u l=0.03u
xm19 vss net204 net4 vss nfet_01v8 w=0.4u l=0.04u
xm28 vss vperi vss vss nfet_01v8 w='0.2*1u' l=30n
xm15 net187 net83 vperi vperi pfet_01v8 w=0.2u l=0.06u
xm7 net83 net204 vperi vperi pfet_01v8 l=0.06u nfin=20 nf=2
xm12 net299 net129 net187 vperi pfet_01v8 w=2u l=0.03u
xm13 net299 net129 net187 vperi
+ pfet_01v8 l=0.03u w=2u nf=2 m=1
xm31 net205 net175 vss vss nfet_01v8 l=0.06u nfin=2 nf=2
xm24 net162 net83 net299 vss nfet_01v8 l=0.03u w=0.2u nf=2 m=1
xm10 net347 net129 vss vss nfet_01v8 w=0.2u l=0.03u
xm21 net299 net204 net162 vperi pfet_01v8 w='1.5*1u' l=30n
xm2 vperi net83 net187 vperi pfet_01v8 w='0.2*1u' l=60n
xm22 net170 net129 net299 vperi pfet_01v8 w=2u l=0.03u
xm11 vperi net204 net175 vperi pfet_01v8 w='1*1u' l=40n
xm17 net4 net181 net175 vss nfet_01v8 l=0.03u nfin=20 nf=2
xm23 net187 net129 net299 vperi pfet_01v8 w=2u l=0.03u
xm3 net181 net129 vperi vperi pfet_01v8 w='1.5*1u' l=30n
xm18 vss net129 net181 vss nfet_01v8 w=3u l=0.03u
xm16 vperi net83 net187 vperi pfet_01v8
+ l=0.06u w=0.2u nf=2 m=1 $ checked
xm27 vperi net175 net205 vperi pfet_01v8
+ l=0.03u w=0.2u nf=2 m=1
xm6 net162 net204 net299 vperi pfet_01v8 l=0.03u w=1.5u nf=2 m=1
xm30 net299 net129 net187 vperi
+ pfet_01v8 l=0.03u w=2u nf=2 m=1
xm5 vperi net83 net170 vperi pfet_01v8 w=0.2u l=0.06u
.ends blk_042

.subckt blk_046 vbb n286 n115 vpp dvss n202 n321 n300 n303 n011 n152 n249 n315 n190 n070
xm15 n154 n190 dvss vbb nfet_01v8 l=0.06u w=3u nf=2 m=1
xm11 n154 n115 n300 vbb nfet_01v8 l=0.03u nfin=30 nf=2
xm1 n115 n011 n202 vbb nfet_01v8 l=0.06u w=2u nf=2 m=1
xm13 n202 n249 n286 vbb nfet_01v8 l=0.03u w=2u nf=2 m=1
xm12 dvss n202 n196 vbb nfet_01v8 l=0.03u w=1.5u nf=2 m=1
xm6 n202 n115 n070 vpp pfet_01v8 l=0.03u nfin=4 nf=2
xm8 n300 n115 n154 vbb nfet_01v8 l=0.03u nfin=30 nf=2
xm23 n321 n190 n196 vbb nfet_01v8 l=0.06u w=0.6u nf=2 m=1
xm3 dvss n190 n159 vbb nfet_01v8 l=0.06u nfin=30 nf=2
xm5 n321 n190 n283 vbb nfet_01v8 w='0.6*1u' l=60n
xm4 n249 vbb n314 vbb nfet_01v8 l=0.03u nfin=2 nf=2
xm18 n321 n190 n196 vbb nfet_01v8 w=0.6u l=0.06u
xm10 n115 n202 n303 vbb nfet_01v8 l=0.06u w=1u nf=2 m=1
xm24 dvss n202 n283 vbb nfet_01v8 l=0.03u nfin=15 nf=2
xm14 n154 n115 n300 vbb nfet_01v8 w=3u l=0.03u
xm22 n300 n115 n154 vbb nfet_01v8 l=0.03u nfin=30 nf=2
xm17 n202 n115 n303 vbb nfet_01v8 w='3*1u' l=30n
xm16 n315 n249 n115 vbb nfet_01v8 w=1.5u l=0.04u
d20 vbb n152 ndio area=0.1p
xm9 n202 n011 n152 vbb nfet_01v8 w='0.4*1u' l=30n
xm21 n095 vbb n115 vbb nfet_01v8 w=0.2u l=0.03u
xm7 n070 n202 n115 vpp pfet_01v8 l=0.04u w=0.4u nf=2 m=1
xm2 n159 n115 n300 vbb nfet_01v8 w='3*1u' l=30n
xm19 n115 n011 n152 vbb nfet_01v8 w='1.5*1u' l=30n
.ends blk_046

.subckt blk_050 net364 pin91 net268 net174 net167 net280 pin90 net332
xm11 net167 net332 pin91 pin91 nfet_01v8 l=0.06u nfin=10 nf=2
xi1 pin91 net167 net174 net314 pin90 blk_050_sub1
xm22 pin90 net314 net314 pin90 pfet_01v8 w='3*1u' l=30n
xm21 net381 net167 pin91 pin91 nfet_01v8 l=0.06u nfin=2 nf=2
xm7 net174 net361 pin90 pin90 pfet_01v8 w='0.6*1u' l=30n
xm10 net381 net268 net361 pin91
+ nfet_01v8 l=0.03u w=2u nf=2 m=1
xi2 pin91 net332 net167 net174 net361
+ pin90 net67 blk_050_sub2
xi0 net361 net314 pin90 net167 net332
+ pin91 net174 net67 blk_050_sub0
xm17 net361 pin90 net67 pin91 nfet_01v8 w=1.5u l=0.06u
xm20 net361 net268 net381 pin91 nfet_01v8 l=0.03u nfin=20 nf=2
xm8 pin90 net280 net361 pin90 pfet_01v8 w='3*1u' l=40n
xm13 pin90 net314 net361 pin90 pfet_01v8 w='1.5*1u' l=60n
xm1 net381 net364 net314 pin91 nfet_01v8 l=0.03u w=2u nf=2 m=1
.ends blk_050

.SUBCKT BLK_054 NET0356 NET099 VSSQ NET0151 NET067 VDDQ
XM2 NET0280 NET0268 VDDQ VDDQ PFET_01V8 W='1.5*1U' L=60N
XM17 NET0268 NET077 VSSQ VSSQ NFET_01V8
+ L=0.04U W=2U NF=2 M=1
XM43 NET077 NET0165 NET0300 VDDQ PFET_01V8 L=0.06U NFIN=30 NF=2
XM29 VDDQ NET0151 NET0300 VDDQ PFET_01V8 L=0.06U NFIN=2 NF=2
XM15 VSSQ NET0130 NET0338 VSSQ NFET_01V8 L=0.03U NFIN=4 NF=2
XI0 VDDQ NET0151 NET0300 NET0227 NET0356 VSSQ NET0165 NET077 NET099 NET0130 NET0121 NET0326 NET069 NET0280 NET0282 NET019 NET047 NET02 BLK_054_SUB0
XM39 NET077 NET0165 NET0300 VDDQ PFET_01V8 W='3*1U' L=60N
XM20 NET019 NET0227 NET0121 VSSQ NFET_01V8 L=0.03U W=0.2U NF=2 M=1 $ CHECKED
XM40 NET019 NET0130 VSSQ VSSQ NFET_01V8 W=0.4U L=0.03U
XM42 NET0234 NET0268 VSSQ VSSQ NFET_01V8 W=1U L=0.06U
XM10 NET0212 NET067 NET0280 VDDQ PFET_01V8 W='2*1U' L=30N
XM27 NET0130 NET067 NET0326 VSSQ
+ NFET_01V8 L=0.03U W=3U NF=2 M=1
XM6 VDDQ NET0130 NET0282 VDDQ PFET_01V8 W=0.6U L=0.06U $ CHECKED
XM33 NET0227 NET0356 VSSQ VSSQ NFET_01V8 W='0.2*1U' L=60N
XM30 NET0338 NET0227 NET0121 VSSQ NFET_01V8 L=0.03U W=0.2U NF=2 M=1
XM22 VSSQ NET0227 NET0165 VSSQ NFET_01V8 W='1.5*1U' L=30N
XM48 VDDQ NET0151 NET0300 VDDQ PFET_01V8 W='0.2*1U' L=60N
XM51 NET047 NET067 NET0234 VSSQ NFET_01V8 W='1.5*1U' L=40N
XM50 NET0268 NET077 VSSQ VSSQ NFET_01V8 W='2*1U' L=40N
XM21 VSSQ NET0268 NET0234 VSSQ NFET_01V8 L=0.06U W=1U NF=2 M=1
XM24 NET0212 NET067 VDDQ VDDQ PFET_01V8 W='2*1U' L=30N
XM5 NET0300 NET0151 VDDQ VDDQ PFET_01V8
+ L=0.06U W=0.2U NF=2 M=1
XM41 VDDQ NET0227 NET02 VDDQ PFET_01V8
+ L=0.03U W=0.6U NF=2 M=1
XM47 NET0227 NET0356 VSSQ VSSQ NFET_01V8 W='0.2*1U' L=60N
XM45 NET0300 NET0227 NET077 VSSQ NFET_01V8 L=0.06U NFIN=6 NF=2
XM49 NET0130 NET067 VDDQ VDDQ PFET_01V8
+ L=0.06U W=3U NF=2 M=1
XM34 NET0268 NET077 VDDQ VDDQ PFET_01V8 L=0.06U NFIN=20 NF=2
XM3 NET077 NET0227 NET073 VDDQ
+ PFET_01V8 L=0.03U NFIN=20 NF=2
XM9 VDDQ NET0268 NET0280 VDDQ PFET_01V8
+ L=0.06U W=1.5U NF=2 M=1
XM46 NET0268 NET077 VSSQ VSSQ NFET_01V8 W=2U L=0.04U
XM11 VSSQ NET0130 NET099 VSSQ NFET_01V8 W='0.2*1U' L=30N
XM14 NET0121 NET0165 NET0268 VSSQ
+ NFET_01V8 L=0.03U W=0.4U NF=2 M=1
XM18 NET019 NET0130 VSSQ VSSQ NFET_01V8 L=0.03U NFIN=4 NF=2
XM35 NET0130 NET0121 VDDQ VDDQ PFET_01V8 W='2*1U' L=40N
XM4 NET073 NET0227 NET069 VDDQ PFET_01V8
+ L=0.03U W=2U NF=2 M=1
XM13 NET0280 NET0268 VDDQ VDDQ PFET_01V8
+ L=0.06U W=1.5U NF=2 M=1
XM28 VSSQ NET0268 NET0234 VSSQ NFET_01V8 L=0.06U NFIN=10 NF=2
XM31 VSSQ NET0151 NET0300 VSSQ NFET_01V8 W='3*1U' L=40N
XM38 NET0121 NET0227 NET0268 VDDQ PFET_01V8 W='3*1U' L=40N
XM7 NET0326 NET0121 VSSQ VSSQ NFET_01V8 W='2*1U' L=30N
.ENDS BLK_054

.SUBCKT BLK_058 NET0152 DVDD NET0375 VSS
XM9 NET0375 NET0152 NET0312 DVDD PFET_01V8 W=1.5U L=0.03U
XM11 NET0375 NET0152 NET0207 VSS NFET_01V8 W=0.6U L=0.06U
R6 NET0312 NET0132 0.02
XM8 NET0207 NET0152 NET0375 VSS NFET_01V8 L=0.06U W=0.6U NF=2 M=1
XM10 DVDD NET0375 NET0207 VSS NFET_01V8 L=0.04U NFIN=15 NF=2
XM1 VSS NET0152 NET0207 VSS NFET_01V8 W=1U L=0.04U
XM5 NET0312 NET0375 VSS DVDD PFET_01V8 L=0.03U NFIN=2 NF=2
XM7 NET0375 NET0152 NET0207 VSS NFET_01V8 W='0.6*1U' L=60N
XM2 NET0132 NET0152 DVDD DVDD PFET_01V8
+ L=0.03U W=2U NF=2 M=1
XM3 NET0375 NET0152 NET0207 VSS
+ NFET_01V8 L=0.06U NFIN=6 NF=2
XM4 DVDD NET0375 NET0207 VSS NFET_01V8 L=0.04U W=1.5U NF=2 M=1
.ENDS BLK_058

.subckt blk_062 net191 net395 dvss net359 net206 net396 vddq
xm20 net198 net161 dvss dvss nfet_01v8 l=0.06u nfin=30 nf=2
xm5 net359 net206 vddq vddq pfet_01v8 l=0.06u nfin=20 nf=2
xm12 net395 net206 net383 dvss nfet_01v8 w=3u l=0.03u
xm2 dvss net396 net161 dvss nfet_01v8 w='0.2*1u' l=30n
xm7 dvss net206 net359 dvss nfet_01v8 w='2*1u' l=60n
xm17 net207 vddq vddq vddq pfet_01v8 w=0.2u l=0.03u
xm11 vddq net396 net161 vddq pfet_01v8 w=1.5u l=0.04u
xm8 net300 net396 vddq vddq pfet_01v8 l=0.03u nfin=20 nf=2
xm6 net207 net396 net206 dvss nfet_01v8 w='3*1u' l=40n $ checked
xm15 dvss dvss net161 dvss nfet_01v8 w='0.2*1u' l=30n
xm22 net191 net395 dvss dvss nfet_01v8 w=1u l=0.04u
xm4 net207 net395 dvss dvss nfet_01v8 l=0.03u nfin=6 nf=2
xm9 net191 net395 vddq vddq pfet_01v8 l=0.04u nfin=10 nf=2
xm1 net300 net396 net206 vddq pfet_01v8 l=0.03u nfin=20 nf=2
xm3 vddq net395 net206 vddq pfet_01v8 l=0.04u nfin=15 nf=2
xm23 net191 net395 vddq vddq pfet_01v8 l=0.04u nfin=10 nf=2
d21 dvss net161 ndio area=0.1p
xm18 net161 net396 vddq vddq pfet_01v8 l=0.04u w=1.5u nf=2 m=1
xm14 vddq net206 net395 vddq pfet_01v8 w='2*1u' l=30n
xm16 net395 net161 vddq vddq pfet_01v8 w=0.6u l=0.06u $ checked
xm19 net191 net395 vddq vddq pfet_01v8 w='1*1u' l=40n
xm13 dvss net161 net383 dvss nfet_01v8 w=3u l=0.06u $ checked
xm10 net198 net206 net395 dvss nfet_01v8
+ l=0.03u w=3u nf=2 m=1
.ends blk_062

.subckt blk_066 vpp sig191 sig110 vbb sig256 sig309
xm5 sig309 sig110 vbb vbb nfet_01v8 l=0.03u w=3u nf=2 m=1
xm1 vbb sig256 sig309 vbb nfet_01v8 w=3u l=0.03u
xm2 sig191 sig110 sig309 vpp pfet_01v8 w='1.5*1u' l=60n
xm4 sig309 sig256 vbb vbb nfet_01v8 w=3u l=0.03u
xm3 sig309 sig256 vbb vbb nfet_01v8 w='3*1u' l=30n
.ends blk_066

.subckt blk_070 pin90 net381 net207 net156 pin91 net235
xm13 net301 net381 net109 pin91 nfet_01v8 w='1.5*1u' l=40n
xr7 net380 net100 rppolywo l=2u w=1u
xm2 pin90 net99 net99 pin90 pfet_01v8 l=0.04u nfin=15 nf=2
xr11 net100 net260 rppolywo l=2u w=1u
xm5 net263 net207 pin91 pin91 nfet_01v8
+ l=0.04u w=0.2u nf=2 m=1
xm3 net301 net381 net263 pin91 nfet_01v8 w=1.5u l=0.04u
xc8 net380 net235 mimcap_sin c=1p
xm1 net260 net99 pin90 pin90 pfet_01v8 w='1*1u' l=30n $ checked
xm9 net109 net381 net260 pin91 nfet_01v8 w='1.5*1u' l=40n
xm6 net207 net207 pin91 pin91 nfet_01v8 l=0.06u nfin=2 nf=2
xm10 pin90 net260 net235 pin90
+ pfet_01v8 l=0.06u nfin=20 nf=2
xm12 net99 net156 net263 pin91 nfet_01v8 w=1.5u l=0.04u
xm4 pin91 net207 net235 pin91 nfet_01v8 l=0.03u nfin=20 nf=2
.ends blk_070

.subckt blk_074 net051 net074 net0267 vcc dvss
xm29 dvss net0338 net0312 dvss nfet_01v8 w='0.2*1u' l=30n
xm27 net0183 net082 vcc vcc pfet_01v8 l=0.06u w=1u nf=2 m=1
xm33 net084 net082 net0134 dvss
+ nfet_01v8 l=0.03u nfin=20 nf=2
xm1 net0248 net054 net058 vcc pfet_01v8 l=0.04u nfin=15 nf=2
xm5 vcc net0183 net058 vcc pfet_01v8 w=0.4u l=0.06u
xm20 dvss net051 net082 dvss nfet_01v8 l=0.03u nfin=2 nf=2 $ checked
xm23 vcc net051 net082 vcc pfet_01v8 l=0.04u nfin=10 nf=2
xm38 net0230 dvss dvss dvss nfet_01v8 w=0.2u l=0.03u
xm13 net0267 net054 dvss dvss nfet_01v8 w='0.2*1u' l=30n
xm19 net0134 net082 net0226 vcc pfet_01v8 l=0.06u nfin=6 nf=2
xm7 net084 net074 vcc vcc pfet_01v8 l=0.04u nfin=30 nf=2
xm28 vcc net0134 net0338 vcc pfet_01v8 w='2*1u' l=30n
xm30 net0248 net082 net0338 vcc
+ pfet_01v8 l=0.04u nfin=4 nf=2
xm31 net084 net074 vcc vcc pfet_01v8 l=0.04u nfin=30 nf=2
xm8 dvss dvss net084 dvss nfet_01v8 w=0.2u l=0.03u
xm21 net0338 net082 net0248 vcc pfet_01v8 w='0.4*1u' l=40n
xm12 vcc net082 net0183 vcc pfet_01v8 w=1u l=0.06u
xm15 net054 net0248 dvss dvss nfet_01v8 l=0.04u w=3u nf=2 m=1
xm35 net0338 net082 net0248 vcc pfet_01v8 l=0.04u nfin=4 nf=2
xm6 net084 net074 vcc vcc pfet_01v8 l=0.04u w=3u nf=2 m=1
xm41 vcc net0248 net054 vcc pfet_01v8 l=0.03u w=2u nf=2 m=1
xm14 net054 net0248 dvss dvss nfet_01v8 l=0.04u nfin=30 nf=2
xm42 vcc net0338 net0226 vcc pfet_01v8 l=0.04u nfin=4 nf=2
xm2 net0338 net0183 net0230 dvss nfet_01v8 w='3*1u' l=30n
xm17 dvss net054 net063 dvss nfet_01v8 w=2u l=0.06u
xm22 dvss net082 net0183 dvss nfet_01v8 w=2u l=0.03u
xm9 net0248 net082 net0338 vcc pfet_01v8 w=0.4u l=0.04u
xm24 net084 net082 net0134 dvss nfet_01v8 w='2*1u' l=30n
xm43 net0253 net0183 net0248 dvss nfet_01v8 w=3u l=0.03u
xm3 net054 net0248 dvss dvss nfet_01v8 w='3*1u' l=40n
xm39 net0134 net0183 net0312 dvss nfet_01v8 l=0.04u nfin=10 nf=2
xm10 net0230 net0183 net0253 dvss
+ nfet_01v8 l=0.03u nfin=30 nf=2
xm18 net0267 net054 vcc vcc pfet_01v8 l=0.03u w=0.6u nf=2 m=1
xm16 net0248 net082 net063 dvss nfet_01v8 w=0.6u l=0.03u
xm36 vcc net051 net082 vcc pfet_01v8 w='1*1u' l=40n
xm34 dvss net074 net084 dvss nfet_01v8 l=0.04u w=1u nf=2 m=1
xm32 net0248 net054 net058 vcc pfet_01v8
+ l=0.04u w=1.5u nf=2 m=1
xm25 net056 net0183 net0134 vcc pfet_01v8 l=0.06u nfin=6 nf=2
xm40 vcc net074 net084 vcc pfet_01v8 w=3u l=0.04u
xm37 net084 net0183 net056 vcc pfet_01v8 l=0.06u nfin=6 nf=2
xm11 dvss net0134 net0338 dvss nfet_01v8 w=1.5u l=0.04u
xm26 net0183 net082 vcc vcc pfet_01v8 w='1*1u' l=60n $ checked
xm4 dvss dvss net0230 dvss nfet_01v8 l=0.03u w=0.2u nf=2 m=1
.ends blk_074

.subckt blk_078 net88 net349 vperi vss net203
xm42 net103 net303 net365 vss nfet_01v8 w=1.5u l=0.06u
xm16 net303 net203 vss vss nfet_01v8 l=0.06u w=0.2u nf=2 m=1
xm5 vss net322 net395 vss nfet_01v8 l=0.03u w=1u nf=2 m=1
xm32 net395 net303 net365 vperi pfet_01v8 w=3u l=0.03u $ checked
xm17 net395 net322 vss vss nfet_01v8 w=1u l=0.03u
xm10 vperi net365 net54 vperi pfet_01v8 w=0.6u l=0.03u
xm41 vperi net54 net349 vperi pfet_01v8 l=0.03u w=0.4u nf=2 m=1
xm34 net103 net54 vss vss nfet_01v8 l=0.03u nfin=4 nf=2
xm7 net103 net54 vss vss nfet_01v8 w='0.4*1u' l=30n
xm19 net303 net203 net209 vperi pfet_01v8 w='2*1u' l=40n
xm8 net364 net34 net322 vperi pfet_01v8 l=0.06u w=3u nf=2 m=1
xm39 net395 net322 vperi vperi pfet_01v8 w=0.6u l=0.04u
xm33 net330 net395 net126 vss nfet_01v8 l=0.06u nfin=10 nf=2
xm36 net365 net34 net395 vss nfet_01v8 w=0.6u l=0.06u
xm23 net349 net54 vss vss nfet_01v8 l=0.03u nfin=10 nf=2
xm24 vperi net54 net349 vperi pfet_01v8 l=0.03u w=0.4u nf=2 m=1
xm18 net137 net395 vss vss nfet_01v8 l=0.06u nfin=10 nf=2
xm14 net189 net88 net364 vss nfet_01v8 l=0.06u nfin=20 nf=2
xm35 net103 net54 vperi vperi pfet_01v8 l=0.03u w=3u nf=2 m=1
xm9 net365 net34 net395 vss nfet_01v8 w='0.6*1u' l=60n
xm45 net126 net395 vperi vperi pfet_01v8 w='2*1u' l=60n
xm6 net54 net365 vperi vperi pfet_01v8 w=0.6u l=0.03u
xm28 net103 net34 net365 vperi pfet_01v8 w=0.6u l=0.03u
xm43 net322 net34 net364 vperi pfet_01v8 l=0.06u nfin=30 nf=2
xm44 net395 net322 vss vss nfet_01v8 w='1*1u' l=30n
xm26 net395 net34 net365 vss nfet_01v8 w='0.6*1u' l=60n
xm15 net303 net203 vss vss nfet_01v8 l=0.06u w=0.2u nf=2 m=1
xi0 net34 net303 vss net395 net365 vperi net322
+ net126 net54 net189 net88 blk_078_sub0
xm2 vperi net203 net209 vperi pfet_01v8 w=2u l=0.04u
xm40 net349 net54 vss vss nfet_01v8 w=1u l=0.03u
xm3 net126 net395 vperi vperi pfet_01v8 w=2u l=0.06u
xm20 vss net203 net303 vss nfet_01v8 l=0.06u nfin=2 nf=2
xm30 net137 net395 net330 vss nfet_01v8 l=0.06u w=1u nf=2 m=1
xm38 net395 net34 net365 vss nfet_01v8 l=0.06u nfin=6 nf=2
xm13 net364 net88 vperi vperi pfet_01v8 l=0.06u nfin=20 nf=2
xm11 net322 net303 net364 vss nfet_01v8 w='0.4*1u' l=30n
xm21 vperi net365 net54 vperi pfet_01v8 l=0.03u nfin=6 nf=2
.ends blk_078

.subckt blk_082 vperi dvss sig24
q13 dvss dvss sig204 pnp5 area=1
xm11 vperi sig238 sig24 vperi pfet_01v8 w=3u l=0.04u
xm4 dvss vperi dvss dvss nfet_01v8 w=0.2u l=0.03u
xr19 sig204 sig24 rppolywo l=95u w=1u
xm3 vperi sig238 sig47 vperi pfet_01v8 w='3*1u' l=30n
xm7 sig24 sig238 vperi vperi pfet_01v8 w=3u l=0.04u
q1 dvss dvss sig129 pnp5 area=8
xm10 sig299 sig299 sig132 dvss nfet_01v8 l=0.03u nfin=20 nf=2
xm8 sig64 sig47 sig299 vperi pfet_01v8 w='0.4*1u' l=30n
xm15 dvss sig299 sig132 dvss nfet_01v8 l=0.03u nfin=20 nf=2 $ checked
xm18 vperi vperi sig132 vperi pfet_01v8 l=0.03u nfin=2 nf=2
xm16 sig238 sig310 sig64 vperi pfet_01v8 w='1.5*1u' l=60n
xm2 dvss dvss sig204 dvss nfet_01v8 w='0.2*1u' l=30n
xm12 sig310 sig238 vperi vperi pfet_01v8 w=3u l=0.04u $ checked
xi0 vperi sig238 sig64 dvss sig299 blk_082_sub0
q5 dvss dvss sig310 pnp5 area=1
xr6 sig129 sig47 rppolywo l=10u w=1u
.ends blk_082

.subckt blk_086 vssq dvdd net0213 net067 net0385
xm20 dvdd net0160 net081 dvdd pfet_01v8
+ l=0.03u w=1u nf=2 m=1
xm8 net081 net0160 dvdd dvdd pfet_01v8 w='1*1u' l=30n
xm6 net047 net0213 dvdd dvdd pfet_01v8
+ l=0.04u w=1.5u nf=2 m=1
xm3 dvdd net067 net0307 dvdd pfet_01v8 w='1*1u' l=60n
xm10 vssq net0213 net0220 vssq nfet_01v8
+ l=0.06u w=0.6u nf=2 m=1
xm11 net0307 net067 vssq vssq nfet_01v8 w=0.2u l=0.06u
xm12 dvdd net067 net081 dvdd pfet_01v8
+ l=0.04u w=1.5u nf=2 m=1
xm15 net047 net0213 net0160 dvdd pfet_01v8
+ l=0.04u w=1.5u nf=2 m=1
xm16 net0385 net0307 net081 dvdd
+ pfet_01v8 l=0.06u nfin=30 nf=2
xm19 net0307 net067 dvdd dvdd pfet_01v8 w='1*1u' l=60n
xm4 vssq net0213 net0160 vssq nfet_01v8
+ l=0.03u w=0.4u nf=2 m=1
xm7 net081 net0213 net0385 dvdd pfet_01v8 l=0.03u w=1u nf=2 m=1
xm18 net0220 net0307 net0385 vssq nfet_01v8 w=1.5u l=0.03u
xm5 dvdd net0160 net081 dvdd pfet_01v8 l=0.03u w=1u nf=2 m=1
xm1 net0160 vssq net0186 vssq nfet_01v8
+ l=0.03u w=0.2u nf=2 m=1
xm17 dvdd net0160 net081 dvdd pfet_01v8 l=0.03u nfin=10 nf=2
xm9 dvdd net067 net0307 dvdd pfet_01v8 w=1u l=0.06u
xm2 vssq net0160 net0224 vssq nfet_01v8 w=0.2u l=0.03u
xm14 net0307 net067 vssq vssq nfet_01v8 w=0.2u l=0.06u
xm13 net0224 net067 net0385 vssq nfet_01v8 w='0.6*1u' l=60n
.ends blk_086

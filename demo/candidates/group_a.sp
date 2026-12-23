* demo candidates, style 1

.subckt blk_004 dvdd vss net042 net0179 net029 net0214 net0233 net0128 net0212
m9 net0207 net0212 net0255 dvdd pch l=0.04u w=0.4u nf=2 m=1
m4 net053 net0179 net0195 dvdd pch l=0.06u w=1.5u nf=2 m=1
m13 net0249 net053 dvdd dvdd pch l=0.06u nfin=30 nf=2
m1 dvdd net053 net0249 dvdd pch l=0.06u nfin=30 nf=2
m16 net042 net0128 net0207 vss nch l=0.03u w=0.2u nf=2 m=1
m11 net0255 net0212 net0207 dvdd pch w=0.4u l=0.04u
m8 net0207 net0128 net042 vss nch l=0.03u nfin=2 nf=2
m12 net0207 net0212 net0255 dvdd pch w='0.4*1u' l=40n
m17 net0255 net029 net0264 dvdd pch l=0.03u w=3u nf=2 m=1 $ checked
m7 net0255 net0214 dvdd dvdd pch l=0.04u nfin=6 nf=2
m6 net0249 net053 dvdd dvdd pch w=3u l=0.06u
xi0 net0207 net0212 net0255 dvdd net053 net0195 vss
+ net0233 net0264 net0249 net0179 net042 blk_004_sub0
m2 net053 net0128 net0264 vss nch l=0.03u w=1.5u nf=2 m=1
.ends blk_004

.SUBCKT BLK_008 N353 VDDH VDDL VSS N209
M9 N075 N209 N256 VDDH PCH_25 W='1.5*1U' L=40N
M12 N353 N256 VSS VSS NCH_25 L=0.04U W=2U NF=2 M=1
M3 N328 N114 VSS VSS NCH_25 L=0.06U NFIN=15 NF=2
M10 N256 N209 VSS VSS NCH_25 W='0.2*1U' L=30N
M11 VDDH N328 N075 VDDH PCH_25 W='1*1U' L=60N
XI0 VDDL N209 N114 N353 N256 VDDH VSS N032 BLK_008_SUB0
M4 N328 N114 N032 VDDH PCH_25 L=0.03U NFIN=6 NF=2
M5 N032 N114 N328 VDDH PCH_25 L=0.03U W=0.6U NF=2 M=1
M7 N032 N114 N328 VDDH PCH_25 W='0.6*1U' L=30N
M1 N328 N114 N032 VDDH PCH_25 W=0.6U L=0.03U
.ENDS BLK_008

.SUBCKT BLK_012 SIG218 PIN93 SIG14 SIG234 SIG85 SIG145 SIG67 PIN92
M19 SIG218 SIG67 SIG85 PIN92 PCH W=0.6U L=0.03U
M20 SIG67 SIG234 SIG145 PIN93 NCH W='2*1U' L=40N
M16 SIG145 SIG234 SIG67 PIN93 NCH W=2U L=0.04U
M14 SIG67 SIG218 SIG85 PIN92 PCH L=0.03U W=0.6U NF=2 M=1
M8 SIG67 SIG218 SIG14 PIN93 NCH L=0.03U NFIN=15 NF=2
M10 SIG67 SIG234 SIG145 PIN93 NCH L=0.04U W=2U NF=2 M=1
M18 SIG218 SIG67 SIG85 PIN92 PCH L=0.03U W=0.6U NF=2 M=1
M4 SIG145 SIG234 SIG218 PIN93 NCH L=0.03U W=2U NF=2 M=1
M3 SIG67 SIG218 SIG85 PIN92 PCH L=0.03U NFIN=6 NF=2
M15 SIG218 SIG234 SIG67 PIN93 NCH L=0.03U NFIN=10 NF=2
M17 SIG145 SIG234 SIG218 PIN93 NCH W='2*1U' L=30N
M12 SIG14 SIG218 SIG67 PIN93 NCH W='1.5*1U' L=30N
M7 SIG85 SIG218 SIG67 PIN92 PCH W='0.6*1U' L=30N
M9 SIG85 SIG67 SIG218 PIN92 PCH W=0.6U L=0.03U
M2 SIG14 SIG67 SIG218 PIN93 NCH L=0.03U NFIN=30 NF=2
M5 SIG14 SIG218 SIG67 PIN93 NCH W=1.5U L=0.03U
M6 SIG85 SIG67 SIG218 PIN92 PCH W='0.6*1U' L=30N
M1 SIG218 SIG234 SIG145 PIN93 NCH W=2U L=0.03U
M11 SIG218 SIG234 SIG145 PIN93 NCH W='2*1U' L=30N
M13 SIG14 SIG218 SIG67 PIN93 NCH W=1.5U L=0.03U
.ENDS BLK_012

.subckt blk_016 n209 n047 vcc dvss n187 n052
xi2 dvss vcc n047 blk_016_sub2
m8 n047 n047 vcc vcc pch l=0.06u w=2u nf=2 m=1
m2 vcc n047 n087 vcc pch w=3u l=0.03u
m3 dvss n098 n209 dvss nch w=0.2u l=0.04u
m11 n098 n187 n087 vcc pch l=0.03u nfin=10 nf=2
m4 n209 n052 n087 vcc pch l=0.03u nfin=4 nf=2
xi0 dvss vcc n098 blk_016_sub0
xi1 n098 dvss n052 blk_016_sub1
.ends blk_016

.subckt blk_020 sig152 sig169 vss dvdd sig154 sig28
m11 sig156 sig344 sig154 dvdd pch l=0.04u w=1u nf=2 m=1 $ checked
m3 vss sig28 sig3 vss nch w='3*1u' l=30n
m8 vss sig28 sig28 vss nch l=0.03u w=3u nf=2 m=1
m10 dvdd sig344 sig344 dvdd pch w=0.6u l=0.03u
m4 sig154 sig152 sig3 vss nch l=0.06u w=0.4u nf=2 m=1
xi1 dvdd sig169 sig156 sig3 sig152 sig154
+ vss sig344 sig28 blk_020_sub1
m1 sig28 dvdd dvdd dvdd pch l=0.03u w=0.2u nf=2 m=1
m12 dvdd dvdd sig3 dvdd pch w=0.2u l=0.03u
c9 vss sig154 20p
xi0 sig154 sig152 sig3 vss sig344 sig28 blk_020_sub0
.ends blk_020

.subckt blk_024 net189 net393 vss net65 vcc net80 net300 net104 net202 net222 net30
m8 net80 net393 net101 vss nch l=0.03u nfin=20 nf=2
m10 net203 net202 net329 vss nch l=0.04u nfin=6 nf=2
m7 net329 net202 net170 vss nch l=0.04u nfin=6 nf=2
m11 net8 net189 vcc vcc pch l=0.03u nfin=30 nf=2
m17 vcc net189 net8 vcc pch l=0.03u w=3u nf=2 m=1
m5 vcc net189 net8 vcc pch w='3*1u' l=30n
m21 net343 net189 vcc vcc pch w=0.6u l=0.06u
m16 vss net202 net170 vss nch l=0.04u w=0.6u nf=2 m=1
m18 net203 net393 net30 vss nch w=3u l=0.03u
m13 vss net202 net101 vss nch w='0.4*1u' l=60n
m19 vcc net189 net8 vcc pch w=3u l=0.03u
m1 net375 net189 vcc vcc pch l=0.06u nfin=6 nf=2
m22 net80 net300 net375 vcc pch w=0.2u l=0.03u
m12 net375 net300 net80 vcc pch l=0.03u nfin=2 nf=2
m6 net80 net300 net375 vcc pch l=0.03u nfin=2 nf=2
m20 net101 net65 net52 vcc pch l=0.04u nfin=20 nf=2
m2 net8 net300 net30 vcc pch l=0.03u w=0.4u nf=2 m=1
m9 vcc net222 net52 vcc pch w=0.6u l=0.06u $ checked
m4 net80 net393 net101 vss nch l=0.03u nfin=20 nf=2
m14 net80 net300 net375 vcc pch w='0.2*1u' l=30n
m23 net52 net104 net203 vcc pch l=0.03u nfin=15 nf=2
m3 vcc net189 net53 vcc pch w=3u l=0.03u
m15 net343 net300 net80 vcc pch w=0.2u l=0.03u
m24 net30 net300 net53 vcc pch l=0.03u nfin=4 nf=2
.ends blk_024

.SUBCKT BLK_028 VSS SIG172 SIG28 SIG203 SIG95 VPERI
M14 VPERI SIG152 SIG152 VPERI PCH L=0.06U W=2U NF=2 M=1
M17 SIG181 SIG172 SIG222 VSS NCH L=0.03U NFIN=10 NF=2
M7 VPERI SIG152 SIG222 VPERI PCH W=3U L=0.03U
M16 SIG28 SIG152 VPERI VPERI PCH W=3U L=0.06U
M12 SIG181 SIG203 VSS VSS NCH L=0.03U NFIN=4 NF=2
M11 VSS SIG256 SIG256 VSS NCH L=0.03U W=0.2U NF=2 M=1
M8 SIG181 SIG172 SIG222 VSS NCH L=0.03U NFIN=10 NF=2
M4 SIG222 SIG172 SIG181 VSS NCH W=1U L=0.03U
M9 SIG203 SIG203 VSS VSS NCH W='1.5*1U' L=30N
M5 SIG222 SIG222 VPERI VPERI PCH L=0.03U W=2U NF=2 M=1
M2 SIG152 SIG222 VPERI VPERI PCH L=0.04U NFIN=4 NF=2
M18 VSS SIG256 SIG28 VSS NCH W=1U L=0.06U
M3 SIG222 SIG172 SIG181 VSS NCH L=0.03U NFIN=10 NF=2
M6 SIG152 SIG222 VPERI VPERI PCH L=0.04U W=0.4U NF=2 M=1
M10 SIG152 SIG222 VPERI VPERI PCH W='0.4*1U' L=40N
M13 SIG152 SIG95 SIG181 VSS NCH W='1*1U' L=30N
M15 SIG152 SIG222 VPERI VPERI PCH W=0.4U L=0.04U
M1 VPERI SIG222 SIG256 VPERI PCH L=0.03U NFIN=30 NF=2
.ENDS BLK_028

.subckt blk_032 net026 net0295 net0113 net0360 net0290 net019 dvss net0330 net068 net0322 net0102 net0133 net0181
m16 net0133 net0181 net0254 dvss nch l=0.04u w=0.6u nf=2 m=1 $ checked
m1 net0336 net0290 dvss dvss nch l=0.03u w=1.5u nf=2 m=1
m18 net0329 net026 net0107 dvss nch w='1.5*1u' l=30n
m12 net0336 net026 net0259 dvss nch w='0.2*1u' l=40n
m27 net0329 net026 net0107 dvss nch w='1.5*1u' l=30n
m24 net0254 net026 net0178 dvss nch w='1*1u' l=60n
m6 net0336 net0290 dvss dvss nch l=0.03u nfin=15 nf=2
m2 net0254 net026 net0178 dvss nch w=1u l=0.06u
m8 net049 net0322 net068 dvss nch w=3u l=0.04u
m21 net068 net0322 net049 dvss nch l=0.04u w=3u nf=2 m=1
m11 net068 net0102 net0259 dvss nch w=0.6u l=0.03u
m5 net0107 net026 net0329 dvss nch w='1.5*1u' l=30n
m7 net068 net0322 net049 dvss nch l=0.04u nfin=30 nf=2
m14 net0336 net0290 dvss dvss nch w=1.5u l=0.03u
m23 dvss net0290 net0178 dvss nch w='1*1u' l=60n
m13 net0364 net0290 dvss dvss nch l=0.04u w=2u nf=2 m=1
m19 net0254 net026 net0178 dvss nch l=0.06u w=1u nf=2 m=1
m25 net0133 net0330 net0259 dvss nch w='0.4*1u' l=40n
m22 net0329 net026 net0107 dvss nch w='1.5*1u' l=30n
m9 net0336 net0290 dvss dvss nch l=0.03u w=1.5u nf=2 m=1 $ checked
m28 net0133 net019 net0329 dvss nch l=0.04u nfin=10 nf=2
m20 net0133 net0330 net0259 dvss nch l=0.04u nfin=4 nf=2
m10 net0259 net0330 net0133 dvss nch w='0.4*1u' l=40n
m4 net068 net0360 net0329 dvss nch l=0.04u nfin=15 nf=2
m15 dvss net0290 net0107 dvss nch l=0.03u nfin=15 nf=2
m26 net068 net0295 net0254 dvss nch w='0.6*1u' l=30n
m3 net0364 net026 net049 dvss nch l=0.04u nfin=6 nf=2
m17 net049 net0113 net0133 dvss nch w=1.5u l=0.03u
.ends blk_032

.subckt blk_036 net205 vperi vssq
m10 net68 net68 vssq vssq nch l=0.03u w=1u nf=2 m=1
m7 vssq net118 net118 vssq nch l=0.03u nfin=10 nf=2
m9 vperi net270 net141 vperi pch w='0.2*1u' l=40n
m8 net265 net68 net270 vssq nch w='1*1u' l=40n
m11 net118 net118 vssq vssq nch w='1*1u' l=30n
m12 net108 net270 net205 vperi pch l=0.04u w=0.2u nf=2 m=1
r1 vssq net265 5k
m4 net108 net270 net141 vperi pch w='0.2*1u' l=40n
m6 net68 net270 vperi vperi pch l=0.03u nfin=10 nf=2
xi0 vperi net270 net68 net118 vssq blk_036_sub0
.ends blk_036

.subckt blk_040 n187 n051 vcc n174 gnd n395 n358
m2 n051 n358 gnd gnd nch l=0.04u w=3u nf=2 m=1
m7 n369 n174 n348 vcc pch w='1.5*1u' l=60n
m9 n348 n358 gnd gnd nch l=0.04u nfin=15 nf=2
m15 n348 n174 n369 vcc pch w='1.5*1u' l=60n
m13 n369 n187 n288 vcc pch w=0.6u l=0.04u
m1 gnd n358 n395 gnd nch w='1.5*1u' l=40n
m11 n369 n358 vcc vcc pch w=1u l=0.03u
m8 n288 n395 n051 vcc pch w='2*1u' l=60n
m10 gnd n395 n051 gnd nch l=0.03u nfin=10 nf=2
m5 n395 n051 n348 vcc pch l=0.04u nfin=4 nf=2
m3 n348 n174 n369 vcc pch l=0.06u w=1.5u nf=2 m=1
m6 gnd n358 n288 gnd nch l=0.03u w=2u nf=2 m=1
m14 gnd n051 n395 gnd nch w=1.5u l=0.03u
m4 n395 n358 gnd gnd nch l=0.04u w=1.5u nf=2 m=1
m12 n395 n358 gnd gnd nch w='1.5*1u' l=40n
.ends blk_040

.subckt blk_044 net0313 vss net0217 vddq
r9 vss net0164 5k
m16 vddq net0313 net0369 vddq pch l=0.06u nfin=20 nf=2
m20 net020 net0297 vddq vddq pch l=0.06u w=2u nf=2 m=1
m13 net0217 net0313 net0333 vddq pch w='0.2*1u' l=30n
m2 vddq net0297 net0333 vddq pch w='3*1u' l=60n
m11 net0241 net0241 vss vss nch l=0.06u w=3u nf=2 m=1
m15 net0295 vss vddq vddq pch w='0.6*1u' l=40n
m14 net0295 net0241 vss vss nch l=0.03u nfin=6 nf=2
xi1 net0241 net0313 net020 vddq net0213 blk_044_sub1
m6 net0297 net0241 net0164 vss nch l=0.03u nfin=15 nf=2
m17 vss net0241 net0295 vss nch l=0.03u w=0.6u nf=2 m=1
m1 vss net0241 net0241 vss nch w='3*1u' l=60n
m10 net0129 net0313 net0241 vddq pch l=0.06u nfin=6 nf=2
m7 net0129 net0297 vddq vddq pch l=0.06u w=2u nf=2 m=1
m3 net0369 net0297 net0297 vddq pch l=0.06u w=2u nf=2 m=1
xi0 net0129 net0313 net0241 vddq
+ vss net0295 net0297 blk_044_sub0
m18 net0297 net0297 net0213 vddq pch l=0.06u w=2u nf=2 m=1 $ checked
.ends blk_044

.subckt blk_048 sig158 sig331 sig127 dvss sig27
m5 sig292 sig373 sig102 dvss nch l=0.03u w=1.5u nf=2 m=1
m3 sig331 sig373 sig292 sig331 pch w='0.6*1u' l=30n
m14 sig127 sig324 sig104 dvss nch l=0.03u w=0.2u nf=2 m=1
xi0 sig104 sig158 sig315 blk_048_sub0
c2 sig27 sig324 5p
m10 sig127 sig315 sig324 dvss nch w=0.4u l=0.06u
c4 sig373 sig27 5p
m12 sig324 sig104 sig102 sig102 pch l=0.06u nfin=20 nf=2
m9 sig373 sig292 sig331 sig331 pch l=0.03u w=1u nf=2 m=1
c13 sig158 sig292 5p
m6 sig127 sig324 sig315 dvss nch l=0.03u w=0.2u nf=2 m=1
m11 sig102 sig324 sig315 sig102 pch l=0.04u nfin=2 nf=2
m7 sig373 sig292 sig102 dvss nch l=0.03u nfin=4 nf=2
.ends blk_048

.SUBCKT BLK_052 DVDD VSS X352_I X187_I X349_I
M1 X236_I X149_I X228_I VSS NCH L=0.04U NFIN=30 NF=2
M11 X108_I X149_I X228_I VSS NCH L=0.04U W=3U NF=2 M=1 $ CHECKED
M7 X266_I X187_I X358_I VSS NCH W=3U L=0.03U
M20 X108_I X149_I X228_I VSS NCH L=0.04U NFIN=30 NF=2
M31 DVDD X228_I X358_I DVDD PCH W='3*1U' L=30N $ CHECKED
M32 X236_I VSS X171_I VSS NCH W='0.2*1U' L=30N
M21 X228_I X149_I X108_I VSS NCH W='3*1U' L=40N
M5 X358_I X228_I DVDD DVDD PCH L=0.03U NFIN=30 NF=2 $ CHECKED
M12 X149_I X187_I X251_I DVDD PCH L=0.06U W=0.6U NF=2 M=1
XI1 DVDD X349_I X251_I X352_I BLK_052_SUB1
M19 X358_I X187_I X266_I VSS NCH L=0.03U NFIN=30 NF=2
M9 VSS X187_I X108_I VSS NCH L=0.03U NFIN=15 NF=2
XI2 VSS X358_I X352_I X187_I X146_I X228_I
+ X266_I X236_I X149_I DVDD BLK_052_SUB2
M27 X352_I X358_I DVDD DVDD PCH W=2U L=0.04U
XI0 X149_I X187_I X251_I DVDD X349_I VSS
+ X358_I X266_I X146_I X228_I BLK_052_SUB0
M30 X352_I X358_I DVDD DVDD PCH W=2U L=0.04U
M2 X228_I X149_I X108_I VSS NCH W=3U L=0.04U
M28 X358_I X187_I X146_I VSS NCH L=0.03U NFIN=30 NF=2
M23 X352_I X358_I DVDD DVDD PCH L=0.04U W=2U NF=2 M=1
M33 DVDD DVDD X349_I DVDD PCH W='0.2*1U' L=30N
.ENDS BLK_052

.subckt blk_056 sig305 sig126 sig244 sig123 pin92 sig339 pin93 sig179 sig398 sig112 sig53 sig42
m12 sig112 sig244 sig155 pin93 nch l=0.06u nfin=10 nf=2
xi0 sig339 sig123 sig155 pin93 sig305 sig53 sig219 sig42 sig179 pin92 sig398 blk_056_sub0
m8 sig179 sig155 sig219 pin92 pch w=3u l=0.03u
m15 sig126 sig244 sig219 pin93 nch l=0.03u w=1u nf=2 m=1 $ checked
m3 sig53 sig305 sig339 pin93 nch l=0.04u nfin=10 nf=2
m11 sig339 sig305 sig53 pin93 nch w=1u l=0.04u
m6 sig339 sig305 sig398 pin93 nch l=0.06u nfin=4 nf=2
m2 sig53 sig123 sig219 pin93 nch w=1.5u l=0.03u
m10 sig339 sig305 sig53 pin93 nch l=0.04u w=1u nf=2 m=1
m14 sig219 sig155 sig42 pin93 nch w='2*1u' l=60n
m7 sig155 sig219 sig42 pin93 nch l=0.03u w=2u nf=2 m=1
.ends blk_056

.SUBCKT BLK_060 N324 VSS N074 N330 VDD_CORE N187
R9 N086 N121 2K
M6 VDD_CORE N187 N187 VDD_CORE PCH W=1U L=0.03U
M8 N074 N187 VDD_CORE VDD_CORE PCH W=1U L=0.03U
R4 N098 N303 2K
M7 N292 N330 N210 VDD_CORE PCH L=0.03U NFIN=6 NF=2
XI0 N210 N054 N303 N031 N121 VSS N086 BLK_060_SUB0
M16 VSS N054 N054 VSS NCH L=0.04U W=1.5U NF=2 M=1 $ CHECKED
XI1 VDD_CORE N187 N292 N074 N098 BLK_060_SUB1
M13 N121 N324 N292 VDD_CORE PCH W=2U L=0.03U
M2 VSS N121 N074 VSS NCH L=0.04U W=2U NF=2 M=1
M1 VDD_CORE VDD_CORE N031 VDD_CORE PCH L=0.03U W=0.2U NF=2 M=1 $ CHECKED
.ENDS BLK_060

.subckt blk_064 net064 vperi vss net0294
m31 vss net064 net0130 vss nch l=0.03u nfin=15 nf=2
m26 vss net070 net0388 vss nch l=0.06u nfin=4 nf=2
m16 net0372 net0373 vss vss nch w='0.4*1u' l=40n
m27 net0388 net070 vss vss nch w='0.4*1u' l=60n
m30 net0373 net0388 vss vss nch l=0.03u nfin=4 nf=2
m11 net0388 net070 vperi vperi pch w='2*1u' l=40n
m13 net0388 net070 vperi vperi pch w=2u l=0.04u
m24 vss net0279 net0205 vss nch w=3u l=0.06u
m6 net0279 net0373 vperi vperi pch w=3u l=0.06u
m18 vss net0205 net0294 vss nch l=0.03u nfin=4 nf=2
xi1 net0388 net070 vperi net0131 net0130 vss net0205 net0279 blk_064_sub1
m1 vperi net0373 net0279 vperi pch l=0.06u w=3u nf=2 m=1 $ checked
m28 vperi net0130 net0131 vperi pch w='0.6*1u' l=30n
m12 net0131 net0130 vperi vperi pch w='0.6*1u' l=30n
m25 vss net0131 net070 vss nch l=0.06u nfin=2 nf=2
m8 net0294 net0205 vperi vperi pch l=0.03u w=3u nf=2 m=1
m17 vperi net0130 net0131 vperi pch l=0.03u nfin=6 nf=2
m14 vss net0279 net0205 vss nch w='3*1u' l=60n
m7 vperi net0279 net0205 vperi pch l=0.03u nfin=15 nf=2
xi0 vperi net0388 net0373 vss net0279 net0205 net0299 net0372 net070 net0131 net0130 net064 blk_064_sub0
m21 net0130 net064 vperi vperi pch l=0.06u w=2u nf=2 m=1
m29 vperi net0130 net0131 vperi pch l=0.03u w=0.6u nf=2 m=1
.ends blk_064

.subckt blk_068 vssq net131 net20 vdd_core net154
m33 net326 net151 net49 vdd_core pch l=0.06u w=0.2u nf=2 m=1 $ checked
m1 net147 net300 vdd_core vdd_core pch l=0.04u w=1u nf=2 m=1
m13 net147 net300 vssq vssq nch w=1u l=0.06u
m39 net20 net213 vdd_core vdd_core pch l=0.03u nfin=6 nf=2
m20 net249 net147 vssq vssq nch l=0.03u w=2u nf=2 m=1
m22 vssq net266 net151 vssq nch w='1*1u' l=40n
m11 net376 net249 vdd_core vdd_core pch l=0.06u nfin=30 nf=2
m15 net20 net213 vssq vssq nch w=3u l=0.04u
m16 net266 net249 vssq vssq nch l=0.04u w=0.4u nf=2 m=1
m25 vdd_core net318 net195 vdd_core
+ pch l=0.03u w=0.2u nf=2 m=1
m9 net49 vssq vssq vssq nch w=0.2u l=0.03u
m24 net131 net376 vdd_core vdd_core pch l=0.03u nfin=6 nf=2
m26 vssq net376 net131 vssq nch w=1.5u l=0.03u
m27 vssq net154 net318 vssq nch l=0.03u nfin=6 nf=2
m37 net49 net151 net228 vdd_core pch l=0.06u w=0.2u nf=2 m=1
m30 vssq net49 net213 vssq nch l=0.04u nfin=2 nf=2
m12 vssq net151 net49 vssq nch l=0.03u nfin=10 nf=2
m34 net249 net147 vssq vssq nch l=0.03u nfin=20 nf=2
m7 net318 net154 vdd_core vdd_core pch w='0.2*1u' l=60n $ checked
m14 net326 net154 vdd_core vdd_core pch w=0.2u l=0.04u
m28 vssq net213 net20 vssq nch l=0.04u nfin=30 nf=2
m32 vdd_core net49 net213 vdd_core pch l=0.03u nfin=20 nf=2
m31 net49 net154 vssq vssq nch w='2*1u' l=30n
m18 net151 net266 vdd_core vdd_core pch l=0.03u w=1.5u nf=2 m=1
m3 vssq net318 net249 vssq nch w=0.2u l=0.03u
d36 vssq net318 ndio area=0.1p
m8 vssq net249 net376 vssq nch w=2u l=0.03u
m4 vdd_core net154 net228 vdd_core
+ pch l=0.04u w=0.2u nf=2 m=1
m29 net195 net147 net249 vdd_core pch w=0.6u l=0.03u
m19 net300 net49 vssq vssq nch w=0.4u l=0.06u
m23 vssq net147 net249 vssq nch l=0.03u w=2u nf=2 m=1
m38 net195 net318 vdd_core vdd_core pch l=0.03u nfin=2 nf=2
m35 net151 net266 vdd_core vdd_core pch w=1.5u l=0.03u
m6 net151 net266 vdd_core vdd_core pch l=0.03u nfin=15 nf=2
m2 net300 net49 vdd_core vdd_core pch l=0.04u w=1.5u nf=2 m=1
m5 net151 net266 vdd_core vdd_core pch w=1.5u l=0.03u
m21 vdd_core net249 net266 vdd_core pch w=0.4u l=0.03u
m10 vssq net49 net213 vssq nch l=0.04u w=0.2u nf=2 m=1
m17 vssq net147 net249 vssq nch l=0.03u w=2u nf=2 m=1
.ends blk_068

.SUBCKT BLK_072 VPERI VSS
M11 NET245 NET289 VSS VSS NCH L=0.04U NFIN=20 NF=2
M13 NET286 NET330 VSS VSS NCH W=1.5U L=0.03U
R4 NET102 NET40 0.02
R6 NET187 NET330 200K
M2 VPERI NET289 NET245 VPERI PCH W='1*1U' L=40N
M12 VPERI NET330 NET286 VPERI PCH L=0.03U NFIN=15 NF=2
M7 VPERI NET245 VSS VSS NCH L=0.03U W=3U NF=2 M=1
M8 VSS NET330 VSS VSS NCH L=0.06U NFIN=4 NF=2
M10 NET289 NET286 VSS VSS NCH W='0.2*1U' L=40N
M5 VSS NET330 NET286 VSS NCH L=0.03U W=1.5U NF=2 M=1
M1 VPERI NET286 NET289 VPERI PCH L=0.06U NFIN=10 NF=2
R9 NET40 NET187 200K
R3 VPERI NET102 200K
.ENDS BLK_072

.subckt blk_076 dvss net0115 net0390 net0370 dvdd
m1 dvss net0203 net065 dvss nch l=0.03u w=0.4u nf=2 m=1
m2 net0143 net0390 net0372 dvss nch w=0.4u l=0.03u
m10 net0115 net0390 net065 dvss nch w='0.6*1u' l=30n $ checked
m7 net0203 net0390 net0372 dvss nch l=0.03u w=0.4u nf=2 m=1
xi1 dvss net0203 net065 net0115 net0390 blk_076_sub1
m6 net065 net0203 net0384 dvdd pch l=0.06u nfin=2 nf=2
r3 net0260 net0370 0.02
m11 dvdd net065 net0203 dvdd pch l=0.03u nfin=6 nf=2
m14 net0115 net0390 net065 dvss nch w='0.6*1u' l=30n
m8 net0112 net0203 net0384 dvdd pch w=0.2u l=0.06u
xi0 net0115 net0390 net065 dvss net0203 blk_076_sub0
m15 net0143 net0390 net0370 dvss nch l=0.03u nfin=4 nf=2
m9 dvdd net0203 net0112 dvdd pch w=0.2u l=0.06u
.ends blk_076

.subckt blk_080 vdd_core n231 n320 vss n271 n015 n270
m24 n251 n280 n332 vss nch w='2*1u' l=30n
m9 n280 n231 vdd_core vdd_core pch l=0.03u w=2u nf=2 m=1
m11 n015 n320 vdd_core vdd_core pch l=0.03u nfin=15 nf=2
m15 n280 n251 n129 vdd_core pch w=1.5u l=0.06u
m7 vdd_core n231 n251 vdd_core pch w='1.5*1u' l=60n
m23 n265 n251 n320 vss nch l=0.06u nfin=10 nf=2
m25 n328 n280 n015 vss nch w='0.4*1u' l=40n
m28 n320 n251 n265 vss nch w=1u l=0.06u
m27 n320 n251 vdd_core vdd_core pch l=0.06u nfin=20 nf=2
m3 n276 n270 n082 vss nch l=0.04u nfin=6 nf=2
m5 n355 n231 n276 vss nch l=0.04u nfin=4 nf=2
m1 n332 n280 n251 vss nch l=0.03u nfin=20 nf=2 $ checked
m12 n328 n280 n015 vss nch w='0.4*1u' l=40n
m13 vdd_core n280 n015 vdd_core pch l=0.06u w=0.4u nf=2 m=1
m20 n251 n280 n332 vss nch l=0.03u nfin=20 nf=2
m18 vss n015 n265 vss nch w='0.4*1u' l=30n
m8 n082 n231 vdd_core vdd_core pch w=0.4u l=0.06u
m29 n276 n271 n332 vss nch l=0.04u w=0.2u nf=2 m=1
m2 n320 n251 n265 vss nch l=0.06u nfin=10 nf=2
m30 n314 n231 vss vss nch w='0.4*1u' l=40n
m19 n082 n251 n280 vss nch w='1*1u' l=30n
m17 n332 n231 vdd_core vdd_core pch w=1u l=0.03u
m14 n278 n251 vdd_core vdd_core pch w=1.5u l=0.06u
m22 vdd_core n231 n251 vdd_core pch w=1.5u l=0.06u
m4 n251 n280 vdd_core vdd_core pch w=0.2u l=0.06u
m21 n355 n231 n314 vss nch w='0.4*1u' l=40n
m16 n328 n320 vss vss nch w='1.5*1u' l=30n
m6 vdd_core n015 n320 vdd_core pch w='2*1u' l=30n
m10 n265 n251 n320 vss nch w='1*1u' l=60n
m31 n332 n280 n251 vss nch w='2*1u' l=30n
m26 n278 n251 n129 vdd_core pch l=0.06u nfin=15 nf=2
.ends blk_080

.subckt blk_084 x360_i x335_i x143_i x268_i x245_i gnd vperi
m2 x239_i x143_i x335_i vperi pch w=0.6u l=0.06u
m3 x239_i x245_i vperi vperi pch l=0.04u nfin=2 nf=2
xi0 x296_i gnd x268_i x239_i x360_i vperi blk_084_sub0
m16 vperi x360_i x239_i vperi pch w=0.4u l=0.03u $ checked
m4 x239_i x360_i vperi vperi pch w='0.4*1u' l=30n $ checked
m17 x239_i x245_i vperi vperi pch l=0.04u w=0.2u nf=2 m=1
m1 x250_i x245_i x335_i gnd nch w='1.5*1u' l=60n
m8 x376_i x245_i x335_i gnd nch l=0.06u nfin=15 nf=2
m6 x335_i vperi vperi vperi pch l=0.03u nfin=2 nf=2
m10 x376_i x360_i gnd gnd nch l=0.06u w=0.6u nf=2 m=1
m7 gnd x360_i x376_i gnd nch l=0.06u nfin=6 nf=2
m19 x239_i x143_i x335_i vperi pch l=0.06u nfin=6 nf=2
m9 gnd x143_i x96_i gnd nch w='1.5*1u' l=60n
m11 x239_i x360_i vperi vperi pch l=0.03u w=0.4u nf=2 m=1
m12 x96_i x268_i x335_i gnd nch w=3u l=0.06u
m14 gnd x360_i x250_i gnd nch l=0.06u w=0.6u nf=2 m=1
m13 x335_i x268_i x239_i vperi pch l=0.03u nfin=4 nf=2
m15 x376_i x360_i gnd gnd nch l=0.06u nfin=6 nf=2
.ends blk_084

.subckt blk_088 dvss net17 net187 vperi
m3 net17 net187 dvss dvss nch w='0.4*1u' l=30n
m8 dvss net187 net17 dvss nch w=0.4u l=0.03u
r7 net179 net187 5k
m6 dvss net187 net17 dvss nch l=0.03u w=0.4u nf=2 m=1
r2 net175 net179 5k $ checked
r4 net17 net175 5k
m1 net17 net187 vperi vperi pch w=3u l=0.03u
m9 net17 net187 dvss dvss nch w=0.4u l=0.03u
m5 net174 dvss net187 dvss nch w=0.2u l=0.03u
.ends blk_088

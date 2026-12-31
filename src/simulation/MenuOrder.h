#ifndef MENUORDER_H
#define MENUORDER_H

// The order of the elements inside their menus: most used first, relatives next to each other. The names are those
// of the identifiers (DEFAULT_PT_...). Which menu an element is in is set by its MenuSection, not here. Elements
// that aren't listed, such as those of Lua scripts, come after the listed ones, in the order of their ids.
constexpr const char *MENU_ORDER =
	// Electronics: conductors, semiconductors, switches, power, rays, radio and light
	"METL SPRK PSCN NSCN SICN INSL INWR INST CWIR NICH NTCT PTCT FNTC FPTC SWCH "
	"BTRY LITH2 TURB TRBN PANI PANB YBCO ETRD TESC EMP ASPK ARAY CRAY DRAY ERAY QLOG WIFI WIRE FIBR NOTE "
	// Powered: clones and portals, pumps, heat and time, light, the rest
	"PCLN PBCN PCON PVOD STOR PPIP PPTI PPTO PUMP GPMP HSWC COND PWHT AMBE DLAY BUTN "
	"LCRY LED DIGS PFLT PINV FFGN EXFN SHRD TIME TIMC "
	// Sensors
	"TSNS PSNS DTEC LDTC CSNS LSNS TMPS VSNS GSNS PDTC INVIS SCNT "
	// Force
	"PIPE PSTN FRME ACEL DCEL RPEL FRAY MGNT WHEL BULT PROJ MISL DMG ECLR "
	// Explosives: fire, fuses, powders and charges, chemicals, bombs, fireworks, lightning
	"FIRE HFLM DFLM BFLM FUSE FSEP IGNT GUNP BANG PLEX C5 C6 CEXP NITR NAPM THRM ALMP LID EXPL "
	"AZID NTI3 PRIM CGN FOOF BOMB DEST CBMB GBMB FIRW FWRK LIGH THDR BALI "
	// Gases: air and steam, fuels, halogens and fumes, noble and light gases, atmosphere, cold, plasma
	"O2 H2 N2 CO2 WTRV SMKE CLUD FOG GAS ACTY AMNA CO CHLR FLRN HCLG CAUS SO2 H2S NICB NO NO2 "
	"OZON OHR CLOX SULA SMOG NBLE NEON HELI HE3 XENN D2 BOYL RFRG FREZ DFOM PLSM QGPP "
	// Liquids: waters, fuels, lava and wax, soaps, glues and gels, cold liquids, reactor coolants, odd ones
	"WATR DSTW SLTW CBNW HOLY OIL FUEL DESL ETHN LAVA MWAX MERC SOAP SHPO GLUE GEL PGEL PSTE PULP RUBR CLRC "
	"RSST GLOW CLNT LNTG LO2 LHYD LHEL FLIB LBE SFLD BIZR 009 "
	// Powders: ground, building, carbon, salts and the like, silicon, light dusts
	"SAND STNE CLST DUST SNOW SALT SAWD CNCT RCRT CMNT BCOL BACL CRBN SUFR PHOS BAKS BORN SLCN PQRT BGLA BREC "
	"GRAV ANAR FRZZ RAZR "
	// Solids: building, glass and stone, burnable, ice, insulators, structures, odd ones
	"WOOD BRCK ROCK RCK GLAS CRMC QRTZ RDMD CBNT COAL ACOL GRPH PAPR WAX SPNG GOO BJEL ICEI RIME DRIC NICE "
	"AERO HEAC DMRN FILT STRC TRUS MMSH SHLD1 RSSS "
	// Radioactive: particles, fuels in order of use, sources, fusion, antimatter, exotic
	"NEUT PHOT ELEC PROT POSI NTRI UVRD ALPH MUON URAN PLUT THOR UO2 UF6 U233 NEPT AMER CALF RADM RADN POLO PRMT "
	"TCHN FPRD CORM ISOZ ISZS DEUT TRIT AMTR APRT ANH2 EXOT ION CRNM VIBR BVBR "
	// Special
	"NONE CLNE BCLN CONV VOID PRTI PRTO DMND INDI WALL FILL MVSD BALL TRON WARP ELEX BOSE MTHY ICE7 RDO2 "
	// Life and Nature: plants, food, biochemistry, body, microbes, animals
	"PLNT SEED VINE ALGE SOIL MUD POTO SUGR SWTR HONY MILK STCH LIPD CARM AMNO PRTN GELT ENZM DNA CHPL ALGN "
	"BLOD FLSH STMH HAIR UDDR YEST MOLD BCTR VIRS VACC ANT BEE SPDR WEB FISH BIRD HRSE "
	// Space and Gravity
	"SUN STAR NBHL NWHL BHOL WHOL SING BOWR GRVT THOL "
	// Characters and Vehicles
	"STKM STKM2 FIGH PET JCB1 CYTK TANK GNSH MONY "
	// Circuits
	"VOLT GRND RSTR TRST CAPR INDC JUNC RSPK TMRM "
	// Metals: everyday, alloys, precious, reactor, alkali, liquid
	"IRON BMTL BRMT COPR ZINC TIN LEAD ALUM TTAN TUNG NIKL CHRM MNGN BSMH BRNZ BRAS GOLD SILV PTNM PALD IRDM "
	"MGSM BERY ZIRC CADM GADO LITH SODM KALI RBDM LRBD CESM LCSM CLCM NAKA GALM "
	// Chemistry: oxides and catalysts, salts, oxidisers, indicators, cyanides, iodine, growths
	"RUST CUOX ZNOX MGOX PBOX MNO2 CHOX RUTL CEOX VNOX SLFD CARB CMPD CUSO CUSA CBCL PBIO AGNO AGCL "
	"KMNO NITE KCLO PCLR DCHR FCYN PRBL THIO HGSC SNKE IODN IODV GRDN "
	// Acids and Solutions: acids and bases, halogens, metal solutions, indicators and clocks
	"ACID BASE HNO3 VITR HFAC AQRG VNGR H2O2 BRMN BRMV CLF3 HRDW WGLS FECL CUAM CAUR VAN5 VAN4 VAN3 VAN2 "
	"ANTH MBLU BZRX "
	// Organic Chemistry and Plastics: solvents, building blocks, plastics, polymers in use, acids, dyes
	"MEOH ACTN BENZ TERP GLYC ETYL FRML PHNL STYR ANLN ISOC UREA CFC POLY PTFE PSTY PMMA NYLN PURF BAKE VULC "
	"CYAC PVAL SAPM SILX CTRC OXAL VITC TANN INDG AZOD LUMI C60 "
	// Rocks and Minerals: rock, limestone family, evaporites, gems, ores, iron minerals, odd ones
	"BSLT OLIV SERP CALC QLIM SLIM GYPS PLAS NATR BORX ZEOL FLUO APAT OPAL CRND HACK TRNT PYRT CHPY GALN CNBR REAL "
	"MOLY MLCH MGTT LIMN JARO SIDR VIVI CLTR ";

#endif

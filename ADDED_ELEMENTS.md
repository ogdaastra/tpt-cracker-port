# Elements added to this web version

On top of Cracker1000's Mod v55.1. Every one of them is GPL-3.0 code from the mod named, adapted to this
code base (see `PORT_LOG.md`, section 13, for what was changed and why). Generated from the element sources.

The longest menus were split into five new ones, in a second column of menu buttons right of the classic
side bar: **Life and Nature** (creatures, plants, food, body parts), **Space and Gravity** (stars, black and
white holes), **Characters and Vehicles** (stickmen, fighters, tanks, gunship),
**Circuits** (TPT Ultimata's voltage-simulation parts) and **Metals**. The classic menus keep their numbers,
which Lua scripts use. On the web page, the **Elements** button opens a searchable list of every menu; the
in-game search button finds any element by name too.

## Removed elements

These were taken out because they did nothing, were never finished, or did the same job as another element. Old
saves still load: each one turns into the element on the right. Their ids stay reserved (see
`src/simulation/RemovedElements.cpp`).

| Removed | Why | In old saves |
|---|---|---|
| CLTH, FERO, FUSN, HELM, RH2, TLNE, TRFR | Empty placeholders: no behaviour, no properties, no description | FILL in the same colour |
| COTR, HULL, NAVI, RADR, THRS | Unfinished spaceship: NAVI and RADR were empty, ships had no collisions | FILL in the same colour |
| LOGC | A logic gate with no logic in it | FILL in the same colour |
| DEBG | A developer's debugging aid, with a mode that divides by zero on purpose | FILL in the same colour |
| IOSL | Empty; nothing made it, and circuits treated it as salt water | SLTW |
| NTRG | Second nitrogen. N2 is the one that makes AMNA and AQRG | N2 |
| NPLM | Second napalm | NAPM |
| PHSP | Second phosphorus. PHOS now does its jobs (made from SUFR by neutrons, dopes SLCN2) | PHOS |
| ALMN | Second aluminium. ALUM now does its jobs (dopes SLCN2, circuits); ALMP makes thermite with hot BRMT | ALUM, broken ALMN becomes ALMP |
| CMTP | Only turned into CMNT when wet, which then needed water again | CMNT |
| TPRS | Set its neighbours to its temperature, as THMO does | THMO |

## Heat pipes (The Powder Toy 100)

PIPE and PPIP that form with HEAC touching them become heat pipes: they conduct heat, and what they carry
mixes with their temperature. Draw PIPE, wait for the brick border, swap one border brick for HEAC, then open
an end as usual. Ordinary pipes still insulate. Details in `PORT_LOG.md`, section 15.

## TPT Ultimata (113 elements)

Source: https://github.com/Bowserinator/TPT-Ultimata-Mod

| Element | Menu | Description |
|---|---|---|
| 009 | Liquids | SCP-009. Water with reversed enthalpy changes. |
| 009G | hidden (made by other elements) | Gaseous SCP-009. |
| 009S | hidden (made by other elements) | Solid SCP-009. Forms crystals. |
| ACOL | Solids | Anti-Coal, Burns very slowly with CFLM. |
| AERO | Solids | Aerogel. Does not conduct heat. |
| ALGE | Life and Nature | Algae. Grows on the surface of water. |
| AMNA | Gases | Ammonia. Created from nitrogen and hydrogen, decomposes in an endothermic reaction. |
| ANH2 | Radioactive | Anti-Hydrogen. Annihilates ordinary matter, undergoes fusion at high temperature and pressure. |
| ANT | Life and Nature | Ants, digs tunnels in soil and eats SUGR. Flammable. |
| APRT | Radioactive | Anti-Protons. Annihilates on contact with regular matter, sparks conductors. |
| AQRG | Liquids | Aqua regia. Can dissolve certain metals. |
| ASPK | Electronics | Anti-static powder. Prevents most conductors from conducting spark, blocks lightning. Sticky. |
| BACL | Powders | Broken Anti Coal. |
| BAKS | Powders | Baking Soda. |
| BALI | Radioactive | Ball Lightning. Actually a macroelectron, releases energy onto its ctype. |
| BCTR | Life and Nature | Bacteria. Feed it sugar to grow, can evolve genes. |
| BIRD | Life and Nature | Birds, flies in flocks, eats ants, fish, and seeds. Flammable. |
| BJEL | Sensors | Ballistic Jelly. Color changes from pressure. |
| BLOD | Life and Nature | Blood. Stains particles, clots when still. |
| BOWR | Space and Gravity | Bowserinator, highly destructive singularity |
| BRAS | Metals | Brass. Kills bacteria, made from mixing copper and zinc. Accelerates air. |
| BRKN | hidden (made by other elements) | A generic broken solid. |
| BRNZ | Metals | Bronze. Kills bacteria, made from mixing copper and tin. Decelerates air. |
| BSMH | Metals | Bismuth. Forms square crystals when melted then cooled. |
| BULT | Force | Bullet. Fires when sparked in opposite direction of spark. |
| C-6 | Explosives | Experimental explosive, more powerful than C4. |
| CBMB | Force | Chrono bomb. Sticks to the first object it touches then produces a strong time dilation field. |
| CESM | Explosives | Cesium. Reactive alkali metal. Very low melting point. |
| CLCM | Powders | Calcium. Ignites when finely divided, makes hydrogen with water. |
| CPTR | Circuits | Polarized electrolytic capacitor. Stores and releases charge. tmp3 = capacitance. |
| CRBN | Powders | Carbon dust. Turns into RDMD under heat and pressure, superconducts when cold. |
| CRNM | Radioactive | Carolinium. Used to create long burning dark fire bombs. Explodes in layers. |
| CYTK | Characters and Vehicles | Tesla Cybertruck. STKM can ride, comes with several upgrades. |
| DFLM | Explosives | Dark fire. Slow burning but difficult to extinguish flames. Consumes all. |
| ERAY | Electronics | Property setter ray. Copies all its properties onto the first particle it hits. |
| ETHN | Liquids | Ethanol. Flammable liquid, boils into GAS at 78C and only freezes at -114C. |
| EXFN | Powered Materials | Excursion Funnel. Creates a stasis beam (direction depends on tmp). Toggle reverse with GOLD / TTAN |
| FFGN | Powered Materials | Force field generator. HEAT / COOL = size, tmp = shape, tmp2 = type. Use sparingly. |
| FFLD | hidden (made by other elements) | Force field. Hidden element. |
| FIBR | Electronics | Fiber optic cable. Moves photons, set tmp for transfer speed. |
| FILL | Special | Filler. Does not interact with most elements, can be used for backgrounds. |
| FISH | Life and Nature | Freshwater fish, swims in water and eats ANT and SEED. |
| FLRN | Gases | Flourine. Reacts violently with almost anything. |
| FLSH | Life and Nature | Flesh. Absorbs food and oxygen from BLOD and STMH, can be cooked. |
| FOAM | hidden (made by other elements) | Foam. Foamy. |
| FREZ | Gases | Frezon. (OP Feron) Super cold gas, does not gain heat energy |
| GLUE | Liquids | Glue. Use it to stick powders together into solids. Highly flammable. |
| GNSH | Characters and Vehicles | UEF T3 Heavy Gunship. Now rideable! UP = Shoot, DOWN = Fly, L + R + D = exit |
| GRND | Circuits | Electrical ground. Absorbs current, setting local voltage to 0. |
| H2O2 | Liquids | Hydrogen Peroxide. Powerful oxidizer, slowly decays into water and hydrogen. |
| HAIR | Life and Nature | Hair. Sticks to STKM heads, gets dirty. Wash with SHPO. |
| HOLY | Liquids | Holy Water. Cleanses sin. |
| HONY | Life and Nature | Honey. Sweet liquid produced by BEEs. |
| HRSE | Life and Nature | Horse. Can be processed into GLUE, STKM can ride it, press down to dismount. |
| INDC | Circuits | Inductor. Resists sudden changes in current. tmp3 = inductance. |
| INDI | Special | Indestructible insulator. Does not block sparks. |
| ION | Radioactive | Supercooled ion, can be used for quantum computing. Decoheres with heat and interactions. |
| IRDM | Metals | Iridium. Produces fire when sparked. |
| JCB1 | Characters and Vehicles | Jacob1. Attacks FIGH. |
| JUNC | Circuits | Crossover junction. Allows wires to cross without interference. |
| LASR | hidden (made by other elements) | Laser. Hidden element. |
| LCSM | Explosives | Liquid cesium. Like rubidium but sexier. |
| LEAD | Metals | Soft metal with a low melting point. Blocks pressure, absorbs energy particles. |
| LQUD | hidden (made by other elements) | Generic liquid state. |
| MILK | Life and Nature | Milk. Heals STKM, goes bad over time. |
| MMSH | Circuits | Metallic mesh. Allows energy particles, blocks insects, birds and fish. |
| MONY | Characters and Vehicles | Money. Attracts STKM, converts GOLD, COAL, BCOL and OIL into more MONY |
| MSSL | hidden (made by other elements) | Guided missile. Hidden element. |
| MUD | Life and Nature | Mud. Sticky liquid, can be baked into BRCK. |
| MVSD | Special | Moving Solid. Mimics its ctype. |
| N2 | Gases | Nitrogen gas. Non-flammable. Puts out fires. |
| NEON | Gases | Neon Gas. Diffuses and conductive. Invisible until sparked, glows with dcolour. |
| NICH | Electronics | Nichrome wire. Conducts SPRK 1 px at a time. |
| NOTE | Electronics | Plays a note when sparked, life = length, tmp corresponds to piano key, tmp2 = instrument (0 to 4). (Earrape warning) |
| NTRI | Radioactive | Neutrinos. Goes through everything, interacts with neutrons and electrons. |
| PAPR | Solids | Paper. Can be stained, dissolves in water, burns quickly. |
| PDTC | Sensors | Photon Detector, outputs to WIFI channels depending on wavelength, floodfills nearby FILT |
| PFLT | Powered Materials | Powered filter. Toggle with PSCN / NSCN, use COPR / ZINC to change tmp. |
| POSI | Radioactive | Positrons. Annihilates on contact with electrons, removes spark. |
| POTO | Life and Nature | Potatoes. |
| PULP | Liquids | Paper pulp. Slowly turns into paper. |
| QLOG | Electronics | Quantum Logic Gate. Fires a beam that alters ION like ARAY. Ctype determines logic gate type. |
| RCRT | Powders | Reinforced concrete. Remains in place near supporting solids. |
| RDMD | Solids | Realistic Diamond. Tough but destroyable. Slightly flammable. |
| RGEL | Liquids | Repulsion Gel. Stains solids, washes with water. Very bouncy. |
| ROCK2 | Solids | Bowser's Rock. Tougher than brick, erodes slowly from moving water. Can be melted and refined into metals. |
| RSPK | Circuits | Instant spark with voltage. |
| RSTR | Circuits | Resistor. Set resistivity / px as tmp3. |
| SFLD | Liquids | Superfluid neon. Likes to flow along surfaces. |
| SHPO | Liquids | Shampoo. Creates foam, washes off deco color, and cures virus. Resets all properties, dissolves powders. |
| SHRD | Powered Materials | Shredder. Breaks solids and certain powders when they enter. |
| SLCN2 | Electronics | Silicon. Temporarily turns on powered elements when sparked, cannot conduct spark on diagonals. |
| SOIL | Life and Nature | Soil. Turns into mud when wet, great for growing seeds. |
| SPDR | Life and Nature | Spider. Spins webs and eats captured creatures. |
| STAR | Space and Gravity | Star, undergoes stellar evolution and provides light for planets. |
| STMH | Life and Nature | Stomach wall. Digests food and sends nutrients to flesh. |
| SUFR | Powders | Sulfur. Burns quickly into a blue flame. |
| SUGR | Life and Nature | Sugar. Great food for bacteria. |
| SWTR | Life and Nature | Sugar water. |
| TANK | Characters and Vehicles | Soviet Tank. STKM can ride, comes with several upgrades. Hold down to shoot. |
| THOR | Radioactive | Thorium. Creates heat with neutrons, still radioactive when molten. |
| TIME | Powered Materials | Time Dilation Field Generator. HEAT = Faster, COOL = Slower |
| TIN | Metals | Tin. Poorer heat conductor than most metals, has a low melting point. |
| TMRM | Circuits | Thermium. Conductor, only melts under exposure to lightning. |
| TRBN | Sensors | Turbine. Makes SPRK when in moving air or particles. tmp3 = air velocity, tmp4 = particle velocity. |
| TRST | Circuits | Thermoresistor, resistance is tmp3 + tmp4 * temp. |
| TRUS | Solids | Metal truss. Allows particles through, great for supporting stress. Melts slowly. |
| UDDR | Life and Nature | Udder. Makes milk when squeezed (pressure). Requires nutrients to make more milk. |
| VACC | Liquids | Vaccine. Makes STKM resistant to most poisons. |
| VNGR | Liquids | Vinegar. |
| VOLT | Circuits | Voltage source. Use PSCN/COPR and NSCN/ZINC for terminals. Set output voltage with tmp3. |
| WEB | Life and Nature | Spider web. Sticky, captures light powders and prey. |
| ZINC | Circuits | Zinc. Slightly brittle metal, has a low melting point. Can be used as an anode in a battery. |

## Cracker1000's Mod (newer branch) (6 elements)

Source: https://github.com/cracker1000/The-Powder-Toy/tree/Bledge-2024

| Element | Menu | Description |
|---|---|---|
| ALMP | Explosives | Aluminium powder. Flammable, burns with brilliant sparks. |
| ALUM | Metals | Aluminium. Breakable metal that contains pressure. |
| DFOM | Gases | Defence foam. absorbs shock of an explosion and then returns to set shape. Read wiki. |
| DIGS | Powered Materials | Digital sign. Powered element, use with PSCN, NSCN and INST. tmp changes modes. (Read wiki for more info.) |
| RSSS | Solids | Solidified resist. Blocks pressure and insulates electricity. Liquefies on contact with neutrons. |
| RSST | Liquids | Resist. Solidifies on contact with photons, is destroyed by electrons and spark. |

## Jacob1's Mod (4 elements)

Source: https://github.com/jacob1/The-Powder-Toy

| Element | Menu | Description |
|---|---|---|
| BUTN | Powered Materials | Button. Can be sparked just by clicking on it, but only when turned on. (Jacob1's Mod) |
| EXPL | Explosives | Explosion, causes everything it touches to explode. (Jacob1's Mod) |
| PWHT | Powered Materials | Powered Heater. Flood fill heats particles above it to its temp. Use only one. (Jacob1's Mod) |
| RAZR | Powders | Heavy silver particles, displaces everything. (Jacob1's Mod) |

## Other additions from TPT Ultimata

- **Walls:** I-WALL (particles inside can't be destroyed), FARADAY WALL (WIFI, ETRD, EMP and portals don't connect across it), ONE WAY WALL (use the line tool to set the direction).
- **Game of Life rules:** LWDH, SERV, VT45, FMZE, LFOD, ANTI, INVL, HTRE, IBAL, RULH, CRCF, GEMS, PLIF, DOTS.
- **Tools:** DECO (sets deco colour to the element colour), NORM (normalises temperature and pressure), EROD (erodes edges), SLOW and FAST (time dilation).
- **Engine features the elements use:** circuit solver (VOLT, RSTR, CPTR, INDC, ...), vehicles (CYTK, TANK, GNSH, HRSE), moving solids (MVSD), quantum states (ION, QLOG), stress (TRUS), time dilation (TIME, CBMB), stasis fields (EXFN), NOTE sound and `tpt.play_sound()`.
- **Renamed because the name was taken:** Ultimata's ROCK is ROCK2 and its SLCN is SLCN2. Ultimata elements whose names Cracker already used (BEE, CLUD, CMNT, COPR, CSNS, MGNT, PINV, RADN, SEED) keep Cracker's version.

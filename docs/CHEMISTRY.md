# Chemistry packs: reactions and elements as data

Reactions and simple elements are lines of text in `src/simulation/chem/packs/`. The build turns them into tables;
no C++ is needed. Each pack has two files of its own, so packs never conflict:

| Pack | Files | Element ids |
|---|---|---|
| core (shared groups, examples) | `core.toml`, `core.rxn` | 386-399 |
| inorganic, metals, electrochemistry | `inorganic.toml`, `inorganic.rxn` | 400-499 |
| organic, polymers, biochemistry | `organic.toml`, `organic.rxn` | 500-599 |
| nuclear, plasma, cryogenic, high pressure | `nuclear.toml`, `nuclear.rxn` | 600-699 |
| minerals, atmosphere, light, catalysis | `minerals.toml`, `minerals.rxn` | 700-799 |

800-1023 stay free, for Lua scripts (they take ids from the top) and for later. An id is stored in saves: once an
element has been released, never give its id to another one.

Check your pack at any time, in under a second and without building:

    python3 src/simulation/chem/chemgen.py check

It gives the file and line of every mistake (unknown elements, repeated reactions, ids outside the range).

## Reactions (`.rxn`)

    A + B => C + D ; conditions and effects | What it is, in a sentence, with the real equation

    LAVA(GLAS) + @carbon => LAVA(SLCN) + CO2 ; T=1700C.. rate=2% heat=-100 | Carbon strips the oxygen from molten silica: SiO2 + C -> Si + CO2
    SLTW => BASE + H2 + CHLR ; cat=GRPH spark rate=20% | Chlor-alkali cell with graphite electrodes: 2 NaCl + 2 H2O -> 2 NaOH + H2 + Cl2

One reaction per line; `#` starts a comment. The note after ` | ` is required: players will read it.

**Reactants**: one to three, separated by ` + ` (with spaces). One reactant alone is a decay or decomposition. Two or
three have to touch. A name is the element's file name in `src/simulation/elements/` (`PT_` name), or the name of
any pack's element, your own or another's.

- `LAVA(IRON)` is molten iron, `ICEI(DSTW)` frozen distilled water, `LQUD(AMNA)` liquid ammonia: `NAME(CTYPE)`
  compares the ctype. Without brackets any ctype matches.
- A conductor that is being sparked still counts as itself. Never write `SPRK`; use `spark`.
- `@group` stands for each of its members. Define one with `group @name = ELEM ELEM @othergroup`. Groups are shared
  by all packs (`core.rxn` has `@water`, `@purewater`, `@alkali`, `@carbon`, `@flame`, `@pgm`).

**Products**, in the same order: the first product takes the first reactant's place, the second the second's, and so
on. Reactants left without a product disappear; `none` makes one disappear on purpose.

- **To leave a reactant as it is, repeat it**: `A + B => A + C` changes only B.
- Products beyond the number of reactants (at most 3 more) appear in free neighbouring pixels, if there are any:
  this is how gas bubbles off. They can have a count: `NEUT*3` (2 to 8).
- `SALT%25` is made one time in four, and nothing the other times.
- `@group` in the products is the same member as in the reactants. Another group with as many members pairs up
  with it, first to first: with `group @hydroxide = LIOH NAOH RBOH CSOH`, `@alkali + @water => @hydroxide + H2`.
- `PHOT(blue)` is blue light (`uv violet blue green yellow red any`).

**Conditions** (all optional, all must hold):

| | |
|---|---|
| `T=600C..` `T=..0C` `T=20C..80C` | temperature (the average of the first two reactants), in `C` or `K`, decimals allowed |
| `P=5..` `P=..-2` `P=1..10` | air pressure in the game's units (-256 to 256) |
| `rate=5%` | chance per frame for each touching pair (or for each particle, with one reactant). Default 5%. Above 25% is the same as 25%. Small decimals are fine: `rate=0.01%` |
| `cat=PTNM` `cat=PTNM\|@pgm` | one of these touches the first or second reactant, and is not used up: catalyst, solvent, electrode. Can be given twice, for a catalyst and a solvent |
| `spark` | a reactant, or something touching one, is being sparked. An `MGNT` (EMGT) that is switched on counts, all of it |
| `light=uv\|blue` | light of one of these colours hits it, and is absorbed. `light=any` for any light. The UV rays of SUN (`UVRD`) count as `uv` |
| `hit=NEUT` | an energy particle (`NEUT PROT ELEC PHOT`..., or a `ray` of a pack) is in the same pixel or touches it, and is absorbed. Energy particles are never written as reactants |
| `v=2..` | speed of that energy particle, in pixels per frame |
| `keep` | that energy particle is not absorbed |

**Effects**:

| | |
|---|---|
| `heat=+200` | added to the temperature of everything that takes part, in degrees |
| `temp=5000K` | sets it instead |
| `press=+1` | added to the air pressure there |
| `flame=#FF2040` | a flame of this colour appears next to it |
| `tint=#8040FF` | colours the new and changed particles, or if nothing changes, the ones that stay |
| `tint1=#E0203A` `tint2=` `tint3=` | colours only the first, second or third product, also one that stays. A row that only tints stops when the colour is there |
| `zap` | sparks the conductors touching it |

`optional` lets a row name an element that doesn't exist yet, for example one that another pack hasn't added: the row is left
out until it does. Without `optional` an unknown name stops the build.

Several rows can have the same reactants, told apart by conditions or by chance.

### How table reactions meet the old behaviour

Table reactions run before an element's own hand-written behaviour. In addition, ACID, CAUS, BASE and FIRE leave a
neighbour alone if the table has a reaction for that pair, so ACID no longer deletes a metal before it can
react. The table then decides everything for that pair, also when its conditions don't hold (a metal that only
dissolves above 60C doesn't dissolve when cold).

Read the hand-written `update` of an old element before writing its reactions, and don't repeat what it does.

## Elements (`.toml`)

    [HNO3]                      # 1 to 5 capitals and digits
    id = 400
    state = "liquid"            # powder, liquid, gas, solid, metal (a solid that conducts), ray (energy particle)
    color = "#E6E2A8"
    desc = "Nitric acid. Dissolves copper and silver, but not gold."
    freeze = "-42C"             # into ICEI(HNO3), which melts back
    boil = ["83C", "NO2"]       # into this element
    weight = 32                 # everything below is optional too

| Key | |
|---|---|
| `name` | shown name, if different (5 characters at most) |
| `menu` | `chemistry` (default) `electronics` `explosives` `gases` `liquids` `powders` `solids` `radioactive` `special` `life` `space` `metals` `solutions` (acids, liquid reagents) `organic` (organic chemistry, plastics; `life` is for biology) `minerals` `sensors` `hidden`. A menu holds 40 elements at most |
| `melt` | powder, solid, metal: `"1085C"` melts into LAVA(itself) and sets again on cooling; `["1085C", "ELEM"]` into something else |
| `sublime` | powder, solid, metal: `["-78C", "GAS"]` |
| `freeze` | liquid: `"-42C"` into ICEI(itself), or `["-42C", "ELEM"]` |
| `boil` | liquid: `["83C", "GAS"]` |
| `condense` | gas: `["100C", "LIQUID"]`, or `"-33C"` into LQUD(itself), which boils back; with that, `freeze = "-78C"` too |
| `crush`, `burst` | above, below a pressure: `[10, "ELEM"]` |
| `temp` | temperature when drawn |
| `life`, `speed` | a ray's lifetime in frames (480) and speed (3) |
| `flammable` `explosive` `hardness` `meltable` `weight` `gravity` `diffusion` `falldown` `heat_conduct` `heat_capacity` `advection` `airdrag` `airloss` `loss` `collision` `hotair` | the game's own numbers; each state has sensible defaults |
| `conducts` `glows_hot` `radioactive` `deadly` `water` `edible` `neutron_pass` `neutron_absorb` `neutron_penetrate` | `true` to set |

`hardness` is how easily ACID eats it (0 = never). Leave `flammable` at 0 if the table has the burning reaction.

## Testing

    python3 src/simulation/chem/chemgen.py check --strict    # nothing left waiting for an element, nothing repeated
    tests/chemistry/run.sh <native build dir>                # tries every reaction in the running game
    ONLY=nuclear tests/chemistry/run.sh <native build dir>   # one pack, or formulas containing some text

`run.sh` puts each reaction's reactants in a box of its own, at a fitting temperature and pressure, and lists the
rows whose products never appear, usually because a reactant melts, boils or burns first at that temperature. It
fails if there is one that `tests/chemistry/unseen.txt` doesn't list; fix the reaction, or list it there with the
reason if the test just can't see it. GitHub runs both on every push. A native build:

    apt-get install -y libsdl2-dev libluajit-5.1-dev libfftw3-dev libjsoncpp-dev libcurl4-openssl-dev libbz2-dev libpng-dev
    meson setup build-native -Dbuildtype=release -Dhttp=false -Dignore_updates=true && ninja -C build-native

In Lua, `sim.reactions()` gives every reaction as a table.

## The reactions book

The page's **Reactions…** button (`web/book.js`) shows every reaction. `wasm/assemble-dist.sh` writes its data from the
packs (`chemgen.py book`), so new reactions appear by themselves: the note up to the first `: ` is the title, the rest the
text. The best ones are listed by title in `packs/highlights.txt`; `check --strict` fails if a line there matches nothing.

## How it runs

`chemgen.py` writes `ReactionTables.h` during the build. `src/simulation/chem/Reactions.cpp` indexes it once at
startup and has the one hook in the particle loop (`Reactions::Step`, before the element's own update). Of each
pair only one element looks for the other, and a particle looks every 4th frame with 4 times the chance; elements
without reactions, or with none of their partners anywhere in the world, cost one byte read per frame. A reaction reads and changes nothing farther than 2 pixels away and
uses no shared state, so turbo mode runs it on every core; an element whose reactions make something with side
effects elsewhere is updated on one thread (`Reactions::ProductsOk`).

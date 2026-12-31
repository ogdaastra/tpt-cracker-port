#!/usr/bin/env python3
"""Reads the chemistry packs (packs/*.toml elements, packs/*.rxn reactions) and writes the C++ tables.

    python3 src/simulation/chem/chemgen.py check            check every pack, print a summary
    python3 src/simulation/chem/chemgen.py check --strict   before a release: also lists, and fails on, rows
                                                             that wait for an element or repeat another pack
    python3 src/simulation/chem/chemgen.py generate OUT.h   what the build runs
    python3 src/simulation/chem/chemgen.py book OUT.js      the reactions book's data (web/book.js), for the page

The format is described in docs/CHEMISTRY.md. Needs nothing but Python.
"""
import difflib
import json
import re
import sys
from itertools import product as cartesian
from pathlib import Path

try:
    import tomllib
except ImportError:  # Python 3.10 and older: pip brings its own copy
    from pip._vendor import tomli as tomllib

HERE = Path(__file__).resolve().parent
PACKS = {  # name: ids its elements may use
    'core': (386, 399),
    'inorganic': (400, 499),
    'organic': (500, 599),
    'nuclear': (600, 699),
    'minerals': (700, 799),
}
PT_NUM = 1024
MAX_REACTANTS, MAX_EXTRA, MAX_CATALYSTS = 3, 3, 2
STRIDE = 4  # particles look for reactions every 4th frame (Reactions.h), with 4 times the chance

# PHOT's ctype: 30 bits, violet end first
LIGHT = {
    'any': 0x3FFFFFFF, 'uv': 0x0000001F, 'violet': 0x000000FF, 'blue': 0x00003FC0, 'green': 0x001FE000,
    'yellow': 0x03FC0000, 'red': 0x3FC00000,
}

STATES = {
    # Advection AirDrag AirLoss Loss Collision Gravity Diffusion Falldown Weight HeatConduct Hardness Meltable Properties
    'powder': (0.4, 0.04, 0.94, 0.95, -0.1, 0.3, 0.0, 1, 75, 110, 1, 5, 'TYPE_PART', 'POWDERS'),
    'liquid': (0.6, 0.01, 0.98, 0.95, 0.0, 0.1, 0.0, 2, 30, 34, 0, 0, 'TYPE_LIQUID', 'LIQUID'),
    'gas': (1.0, 0.01, 0.99, 0.30, -0.1, 0.0, 0.75, 0, 1, 70, 0, 0, 'TYPE_GAS', 'GAS'),
    'solid': (0.0, 0.0, 0.90, 0.0, 0.0, 0.0, 0.0, 0, 100, 150, 1, 1, 'TYPE_SOLID', 'SOLIDS'),
    'metal': (0.0, 0.0, 0.90, 0.0, 0.0, 0.0, 0.0, 0, 100, 251, 1, 1,
              'TYPE_SOLID | PROP_CONDUCTS | PROP_LIFE_DEC | PROP_HOT_GLOW', 'METALS'),
    'ray': (0.0, 0.0, 1.0, 1.0, -0.99, 0.0, 0.0, 0, -1, 60, 0, 0,
            'TYPE_ENERGY | PROP_LIFE_DEC | PROP_LIFE_KILL_DEC', 'NUCLEAR'),
}
BASE_FIELDS = ['Advection', 'AirDrag', 'AirLoss', 'Loss', 'Collision', 'Gravity', 'Diffusion', 'Falldown', 'Weight',
               'HeatConduct', 'Hardness', 'Meltable']
FIELDS = {  # optional numbers: key in the file, member of Element
    'advection': 'Advection', 'airdrag': 'AirDrag', 'airloss': 'AirLoss', 'loss': 'Loss', 'collision': 'Collision',
    'gravity': 'Gravity', 'diffusion': 'Diffusion', 'hotair': 'HotAir', 'falldown': 'Falldown', 'weight': 'Weight',
    'heat_conduct': 'HeatConduct', 'heat_capacity': 'HeatCapacity', 'hardness': 'Hardness', 'meltable': 'Meltable',
    'flammable': 'Flammable', 'explosive': 'Explosive',
}
INT_FIELDS = {'Falldown', 'Weight', 'HeatConduct', 'Hardness', 'Meltable', 'Flammable', 'Explosive'}
FLAGS = {  # optional true/false
    'conducts': 'PROP_CONDUCTS | PROP_LIFE_DEC', 'glows_hot': 'PROP_HOT_GLOW', 'radioactive': 'PROP_RADIOACTIVE',
    'deadly': 'PROP_DEADLY', 'water': 'PROP_WATER', 'edible': 'PROP_EDIBLE', 'neutron_pass': 'PROP_NEUTPASS',
    'neutron_absorb': 'PROP_NEUTABSORB', 'neutron_penetrate': 'PROP_NEUTPENETRATE',
}
MENUS = {
    'chemistry': 'CHEMISTRY', 'electronics': 'ELEC', 'explosives': 'EXPLOSIVE', 'gases': 'GAS', 'liquids': 'LIQUID',
    'powders': 'POWDERS', 'solids': 'SOLIDS', 'radioactive': 'NUCLEAR', 'special': 'SPECIAL', 'life': 'ORGANIC',
    'space': 'SPACE', 'metals': 'METALS', 'solutions': 'SOLUTIONS', 'organic': 'CARBON', 'minerals': 'MINERALS',
    'sensors': 'SENSOR',
}
OTHER_KEYS = {'penetrates', 'id', 'name', 'state', 'color', 'desc', 'menu', 'temp', 'melt', 'freeze', 'boil', 'condense', 'sublime',
              'crush', 'burst', 'life', 'speed'}


def energy_particles(elements):
    """Elements that are on the map of energy particles, where reactants aren't looked for"""
    old = {p.stem for p in (HERE.parent / 'elements').glob('*.cpp')
           if re.search(r'^\s*Properties\s*=.*TYPE_ENERGY', p.read_text(errors='replace'), re.M)}
    return old | {name for name, e in elements.items() if e['state'] == 'ray'}


class Problems:
    def __init__(self):
        self.errors, self.waiting, self.warnings, self.repeated = [], [], [], []

    def error(self, where, text):
        self.errors.append(f'{where}: error: {text}')

    def warn(self, where, text):
        self.warnings.append(f'{where}: warning: {text}')


def temperature(text):
    """'25C' or '298K' or -> kelvin"""
    m = re.fullmatch(r'([+-]?\d+(?:\.\d+)?)(C|K)', str(text).strip())
    if not m:
        raise ValueError(f"'{text}' is not a temperature (write 25C or 298K)")
    kelvin = float(m[1]) + (273.15 if m[2] == 'C' else 0)
    if not 0 <= kelvin <= 9999:
        raise ValueError(f"'{text}' is outside the game's 0 K to 9999 K")
    return kelvin


def interval(text, number):
    lo, dots, hi = text.partition('..')
    if not dots:
        raise ValueError(f"'{text}' is not a range (write 10.., ..10 or 5..10)")
    lo, hi = number(lo) if lo else None, number(hi) if hi else None
    if lo is None and hi is None or lo is not None and hi is not None and lo >= hi:
        raise ValueError(f"'{text}' is an empty range")
    return lo, hi


def colour(text):
    m = re.fullmatch(r'#([0-9A-Fa-f]{6})', text)
    if not m:
        raise ValueError(f"'{text}' is not a colour (write #RRGGBB)")
    return int(m[1], 16)


def built_in_elements():
    """Names and ids of the hand-written elements, from elements/meson.build"""
    text = (HERE.parent / 'elements' / 'meson.build').read_text()
    text = re.sub(r'#.*', '', text)
    offset = int(re.search(r'MOD_ELEMENT_OFFSET\s*=\s*(\d+)', text)[1])
    return {m[1]: int(m[3]) + (offset if m[2] else 0)
            for m in re.finditer(r"\[\s*'(\w+)'\s*,\s*(MOD_ELEMENT_OFFSET\s*\+\s*)?(\d+)\s*\]", text)}


def read_elements(problems, ids):
    elements = {}
    by_id = {i: n for n, i in ids.items()}
    for pack, (first, last) in PACKS.items():
        path = HERE / 'packs' / f'{pack}.toml'
        try:
            data = tomllib.loads(path.read_text())
        except tomllib.TOMLDecodeError as e:
            problems.error(f'packs/{path.name}', str(e))
            continue
        for name, e in data.items():
            where = f'packs/{path.name}: [{name}]'
            if not isinstance(e, dict) or not re.fullmatch(r'[A-Z0-9]{1,5}', name):
                problems.error(where, 'an element is [NAME] in capitals and digits, 5 characters at most')
                continue
            unknown = set(e) - OTHER_KEYS - set(FIELDS) - set(FLAGS)
            if unknown:
                problems.error(where, f"unknown key {', '.join(sorted(unknown))}")
            missing = {'id', 'state', 'color', 'desc'} - set(e)
            if missing:
                problems.error(where, f"missing {', '.join(sorted(missing))}")
                continue
            if not first <= e['id'] <= last:
                problems.error(where, f"id {e['id']} is outside this pack's {first}-{last}")
            if e['id'] in by_id:
                problems.error(where, f"id {e['id']} is already {by_id[e['id']]}")
            if name in ids:
                problems.error(where, f'{name} already exists (id {ids[name]})')
                continue
            if e['state'] not in STATES:
                problems.error(where, f"state must be one of {', '.join(STATES)}")
                continue
            if e.get('menu', 'chemistry') not in (*MENUS, 'hidden'):
                problems.error(where, f"menu must be one of {', '.join(MENUS)}, hidden")
            try:
                colour(e['color'])
            except ValueError as err:
                problems.error(where, str(err))
            if len(e.get('name', name)) > 5:
                problems.error(where, 'the shown name is 5 characters at most')
            ids[name] = e['id']
            by_id[e['id']] = name
            elements[name] = dict(e, where=where, pack=pack)
    return elements


class Row:
    pass


class Reader:
    def __init__(self, problems, ids, rays):
        self.rays = rays
        self.problems, self.ids, self.groups, self.rows = problems, ids, {}, []

    def element(self, name):
        if name in self.ids and name != 'NONE':
            return name
        if name == 'NONE':
            raise ValueError("write none (small letters) for nothing")
        near = difflib.get_close_matches(name, self.ids, 3, 0.5)
        raise LookupError(f'no element {name}' + (f" (did you mean {', '.join(near)}?)" if near else ''))

    def species(self, text):
        """'IRON' or 'LAVA(IRON)' or 'PHOT(blue)' -> (type, ctype)"""
        m = re.fullmatch(r'([A-Z0-9]+)(?:\((\w+)\))?', text)
        if not m:
            raise ValueError(f"'{text}' is not an element (IRON, LAVA(IRON), @group or none)")
        if m[1] == 'SPRK':
            raise ValueError('write the spark condition instead of SPRK: a sparked IRON still counts as IRON')
        kind = self.element(m[1])
        if m[2] is None:
            return kind, None
        if kind == 'PHOT':
            if m[2] not in LIGHT:
                raise ValueError(f"no light colour {m[2]} ({', '.join(LIGHT)})")
            return kind, LIGHT[m[2]]
        return kind, self.element(m[2])

    def members(self, name):
        if name not in self.groups:
            near = difflib.get_close_matches(name, self.groups, 3, 0.4)
            raise LookupError(f'no group {name}' + (f" (did you mean {', '.join(near)}?)" if near else ''))
        return self.groups[name]

    def options(self, text):
        """What a reactant or product token can be: a list of species"""
        if text.startswith('@'):
            return self.members(text)
        return [self.species(text)]

    def group_line(self, line):
        m = re.fullmatch(r'group\s+(@\w+)\s*=\s*(.+)', line)
        if not m:
            raise ValueError('a group is: group @name = ELEM ELEM ...')
        if m[1] in self.groups:
            raise ValueError(f'group {m[1]} is already defined')
        members = []
        for token in m[2].split():
            members += self.members(token) if token.startswith('@') else [self.species(token)]
        self.groups[m[1]] = members

    def reaction(self, pack, where, line):
        row = Row()
        row.pack, row.where = pack, where
        # cat=A|B holds bars too: the note starts at the first bar with spaces around it
        rest, _, row.note = line.partition(' | ')
        row.note = row.note.strip()
        if not row.note:
            raise ValueError('every reaction ends with | and a sentence saying what it is')
        formula, _, conditions = rest.partition(';')
        row.formula = ' '.join(formula.split())
        left, arrow, right = row.formula.partition('=>')
        if not arrow:
            raise ValueError('a reaction is: A + B => C + D ; conditions | note')
        reactants = [t.strip() for t in left.split(' + ')]
        products = [t.strip() for t in right.split(' + ')]
        if not 1 <= len(reactants) <= MAX_REACTANTS or '' in reactants:
            raise ValueError(f'1 to {MAX_REACTANTS} reactants, written A + B')
        if '' in products or len(products) > len(reactants) + MAX_EXTRA:
            raise ValueError(f'at most {MAX_EXTRA} more products than reactants, written C + D')
        products += ['none'] * (len(reactants) - len(products))
        yields, counts = [], []
        for n, token in enumerate(products):
            m = re.fullmatch(r'(.+?)\*(\d+)(%\d+)?', token)
            counts.append(int(m[2]) if m else 1)
            if m:
                if n < len(reactants) or not 2 <= counts[-1] <= 8:
                    raise ValueError(f"'{token}': only an extra product (after one for each reactant) can have a "
                                     'count, 2 to 8 (NEUT*3)')
                token = products[n] = m[1] + (m[3] or '')
            m = re.fullmatch(r'(.+?)%(\d+)', token)
            yields.append(int(m[2]) if m else 100)
            if m:
                if not 1 <= yields[-1] <= 99:
                    raise ValueError(f"'{token}': the yield is 1 to 99 (IRON%25: made 1 time in 4)")
                products[n] = m[1]
        row.counts, row.yields, row.reactant_tokens, row.product_tokens = counts, yields, reactants, products
        self.conditions(row, conditions)
        row.variants = self.expand(reactants, products)
        row.any_tint = bool(row.tint or any(row.tints))
        for n, tint in enumerate(row.tints):
            if tint and (n >= len(reactants) or products[n] == 'none'):
                raise ValueError(f'tint{n + 1} needs a reactant {n + 1} that leaves a product')
        for r, p in row.variants:
            for s in r:
                if s[0] in self.rays:
                    raise ValueError(f'{s[0]} is an energy particle: write hit={s[0]}, not a reactant')
            if r + [None] * (len(p) - len(r)) == p and not (row.heat or row.press or row.flame or row.set_temp or row.any_tint or row.zap):
                raise ValueError('this changes nothing')
            for s in p:
                if s and s[0] in ('LAVA', 'LQUD', 'BRKN') and s[1] is None:
                    raise ValueError(f'say what the {s[0]} is made of: {s[0]}(IRON)')
        return row

    def conditions(self, row, text):
        row.t, row.p = (None, None), (None, None)
        row.rate, row.heat, row.press, row.flame = 0.05, 0.0, 0.0, 0
        row.cats, row.hit, row.light, row.spark, row.optional = [], None, 0, False, False
        row.speed, row.keep, row.zap, row.tint, row.set_temp = (None, None), False, False, 0, 0.0
        row.tints = [0] * MAX_REACTANTS
        seen = set()
        row.words = text.split()  # as written, for the book
        for word in row.words:
            key, eq, value = word.partition('=')
            if key in seen and key != 'cat':
                raise ValueError(f'{key} is given twice')
            seen.add(key)
            if word in ('spark', 'optional', 'keep', 'zap'):
                setattr(row, word, True)
            elif not eq or not value:
                raise ValueError(f"don't know '{word}'")
            elif key == 'T':
                row.t = interval(value, temperature)
            elif key == 'P':
                row.p = interval(value, float)
            elif key == 'rate':
                row.rate = float(value[:-1]) / 100 if value.endswith('%') else float(value)
                if not 0 < row.rate <= 1:
                    raise ValueError('rate is a chance per frame: 5% or 0.05')
            elif key == 'heat':
                row.heat = float(value)
            elif key == 'press':
                row.press = float(value)
                if abs(row.press) > 50:
                    raise ValueError('press is at most 50 per reaction')
            elif key == 'flame':
                row.flame = 0xFF000000 | colour(value)
            elif key == 'tint':
                row.tint = 0xFF000000 | colour(value)
            elif key in ('tint1', 'tint2', 'tint3'):
                row.tints[int(key[4]) - 1] = 0xFF000000 | colour(value)
            elif key == 'temp':
                row.set_temp = temperature(value)
            elif key == 'v':
                row.speed = interval(value, float)
            elif key == 'cat':
                if len(row.cats) == MAX_CATALYSTS:
                    raise ValueError(f'at most {MAX_CATALYSTS} cat=')
                cat = [s for token in value.split('|') for s in self.options(token)]
                row.cats.append(list(dict.fromkeys(cat)))
            elif key == 'light':
                for name in value.split('|'):
                    if name not in LIGHT:
                        raise ValueError(f"no light colour {name} ({', '.join(LIGHT)})")
                    row.light |= LIGHT[name]
                row.hit = 'PHOT'
            elif key == 'hit':
                row.hit = self.element(value)
                if row.hit not in self.rays:
                    raise ValueError(f'{value} is not an energy particle: use it as a reactant or cat=')
            else:
                raise ValueError(f"don't know '{key}='")
        if 'light' in seen and 'hit' in seen:
            raise ValueError('light= already means hit=PHOT')
        if (row.keep or 'v' in seen) and not row.hit:
            raise ValueError('keep and v= are about the particle of hit= or light=')
        if row.set_temp and row.heat:
            raise ValueError('heat= changes the temperature and temp= sets it: use one')

    def expand(self, reactants, products):
        groups = list(dict.fromkeys(t for t in reactants if t.startswith('@')))
        sizes = [len(self.members(g)) for g in groups]
        used = set(groups)
        partner = {}
        for t in products:
            if t.startswith('@') and t not in used:
                fits = [g for g, n in zip(groups, sizes) if n == len(self.members(t))]
                if len(fits) != 1:
                    raise ValueError(f'{t} in the products needs exactly one reactant group with as many members '
                                     '(first turns into first, second into second...)')
                partner[t] = fits[0]
        variants = []
        for choice in cartesian(*(range(n) for n in sizes)):
            index = dict(zip(groups, choice))

            def pick(token):
                if token == 'none':
                    return None
                if token.startswith('@'):
                    return self.members(token)[index[partner.get(token, token)]]
                return self.species(token)
            variants.append(([pick(t) for t in reactants], [pick(t) for t in products]))
        if any(s is None for r, _ in variants for s in r):
            raise ValueError('none is not a reactant')
        return variants

    def read(self):
        lines = []
        for pack in PACKS:
            text = (HERE / 'packs' / f'{pack}.rxn').read_text()
            for number, line in enumerate(text.splitlines(), 1):
                line = re.sub(r'(^|\s)#(\s.*|$)', '', line).strip()
                if line:
                    lines.append((pack, f'packs/{pack}.rxn:{number}', line))
        for want_groups in (True, False):
            for pack, where, line in lines:
                if line.startswith('group ') != want_groups:
                    continue
                try:
                    if want_groups:
                        self.group_line(line)
                    else:
                        self.rows.append(self.reaction(pack, where, line))
                except LookupError as e:
                    if re.search(r'[;\s]optional(\s|$)', line.partition(' | ')[0]):
                        self.problems.waiting.append(f'{where}: waiting: {e.args[0]}')
                    else:
                        self.problems.error(where, e.args[0])
                except ValueError as e:
                    self.problems.error(where, str(e))
        self.duplicates()

    def duplicates(self):
        seen, expanded = {}, {}
        for row in self.rows:
            key = tuple(sorted(row.reactant_tokens)), tuple(sorted(row.product_tokens)), row.spark, row.hit
            if key in seen:
                if seen[key].partition(':')[0] == row.where.partition(':')[0]:
                    self.problems.error(row.where, f'the same reaction as {seen[key]}')
                else:  # two packs had the same idea: keep the first, so that merging them doesn't stop the build
                    self.problems.repeated.append(f'{row.where}: repeated: the same reaction as {seen[key]}, left out')
                    row.variants = []
            seen.setdefault(key, row.where)
            for r, p in row.variants:
                key = tuple(sorted(map(str, r))), tuple(sorted(map(str, p))), row.spark, row.hit
                if expanded.setdefault(key, row.where) != row.where:
                    self.problems.warn(row.where, f"{' + '.join(row.reactant_tokens)} overlaps {expanded[key]}")


def cstring(text):
    return '"' + text.replace('\\', '\\\\').replace('"', '\\"') + '"'


def cfloat(value):
    text = repr(float(value))
    return text + 'f'


def element_code(name, e, ids, problems):
    base = STATES[e['state']]
    values = dict(zip(BASE_FIELDS, base))
    for key, field in FIELDS.items():
        if key in e:
            values[field] = e[key]
    out = ['\t{', f"\t\tauto &e = elements[{e['id']}];", f'\t\te.Identifier = "DEFAULT_PT_{name}";',
           f"\t\te.Name = ByteString({cstring(e.get('name', name))}).FromUtf8();",
           f"\t\te.Description = ByteString({cstring(e['desc'])}).FromUtf8();",
           f"\t\te.Colour = PIXPACK(0x{colour(e['color']):06X});", '\t\te.Enabled = 1;']
    menu = e.get('menu', 'chemistry')
    out.append(f"\t\te.MenuVisible = {int(menu != 'hidden')};")
    out.append(f"\t\tfromPack[{e['id']}] = true;")
    out.append(f"\t\te.MenuSection = SC_{MENUS.get(menu, 'CHEMISTRY')};")
    for field, value in values.items():
        scale = ' * CFDS' if field in ('AirDrag', 'HotAir') else ''
        out.append(f"\t\te.{field} = {int(value) if field in INT_FIELDS else cfloat(value)}{scale};")
    props = [base[12]] + [FLAGS[f] for f in FLAGS if e.get(f)]
    out.append(f"\t\te.Properties = {' | '.join(props)};")

    def change(key, default):
        """a transition: '100C' (into the default) or ['100C', 'ELEM']"""
        value = e.get(key)
        if value is None:
            return None
        limit, into = value if isinstance(value, list) else (value, default)
        limit = float(limit) if key in ('crush', 'burst') else temperature(limit)
        if into is None:
            raise ValueError(f'{key} needs a product: {key} = ["{value}", "ELEM"]')
        if into not in ids:
            raise ValueError(f'{key}: no element {into}')
        return limit, ids[into]
    hot = cold = None
    try:
        state = e['state']
        allowed = {'powder': ('melt', 'sublime'), 'solid': ('melt', 'sublime'), 'metal': ('melt', 'sublime'),
                   'ray': (), 'liquid': ('boil', 'freeze'), 'gas': ('condense', 'freeze')}[state]
        for key in ('melt', 'freeze', 'boil', 'condense', 'sublime'):
            if key in e and key not in allowed:
                raise ValueError(f"a {state} can't have {key}")
        hot = change('melt', 'LAVA') or change('sublime', None) or change('boil', None)
        if state == 'liquid':
            cold = change('freeze', 'ICEI')
        elif state == 'gas' and 'condense' in e:
            cold = change('condense', 'LQUD')
            if not isinstance(e['condense'], list):
                out.append(f'\t\te.BoilingPoint = {cfloat(cold[0])};')
                if 'freeze' in e:
                    out.append(f"\t\te.MeltingPoint = {cfloat(temperature(e['freeze']))};")
        if 'temp' in e:
            out.append(f"\t\te.DefaultProperties.temp = {cfloat(temperature(e['temp']))};")
        if 'speed' in e and state != 'ray':
            raise ValueError('only a ray has a speed')
        if e.get('penetrates') and state != 'ray':
            raise ValueError('only a ray penetrates')
        life = e.get('life', 480 if state == 'ray' else 0)
        if life:
            out.append(f'\t\te.DefaultProperties.life = {int(life)};')
        if state == 'ray':
            out.append('\t\te.Create = &CreateRay;')
            out.append('\t\te.Graphics = &RayGraphics;')
            out.append(f"\t\tpenetrates[{e['id']}] = {int(bool(e.get('penetrates')))};")
            out.append(f"\t\traySpeed[{e['id']}] = {cfloat(e.get('speed', 3))};")
        for value, low_high, kind in ((hot, 'High', 'Temperature'), (cold, 'Low', 'Temperature'),
                                      (change('crush', None), 'High', 'Pressure'),
                                      (change('burst', None), 'Low', 'Pressure')):
            if value:
                out.append(f'\t\te.{low_high}{kind} = {cfloat(value[0])};')
                out.append(f'\t\te.{low_high}{kind}Transition = {value[1]};')
    except (ValueError, TypeError) as err:
        problems.error(e['where'], str(err))
    out.append('\t}')
    return out


def write_tables(elements, reader, ids, problems):
    """The generated header, included by Reactions.cpp only"""
    out = ['// Made by chemgen.py from src/simulation/chem/packs. Do not edit.', '#pragma once', '']
    out += ['static void LoadPackElements(std::vector<Element> &elements)', '{']
    for name, e in elements.items():
        out += element_code(name, e, ids, problems)
    out += ['}', '']

    # Which reactant looks for the other: an element that only the packs use rather than an old one, so that old
    # saves cost nothing, then the one in fewer reactions, so that water and fire hardly ever look
    pack_names = set(elements)
    degree = {}
    for row in reader.rows:
        for r, _ in row.variants:
            for s in r:
                degree[s[0]] = degree.get(s[0], 0) + 1

    def number(s):
        if s is None:
            return '{0, 0}'
        return '{%d, %s}' % (ids[s[0]], 0 if s[1] is None else ids[s[1]] if isinstance(s[1], str) else s[1])

    catalysts, lines, info = [], [], []
    for source, row in enumerate(reader.rows):
        info.append(f'\t{{ {cstring(row.pack)}, {cstring(row.formula)}, {cstring(row.note)} }},')
        cats = []
        for cat in row.cats:
            cats.append((len(catalysts), len(cat)))
            catalysts += [number(s) for s in cat]
        cats += [(0, 0)] * (MAX_CATALYSTS - len(cats))
        for r, p in row.variants:
            order = list(range(len(r)))
            if len(r) > 1:
                order.sort(key=lambda n: (r[n][0] not in pack_names, degree[r[n][0]]))
            slots = [(number(r[n]), '{KEEP, 0}' if p[n] == r[n] else number(p[n]), row.yields[n]) for n in order]
            slots += [('{0, 0}', '{0, 0}', 100)] * (MAX_REACTANTS - len(slots))
            # tint= colours what changed or is new, or if nothing did, what stays
            made = any(s and s != old for s, old in zip(p, r + [None] * MAX_EXTRA))
            tints = [row.tints[n] or (row.tint if p[n] and (p[n] != r[n] or not made) else 0) for n in order]
            tints = ', '.join(f'0x{t:X}' for t in tints + [0] * (MAX_REACTANTS - len(tints)))
            tint_only = row.any_tint and r == p and min(row.yields) == 100 and not (row.heat or row.press or row.flame or row.set_temp or row.zap)
            extra = [(number(s), y, c) for s, y, c in zip(p[len(r):], row.yields[len(r):], row.counts[len(r):]) if s]
            extra += [('{0, 0}', 0, 0)] * (MAX_EXTRA - len(extra))

            def limit(value, default):
                return cfloat(default if value is None else value)
            lines.append('\t{ {%s}, {%s}, {%s}, {%s}, {%s}, {%s}, %s, %s, %s, %s, %s, %s, %s, %s, {%s}, %s, 0x%X, %s, %s, '
                         '0x%X, 0x%X, {%s}, %s, %s, %s, %s, %d },' % (
                ', '.join(s[0] for s in slots), ', '.join(s[1] for s in slots), ', '.join(str(s[2]) for s in slots),
                ', '.join(s[0] for s in extra), ', '.join(str(s[1]) for s in extra), ', '.join(str(s[2]) for s in extra),
                cfloat(min(1.0, row.rate * STRIDE)), limit(row.t[0], -1), limit(row.t[1], 1e9),
                limit(row.p[0], -1e9), limit(row.p[1], 1e9), cfloat(row.heat), cfloat(row.set_temp), cfloat(row.press),
                ', '.join('{%d, %d}' % c for c in cats), ids[row.hit] if row.hit else 0, row.light,
                limit(row.speed[0], -1), limit(row.speed[1], 1e9), row.flame, row.tint, tints, str(row.spark).lower(),
                str(row.keep).lower(), str(row.zap).lower(), str(tint_only).lower(), source))
    out += ['static const Species packCatalysts[] = {'] + [f'\t{c},' for c in catalysts] + ['\t{0, 0}', '};', '']
    out += ['static const Reaction packReactions[] = {'] + lines + ['};', '']
    out += ['static const ReactionInfo packInfo[] = {'] + info + ['};', '']
    return '\n'.join(out)


def read_highlights(reader, problems):
    """packs/highlights.txt: [Section] lines, each followed by the start of one note per line -> {row: section}"""
    found, section = {}, None
    rows = [row for row in reader.rows if row.variants]
    for number, line in enumerate((HERE / 'packs' / 'highlights.txt').read_text().splitlines(), 1):
        line = line.partition('#')[0].strip()
        where = f'packs/highlights.txt:{number}'
        if not line:
            continue
        if line.startswith('['):
            section = line.strip('[]')
            continue
        if section is None:
            problems.error(where, 'a [Section] line comes first')
            break
        # the title (up to the colon) if one is exactly this, else the first note that starts like this
        matches = ([r for r in rows if r.note.partition(': ')[0] == line] or
                   [r for r in rows if r.note.startswith(line)])
        if not matches:
            problems.waiting.append(f"{where}: no reaction's note starts with '{line}'")
        elif matches[0] in found:
            problems.error(where, f"'{line}' is already in {found[matches[0]]}")
        else:
            found[matches[0]] = section
    return found


def write_book(reader, highlights):
    """Every reaction as the page's reactions book reads it. A script, not JSON: file:// pages can't fetch."""
    def species(s):
        kind, ctype = s
        return kind if ctype is None else f'{kind}({ctype})'
    sections = list(dict.fromkeys(highlights.values()))
    reactions = []
    for row in reader.rows:
        if not row.variants:
            continue  # waiting for an element, or repeated from another pack
        products = []
        for token, chance, count in zip(row.product_tokens, row.yields, row.counts):
            products.append([token, chance, count] if count > 1 else [token, chance] if chance < 100 else token)
        conditions = {}
        for word in row.words:
            key, eq, value = word.partition('=')
            if key == 'cat':
                conditions.setdefault('cat', []).append(value.split('|'))
            elif key != 'optional':
                conditions[key] = value if eq else 1
        reaction = {'pack': row.pack, 'note': row.note, 'in': row.reactant_tokens, 'out': products, 'if': conditions}
        if row in highlights:
            reaction['best'] = [sections.index(highlights[row]), list(highlights).index(row)]  # chapter, place
        reactions.append(reaction)
    book = {
        'sections': sections,
        'groups': {name: [species(s) for s in members] for name, members in reader.groups.items()
                   if not any(isinstance(s[1], int) for s in members)},
        'reactions': reactions,
    }
    return 'window.tptReactions = ' + json.dumps(book, ensure_ascii=False, separators=(',', ':')) + ';\n'


def main():
    args = sys.argv[1:]
    if not args or args[0] not in ('check', 'generate', 'book') or (args[0] != 'check' and len(args) != 2):
        sys.exit(__doc__)
    problems = Problems()
    ids = built_in_elements()
    elements = read_elements(problems, ids)
    reader = Reader(problems, ids, energy_particles(elements))
    reader.read()
    tables = write_tables(elements, reader, ids, problems) if not problems.errors else ''
    highlights = read_highlights(reader, problems)
    strict = '--strict' in args
    for line in problems.repeated + problems.errors + (problems.warnings + problems.waiting if strict else []):
        print(line, file=sys.stderr)
    if problems.errors or (strict and (problems.waiting or problems.repeated)):
        sys.exit(f'{len(problems.errors)} errors, {len(problems.waiting)} reactions waiting for an element, '
                 f'{len(problems.repeated)} repeated from another pack')
    if args[0] == 'generate':
        Path(args[1]).write_text(tables)
        return
    if args[0] == 'book':
        Path(args[1]).write_text(write_book(reader, highlights), encoding='utf-8')
        return
    print(f"{'pack':<12}{'elements':>9}{'reactions':>11}{'rows':>7}")
    for pack in PACKS:
        rows = [r for r in reader.rows if r.pack == pack and r.variants]
        print(f"{pack:<12}{sum(e['pack'] == pack for e in elements.values()):>9}{len(rows):>11}"
              f"{sum(len(r.variants) for r in rows):>7}")
    if problems.waiting:
        names = sorted({line.partition('no element ')[2].split()[0] for line in problems.waiting if 'no element ' in line})
        print(f"{len(problems.waiting)} more reactions wait for {', '.join(names)} (--strict lists them)")
    print(f"{'total':<12}{len(elements):>9}{sum(bool(r.variants) for r in reader.rows):>11}{sum(len(r.variants) for r in reader.rows):>7}")


if __name__ == '__main__':
    main()

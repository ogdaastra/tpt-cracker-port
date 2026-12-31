#include "Reactions.h"
#include "simulation/ElementCommon.h"
#include "simulation/ElementClasses.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace Reactions
{
unsigned char looks[PT_NUM];
unsigned char looksNow[PT_NUM];
uint64_t possible[PT_NUM][(PT_NUM + 63) / 64];
uint64_t owned[PT_NUM][(PT_NUM + 63) / 64];

namespace
{
constexpr int LIGHT_UV = 0x1F; // as in chemgen.py
float raySpeed[PT_NUM];
bool penetrates[PT_NUM];
bool fromPack[PT_NUM];

void CreateRay(ELEMENT_CREATE_FUNC_ARGS)
{
	float angle = RNG::Ref().uniform01() * 6.2831853f;
	sim->parts[i].vx = raySpeed[t] * cosf(angle);
	sim->parts[i].vy = raySpeed[t] * sinf(angle);
}

int RayGraphics(GRAPHICS_FUNC_ARGS)
{
	*firea = 80;
	*firer = *colr;
	*fireg = *colg;
	*fireb = *colb;
	*pixel_mode |= FIRE_ADD;
	return 1;
}

#include "simulation/chem/ReactionTables.h"

// Reactions by the species of their first two reactants (the second is nothing for a reaction of one)
struct Range
{
	uint64_t key = 0;
	int first = 0, count = 0;
};
std::vector<Reaction> reactions; // sorted by key
std::vector<Range> index; // open addressing, a power of 2 in size
uint64_t partners[PT_NUM][(PT_NUM + 63) / 64]; // the types that a type looks for
bool ctypeMatters[PT_NUM]; // some reaction asks for this type with a certain ctype

uint64_t Key(Species a, Species b)
{
	return uint64_t(a.type) << 48 | uint64_t(a.ctype) << 32 | uint64_t(b.type) << 16 | uint64_t(b.ctype);
}

size_t Slot(uint64_t key)
{
	return size_t((key * 0x9E3779B97F4A7C15ull) >> 40) & (index.size() - 1);
}

const Range *Find(Species a, Species b)
{
	auto key = Key(a, b);
	for (auto slot = Slot(key); index[slot].count; slot = (slot + 1) & (index.size() - 1))
		if (index[slot].key == key)
			return &index[slot];
	return nullptr;
}

void SetBit(uint64_t (*bits)[(PT_NUM + 63) / 64], int a, int b)
{
	bits[a][b >> 6] |= uint64_t(1) << (b & 63);
}

void Index()
{
	reactions.assign(std::begin(packReactions), std::end(packReactions));
	std::stable_sort(reactions.begin(), reactions.end(), [](const Reaction &a, const Reaction &b) {
		return Key(a.reactants[0], a.reactants[1]) < Key(b.reactants[0], b.reactants[1]);
	});
	size_t size = 64;
	while (size < reactions.size() * 4)
		size *= 2;
	index.assign(size, Range());
	for (int n = 0; n < int(reactions.size()); n++)
	{
		auto &r = reactions[n];
		auto a = r.reactants[0], b = r.reactants[1];
		auto key = Key(a, b);
		auto slot = Slot(key);
		while (index[slot].count && index[slot].key != key)
			slot = (slot + 1) & (size - 1);
		if (!index[slot].count)
			index[slot] = { key, n, 0 };
		index[slot].count++;

		for (auto &s : r.reactants)
			if (s.ctype)
				ctypeMatters[s.type] = true;
		looks[PT_SPRK] |= looks[a.type] |= b.type ? LOOKS_FOR_PARTNERS : LOOKS_ALONE;
		if (b.type)
		{
			SetBit(partners, a.type, b.type);
			SetBit(possible, a.type, b.type);
			SetBit(possible, b.type, a.type);
			if (!a.ctype && !b.ctype)
			{
				SetBit(owned, a.type, b.type);
				SetBit(owned, b.type, a.type);
			}
		}
	}
}

// What a particle counts as: a sparked conductor is the conductor
Species SpeciesOf(const Particle &p)
{
	if (p.type == PT_SPRK)
		return { p.ctype > 0 && p.ctype < PT_NUM ? p.ctype : 0, 0 };
	return { p.type, ctypeMatters[p.type] && p.ctype > 0 && p.ctype < PT_NUM ? p.ctype : 0 };
}

bool Matches(const Particle &p, Species wanted)
{
	if (p.type == PT_SPRK)
		return p.ctype == wanted.type && !wanted.ctype;
	return p.type == wanted.type && (!wanted.ctype || p.ctype == wanted.ctype);
}

// EMGT passes its power on inside itself and not as SPRK: a magnet that is switched on counts as sparked all over
bool Sparked(const Particle &p)
{
	return p.type == PT_SPRK || (p.type == PT_MGNT && (p.tmp > 0 || p.tmp2 > 0));
}

// Everything one reaction needs to know about its surroundings. Nothing farther than 2 pixels from the first
// reactant is read or changed: the neighbours of its neighbours (turbo mode relies on it).
struct Site
{
	Simulation *sim;
	int count = 0;
	int ids[MAX_REACTANTS];
	int xs[MAX_REACTANTS], ys[MAX_REACTANTS];

	bool Includes(int id) const
	{
		return std::find(ids, ids + count, id) != ids + count;
	}

	void Add(int id, int x, int y)
	{
		ids[count] = id;
		xs[count] = x;
		ys[count] = y;
		count++;
	}

	// The first pixel around the first two reactants for which test(x, y) is true
	template<class Test>
	bool Around(int start, Test test) const
	{
		static constexpr int dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
		for (int n = 0; n < count && n < 2; n++)
			for (int k = 0; k < 8; k++)
			{
				int x = xs[n] + dx[(k + start) & 7], y = ys[n] + dy[(k + start) & 7];
				if (sim->InBounds(x, y) && test(x, y))
					return true;
			}
		return false;
	}

	// The first other particle around that passes
	template<class Test>
	bool Neighbour(Test test) const
	{
		return Around(0, [&](int x, int y) {
			int r = sim->pmap[y][x];
			return r && !Includes(ID(r)) && sim->parts[ID(r)].type && test(ID(r), x, y);
		});
	}
};

void Settle(Simulation *sim, int id, Species species, float temp, unsigned int tint)
{
	auto &p = sim->parts[id];
	if (species.ctype)
		p.ctype = species.ctype;
	bool burning = species.type == PT_FIRE || species.type == PT_PLSM || species.type == PT_CFLM || species.type == PT_EMBR;
	p.temp = burning ? std::max(temp, sim->elements[species.type].DefaultProperties.temp) : temp;
	p.dcolour = tint ? tint : p.dcolour;
}

bool Try(const Reaction &reaction, Site site)
{
	auto *sim = site.sim;
	auto *parts = sim->parts;
	float temp = parts[site.ids[0]].temp;
	if (site.count > 1)
		temp = (temp + parts[site.ids[1]].temp) * 0.5f;
	if (reaction.tintOnly)
	{
		bool done = true;
		for (int n = 0; n < site.count; n++)
			done = done && (!reaction.tints[n] || parts[site.ids[n]].dcolour == reaction.tints[n]);
		if (done)
			return false;
	}
	float &pressure = sim->pv[site.ys[0] / CELL][site.xs[0] / CELL];
	if (temp < reaction.minTemp || temp > reaction.maxTemp || pressure < reaction.minPressure || pressure > reaction.maxPressure)
		return false;
	auto &rng = RNG::Ref();
	if (reaction.chance < 1.0f && rng.uniform01() >= reaction.chance)
		return false;

	if (reaction.reactants[2].type && !site.Neighbour([&](int id, int x, int y) {
			if (!Matches(parts[id], reaction.reactants[2]))
				return false;
			site.Add(id, x, y);
			return true;
		}))
		return false;
	for (auto &catalysts : reaction.catalysts)
	{
		auto *first = packCatalysts + catalysts.first;
		if (catalysts.count && !site.Neighbour([&](int id, int, int) {
				return std::any_of(first, first + catalysts.count, [&](Species s) { return Matches(parts[id], s); });
			}))
			return false;
	}
	if (reaction.spark &&
		!std::any_of(site.ids, site.ids + site.count, [&](int id) { return Sparked(parts[id]); }) &&
		!site.Neighbour([&](int id, int, int) { return Sparked(parts[id]); }))
		return false;
	for (int n = 0; n < site.count; n++)
		if (sim->bmap[site.ys[n] / CELL][site.xs[n] / CELL] == WL_INDESTRUCTIBLE)
			return false;

	int hit = -1;
	if (reaction.hit)
	{
		auto test = [&](int x, int y) {
			int r = sim->photons[y][x];
			if (!r)
				return false;
			auto &p = parts[ID(r)];
			float speed = hypotf(p.vx, p.vy);
			// UVRD, what SUN gives off, is ultraviolet light too
			int light = p.type == PT_UVRD ? LIGHT_UV : p.ctype;
			if (!(p.type == reaction.hit || (reaction.light && p.type == PT_UVRD)) ||
				(reaction.light && !(light & reaction.light)) || speed < reaction.minSpeed || speed > reaction.maxSpeed)
				return false;
			hit = ID(r);
			return true;
		};
		bool found = false;
		for (int n = 0; n < site.count && n < 2 && !found; n++)
			found = test(site.xs[n], site.ys[n]);
		if (!found && !site.Around(0, test))
			return false;
	}

	// It happens
	if (hit >= 0 && !reaction.keepHit)
		sim->kill_part(hit);
	auto heated = [&](float t) {
		return restrict_flt(reaction.setTemp ? reaction.setTemp : t + reaction.heat, MIN_TEMP, MAX_TEMP);
	};
	float extraTemp = heated(temp);
	pressure = restrict_flt(pressure + reaction.pressure, MIN_PRESSURE, MAX_PRESSURE);
	for (int n = 0; n < site.count; n++)
	{
		int id = site.ids[n];
		auto old = parts[id];
		auto product = reaction.products[n];
		if (!product.type || (reaction.yields[n] < 100 && !rng.chance(reaction.yields[n], 100)))
		{
			sim->kill_part(id);
			continue;
		}
		if (product.type == KEEP)
		{
			parts[id].temp = heated(old.temp);
			if (reaction.tints[n])
				parts[id].dcolour = reaction.tints[n];
			sim->NoteChanged(id, site.xs[n], site.ys[n]); // it may rest in turbo mode (Sleep.h)
			continue;
		}
		if (sim->create_part(id, site.xs[n], site.ys[n], product.type) != id)
			continue;
		auto &p = parts[id];
		p.x = old.x;
		p.y = old.y;
		if (!(sim->elements[product.type].Properties & (TYPE_ENERGY | TYPE_SOLID)))
		{
			p.vx = old.vx;
			p.vy = old.vy;
		}
		Settle(sim, id, product, heated(old.temp), reaction.tints[n]);
	}

	auto release = [&](Species species) {
		bool energy = sim->elements[species.type].Properties & TYPE_ENERGY;
		int id = -1;
		site.Around(rng.between(0, 7), [&](int x, int y) {
			if (energy ? sim->photons[y][x] : sim->pmap[y][x])
				return false;
			if (energy && sim->IsWallBlocking(x, y, species.type))
				return false;
			id = sim->create_part(energy ? -3 : -1, x, y, species.type);
			return id >= 0;
		});
		if (id >= 0)
			Settle(sim, id, species, extraTemp, reaction.extraTint);
		return id;
	};
	for (int n = 0; n < MAX_EXTRA; n++)
		for (int k = 0; k < reaction.extraCounts[n]; k++)
			if (reaction.extraYields[n] >= 100 || rng.chance(reaction.extraYields[n], 100))
				release(reaction.extra[n]);
	if (reaction.flame)
	{
		int id = release({ PT_FIRE, 0 });
		if (id >= 0)
			parts[id].dcolour = reaction.flame;
	}
	if (reaction.zap)
		site.Around(0, [&](int x, int y) {
			int r = sim->pmap[y][x];
			if (r && TYP(r) != PT_SPRK && (sim->elements[TYP(r)].Properties & PROP_CONDUCTS) && !parts[ID(r)].life)
				sim->create_part(-1, x, y, PT_SPRK);
			return false;
		});
	return true;
}

// Tries the reactions listed for these two species, as they are and with any ctype
template<class Attempt>
bool ForSpecies(Species a, Species b, Attempt attempt)
{
	for (int anyA = 0; anyA < (a.ctype ? 2 : 1); anyA++)
		for (int anyB = 0; anyB < (b.ctype ? 2 : 1); anyB++)
		{
			auto *range = Find({ a.type, anyA ? 0 : a.ctype }, { b.type, anyB ? 0 : b.ctype });
			for (int n = 0; range && n < range->count; n++)
				if (attempt(reactions[range->first + n]))
					return true;
		}
	return false;
}
}

void BeginFrame(const Simulation *sim)
{
	uint64_t present[(PT_NUM + 63) / 64] = {};
	for (int t = 1; t < PT_NUM; t++)
		// a sparked conductor is counted as SPRK
		if (sim->elementCount[t] > 0 || (sim->elementCount[PT_SPRK] > 0 && (sim->elements[t].Properties & PROP_CONDUCTS)))
			present[t >> 6] |= uint64_t(1) << (t & 63);
	for (int t = 1; t < PT_NUM; t++)
	{
		looksNow[t] = looks[t];
		if (looks[t] & LOOKS_FOR_PARTNERS && t != PT_SPRK)
		{
			uint64_t any = 0;
			for (int n = 0; n < (PT_NUM + 63) / 64; n++)
				any |= partners[t][n] & present[n];
			if (!any)
				looksNow[t] &= ~LOOKS_FOR_PARTNERS;
		}
	}
}

bool React(Simulation *sim, int i, int x, int y)
{
	auto *parts = sim->parts;
	int type = parts[i].type;
	auto self = SpeciesOf(parts[i]);
	Site alone{ sim };
	alone.Add(i, x, y);

	if (looksNow[self.type] & LOOKS_ALONE)
		if (ForSpecies(self, { 0, 0 }, [&](const Reaction &reaction) { return Try(reaction, alone); }))
			return parts[i].type != type;

	if (looksNow[self.type] & LOOKS_FOR_PARTNERS)
	{
		auto *wanted = partners[self.type];
		for (int ry = -1; ry <= 1; ry++)
			for (int rx = -1; rx <= 1; rx++)
			{
				int r = sim->pmap[y + ry][x + rx];
				if (!r || (!rx && !ry) || (TYP(r) != PT_SPRK && !(wanted[TYP(r) >> 6] >> (TYP(r) & 63) & 1)))
					continue;
				int j = ID(r);
				if (parts[j].type != TYP(r) || j == i)
					continue;
				auto other = SpeciesOf(parts[j]);
				if (!(wanted[other.type >> 6] >> (other.type & 63) & 1))
					continue;
				Site pair = alone;
				pair.Add(j, x + rx, y + ry);
				if (ForSpecies(self, other, [&](const Reaction &reaction) {
						// two alike both look: only one of them counts
						bool alike = reaction.reactants[0].type == reaction.reactants[1].type &&
							reaction.reactants[0].ctype == reaction.reactants[1].ctype;
						return !(alike && j < i) && Try(reaction, pair);
					}))
					return parts[i].type != type;
			}
	}
	return false;
}

void LoadElements(std::vector<Element> &elements)
{
	LoadPackElements(elements);
	Index();
}

bool Penetrates(int t)
{
	return penetrates[t];
}

bool FromPack(int t)
{
	return fromPack[t];
}

bool ProductsOk(int t, const bool *special)
{
	if (!looks[t])
		return true;
	auto ok = [&](Species s) {
		return s.type <= 0 || !(special[s.type] || (s.type != PT_PHOT && special[s.ctype]));
	};
	auto from = std::lower_bound(reactions.begin(), reactions.end(), t, [](const Reaction &r, int type) {
		return r.reactants[0].type < type;
	});
	for (; from != reactions.end() && from->reactants[0].type == t; ++from)
		if (!std::all_of(std::begin(from->products), std::end(from->products), ok) ||
			!std::all_of(std::begin(from->extra), std::end(from->extra), ok))
			return false;
	return true;
}

const std::vector<Reaction> &All()
{
	return reactions;
}

const ReactionInfo &Info(const Reaction &reaction)
{
	return packInfo[reaction.info];
}

const Species *Catalysts(const Reaction &reaction, int n)
{
	return packCatalysts + reaction.catalysts[n].first;
}
}

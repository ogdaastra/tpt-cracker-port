// Sleeping matter: settled particles are left out of the frame (turbo mode). What it means and why it is safe:
// Sleep.h. A frame starts in SleepFrameStart: wake what was disturbed, bring the particle maps up to date from
// the particles that are awake, and let the ones that have been quiet for long enough fall asleep.
#include "Simulation.h"
#include "Sleep.h"
#include "Quick.h"
#include "Air.h"
#include "ElementClasses.h"
#include "Gravity.h"
#include "Stasis.h"
#include "magnetics/magnetics.h"
#include "stress/stress.h"
#if __has_include("chem/Reactions.h")
# include "chem/Reactions.h"
#endif
#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
constexpr float FOREVER = 1e30f;

// Elements with an update function that was read and found to do nothing while the particle is at rest, as long as
// none of the listed elements is within 2 pixels, its temperature is at most maxTemp, the pressure at most
// maxPressure, and calm() (if any) says so. Elements without an update function are covered by the general rules.
// Everything else with an update function never sleeps.
struct CalmRule
{
	const char *id;
	float maxTemp;
	float maxPressure;
	std::vector<const char *> reactsWith;
	bool (*calm)(const Simulation &sim, const Particle &p) = nullptr;
	bool ownColour = false; // its graphics function looks at nothing but the particle, and always gives the same
};
bool CoalCalm(const Simulation &, const Particle &p)
{
	return p.life >= 100 && p.tmp >= 40 && int(p.temp) <= p.tmp2;
}
bool QuartzCalm(const Simulation &, const Particle &p)
{
	return p.tmp <= 0 && p.life <= 5; // not growing (the pressure it feels: see SleepCell)
}
bool IceCalm(const Simulation &sim, const Particle &p)
{
	return p.ctype > 0 && p.ctype < PT_NUM && p.ctype != PT_FRZW && p.ctype != PT_ICEI && p.ctype != PT_SNOW &&
		sim.elements[p.ctype].LowTemperatureTransition != PT_LQUD;
}
bool PlantCalm(const Simulation &, const Particle &p)
{
	return p.life == 0 && p.tmp != 1;
}
const std::vector<CalmRule> calmRules = {
	{ "DEFAULT_PT_WATR", FOREVER, FOREVER, { "DEFAULT_PT_SALT", "DEFAULT_PT_RBDM", "DEFAULT_PT_LRBD", "DEFAULT_PT_FIRE", "DEFAULT_PT_SLTW" } },
	{ "DEFAULT_PT_SLTW", FOREVER, FOREVER, { "DEFAULT_PT_SALT", "DEFAULT_PT_PLNT", "DEFAULT_PT_RBDM", "DEFAULT_PT_LRBD", "DEFAULT_PT_FIRE" } },
	{ "DEFAULT_PT_DSTW", FOREVER, FOREVER, { "DEFAULT_PT_SALT", "DEFAULT_PT_SLTW", "DEFAULT_PT_WATR", "DEFAULT_PT_RBDM", "DEFAULT_PT_LRBD", "DEFAULT_PT_FIRE" } },
	{ "DEFAULT_PT_WOOD", 450, FOREVER, {}, nullptr, true },
	{ "DEFAULT_PT_GLAS", FOREVER, FOREVER, {} }, // shatters when the pressure changes: see SleepAllowed
	{ "DEFAULT_PT_TTAN", FOREVER, FOREVER, {} }, // stops the air: see SleepCell
	{ "DEFAULT_PT_QRTZ", FOREVER, FOREVER, { "DEFAULT_PT_SLTW" }, QuartzCalm, true },
	{ "DEFAULT_PT_PQRT", FOREVER, FOREVER, { "DEFAULT_PT_SLTW" }, QuartzCalm, true },
	{ "DEFAULT_PT_COAL", FOREVER, 4.2f, {}, CoalCalm, true },
	{ "DEFAULT_PT_BCOL", FOREVER, FOREVER, {}, CoalCalm, true },
	{ "DEFAULT_PT_ICEI", FOREVER, FOREVER, { "DEFAULT_PT_SALT", "DEFAULT_PT_SLTW", "DEFAULT_PT_FRZZ" }, IceCalm },
	{ "DEFAULT_PT_PLNT", 350, FOREVER, { "DEFAULT_PT_WATR", "DEFAULT_PT_LAVA", "DEFAULT_PT_SMKE", "DEFAULT_PT_CO2" }, PlantCalm, true },
	{ "DEFAULT_PT_BMTL", FOREVER, FOREVER, {}, [](const Simulation &, const Particle &p) { return p.tmp == 0; } },
	{ "DEFAULT_PT_IRON", FOREVER, FOREVER, { "DEFAULT_PT_SALT", "DEFAULT_PT_SLTW", "DEFAULT_PT_WATR", "DEFAULT_PT_O2", "DEFAULT_PT_LO2" } },
	{ "DEFAULT_PT_COPR", FOREVER, 4.2f, { "DEFAULT_PT_O2" }, [](const Simulation &, const Particle &p) { return p.temp > 175.0f && p.tmp2 == 0; }, true },
};

// Elements that wake when heat flows through them, because their calm() or SleepCell looks at the temperature
const std::vector<ByteString> tempMatters = {
	"DEFAULT_PT_QRTZ", "DEFAULT_PT_PQRT", "DEFAULT_PT_COAL", "DEFAULT_PT_BCOL", "DEFAULT_PT_ICEI", "DEFAULT_PT_COPR",
	// these share heat with some elements and not with others
	"DEFAULT_PT_FILT", "DEFAULT_PT_PFLT", "DEFAULT_PT_HSWC", "DEFAULT_PT_BRAY", "DEFAULT_PT_DEUT", "DEFAULT_PT_BIZR", "DEFAULT_PT_BIZRG",
};

// Elements without an update function of their own, through which a spark acts on things farther away
const std::vector<ByteString> farAlways = {
	"DEFAULT_PT_ETRD", "DEFAULT_PT_EMP", "DEFAULT_PT_INST", "DEFAULT_PT_TESC", "DEFAULT_PT_SICN", "DEFAULT_PT_PPIP",
	"DEFAULT_PT_WIRE", "DEFAULT_PT_LIFE", "DEFAULT_PT_LOVE", "DEFAULT_PT_LOLZ", "DEFAULT_PT_MONY",
};

uint32_t Fingerprint(const Particle &p)
{
	uint64_t h = 0x9E3779B97F4A7C15ull;
	auto mix = [&h](uint32_t a, uint32_t b) {
		h = (h ^ (uint64_t(a) << 32 | b)) * 0xD6E8FEB86659FD93ull;
		h ^= h >> 32;
	};
	auto bits = [](float f) {
		uint32_t u;
		memcpy(&u, &f, sizeof(u));
		return u;
	};
	// (the temperature is compared separately: neighbours may nudge it by less than SLEEP_TEMP)
	mix(p.type, p.life);
	mix(p.ctype, bits(p.x));
	mix(bits(p.y), bits(p.vx));
	mix(bits(p.vy), p.tmp3);
	mix(p.tmp4, p.flags);
	mix(p.tmp, p.tmp2);
	mix(p.dcolour, 0);
	return uint32_t(h);
}

// out |= in and the pixels right beside it, up to reach columns away
void SpreadSideways(const uint64_t *in, uint64_t *out, int words, int reach)
{
	// the whole row a few pixels to the right (left), on top of itself, each time as far as it has spread already
	uint64_t right[(XRES_MAX + 63) / 64], left[(XRES_MAX + 63) / 64];
	std::copy(in, in + words, right);
	std::copy(in, in + words, left);
	for (int spread = 0, k; spread < reach; spread += k)
	{
		k = std::min(spread + 1, reach - spread);
		for (int w = words - 1; w > 0; w--)
			right[w] |= right[w] << k | right[w - 1] >> (64 - k);
		right[0] |= right[0] << k;
		for (int w = 0; w < words - 1; w++)
			left[w] |= left[w] >> k | left[w + 1] << (64 - k);
		left[words - 1] |= left[words - 1] >> k;
	}
	for (int w = 0; w < words; w++)
		out[w] |= right[w] | left[w];
}

// out |= in and every pixel within reachX columns and reachY rows of it
void Spread(const std::vector<uint64_t> &in, std::vector<uint64_t> &out, std::vector<uint64_t> &scratch, int words, int reachX, int reachY)
{
	std::fill(scratch.begin(), scratch.end(), 0);
	static std::vector<uint8_t> filled;
	filled.assign(YRES, 0);
	for (int y = 0; y < YRES; y++)
	{
		uint64_t any = 0;
		for (int w = 0; w < words; w++)
			any |= in[y * words + w];
		if (!any)
			continue;
		filled[y] = 1;
		SpreadSideways(&in[y * words], &scratch[y * words], words, reachX);
	}
	for (int y = 0; y < YRES; y++)
		for (int k = std::max(0, y - reachY); k <= std::min(YRES - 1, y + reachY); k++)
		{
			if (!filled[k])
				continue;
			const uint64_t *from = &scratch[k * words];
			uint64_t *to = &out[y * words];
			for (int w = 0; w < words; w++)
				to[w] |= from[w];
		}
}

template<class F>
inline void ForBits(uint64_t bits, F f)
{
	while (bits)
	{
		f(__builtin_ctzll(bits));
		bits &= bits - 1;
	}
}
}

void Simulation::SleepReset()
{
	if (sleep)
	{
		sleep->valid = sleep->settledView = false;
		sleep->pause = 0;
	}
}

void Simulation::NoteOutsideChange()
{
	if (sleep)
	{
		sleep->outside = true;
		sleep->settledView = false;
	}
}

// What each element does when it sleeps; called when the elements' properties may have changed
void Simulation::SleepTypes()
{
	auto &st = *sleep;
	auto &builtin = GetElements();
	st.types.assign(PT_NUM, SleepType());
	st.reacts.assign(size_t(PT_NUM) * PT_NUM, 0);
	st.energyTypes.clear();
	st.farTypes.clear();
	std::vector<const CalmRule *> calm(PT_NUM, nullptr);
	auto find = [&](const char *id) {
		for (int t = 1; t < PT_NUM; t++)
			if (elements[t].Enabled && elements[t].Identifier == id)
				return t;
		return 0;
	};
	auto react = [&](int a, int b) {
		st.reacts[a * PT_NUM + b] = st.reacts[b * PT_NUM + a] = 1;
	};
	for (auto &rule : calmRules)
		if (int t = find(rule.id))
		{
			calm[t] = &rule;
			for (auto *other : rule.reactsWith)
				if (int o = find(other))
					react(t, o);
		}
	st.rules.clear();
	st.firstRule.assign(PT_NUM + 1, 0);
#if __has_include("chem/Reactions.h")
	// of a reaction's reactants only the first looks for the others, so the others may sleep. What needs a spark or
	// an energy particle needs no care: nobody sleeps near those (they stir)
	auto &reactions = Reactions::All();
	for (int t = 1, n = 0; t < PT_NUM; t++)
	{
		st.firstRule[t] = int(st.rules.size());
		for (; n < int(reactions.size()) && reactions[n].reactants[0].type <= t; n++) // sorted by it
			if (reactions[n].reactants[0].type == t && !reactions[n].hit && !reactions[n].spark)
				st.rules.push_back(n);
	}
	st.firstRule[PT_NUM] = int(st.rules.size());
#endif
	for (int t = 1; t < PT_NUM; t++)
	{
		auto &e = elements[t];
		auto &s = st.types[t];
		if (!e.Enabled)
			continue;
		bool scripted = e.Update != builtin[t].Update;
		s.liquid = e.Falldown == 2;
		s.stirs = (e.Properties & TYPE_ENERGY) || scripted || (e.Update && !calm[t]);
		s.local = !scripted && (!e.Update || calm[t] || SleepLocalUpdate(e.Identifier));
		if (std::find(farAlways.begin(), farAlways.end(), e.Identifier) != farAlways.end())
			s.local = false;
		if (!s.local)
			st.farTypes.push_back(t);
		if (e.Properties & TYPE_ENERGY)
			st.energyTypes.push_back(t);
		s.still = (e.Properties & TYPE_SOLID) && e.Falldown == 0 && !e.Loss && !e.Advection && !e.Gravity;
		s.allowed = !s.stirs && !e.Diffusion && (!e.HotAir || s.still) && !(e.Properties & (PROP_LIFE | PROP_VEHICLE | TYPE_GAS)) &&
			(s.still || e.Falldown == 1 || e.Falldown == 2) && t != PT_SPRK && t != PT_LIFE && t != PT_GEL && t != PT_CNCT && t != PT_SPNG;
		// at rest, a particle's velocity follows the air's: every frame v = Collision * (Loss * v + gravity + Advection * air)
		float settle = s.still ? 0.0f : e.Collision / (1.0f - e.Collision * e.Loss);
		float gx, gy;
		GetGravityField(0, 0, e.Gravity, 0, gx, gy);
		if (gravityMode == 1 || gravityMode == 2)
			gx = gy = 0;
		s.ownColour = !scripted && calm[t] && calm[t]->ownColour && e.Graphics == builtin[t].Graphics;
		s.maxTemp = calm[t] ? calm[t]->maxTemp : FOREVER;
		s.calm = calm[t] ? calm[t]->calm : nullptr;
		s.heats = std::find(tempMatters.begin(), tempMatters.end(), e.Identifier) == tempMatters.end();
		s.maxHeat = std::min(s.maxTemp, e.HighTemperatureTransition > -1 ? e.HighTemperature - 0.5f : FOREVER);
		s.minHeat = e.LowTemperatureTransition > -1 ? e.LowTemperature + 0.5f : -FOREVER;
		s.tempShows = s.ownColour || (e.Properties & PROP_HOT_GLOW);
		s.airMul = e.AirLoss + e.AirDrag * settle * e.Advection;
		s.airAddX = e.AirDrag * settle * gx;
		s.airAddY = e.AirDrag * settle * gy;
		s.maxPressure = FOREVER;
		s.minPressure = -FOREVER;
		if (e.HighPressureTransition > -1)
			s.maxPressure = e.HighPressure;
		if (e.LowPressureTransition > -1)
			s.minPressure = e.LowPressure;
		if (calm[t])
			s.maxPressure = std::min(s.maxPressure, calm[t]->maxPressure);
		if (e.Explosive & 2)
			s.maxPressure = std::min(s.maxPressure, 2.5f);
	}
}

// Whether the chemistry packs may do something to particle i at rest, now. If only the temperature or the pressure
// is in the way, narrows the range it may sleep in.
bool Simulation::SleepReacts(int i, SleepPrint &limits) const
{
#if __has_include("chem/Reactions.h")
	constexpr float TEMP_MARGIN = 0.5f, PRESSURE_MARGIN = 0.1f;
	auto &p = parts[i];
	int first = sleep->firstRule[p.type], last = sleep->firstRule[p.type + 1];
	if (first == last)
		return false;
	int x = (int)(p.x + 0.5f), y = (int)(p.y + 0.5f);
	auto &all = Reactions::All();
	int around[8], n = 0;
	for (int ry = -1; ry <= 1; ry++)
		for (int rx = -1; rx <= 1; rx++)
			if (int r = (rx || ry) ? pmap[y + ry][x + rx] : 0)
				around[n++] = ID(r);
	float pressure = pv[y / CELL][x / CELL];
	// possible between these temperatures: if not now, how far off is it?
	auto rulesOut = [&](const Reactions::Reaction &rule, float low, float high) {
		if (high < rule.minTemp - TEMP_MARGIN)
			limits.maxTemp = std::min(limits.maxTemp, rule.minTemp - TEMP_MARGIN);
		else if (low > rule.maxTemp + TEMP_MARGIN)
			limits.minTemp = std::max(limits.minTemp, rule.maxTemp + TEMP_MARGIN);
		else if (pressure < rule.minPressure - PRESSURE_MARGIN)
			limits.maxPressure = std::min(limits.maxPressure, rule.minPressure - PRESSURE_MARGIN);
		else if (pressure > rule.maxPressure + PRESSURE_MARGIN)
			limits.minPressure = std::max(limits.minPressure, rule.maxPressure + PRESSURE_MARGIN);
		else
			return false;
		return true;
	};
	for (int k = first; k < last; k++)
	{
		auto &rule = all[sleep->rules[k]];
		if (rule.reactants[0].ctype && rule.reactants[0].ctype != p.ctype)
			continue;
		auto coloured = [&](const Particle &q, int place) {
			return !rule.tints[place] || q.dcolour == rule.tints[place];
		};
		if (int other = rule.reactants[1].type)
		{
			// (a third reactant or a catalyst may come into reach unnoticed, so those are not asked for)
			for (int j = 0; j < n; j++)
			{
				auto &q = parts[around[j]];
				if (q.type == other && !(rule.tintOnly && coloured(p, 0) && coloured(q, 1)) &&
					!rulesOut(rule, std::min(p.temp, q.temp), std::max(p.temp, q.temp)))
					return true;
			}
			continue;
		}
		if (rule.tintOnly && coloured(p, 0))
			continue;
		bool ready = true;
		for (int c = 0; c < Reactions::MAX_CATALYSTS && ready; c++)
			if (int count = rule.catalysts[c].count)
			{
				auto *catalysts = Reactions::Catalysts(rule, c);
				ready = std::any_of(around, around + n, [&](int j) {
					return std::any_of(catalysts, catalysts + count, [&](Reactions::Species s) { return s.type == parts[j].type; });
				});
			}
		if (ready && !rulesOut(rule, p.temp, p.temp))
			return true;
	}
#endif
	return false;
}

// Whether a particle that has been quiet for a while may stop being updated: nothing about it or its
// surroundings would change it by itself
bool Simulation::SleepAllowed(int i)
{
	auto &st = *sleep;
	auto &p = parts[i];
	int t = p.type;
	auto &s = st.types[t];
	auto &e = elements[t];
	if (!s.allowed)
		return false;
	int x = (int)(p.x + 0.5f), y = (int)(p.y + 0.5f);
	if (x < CELL + 2 || y < CELL + 2 || x >= XRES - CELL - 2 || y >= YRES - CELL - 2)
	{
		if (x < CELL || y < CELL || x >= XRES - CELL || y >= YRES - CELL)
			return false;
	}
	if (ID(pmap[y][x]) != i || pmap_count[y][x] != 1 || bmap[y / CELL][x / CELL])
		return false;
	if ((p.flags & ~FLAG_STAGNANT) || (p.life > 0 && (e.Properties & PROP_LIFE_DEC)) || (e.Properties & (PROP_LIFE_KILL | PROP_LIFE_KILL_DEC)))
		return false;
	// something that can fall must have been stopped by what is below it
	if (!s.still)
	{
		if (gravityMode == 1 || (s.liquid && gravityMode != 0) || !(p.flags & FLAG_STAGNANT))
			return false;
	}
	else if (p.vx || p.vy)
		return false;
	// temperature transitions about to happen (they wait for the random heat step)
	float melts = e.HighTemperature;
	if (t == PT_ICEI)
	{
		// melts when what it is made of does
		int low = elements[p.ctype].LowTemperatureTransition;
		melts = std::max(melts, low == PT_ICEI || low == PT_SNOW ? elements[p.ctype].LowTemperature : 273.15f);
	}
	if (e.HighTemperatureTransition > -1 && p.temp >= melts - 0.5f)
		return false;
	if (e.LowTemperatureTransition > -1 && p.temp < e.LowTemperature + 0.5f)
		return false;
	if (p.temp > s.maxTemp || (s.calm && !s.calm(*this, p)))
		return false;
	bool conducts = !IsHeatInsulator(p);
	if (conducts && aheat_enable && !(e.Properties & PROP_NOAMBHEAT) && std::abs(hv[y / CELL][x / CELL] - p.temp) > 0.01f)
		return false;
	auto &limits = st.print[i];
	limits.minTemp = s.minHeat;
	limits.maxTemp = s.maxHeat;
	limits.minPressure = s.minPressure;
	limits.maxPressure = s.maxPressure;
	if (SleepReacts(i, limits))
		return false;
	const char *reacts = &st.reacts[t * PT_NUM];
	for (int ry = -2; ry <= 2; ry++)
		for (int rx = -2; rx <= 2; rx++)
		{
			int r = pmap[y + ry][x + rx];
			if (!r)
				continue;
			auto &q = parts[ID(r)];
			if (reacts[TYP(r)])
				return false;
			if (std::max(std::abs(rx), std::abs(ry)) < 2 && conducts && !IsHeatInsulator(q) && !s.heats && std::abs(q.temp - p.temp) > SLEEP_TEMP)
				return false;
		}
	if (!s.still && gravityMode == 0)
	{
		// each frame tries a random side: look at both, rather than trust that it was unlucky many times
		for (int rx = -1; rx <= 1; rx++)
			if (eval_move(t, x + rx, y + 1, nullptr))
				return false;
		if (s.liquid)
			for (int side = -1; side <= 1; side += 2)
				for (int j = x + side; j >= 0 && j < XRES && std::abs(j - x) <= 30; j += side)
				{
					int at = TYP(pmap[y][j]), below = TYP(pmap[y + 1][j]);
					if ((below != t && eval_move(t, j, y + 1, nullptr)) || (at != t && eval_move(t, j, y, nullptr)))
						return false;
					if (at != t || bmap[y / CELL][j / CELL])
						break;
				}
	}
	if (s.liquid && conducts && !s.heats)
	{
		// warm liquid rises
		int r = pmap[y - 2][x];
		if (TYP(r) == t && parts[ID(r)].temp < p.temp - SLEEP_TEMP)
			return false;
	}
	return true;
}

// The range of air in which the sleepers of a cell stay asleep, and what they do to the air each frame
void Simulation::SleepCell(int cx, int cy)
{
	auto &st = *sleep;
	int c = cy * (XRES / CELL) + cx;
	float pvLo = -FOREVER, pvHi = FOREVER, vxLo = -FOREVER, vxHi = FOREVER, vyLo = -FOREVER, vyHi = FOREVER;
	float mul = 1, addX = 0, addY = 0, hot = 0;
	bool blocks = false;
	int sleepers = 0, conductors = 0;
	float temps = 0, boil = -FOREVER;
	float airX = vx[cy][cx], airY = vy[cy][cx];
	for (int y = cy * CELL; y < cy * CELL + CELL; y++)
		for (int x = cx * CELL; x < cx * CELL + CELL; x++)
		{
			if (!st.IsAsleep(x, y))
				continue;
			auto &p = parts[st.sleeper[y * XRES + x]];
			int t = p.type;
			auto &s = st.types[t];
			auto &e = elements[t];
			sleepers++;
			hot += e.HotAir;
			if (!IsHeatInsulator(p) && !(e.Properties & PROP_NOAMBHEAT))
			{
				conductors++;
				temps += p.temp;
			}
			mul *= s.airMul;
			addX = addX * s.airMul + s.airAddX;
			addY = addY * s.airMul + s.airAddY;
			auto &limits = st.print[st.sleeper[y * XRES + x]];
			pvLo = std::max(pvLo, limits.minPressure);
			pvHi = std::min(pvHi, limits.maxPressure);
			if (e.HighTemperatureTransition > -1 && (e.Properties & TYPE_LIQUID)) // boils sooner at low pressure
			{
				boil = std::max(boil, p.temp + 1.0f);
				pvLo = std::max(pvLo, (p.temp + 1.0f - e.HighTemperature) / 2.0f + 0.1f);
			}
			if (t == PT_GLAS)
			{
				// shatters when the pressure jumps by a quarter; it has to be awake to notice
				pvLo = std::max(pvLo, p.tmp3 / 64.0f - 0.06f);
				pvHi = std::min(pvHi, p.tmp3 / 64.0f + 0.08f);
			}
			else if (t == PT_QRTZ)
			{
				// likewise, for a jump that depends on the temperature (5 at room temperature)
				float jump = std::min(0.25f, p.temp * 1.0666f / 64.0f * 0.1f);
				pvLo = std::max(pvLo, p.tmp3 / 64.0f - jump);
				pvHi = std::min(pvHi, p.tmp3 / 64.0f + jump);
			}
			else if (t == PT_TTAN)
			{
				int nt = 0, same = 0;
				for (int ry = -1; ry <= 1; ry++)
					for (int rx = -1; rx <= 1; rx++)
						if (rx || ry)
						{
							int rt = TYP(pmap[y + ry][x + rx]);
							nt += rt != PT_TTAN;
							same += (!rx != !ry) && rt == PT_TTAN;
						}
				blocks = blocks || nt <= 2 || p.tmp || (nt <= 6 && same >= 2);
			}
			if (!s.still && e.Advection > 0)
			{
				// locked in on every side, only a push of a whole pixel per frame could matter; at an edge, a
				// change of wind can send it off
				bool locked = true;
				for (int ry = -1; ry <= 1 && locked; ry++)
					for (int rx = -1; rx <= 1 && locked; rx++)
						if (rx || ry)
						{
							int rt = TYP(pmap[y + ry][x + rx]);
							if (!rt || can_move[t][rt])
								locked = false;
						}
				float reach = (locked ? 0.8f : 0.02f) / e.Advection;
				float midX = locked ? 0 : airX, midY = locked ? 0 : airY;
				vxLo = std::max(vxLo, midX - reach);
				vxHi = std::min(vxHi, midX + reach);
				vyLo = std::max(vyLo, midY - reach);
				vyHi = std::min(vyHi, midY + reach);
			}
		}
	st.pvLo[c] = pvLo;
	st.pvHi[c] = pvHi;
	st.vxLo[c] = vxLo;
	st.vxHi[c] = vxHi;
	st.vyLo[c] = vyLo;
	st.vyHi[c] = vyHi;
	st.cellMul[c] = mul;
	st.cellAddX[c] = addX;
	st.cellAddY[c] = addY;
	st.cellSleepers[c] = sleepers;
	st.cellHot[c] = hot;
	st.cellTemp[c] = conductors ? temps / conductors : -1.0f;
	st.cellBoil[c] = boil;
	if (hot)
		__atomic_store_n(&st.anyHot, true, __ATOMIC_RELAXED); // (several cells at a time)
	st.cellBlocksAir[c] = blocks;
}

// The sleepers next to (x, y) that come after particle i in the particle loop are updated this frame
void Simulation::WakeAround(int i, int x, int y)
{
	for (int ny = y - 1; ny <= y + 1; ny++)
		for (int nx = x - 1; nx <= x + 1; nx++)
			if (sleep->IsAsleep(nx, ny))
			{
				int j = sleep->sleeper[ny * XRES + nx];
				if (j <= i || (sleepAwake[j >> 6] >> (j & 63) & 1))
					continue;
				if (turboThread)
					turboThread->woken.push_back(j);
				else
					sleepAwake[j >> 6] |= uint64_t(1) << (j & 63);
			}
}

// Everyone awake: sleeping is off, or what the sleepers settled under has changed
void Simulation::SleepWakeAll()
{
	auto &st = *sleep;
	std::fill(st.asleep.begin(), st.asleep.end(), 0);
	std::fill(st.asleepLiquid.begin(), st.asleepLiquid.end(), 0);
	std::fill(st.asleepCold.begin(), st.asleepCold.end(), 0);
	std::fill(st.heated.begin(), st.heated.end(), 0);
	std::fill(st.awake.begin(), st.awake.end(), 0);
	std::fill(st.quiet.begin(), st.quiet.end(), 0);
	std::fill(st.cellSleepers.begin(), st.cellSleepers.end(), 0);
	std::fill(st.cellMul.begin(), st.cellMul.end(), 1.0f);
	std::fill(st.cellAddX.begin(), st.cellAddX.end(), 0.0f);
	std::fill(st.cellAddY.begin(), st.cellAddY.end(), 0.0f);
	std::fill(st.cellHot.begin(), st.cellHot.end(), 0.0f);
	st.anyHot = false;
	std::fill(st.cellBlocksAir.begin(), st.cellBlocksAir.end(), 0);
	std::fill(st.pvLo.begin(), st.pvLo.end(), -FOREVER);
	std::fill(st.vxLo.begin(), st.vxLo.end(), -FOREVER);
	std::fill(st.vyLo.begin(), st.vyLo.end(), -FOREVER);
	std::fill(st.pvHi.begin(), st.pvHi.end(), FOREVER);
	std::fill(st.vxHi.begin(), st.vxHi.end(), FOREVER);
	std::fill(st.vyHi.begin(), st.vyHi.end(), FOREVER);
	std::fill(st.cellDirty.begin(), st.cellDirty.end(), 0);
	st.asleepCount = 0;
	for (int i = 0; i <= parts_lastActiveIndex; i++)
		if (parts[i].type)
			st.awake[i >> 6] |= uint64_t(1) << (i & 63);
}

// Turbo mode's RecalcFreeParticles. Returns false when turbo mode is off (nothing done).
bool Simulation::SleepFrameStart(bool do_life_dec)
{
	if (!turboThreads)
	{
		if (sleep)
		{
			delete sleep;
			sleep = nullptr;
			sleepAwake = sleepChanged = sleepHeated = sleepAsleep = nullptr;
			sleepNoting = false;
		}
		return false;
	}
	const int cw = XRES / CELL, ch = YRES / CELL, words = (XRES + 63) / 64;
	if (!sleep)
	{
		sleep = new SleepState();
		auto &st = *sleep;
		st.rowWords = words;
		for (auto *bits : { &st.asleep, &st.asleepLiquid, &st.asleepCold, &st.tempShows, &st.heated, &st.warm, &st.changed, &st.wake, &st.stir, &st.scratch, &st.scratch2, &st.fresh })
			bits->assign(size_t(words) * YRES, 0);
		st.used.assign(size_t(words) * YRES, 1);
		st.visitors.resize(8);
		st.awake.assign((NPART + 63) / 64 + 1, 0);
		st.quiet.assign(NPART, 0);
		st.sleeper.assign(NPART, 0);
		st.print.assign(NPART, {});
		for (auto *cells : { &st.pvLo, &st.pvHi, &st.vxLo, &st.vxHi, &st.vyLo, &st.vyHi, &st.cellMul, &st.cellAddX, &st.cellAddY, &st.cellHot, &st.cellTemp, &st.cellBoil })
			cells->assign(cw * ch, 0);
		for (auto *cells : { &st.cellDirty, &st.cellSleepers, &st.cellBlocksAir })
			cells->assign(cw * ch, 0);
		st.oldBmap.assign(cw * ch, 0);
		sleepAwake = st.awake.data();
		sleepChanged = st.changed.data();
		sleepAsleep = st.asleep.data();
		sleepHeated = st.heated.data();
		sleepRowWords = words;
	}
	auto &st = *sleep;
	st.running = !sys_pause || framerender;
	if (st.running && st.valid && ++st.tried >= SLEEP_TRY && st.asleepCount < st.awakeCount / 16)
		st.pause = SLEEP_PAUSE;
	bool canSleep = !st.pause && SleepUsable();
	if (st.pause && st.running)
		st.pause--;
	if (!canSleep && !st.valid && !sleepNoting && st.allAwake)
	{
		// as in the last frame: nobody sleeps, nothing is noted
		SleepFullRecalc(do_life_dec);
		st.outside = false;
		st.awakeCount = NUM_PARTS;
		return true;
	}
	bool sameWorld = st.valid && canSleep && st.edgeMode == edgeMode && st.gravityMode == gravityMode &&
		st.customGravityX == customGravityX && st.customGravityY == customGravityY;
	if (!sameWorld)
	{
		// start over, everyone awake
		if (canSleep)
			SleepTypes();
		SleepFullRecalc(do_life_dec);
		SleepWakeAll();
		sleepNoting = canSleep;
		st.allAwake = !canSleep;
		if (!canSleep)
			std::fill(st.awake.begin(), st.awake.end(), ~uint64_t(0)); // particles made later on too
		st.tried = 0;
		st.heatBackwards = false;
		std::fill(st.changed.begin(), st.changed.end(), 0);
		std::copy(bmap.Data(), bmap.Data() + cw * ch, st.oldBmap.begin());
		st.edgeMode = edgeMode;
		st.gravityMode = gravityMode;
		st.customGravityX = customGravityX;
		st.customGravityY = customGravityY;
		st.valid = canSleep && st.running; // (the first frame is one that runs, so that a pause before it makes no difference)
		st.outside = st.settledView = false;
		st.awakeCount = NUM_PARTS;
		return true;
	}

	bool watch = st.outside;
	st.outside = false;
	for (int t : st.farTypes)
		watch = watch || elementCount[t] > 0;

	// body(from, to) over parts of [0, n), at the same time if there are threads
	auto inParts = [this](int n, const std::function<void(int, int)> &body) {
		if (turboThreads > 1 && n >= 64)
			TurboRows(n, body);
		else
			body(0, n);
	};
	auto note = [&](int x, int y) {
		st.changed[y * words + (x >> 6)] |= uint64_t(1) << (x & 63);
	};
	// 1. What was disturbed, and wakes: anything next to a change, liquids within their search distance of it
	if (st.asleepCount)
	{
		if (watch)
			SleepWatch();
		if (memcmp(bmap.Data(), st.oldBmap.data(), cw * ch) || st.hadEmap)
			for (int c = 0; c < cw * ch; c++)
				if (bmap.Data()[c] != st.oldBmap[c] || (emap.Data()[c] && bmap.Data()[c]))
					for (int y = std::max(0, c / cw * CELL - CELL); y < std::min(YRES, c / cw * CELL + 2 * CELL); y++)
						for (int x = std::max(0, c % cw * CELL - CELL); x < std::min(XRES, c % cw * CELL + 2 * CELL); x++)
							note(x, y);
	}
	std::copy(bmap.Data(), bmap.Data() + cw * ch, st.oldBmap.begin());
	st.hadEmap = false;
	for (int c = 0; c < cw * ch; c++)
		st.hadEmap = st.hadEmap || emap.Data()[c];

	std::fill(st.wake.begin(), st.wake.end(), 0);
	Spread(st.changed, st.wake, st.scratch, words, 1, 1);
	if (st.asleepCount)
		// the shape around a sleeper decides how much wind it bears
		for (int cy = 0; cy < ch; cy++)
			for (int w = 0; w < words; w++)
			{
				uint64_t bits = 0;
				for (int y = cy * CELL; y < cy * CELL + CELL; y++)
					bits |= st.wake[y * words + w];
				for (int cx = w * 64 / CELL; bits && cx < cw; cx++, bits >>= CELL)
					if (bits & ((1 << CELL) - 1))
						st.cellDirty[cy * cw + cx] = 1;
			}
	std::vector<uint64_t> &wide = st.scratch2;
	std::fill(wide.begin(), wide.end(), 0);
	Spread(st.changed, wide, st.scratch, words, 32, 2);
	for (size_t w = 0; w < st.wake.size(); w++)
		st.wake[w] |= (wide[w] & st.asleepLiquid[w]) | (st.heated[w] & (aheat_enable ? st.asleep[w] : st.asleepCold[w]));
	// cells whose air left the range their sleepers can bear
	if (st.asleepCount && aheat_enable)
		for (int c = 0; c < cw * ch; c++)
			if (st.cellTemp[c] >= 0 && st.cellSleepers[c] && std::abs(hv[0][c] - st.cellTemp[c]) > 0.05f)
				for (int y = c / cw * CELL; y < c / cw * CELL + CELL; y++)
					st.wake[y * words + (c % cw * CELL >> 6)] |= uint64_t(15) << (c % cw * CELL & 63);
	if (st.asleepCount)
	{
		const float *p = pv[0], *u = vx[0], *v = vy[0];
		for (int cy = 0; cy < ch; cy++)
		{
			int out = 0;
			for (int c = cy * cw; c < cy * cw + cw; c++)
				out |= (p[c] < st.pvLo[c]) | (p[c] > st.pvHi[c]) | (u[c] < st.vxLo[c]) | (u[c] > st.vxHi[c]) | (v[c] < st.vyLo[c]) | (v[c] > st.vyHi[c]);
			if (!out)
				continue;
			for (int cx = 0; cx < cw; cx++)
			{
				int c = cy * cw + cx;
				if ((p[c] < st.pvLo[c]) || (p[c] > st.pvHi[c]) || (u[c] < st.vxLo[c]) || (u[c] > st.vxHi[c]) || (v[c] < st.vyLo[c]) || (v[c] > st.vyHi[c]))
					for (int y = cy * CELL; y < cy * CELL + CELL; y++)
						st.wake[y * words + (cx * CELL >> 6)] |= uint64_t(15) << (cx * CELL & 63);
			}
		}
	}

	// 2. Wake them
	auto markCell = [&](int x, int y) {
		st.cellDirty[(y / CELL) * cw + x / CELL] = 1;
	};
	auto wakeBits = [&](int y, int w, uint64_t bits) {
		st.asleep[y * words + w] &= ~bits;
		st.asleepLiquid[y * words + w] &= ~bits;
		st.asleepCold[y * words + w] &= ~bits;
		ForBits(bits, [&](int b) {
			int x = w * 64 + b;
			markCell(x, y);
			int i = st.sleeper[y * XRES + x];
			st.awake[i >> 6] |= uint64_t(1) << (i & 63);
			st.quiet[i] = 0;
		});
	};
	if (st.asleepCount)
		for (int y = 0; y < YRES; y++)
			for (int w = 0; w < words; w++)
			{
				if (uint64_t bits = st.asleep[y * words + w] & st.wake[y * words + w])
					wakeBits(y, w, bits);
			}

	// where the maps need clearing: anywhere if something may have written to them without saying so
	for (size_t w = 0; w < st.used.size(); w++)
		st.used[w] |= watch || st.changed[w];
	st.hadLight = st.hadLight || watch;
	for (int t : st.energyTypes)
		st.hadLight = st.hadLight || elementCount[t] != 0;

	std::fill(st.changed.begin(), st.changed.end(), 0); // from here on: for the next frame

	// 3. The particle maps, and what every particle awake needs at the start of a frame
	std::fill(st.stir.begin(), st.stir.end(), 0);
	st.candidates.clear();
	for (auto &v : st.visitors)
	{
		v.stirring.clear();
		v.atop.clear();
		v.candidates.clear();
		v.awake = 0;
	}
	if (elementRecount || st.asleepCount < st.awakeCount)
	{
		st.visiting = true;
		SleepFullRecalc(do_life_dec);
		st.visiting = false;
	}
	else
		SleepPlace(do_life_dec);
	int awakeCount = 0;
	for (auto &v : st.visitors)
	{
		awakeCount += v.awake;
		for (int at : v.stirring)
			st.stir[at / XRES * words + (at % XRES >> 6)] |= uint64_t(1) << (at % XRES & 63);
		for (int at : v.atop)
			st.changed[at / XRES * words + (at % XRES >> 6)] |= uint64_t(1) << (at % XRES & 63); // wakes the one below
		for (int i : v.candidates)
			if (int(st.candidates.size()) < SLEEP_PER_FRAME)
				st.candidates.push_back(i);
	}

	// 4. Nothing sleeps within reach of a particle that acts on its neighbours by itself
	std::vector<uint64_t> &near = st.scratch2;
	std::fill(near.begin(), near.end(), 0);
	Spread(st.stir, near, st.scratch, words, 2, 2);
	for (size_t w = 0; w < near.size(); w++)
		if (uint64_t bits = near[w] & st.asleep[w])
		{
			awakeCount += __builtin_popcountll(bits);
			wakeBits(int(w) / words, int(w) % words, bits);
		}

	// 5. Those that have been quiet for long enough fall asleep
	st.settled.resize(st.candidates.size());
	inParts(int(st.candidates.size()), [&](int from, int to) {
		for (int k = from; k < to; k++)
		{
			int i = st.candidates[k];
			auto &p = parts[i];
			int x = (int)(p.x + 0.5f), y = (int)(p.y + 0.5f);
			st.settled[k] = !(near[y * words + (x >> 6)] >> (x & 63) & 1) && SleepAllowed(i);
			if (st.settled[k])
				st.print[i].print = Fingerprint(p);
		}
	});
	for (size_t k = 0; k < st.candidates.size(); k++)
	{
		int i = st.candidates[k];
		auto &p = parts[i];
		int x = (int)(p.x + 0.5f), y = (int)(p.y + 0.5f);
		int w = y * words + (x >> 6);
		uint64_t bit = uint64_t(1) << (x & 63);
		if (!st.settled[k])
		{
			st.quiet[i] = 0; // look again in a while
			continue;
		}
		st.asleep[w] |= bit;
		st.fresh[w] |= bit;
		st.sleeper[y * XRES + x] = i;
		if (st.types[p.type].liquid)
			st.asleepLiquid[w] |= bit;
		if (st.types[p.type].heats)
			st.heated[w] |= bit; // there may be heat flowing already
		else
			st.asleepCold[w] |= bit;
		if (st.types[p.type].tempShows)
			st.tempShows[w] |= bit;
		else
			st.tempShows[w] &= ~bit;
		st.awake[i >> 6] &= ~(uint64_t(1) << (i & 63));
		st.print[i].temp = p.temp;
		markCell(x, y);
		awakeCount--;
	}

	// 6. Cells whose sleepers changed
	int asleep = 0;
	for (uint64_t bits : st.asleep)
		asleep += __builtin_popcountll(bits);
	st.asleepCount = asleep;
	st.awakeCount = awakeCount;
	inParts(ch, [&](int from, int to) {
		for (int cy = from; cy < to; cy++)
		{
			uint64_t rows[(XRES_MAX + 63) / 64] = {}; // columns with a sleeper in this row of cells
			for (int y = cy * CELL; y < cy * CELL + CELL; y++)
				for (int w = 0; w < words; w++)
					rows[w] |= st.asleep[y * words + w];
			for (int cx = 0; cx < cw; cx++)
			{
				int c = cy * cw + cx;
				if (!st.cellDirty[c])
					continue;
				st.cellDirty[c] = 0;
				if (st.cellSleepers[c] || (rows[cx * CELL >> 6] >> (cx * CELL & 63) & ((1 << CELL) - 1)))
					SleepCell(cx, cy);
			}
		}
	});
	NUM_PARTS = asleep + awakeCount;
	st.settledView = asleep > 0;
	return true;
}

// The usual rebuild of the maps from every particle; the sleepers land where they already are
void Simulation::SleepFullRecalc(bool do_life_dec)
{
	bool valid = sleep->valid;
	int pause = sleep->pause;
	if (sleep->visiting && turboThreads == 1)
	{
		TurboRecalc(do_life_dec); // RecalcFreeParticles doesn't visit
	}
	else if (!(turboThreads > 1 && TurboRecalc(do_life_dec)))
		RecalcFreeParticles(do_life_dec);
	sleep->valid = valid;
	sleep->pause = pause;
	std::fill(sleep->used.begin(), sleep->used.end(), 1);
	sleep->hadLight = true;
}

// The maps from the particles awake; the sleepers' pixels stay as they are. The same as RecalcFreeParticles for
// each particle, except that the free list is left as it is (kill_part and create_part keep it).
void Simulation::SleepPlace(bool do_life_dec)
{
	auto &st = *sleep;
	const int words = st.rowWords;
	for (int y = 0; y < YRES; y++)
		for (int w = 0; w < words; w++)
		{
			if (!st.used[y * words + w])
				continue;
			st.used[y * words + w] = 0;
			uint64_t keep = st.asleep[y * words + w];
			int x0 = w * 64, n = std::min(64, XRES - x0);
			int *row = pmap[y] + x0;
			unsigned int *count = pmap_count[y] + x0;
			if (!keep)
			{
				std::fill(row, row + n, 0);
				std::fill(count, count + n, 0u);
			}
			else if (keep != ~uint64_t(0))
				ForBits(n == 64 ? ~keep : ~keep & ((uint64_t(1) << n) - 1), [&](int b) {
					row[b] = 0;
					count[b] = 0;
				});
		}
	if (st.hadLight)
		photons.Clear();
	st.hadLight = false;
	bool lifeDec = do_life_dec && (!sys_pause || framerender);
	for (int k = 0; k <= parts_lastActiveIndex >> 6; k++)
		ForBits(st.awake[k], [&](int b) {
			int i = k * 64 + b;
			int t = parts[i].type;
			if (!t)
			{
				st.awake[k] &= ~(uint64_t(1) << b);
				return;
			}
			int x = (int)(parts[i].x + 0.5f), y = (int)(parts[i].y + 0.5f);
			bool inBounds = x >= 0 && y >= 0 && x < XRES && y < YRES;
			unsigned int props = elements[t].Properties;
			if (inBounds)
			{
				st.Visit(st.visitors[0], i, t, x, y);
				if (props & TYPE_ENERGY)
				{
					photons[y][x] = PMAP(i, t);
					st.hadLight = true;
				}
				else
				{
					st.used[y * words + (x >> 6)] = 1;
					if (!pmap[y][x] || (t != PT_INVIS && t != PT_FILT && t != PT_PINV && t != PT_PFLT))
						pmap[y][x] = PMAP(i, t);
					if (t != PT_THDR && t != PT_EMBR && t != PT_FIGH && t != PT_PLSM && t != PT_FILL &&
						t != PT_SPDR && t != PT_BIRD && t != PT_ANT && t != PT_BEE && t != PT_FISH && t != PT_HAIR)
						pmap_count[y][x]++;
				}
			}
			if (!lifeDec)
				return;
			if (t < 0 || t >= PT_NUM || !elements[t].Enabled)
			{
				kill_part(i);
				return;
			}
			if (!(props & (PROP_LIFE_DEC | PROP_LIFE_KILL)))
				return;
			bool stasis = inBounds && bmap[y / CELL][x / CELL] == WL_STASIS && emap[y / CELL][x / CELL] < 8;
			if (parts[i].life > 0 && (props & PROP_LIFE_DEC) && !stasis)
			{
				parts[i].life--;
				if (parts[i].life <= 0 && (props & (PROP_LIFE_KILL_DEC | PROP_LIFE_KILL)))
					kill_part(i);
			}
			else if (parts[i].life <= 0 && (props & PROP_LIFE_KILL) && !stasis)
				kill_part(i);
		});
}

// Compares every sleeper with its fingerprint: something changed it without saying so
void Simulation::SleepWatch()
{
	auto &st = *sleep;
	auto rows = [&](int y0, int y1) {
		for (int y = y0; y < y1; y++)
			for (int w = 0; w < st.rowWords; w++)
				ForBits(st.asleep[y * st.rowWords + w], [&](int b) {
					int x = w * 64 + b;
					int i = st.sleeper[y * XRES + x];
					bool heated = st.heated[y * st.rowWords + w] >> b & 1;
					if (Fingerprint(parts[i]) != st.print[i].print || (!heated && std::abs(parts[i].temp - st.print[i].temp) > 0.01f))
						st.changed[y * st.rowWords + w] |= uint64_t(1) << b;
				});
	};
	if (turboThreads > 1)
		TurboRows(YRES, rows);
	else
		rows(0, YRES);
}

// Fields that act on every particle at once, and old settings, keep everyone awake
bool Simulation::SleepUsable() const
{
	// (a stasis field holds on to whatever is in it)
	const float *hold = &stasis->strength[0][0];
	for (int k = 0; k < (XRES / STASIS_CELL) * (YRES / STASIS_CELL); k++)
		if (hold[k])
			return false;
	return sleepEnabled && !legacy_enable && !water_equal_test && !anyTimeDilation && !emfield->isEnabled && !stressField->enabled &&
		!grav->IsEnabled();
}

int Simulation::SleepingCount() const
{
	return sleep && sleep->valid ? sleep->asleepCount : 0;
}

// Particles asleep slow the air down as they do awake
void Simulation::SleepAir()
{
	if (!sleep || !sleep->valid || !sleep->asleepCount)
		return;
	auto &st = *sleep;
	const int n = (XRES / CELL) * (YRES / CELL);
	float *u = vx[0], *v = vy[0];
	const float *mul = st.cellMul.data(), *addX = st.cellAddX.data(), *addY = st.cellAddY.data();
	for (int c = 0; c < n; c++)
	{
		u[c] = u[c] * mul[c] + addX[c];
		v[c] = v[c] * mul[c] + addY[c];
	}
	if (st.anyHot)
	{
		const int cw = XRES / CELL, ch = YRES / CELL;
		for (int y = 0; y < ch; y++)
			for (int x = 0; x < cw; x++)
				if (float hot = st.cellHot[y * cw + x])
				{
					pv[y][x] += hot;
					if (y + 1 < ch)
						pv[y + 1][x] += hot;
					if (x + 1 < cw)
						pv[y][x + 1] += hot;
					if (x + 1 < cw && y + 1 < ch)
						pv[y + 1][x + 1] += hot;
				}
	}
}

// The heat flowing through the particles asleep, as the particle loop does it. Bands of rows at a time, even ones
// first, so that two that run at the same time never touch the same rows.
void Simulation::SleepHeat()
{
	if (!sleep || !sleep->valid || !sleep->asleepCount || aheat_enable)
		return;
	auto &st = *sleep;
	bool any = false;
	for (size_t w = 0; w < st.warm.size(); w++)
	{
		st.warm[w] = st.heated[w] & st.asleep[w] & ~st.asleepCold[w];
		any = any || st.warm[w];
	}
	std::fill(st.heated.begin(), st.heated.end(), 0);
	if (!any)
		return;
	const unsigned int seed = RNG::Ref().gen();
	constexpr int BAND = 12;
	const int bands = (YRES + BAND - 1) / BAND;
	st.heatBackwards = !st.heatBackwards; // in-place sharing carries heat a little further the way it goes
	for (int odd = 0; odd < 2; odd++)
	{
		auto body = [&](int from, int to) {
			for (int half = from; half < to; half++)
			{
				int band = half * 2 + odd;
				if (band >= bands)
					break;
				RNG rng;
				rng.SeedWell(seed, (unsigned int)band);
				int y0 = band * BAND, y1 = std::min(YRES, y0 + BAND);
				for (int y = y0; y < y1; y++)
					SleepHeatRow(st.heatBackwards ? y1 - 1 - (y - y0) : y, rng);
			}
		};
		if (turboThreads > 1)
			TurboRows((bands + 1) / 2, body);
		else
			body(0, (bands + 1) / 2);
	}
}

void Simulation::SleepHeatRow(int y, RNG &rng)
{
	auto &st = *sleep;
	const QuickType *types = quickTypes.data();
	// how much heat a particle holds, 0 if it takes none
	auto capacityOf = [&](const Particle &q) {
		auto &type = types[q.type];
		if (type.heat == QuickType::ORDINARY)
			return type.heatCapacity;
		return type.heat == QuickType::INSULATES || IsHeatInsulator(q) ? 0.0f : HeatCapacityOf(q);
	};
	auto one = [&](int x) {
		int i = st.sleeper[y * XRES + x];
		auto &p = parts[i];
		auto &s = st.types[p.type];
		float capacity = capacityOf(p);
		if (!capacity)
			return;
		auto &print = st.print[i];
		if (p.temp > print.maxTemp || p.temp < print.minTemp)
		{
			// something may happen to it: it wakes in the next frame (NoteChanged isn't for several threads)
			st.changed[y * st.rowWords + (x >> 6)] |= uint64_t(1) << (x & 63);
			return;
		}
		print.temp = p.temp;
		if (s.liquid)
		{
			const int c = (y / CELL) * (XRES / CELL) + x / CELL;
			if (p.temp > st.cellBoil[c])
				st.cellDirty[c] = 1;
			int r = pmap[y - 2][x];
			if (TYP(r) == p.type && parts[ID(r)].temp < p.temp)
			{
				if (p.temp > parts[ID(r)].temp + SLEEP_TEMP)
				{
					NoteHeat(x, y, 1);
					NoteHeat(x, y - 2, 1);
				}
				std::swap(p.temp, parts[ID(r)].temp);
			}
		}
		if (!rng.chance(int(elements[p.type].HeatConduct), 250))
		{
			NoteHeat(x, y, 0); // another time
			return;
		}
		Particle *with[8];
		int n = 0;
		float heat = p.temp * capacity, low = p.temp, high = p.temp;
		for (int ry = -1; ry <= 1; ry++)
			for (int rx = -1; rx <= 1; rx++)
				if (int r = (rx || ry) ? pmap[y + ry][x + rx] : 0)
				{
					auto &q = parts[ID(r)];
					float hc = capacityOf(q);
					if (!hc)
						continue;
					capacity += hc;
					heat += q.temp * hc;
					low = std::min(low, q.temp);
					high = std::max(high, q.temp);
					with[n++] = &q;
				}
		float shared = std::clamp(heat / capacity, float(MIN_TEMP), float(MAX_TEMP));
		p.temp = shared;
		for (int k = 0; k < n; k++)
			with[k]->temp = shared;
		if (std::max(high - shared, shared - low) > SLEEP_TEMP)
			NoteHeat(x, y, 2);
	};
	const uint64_t *row = &st.warm[y * st.rowWords];
	if (!st.heatBackwards)
		for (int w = 0; w < st.rowWords; w++)
			ForBits(row[w], [&](int b) { one(w * 64 + b); });
	else
		for (int w = st.rowWords - 1; w >= 0; w--)
			for (uint64_t bits = row[w]; bits; )
			{
				int b = 63 - __builtin_clzll(bits);
				bits &= ~(uint64_t(1) << b);
				one(w * 64 + b);
			}
}

// Titanium asleep still stops the air
void Simulation::SleepBlockAir()
{
	if (!sleep || !sleep->valid || !sleep->asleepCount)
		return;
	auto &st = *sleep;
	const int n = (XRES / CELL) * (YRES / CELL);
	for (int c = 0; c < n; c++)
		if (st.cellBlocksAir[c])
		{
			air->bmap_blockair.Data()[c] = 1;
			air->bmap_blockairh.Data()[c] = 0x8;
		}
}

// Elements with an update function that acts only within 2 pixels: read and checked (or no farther than their
// loops over neighbours go). While anything else exists, every sleeper is watched (SleepWatch).
bool Simulation::SleepLocalUpdate(const ByteString &id)
{
	static const std::vector<ByteString> local = {
		"DEFAULT_PT_FIRE", "DEFAULT_PT_PLSM", "DEFAULT_PT_LAVA", "DEFAULT_PT_HFLM", "DEFAULT_PT_WTRV", "DEFAULT_PT_ICEI", "DEFAULT_PT_SNOW",
		"DEFAULT_PT_COAL", "DEFAULT_PT_BCOL", "DEFAULT_PT_PLNT", "DEFAULT_PT_CO2", "DEFAULT_PT_NBLE",
		"DEFAULT_PT_BTRY", "DEFAULT_PT_SWCH", "DEFAULT_PT_CLNE",
		"DEFAULT_PT_MGNT", // Element_MGNT_fields reaches farther, and notes what it changes
		// a spark acts within 2 pixels on these; what else it can be on, or set off, is in farAlways
		"DEFAULT_PT_SPRK",
	};
	return std::find(local.begin(), local.end(), id) != local.end();
}

// For tests: updates every sleeper after all, notes the ones that then moved or changed, and puts everything back.
// Returns how many sleepers there were.
int Simulation::SleepAudit(std::vector<int> &wrongByType)
{
	if (!sleep || !sleep->valid || !sleep->asleepCount)
		return 0;
	auto &st = *sleep;
	std::vector<int> list;
	for (int y = 0; y < YRES; y++)
		for (int w = 0; w < st.rowWords; w++)
			ForBits(st.asleep[y * st.rowWords + w], [&](int b) { list.push_back(st.sleeper[y * XRES + w * 64 + b]); });
	const int cells = (XRES / CELL) * (YRES / CELL), pixels = XRES * YRES;
	auto oldParts = partsStorage;
	std::vector<int> oldPmap(pmap.Data(), pmap.Data() + pixels), oldPhotons(photons.Data(), photons.Data() + pixels);
	std::vector<float> oldPv(pv[0], pv[0] + cells), oldVx(vx[0], vx[0] + cells), oldVy(vy[0], vy[0] + cells), oldHv(hv[0], hv[0] + cells);
	std::vector<int> oldCount(elementCount, elementCount + PT_NUM);
	auto oldChanged = st.changed, oldAwake = st.awake, oldHeated = st.heated;
	int oldFree = pfree, oldLast = parts_lastActiveIndex;
	// each on its own, with the air as the sleepers found it
	for (int i : list)
	{
		int c = (int)(parts[i].y + 0.5f) / CELL * (XRES / CELL) + (int)(parts[i].x + 0.5f) / CELL;
		UpdateParticleLoop<5>(0, 0, &i);
		vx[0][c] = oldVx[c];
		vy[0][c] = oldVy[c];
		auto &a = oldParts[i], &b = parts[i];
		auto &s = st.types[a.type];
		// (one that left the temperatures it may sleep at wakes in the next frame)
		if (s.heats && (std::max(a.temp, b.temp) > st.print[i].maxTemp || std::min(a.temp, b.temp) < st.print[i].minTemp))
			continue;
		if (a.type != b.type || (int)(a.x + 0.5f) != (int)(b.x + 0.5f) || (int)(a.y + 0.5f) != (int)(b.y + 0.5f) ||
			(std::abs(a.temp - b.temp) > 0.01f && !s.heats) || a.life != b.life || a.ctype != b.ctype || a.tmp != b.tmp || a.tmp2 != b.tmp2)
		{
			wrongByType[a.type]++;
			if (getenv("SLEEP_DEBUG"))
				printf("%d: type %d>%d at %d,%d>%.2f,%.2f v %g,%g>%g,%g temp %.3f>%.3f life %d>%d ctype %d>%d tmp %d>%d tmp2 %d>%d flags %d>%d\n", i, a.type, b.type,
					(int)(a.x + 0.5f), (int)(a.y + 0.5f), b.x, b.y, a.vx, a.vy, b.vx, b.vy, a.temp, b.temp, a.life, b.life, a.ctype, b.ctype, a.tmp, b.tmp, a.tmp2, b.tmp2, a.flags, b.flags);
		}
	}
	partsStorage = oldParts;
	parts = partsStorage.data();
	std::copy(oldPmap.begin(), oldPmap.end(), pmap.Data());
	std::copy(oldPhotons.begin(), oldPhotons.end(), photons.Data());
	std::copy(oldPv.begin(), oldPv.end(), pv[0]);
	std::copy(oldVx.begin(), oldVx.end(), vx[0]);
	std::copy(oldVy.begin(), oldVy.end(), vy[0]);
	std::copy(oldHv.begin(), oldHv.end(), hv[0]);
	std::copy(oldCount.begin(), oldCount.end(), elementCount);
	std::copy(oldChanged.begin(), oldChanged.end(), st.changed.begin());
	std::copy(oldHeated.begin(), oldHeated.end(), st.heated.begin());
	std::copy(oldAwake.begin(), oldAwake.end(), st.awake.begin());
	pfree = oldFree;
	parts_lastActiveIndex = oldLast;
	return int(list.size());
}

#include "simulation/ElementCommon.h"
#include <algorithm>
#include <vector>

constexpr int MAX_REACH = 40; // its life is how far it reaches
constexpr float MAX_OWN_HEAT = 673.15f;

static int update(UPDATE_FUNC_ARGS);
static int graphics(GRAPHICS_FUNC_ARGS);

void Element::Element_MGNT()
{
	Identifier = "DEFAULT_PT_MGNT";
	Name = "EMGT";
	Colour = PIXPACK(0x708090);
	MenuVisible = 1;
	MenuSection = SC_FORCE;
	Enabled = 1;

	Advection = 0.0f;
	AirDrag = 0.00f * CFDS;
	AirLoss = 0.90f;
	Loss = 0.00f;
	Collision = 0.0f;
	Gravity = 0.0f;
	Diffusion = 0.00f;
	HotAir = 0.000f	* CFDS;
	Falldown = 0;

	Flammable = 0;
	Explosive = 0;
	Meltable = 1;
	Hardness = 1;

	Weight = 100;

	HeatConduct = 251;
	Description = "Strong electro magnet, creates EM fields when powered. Can attract/ repel certain metals or Energy particles. Read WIKI.";

	Properties = TYPE_SOLID | PROP_HOT_GLOW;

	LowPressure = IPL;
	LowPressureTransition = NT;
	HighPressure = IPH;
	HighPressureTransition = NT;
	LowTemperature = ITL;
	LowTemperatureTransition = NT;
	HighTemperature = 1573.0f;
	HighTemperatureTransition = PT_LAVA;
	Update = &update;
	Graphics = &graphics;
}
static int update(UPDATE_FUNC_ARGS)
{
	if ((RNG::Ref().chance(1, 5)))
	{
		if (parts[i].tmp > 0)
		{
			parts[i].tmp -= 1;
			parts[i].life += 2;
		}
		if (parts[i].tmp2 > 0)
		{
			parts[i].tmp2 -= 1;
			parts[i].life += 2;
		}
		if (parts[i].life > 0)
		{
			parts[i].life -= 1;
		}
	}
	if (parts[i].life > MAX_REACH || parts[i].life < 0)
	{
		parts[i].life = MAX_REACH;
	}
	// on both at once (AC) it heats up fast, but like on one of them not beyond 400C by itself
	if (parts[i].tmp > 0 && parts[i].tmp2 > 0 && parts[i].temp < MAX_OWN_HEAT)
	{
		parts[i].temp = std::min(parts[i].temp + 15.15f, MAX_OWN_HEAT);
	}
	for (int rx = -1; rx <= 2; rx++)
		for (int ry = -1; ry <= 2; ry++)
			if (BOUNDS_CHECK && (rx || ry))
			{
				int r = pmap[y + ry][x + rx];
				if (!r)
					continue;
				if (nt > 0)
				{
					parts[i].tmp3 = 1;
				}
				if (parts[ID(r)].type == PT_SPRK && (parts[ID(r)].ctype == PT_PSCN || parts[ID(r)].ctype == PT_NSCN) &&
					parts[i].temp < MAX_OWN_HEAT)
				{
					parts[i].temp += 3.0f;
				}
			}
	return 0; // the rest is in Element_MGNT_fields
}

namespace
{
struct Magnet
{
	int i, x, y, reach;
	float vx, vy; // what it gives to things to the right of it and below; the opposite on the other sides
};

struct MagnetGroup // of magnets next to each other in the list, and the pixels any of them reaches
{
	int x0, y0, x1, y1;
};
constexpr int GROUP = 16;

enum Target : unsigned char { NOTHING, MOVED, SPARKED };

// Sets tmp (or tmp2) of every magnet connected to one of the seeds
void Power(Simulation *sim, const std::vector<int> &seeds, int Particle::*side)
{
	static std::vector<char> seen;
	static std::vector<int> stack, all;
	seen.resize(XRES * YRES);
	stack.clear();
	all.clear();
	auto visit = [&](int x, int y) {
		if (x < 0 || y < 0 || x >= XRES || y >= YRES || seen[y * XRES + x] || TYP(sim->pmap[y][x]) != PT_MGNT)
			return;
		seen[y * XRES + x] = 1;
		stack.push_back(y * XRES + x);
		all.push_back(y * XRES + x);
		sim->parts[ID(sim->pmap[y][x])].*side = 3;
	};
	for (int seed : seeds)
	{
		visit(seed % XRES, seed / XRES);
		while (!stack.empty())
		{
			int x = stack.back() % XRES, y = stack.back() / XRES;
			stack.pop_back();
			visit(x - 1, y);
			visit(x + 1, y);
			visit(x, y - 1);
			visit(x, y + 1);
		}
	}
	for (int at : all)
		seen[at] = 0;
}
}

// What all the electromagnets do to things around them, once a frame before the particles are updated: every place
// that any of them reaches is looked at once, instead of up to 81 x 81 places for each magnet.
//
// Magnets overrule each other: a particle keeps the velocity that the last magnet to be updated before it gave it.
// So each particle takes it from the nearest magnet before it in index order, going round at the start of the list.
void Element_MGNT_fields(Simulation *sim)
{
	if (!sim->elementCount[PT_MGNT] || !sim->elements[PT_MGNT].Enabled || sim->elements[PT_MGNT].Update != &update)
		return;
	auto *parts = sim->parts;
	static std::vector<Magnet> magnets;
	static std::vector<int> ids, seeds, seeds2;
	magnets.clear();
	ids.clear();
	seeds.clear();
	seeds2.clear();
	for (int i = 0; i <= sim->parts_lastActiveIndex; i++)
	{
		if (parts[i].type != PT_MGNT)
			continue;
		int x = (int)(parts[i].x + 0.5f), y = (int)(parts[i].y + 0.5f);
		if (x < 0 || y < 0 || x >= XRES || y >= YRES)
			continue;
		// those the particle loop doesn't update
		int cx = x / CELL, cy = y / CELL;
		if (sim->bmap[cy][cx] == WL_STASIS && sim->emap[cy][cx] < 8)
			continue;
		if (sim->anyTimeDilation && sim->time_dilation[cy][cx] < 0 && sim->timer % (int)abs(sim->time_dilation[cy][cx]) != 0)
			continue;
		ids.push_back(i);
		bool positive = false, negative = false;
		for (int ry = -1; ry <= 2; ry++)
			for (int rx = -1; rx <= 2; rx++)
				if (BOUNDS_CHECK)
				{
					int r = sim->pmap[y + ry][x + rx];
					if (!r || parts[ID(r)].type != PT_SPRK)
						continue;
					positive = positive || parts[ID(r)].ctype == PT_PSCN;
					negative = negative || parts[ID(r)].ctype == PT_NSCN;
				}
		if (positive)
			seeds.push_back(y * XRES + x);
		if (negative)
			seeds2.push_back(y * XRES + x);
	}
	Power(sim, seeds, &Particle::tmp);
	Power(sim, seeds2, &Particle::tmp2);

	// The magnets at work, and by pixel how many of them reach it: at first only where that number changes from one
	// pixel to the next. Those on both sides at once are counted in the upper half too.
	constexpr int64_t BOTH = int64_t(1) << 32;
	static std::vector<int64_t> reached;
	const int stride = XRES + 1;
	int left = XRES, top = YRES, right = 0, bottom = 0;
	for (int i : ids)
	{
		auto &p = parts[i];
		if (p.tmp3 != 1 || (p.tmp <= 0 && p.tmp2 <= 0) || !p.life)
			continue;
		int x = (int)(p.x + 0.5f), y = (int)(p.y + 0.5f), reach = p.life < 0 ? MAX_REACH : std::min(p.life, MAX_REACH);
		if (p.tmp2 > 0)
			magnets.push_back({ i, x, y, reach, 0.5f, 1.0f });
		else
			magnets.push_back({ i, x, y, reach, -0.5f, -0.5f });
		if (magnets.size() == 1)
			reached.assign(stride * (YRES + 1), 0);
		int x0 = std::max(x - reach, 0), y0 = std::max(y - reach, 0), x1 = std::min(x + reach + 1, XRES), y1 = std::min(y + reach + 1, YRES);
		int64_t n = p.tmp > 0 && p.tmp2 > 0 ? BOTH + 1 : 1;
		reached[y0 * stride + x0] += n;
		reached[y0 * stride + x1] -= n;
		reached[y1 * stride + x0] -= n;
		reached[y1 * stride + x1] += n;
		left = std::min(left, x0);
		top = std::min(top, y0);
		right = std::max(right, x1);
		bottom = std::max(bottom, y1);
	}
	if (magnets.empty())
		return;
	static std::vector<MagnetGroup> groups;
	groups.clear();
	for (size_t n = 0; n < magnets.size(); n++)
	{
		auto &m = magnets[n];
		if (n % GROUP == 0)
			groups.push_back({ XRES, YRES, -1, -1 });
		auto &g = groups.back();
		g.x0 = std::min(g.x0, m.x - m.reach);
		g.y0 = std::min(g.y0, m.y - m.reach);
		g.x1 = std::max(g.x1, m.x + m.reach);
		g.y1 = std::max(g.y1, m.y + m.reach);
	}

	std::vector<Target> targets(PT_NUM, NOTHING);
	for (int t : { PT_BRMT, PT_BREC, PT_SLCN, PT_PQRT, PT_COPR, PT_ELEC, PT_NEUT, PT_GRVT, PT_PHOT, PT_PLSM })
		targets[t] = MOVED;
	for (int t : { PT_METL, PT_BMTL, PT_IRON, PT_TUNG, PT_GOLD })
		targets[t] = SPARKED;

	auto pull = [&](int i, int x, int y) {
		auto &p = parts[i];
		float vx = p.vx, vy = p.vy;
		bool needX = true, needY = true;
		// magnets from..to - 1, the last one first; true when both directions are settled
		auto look = [&](int from, int to) {
			for (int n = to - 1; n >= from; n--)
			{
				auto &g = groups[n / GROUP];
				if (x < g.x0 || x > g.x1 || y < g.y0 || y > g.y1)
				{
					n = n / GROUP * GROUP; // on to the group before
					continue;
				}
				auto &m = magnets[n];
				if (abs(x - m.x) > m.reach || abs(y - m.y) > m.reach)
					continue;
				if (needY && p.y != parts[m.i].y)
				{
					vy = p.y > parts[m.i].y ? m.vy : -m.vy;
					needY = false;
				}
				if (needX && p.x != parts[m.i].x)
				{
					vx = p.x > parts[m.i].x ? m.vx : -m.vx;
					needX = false;
				}
				if (!needX && !needY)
					return true;
			}
			return false;
		};
		int before = int(std::lower_bound(magnets.begin(), magnets.end(), i, [](const Magnet &m, int i) { return m.i < i; }) - magnets.begin());
		if (!look(0, before))
			look(before, int(magnets.size()));
		if (vx != p.vx || vy != p.vy)
		{
			p.vx = vx;
			p.vy = vy;
			sim->NoteChanged(i, x, y);
		}
	};

	for (int y = top; y < bottom; y++)
	{
		int64_t *row = &reached[y * stride], *above = y > top ? row - stride : nullptr;
		int64_t along = 0;
		for (int x = left; x < right; x++)
		{
			along += row[x];
			row[x] = along + (above ? above[x] : 0);
			if (!row[x])
				continue;
			int r = sim->pmap[y][x];
			if (!r)
				r = sim->photons[y][x];
			if (!r)
				continue;
			auto target = targets[TYP(r)];
			if (target == MOVED)
				pull(ID(r), x, y);
			else if (target == SPARKED && row[x] >= BOTH && parts[ID(r)].life == 0)
			{
				parts[ID(r)].temp += 35.15f;
				parts[ID(r)].life = 4;
				parts[ID(r)].ctype = parts[ID(r)].type;
				sim->part_change_type(ID(r), x, y, PT_SPRK);
			}
		}
	}
}

// The pixels of a circle (those of drawcircle) of this radius
static const std::vector<std::pair<int, int>> &Circle(int radius)
{
	static std::vector<std::pair<int, int>> circles[MAX_REACH + 1];
	auto &circle = circles[radius];
	if (!circle.empty())
		return circle;
	int64_t rr = radius * radius;
	for (int i = 0, y = radius; i <= radius; i++)
	{
		int from = y;
		while (radius && (i - radius) * (i - radius) * rr + (y - radius) * (y - radius) * rr <= rr * rr)
			y++;
		if (from != y)
			y--;
		for (int j = from; j <= y; j++)
			for (int mirror = 0; mirror < 4; mirror++)
				if (!(mirror & 1 && i == radius) && !(mirror & 2 && j == radius))
					circle.push_back({ mirror & 1 ? radius - i : i - radius, mirror & 2 ? radius - j : j - radius });
	}
	return circle;
}

static int graphics(GRAPHICS_FUNC_ARGS)
{
	if (cpart->tmp3 > 0)
	{
		if (RNG::Ref().chance(1, 3))
		{
			int x = (int)(cpart->x), y = (int)(cpart->y), r = 40 + cpart->tmp * 70, b = 40 + cpart->tmp2 * 70;
			if (cpart->life >= 0 && cpart->life <= MAX_REACH)
				for (auto &at : Circle(cpart->life))
					ren->blendpixel(x + at.first, y + at.second, r, 0, b, 40);
			else
				ren->drawcircle(x, y, cpart->life, cpart->life, r, 0, b, 40);
		}
	}
	return 0;
}

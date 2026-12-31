// Command line benchmark and checker for the simulation core (meson option build_bench): builds fixed scenes,
// steps them and prints milliseconds per frame, without a window, scripts or a browser.
//   simbench speed [scene|all] [warmup] [frames] [threads,...]   ms per frame; threads 0 = classic loop
//   simbench hash  [scene|all] [frames] [threads,...]            state hash per scene, for comparing builds
//   simbench audit [scene|all] [frames] [threads]                sleeping particles checked against a full copy
//   simbench air [scene|all] [frames]                            the two versions of the air step: difference, time
//   simbench picture [scene|all] [frames]                        pixels drawn differently with sleepers from the picture and on 4 threads
//   simbench compare [scene|all] [frames]                        elements left, classic and turbo, three runs each
//   simbench drawhash [scene|all] [frames] [threads]            a digest of the pictures drawn, in all display modes
//   simbench heat  [scene|all] [frames]                          where the heat went, classic and turbo
//   simbench save  [scene|all] [directory]                       the scene as a stamp file
//   simbench same  [scene|all] [frames] [luck]                   pixels where classic and turbo hold different elements
//   simbench render [scene|all] [warmup] [frames] [threads,...]  drawing instead of simulating
//   simbench demolition [runs] [frames]                          brick left when bombs fall on a tower: classic, turbo
// WORLD=WxH in the environment picks the world's size, SEED=n other random numbers, QUICK=0 turns the short way of
// Quick.h off. Elements keep state between scenes, so compare scenes with every element in them (zoo) in programs of
// their own, and over several seeds.
#include "Config.h"
#include "graphics/Graphics.h"
#include "graphics/Renderer.h"
#include "gui/game/RenderPreset.h"
#include "common/String.h"
#include "common/tpt-rand.h"
#include "gui/interface/Engine.h"
#include "gui/game/GameModel.h"
#include "simulation/Air.h"
#include "simulation/ElementClasses.h"
#include "simulation/ElementGraphics.h"
#include "simulation/Gravity.h"
#include "simulation/Simulation.h"
#include "client/GameSave.h"
#if __has_include("simulation/chem/Reactions.h")
# include "simulation/chem/Reactions.h"
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

void EngineProcess() {}
void ClipboardPush(ByteString) {}
ByteString ClipboardPull() { return ""; }
int GetModifiers() { return 0; }
void SetCursorEnabled(int enabled) {}
unsigned int GetTicks() { return 0; }

// parts of the game some elements call, which aren't in this program
void GameModel::SetPaused(bool pauseState) {}
std::pair<float, float> GameModel::get_mouse_pos() { return { 0.0f, 0.0f }; }
void Simulation::CreateBox(int x1, int y1, int x2, int y2, int c, int flags)
{
	for (int y = std::min(y1, y2); y <= std::max(y1, y2); y++)
		for (int x = std::min(x1, x2); x <= std::max(x1, x2); x++)
			create_part(-1, x, y, TYP(c));
}

#ifdef main
# undef main
#endif

namespace
{
double Now()
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void Put(Simulation &sim, int x0, int y0, int x1, int y1, int t, int stepX = 1, int stepY = 1)
{
	for (int y = y0; y <= y1; y += stepY)
		for (int x = x0; x <= x1; x += stepX)
			sim.create_part(-1, x, y, t);
}

struct Scene
{
	const char *name;
	std::function<void(Simulation &)> build;
};

const std::vector<Scene> scenes = {
	{ "empty", [](Simulation &sim) {} },
	{ "pool", [](Simulation &sim) { // lower half water, solid edges
		sim.SetEdgeMode(1);
		Put(sim, 4, YRES / 2, XRES - 5, YRES - 5, PT_WATR);
	} },
	{ "desert", [](Simulation &sim) { // lower half sand and dust
		sim.SetEdgeMode(1);
		Put(sim, 4, YRES / 2, XRES - 5, YRES * 3 / 4, PT_DUST);
		Put(sim, 4, YRES * 3 / 4 + 1, XRES - 5, YRES - 5, PT_SAND);
	} },
	{ "city", [](Simulation &sim) { // solid blocks with rooms: what most built saves are
		sim.SetEdgeMode(1);
		static const int types[] = { PT_BRCK, PT_METL, PT_DMND, PT_INSL, PT_TTAN, PT_GLAS, PT_WOOD, PT_QRTZ, PT_PSCN, PT_NSCN };
		for (int by = 0; by * 32 + 36 < YRES; by++)
			for (int bx = 0; bx * 32 + 36 < XRES; bx++)
			{
				int t = types[(bx + by * 3) % 10];
				Put(sim, bx * 32 + 6, by * 32 + 6, bx * 32 + 35, by * 32 + 35, t);
				for (int y = by * 32 + 14; y < by * 32 + 28; y++)
					for (int x = bx * 32 + 14; x < bx * 32 + 28; x++)
						sim.delete_part(x, y);
			}
	} },
	{ "liquidsAndFire", [](Simulation &sim) {
		Put(sim, 10, 250, 600, 379, PT_WATR);
		Put(sim, 10, 150, 600, 189, PT_SAND);
		Put(sim, 10, 140, 600, 140, PT_FIRE, 3);
	} },
	{ "powderBands", [](Simulation &sim) {
		for (int y = 30; y <= 190; y += 8)
			Put(sim, 20, y, 590, y + 1, PT_DUST);
	} },
	{ "electronics", [](Simulation &sim) {
		for (int row = 0; row < 20; row++)
		{
			int y = 20 + row * 18;
			Put(sim, 20, y, 590, y, PT_METL);
			for (int x = 20; x <= 590; x++)
				sim.create_part(-1, x, y + 1, (x % 2 == 0) ? PT_PSCN : PT_NSCN);
			Put(sim, 20, y - 1, 590, y - 1, PT_BTRY, 40);
			Put(sim, 20, y + 2, 590, y + 2, PT_COPR);
		}
	} },
	{ "circuits", [](Simulation &sim) { // rows of conductors fed by batteries, as in docs/handoff/tools/samecheck.mjs
		static const char *const names[] = { "METL", "PSCN", "NSCN", "INST", "SWCH", "NTCT", "PTCT", "WATR", "SLTW", "INWR", "ETRD", "IRON", "TUNG",
			"QRTZ", "RSST", "COPR", "BMTL", "GOLD", "NICH", "LCRY", "PUMP", "LEAD", "IRDM", "TESC", "NBLE", "EMP", "PPIP", "BRMT" };
		int row = 0;
		for (auto *name : names)
		{
			int t = sim.GetParticleType(name), y = 6 + ++row * 13;
			if (t <= 0)
				continue;
			sim.create_part(-1, 10, y, PT_BTRY);
			Put(sim, 11, y, 200, y, t);
			Put(sim, 201, y, 260, y, PT_METL);
			for (int x = 261; x <= 300; x++)
				sim.create_part(-1, x, y, x % 3 ? PT_NSCN : PT_PSCN);
			Put(sim, 301, y, 400, y, t);
			for (int x = 401; x <= 590; x++)
				sim.create_part(-1, x, y, x / 10 % 2 ? PT_METL : t);
		}
		Put(sim, 420, 300, 600, 378, PT_BRCK);
		Put(sim, 10, 376, 400, 378, PT_BRCK);
	} },
	{ "wires", [](Simulation &sim) { // the same with only what stays put and does not burn
		static const char *const names[] = { "METL", "PSCN", "NSCN", "INST", "SWCH", "NTCT", "PTCT", "INWR", "IRON", "TUNG",
			"QRTZ", "COPR", "BMTL", "GOLD", "NICH", "LCRY", "PUMP", "LEAD", "IRDM", "TTAN", "WIFI", "HSWC", "DLAY", "ARAY", "PCLN" };
		int row = 0;
		for (auto *name : names)
		{
			int t = sim.GetParticleType(name), y = 6 + ++row * 14;
			if (t <= 0)
				continue;
			sim.create_part(-1, 10, y, PT_BTRY);
			Put(sim, 11, y, 200, y, t);
			Put(sim, 201, y, 260, y, PT_METL);
			for (int x = 261; x <= 300; x++)
				sim.create_part(-1, x, y, x % 3 ? PT_NSCN : PT_PSCN);
			Put(sim, 301, y, 400, y, t);
			for (int x = 401; x <= 590; x++)
				sim.create_part(-1, x, y, x / 10 % 2 ? PT_METL : t);
		}
	} },
	{ "tank", [](Simulation &sim) { // water in a brick tank, a little warmer than the water
		Put(sim, 100, 300, 300, 304, PT_BRCK);
		Put(sim, 100, 200, 104, 299, PT_BRCK);
		Put(sim, 296, 200, 300, 299, PT_BRCK);
		Put(sim, 105, 200, 295, 299, PT_WATR);
	} },
	{ "warm", [](Simulation &sim) { // hot stone at one end of a tank of water in the ground, hot metal in the sand below
		auto heat = [&](int x0, int y0, int x1, int y1, float temp) {
			for (int y = y0; y <= y1; y++)
				for (int x = x0; x <= x1; x++)
					if (int r = sim.pmap[y][x])
						sim.parts[ID(r)].temp = temp;
		};
		Put(sim, 20, 340, 590, 375, PT_SAND);
		Put(sim, 20, 335, 590, 339, PT_BRCK);
		Put(sim, 20, 200, 30, 334, PT_BRCK);
		Put(sim, 580, 200, 590, 334, PT_BRCK);
		Put(sim, 31, 200, 579, 334, PT_WATR);
		heat(20, 200, 30, 339, 360.0f);
		heat(300, 350, 340, 370, 900.0f);
	} },
	{ "icedam", [](Simulation &sim) { // the challenge "Ice dam": plasma melts through ice that holds water back
		auto box = [&](int x0, int y0, int x1, int y1, int t, float temp) {
			for (int y = y0; y <= y1; y++)
				for (int x = x0; x <= x1; x++)
					if (int i = sim.create_part(-1, x, y, t); i >= 0 && temp)
						sim.parts[i].temp = temp;
		};
		box(4, 372, 607, 375, PT_DMND, 0);
		box(100, 290, 249, 371, PT_WATR, 275.15f);
		box(250, 250, 269, 371, PT_ICEI, 243.15f);
		box(98, 250, 99, 371, PT_GLAS, 0);
		box(250, 240, 269, 249, PT_PLSM, 0);
	} },
	{ "inferno", [](Simulation &sim) { // everything burning, melting and moving
		sim.SetEdgeMode(1);
		Put(sim, 10, 200, 600, 260, PT_WOOD);
		Put(sim, 10, 262, 600, 320, PT_COAL);
		Put(sim, 10, 322, 600, 370, PT_OIL);
		Put(sim, 10, 100, 600, 160, PT_GAS);
		Put(sim, 10, 180, 600, 190, PT_LAVA);
		Put(sim, 10, 90, 600, 95, PT_FIRE, 2);
	} },
	{ "storm", [](Simulation &sim) { // liquids and powders stirred by strong wind, nothing settles
		sim.SetEdgeMode(1);
		Put(sim, 10, 40, 600, 200, PT_WATR);
		Put(sim, 10, 210, 600, 300, PT_SAND);
		Put(sim, 10, 310, 600, 370, PT_GAS);
		for (int y = 0; y < YRES / CELL; y++)
			for (int x = 0; x < XRES / CELL; x++)
				sim.pv[y][x] = ((x / 12 + y / 12) & 1) ? 60.0f : -60.0f;
	} },
	{ "mixed", [](Simulation &sim) {
		sim.SetEdgeMode(1);
		for (int y = 300; y < 380; y++)
			for (int x = 20; x <= 590; x++)
				sim.create_part(-1, x, y, (x % 7 == 0) ? PT_SAND : PT_WATR);
		for (int y = 200; y <= 230; y++)
			for (int x = 20; x <= 590; x++)
				sim.create_part(-1, x, y, (x % 5 == 0) ? PT_WOOD : PT_DUST);
		Put(sim, 20, 195, 590, 195, PT_FIRE, 4);
		Put(sim, 100, 100, 140, 140, PT_PLSM);
	} },
	{ "magnets", [](Simulation &sim) { // electromagnets on PSCN, on NSCN and on both, among metal powder, plates and light
		sim.SetEdgeMode(1);
		int emgt = sim.GetParticleType("EMGT");
		for (int n = 0; n < 6; n++)
		{
			int x = 60 + n % 3 * 200, y = 100 + n / 3 * 160;
			for (int k = 0; k < 5; k++)
				Put(sim, x, y + k * 4, x + 59, y + k * 4 + 1, emgt); // a coil of five bars
			Put(sim, x - 2, y, x - 1, y + 17, emgt);
			if (n % 3 != 1)
				Put(sim, x + 60, y, x + 60, y + 8, PT_PSCN);
			if (n % 3 != 0)
				Put(sim, x + 60, y + 9, x + 60, y + 17, PT_NSCN);
			Put(sim, x + 62, y, x + 62, y + 17, PT_BTRY);
			Put(sim, x, y - 30, x + 59, y - 20, PT_BRMT);
			Put(sim, x, y + 30, x + 59, y + 32, PT_METL);
			Put(sim, x, y - 12, x + 59, y - 12, PT_PHOT, 3);
		}
	} },
	{ "zoo", [](Simulation &sim) { // a patch of every element, on sand
		sim.SetEdgeMode(1);
		int n = 0;
		for (int t = 1; t < PT_NUM; t++)
		{
			if (!sim.elements[t].Enabled || (sim.elements[t].Properties & PROP_VEHICLE) || t == PT_STKM || t == PT_STKM2 ||
				t == PT_FIGH || t == PT_SPAWN || t == PT_SPAWN2)
				continue;
			int x = 8 + (n % 30) * 20, y = 8 + (n / 30) * 22;
			if (y + 20 > YRES - 4)
				break;
			Put(sim, x, y, x + 11, y + 9, t);
			Put(sim, x - 2, y + 14, x + 14, y + 17, PT_BRCK);
			n++;
		}
	} },
#if __has_include("simulation/chem/Reactions.h")
	{ "chem", [](Simulation &sim) { // the first two reactants of the chemistry packs' reactions side by side, at all temperatures
		sim.SetEdgeMode(1);
		int n = 0;
		for (auto &rule : Reactions::All())
		{
			if (rule.hit || rule.spark)
				continue;
			int x = 6 + (n % 50) * 12, y = 6 + (n / 50) * 10;
			if (y + 10 > YRES - 4)
				break;
			Put(sim, x, y + 6, x + 11, y + 7, PT_DMND);
			Put(sim, x + 10, y, x + 11, y + 5, PT_DMND);
			float temp = 150.0f + n * 37 % 1200;
			for (int py = y + 2; py < y + 6; py++)
				for (int px = x; px < x + 10; px++)
				{
					auto &s = rule.reactants[rule.reactants[1].type ? (px / 2 + py / 2) % 2 : 0];
					int i = sim.create_part(-1, px, py, s.type);
					if (i < 0)
						continue;
					sim.parts[i].temp = temp + (px - x) * 8;
					if (s.ctype)
						sim.parts[i].ctype = s.ctype;
				}
			n++;
		}
	} },
#endif
};

void Step(Simulation &sim, int frames)
{
	for (int f = 0; f < frames; f++)
	{
		sim.framerender = 1;
		sim.BeforeSim();
		sim.UpdateParticles(0, NPART - 1);
		sim.AfterSim();
	}
	sim.framerender = 0;
}

int Count(const Simulation &sim)
{
	int n = 0;
	for (int i = 0; i < NPART; i++)
		n += sim.parts[i].type != 0;
	return n;
}

uint64_t Hash(const Simulation &sim)
{
	uint64_t h = 1469598103934665603ull;
	auto add = [&h](const void *data, size_t size) {
		auto *p = (const unsigned char *)data;
		for (size_t k = 0; k < size; k++)
			h = (h ^ p[k]) * 1099511628211ull;
	};
	for (int i = 0; i < NPART; i++)
		if (sim.parts[i].type)
		{
			add(&i, sizeof(i));
			add(&sim.parts[i], sizeof(Particle));
		}
	for (int y = 0; y < YRES / CELL; y++)
	{
		add(sim.pv[y], XRES / CELL * sizeof(float));
		add(sim.vx[y], XRES / CELL * sizeof(float));
		add(sim.vy[y], XRES / CELL * sizeof(float));
	}
	return h;
}

unsigned int seed = getenv("SEED") ? atoi(getenv("SEED")) : 12345;

void Build(Simulation &sim, const Scene &scene)
{
	sim.clear_sim();
	sim.SetEdgeMode(0);
	RNG::Ref().seed(seed);
	random_gen.seed(seed);
	sim.sandcolour = sim.sandcolour_frame = 0;
	sim.timer = 0;
	sim.currentTick = 0;
	scene.build(sim);
}

std::vector<int> Numbers(const char *text)
{
	std::vector<int> out;
	for (const char *p = text; *p;)
	{
		out.push_back(atoi(p));
		while (*p && *p != ',')
			p++;
		if (*p)
			p++;
	}
	return out;
}
}

// The Demolition challenge as its solution plays it: bombs dropped on a brick tower. How much of the tower is left
// after each run, and the mean, for the classic loop, turbo without sleeping, and turbo.
void Demolition(Simulation &sim, int runs, int frames)
{
	for (int kind = 0; kind < 3; kind++)
	{
		sim.turboThreads = kind ? 4 : 0;
		sim.sleepEnabled = kind == 2;
		double total = 0;
		printf("%-24s", kind == 0 ? "classic" : kind == 1 ? "turbo without sleeping" : "turbo");
		for (int run = 0; run < runs; run++)
		{
			seed = 12345 + run;
			Build(sim, { "demolition", [](Simulation &sim) {
				for (int y = 372 / CELL; y < YRES / CELL; y++)
					for (int x = 0; x < XRES / CELL; x++)
						sim.bmap[y][x] = WL_WALL;
				Put(sim, 280, 222, 330, 371, PT_BRCK);
			} });
			int before = sim.elementCount[PT_BRCK];
			for (int f = 0; f < frames; f++)
			{
				if (f % 30 == 1 && f / 30 < 25)
					for (int col = 0; col < 4; col++)
						sim.create_part(-1, 284 + col * 14, 100, PT_BOMB);
				Step(sim, 1);
			}
			int left = 0;
			for (int i = 0; i < NPART; i++)
				left += sim.parts[i].type == PT_BRCK;
			printf(" %5.1f", 100.0 * left / std::max(before, 7650));
			total += 100.0 * left / std::max(before, 7650);
		}
		printf("  mean %.2f%%\n", total / runs);
		fflush(stdout);
	}
}

int main(int argc, char *argv[])
{
	if (auto *world = getenv("WORLD"))
		sscanf(world, "%dx%d", &tptXRES, &tptYRES);
	std::string mode = argc > 1 ? argv[1] : "speed", which = argc > 2 ? argv[2] : "all";
	auto arg = [&](int n, const char *fallback) { return argc > n ? argv[n] : fallback; };
	auto *sim = new Simulation();
	if (auto *quick = getenv("QUICK"))
		sim->quickEnabled = atoi(quick);
	auto *ren = new Renderer(new Graphics(), sim);
	if (mode == "demolition")
	{
		Demolition(*sim, atoi(arg(2, "8")), atoi(arg(3, "700")));
		return 0;
	}
	for (auto &scene : scenes)
	{
		if (which != "all" && ("," + which + ",").find(std::string(",") + scene.name + ",") == std::string::npos)
			continue;
		if (mode == "speed" || mode == "render")
		{
			int warmup = atoi(arg(3, "120")), frames = atoi(arg(4, "60"));
			for (int threads : Numbers(arg(5, "0,4")))
			{
				sim->turboThreads = threads;
				sim->sleepEnabled = !getenv("AWAKE");
				Build(*sim, scene);
				Step(*sim, warmup);
				std::vector<double> times;
				sim->turboStats = {};
				for (int f = 0; f < frames; f++)
				{
					double t0 = Now();
					if (mode == "render")
					{
						ren->clearScreen(1.0f);
						ren->RenderBegin();
						ren->RenderEnd();
					}
					else
						Step(*sim, 1);
					times.push_back(Now() - t0);
				}
				double total = 0;
				for (double t : times)
					total += t;
				std::sort(times.begin(), times.end());
				printf("%-16s threads %d  particles %6d  median %8.3f  mean %8.3f ms\n", scene.name, threads, Count(*sim),
					times[times.size() / 2], total / frames);
				if (threads)
					printf("                 asleep: %d\n", sim->SleepingCount());
				if (threads && mode == "speed" && sim->turboStats.frames)
				{
					auto &ts = sim->turboStats;
					printf("                 of that: sorting %.3f, in parallel %.3f (%d particles), after %.3f ms (%d particles, %d moves)\n",
						ts.msPrepare / ts.frames, ts.msParallel / ts.frames, ts.parallelParticles, ts.msAfter / ts.frames, ts.serialParticles, ts.deferredMoves);
				}
				sim->turboStats = {};
				fflush(stdout);
			}
		}
		else if (mode == "picture")
		{
			int frames = atoi(arg(3, "150"));
			sim->turboThreads = 4;
			Build(*sim, scene);
			long long drawnPixels = 0, wrong = 0;
			ren->ClearAccumulation();
			auto draw = [&] {
				ren->clearScreen(1.0f);
				ren->RenderBegin();
				ren->RenderEnd();
				return std::vector<pixel>(ren->vid, ren->vid + WINDOWW * YRES);
			};
			// without fire's glow and sparks, which are drawn differently each time
			ren->SetRenderMode({ RENDER_BASC });
			for (int f = 0; f < frames; f++)
			{
				Step(*sim, 1);
				auto quick = draw();
				ren->findingElement = 0;
				sim->sleepPicture = false;
				sim->turboThreads = 1;
				auto whole = draw();
				sim->sleepPicture = true;
				sim->turboThreads = 4;
				for (size_t k = 0; k < whole.size(); k++)
				{
					drawnPixels += whole[k] != 0;
					wrong += whole[k] != quick[k];
				}
			}
			ren->ResetModes();
			printf("%-16s pixels drawn %lld, different %lld\n", scene.name, drawnPixels, wrong);
			fflush(stdout);
		}
		else if (mode == "count")
		{
			int frames = atoi(arg(3, "300"));
			for (int threads : { 0, 1, 4 })
			{
				sim->turboThreads = threads;
				Build(*sim, scene);
				printf("%-10s threads %d", scene.name, threads);
				for (int part = 0; part < 4; part++)
				{
					Step(*sim, frames / 4);
					std::vector<int> n(PT_NUM, 0);
					double heat = 0;
					int all = 0;
					for (int i = 0; i <= sim->parts_lastActiveIndex; i++)
						if (auto &q = sim->parts[i]; q.type)
						{
							n[q.type]++;
							if (q.type == PT_ICEI || q.type == PT_WATR || q.type == PT_DSTW || q.type == PT_WTRV)
							{
								heat += q.temp - 273.15;
								all++;
							}
						}
					printf(" | ICEI %d WATR %d WTRV %d PLSM %d mean %.2f", n[PT_ICEI], n[PT_WATR] + n[PT_DSTW], n[PT_WTRV], n[PT_PLSM], heat / all);
				}
				printf("\n");
				fflush(stdout);
			}
		}
		else if (mode == "drawhash")
		{
			// a digest of the pictures drawn, to compare two builds
			int frames = atoi(arg(3, "60"));
			sim->turboThreads = 0;
			Build(*sim, scene);
			ren->ClearAccumulation();
			unsigned long long digest = 14695981039346656037ull;
			for (int f = 0; f < frames; f++)
			{
				Step(*sim, 1);
				sim->turboThreads = atoi(arg(4, "0")); // for the drawing only
				if (f % 5 == 0)
				{
					auto &preset = ren->renderModePresets[f / 5 % ren->renderModePresets.size()];
					ren->SetRenderMode(preset.RenderModes);
					ren->SetDisplayMode(preset.DisplayModes);
					ren->SetColourMode(preset.ColourMode);
				}
				ren->clearScreen(1.0f);
				ren->RenderBegin();
				ren->RenderEnd();
				sim->turboThreads = 0;
				for (int k = 0; k < WINDOWW * YRES; k++)
					digest = (digest ^ ren->vid[k]) * 1099511628211ull;
			}
			ren->ResetModes();
			printf("%-16s pictures %016llx\n", scene.name, digest);
			fflush(stdout);
		}
		else if (mode == "air")
		{
			int frames = atoi(arg(3, "100")), n = (XRES / CELL) * (YRES / CELL);
			sim->turboThreads = 0;
			Build(*sim, scene);
			double worst = 0, largest = 0, times[2] = { 0, 0 };
			auto *air = sim->air;
			float *grids[3] = { air->vx.Data(), air->vy.Data(), air->pv.Data() };
			for (int f = 0; f < frames; f++)
			{
				std::vector<float> before[3], after[3];
				for (int g = 0; g < 3; g++)
					before[g].assign(grids[g], grids[g] + n);
				for (int fast = 0; fast < 2; fast++)
				{
					for (int g = 0; g < 3; g++)
						std::copy(before[g].begin(), before[g].end(), grids[g]);
					air->fast = fast;
					double t0 = Now();
					air->update_air();
					times[fast] += Now() - t0;
					for (int g = 0; g < 3; g++)
						if (!fast)
							after[g].assign(grids[g], grids[g] + n);
						else
							for (int c = 0; c < n; c++)
							{
								worst = std::max(worst, double(std::abs(grids[g][c] - after[g][c])));
								largest = std::max(largest, double(std::abs(after[g][c])));
							}
				}
				for (int g = 0; g < 3; g++)
					std::copy(before[g].begin(), before[g].end(), grids[g]);
				Step(*sim, 1);
			}
			printf("%-16s air step: %.3f ms, fast %.3f ms, largest value %g, largest difference %g\n", scene.name, times[0] / frames,
				times[1] / frames, largest, worst);
			fflush(stdout);
		}
		else if (mode == "audit")
		{
			int frames = atoi(arg(3, "300"));
			sim->turboThreads = atoi(arg(4, "4"));
			Build(*sim, scene);
			long long checked = 0;
			std::vector<int> wrong(PT_NUM, 0);
			for (int f = 0; f < frames; f++)
			{
				sim->framerender = 1;
				sim->BeforeSim();
				if (f % 5 == 0)
					checked += sim->SleepAudit(wrong);
				sim->UpdateParticles(0, NPART - 1);
				sim->AfterSim();
			}
			long long total = 0;
			for (int n : wrong)
				total += n;
			printf("%-16s sleepers checked %lld, would have changed %lld:", scene.name, checked, total);
			for (int t = 0; t < PT_NUM; t++)
				if (wrong[t])
					printf(" %s %d", sim->elements[t].Name.ToUtf8().c_str(), wrong[t]);
			printf("\n");
			fflush(stdout);
		}
		else if (mode == "heat")
		{
			// the mean temperature in 8 bands of columns and of rows, classic (two seeds) and turbo
			int frames = atoi(arg(3, "600"));
			for (int run = 0; run < 3; run++)
			{
				sim->turboThreads = run == 2 ? 4 : 0;
				seed = run == 1 ? 54321 : 12345;
				Build(*sim, scene);
				double t0 = Now();
				Step(*sim, frames);
				double ms = (Now() - t0) / frames, sums[16] = {}, total = 0;
				int counts[16] = {}, n = 0;
				float x0 = XRES, x1 = 0, y0 = YRES, y1 = 0;
				for (int i = 0; i <= sim->parts_lastActiveIndex; i++)
					if (auto &p = sim->parts[i]; p.type)
					{
						x0 = std::min(x0, p.x); x1 = std::max(x1, p.x + 1);
						y0 = std::min(y0, p.y); y1 = std::max(y1, p.y + 1);
					}
				for (int i = 0; i <= sim->parts_lastActiveIndex; i++)
					if (auto &p = sim->parts[i]; p.type)
					{
						int a = int((p.x - x0) / (x1 - x0) * 8), b = 8 + int((p.y - y0) / (y1 - y0) * 8);
						sums[a] += p.temp; counts[a]++;
						sums[b] += p.temp; counts[b]++;
						total += p.temp; n++;
					}
				printf("%-12s %-9s %.3f ms, asleep %6d, mean %.3f C, across", scene.name, run == 2 ? "turbo" : run ? "classic 2" : "classic", ms, sim->SleepingCount(), total / n - 273.15);
				for (int k = 0; k < 16; k++)
					printf("%s%.2f", k == 8 ? " | down " : " ", counts[k] ? sums[k] / counts[k] - 273.15 : 0.0);
				printf("\n");
				fflush(stdout);
			}
			seed = 12345;
		}
		else if (mode == "save")
		{
			// as a stamp file, to run the same scene in the browser
			Build(*sim, scene);
			std::unique_ptr<GameSave> save(sim->Save(true));
			auto data = save->Serialise().second;
			auto path = std::string(arg(3, ".")) + "/" + scene.name + ".stm";
			FILE *file = fopen(path.c_str(), "wb");
			if (!file || fwrite(data.data(), 1, data.size(), file) != data.size())
				printf("cannot write %s\n", path.c_str());
			if (file)
				fclose(file);
		}
		else if (mode == "same")
		{
			// the element (and what a spark is on) at each pixel, classic and turbo, frame by frame
			int frames = atoi(arg(3, "300"));
			auto *other = new Simulation();
			sim->turboThreads = 0;
			// "luck": classic against classic with other random numbers, what two runs differ by anyway
			bool luck = !strcmp(arg(4, ""), "luck");
			other->turboThreads = luck ? 0 : 4;
			Build(*sim, scene);
			seed = luck ? 54321 : 12345;
			Build(*other, scene);
			seed = 12345;
			long long pixels = 0, differ = 0;
			std::vector<int> byType(PT_NUM, 0);
			for (int f = 0; f < frames; f++)
			{
				Step(*sim, 1);
				Step(*other, 1);
				for (int y = 0; y < YRES; y++)
					for (int x = 0; x < XRES; x++)
					{
						auto at = [&](Simulation &s) {
							int r = s.pmap[y][x];
							return TYP(r) == PT_SPRK ? PMAP(TYP(s.parts[ID(r)].ctype), PT_SPRK) : TYP(r);
						};
						int a = at(*sim), b = at(*other);
						pixels += a || b;
						if (a != b)
						{
							differ++;
							byType[TYP(a) == PT_SPRK ? ID(a) : TYP(a)]++;
						}
					}
			}
			printf("%-16s pixels compared %lld, different %lld:", scene.name, pixels, differ);
			for (int t = 0; t < PT_NUM; t++)
				if (byType[t])
					printf(" %s %d", t ? sim->elements[t].Name.ToUtf8().c_str() : "nothing", byType[t]);
			printf("\n");
			fflush(stdout);
		}
		else if (mode == "compare")
		{
			// how many particles of each element are left: classic, turbo without sleeping, turbo
			int frames = atoi(arg(3, "300"));
			std::vector<std::vector<int>> counts;
			for (int run = 0; run < 9; run++)
			{
				// three of each, with other random numbers: how much luck alone changes
				sim->turboThreads = run / 3 ? 4 : 0;
				sim->sleepEnabled = run / 3 == 2;
				seed = 12345 + run % 3;
				Build(*sim, scene);
				Step(*sim, frames);
				std::vector<int> n(PT_NUM, 0);
				for (int i = 0; i < NPART; i++)
					n[sim->parts[i].type]++;
				counts.push_back(n);
			}
			sim->sleepEnabled = true;
			seed = 12345;
			printf("%s: element, classic, turbo without sleeping, turbo (three runs each)\n", scene.name);
			for (int t = 1; t < PT_NUM; t++)
			{
				// shown when turbo's runs all lie outside the range of the classic ones, by more than a little
				int low = std::min({ counts[0][t], counts[1][t], counts[2][t] }), high = std::max({ counts[0][t], counts[1][t], counts[2][t] });
				int margin = 40 + high / 10 + (high - low);
				auto off = [&](int from) {
					int n = 0;
					for (int run = from; run < from + 3; run++)
						n += counts[run][t] > high + margin ? 1 : counts[run][t] < low - margin ? -1 : 0;
					return std::abs(n) == 3;
				};
				if (off(3) || off(6))
				{
					printf("  %-6s", sim->elements[t].Name.ToUtf8().c_str());
					for (int run = 0; run < 9; run++)
						printf("%s%6d", run % 3 ? "" : " | ", counts[run][t]);
					printf("\n");
				}
			}
			fflush(stdout);
		}
		else if (mode == "hash")
		{
			int frames = atoi(arg(3, "120")), pause = 0;
			for (int threads : Numbers(arg(4, "0")))
			{
				sim->turboThreads = threads;
				Build(*sim, scene);
				// a pause first, of a different length each time, must make no difference
				sim->sys_pause = 1;
				for (int f = 0; f < pause; f++)
				{
					sim->BeforeSim();
				}
				sim->sys_pause = 0;
				pause += 7;
				RNG::Ref().seed(seed);
				random_gen.seed(seed);
				sim->timer = 0;
				sim->currentTick = 0;
				Step(*sim, frames);
				printf("%-16s threads %d  particles %6d  %016llx\n", scene.name, threads, Count(*sim), (unsigned long long)Hash(*sim));
				fflush(stdout);
			}
		}
	}
	fflush(stdout);
	_Exit(0); // worker threads never end
}

// Command line benchmark and checker for the simulation core (meson option build_bench): builds fixed scenes,
// steps them and prints milliseconds per frame, without a window, scripts or a browser.
//   simbench speed [scene|all] [warmup] [frames] [threads,...]   ms per frame; threads 0 = classic loop
//   simbench hash  [scene|all] [frames] [threads,...]            state hash per scene, for comparing builds
//   simbench audit [scene|all] [frames] [threads]                sleeping particles checked against a full copy
//   simbench air [scene|all] [frames]                            the two versions of the air step: difference, time
//   simbench picture [scene|all] [frames]                        pixels drawn differently when sleepers come from the picture
//   simbench compare [scene|all] [frames]                     elements left, classic and turbo
//   simbench render [scene|all] [warmup] [frames] [threads,...]  drawing instead of simulating
// WORLD=WxH in the environment picks the world's size.
#include "Config.h"
#include "graphics/Graphics.h"
#include "graphics/Renderer.h"
#include "common/String.h"
#include "common/tpt-rand.h"
#include "gui/interface/Engine.h"
#include "gui/game/GameModel.h"
#include "simulation/Air.h"
#include "simulation/ElementClasses.h"
#include "simulation/ElementGraphics.h"
#include "simulation/Gravity.h"
#include "simulation/Simulation.h"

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

void Build(Simulation &sim, const Scene &scene)
{
	sim.clear_sim();
	sim.SetEdgeMode(0);
	RNG::Ref().seed(12345);
	random_gen.seed(12345);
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

int main(int argc, char *argv[])
{
	if (auto *world = getenv("WORLD"))
		sscanf(world, "%dx%d", &tptXRES, &tptYRES);
	std::string mode = argc > 1 ? argv[1] : "speed", which = argc > 2 ? argv[2] : "all";
	auto arg = [&](int n, const char *fallback) { return argc > n ? argv[n] : fallback; };
	auto *sim = new Simulation();
	auto *ren = new Renderer(new Graphics(), sim);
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
				auto whole = draw();
				sim->sleepPicture = true;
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
		else if (mode == "compare")
		{
			// how many particles of each element are left: classic, turbo without sleeping, turbo
			int frames = atoi(arg(3, "300"));
			std::vector<std::vector<int>> counts;
			for (int run = 0; run < 3; run++)
			{
				sim->turboThreads = run ? 4 : 0;
				sim->sleepEnabled = run == 2;
				Build(*sim, scene);
				Step(*sim, frames);
				std::vector<int> n(PT_NUM, 0);
				for (int i = 0; i < NPART; i++)
					n[sim->parts[i].type]++;
				counts.push_back(n);
			}
			sim->sleepEnabled = true;
			printf("%s: element, classic, turbo awake, turbo\n", scene.name);
			for (int t = 1; t < PT_NUM; t++)
			{
				int a = counts[0][t], b = counts[1][t], c = counts[2][t];
				if (std::abs(a - c) > 40 + a / 10 || std::abs(b - c) > 40 + b / 10)
					printf("  %-6s %6d %6d %6d\n", sim->elements[t].Name.ToUtf8().c_str(), a, b, c);
			}
			fflush(stdout);
		}
		else if (mode == "hash")
		{
			int frames = atoi(arg(3, "120"));
			for (int threads : Numbers(arg(4, "0")))
			{
				sim->turboThreads = threads;
				Build(*sim, scene);
				Step(*sim, frames);
				printf("%-16s threads %d  particles %6d  %016llx\n", scene.name, threads, Count(*sim), (unsigned long long)Hash(*sim));
				fflush(stdout);
			}
		}
	}
	fflush(stdout);
	_Exit(0); // worker threads never end
}

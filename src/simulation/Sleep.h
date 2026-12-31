#pragma once
#include "Config.h"
#include "ElementDefs.h"
#include <cstdint>
#include <vector>

// Sleeping matter (turbo mode only): particles whose update would change nothing are left out of the frame.
//
// Most particles in most worlds are settled: the inside of a pool, a sand pile, the walls of a building. Their
// update ends where it started: gravity pushes them down, the particle below stops them, their temperature is
// averaged with equal temperatures. After SLEEP_FRAMES such frames, and if SleepAllowed() finds no reason for
// that to change by itself, a particle goes to sleep. It stays on the particle map (others collide with it,
// it is drawn, elements see it), but nothing visits it until something wakes it:
//  - the map changed next to it (NoteChanged, called wherever the core moves, makes, removes
//    or changes a particle); liquids also wake when a place within their search distance (30 pixels sideways)
//    opens up;
//  - (chemistry packs) a particle sleeps beside something it can react with only while the temperature or the
//    pressure rules the reaction out, and wakes when that changes;
//  - a particle that can act on its neighbours by itself (one with an update function that isn't on the
//    checked list) comes within 2 pixels;
//  - the air in its cell leaves the range in which it stays put (wind, pressure that would break or boil it);
//  - a wall changes nearby, or gravity, edges or an element's properties change;
//  - anything else changed it (tools, scripts, elements that act from afar): while such things are around,
//    every sleeping particle is compared with a fingerprint taken when it fell asleep.
// Heat keeps flowing through matter asleep: wherever it does, SleepHeat() does the two things of the particle loop
// that move it (sharing it with the neighbours, warm liquid rising) and nothing else. A particle that nears a
// temperature at which something happens to it wakes.
// What a sleeping particle does to the air (it slows wind down) is kept: it is the same linear step for the
// whole cell each frame, so it is worked out once (cellMul, cellAddX, cellAddY).
//
// All sets of particles are bitmaps, one bit per pixel or per particle, so the bookkeeping handles 64 at a time.

constexpr int SLEEP_FRAMES = 16; // quiet frames before a particle may sleep
constexpr float SLEEP_TEMP = 0.001f; // temperature differences below this don't count as heat flowing
constexpr int SLEEP_TRY = 48; // when hardly anything sleeps after this many frames, everything is in motion:
constexpr int SLEEP_PAUSE = 120; // no bookkeeping for this many frames, then try again
constexpr int SLEEP_PER_FRAME = 16384; // at most this many fall asleep in a frame (checking them takes time)

class Simulation;
struct Particle;

struct SleepType
{
	bool allowed = false; // may sleep at all
	bool liquid = false;
	bool local = true; // its update touches nothing farther than 2 pixels away
	bool stirs = false; // its update may change its neighbours in ways NoteChanged doesn't see
	bool still = false; // never moves (solids)
	float airMul = 1, airAddX = 0, airAddY = 0; // its step on the cell's air velocity
	float maxPressure = 0, minPressure = 0; // pressure range in which nothing happens to it
	float maxTemp = 0;
	bool heats = false; // heat may flow through it while it sleeps, while it is between these temperatures
	float minHeat = 0, maxHeat = 0;
	bool tempShows = false; // its colour may depend on its temperature
	bool (*calm)(const Simulation &sim, const Particle &p) = nullptr; // more conditions for sleeping
	bool ownColour = false; // drawn the same way as long as the particle itself stays the same
};

// What is kept about each particle asleep
struct SleepPrint
{
	uint32_t print; // fingerprint, to see whether anything changed it
	float temp;
	float minTemp, maxTemp, minPressure, maxPressure; // beyond these something may happen to it: it wakes
};

// What one pass over some of the particles awake found, at the start of a frame (several threads: one each)
struct SleepVisitor
{
	std::vector<int> stirring, atop; // pixels (y * XRES + x): of particles that stir, of those on top of a sleeper
	std::vector<int> candidates; // particles quiet for long enough
	int awake = 0;
};

struct SleepState
{
	int rowWords = 0; // 64-bit words per row of pixels
	bool valid = false; // everything below matches the particles
	// pixels
	std::vector<uint64_t> asleep, asleepLiquid, asleepCold, tempShows, changed, heated, warm, wake, stir, scratch, scratch2;
	std::vector<uint8_t> used; // by word of 64 pixels: the particle maps may hold something there besides sleepers
	bool hadLight = true; // and the photons map something at all
	// particles
	std::vector<uint64_t> awake;
	std::vector<uint8_t> quiet; // frames without a change nearby
	std::vector<SleepPrint> print;
	std::vector<int> sleeper; // by pixel: the particle asleep there
	std::vector<int> candidates;
	std::vector<uint8_t> settled; // by candidate: may sleep
	// air cells: the range of air a cell's sleepers stay asleep in, and their step on the air's velocity
	std::vector<float> pvLo, pvHi, vxLo, vxHi, vyLo, vyHi;
	std::vector<float> cellMul, cellAddX, cellAddY, cellHot;
	std::vector<float> cellTemp, cellBoil; // the sleepers' mean temperature, and the highest that pvLo is right for
	bool anyHot = false;
	bool heatBackwards = false; // the way SleepHeat went in the last frame
	std::vector<uint8_t> cellDirty, cellSleepers, cellBlocksAir;
	std::vector<unsigned char> oldBmap;
	std::vector<char> reacts; // PT_NUM x PT_NUM: these two, side by side, change each other
	std::vector<SleepType> types;
	// the chemistry packs' reactions that a particle looks for by itself (Sleep.cpp, SleepReacts): those of type t
	// are rules[firstRule[t]] up to rules[firstRule[t + 1]]
	std::vector<int> rules, firstRule;
	std::vector<int> energyTypes, farTypes; // light and the like; elements that act on things farther away
	int asleepCount = 0, awakeCount = 0;
	bool allAwake = false; // nobody may sleep now: every bit of `awake` is set
	int tried = 0, pause = 0; // frames since everyone was woken; frames left without anyone sleeping
	bool outside = false; // tools or scripts may have changed any particle since the last frame
	// the settings the sleepers settled under
	int edgeMode = -1, gravityMode = -1;
	float customGravityX = 0, customGravityY = 0;
	bool hadEmap = false;
	// for the renderer, which keeps the picture of the particles asleep (Renderer::render_parts)
	std::vector<uint64_t> fresh; // pixels whose sleeper fell asleep since they were last painted
	bool settledView = false; // the particles asleep are as they were when the frame started, but for `changed`

	std::vector<SleepVisitor> visitors;
	bool running = false; // not paused: while paused, nobody gets any closer to falling asleep
	bool visiting = false; // the maps are being rebuilt for SleepFrameStart: Visit() each particle awake
	// particle i, awake, of type t at x, y in the world
	void Visit(SleepVisitor &v, int i, int t, int x, int y)
	{
		v.awake++;
		int w = y * rowWords + (x >> 6);
		uint64_t bit = uint64_t(1) << (x & 63);
		if (types[t].stirs)
			v.stirring.push_back(y * XRES + x);
		else if (asleep[w] & bit)
			v.atop.push_back(y * XRES + x);
		if (wake[w] & bit)
			quiet[i] = 0;
		else if (running && (quiet[i] == 255 || ++quiet[i] >= SLEEP_FRAMES))
			v.candidates.push_back(i);
	}
	bool IsAsleep(int x, int y) const
	{
		return asleep[y * rowWords + (x >> 6)] >> (x & 63) & 1;
	}
};

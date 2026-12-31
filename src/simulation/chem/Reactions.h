#pragma once
#include "simulation/ElementDefs.h"
#include "simulation/Particle.h"
#include <cstdint>
#include <vector>

class Element;
class Simulation;

// Chemistry packs: reactions and elements defined as data (docs/CHEMISTRY.md). chemgen.py turns the packs into
// tables at build time; LoadElements puts their elements in place and indexes the reactions, once, at startup.
// After that everything here is read-only, so particles can be updated on several threads (Turbo.h).
//
// For each reaction one of its reactants is the one that looks for the others (chemgen.py picks it so that common
// old elements hardly ever look). A particle looks every 4th frame, with 4 times the chance per frame. Which types
// look, and for which neighbours, are bits, so a particle without reactions costs one byte read per frame.
namespace Reactions
{
	constexpr int STRIDE = 4;
	constexpr int MAX_REACTANTS = 3;
	constexpr int MAX_EXTRA = 3;
	constexpr int MAX_CATALYSTS = 2;

	struct Species
	{
		int type; // 0: nothing
		int ctype; // 0: any (reactant), the element's default (product)
	};

	struct Reaction
	{
		Species reactants[MAX_REACTANTS]; // the first one looks for the others
		Species products[MAX_REACTANTS]; // in the reactants' places; type KEEP leaves the particle as it is
		int yields[MAX_REACTANTS]; // percent
		Species extra[MAX_EXTRA]; // made in free pixels around
		int extraYields[MAX_EXTRA];
		int extraCounts[MAX_EXTRA];
		float chance; // each time the first reactant looks
		float minTemp, maxTemp;
		float minPressure, maxPressure;
		float heat, setTemp, pressure;
		struct
		{
			int first, count; // in packCatalysts
		} catalysts[MAX_CATALYSTS];
		int hit; // type of the energy particle it needs, or 0
		int light; // wavelengths, for PHOT
		float minSpeed, maxSpeed;
		unsigned int flame; // ARGB, 0: none
		unsigned int extraTint, tints[MAX_REACTANTS]; // of the extra products, and in each place
		bool spark, keepHit, zap;
		bool tintOnly; // changes nothing but the colour
		int info;
	};
	constexpr int KEEP = -1;

	struct ReactionInfo
	{
		const char *pack, *formula, *note;
	};

	constexpr unsigned char LOOKS_ALONE = 1;
	constexpr unsigned char LOOKS_FOR_PARTNERS = 2;
	extern unsigned char looks[PT_NUM];
	extern unsigned char looksNow[PT_NUM]; // looks, less looking for partners when there are none in the world
	extern uint64_t possible[PT_NUM][(PT_NUM + 63) / 64];
	extern uint64_t owned[PT_NUM][(PT_NUM + 63) / 64];

	void LoadElements(std::vector<Element> &elements);

	// Before the particles are updated: which elements have anything to look for this frame
	void BeginFrame(const Simulation *sim);

	bool React(Simulation *sim, int i, int x, int y);

	// Lets particle i, of type t at x, y, react. True if it became something else or disappeared
	inline bool Step(Simulation *sim, int i, int x, int y, int t, int tick)
	{
		return looksNow[t] && !((i + tick) & (STRIDE - 1)) && React(sim, i, x, y);
	}

	// Is there any reaction between these two, whatever its conditions? (A sparked conductor counts as itself)
	inline bool Possible(int a, int b)
	{
		return possible[a][b >> 6] >> (b & 63) & 1;
	}
	// Is there any reaction of this element alone, whatever its conditions?
	inline bool Alone(int t)
	{
		return looks[t] & LOOKS_ALONE;
	}
	// Does the table decide what happens between these two? Then hand-written behaviour leaves them alone
	inline bool Owned(int a, int b)
	{
		return owned[a][b >> 6] >> (b & 63) & 1;
	}

	// Rays (energy particles of the packs) that pass through most things, as protons do
	bool Penetrates(int t);
	// Can what t's reactions make be made while tiles are updated in parallel? (Turbo.cpp)
	bool ProductsOk(int t, const bool *special);
	// Defined by a pack, so without behaviour of its own beyond the table
	bool FromPack(int t);

	const std::vector<Reaction> &All();
	const ReactionInfo &Info(const Reaction &reaction);
	const Species *Catalysts(const Reaction &reaction, int n);
}

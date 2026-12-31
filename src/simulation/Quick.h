#pragma once
#include "ElementDefs.h"
#include <limits>

// The short way through the particle loop (Simulation::UpdateParticleLoop), used in turbo mode.
//
// The loop asks some two hundred questions of every particle, nearly all of which come out the same way: there is
// no wall here, it isn't one of forty elements with a rule of their own, nothing melts just now. For elements
// without such rules, what the loop needs to know is kept in one cache line, and the common case is worked out
// in a straight line. As soon as something unusual comes up (a transition, a wall, a blocked way), it carries on in the
// ordinary code from that point. The result is the same, random numbers included, but for the order the compiler
// adds things up in: built without -ffast-math and -funsafe-math-optimizations, "simbench hash" must give the same
// with QUICK=0 in the environment and without.

struct alignas(64) QuickType
{
	enum : unsigned char
	{
		PLAIN = 1, // may take the short way at all
		LIQUID = 2,
		BOILS = 4, // its boiling point goes up with the pressure
		CONDENSES = 8, // its condensation point does
		CONDUCTS = 16, // electricity
		BURSTS = 32, // explodes under pressure
		HOLDS = 64, // can't hold a vehicle in its ctype
		MOVES = 128, // the short way for moves too
	};
	enum : unsigned char
	{
		INSULATES,
		ORDINARY,
		DEPENDS, // on more than its type
	};
	unsigned char flags = 0;
	unsigned char heat = INSULATES;
	unsigned char heatChance = 0; // in 250
	bool gasPressure = false; // its HotAir pushes the pressure towards 3.5 instead of adding to it
	float airLoss = 1, airDrag = 0, loss = 1, advection = 0, gravity = 0, newton = 0, diffusion = 0, hotAir = 0, heatCapacity = 1;
	float highTemp = std::numeric_limits<float>::infinity(), lowTemp = -std::numeric_limits<float>::infinity();
	float highPressure = std::numeric_limits<float>::infinity(), lowPressure = -std::numeric_limits<float>::infinity();
};
static_assert(sizeof(QuickType) == 64);

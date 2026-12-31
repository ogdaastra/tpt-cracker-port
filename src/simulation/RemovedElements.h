#ifndef REMOVEDELEMENTS_H
#define REMOVEDELEMENTS_H

#include <vector>

struct Particle;

// Elements that were taken out of the game. Their ids stay reserved: old saves still contain them, so
// a removed id must never be given to another element (RemovedElements.cpp fails to compile if one is)
// and Lua scripts are not handed one either.
struct RemovedElement
{
	int id;
	const char *identifier;
	int replacement;     // the element that old saves get instead
	unsigned int colour; // colour the element had, kept as decoration when the replacement is FILL
};

std::vector<RemovedElement> const &GetRemovedElements();

// The entry for this id, or nullptr if no removed element had it
RemovedElement const *FindRemovedElement(int id);

// Turns a particle of a removed element, read from an old save, into its replacement
void ReplaceRemovedElement(RemovedElement const &removed, Particle &part);

// True for elements whose ctype is an element type that the save loader does not translate itself
// (GameSave::TypeInCtype covers the others)
bool HoldsElementInCtype(int type);

#endif

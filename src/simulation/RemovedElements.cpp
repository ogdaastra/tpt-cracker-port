#include "RemovedElements.h"

#include "ElementClasses.h"
#include "ElementDefs.h"
#include "Particle.h"

static constexpr int OFFSET = 192; // MOD_ELEMENT_OFFSET in elements/meson.build

// To remove an element: delete its file and its line in elements/meson.build, then add it here.
static constexpr RemovedElement removedElements[] = {
	// Never finished in TPT Ultimata: no behaviour, no properties, no description
	{ OFFSET + 136, "DEFAULT_PT_TRFR", PT_FILL, 0xFFFFFF },
	{ OFFSET + 137, "DEFAULT_PT_FERO", PT_FILL, 0xFFFFFF },
	{ OFFSET + 169, "DEFAULT_PT_FUSN", PT_FILL, 0xFFFFFF },
	{ OFFSET + 173, "DEFAULT_PT_TLNE", PT_FILL, 0xFFFFFF },
	{ OFFSET + 181, "DEFAULT_PT_CLTH", PT_FILL, 0xFFFFFF },
	{ OFFSET + 144, "DEFAULT_PT_HELM", PT_FILL, 0xFFFFFF },
	{ OFFSET + 145, "DEFAULT_PT_RH2",  PT_FILL, 0xFFFFFF },
	// The unfinished spaceship: NAVI and RADR did nothing, and ships had no collisions
	{ OFFSET + 72, "DEFAULT_PT_COTR", PT_FILL, 0x5C0E0E },
	{ OFFSET + 73, "DEFAULT_PT_RADR", PT_FILL, 0xD48D00 },
	{ OFFSET + 74, "DEFAULT_PT_NAVI", PT_FILL, 0xD000FF },
	{ OFFSET + 75, "DEFAULT_PT_THRS", PT_FILL, 0x030163 },
	{ OFFSET + 76, "DEFAULT_PT_HULL", PT_FILL, 0x77777A },
	// A logic gate without the logic, and a developer's debugging aid
	{ OFFSET + 172, "DEFAULT_PT_LOGC", PT_FILL, 0xFFFFFF },
	{ OFFSET + 130, "DEFAULT_PT_DEBG", PT_FILL, 0xFF0000 },
	// Did the same job as the element that replaces it
	{ OFFSET + 16,  "DEFAULT_PT_NTRG", PT_N2,   0 },
	{ OFFSET + 55,  "DEFAULT_PT_NPLM", PT_NAPM, 0 },
	{ OFFSET + 63,  "DEFAULT_PT_TPRS", PT_COND, 0 },
	{ OFFSET + 104, "DEFAULT_PT_CMTP", PT_CMNT, 0 },
	{ OFFSET + 113, "DEFAULT_PT_IOSL", PT_SLTW, 0 },
	{ OFFSET + 139, "DEFAULT_PT_PHSP", PT_PHOS, 0 },
	{ OFFSET + 140, "DEFAULT_PT_ALMN", PT_ALUM, 0 },
};

static constexpr bool IdInUse(int checkedId)
{
#define ELEMENT_NUMBERS_CHECK
#include "ElementNumbers.h"
#undef ELEMENT_NUMBERS_CHECK
	return false;
}

static constexpr bool AnyRemovedIdInUse()
{
	for (auto const &removed : removedElements)
		if (IdInUse(removed.id))
			return true;
	return false;
}
static_assert(!AnyRemovedIdInUse(), "an element in elements/meson.build uses the id of a removed element");

std::vector<RemovedElement> const &GetRemovedElements()
{
	static std::vector<RemovedElement> const list(std::begin(removedElements), std::end(removedElements));
	return list;
}

RemovedElement const *FindRemovedElement(int id)
{
	for (auto const &removed : removedElements)
		if (removed.id == id)
			return &removed;
	return nullptr;
}

void ReplaceRemovedElement(RemovedElement const &removed, Particle &part)
{
	// The properties meant something else in the removed element, so only what has an equivalent is kept
	Particle old = part;
	part.type = removed.replacement;
	part.life = part.ctype = part.tmp = part.tmp2 = part.tmp3 = part.tmp4 = 0;
	switch (part.type)
	{
	case PT_FILL:
		if (!part.dcolour)
			part.dcolour = 0xFF000000 | removed.colour;
		break;
	case PT_NAPM:
		part.tmp = old.tmp > 0; // burning
		break;
	case PT_PHOS:
		part.tmp = old.tmp2 ? 255 : 0; // red phosphorus
		part.tmp2 = old.life > 0;      // burning
		break;
	default:
		break;
	}
}

bool HoldsElementInCtype(int type)
{
	switch (type)
	{
	case PT_ICEI: case PT_SNOW: case PT_LQUD: case PT_BRKN:
	case PT_MVSD: case PT_PGEL: case PT_PROJ: case PT_TIMC:
	case PT_PCON: case PT_CSNS: case PT_FFGN: case PT_FFLD:
	case PT_BALI: case PT_RSST: case PT_RSSS:
		return true;
	default:
		return false;
	}
}

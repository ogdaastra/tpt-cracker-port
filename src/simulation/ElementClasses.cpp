#include "ElementCommon.h"
#include "chem/Reactions.h"

std::vector<Element> const &GetElements()
{
	struct DoOnce
	{
		std::vector<Element> elements;

		DoOnce() : elements(PT_NUM)
		{
#define ELEMENT_NUMBERS_CALL
#include "ElementNumbers.h"
#undef ELEMENT_NUMBERS_CALL
			Reactions::LoadElements(elements);
		}
	};

	static DoOnce doOnce;
	return doOnce.elements;
}

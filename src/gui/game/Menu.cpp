#include "Menu.h"

#include "Tool.h"

#include "simulation/MenuOrder.h"

#include <algorithm>
#include <sstream>
#include <string>
#include <unordered_map>

Menu::Menu(String::value_type icon_, String description_, int visible_):
	icon(icon_),
	description(description_),
	tools(std::vector<Tool*>()),
	visible(visible_ ? true : false)
{

}

Menu::~Menu()
{
	for(unsigned int i = 0; i < tools.size(); i++)
	{
		delete tools[i];
	}
	tools.clear();
}

void Menu::AddTool(Tool * tool_)
{
	tools.push_back(tool_);
}

void Menu::ClearTools()
{
	tools.clear();
}

void Menu::SortElements()
{
	static const auto ranks = [] {
		std::unordered_map<std::string, int> ranks;
		std::istringstream names(MENU_ORDER);
		for (std::string name; names >> name;)
			ranks.emplace("DEFAULT_PT_" + name, (int)ranks.size());
		return ranks;
	}();
	auto rank = [](Tool *tool) {
		auto it = ranks.find(tool->GetIdentifier());
		return it == ranks.end() ? (int)ranks.size() : it->second;
	};
	std::stable_sort(tools.begin(), tools.end(), [&rank](Tool *a, Tool *b) { return rank(a) < rank(b); });
}

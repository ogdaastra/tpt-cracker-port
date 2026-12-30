#include "simulation/ElementCommon.h"

void Element::Element_ETHN() {
	Identifier = "DEFAULT_PT_ETHN";
	Name = "ETHN";
	Colour = PIXPACK(0xD8E8F0);
	MenuVisible = 1;
	MenuSection = SC_LIQUID;
	Enabled = 1;

	Advection = 0.6f;
	AirDrag = 0.01f * CFDS;
	AirLoss = 0.98f;
	Loss = 0.95f;
	Collision = 0.0f;
	Gravity = 0.1f;
	Diffusion = 0.00f;
	HotAir = 0.000f	* CFDS;
	Falldown = 2;

	Flammable = 50;
	Explosive = 0;
	Meltable = 0;
	Hardness = 20;

	Weight = 30;

	DefaultProperties.temp = R_TEMP - 2.0f + 273.15f;
	HeatConduct = 29;
	Description = "Ethanol. Flammable liquid, boils into GAS at 78C and only freezes at -114C.";

	Properties = TYPE_LIQUID | PROP_NEUTPASS;

	LowPressure = IPL;
	LowPressureTransition = NT;
	HighPressure = IPH;
	HighPressureTransition = NT;
	LowTemperature = 159.0f;
	LowTemperatureTransition = PT_ICEI;
	HighTemperature = 351.4f;
	HighTemperatureTransition = PT_GAS;
}
